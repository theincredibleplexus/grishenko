/**
 * @file        cvar.cpp
 * @brief       Configuration variable system implementation
 *
 * @copyright   Copyright (c) 2026 Tom Clay
 * @license     BSD 3-Clause License
 */

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <mutex>
#include <sstream>
#include <unordered_map>

#include <CLI/CLI.hpp>

#include <rex/cvar.h>
#include <rex/logging.h>

#include <toml++/toml.hpp>

namespace rex::cvar {

// Locale-independent double <-> string. See the contract in cvar.h.
//
// Both sides imbue std::locale::classic() rather than touching the global
// locale: the process-wide locale belongs to the host app (GTK sets it), and
// only the config layer needs C-locale numerics.
std::string FormatDouble(double value) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  // Matches std::to_string(double) == printf("%f"): fixed, 6 decimals. Keeping
  // the exact byte format means configs written by older builds still compare
  // equal to their defaults and don't churn on save.
  out << std::fixed << std::setprecision(6) << value;
  return out.str();
}

bool ParseDouble(std::string_view s, double& out) {
  if (s.empty())
    return false;
  std::istringstream in{std::string(s)};
  in.imbue(std::locale::classic());
  double parsed = 0;
  in >> parsed;
  if (in.fail())
    return false;
  // Reject trailing garbage ("0.8abc", and notably "0,8" on a comma locale,
  // which would otherwise silently truncate to 0.8's integer part).
  if (in.peek() != std::char_traits<char>::eof())
    return false;
  out = parsed;
  return true;
}

namespace {

bool g_finalized = false;
bool g_lifecycle_override = false;
std::mutex g_mutex;

// Save baseline / session overrides / load count. Guarded by the registry mutex.
bool g_has_save_baseline = false;
size_t g_last_load_count = 0;
std::string g_last_load_status;

std::unordered_map<std::string, std::string>& GetSaveBaselineStorage() {
  static std::unordered_map<std::string, std::string> baseline;
  return baseline;
}

// name -> value held just before the first override. Ordered so listings are stable.
std::map<std::string, std::string>& GetSessionOverrideStorage() {
  static std::map<std::string, std::string> overrides;
  return overrides;
}

std::string EscapeTomlBasicString(const std::string& value) {
  std::string out;
  out.reserve(value.size() + 8);
  for (unsigned char c : value) {
    switch (c) {
      case '\\':
        out += "\\\\";
        break;
      case '"':
        out += "\\\"";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (c < 0x20 || c == 0x7F) {
          static const char* kHex = "0123456789ABCDEF";
          out += "\\u00";
          out += kHex[c >> 4];
          out += kHex[c & 0xF];
        } else {
          out += static_cast<char>(c);
        }
    }
  }
  return out;
}

// Recursive: FlagRegistrar chain methods re-enter; change callbacks invoked
// from SetFlagByName must not mutate the registry.
std::recursive_mutex& GetRegistryMutex() {
  static std::recursive_mutex m;
  return m;
}

// Flag registry - use functions to avoid static init order issues
std::vector<FlagEntry>& GetRegistryStorage() {
  static std::vector<FlagEntry> registry;
  return registry;
}

std::unordered_map<std::string, size_t>& GetRegistryIndex() {
  static std::unordered_map<std::string, size_t> index;
  return index;
}

// Convert flag name to environment variable: gpu_vsync -> REX_GPU_VSYNC
std::string FlagNameToEnvVar(std::string_view name) {
  std::string result = "REX_";
  for (char c : name) {
    result += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  return result;
}

// Recursively apply TOML values
void ApplyTomlTable(const toml::table& table, const std::string& prefix) {
  for (const auto& [key, value] : table) {
    std::string full_key = prefix.empty() ? std::string(key) : prefix + "_" + std::string(key);

    if (value.is_table()) {
      ApplyTomlTable(*value.as_table(), full_key);
    } else {
      std::string value_str;
      if (value.is_boolean()) {
        value_str = value.as_boolean()->get() ? "true" : "false";
      } else if (value.is_integer()) {
        value_str = std::to_string(value.as_integer()->get());
      } else if (value.is_floating_point()) {
        value_str = FormatDouble(value.as_floating_point()->get());
      } else if (value.is_string()) {
        value_str = value.as_string()->get();
      } else {
        REXLOG_WARN("Config: unsupported type for key '{}'", full_key);
        continue;
      }

      if (SetFlagByName(full_key, value_str)) {
        ++g_last_load_count;
        REXLOG_DEBUG("Config: {} = {}", full_key, value_str);
      } else {
        REXLOG_WARN("Config: unknown cvar '{}'", full_key);
      }
    }
  }
}

// todo(tomc): move restart manager to Runtime
std::vector<std::string>& GetPendingRestartStorage() {
  static std::vector<std::string> pending;
  return pending;
}

// Callback storage for change notifications
std::unordered_map<std::string, std::vector<ChangeCallback>>& GetCallbackStorage() {
  static std::unordered_map<std::string, std::vector<ChangeCallback>> callbacks;
  return callbacks;
}

void MarkPendingRestart(std::string_view name) {
  auto& pending = GetPendingRestartStorage();
  std::string name_str(name);
  if (std::find(pending.begin(), pending.end(), name_str) == pending.end()) {
    pending.push_back(name_str);
  }
}

bool ValidateConstraints(const FlagEntry& entry, std::string_view value) {
  const auto& c = entry.constraints;

  // Range validation for numeric types
  if (c.HasRangeConstraint()) {
    double numeric_val = 0;
    if (entry.type == FlagType::String || entry.type == FlagType::Boolean) {
      // These types don't have numeric range constraints
    } else if (entry.type == FlagType::Double) {
      if (!ParseDouble(value, numeric_val))
        return false;
    } else {
      // Integer types
      int64_t int_val = 0;
      auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), int_val);
      if (ec != std::errc())
        return false;
      numeric_val = static_cast<double>(int_val);
    }

    if (c.min.has_value() && numeric_val < *c.min) {
      REXLOG_WARN("Flag '{}': value {} below min ({})", entry.name, value, *c.min);
      return false;
    }
    if (c.max.has_value() && numeric_val > *c.max) {
      REXLOG_WARN("Flag '{}': value {} exceeds max ({})", entry.name, value, *c.max);
      return false;
    }
  }

  // Allowed values validation
  if (c.HasAllowedValues()) {
    bool found = false;
    for (const auto& allowed : c.allowed_values) {
      if (allowed == value) {
        found = true;
        break;
      }
    }
    if (!found) {
      REXLOG_WARN("Flag '{}': '{}' not in allowed values", entry.name, value);
      return false;
    }
  }

  // Custom validator
  if (c.custom_validator && !c.custom_validator(value)) {
    REXLOG_WARN("Flag '{}': custom validation failed for '{}'", entry.name, value);
    return false;
  }

  return true;
}

}  // namespace

//=============================================================================
// Registry
//=============================================================================

std::vector<FlagEntry>& GetRegistry() {
  return GetRegistryStorage();
}

std::optional<size_t> RegisterFlag(FlagEntry entry) {
  std::lock_guard lock(GetRegistryMutex());
  (void)GetCallbackStorage();
  (void)GetPendingRestartStorage();
  auto& index = GetRegistryIndex();
  auto& storage = GetRegistryStorage();
  auto it = index.find(entry.name);
  if (it != index.end()) {
    REXLOG_ERROR("cvar: duplicate registration of '{}'; second registration ignored", entry.name);
    return std::nullopt;
  }
  size_t pos = storage.size();
  index[entry.name] = pos;
  storage.push_back(std::move(entry));
  return pos;
}

void UnregisterFlag(std::string_view name) {
  std::lock_guard lock(GetRegistryMutex());
  auto& index = GetRegistryIndex();
  auto& storage = GetRegistryStorage();
  std::string key(name);
  auto idx_it = index.find(key);
  if (idx_it == index.end()) {
    return;
  }
  size_t pos = idx_it->second;
  index.erase(idx_it);
  storage.erase(storage.begin() + pos);
  for (auto& [n, i] : index) {
    if (i > pos) {
      --i;
    }
  }
  GetCallbackStorage().erase(key);
  auto& pending = GetPendingRestartStorage();
  pending.erase(std::remove(pending.begin(), pending.end(), key), pending.end());
}

void FlagRegistrar::apply_(std::function<void(FlagEntry&)> fn) {
  if (owned_name_.empty()) {
    return;
  }
  std::lock_guard lock(GetRegistryMutex());
  auto& index = GetRegistryIndex();
  auto it = index.find(owned_name_);
  if (it == index.end()) {
    return;
  }
  fn(GetRegistryStorage()[it->second]);
}

bool SetFlagByName(std::string_view name, std::string_view value) {
  std::lock_guard lock(GetRegistryMutex());
  auto it = GetRegistryIndex().find(std::string(name));
  if (it == GetRegistryIndex().end()) {
    return false;
  }

  const auto& entry = GetRegistryStorage()[it->second];

  // Check lifecycle
  if (!g_lifecycle_override && entry.lifecycle == Lifecycle::kInitOnly && IsFinalized()) {
    REXLOG_WARN("Cannot modify init-only flag '{}' after initialization", name);
    return false;
  }

  // Validate constraints
  if (!ValidateConstraints(entry, value)) {
    return false;
  }

  bool success = entry.setter(value);

  // Track pending restart flags
  if (success && entry.lifecycle == Lifecycle::kRequiresRestart) {
    MarkPendingRestart(name);
  }

  // Invoke registered callbacks
  if (success) {
    auto& callbacks = GetCallbackStorage();
    auto it = callbacks.find(std::string(name));
    if (it != callbacks.end()) {
      for (const auto& callback : it->second) {
        callback(name, value);
      }
    }
  }

  return success;
}

std::string GetFlagByName(std::string_view name) {
  std::lock_guard lock(GetRegistryMutex());
  auto it = GetRegistryIndex().find(std::string(name));
  if (it == GetRegistryIndex().end()) {
    return "";
  }

  return GetRegistryStorage()[it->second].getter();
}

std::vector<std::string> ListFlags() {
  std::lock_guard lock(GetRegistryMutex());
  std::vector<std::string> result;
  result.reserve(GetRegistryStorage().size());
  for (const auto& entry : GetRegistryStorage()) {
    result.push_back(entry.name);
  }
  std::sort(result.begin(), result.end());
  return result;
}

std::vector<std::string> ListFlagsByCategory(std::string_view category) {
  std::lock_guard lock(GetRegistryMutex());
  std::vector<std::string> result;
  for (const auto& entry : GetRegistryStorage()) {
    if (entry.category == category) {
      result.push_back(entry.name);
    }
  }
  std::sort(result.begin(), result.end());
  return result;
}

std::vector<std::string> ListFlagsByLifecycle(Lifecycle lc) {
  std::lock_guard lock(GetRegistryMutex());
  std::vector<std::string> result;
  for (const auto& entry : GetRegistryStorage()) {
    if (entry.lifecycle == lc) {
      result.push_back(entry.name);
    }
  }
  std::sort(result.begin(), result.end());
  return result;
}

const FlagEntry* GetFlagInfo(std::string_view name) {
  // Pointer is invalidated by any subsequent registry call.
  std::lock_guard lock(GetRegistryMutex());
  auto it = GetRegistryIndex().find(std::string(name));
  if (it == GetRegistryIndex().end()) {
    return nullptr;
  }
  return &GetRegistryStorage()[it->second];
}

template <>
bool Query<bool>(std::string_view name) {
  std::string v = GetFlagByName(name);
  return v == "true" || v == "1" || v == "yes";
}

template <>
int32_t Query<int32_t>(std::string_view name) {
  std::string v = GetFlagByName(name);
  int32_t out = 0;
  std::from_chars(v.data(), v.data() + v.size(), out);
  return out;
}

template <>
int64_t Query<int64_t>(std::string_view name) {
  std::string v = GetFlagByName(name);
  int64_t out = 0;
  std::from_chars(v.data(), v.data() + v.size(), out);
  return out;
}

template <>
uint32_t Query<uint32_t>(std::string_view name) {
  std::string v = GetFlagByName(name);
  uint32_t out = 0;
  std::from_chars(v.data(), v.data() + v.size(), out);
  return out;
}

template <>
uint64_t Query<uint64_t>(std::string_view name) {
  std::string v = GetFlagByName(name);
  uint64_t out = 0;
  std::from_chars(v.data(), v.data() + v.size(), out);
  return out;
}

template <>
double Query<double>(std::string_view name) {
  std::string v = GetFlagByName(name);
  double out = 0.0;
  ParseDouble(v, out);
  return out;
}

template <>
std::string Query<std::string>(std::string_view name) {
  return GetFlagByName(name);
}

std::vector<std::string> GetPendingRestartFlags() {
  std::lock_guard lock(GetRegistryMutex());
  return GetPendingRestartStorage();
}

void ClearPendingRestartFlags() {
  std::lock_guard lock(GetRegistryMutex());
  GetPendingRestartStorage().clear();
}

void ResetToDefault(std::string_view name) {
  std::lock_guard lock(GetRegistryMutex());
  auto it = GetRegistryIndex().find(std::string(name));
  if (it == GetRegistryIndex().end()) {
    return;
  }
  const auto& entry = GetRegistryStorage()[it->second];
  entry.setter(entry.default_value);
}

void ResetAllToDefaults() {
  std::lock_guard lock(GetRegistryMutex());
  for (const auto& entry : GetRegistryStorage()) {
    entry.setter(entry.default_value);
  }
}

bool HasNonDefaultValue(std::string_view name) {
  std::lock_guard lock(GetRegistryMutex());
  auto it = GetRegistryIndex().find(std::string(name));
  if (it == GetRegistryIndex().end()) {
    return false;
  }
  const auto& entry = GetRegistryStorage()[it->second];
  return entry.getter() != entry.default_value;
}

std::vector<std::string> ListModifiedFlags() {
  std::lock_guard lock(GetRegistryMutex());
  std::vector<std::string> result;
  for (const auto& entry : GetRegistryStorage()) {
    if (entry.getter() != entry.default_value) {
      result.push_back(entry.name);
    }
  }
  return result;
}

std::string SerializeToTOML() {
  std::lock_guard lock(GetRegistryMutex());
  std::string result;
  for (const auto& entry : GetRegistryStorage()) {
    if (entry.getter() != entry.default_value) {
      if (entry.type == FlagType::String) {
        result += entry.name + " = \"" + EscapeTomlBasicString(entry.getter()) + "\"\n";
      } else {
        result += entry.name + " = " + entry.getter() + "\n";
      }
    }
  }
  return result;
}

std::string SerializeToTOML(std::string_view category) {
  std::lock_guard lock(GetRegistryMutex());
  std::string result;
  for (const auto& entry : GetRegistryStorage()) {
    if (entry.category == category && entry.getter() != entry.default_value) {
      if (entry.type == FlagType::String) {
        result += entry.name + " = \"" + EscapeTomlBasicString(entry.getter()) + "\"\n";
      } else {
        result += entry.name + " = " + entry.getter() + "\n";
      }
    }
  }
  return result;
}

void RegisterChangeCallback(std::string_view name, ChangeCallback callback) {
  std::lock_guard lock(GetRegistryMutex());
  GetCallbackStorage()[std::string(name)].push_back(std::move(callback));
}

void UnregisterChangeCallbacks(std::string_view name) {
  std::lock_guard lock(GetRegistryMutex());
  GetCallbackStorage().erase(std::string(name));
}

//=============================================================================
// Initialization
//=============================================================================

std::vector<std::string> Init(int argc, char** argv) {
  CLI::App app{"", ""};
  app.allow_extras();

  for (auto& entry : GetRegistryStorage()) {
    if (entry.type == FlagType::Boolean) {
      app.add_flag_function(
          "--" + entry.name + ",!--no-" + entry.name,
          [&entry](int64_t count) { entry.setter(count > 0 ? "true" : "false"); },
          entry.description);
    } else {
      app.add_option_function<std::string>(
          "--" + entry.name, [&entry](const std::string& val) { entry.setter(val); },
          entry.description);
    }
  }

  try {
    app.parse(argc, argv);
  } catch (const CLI::ParseError& e) {
    // TODO(tomc): dumb workaround for the stupid chicken and its egg.
    //             dont call rex logging funcs here for now.
    fprintf(stderr, "cvar: CLI11  parse error: %s\n", e.what());
  }

  return app.remaining();
}

void LoadConfig(const std::filesystem::path& config_path) {
  auto set_status = [](std::string status) {
    std::lock_guard lock(GetRegistryMutex());
    g_last_load_status = std::move(status);
  };
  {
    std::lock_guard lock(GetRegistryMutex());
    g_last_load_count = 0;
  }
  if (!std::filesystem::exists(config_path)) {
    REXLOG_DEBUG("Config file not found: {}", config_path.string());
    set_status("missing");
    return;
  }

  try {
    auto config = toml::parse_file(config_path.string());
    ApplyTomlTable(config, "");
    REXLOG_INFO("Loaded config from {}", config_path.string());
    set_status("ok");
  } catch (const toml::parse_error& err) {
    REXLOG_ERROR("Failed to parse config {}: {}", config_path.string(), err.what());
    // Kept for the caller: this usually runs before the log file is open, so
    // the line above reaches nobody (see LastLoadConfigStatus).
    std::string reason(err.description());
    for (char& c : reason) {
      if (c == '\n' || c == '\r')
        c = ' ';
    }
    set_status("unreadable: " + reason + " (line " + std::to_string(err.source().begin.line) +
               ", column " + std::to_string(err.source().begin.column) + ")");
  }
}

void ApplyEnvironment() {
  int count = 0;
  for (const auto& entry : GetRegistryStorage()) {
    std::string env_name = FlagNameToEnvVar(entry.name);
    const char* env_value = std::getenv(env_name.c_str());
    if (env_value != nullptr) {
      if (entry.setter(env_value)) {
        REXLOG_DEBUG("Env: {} = {} (from {})", entry.name, env_value, env_name);
        ++count;
      } else {
        REXLOG_WARN("Env: failed to parse {} = {}", env_name, env_value);
      }
    }
  }

  if (count > 0) {
    REXLOG_INFO("Applied {} environment variable override(s)", count);
  }
}

void FinalizeInit() {
  std::lock_guard lock(g_mutex);
  g_finalized = true;
  REXLOG_DEBUG("cvar: initialization finalized");
}

bool IsFinalized() {
  return g_finalized;
}

size_t LastLoadConfigCount() {
  std::lock_guard lock(GetRegistryMutex());
  return g_last_load_count;
}

std::string LastLoadConfigStatus() {
  std::lock_guard lock(GetRegistryMutex());
  return g_last_load_status;
}

void MarkSaveBaseline() {
  std::lock_guard lock(GetRegistryMutex());
  auto& baseline = GetSaveBaselineStorage();
  baseline.clear();
  for (const auto& entry : GetRegistryStorage()) {
    baseline[entry.name] = entry.getter();
  }
  g_has_save_baseline = true;
}

bool HasSaveBaseline() {
  std::lock_guard lock(GetRegistryMutex());
  return g_has_save_baseline;
}

bool SetSessionOverride(std::string_view name, std::string_view value) {
  std::lock_guard lock(GetRegistryMutex());
  std::string key(name);
  auto it = GetRegistryIndex().find(key);
  if (it == GetRegistryIndex().end()) {
    return false;
  }
  auto& overrides = GetSessionOverrideStorage();
  const bool first_override = overrides.find(key) == overrides.end();
  if (first_override) {
    overrides[key] = GetRegistryStorage()[it->second].getter();
  }
  if (!SetFlagByName(name, value)) {
    if (first_override) {
      overrides.erase(key);
    }
    return false;
  }
  return true;
}

std::vector<std::string> ListSessionOverrides() {
  std::lock_guard lock(GetRegistryMutex());
  std::vector<std::string> names;
  for (const auto& [name, saved] : GetSessionOverrideStorage()) {
    (void)saved;
    names.push_back(name);
  }
  return names;
}

std::string SerializeForSave() {
  std::lock_guard lock(GetRegistryMutex());
  const auto& overrides = GetSessionOverrideStorage();
  if (!g_has_save_baseline && overrides.empty()) {
    return SerializeToTOML();
  }
  const auto& baseline = GetSaveBaselineStorage();
  std::string result;
  for (const auto& entry : GetRegistryStorage()) {
    // The value to persist: what the flag held before any session override.
    auto over = overrides.find(entry.name);
    const std::string value = over != overrides.end() ? over->second : entry.getter();
    // The value to compare against: the baseline if one is marked.
    const std::string* reference = &entry.default_value;
    if (g_has_save_baseline) {
      auto base = baseline.find(entry.name);
      if (base != baseline.end()) {
        reference = &base->second;
      }
    }
    if (value == *reference) {
      continue;
    }
    if (entry.type == FlagType::String) {
      result += entry.name + " = \"" + EscapeTomlBasicString(value) + "\"\n";
    } else {
      result += entry.name + " = " + value + "\n";
    }
  }
  return result;
}

std::map<std::string, std::string> SnapshotValues() {
  std::lock_guard lock(GetRegistryMutex());
  std::map<std::string, std::string> values;
  for (const auto& entry : GetRegistryStorage()) {
    values[entry.name] = entry.getter();
  }
  return values;
}

std::vector<ValueChange> DiffSnapshots(const std::map<std::string, std::string>& before,
                                       const std::map<std::string, std::string>& after) {
  std::vector<ValueChange> changes;
  for (const auto& [name, new_value] : after) {
    // A flag absent from `before` was registered in between: created, not changed.
    auto it = before.find(name);
    if (it != before.end() && it->second != new_value) {
      changes.push_back({name, it->second, new_value});
    }
  }
  return changes;
}

namespace {

// Baseline saves always write the file (an empty one means "nothing changed",
// and replaces whatever stale file was there) and go through a temp file so a
// crash mid-write cannot leave a half-written config behind.
void SaveConfigAtomic(const std::filesystem::path& config_path, const std::string& content) {
  std::filesystem::path tmp_path = config_path;
  tmp_path += ".tmp";
  try {
    std::error_code ec;
    if (config_path.has_parent_path()) {
      std::filesystem::create_directories(config_path.parent_path(), ec);
    }
    {
      std::ofstream file(tmp_path, std::ios::binary | std::ios::trunc);
      if (!file) {
        REXLOG_ERROR("SaveConfig: failed to open {}", tmp_path.string());
        return;
      }
      file << "# Auto-generated cvar configuration\n";
      file << content;
      file.flush();
      if (!file) {
        REXLOG_ERROR("SaveConfig: failed to write {}", tmp_path.string());
        file.close();
        std::filesystem::remove(tmp_path, ec);
        return;
      }
    }
    std::filesystem::rename(tmp_path, config_path, ec);
    if (ec) {
      REXLOG_ERROR("SaveConfig: failed to replace {}: {}", config_path.string(), ec.message());
      std::filesystem::remove(tmp_path, ec);
      return;
    }
    REXLOG_INFO("Saved config to {}", config_path.string());
  } catch (const std::exception& e) {
    REXLOG_ERROR("SaveConfig: {}", e.what());
  }
}

}  // namespace

void SaveConfig(const std::filesystem::path& config_path) {
  std::string content = SerializeForSave();
  if (HasSaveBaseline()) {
    SaveConfigAtomic(config_path, content);
    return;
  }
  if (content.empty()) {
    REXLOG_DEBUG("SaveConfig: no modified flags to save");
    return;
  }

  try {
    std::ofstream file(config_path);
    if (!file) {
      REXLOG_ERROR("SaveConfig: failed to open {}", config_path.string());
      return;
    }
    file << "# Auto-generated cvar configuration\n";
    file << content;
    REXLOG_INFO("Saved config to {}", config_path.string());
  } catch (const std::exception& e) {
    REXLOG_ERROR("SaveConfig: {}", e.what());
  }
}

namespace testing {

ScopedLifecycleOverride::ScopedLifecycleOverride() {
  g_lifecycle_override = true;
}

ScopedLifecycleOverride::~ScopedLifecycleOverride() {
  g_lifecycle_override = false;
}

void ResetAllForTesting() {
  ResetAllToDefaults();
  ClearPendingRestartFlags();
  g_finalized = false;
  std::lock_guard lock(GetRegistryMutex());
  g_has_save_baseline = false;
  g_last_load_count = 0;
  g_last_load_status.clear();
  GetSaveBaselineStorage().clear();
  GetSessionOverrideStorage().clear();
}

}  // namespace testing

}  // namespace rex::cvar

// The memory-health line in the log.
//
// The system keeps each process to a fixed number of memory mappings (65530
// on most devices). The game's memory is watched page by page for the drawing
// side, and every watched stretch is a mapping of its own, so the count moves
// with what is on screen. At the limit nothing more can be mapped, and the
// next allocation that needs a mapping ends the process without a word in the
// game's log. So the count goes in the log, with a warning well before then.
//
// Pure: the text comes from /proc, read by whoever calls this.
#pragma once

#include <cstdint>
#include <string_view>

namespace ge::mem {

struct Stats {
  uint64_t vm_kb = 0;    // address space in use
  uint64_t rss_kb = 0;   // memory in use
  uint32_t threads = 0;
};

namespace detail {

// The number at the start of `text`, after any spaces or tabs. 0 if none.
inline uint64_t LeadingNumber(std::string_view text) {
  size_t at = 0;
  while (at < text.size() && (text[at] == ' ' || text[at] == '\t')) {
    ++at;
  }
  uint64_t value = 0;
  while (at < text.size() && text[at] >= '0' && text[at] <= '9') {
    value = value * 10 + static_cast<uint64_t>(text[at] - '0');
    ++at;
  }
  return value;
}

// The value of the line that starts with `name` and a colon. 0 if none.
inline uint64_t Field(std::string_view status, std::string_view name) {
  size_t line = 0;
  while (line < status.size()) {
    size_t end = status.find('\n', line);
    if (end == std::string_view::npos) {
      end = status.size();
    }
    const std::string_view text = status.substr(line, end - line);
    if (text.size() > name.size() && text.substr(0, name.size()) == name &&
        text[name.size()] == ':') {
      return LeadingNumber(text.substr(name.size() + 1));
    }
    line = end + 1;
  }
  return 0;
}

}  // namespace detail

// From the text of /proc/self/status.
inline Stats FromStatus(std::string_view status) {
  Stats stats;
  stats.vm_kb = detail::Field(status, "VmSize");
  stats.rss_kb = detail::Field(status, "VmRSS");
  stats.threads = static_cast<uint32_t>(detail::Field(status, "Threads"));
  return stats;
}

// /proc/self/maps has one mapping to a line.
inline uint32_t CountLines(std::string_view text) {
  uint32_t lines = 0;
  for (char c : text) {
    lines += c == '\n';
  }
  if (!text.empty() && text.back() != '\n') {
    ++lines;
  }
  return lines;
}

// From the text of /proc/sys/vm/max_map_count. 0 if it cannot be read.
inline uint32_t LimitFrom(std::string_view text) {
  return static_cast<uint32_t>(detail::LeadingNumber(text));
}

enum class Level { kFine, kHigh };

// High from four fifths of the limit. With no limit known, never.
constexpr Level LevelOf(uint32_t maps, uint32_t limit) {
  return limit != 0 && static_cast<uint64_t>(maps) * 5 >= static_cast<uint64_t>(limit) * 4
             ? Level::kHigh
             : Level::kFine;
}

}  // namespace ge::mem

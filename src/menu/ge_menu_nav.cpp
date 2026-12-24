// Moving around the pause menu. See ge_menu_nav.h.

#include "ge_menu_nav.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace ge::menu {
namespace {

constexpr Row MakeRestartRow() {
  Row r;
  r.id = "menu.restart";
  r.label = "RESTART TO APPLY";
  r.note = "Closes the game and starts it again, so the changes on this page take effect.";
  r.kind = RowKind::kAction;
  r.action = ActionId::kRestart;
  return r;
}
constexpr Row kRestartRow = MakeRestartRow();

constexpr Page kNoPage = {};

// Settings are text with a full stop as the decimal mark, whatever number
// format the system has switched the program to (some desktops switch it to
// the user's own at startup, and strtod and printf follow it). So numbers are
// read and written by hand here.
bool ParseNumber(std::string_view text, double* out) {
  size_t i = 0;
  bool negative = false;
  if (i < text.size() && (text[i] == '-' || text[i] == '+')) {
    negative = text[i] == '-';
    ++i;
  }
  double value = 0;
  int digits = 0;
  for (; i < text.size() && text[i] >= '0' && text[i] <= '9'; ++i, ++digits) {
    value = value * 10 + (text[i] - '0');
  }
  if (i < text.size() && text[i] == '.') {
    ++i;
    double place = 0.1;
    for (; i < text.size() && text[i] >= '0' && text[i] <= '9'; ++i, ++digits) {
      value += (text[i] - '0') * place;
      place *= 0.1;
    }
  }
  if (digits == 0) {
    return false;
  }
  if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
    ++i;
    bool down = false;
    if (i < text.size() && (text[i] == '-' || text[i] == '+')) {
      down = text[i] == '-';
      ++i;
    }
    int exponent = 0;
    int exponent_digits = 0;
    for (; i < text.size() && text[i] >= '0' && text[i] <= '9'; ++i, ++exponent_digits) {
      exponent = std::min(exponent * 10 + (text[i] - '0'), 400);
    }
    if (exponent_digits == 0) {
      return false;
    }
    value *= std::pow(10.0, down ? -exponent : exponent);
  }
  if (i != text.size() || !std::isfinite(value)) {
    return false;
  }
  *out = negative ? -value : value;
  return true;
}

bool IsOn(std::string_view value) {
  return value == "true" || value == "True" || value == "TRUE" || value == "1";
}

std::string FormatNumber(double value, int decimals) {
  decimals = std::clamp(decimals, 0, 9);
  if (!std::isfinite(value) || std::fabs(value) > 1e15) {
    value = 0;
  }
  const long long scaled = std::llround(std::fabs(value) * std::pow(10.0, decimals));
  std::string digits = std::to_string(scaled);
  if (decimals > 0) {
    if (digits.size() <= static_cast<size_t>(decimals)) {
      digits.insert(0, static_cast<size_t>(decimals) + 1 - digits.size(), '0');
    }
    digits.insert(digits.size() - static_cast<size_t>(decimals), ".");
  }
  // Nothing that rounds to zero is written as "-0.00".
  return (value < 0 && scaled != 0 ? "-" : "") + digits;
}

std::string Trimmed(std::string_view text) {
  const size_t first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) {
    return {};
  }
  const size_t last = text.find_last_not_of(" \t\r\n");
  return std::string(text.substr(first, last - first + 1));
}

// What a text row accepts. Returns false to keep the value it had.
bool CheckText(const Row& row, std::string* typed) {
  const std::string_view setting = row.setting;
  if (setting == "ge_username") {
    return !typed->empty();  // a name is needed
  }
  if (setting == "ge_online_server") {
    if (typed->empty()) {
      *typed = "127.0.0.1";
    }
    return true;
  }
  if (setting == "ge_online_port") {
    const bool digits = !typed->empty() &&
                        typed->find_first_not_of("0123456789") == std::string::npos;
    const long port = digits ? std::strtol(typed->c_str(), nullptr, 10) : 0;
    if (port < 1 || port > 65535) {
      *typed = "31000";
    }
    return true;
  }
  return true;
}

}  // namespace

Menu::Menu(const Layout& layout, Env env, SettingsPort& settings, ActionsPort& actions)
    : layout_(layout), env_(std::move(env)), settings_(settings), actions_(actions) {
  OpenSection(0);
}

// --- where the player is ----------------------------------------------------

void Menu::OpenSection(int index) {
  section_ = index;
  const Page* page = nullptr;
  if (index >= 0 && index < static_cast<int>(layout_.sections.size())) {
    page = FindPage(layout_, layout_.sections[static_cast<size_t>(index)].page);
  }
  stack_.clear();
  stack_.push_back({page != nullptr ? page : &kNoPage, 0, 0});
}

std::vector<const Row*> Menu::Content() const {
  std::vector<const Row*> out;
  for (const Row& row : page().rows) {
    if (Visible(row, env_)) {
      out.push_back(&row);
    }
  }
  return out;
}

bool Menu::Changed(const char* setting) const {
  return setting != nullptr && settings_.Get(setting) != settings_.StartValue(setting);
}

bool Menu::PageNeedsRestart(const Page& page, int depth) const {
  for (const Row& row : page.rows) {
    if (!Visible(row, env_)) {
      continue;
    }
    if (row.kind == RowKind::kSubPage) {
      const Page* sub = row.page != nullptr ? FindPage(layout_, row.page) : nullptr;
      if (sub != nullptr && depth < 4 && PageNeedsRestart(*sub, depth + 1)) {
        return true;
      }
      continue;
    }
    if (!row.restart) {
      continue;
    }
    if (Changed(row.setting)) {
      return true;
    }
    for (const Option& option : row.options) {
      for (const Assign& assign : option.set) {
        if (Changed(assign.name)) {
          return true;
        }
      }
    }
  }
  return false;
}

bool Menu::SectionNeedsRestart(int section) const {
  if (section < 0 || section >= static_cast<int>(layout_.sections.size())) {
    return false;
  }
  const Page* root = FindPage(layout_, layout_.sections[static_cast<size_t>(section)].page);
  return root != nullptr && PageNeedsRestart(*root, 0);
}

bool Menu::RestartShown() const {
  return SectionNeedsRestart(section_);
}

bool Menu::restart_pending() const {
  for (int i = 0; i < static_cast<int>(layout_.sections.size()); ++i) {
    if (SectionNeedsRestart(i)) {
      return true;
    }
  }
  return false;
}

int Menu::RowCount() const {
  return static_cast<int>(Content().size()) + (RestartShown() ? 1 : 0);
}

int Menu::selected() const {
  const int lead = RestartShown() ? 1 : 0;
  const int count = static_cast<int>(Content().size());
  const int row = std::clamp(stack_.back().row, -lead, std::max(count - 1, 0));
  return row + lead;
}

int Menu::scroll_top() const {
  const int count = RowCount();
  const int at = selected();
  int top = stack_.back().top;
  top = std::min(top, at);
  top = std::max(top, at - (kVisibleRows - 1));
  return std::clamp(top, 0, std::max(0, count - kVisibleRows));
}

void Menu::KeepInView() {
  stack_.back().top = scroll_top();
}

void Menu::SetSelected(int index) {
  stack_.back().row = index - (RestartShown() ? 1 : 0);
  KeepInView();
}

const Row* Menu::SelectedRow() const {
  const int lead = RestartShown() ? 1 : 0;
  const int index = selected() - lead;
  if (index < 0) {
    return nullptr;
  }
  const std::vector<const Row*> content = Content();
  return index < static_cast<int>(content.size()) ? content[static_cast<size_t>(index)] : nullptr;
}

// --- what the rows show -----------------------------------------------------

int Menu::CurrentOption(const std::vector<OptionView>& options) const {
  for (size_t i = 0; i < options.size(); ++i) {
    bool match = !options[i].set.empty();
    for (const auto& [name, value] : options[i].set) {
      if (settings_.Get(name) != value) {
        match = false;
        break;
      }
    }
    if (match) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

// For a value that is not one of the choices: the choice closest to it, so
// that left or right from 1366 lands on 1280 and not on the far end.
int Menu::NearestOption(const std::vector<OptionView>& options) const {
  double current = 0;
  if (options.empty() || options[0].set.empty() ||
      !ParseNumber(settings_.Get(options[0].set[0].first), &current)) {
    return 0;
  }
  int best = 0;
  double best_gap = std::numeric_limits<double>::infinity();
  for (size_t i = 0; i < options.size(); ++i) {
    double value = 0;
    if (options[i].set.empty() || !ParseNumber(options[i].set[0].second, &value)) {
      continue;
    }
    const double gap = std::fabs(value - current);
    if (gap < best_gap) {
      best_gap = gap;
      best = static_cast<int>(i);
    }
  }
  return best;
}

// A saved value that is not one of the choices is shown as it is.
std::string Menu::Unlisted(const Row& row, const std::vector<OptionView>& options) const {
  std::string out;
  bool any = false;
  if (!options.empty() && !options[0].set.empty()) {
    for (const auto& [name, unused] : options[0].set) {
      const std::string value = settings_.Get(name);
      any = any || !value.empty();
      out += (out.empty() ? "" : " x ") + value;
    }
  } else if (row.setting != nullptr) {
    out = settings_.Get(row.setting);
    any = !out.empty();
  }
  return any ? out : std::string("CUSTOM");
}

double Menu::SliderValue(const Row& row) const {
  double value = 0;
  if (row.setting == nullptr || !ParseNumber(settings_.Get(row.setting), &value)) {
    value = 0;
  }
  return std::clamp(value, row.min, row.max);
}

RowView Menu::View(const Row& row, const Row* waiting) const {
  RowView view;
  view.row = &row;
  view.label = row.label;
  view.note = row.note;
  switch (row.kind) {
    case RowKind::kToggle:
      view.on = row.setting != nullptr && IsOn(settings_.Get(row.setting));
      view.value = view.on ? "ON" : "OFF";
      break;
    case RowKind::kChoice: {
      const std::vector<OptionView> options = OptionsFor(row, env_);
      const int current = CurrentOption(options);
      view.value = current >= 0 ? options[static_cast<size_t>(current)].label
                                : Unlisted(row, options);
      break;
    }
    case RowKind::kSlider: {
      const double value = SliderValue(row);
      view.value = FormatNumber(value, row.decimals);
      view.fraction = row.max > row.min ? (value - row.min) / (row.max - row.min) : 0;
      break;
    }
    case RowKind::kPadBind:
      view.value = &row == waiting ? std::string("PRESS A BUTTON")
                                   : (row.setting != nullptr ? settings_.Get(row.setting) : "");
      break;
    case RowKind::kKeyBind:
      view.value = &row == waiting ? std::string("PRESS A KEY")
                                   : (row.setting != nullptr ? settings_.Get(row.setting) : "");
      break;
    case RowKind::kText:
      view.value = row.setting != nullptr ? settings_.Get(row.setting) : "";
      break;
    case RowKind::kAction:
    case RowKind::kSubPage:
      break;
  }
  return view;
}

std::vector<RowView> Menu::rows() const {
  std::vector<RowView> out;
  if (RestartShown()) {
    RowView view;
    view.row = &kRestartRow;
    view.label = kRestartRow.label;
    view.note = kRestartRow.note;
    view.restart_row = true;
    out.push_back(std::move(view));
  }
  const Row* waiting =
      mode_ == Mode::kCapturePad || mode_ == Mode::kCaptureKey ? SelectedRow() : nullptr;
  for (const Row* row : Content()) {
    out.push_back(View(*row, waiting));
  }
  return out;
}

std::vector<std::string> Menu::list() const {
  std::vector<std::string> out;
  for (const OptionView& option : list_) {
    out.push_back(option.label);
  }
  return out;
}

int Menu::list_top() const {
  const int count = static_cast<int>(list_.size());
  int top = std::min(list_top_, list_selected_);
  top = std::max(top, list_selected_ - (kVisibleRows - 1));
  return std::clamp(top, 0, std::max(0, count - kVisibleRows));
}

// --- changing things --------------------------------------------------------

void Menu::SaveFor(const Row& row) {
  if (row.autosave) {
    settings_.Save();
  }
}

void Menu::Apply(const Row& row, const OptionView& option) {
  bool changed = false;
  for (const auto& [name, value] : option.set) {
    if (settings_.Get(name) != value) {
      settings_.Set(name, value);
      changed = true;
    }
  }
  if (changed) {
    SaveFor(row);
  }
}

void Menu::SetToggle(const Row& row, bool on) {
  if (row.setting == nullptr || IsOn(settings_.Get(row.setting)) == on) {
    return;
  }
  settings_.Set(row.setting, on ? "true" : "false");
  SaveFor(row);
}

void Menu::StepChoice(const Row& row, int direction) {
  const std::vector<OptionView> options = OptionsFor(row, env_);
  if (options.empty()) {
    return;
  }
  const int current = CurrentOption(options);
  const int next = current < 0 ? NearestOption(options) : current + direction;
  if (next < 0 || next >= static_cast<int>(options.size()) || next == current) {
    return;
  }
  Apply(row, options[static_cast<size_t>(next)]);
}

// Snaps to the row's step, keeps it in range and writes it. False if that is
// the value it already had.
bool Menu::WriteSlider(const Row& row, double value) {
  if (row.setting == nullptr) {
    return false;
  }
  if (row.step > 0) {
    value = row.min + std::round((value - row.min) / row.step) * row.step;
  }
  value = std::clamp(value, row.min, row.max);
  double current = 0;
  const double same = (row.step > 0 ? row.step : 1.0) * 1e-6;
  if (ParseNumber(settings_.Get(row.setting), &current) && std::fabs(current - value) < same) {
    return false;
  }
  settings_.Set(row.setting, FormatNumber(value, row.decimals));
  return true;
}

void Menu::Step(const Row& row, int direction) {
  switch (row.kind) {
    case RowKind::kToggle:
      SetToggle(row, direction > 0);
      break;
    case RowKind::kChoice:
      StepChoice(row, direction);
      break;
    case RowKind::kSlider:
      if (WriteSlider(row, SliderValue(row) + direction * row.step)) {
        SaveFor(row);
      }
      break;
    default:
      break;
  }
}

void Menu::Accept() {
  const Row* row = SelectedRow();
  if (row == nullptr) {
    if (RestartShown()) {
      actions_.Do(ActionId::kRestart);
    }
    return;
  }
  switch (row->kind) {
    case RowKind::kToggle:
      SetToggle(*row, row->setting == nullptr || !IsOn(settings_.Get(row->setting)));
      break;
    case RowKind::kChoice:
      list_ = OptionsFor(*row, env_);
      if (list_.empty()) {
        break;
      }
      list_selected_ = std::max(0, CurrentOption(list_));
      list_top_ = 0;
      list_top_ = list_top();
      mode_ = Mode::kList;
      break;
    case RowKind::kSlider:
      break;
    case RowKind::kAction:
      actions_.Do(row->action);
      break;
    case RowKind::kSubPage: {
      const Page* sub = row->page != nullptr ? FindPage(layout_, row->page) : nullptr;
      if (sub != nullptr) {
        stack_.push_back({sub, 0, 0});
      }
      break;
    }
    case RowKind::kPadBind:
      capture_elapsed_ = 0;
      mode_ = Mode::kCapturePad;
      break;
    case RowKind::kKeyBind:
      mode_ = Mode::kCaptureKey;
      break;
    case RowKind::kText:
      text_ = row->setting != nullptr ? settings_.Get(row->setting) : "";
      // A value saved by hand can be longer than the row lets anyone type; the
      // text box is given room for the row's limit and no more.
      if (row->max_len > 0 && text_.size() > static_cast<size_t>(row->max_len)) {
        text_.resize(static_cast<size_t>(row->max_len));
      }
      mode_ = Mode::kText;
      break;
  }
}

void Menu::Back() {
  if (stack_.size() > 1) {
    stack_.pop_back();
  } else {
    close_requested_ = true;
  }
}

void Menu::LeaveMode() {
  mode_ = Mode::kBrowse;
  list_.clear();
  text_.clear();
  capture_elapsed_ = 0;
}

void Menu::HandleList(Input input) {
  switch (input) {
    case Input::kUp:
      list_selected_ = std::max(0, list_selected_ - 1);
      break;
    case Input::kDown:
      list_selected_ = std::min(static_cast<int>(list_.size()) - 1, list_selected_ + 1);
      break;
    case Input::kAccept:
      PickOption(list_selected_);
      return;
    case Input::kBack:
      LeaveMode();
      return;
    case Input::kClose:
      LeaveMode();
      close_requested_ = true;
      return;
    default:
      return;
  }
  list_top_ = list_top();
}

void Menu::Handle(Input input, Device device) {
  last_device_ = device;
  switch (mode_) {
    case Mode::kCapturePad:
      if (device == Device::kPad) {
        return;  // the press belongs to the row that is waiting for it
      }
      [[fallthrough]];
    case Mode::kCaptureKey:
    case Mode::kText:
      if (input == Input::kBack) {
        LeaveMode();
      } else if (input == Input::kClose) {
        LeaveMode();
        close_requested_ = true;
      }
      return;
    case Mode::kList:
      HandleList(input);
      return;
    case Mode::kBrowse:
      break;
  }

  switch (input) {
    case Input::kUp:
      if (selected() > 0) {
        SetSelected(selected() - 1);
      }
      break;
    case Input::kDown:
      if (selected() < RowCount() - 1) {
        SetSelected(selected() + 1);
      }
      break;
    case Input::kLeft:
    case Input::kRight:
      if (const Row* row = SelectedRow()) {
        // The restart row may appear or go above the selected row; the
        // selection is kept by row, so it stays where the player left it.
        Step(*row, input == Input::kRight ? 1 : -1);
        KeepInView();
      }
      break;
    case Input::kAccept:
      Accept();
      KeepInView();
      break;
    case Input::kBack:
      Back();
      break;
    case Input::kPrevSection:
      if (section_ > 0) {
        OpenSection(section_ - 1);
      }
      break;
    case Input::kNextSection:
      if (section_ + 1 < static_cast<int>(layout_.sections.size())) {
        OpenSection(section_ + 1);
      }
      break;
    case Input::kClose:
      close_requested_ = true;
      break;
  }
}

void Menu::SelectSection(int index, Device device) {
  last_device_ = device;
  if (mode_ != Mode::kBrowse) {
    LeaveMode();
  }
  if (index < 0 || index >= static_cast<int>(layout_.sections.size())) {
    return;
  }
  OpenSection(index);
}

void Menu::ActivateRow(int row_index, Device device) {
  last_device_ = device;
  if (mode_ != Mode::kBrowse) {
    LeaveMode();  // a tap elsewhere puts the list, or the wait, away
    return;
  }
  if (row_index < 0 || row_index >= RowCount()) {
    return;
  }
  if (row_index == 0 && RestartShown() && restart_shown_for_ < kRestartGuardSeconds) {
    return;  // it has only just appeared, where the row that was tapped used to be
  }
  SetSelected(row_index);
  Accept();
  KeepInView();
}

void Menu::SetSliderFraction(int row_index, double fraction) {
  if (mode_ != Mode::kBrowse || row_index < 0 || row_index >= RowCount()) {
    return;
  }
  SetSelected(row_index);
  const Row* row = SelectedRow();
  if (row == nullptr || row->kind != RowKind::kSlider) {
    return;
  }
  if (!(fraction >= 0)) {
    fraction = 0;
  }
  fraction = std::min(fraction, 1.0);
  if (WriteSlider(*row, row->min + fraction * (row->max - row->min)) && row->autosave) {
    slider_unsaved_ = true;
  }
}

void Menu::ReleaseSlider() {
  if (slider_unsaved_) {
    slider_unsaved_ = false;
    settings_.Save();
  }
}

void Menu::PickOption(int option_index) {
  if (mode_ != Mode::kList) {
    return;
  }
  const Row* row = SelectedRow();
  if (row != nullptr && option_index >= 0 && option_index < static_cast<int>(list_.size())) {
    const OptionView picked = list_[static_cast<size_t>(option_index)];
    LeaveMode();
    Apply(*row, picked);
    KeepInView();
    return;
  }
  if (row == nullptr) {
    LeaveMode();
  }
}

void Menu::Scroll(int rows) {
  if (mode_ == Mode::kList) {
    const int items = static_cast<int>(list_.size());
    const int top = std::clamp(list_top() + rows, 0, std::max(0, items - kVisibleRows));
    const int last_in_view = std::min(items - 1, top + kVisibleRows - 1);
    list_selected_ = std::clamp(list_selected_, top, std::max(top, last_in_view));
    list_top_ = top;
    return;
  }
  if (mode_ != Mode::kBrowse) {
    return;
  }
  const int count = RowCount();
  const int top = std::clamp(scroll_top() + rows, 0, std::max(0, count - kVisibleRows));
  const int last_in_view = std::min(count - 1, top + kVisibleRows - 1);
  const int at = std::clamp(selected(), top, std::max(top, last_in_view));
  stack_.back().top = top;
  SetSelected(at);
}

void Menu::CapturePad(std::string_view source) {
  if (mode_ != Mode::kCapturePad) {
    return;
  }
  const Row* row = SelectedRow();
  LeaveMode();
  if (row != nullptr && row->setting != nullptr && !source.empty()) {
    actions_.AssignPad(row->setting, source);
  }
}

void Menu::CaptureKey(std::string_view key) {
  if (mode_ != Mode::kCaptureKey) {
    return;
  }
  const Row* row = SelectedRow();
  LeaveMode();
  if (row != nullptr && row->setting != nullptr && !key.empty()) {
    settings_.Set(row->setting, key);
    SaveFor(*row);
  }
}

void Menu::CommitText(std::string_view text) {
  if (mode_ != Mode::kText) {
    return;
  }
  const Row* row = SelectedRow();
  LeaveMode();
  if (row == nullptr || row->setting == nullptr) {
    return;
  }
  std::string typed = Trimmed(text);
  if (row->max_len > 0 && typed.size() > static_cast<size_t>(row->max_len)) {
    typed.resize(static_cast<size_t>(row->max_len));
  }
  if (!CheckText(*row, &typed) || settings_.Get(row->setting) == typed) {
    return;
  }
  settings_.Set(row->setting, typed);
  SaveFor(*row);
}

void Menu::Tick(double seconds) {
  restart_shown_for_ = RestartShown() ? restart_shown_for_ + seconds : 0;
  if (mode_ != Mode::kCapturePad) {
    return;
  }
  capture_elapsed_ += seconds;
  if (capture_elapsed_ >= kCaptureSeconds) {
    LeaveMode();  // nobody pressed anything
  }
}

}  // namespace ge::menu

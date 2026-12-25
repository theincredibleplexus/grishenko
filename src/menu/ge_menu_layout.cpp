// What goes where in the pause menu. See ge_menu_model.h.
//
// To add a setting to the menu, add a row to the page it belongs on. Labels
// are drawn in the display font, which has letters, digits, space, '*' and
// '+' only, so they carry no punctuation; notes can say anything.

#include "ge_menu_model.h"

#include <algorithm>
#include <cctype>
#include <string_view>

namespace ge::menu {
namespace {

// --- row builders -----------------------------------------------------------

constexpr Row Toggle(const char* id, const char* label, const char* setting, const char* note,
                     uint8_t show = kAll, bool restart = false) {
  Row r;
  r.id = id;
  r.label = label;
  r.note = note;
  r.kind = RowKind::kToggle;
  r.show = show;
  r.restart = restart;
  r.setting = setting;
  return r;
}

constexpr Row Choice(const char* id, const char* label, const char* setting,
                     std::span<const Option> options, const char* note, uint8_t show = kAll,
                     bool restart = false) {
  Row r;
  r.id = id;
  r.label = label;
  r.note = note;
  r.kind = RowKind::kChoice;
  r.show = show;
  r.restart = restart;
  r.setting = setting;
  r.options = options;
  return r;
}

constexpr Row Slider(const char* id, const char* label, const char* setting, double min, double max,
                     double step, int decimals, const char* note, uint8_t show = kAll,
                     bool autosave = true) {
  Row r;
  r.id = id;
  r.label = label;
  r.note = note;
  r.kind = RowKind::kSlider;
  r.show = show;
  r.autosave = autosave;
  r.setting = setting;
  r.min = min;
  r.max = max;
  r.step = step;
  r.decimals = decimals;
  return r;
}

constexpr Row Action(const char* id, const char* label, ActionId action, const char* note,
                     uint8_t show = kAll) {
  Row r;
  r.id = id;
  r.label = label;
  r.note = note;
  r.kind = RowKind::kAction;
  r.show = show;
  r.action = action;
  return r;
}

constexpr Row SubPage(const char* id, const char* label, const char* page, const char* note,
                      uint8_t show = kAll) {
  Row r;
  r.id = id;
  r.label = label;
  r.note = note;
  r.kind = RowKind::kSubPage;
  r.show = show;
  r.page = page;
  return r;
}

constexpr const char* kPadNote =
    "Choose this, then press the button to use for it. The two swap places. What it does in "
    "the game depends on the control style in the game's own options.";

constexpr Row PadBind(const char* id, const char* label, const char* setting) {
  Row r;
  r.id = id;
  r.label = label;
  r.note = kPadNote;
  r.kind = RowKind::kPadBind;
  r.setting = setting;
  return r;
}

constexpr Row KeyBind(const char* id, const char* label, const char* setting) {
  Row r;
  r.id = id;
  r.label = label;
  r.note = "Choose this, then press the key or mouse button to use. Escape cancels.";
  r.kind = RowKind::kKeyBind;
  r.show = kDesktop;
  r.setting = setting;
  return r;
}

constexpr Row Text(const char* id, const char* label, const char* setting, int max_len,
                   const char* note, uint8_t show = kAll, bool restart = false) {
  Row r;
  r.id = id;
  r.label = label;
  r.note = note;
  r.kind = RowKind::kText;
  r.show = show;
  r.restart = restart;
  r.setting = setting;
  r.max_len = max_len;
  return r;
}

// --- choices ----------------------------------------------------------------

constexpr Option kResolution[] = {
    {"1280 x 720", {{"window_width", "1280"}, {"window_height", "720"}}},
    {"1600 x 900", {{"window_width", "1600"}, {"window_height", "900"}}},
    {"1920 x 1080", {{"window_width", "1920"}, {"window_height", "1080"}}},
    {"2560 x 1440", {{"window_width", "2560"}, {"window_height", "1440"}}},
    {"3840 x 2160", {{"window_width", "3840"}, {"window_height", "2160"}}},
};

constexpr Option kSharpness[] = {
    {"x1", {{"resolution_scale", "1"}}},
    {"x2", {{"resolution_scale", "2"}}},
    {"x3", {{"resolution_scale", "3"}}},
};

// What a handheld really draws. On Android the window size changes nothing (the
// game draws 1280 x 720 whatever it says), so its resolution row is the scale,
// named by the size that comes out. Three times is left off: twice already
// runs an Odin 3 Portal at about 45 frames a second.
constexpr Option kDrawnAt[] = {
    {"1280 x 720", {{"resolution_scale", "1"}}},
    {"2560 x 1440", {{"resolution_scale", "2"}}},
};

constexpr Option kAntiAliasing[] = {
    {"OFF", {{"swap_post_effect", "none"}}},
    {"FXAA", {{"swap_post_effect", "fxaa"}}},
    {"FXAA EXTREME", {{"swap_post_effect", "fxaa_extreme"}}},
};

// The setting is the engine's own scale: 0 off, 3 is 4x, 4 is 8x, 5 is 16x.
constexpr Option kTextureSharpness[] = {
    {"OFF", {{"anisotropic_override", "0"}}},
    {"4x", {{"anisotropic_override", "3"}}},
    {"8x", {{"anisotropic_override", "4"}}},
    {"16x", {{"anisotropic_override", "5"}}},
};

constexpr Option kGraphicsApi[] = {
    {"AUTOMATIC", {{"gpu", "auto"}}},
    {"DIRECT3D 12", {{"gpu", "d3d12"}}},
    {"VULKAN", {{"gpu", "vulkan"}}},
};

constexpr Option kTouchShow[] = {
    {"AUTOMATIC", {{"ge_touch_controls", "auto"}}},
    {"ON", {{"ge_touch_controls", "on"}}},
    {"OFF", {{"ge_touch_controls", "off"}}},
};

constexpr Option kRumbleWith[] = {
    {"AUTOMATIC", {{"ge_rumble_with", "auto"}}},
    {"CONTROLLER", {{"ge_rumble_with", "controller"}}},
    {"THIS DEVICE", {{"ge_rumble_with", "device"}}},
};

constexpr Option kGyroWhen[] = {
    {"OFF", {{"ge_gyro_aim", "off"}}},
    {"ALWAYS", {{"ge_gyro_aim", "always"}}},
    {"WHILE AIMING", {{"ge_gyro_aim", "aiming"}}},
};

constexpr Option kTouchLook[] = {
    {"STICK", {{"ge_touch_look_mode", "stick"}}},
    {"SWIPE", {{"ge_touch_look_mode", "swipe"}}},
};

// --- pages ------------------------------------------------------------------

constexpr const char* kLookNote = "Changes show at once. Choose Save look to keep them.";

constexpr Row kSoundRows[] = {
    Slider("sound.volume", "VOLUME", "audio_volume", 0, 100, 5, 0,
           "How loud the game is. The game's own music and effects levels are in its options "
           "screen."),
};

constexpr Row kPictureRows[] = {
    Choice("picture.resolution", "RESOLUTION", "window_width", kResolution,
           "The size of the game's window and picture. Needs a restart.", kDesktop, true),
    Choice("picture.sharpness", "SHARPNESS", "resolution_scale", kSharpness,
           "Draws the picture at 2 or 3 times the resolution, then shrinks it. Much heavier. "
           "Needs a restart.",
           kDesktop, true),
    Choice("picture.drawn", "RESOLUTION", "resolution_scale", kDrawnAt,
           "The size the game is drawn at before it is fitted to the screen. The larger is "
           "sharper, far heavier and runs hot. Needs a restart.",
           kAndroid, true),
    Toggle("picture.heat", "LOWER RESOLUTION WHEN HOT", "ge_heat_step_down",
           "If the device stays hot at the larger resolution, the game goes back to 1280 x 720 "
           "from its next start and says so.",
           kAndroid),
    Choice("picture.antialiasing", "ANTI ALIASING", "swap_post_effect", kAntiAliasing,
           "Smooths jagged edges. Applies at once."),
    Choice("picture.textures", "TEXTURE SHARPNESS", "anisotropic_override", kTextureSharpness,
           "Keeps floors and walls sharp into the distance. Applies at once."),
    Choice("picture.refresh", "SCREEN REFRESH", "android_refresh_hz", {},
           "How often the screen redraws. The game itself runs at 60 at most. Needs a restart.",
           kAndroid, true),
    Choice("picture.style", "PICTURE STYLE", "@picture_style", {},
           "A ready-made look. Off shows the picture as the game drew it."),
    SubPage("picture.adjust_open", "ADJUST PICTURE", "picture.adjust",
            "Brightness, contrast, colour and more."),
    Toggle("picture.framerate", "SHOW FRAME RATE", "ge_fps_overlay",
           "Shows how many frames a second the game is making."),
    Toggle("picture.second_screen", "WEAPON MENU ON SECOND SCREEN", "ge_ds_weapon_menu",
           "Shows the weapon list on the second screen.", kAll | kSecondScreen),
    Toggle("picture.fullscreen", "FULLSCREEN", "fullscreen", "Fills the whole screen.", kDesktop),
    Choice("picture.api", "GRAPHICS API", "gpu", kGraphicsApi,
           "How the picture is drawn. Automatic is right for almost everyone. Needs a restart.",
           kDesktop, true),
};

constexpr Row kAdjustRows[] = {
    Toggle("picture.adjust.on", "PICTURE ADJUSTMENTS", "postfx_enabled",
           "Turns everything on this page on or off."),
    Slider("picture.adjust.brightness", "BRIGHTNESS", "postfx_brightness", -1, 1, 0.05, 2, kLookNote,
           kAll, false),
    Slider("picture.adjust.contrast", "CONTRAST", "postfx_contrast", 0, 2, 0.05, 2, kLookNote, kAll,
           false),
    Slider("picture.adjust.saturation", "SATURATION", "postfx_saturation", 0, 2, 0.05, 2, kLookNote,
           kAll, false),
    Slider("picture.adjust.vibrance", "VIBRANCE", "postfx_vibrance", -1, 1, 0.05, 2, kLookNote, kAll,
           false),
    Slider("picture.adjust.temperature", "TEMPERATURE", "postfx_temperature", -1, 1, 0.05, 2,
           kLookNote, kAll, false),
    Slider("picture.adjust.gamma", "GAMMA", "postfx_gamma", 0.3, 3, 0.05, 2, kLookNote, kAll, false),
    Slider("picture.adjust.tint_r", "TINT RED", "postfx_tint_r", 0, 1, 0.05, 2, kLookNote, kAll,
           false),
    Slider("picture.adjust.tint_g", "TINT GREEN", "postfx_tint_g", 0, 1, 0.05, 2, kLookNote, kAll,
           false),
    Slider("picture.adjust.tint_b", "TINT BLUE", "postfx_tint_b", 0, 1, 0.05, 2, kLookNote, kAll,
           false),
    Slider("picture.adjust.tint", "TINT STRENGTH", "postfx_tint", 0, 1, 0.05, 2, kLookNote, kAll,
           false),
    Slider("picture.adjust.vignette", "VIGNETTE", "postfx_vignette", 0, 1, 0.05, 2, kLookNote, kAll,
           false),
    Slider("picture.adjust.scanlines", "SCANLINES", "postfx_scanlines", 0, 1, 0.05, 2, kLookNote,
           kAll, false),
    Action("picture.adjust.save", "SAVE LOOK", ActionId::kSaveLook,
           "Keeps these adjustments for next time."),
    Action("picture.adjust.reset", "RESET LOOK", ActionId::kResetLook,
           "Puts every adjustment back and turns them off."),
};

constexpr Row kControlsRows[] = {
    SubPage("controls.pad_open", "BUTTON LAYOUT", "controls.pad", "Choose which button does what."),
    SubPage("controls.sticks_open", "STICKS", "controls.sticks",
            "How the two sticks feel: speed, curve, dead zone."),
    SubPage("controls.rumble_open", "RUMBLE", "controls.rumble",
            "The shake of a shot or a hit: on or off, how strong, and what shakes."),
    SubPage("controls.gyro_open", "GYRO AIMING", "controls.gyro",
            "Aim by turning the device itself.", kAndroid | kGyro),
    Toggle("controls.wheel", "HOLD Y FOR WEAPON WHEEL", "ge_weapon_wheel",
           "Hold the weapon button to see what you carry, point with the left stick and let go. "
           "A quick press still gives the next weapon."),
    SubPage("controls.touch_open", "TOUCH CONTROLS", "controls.touch",
            "The buttons and sticks drawn on the screen.", kAndroid),
    Toggle("controls.players", "A PLAYER FOR EACH CONTROLLER", "input_player_per_controller",
           "For split screen: each controller that is used plays a player of its own, up to "
           "four. Off, every controller plays player 1.",
           kAndroid),
    Toggle("controls.mouselook", "MOUSE LOOK", "ge_mouselook_enable",
           "Look around with the mouse. The controller still works.", kDesktop),
    Slider("controls.mouse_sens", "MOUSE SENSITIVITY", "ge_mouse_sens", 0.05, 20, 0.05, 2,
           "How far the view turns for a given mouse movement.", kDesktop),
    Slider("controls.mouse_smooth", "MOUSE SMOOTHING", "ge_mouse_smooth", 0, 0.9, 0.05, 2,
           "Evens out small mouse movements. Higher is smoother and a little slower to respond.",
           kDesktop),
    SubPage("controls.keys_open", "KEYBOARD KEYS", "controls.keys", "Choose which key does what.",
            kDesktop),
};

constexpr Row kPadRows[] = {
    PadBind("controls.pad.a", "A", "ge_pad_a"),
    PadBind("controls.pad.b", "B", "ge_pad_b"),
    PadBind("controls.pad.x", "X", "ge_pad_x"),
    PadBind("controls.pad.y", "Y", "ge_pad_y"),
    PadBind("controls.pad.lb", "LEFT BUMPER", "ge_pad_lb"),
    PadBind("controls.pad.rb", "RIGHT BUMPER", "ge_pad_rb"),
    PadBind("controls.pad.l3", "LEFT STICK PRESS", "ge_pad_l3"),
    PadBind("controls.pad.r3", "RIGHT STICK PRESS", "ge_pad_r3"),
    PadBind("controls.pad.start", "START", "ge_pad_start"),
    PadBind("controls.pad.back", "SELECT", "ge_pad_back"),
    PadBind("controls.pad.dup", "D PAD UP", "ge_pad_dup"),
    PadBind("controls.pad.ddown", "D PAD DOWN", "ge_pad_ddown"),
    PadBind("controls.pad.dleft", "D PAD LEFT", "ge_pad_dleft"),
    PadBind("controls.pad.dright", "D PAD RIGHT", "ge_pad_dright"),
    PadBind("controls.pad.lt", "LEFT TRIGGER", "ge_pad_lt"),
    PadBind("controls.pad.rt", "RIGHT TRIGGER", "ge_pad_rt"),
    Action("controls.pad.reset", "RESET CONTROLS", ActionId::kResetPad,
           "Puts every controller button back where it started."),
};

// Named by the stick, not by what it does: which stick looks and which moves
// is the game's own choice of control style.
constexpr Row kStickRows[] = {
    Slider("controls.sticks.right_speed", "RIGHT STICK SPEED", "ge_stick_right_speed", 0.5, 2, 0.05,
           2, "How far a push goes. 1.00 is the stick as it is; higher turns faster."),
    Slider("controls.sticks.right_curve", "RIGHT STICK CURVE", "ge_stick_right_curve", 1, 3, 0.1, 1,
           "1.0 is even. Higher makes small movements finer; a full push stays a full push."),
    Slider("controls.sticks.right_dead_zone", "RIGHT STICK DEAD ZONE", "ge_stick_right_dead_zone",
           0, 0.4, 0.02, 2, "How far the stick moves before it counts. Raise it if the view drifts."),
    Slider("controls.sticks.left_dead_zone", "LEFT STICK DEAD ZONE", "ge_stick_left_dead_zone", 0,
           0.4, 0.02, 2, "How far the stick moves before it counts. Raise it if you drift."),
    Toggle("controls.sticks.right_invert", "INVERT RIGHT STICK", "ge_stick_right_invert",
           "Swaps up and down on the right stick."),
};

constexpr Row kRumbleRows[] = {
    Toggle("controls.rumble.on", "RUMBLE", "ge_rumble", "The shake of a shot or a hit."),
    Slider("controls.rumble.strength", "STRENGTH", "ge_rumble_strength", 0, 200, 10, 0,
           "100 is what the game asks for."),
    Choice("controls.rumble.with", "RUMBLE WITH", "ge_rumble_with", kRumbleWith,
           "Automatic uses the controller's own motors if it has them, else this device's.",
           kAndroid),
};

constexpr Row kGyroRows[] = {
    Choice("controls.gyro.when", "GYRO AIMING", "ge_gyro_aim", kGyroWhen,
           "Turn the device to aim: all the time, or only while the aim button is held.",
           kAndroid | kGyro),
    Slider("controls.gyro.speed", "SPEED", "ge_gyro_speed", 0.2, 4, 0.1, 1,
           "1.0 turns the view as far as you turn the device.", kAndroid | kGyro),
    Toggle("controls.gyro.invert_turn", "INVERT TURN", "ge_gyro_invert_turn",
           "Swaps left and right.", kAndroid | kGyro),
    Toggle("controls.gyro.invert_tilt", "INVERT TILT", "ge_gyro_invert_tilt",
           "Swaps up and down.", kAndroid | kGyro),
};

constexpr Row kTouchRows[] = {
    Choice("controls.touch.show", "SHOW", "ge_touch_controls", kTouchShow,
           "Automatic shows them only when no controller is connected.", kAndroid),
    Choice("controls.touch.look", "LOOK WITH", "ge_touch_look_mode", kTouchLook,
           "A stick under your thumb, or a swipe across the screen.", kAndroid),
    Slider("controls.touch.speed", "LOOK SPEED", "ge_touch_look_sens", 0.1, 8, 0.1, 1,
           "How fast the view turns.", kAndroid),
    Slider("controls.touch.opacity", "OPACITY", "ge_touch_opacity", 0.1, 1, 0.05, 2,
           "How solid the on-screen controls look.", kAndroid),
};

// Same order as the controller rows the keys stand in for. The right stick
// (look) is the mouse, so it has no keys.
constexpr Row kKeyRows[] = {
    KeyBind("controls.keys.mv_up", "MOVE FORWARD", "ge_key_mv_up"),
    KeyBind("controls.keys.mv_down", "MOVE BACK", "ge_key_mv_down"),
    KeyBind("controls.keys.mv_left", "MOVE LEFT", "ge_key_mv_left"),
    KeyBind("controls.keys.mv_right", "MOVE RIGHT", "ge_key_mv_right"),
    KeyBind("controls.keys.a", "A", "ge_key_a"),
    KeyBind("controls.keys.b", "B", "ge_key_b"),
    KeyBind("controls.keys.x", "X", "ge_key_x"),
    KeyBind("controls.keys.y", "Y", "ge_key_y"),
    KeyBind("controls.keys.lt", "LEFT TRIGGER", "ge_key_lt"),
    KeyBind("controls.keys.rt", "RIGHT TRIGGER", "ge_key_rt"),
    KeyBind("controls.keys.lb", "LEFT BUMPER", "ge_key_lb"),
    KeyBind("controls.keys.rb", "RIGHT BUMPER", "ge_key_rb"),
    KeyBind("controls.keys.l3", "LEFT STICK PRESS", "ge_key_l3"),
    KeyBind("controls.keys.r3", "RIGHT STICK PRESS", "ge_key_r3"),
    KeyBind("controls.keys.dup", "D PAD UP", "ge_key_dup"),
    KeyBind("controls.keys.ddown", "D PAD DOWN", "ge_key_ddown"),
    KeyBind("controls.keys.dleft", "D PAD LEFT", "ge_key_dleft"),
    KeyBind("controls.keys.dright", "D PAD RIGHT", "ge_key_dright"),
    KeyBind("controls.keys.start", "START", "ge_key_start"),
    KeyBind("controls.keys.back", "SELECT", "ge_key_back"),
};

constexpr Row kGameRows[] = {
    Action("game.resume", "RESUME", ActionId::kResume, "Back to the game."),
    Action("game.checkpoint_save", "SAVE CHECKPOINT", ActionId::kSaveCheckpoint,
           "Keeps the mission as it stands now, to come back to until you start another mission "
           "or quit."),
    Action("game.checkpoint_load", "LOAD CHECKPOINT", ActionId::kLoadCheckpoint,
           "Goes back to the checkpoint you saved in this mission."),
    SubPage("game.online_open", "ONLINE PLAY", "game.online",
            "Play with friends over a shared server.", kDesktop),
    SubPage("game.files_open", "SCREENSHOT AND FILES", "game.files",
            "A screenshot, your saved games and the game folder.", kAndroid),
    SubPage("game.advanced_open", "ADVANCED", "game.advanced",
            "Frame pacing and measurements. Leave these alone unless something is wrong."),
    Action("game.quit", "QUIT GAME", ActionId::kQuit, "Closes the game."),
};

constexpr Row kOnlineRows[] = {
    Toggle("game.online.on", "ONLINE PLAY", "ge_online_enable",
           "One person runs the server and shares its address. Everyone enters the same address "
           "here. Needs a restart.",
           kDesktop, true),
    Text("game.online.name", "NAME", "ge_username", 15,
         "Shown to other players. Up to 15 characters. Needs a restart.", kDesktop, true),
    Text("game.online.server", "SERVER", "ge_online_server", 63,
         "An IP address or a host name. Needs a restart.", kDesktop, true),
    Text("game.online.port", "SERVER PORT", "ge_online_port", 5,
         "Must match the port the host started the server with. Needs a restart.", kDesktop, true),
};

// Only on Android, where two of its three rows close the game for another of
// the app's screens. Elsewhere the screenshot row heads the advanced page.
constexpr Row kFilesRows[] = {
    Action("game.files.screenshot", "SAVE A SCREENSHOT", ActionId::kScreenshot,
           "Saves the game's picture as it stands, without this menu over it.", kAndroid),
    Action("game.files.saves", "EXPORT OR IMPORT SAVES", ActionId::kSaves,
           "Closes the game and opens the saved games screen.", kAndroid),
    Action("game.files.change_folder", "CHANGE GAME FOLDER", ActionId::kChangeFolder,
           "Closes the game and asks where your game files are.", kAndroid),
};

constexpr Row kAdvancedRows[] = {
    Action("game.advanced.screenshot", "SAVE A SCREENSHOT", ActionId::kScreenshot,
           "Saves the game's picture as it stands, without this menu over it.", kDesktop),
    Action("game.advanced.share_logs", "SHARE LOGS", ActionId::kShareLogs,
           "Packs the logs and settings, without your online name or server, and asks where to "
           "send them.",
           kAndroid),
    Toggle("game.advanced.pause_menu", "PAUSE WITH THIS MENU", "ge_pause_menu",
           "The game stands still while this menu is open. Never during online play."),
    Toggle("game.advanced.pause_away", "PAUSE WHEN YOU LEAVE", "ge_pause_away",
           "The game stands still when you go to the home screen or the screen turns off, and "
           "this menu is waiting when you come back.",
           kAndroid),
    Toggle("game.advanced.vsync", "V SYNC", "vsync",
           "Matches frames to the screen to stop tearing."),
    Toggle("game.advanced.calm_wait", "REST BETWEEN FRAMES", "ge_calm_wait",
           "While it waits for each picture the game sleeps in short steps instead of keeping "
           "a processor core busy. Less heat, longer battery, the same picture."),
    Slider("game.advanced.gpu_throttle", "GPU THROTTLE", "ge_gpu_throttle_us", 0, 500, 10, 0,
           "Microseconds the picture worker rests between batches. Raise it if the picture "
           "freezes; higher adds a little delay. 0 is off."),
    Toggle("game.advanced.stages", "STAGE BREAKDOWN", "ge_fps_detail",
           "Adds timing bars for each stage to the frame rate readout."),
    Toggle("game.advanced.perf_file", "RECORD PERFORMANCE FILE", "@perf_file",
           "Writes timings for every frame to ge_perf.csv beside the log. This session only."),
    Action("game.advanced.reset_benchmark", "RESET BENCHMARK", ActionId::kResetBenchmark,
           "Starts the frame rate averages again."),
};

constexpr Page kPages[] = {
    {"sound", "SOUND", kSoundRows},
    {"picture", "PICTURE", kPictureRows},
    {"picture.adjust", "ADJUST PICTURE", kAdjustRows},
    {"controls", "CONTROLS", kControlsRows},
    {"controls.pad", "BUTTON LAYOUT", kPadRows},
    {"controls.sticks", "STICKS", kStickRows},
    {"controls.rumble", "RUMBLE", kRumbleRows},
    {"controls.gyro", "GYRO AIMING", kGyroRows},
    {"controls.touch", "TOUCH CONTROLS", kTouchRows},
    {"controls.keys", "KEYBOARD KEYS", kKeyRows},
    {"game", "GAME", kGameRows},
    {"game.online", "ONLINE PLAY", kOnlineRows},
    {"game.files", "SCREENSHOT AND FILES", kFilesRows},
    {"game.advanced", "ADVANCED", kAdvancedRows},
};

constexpr Section kSections[] = {
    {"SOUND", "sound"},
    {"PICTURE", "picture"},
    {"CONTROLS", "controls"},
    {"GAME", "game"},
};

std::string Upper(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  return out;
}

}  // namespace

const Layout& DefaultLayout() {
  static const Layout layout{kSections, kPages};
  return layout;
}

const Page* FindPage(const Layout& layout, std::string_view id) {
  for (const Page& page : layout.pages) {
    if (id == page.id) {
      return &page;
    }
  }
  return nullptr;
}

bool Visible(const Row& row, const Env& env) {
  const uint8_t platform = env.android ? kAndroid : kDesktop;
  if ((row.show & platform) == 0) {
    return false;
  }
  if ((row.show & kSecondScreen) != 0 && !env.second_screen) {
    return false;
  }
  if ((row.show & kGyro) != 0 && !env.gyro) {
    return false;
  }
  if (!env.missing_settings.empty()) {
    const auto missing = [&env](const char* name) {
      return name != nullptr && std::find(env.missing_settings.begin(), env.missing_settings.end(),
                                          std::string_view(name)) != env.missing_settings.end();
    };
    if (missing(row.setting)) {
      return false;
    }
    for (const Option& option : row.options) {
      for (const Assign& assign : option.set) {
        if (missing(assign.name)) {
          return false;
        }
      }
    }
  }
  return true;
}

std::vector<OptionView> OptionsFor(const Row& row, const Env& env) {
  std::vector<OptionView> out;
  if (row.kind != RowKind::kChoice || row.setting == nullptr) {
    return out;
  }
  if (!row.options.empty()) {
    for (const Option& option : row.options) {
      OptionView view;
      view.label = option.label;
      for (const Assign& assign : option.set) {
        if (assign.name != nullptr) {
          view.set.emplace_back(assign.name, assign.value);
        }
      }
      out.push_back(std::move(view));
    }
    return out;
  }
  const std::string_view setting = row.setting;
  if (setting == "android_refresh_hz") {
    out.push_back({"AUTOMATIC", {{row.setting, "0"}}});
    for (int hz : env.refresh_rates) {
      out.push_back({std::to_string(hz) + " Hz", {{row.setting, std::to_string(hz)}}});
    }
  } else if (setting == "@picture_style") {
    for (size_t i = 0; i < env.picture_styles.size(); ++i) {
      out.push_back({Upper(env.picture_styles[i]), {{row.setting, std::to_string(i)}}});
    }
  }
  return out;
}

std::vector<std::string> RestartSettings(const Layout& layout) {
  std::vector<std::string> out;
  const auto add = [&out](const char* name) {
    if (name != nullptr && *name != '\0' &&
        std::find(out.begin(), out.end(), std::string_view(name)) == out.end()) {
      out.emplace_back(name);
    }
  };
  for (const Page& page : layout.pages) {
    for (const Row& row : page.rows) {
      if (!row.restart) {
        continue;
      }
      add(row.setting);
      for (const Option& option : row.options) {
        for (const Assign& assign : option.set) {
          add(assign.name);
        }
      }
    }
  }
  return out;
}

bool DisplayFontCovers(std::string_view text) {
  for (const char c : text) {
    const bool letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    const bool digit = c >= '0' && c <= '9';
    if (!letter && !digit && c != ' ' && c != '*' && c != '+') {
      return false;
    }
  }
  return true;
}

}  // namespace ge::menu

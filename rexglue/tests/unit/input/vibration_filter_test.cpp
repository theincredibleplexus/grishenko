// A game can have a say in every rumble request before a controller gets it:
// to turn it down, or off.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include <rex/input/input_system.h>

using namespace rex;

namespace {

using Asked = std::vector<std::pair<uint16_t, uint16_t>>;

// A controller that only writes down the rumble it is given.
class RecordingDriver : public rex::input::InputDriver {
 public:
  explicit RecordingDriver(Asked* given) : InputDriver(nullptr, 0), given_(given) {}

  X_STATUS Setup() override { return X_STATUS_SUCCESS; }
  X_RESULT GetCapabilities(uint32_t, uint32_t, rex::input::X_INPUT_CAPABILITIES*) override {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }
  X_RESULT GetState(uint32_t, rex::input::X_INPUT_STATE*) override {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }
  X_RESULT SetState(uint32_t, rex::input::X_INPUT_VIBRATION* vibration) override {
    if (!vibration) {
      return X_ERROR_SUCCESS;
    }
    given_->emplace_back(static_cast<uint16_t>(vibration->left_motor_speed),
                         static_cast<uint16_t>(vibration->right_motor_speed));
    return X_ERROR_SUCCESS;
  }
  X_RESULT GetKeystroke(uint32_t, uint32_t, rex::input::X_INPUT_KEYSTROKE*) override {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }

 private:
  Asked* given_;
};

uint32_t g_filter_user = 99;

bool Halve(uint32_t user_index, rex::input::X_INPUT_VIBRATION* vibration) {
  g_filter_user = user_index;
  vibration->left_motor_speed = static_cast<uint16_t>(vibration->left_motor_speed / 2);
  vibration->right_motor_speed = static_cast<uint16_t>(vibration->right_motor_speed / 2);
  return false;  // the controllers still get it
}

Asked g_taken;

// A game that makes the rumble itself, by some means of its own.
bool TakeOver(uint32_t, rex::input::X_INPUT_VIBRATION* vibration) {
  g_taken.emplace_back(static_cast<uint16_t>(vibration->left_motor_speed),
                       static_cast<uint16_t>(vibration->right_motor_speed));
  return true;
}

// Puts the filter back to none however a test ends.
struct FilterGuard {
  ~FilterGuard() { rex::input::SetVibrationFilter(nullptr); }
};

}  // namespace

TEST_CASE("input: with no filter, rumble reaches the controller as asked", "[input][rumble]") {
  FilterGuard guard;
  rex::input::SetVibrationFilter(nullptr);
  Asked given;
  rex::input::InputSystem input(nullptr);
  input.AddDriver(std::make_unique<RecordingDriver>(&given));

  rex::input::X_INPUT_VIBRATION asked{};
  asked.left_motor_speed = 40000;
  asked.right_motor_speed = 1000;
  CHECK(input.SetState(0, &asked) == X_ERROR_SUCCESS);
  REQUIRE(given.size() == 1);
  CHECK(given[0].first == 40000);
  CHECK(given[0].second == 1000);
}

TEST_CASE("input: a filter changes what the controller gets, not what the caller holds",
          "[input][rumble]") {
  FilterGuard guard;
  rex::input::SetVibrationFilter(&Halve);
  Asked given;
  rex::input::InputSystem input(nullptr);
  input.AddDriver(std::make_unique<RecordingDriver>(&given));

  rex::input::X_INPUT_VIBRATION asked{};
  asked.left_motor_speed = 40000;
  asked.right_motor_speed = 1000;
  g_filter_user = 99;
  CHECK(input.SetState(2, &asked) == X_ERROR_SUCCESS);
  REQUIRE(given.size() == 1);
  CHECK(given[0].first == 20000);
  CHECK(given[0].second == 500);
  CHECK(g_filter_user == 2);
  // The caller's own copy is the game's memory: it is left as it was.
  CHECK(static_cast<uint16_t>(asked.left_motor_speed) == 40000);
  CHECK(static_cast<uint16_t>(asked.right_motor_speed) == 1000);
}

TEST_CASE("input: a filter that deals with a request keeps it from the controllers",
          "[input][rumble]") {
  FilterGuard guard;
  rex::input::SetVibrationFilter(&TakeOver);
  g_taken.clear();
  Asked given;
  rex::input::InputSystem input(nullptr);
  input.AddDriver(std::make_unique<RecordingDriver>(&given));

  rex::input::X_INPUT_VIBRATION asked{};
  asked.left_motor_speed = 123;
  asked.right_motor_speed = 456;
  CHECK(input.SetState(0, &asked) == X_ERROR_SUCCESS);
  CHECK(given.empty());
  REQUIRE(g_taken.size() == 1);
  CHECK(g_taken[0].first == 123);
  CHECK(g_taken[0].second == 456);
}

TEST_CASE("input: a request with nothing in it is passed on as it is", "[input][rumble]") {
  FilterGuard guard;
  rex::input::SetVibrationFilter(&Halve);
  Asked given;
  rex::input::InputSystem input(nullptr);
  input.AddDriver(std::make_unique<RecordingDriver>(&given));
  g_filter_user = 99;
  CHECK(input.SetState(0, nullptr) == X_ERROR_SUCCESS);
  CHECK(g_filter_user == 99);  // nothing to filter
  CHECK(given.empty());
}

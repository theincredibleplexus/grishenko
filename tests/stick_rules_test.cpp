// The rules for how a stick's push is reshaped before the game sees it.

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>

#include "ge_stick_rules.h"

using ge::sticks::Feel;
using ge::sticks::Shape;
using ge::sticks::Stick;

namespace {

constexpr int kFull = 32767;

double Length(Stick s) { return std::hypot(static_cast<double>(s.x), static_cast<double>(s.y)); }

}  // namespace

TEST_CASE("sticks: with nothing changed the stick reaches the game as it is", "[sticks]") {
  const Feel untouched;
  CHECK(ge::sticks::Untouched(untouched));
  for (const Stick in : {Stick{0, 0}, Stick{1, -1}, Stick{12345, -23456}, Stick{32767, 32767},
                         Stick{-32768, -32768}, Stick{-32768, 32767}, Stick{300, 0}}) {
    const Stick out = Shape(in, untouched);
    CHECK(out.x == in.x);
    CHECK(out.y == in.y);
  }
}

TEST_CASE("sticks: a push inside the dead zone is no push", "[sticks]") {
  Feel feel;
  feel.dead_zone = 0.20f;
  CHECK_FALSE(ge::sticks::Untouched(feel));
  for (const Stick in : {Stick{0, 0}, Stick{3000, 0}, Stick{0, -6000}, Stick{4000, 4000},
                         Stick{-4500, 4500}}) {
    const Stick out = Shape(in, feel);
    CHECK(out.x == 0);
    CHECK(out.y == 0);
  }
}

TEST_CASE("sticks: past the dead zone the push starts from nothing, without a jump", "[sticks]") {
  Feel feel;
  feel.dead_zone = 0.20f;
  // 21% of the way: one part in eighty of what is left.
  const Stick out = Shape(Stick{static_cast<int16_t>(kFull * 21 / 100), 0}, feel);
  CHECK(out.x > 0);
  CHECK(out.x < kFull * 2 / 100);
  CHECK(out.y == 0);
}

TEST_CASE("sticks: a full push is still a full push with a dead zone", "[sticks]") {
  Feel feel;
  feel.dead_zone = 0.30f;
  CHECK(Shape(Stick{kFull, 0}, feel).x == kFull);
  CHECK(Shape(Stick{0, -kFull}, feel).y == -kFull);
  CHECK(Shape(Stick{-32768, 0}, feel).x <= -kFull);
}

TEST_CASE("sticks: the direction of a push is kept", "[sticks]") {
  Feel feel;
  feel.dead_zone = 0.15f;
  feel.curve = 2.0f;
  feel.speed = 0.8f;
  const Stick in{12000, -20000};
  const Stick out = Shape(in, feel);
  const double before = std::atan2(static_cast<double>(in.y), static_cast<double>(in.x));
  const double after = std::atan2(static_cast<double>(out.y), static_cast<double>(out.x));
  CHECK(std::abs(before - after) < 0.002);
  CHECK(Length(out) < Length(in));
}

TEST_CASE("sticks: speed scales the push and never passes the end of the range", "[sticks]") {
  Feel fast;
  fast.speed = 2.0f;
  CHECK(std::abs(Shape(Stick{8000, 0}, fast).x - 16000) <= 2);
  CHECK(Shape(Stick{20000, 0}, fast).x == kFull);
  CHECK(Shape(Stick{-20000, 0}, fast).x == -kFull);
  CHECK(Shape(Stick{0, 30000}, fast).y == kFull);

  Feel slow;
  slow.speed = 0.5f;
  CHECK(std::abs(Shape(Stick{kFull, 0}, slow).x - kFull / 2) <= 2);
}

TEST_CASE("sticks: a curve makes small pushes finer and leaves a full push alone", "[sticks]") {
  Feel feel;
  feel.curve = 2.0f;
  // Half way becomes a quarter.
  CHECK(std::abs(Shape(Stick{kFull / 2, 0}, feel).x - kFull / 4) <= 3);
  CHECK(Shape(Stick{kFull, 0}, feel).x == kFull);
  CHECK(Shape(Stick{0, -kFull}, feel).y == -kFull);
}

TEST_CASE("sticks: more push never gives less", "[sticks]") {
  Feel feel;
  feel.dead_zone = 0.12f;
  feel.curve = 1.6f;
  feel.speed = 1.3f;
  int last = 0;
  for (int push = 0; push <= kFull; push += 257) {
    const int out = Shape(Stick{static_cast<int16_t>(push), 0}, feel).x;
    CHECK(out >= last);
    last = out;
  }
  CHECK(last == kFull);
}

TEST_CASE("sticks: turning up and down over swaps only that", "[sticks]") {
  Feel feel;
  feel.invert_y = true;
  CHECK_FALSE(ge::sticks::Untouched(feel));
  const Stick out = Shape(Stick{1234, -5678}, feel);
  CHECK(out.x == 1234);
  CHECK(out.y == 5678);
  // The far end of the range has no opposite number; it must not wrap round.
  CHECK(Shape(Stick{0, -32768}, feel).y == kFull);
  CHECK(Shape(Stick{0, kFull}, feel).y == -kFull);
}

TEST_CASE("sticks: a stick pushed into a corner stays a corner", "[sticks]") {
  // A square gate reports more than a full push on the diagonal. The game got
  // both ends of the range before; it still does.
  Feel feel;
  feel.dead_zone = 0.10f;
  const Stick out = Shape(Stick{kFull, kFull}, feel);
  CHECK(out.x == kFull);
  CHECK(out.y == kFull);
  const Stick other = Shape(Stick{-32768, kFull}, feel);
  CHECK(other.x <= -kFull);
  CHECK(other.y == kFull);
}

TEST_CASE("sticks: settings out of range are brought back into it", "[sticks]") {
  Feel silly;
  silly.dead_zone = 5.0f;  // would leave nothing to push
  silly.speed = -3.0f;
  silly.curve = 0.0f;
  const Stick full = Shape(Stick{kFull, 0}, silly);
  CHECK(full.x > 0);  // a full push still does something
  const Stick none = Shape(Stick{0, 0}, silly);
  CHECK(none.x == 0);
  CHECK(none.y == 0);

  Feel negative;
  negative.dead_zone = -1.0f;
  CHECK(Shape(Stick{500, 0}, negative).x == 500);
}

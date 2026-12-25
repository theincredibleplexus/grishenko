// Players 2 to 4 of a split-screen game. A title only lets a player in who is
// signed in, and the only profile there is belongs to player 1: the others
// are signed in as guests once their controller has been seen.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>

#include <rex/system/xam/guest_players.h>

using rex::system::xam::GuestPlayers;

TEST_CASE("guests: nobody is a guest until a controller is seen", "[guests]") {
  GuestPlayers guests;
  for (uint32_t player = 0; player < GuestPlayers::kPlayers; ++player) {
    CHECK_FALSE(guests.IsGuest(player));
  }
  // Player 1 has the profile and is always signed in.
  CHECK(guests.SignedIn() == 0b0001u);
}

TEST_CASE("guests: a controller for player 2 signs player 2 in, and says so once", "[guests]") {
  GuestPlayers guests;
  CHECK(guests.Seen(/*wanted=*/true, 1, /*connected=*/true));
  CHECK(guests.IsGuest(1));
  CHECK_FALSE(guests.IsGuest(2));
  CHECK(guests.SignedIn() == 0b0011u);

  // The title looks at every controller on every frame: only a change is news.
  CHECK_FALSE(guests.Seen(true, 1, true));
  CHECK_FALSE(guests.Seen(true, 2, false));
  CHECK(guests.SignedIn() == 0b0011u);

  CHECK(guests.Seen(true, 3, true));
  CHECK(guests.SignedIn() == 0b1011u);
}

TEST_CASE("guests: player 1 is never a guest", "[guests]") {
  GuestPlayers guests;
  CHECK_FALSE(guests.Seen(true, 0, true));
  CHECK_FALSE(guests.IsGuest(0));
  CHECK(guests.SignedIn() == 0b0001u);
}

TEST_CASE("guests: a guest stays signed in when the controller goes away", "[guests]") {
  // A controller that falls asleep or runs flat in a match is a controller to
  // reconnect, not a player who left.
  GuestPlayers guests;
  REQUIRE(guests.Seen(true, 1, true));
  CHECK_FALSE(guests.Seen(true, 1, false));
  CHECK(guests.IsGuest(1));
  CHECK(guests.SignedIn() == 0b0011u);
  CHECK_FALSE(guests.Seen(true, 1, true));
}

TEST_CASE("guests: there are none while the setting is off", "[guests]") {
  GuestPlayers guests;
  CHECK_FALSE(guests.Seen(/*wanted=*/false, 1, true));
  CHECK_FALSE(guests.IsGuest(1));
  CHECK(guests.SignedIn() == 0b0001u);
}

TEST_CASE("guests: turning the setting off signs every guest out, and says so once", "[guests]") {
  GuestPlayers guests;
  REQUIRE(guests.Seen(true, 1, true));
  REQUIRE(guests.Seen(true, 3, true));

  // Whichever controller the title looks at next brings the news.
  CHECK(guests.Seen(/*wanted=*/false, 0, true));
  CHECK_FALSE(guests.IsGuest(1));
  CHECK_FALSE(guests.IsGuest(3));
  CHECK(guests.SignedIn() == 0b0001u);
  CHECK_FALSE(guests.Seen(false, 1, true));

  // And on again: the controllers that are there sign their players back in.
  CHECK(guests.Seen(true, 1, true));
  CHECK(guests.SignedIn() == 0b0011u);
}

TEST_CASE("guests: there is no fifth player", "[guests]") {
  GuestPlayers guests;
  CHECK_FALSE(guests.Seen(true, 4, true));
  CHECK_FALSE(guests.Seen(true, 0xFF, true));
  CHECK_FALSE(guests.IsGuest(4));
  CHECK_FALSE(guests.IsGuest(0xFF));
  CHECK(guests.SignedIn() == 0b0001u);
}

TEST_CASE("guests: each has a name and an offline id of their own", "[guests]") {
  CHECK(GuestPlayers::Name(1) == "Player 2");
  CHECK(GuestPlayers::Name(2) == "Player 3");
  CHECK(GuestPlayers::Name(3) == "Player 4");
  // A gamertag field holds 15 characters and its end.
  CHECK(GuestPlayers::Name(3).size() <= 15);

  const uint64_t two = GuestPlayers::Xuid(1);
  const uint64_t three = GuestPlayers::Xuid(2);
  const uint64_t four = GuestPlayers::Xuid(3);
  CHECK(two != three);
  CHECK(two != four);
  CHECK(three != four);
  // The top four bits of an id say what kind it is: 0xE is a profile that
  // lives on the console only.
  CHECK((two >> 60) == 0xEu);
  CHECK((three >> 60) == 0xEu);
  CHECK((four >> 60) == 0xEu);
}

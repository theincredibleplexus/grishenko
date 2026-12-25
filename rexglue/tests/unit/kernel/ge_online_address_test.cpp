// Where the online client looks for its server: what the player typed, made
// into a host and a port.

#include <catch2/catch_test_macros.hpp>

#include "kernel/xam/ge_online_address.h"

using rex::kernel::xam::geonline::ParseServer;

TEST_CASE("online server: a host alone takes the port setting", "[online]") {
  auto a = ParseServer("play.example.net", 2721);
  CHECK(a.host == "play.example.net");
  CHECK(a.port == 2721);

  a = ParseServer("192.168.1.50", 31000);
  CHECK(a.host == "192.168.1.50");
  CHECK(a.port == 31000);
}

TEST_CASE("online server: a port typed after the host wins over the setting", "[online]") {
  auto a = ParseServer("abcd.ply.gg:2721", 31000);
  CHECK(a.host == "abcd.ply.gg");
  CHECK(a.port == 2721);
}

TEST_CASE("online server: a port setting that cannot be a port means the usual one", "[online]") {
  for (int bad : {0, -5, 65536, 700000}) {
    CAPTURE(bad);
    CHECK(ParseServer("example.net", bad).port == 31000);
  }
  CHECK(ParseServer("example.net", 1).port == 1);
  CHECK(ParseServer("example.net", 65535).port == 65535);
}

TEST_CASE("online server: a typed port that cannot be one is dropped and the host kept",
          "[online]") {
  for (const char* typed : {"example.net:", "example.net:abc", "example.net:0",
                            "example.net:65536", "example.net:-4"}) {
    CAPTURE(typed);
    auto a = ParseServer(typed, 2000);
    CHECK(a.host == "example.net");
    CHECK(a.port == 2000);
  }
}

// A touch keyboard likes to leave a space behind a word it completed.
TEST_CASE("online server: spaces around what was typed are not part of the address",
          "[online]") {
  auto a = ParseServer("  play.example.net ", 31000);
  CHECK(a.host == "play.example.net");
  CHECK(a.port == 31000);

  a = ParseServer("play.example.net : 2721\n", 31000);
  CHECK(a.host == "play.example.net");
  CHECK(a.port == 2721);
}

TEST_CASE("online server: nothing typed gives no host", "[online]") {
  auto a = ParseServer("", 31000);
  CHECK(a.host.empty());
  CHECK(a.port == 31000);
  CHECK(ParseServer("   ", 31000).host.empty());
}

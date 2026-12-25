// What the online play screen saved, as the game reads it when it starts.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "ge_online_file.h"

using ge::onlinefile::Parse;
using ge::onlinefile::Setting;

namespace {

std::string ValueOf(const std::vector<Setting>& got, const std::string& name) {
  for (const Setting& s : got) {
    if (s.name == name) return s.value;
  }
  return "(absent)";
}

}  // namespace

TEST_CASE("online file: the screen's three settings are read", "[onlinefile]") {
  const std::vector<Setting> got = Parse(
      "ge_online_enable=true\nge_username=Operative 7\nge_online_server=play.example.net:2721\n");
  REQUIRE(got.size() == 3);
  CHECK(got[0] == Setting{"ge_online_enable", "true"});
  CHECK(got[1] == Setting{"ge_username", "Operative 7"});
  CHECK(got[2] == Setting{"ge_online_server", "play.example.net:2721"});
}

TEST_CASE("online file: an empty file changes nothing", "[onlinefile]") {
  CHECK(Parse("").empty());
  CHECK(Parse("\n\n# nothing here\n").empty());
}

// The file is for the online play screen and nothing else: a line for any
// other setting of the game is not this file's to change.
TEST_CASE("online file: nothing else in the file is taken as a setting", "[onlinefile]") {
  const std::vector<Setting> got = Parse(
      "vsync=false\nlog_level=trace\ngame_data_root=/sdcard/elsewhere\nge_online_port=9\n"
      "ge_online_enable=false\nresolution_scale=3\n");
  REQUIRE(got.size() == 1);
  CHECK(got[0] == Setting{"ge_online_enable", "false"});
}

TEST_CASE("online file: spaces, comments, blank lines and Windows line ends are allowed",
          "[onlinefile]") {
  const std::vector<Setting> got = Parse(
      "# written by hand\r\n\r\n  ge_online_enable = TRUE \r\n\tge_username =  Bravo\t\r\n"
      "ge_online_server=host.example.org   # the club's\r\nnot a setting\r\n=nothing\r\n");
  REQUIRE(got.size() == 3);
  CHECK(ValueOf(got, "ge_online_enable") == "true");
  CHECK(ValueOf(got, "ge_username") == "Bravo");
  CHECK(ValueOf(got, "ge_online_server") == "host.example.org");
}

TEST_CASE("online file: on or off is true or false and nothing else", "[onlinefile]") {
  CHECK(ValueOf(Parse("ge_online_enable=False\n"), "ge_online_enable") == "false");
  for (const char* bad : {"yes", "1", "on", "", "true false"}) {
    INFO(bad);
    CHECK(Parse(std::string("ge_online_enable=") + bad + "\n").empty());
  }
}

// What the screen itself would never save is not passed on to the game: a
// name the game's lettering cannot show, or one too long for its lobby.
TEST_CASE("online file: a name is letters, numbers and spaces, fifteen at most", "[onlinefile]") {
  CHECK(ValueOf(Parse("ge_username=abcdefghijklmno\n"), "ge_username") == "abcdefghijklmno");
  for (const char* bad : {"abcdefghijklmnop", "", "Bond-007", "a\tb", "Jos\xC3\xA9", "x\x01y"}) {
    INFO(bad);
    CHECK(Parse(std::string("ge_username=") + bad + "\n").empty());
  }
}

TEST_CASE("online file: a server is one word an address can be, sixty-three at most",
          "[onlinefile]") {
  const std::string longest(63, 'a');
  CHECK(ValueOf(Parse("ge_online_server=" + longest + "\n"), "ge_online_server") == longest);
  CHECK(ValueOf(Parse("ge_online_server=192.168.1.50:31000\n"), "ge_online_server") ==
        "192.168.1.50:31000");
  CHECK(ValueOf(Parse("ge_online_server=my-host_2.example.net\n"), "ge_online_server") ==
        "my-host_2.example.net");
  for (const std::string& bad :
       {std::string(64, 'a'), std::string(""), std::string("two words"), std::string("a/b"),
        std::string("a;b"), std::string("a\"b")}) {
    INFO(bad);
    CHECK(Parse("ge_online_server=" + bad + "\n").empty());
  }
}

TEST_CASE("online file: a setting given twice keeps the last that can be used", "[onlinefile]") {
  const std::vector<Setting> got = Parse(
      "ge_username=First\nge_online_enable=true\nge_username=Second\nge_username=not/usable\n");
  REQUIRE(got.size() == 2);
  CHECK(ValueOf(got, "ge_username") == "Second");
  CHECK(ValueOf(got, "ge_online_enable") == "true");
}

// Whatever the file holds, the settings come out in one fixed order, so the
// log of what was applied reads the same from run to run.
TEST_CASE("online file: the settings come out in a fixed order", "[onlinefile]") {
  const std::vector<Setting> got =
      Parse("ge_online_server=h.example\nge_username=Zed\nge_online_enable=true\n");
  REQUIRE(got.size() == 3);
  CHECK(got[0].name == "ge_online_enable");
  CHECK(got[1].name == "ge_username");
  CHECK(got[2].name == "ge_online_server");
}

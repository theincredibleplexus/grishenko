// The game names socket options and control codes the way the console does
// (the Winsock numbers). Linux and Android number them differently.

#include <catch2/catch_test_macros.hpp>

#include <rex/net/guest_socket_names.h>

using rex::net::LinuxIoctl;
using rex::net::LinuxSockOpt;

TEST_CASE("guest sockets: the options a game sets are known by their Linux numbers",
          "[online]") {
  // SOL_SOCKET is 0xFFFF to the game and 1 on Linux.
  auto reuse = LinuxSockOpt(0xFFFF, 0x0004);
  REQUIRE(reuse);
  CHECK(reuse->level == 1);
  CHECK(reuse->name == 2);  // SO_REUSEADDR

  auto broadcast = LinuxSockOpt(0xFFFF, 0x0020);
  REQUIRE(broadcast);
  CHECK(broadcast->level == 1);
  CHECK(broadcast->name == 6);  // SO_BROADCAST

  auto keepalive = LinuxSockOpt(0xFFFF, 0x0008);
  REQUIRE(keepalive);
  CHECK(keepalive->name == 9);

  auto sndbuf = LinuxSockOpt(0xFFFF, 0x1001);
  REQUIRE(sndbuf);
  CHECK(sndbuf->name == 7);

  auto rcvbuf = LinuxSockOpt(0xFFFF, 0x1002);
  REQUIRE(rcvbuf);
  CHECK(rcvbuf->name == 8);

  // TCP_NODELAY has the same numbers on both.
  auto nodelay = LinuxSockOpt(6, 1);
  REQUIRE(nodelay);
  CHECK(nodelay->level == 6);
  CHECK(nodelay->name == 1);
}

TEST_CASE("guest sockets: an option with no Linux twin is not guessed at", "[online]") {
  CHECK_FALSE(LinuxSockOpt(0xFFFF, 0x0080));      // SO_LINGER: the value is laid out differently
  CHECK_FALSE(LinuxSockOpt(0xFFFF, 0xFFFFFFFB));  // SO_EXCLUSIVEADDRUSE
  CHECK_FALSE(LinuxSockOpt(0xFFFF, 0x7777));
  CHECK_FALSE(LinuxSockOpt(0, 4));                // IP level: numbered differently, not mapped
  CHECK_FALSE(LinuxSockOpt(1, 6));                // already Linux numbers: not what a game sends
}

TEST_CASE("guest sockets: the control codes a game sends are known by their Linux numbers",
          "[online]") {
  auto nonblocking = LinuxIoctl(0x8004667E);  // FIONBIO
  REQUIRE(nonblocking);
  CHECK(*nonblocking == 0x5421);

  auto waiting = LinuxIoctl(0x4004667F);  // FIONREAD
  REQUIRE(waiting);
  CHECK(*waiting == 0x541B);

  CHECK_FALSE(LinuxIoctl(0x12345678));
}

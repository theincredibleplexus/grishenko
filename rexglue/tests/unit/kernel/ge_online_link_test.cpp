// The online client's line to its server: one UDP socket, the same on every
// system the game runs on. Checked against a server on this machine.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <cstring>

#include "kernel/xam/ge_online_link.h"

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
using TestSocket = SOCKET;
using socklen_t = int;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using TestSocket = int;
#define closesocket close
#endif

using rex::kernel::xam::geonline::RelayLink;

namespace {

// A server on this machine's own address, on whatever port is free.
struct LocalServer {
  TestSocket s;
  uint16_t port = 0;

  LocalServer() {
#if defined(_WIN32)
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in me{};
    me.sin_family = AF_INET;
    me.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(bind(s, reinterpret_cast<sockaddr*>(&me), sizeof(me)) == 0);
    socklen_t len = sizeof(me);
    REQUIRE(getsockname(s, reinterpret_cast<sockaddr*>(&me), &len) == 0);
    port = ntohs(me.sin_port);
#if defined(_WIN32)
    DWORD wait_ms = 3000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&wait_ms),
               sizeof(wait_ms));
#else
    timeval wait{3, 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
#endif
  }
  ~LocalServer() { closesocket(s); }

  // What arrives next and who sent it (-1 if nothing does within three seconds).
  int Next(char* buf, int cap, sockaddr_in* from) {
    socklen_t len = sizeof(*from);
    return static_cast<int>(recvfrom(s, buf, cap, 0, reinterpret_cast<sockaddr*>(from), &len));
  }
  void Answer(const sockaddr_in& to, const char* data, int len) {
    sendto(s, data, len, 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
  }
};

}  // namespace

TEST_CASE("online link: what is sent arrives, and the answer comes back", "[online]") {
  LocalServer server;
  RelayLink link;
  REQUIRE(link.Open("127.0.0.1", server.port));
  CHECK(link.is_open());
  CHECK(link.looked_up());

  REQUIRE(link.Send("ping", 4));
  char got[64] = {};
  sockaddr_in from{};
  REQUIRE(server.Next(got, sizeof(got), &from) == 4);
  CHECK(std::memcmp(got, "ping", 4) == 0);

  server.Answer(from, "pong!", 5);
  char back[64] = {};
  REQUIRE(link.Receive(back, sizeof(back), 2000) == 5);
  CHECK(std::memcmp(back, "pong!", 5) == 0);
}

TEST_CASE("online link: nothing waiting is not an error, and does not wait for ever",
          "[online]") {
  LocalServer server;
  RelayLink link;
  REQUIRE(link.Open("127.0.0.1", server.port));
  char buf[16];
  auto before = std::chrono::steady_clock::now();
  CHECK(link.Receive(buf, sizeof(buf), 60) == 0);
  auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - before)
                    .count();
  CHECK(waited >= 40);
  CHECK(waited < 1500);
  CHECK(link.is_open());
}

TEST_CASE("online link: a closed link sends nothing and says it is closed", "[online]") {
  LocalServer server;
  RelayLink link;
  char buf[16];
  CHECK_FALSE(link.is_open());
  CHECK_FALSE(link.Send("x", 1));
  CHECK(link.Receive(buf, sizeof(buf), 10) == -1);

  REQUIRE(link.Open("127.0.0.1", server.port));
  link.Close();
  CHECK_FALSE(link.is_open());
  CHECK_FALSE(link.Send("x", 1));
  CHECK(link.Receive(buf, sizeof(buf), 10) == -1);
  link.Close();  // twice is harmless
}

TEST_CASE("online link: no host means this machine", "[online]") {
  LocalServer server;
  RelayLink link;
  REQUIRE(link.Open("", server.port));
  REQUIRE(link.Send("hi", 2));
  char got[8] = {};
  sockaddr_in from{};
  CHECK(server.Next(got, sizeof(got), &from) == 2);
}

// A server with nothing behind the port answers "nobody here"; that must not
// read as the link having gone, or the client would stop for a late server.
TEST_CASE("online link: a server that is not there yet does not close the link", "[online]") {
  uint16_t dead_port;
  {
    LocalServer gone;
    dead_port = gone.port;
  }
  RelayLink link;
  REQUIRE(link.Open("127.0.0.1", dead_port));
  char buf[16];
  for (int i = 0; i < 3; ++i) {
    link.Send("anyone?", 7);
    CHECK(link.Receive(buf, sizeof(buf), 30) >= 0);
  }
  CHECK(link.is_open());
}

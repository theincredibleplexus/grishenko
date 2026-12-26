// GoldenEye recomp -- the online client's line to its server. See ge_online_link.h.

#include "ge_online_link.h"

#include <rex/platform.h>

#include <chrono>
#include <thread>

#if REX_PLATFORM_WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace rex::kernel::xam::geonline {

namespace {

#if REX_PLATFORM_WIN32
using NativeSocket = SOCKET;
int LastError() {
  return WSAGetLastError();
}
void CloseNative(NativeSocket s) {
  closesocket(s);
}
bool Valid(NativeSocket s) {
  return s != INVALID_SOCKET;
}
#else
using NativeSocket = int;
int LastError() {
  return errno;
}
void CloseNative(NativeSocket s) {
  close(s);
}
bool Valid(NativeSocket s) {
  return s >= 0;
}
#endif

}  // namespace

RelayLink::~RelayLink() {
  Close();
}

bool RelayLink::Open(const std::string& host, uint16_t port) {
  Close();
#if REX_PLATFORM_WIN32
  // The game starts Winsock itself before it uses the network; this keeps the
  // link whole on its own. Starting it twice is counted, not an error.
  WSADATA wsa;
  WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
  NativeSocket s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (!Valid(s)) {
    last_error_ = LastError();
    return false;
  }
  sockaddr_in server{};
  server.sin_family = AF_INET;
  server.sin_port = htons(port);
  server.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  looked_up_ = true;
  if (!host.empty()) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* found = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &found) == 0 && found) {
      server.sin_addr = reinterpret_cast<sockaddr_in*>(found->ai_addr)->sin_addr;
      freeaddrinfo(found);
    } else {
      looked_up_ = false;
    }
  }
  if (connect(s, reinterpret_cast<sockaddr*>(&server), sizeof(server)) != 0) {
    last_error_ = LastError();
    CloseNative(s);
    return false;
  }
  socket_.store(static_cast<intptr_t>(s));
  return true;
}

bool RelayLink::Send(const void* data, size_t len) {
  intptr_t s = socket_.load();
  if (s == kNone) {
    return false;
  }
  auto sent =
      send(static_cast<NativeSocket>(s), static_cast<const char*>(data), static_cast<int>(len), 0);
  return sent == static_cast<decltype(sent)>(len);
}

int RelayLink::Receive(void* buf, size_t cap, int timeout_ms) {
  intptr_t handle = socket_.load();
  if (handle == kNone) {
    return -1;
  }
  NativeSocket s = static_cast<NativeSocket>(handle);
  fd_set readable;
  FD_ZERO(&readable);
  FD_SET(s, &readable);
  timeval wait{};
  wait.tv_sec = timeout_ms / 1000;
  wait.tv_usec = (timeout_ms % 1000) * 1000;
  // The first argument is ignored by Winsock and is "highest descriptor + 1"
  // everywhere else.
  int ready = select(static_cast<int>(s) + 1, &readable, nullptr, nullptr, &wait);
  if (ready == 0) {
    return 0;
  }
  if (ready > 0) {
    auto n = recv(s, static_cast<char*>(buf), static_cast<int>(cap), 0);
    if (n > 0) {
      return static_cast<int>(n);
    }
  }
  if (socket_.load() == kNone) {
    return -1;
  }
  // An error on a line that is still open: most often the system passing on
  // "nothing is listening there" for something sent earlier. The server may
  // simply not be up yet, so this is "nothing came" -- after a breath, so a
  // run of such answers cannot spin.
  std::this_thread::sleep_for(std::chrono::milliseconds(10));
  return 0;
}

void RelayLink::Close() {
  intptr_t s = socket_.exchange(kNone);
  if (s != kNone) {
    CloseNative(static_cast<NativeSocket>(s));
  }
}

}  // namespace rex::kernel::xam::geonline

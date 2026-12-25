// GoldenEye recomp -- the online client's line to its server.
//
// One UDP socket pointed at the matchmaker/relay, written once for every
// system the game runs on (Winsock on Windows, BSD sockets elsewhere).

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace rex::kernel::xam::geonline {

class RelayLink {
 public:
  RelayLink() = default;
  ~RelayLink();
  RelayLink(const RelayLink&) = delete;
  RelayLink& operator=(const RelayLink&) = delete;

  // Points a new socket at host:port. `host` is a name or an IPv4 address;
  // empty, or a name that cannot be looked up, means this machine (see
  // looked_up). False if the system gave no socket -- on Android that is what
  // an app without the INTERNET permission gets.
  bool Open(const std::string& host, uint16_t port);

  bool is_open() const { return socket_.load() != kNone; }
  // False if the host's name could not be looked up and this machine was
  // used in its place.
  bool looked_up() const { return looked_up_; }
  // The system's error number from the last failed Open.
  int last_error() const { return last_error_; }

  // True if the whole datagram went out.
  bool Send(const void* data, size_t len);

  // Waits up to timeout_ms for a datagram. Its size; 0 if none came (a server
  // that is not there yet counts as none); -1 if the link is closed.
  int Receive(void* buf, size_t cap, int timeout_ms);

  // Safe to call twice. Call it once nothing is inside Receive any more: a
  // closed socket's number can be handed out again by the system.
  void Close();

 private:
  static constexpr intptr_t kNone = -1;
  std::atomic<intptr_t> socket_{kNone};
  bool looked_up_ = true;
  int last_error_ = 0;
};

}  // namespace rex::kernel::xam::geonline

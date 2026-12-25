// GoldenEye recomp -- where the online client looks for its server.

#pragma once

#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

#include "ge_online_protocol.h"

namespace rex::kernel::xam::geonline {

struct ServerAddress {
  std::string host;  // a name or an IPv4 address; empty = this machine
  uint16_t port;
};

namespace detail {
inline std::string_view Trimmed(std::string_view s) {
  const char* spaces = " \t\r\n";
  auto first = s.find_first_not_of(spaces);
  if (first == std::string_view::npos) {
    return {};
  }
  return s.substr(first, s.find_last_not_of(spaces) - first + 1);
}
}  // namespace detail

// What the player typed for the server -- "host" or "host:port", for example a
// playit.gg tunnel "abcd.ply.gg:2721" -- and the port setting, as the address
// to look up. A port after the colon wins over the setting; a setting that
// cannot be a port means the usual one (31000). Spaces around either part are
// dropped: a touch keyboard leaves them behind.
inline ServerAddress ParseServer(std::string_view typed, int port_setting) {
  ServerAddress out;
  out.port = (port_setting > 0 && port_setting < 65536) ? static_cast<uint16_t>(port_setting)
                                                        : kServerPort;
  std::string_view host = detail::Trimmed(typed);
  auto colon = host.rfind(':');
  if (colon != std::string_view::npos) {
    std::string tail(detail::Trimmed(host.substr(colon + 1)));
    int p = std::atoi(tail.c_str());
    if (p > 0 && p < 65536) {
      out.port = static_cast<uint16_t>(p);
    }
    host = detail::Trimmed(host.substr(0, colon));
  }
  out.host = std::string(host);
  return out;
}

}  // namespace rex::kernel::xam::geonline

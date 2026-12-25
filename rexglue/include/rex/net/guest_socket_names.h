/**
 * @file        net/guest_socket_names.h
 * @brief       The console's socket option and control numbers, as Linux numbers
 *
 * A game names socket options and control codes the way the console does,
 * which is the way Winsock does. Windows takes those numbers as they are;
 * Linux and Android number the same things differently, so there the game's
 * calls failed one and all until they were translated.
 *
 * The Linux numbers are written out here (not taken from the system headers)
 * so the table can be tested on any machine; socket_posix.cpp checks them
 * against the real headers when it is built for Linux.
 */
#pragma once

#include <cstdint>
#include <optional>

namespace rex::net {

struct HostSockOpt {
  int level;
  int name;
};

// The Linux level and name for a Winsock socket option whose value is a plain
// number or switch. Nothing for an option Linux has no twin for, or whose value
// is laid out differently (SO_LINGER): those are not guessed at.
inline std::optional<HostSockOpt> LinuxSockOpt(uint32_t winsock_level, uint32_t winsock_name) {
  constexpr uint32_t kWinsockSolSocket = 0xFFFF;
  constexpr uint32_t kTcp = 6;
  constexpr int kLinuxSolSocket = 1;
  if (winsock_level == kWinsockSolSocket) {
    switch (winsock_name) {
      case 0x0004:  // SO_REUSEADDR
        return HostSockOpt{kLinuxSolSocket, 2};
      case 0x0008:  // SO_KEEPALIVE
        return HostSockOpt{kLinuxSolSocket, 9};
      case 0x0020:  // SO_BROADCAST
        return HostSockOpt{kLinuxSolSocket, 6};
      case 0x1001:  // SO_SNDBUF
        return HostSockOpt{kLinuxSolSocket, 7};
      case 0x1002:  // SO_RCVBUF
        return HostSockOpt{kLinuxSolSocket, 8};
      default:
        return std::nullopt;
    }
  }
  if (winsock_level == kTcp && winsock_name == 1) {  // TCP_NODELAY, the same on both
    return HostSockOpt{6, 1};
  }
  return std::nullopt;
}

// The Linux request number for a Winsock socket control code.
inline std::optional<unsigned long> LinuxIoctl(uint32_t winsock_cmd) {
  switch (winsock_cmd) {
    case 0x8004667E:  // FIONBIO: blocking on or off
      return 0x5421ul;
    case 0x4004667F:  // FIONREAD: bytes waiting
      return 0x541Bul;
    default:
      return std::nullopt;
  }
}

}  // namespace rex::net

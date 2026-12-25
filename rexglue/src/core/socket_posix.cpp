#include <rex/net/guest_socket_names.h>
#include <rex/net/socket.h>
#include <rex/platform.h>

static_assert(REX_PLATFORM_LINUX || REX_PLATFORM_MAC, "This file is POSIX-only");

#include <cerrno>
#include <cstdint>

#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#if REX_PLATFORM_LINUX
// guest_socket_names.h writes the Linux numbers out so it can be tested on any
// machine; this is where they are held against the real ones.
static_assert(SOL_SOCKET == 1 && SO_REUSEADDR == 2 && SO_BROADCAST == 6 && SO_SNDBUF == 7 &&
                  SO_RCVBUF == 8 && SO_KEEPALIVE == 9,
              "guest_socket_names.h: socket option numbers differ on this system");
static_assert(IPPROTO_TCP == 6 && TCP_NODELAY == 1,
              "guest_socket_names.h: TCP option numbers differ on this system");
static_assert(FIONBIO == 0x5421 && FIONREAD == 0x541B,
              "guest_socket_names.h: socket control numbers differ on this system");
#endif

namespace rex::net {

int socket_close(SocketHandle handle) {
  return close(static_cast<int>(handle));
}

// `cmd` is the console's (Winsock's) control code and `arg` points at the
// game's 32-bit value, which the game keeps high byte first.
int socket_ioctl(SocketHandle handle, uint32_t cmd, uint8_t* arg) {
#if REX_PLATFORM_LINUX
  auto request = LinuxIoctl(cmd);
  if (!request || !arg) {
    errno = EINVAL;
    return -1;
  }
  if (*request == FIONBIO) {
    int on = (arg[0] | arg[1] | arg[2] | arg[3]) != 0;
    return ioctl(static_cast<int>(handle), FIONBIO, &on);
  }
  int waiting = 0;
  int ret = ioctl(static_cast<int>(handle), static_cast<int>(*request), &waiting);
  if (ret == 0) {
    auto v = static_cast<uint32_t>(waiting);
    arg[0] = static_cast<uint8_t>(v >> 24);
    arg[1] = static_cast<uint8_t>(v >> 16);
    arg[2] = static_cast<uint8_t>(v >> 8);
    arg[3] = static_cast<uint8_t>(v);
  }
  return ret;
#else
  return ioctl(static_cast<int>(handle), cmd, arg);
#endif
}

}  // namespace rex::net

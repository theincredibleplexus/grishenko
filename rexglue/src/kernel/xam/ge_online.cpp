// GoldenEye recomp — online multiplayer client. See ge_online.h.

#include "ge_online.h"
#include "ge_online_address.h"
#include "ge_online_protocol.h"

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/xsocket.h>

#include <chrono>
#include <cstring>
#include <random>
#include <string>

REXCVAR_DEFINE_BOOL(ge_online_enable, false, "Online",
                    "Route GoldenEye System Link multiplayer through the matchmaker/relay "
                    "(online play). Off = normal behaviour.")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_STRING(ge_online_server, "127.0.0.1", "Online",
                      "Matchmaker/relay server address: an IP or hostname (e.g. your public "
                      "server). 127.0.0.1 = localhost.");

REXCVAR_DEFINE_INT32(ge_online_port, rex::kernel::xam::geonline::kServerPort, "Online",
                     "Matchmaker/relay server UDP port (default 31000). Must match the port the "
                     "host started the server with. A 'host:port' typed into ge_online_server "
                     "overrides this.");

namespace rex::kernel::xam {

using namespace geonline;

OnlineClient& OnlineClient::Get() {
  static OnlineClient instance;
  return instance;
}

bool OnlineClient::Enabled() { return REXCVAR_GET(ge_online_enable); }

OnlineClient::~OnlineClient() { Shutdown(); }

uint32_t OnlineClient::virtual_ip() {
  std::lock_guard<std::mutex> lock(mutex_);
  return virtual_ip_;
}

static void FillHeader(MsgHeader& h, MsgType type) {
  h.magic = kMagic;
  h.version = kProtocolVersion;
  h.type = static_cast<uint8_t>(type);
}

void OnlineClient::EnsureStarted() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (started_) {
      return;
    }
    // The configured server: "host" or "host:port" (an IP or a name, e.g. a
    // playit.gg tunnel "xxxx.ply.gg:2721"). Default 127.0.0.1 and port 31000
    // for play on one machine.
    ServerAddress server =
        ParseServer(REXCVAR_GET(ge_online_server), REXCVAR_GET(ge_online_port));
    REXLOG_INFO("[ge-online] server {}:{}", server.host, server.port);
    if (!link_.Open(server.host, server.port)) {
      REXLOG_ERROR("[ge-online] no line to the server could be opened: system error {}",
                   link_.last_error());
      return;
    }
    if (!link_.looked_up()) {
      REXLOG_ERROR("[ge-online] could not resolve server '{}', using loopback", server.host);
    }
    // Only has to differ between the instances one server sees.
    session_id_ = (static_cast<uint64_t>(std::random_device{}()) << 32) ^
                  static_cast<uint64_t>(
                      std::chrono::steady_clock::now().time_since_epoch().count()) ^
                  0x474531234ull;
    started_ = true;
    run_ = true;
  }
  recv_thread_ = std::thread([this] { RecvLoop(); });
  heartbeat_thread_ = std::thread([this] { HeartbeatLoop(); });
  {
    // Request a virtual ip right away (don't wait for the first ~5s heartbeat) so
    // XNetGetTitleXnAddr can hand the title its real vip before it builds its
    // advertised session XNADDR.
    std::lock_guard<std::mutex> lock(mutex_);
    SendRegister(hosting_);
  }
  REXLOG_INFO("[ge-online] client started, session={:016X}", session_id_);
}

void OnlineClient::Shutdown() {
  // The two threads look at run_ at least every quarter second. They are
  // waited for before the line is closed: nothing may still be reading a
  // socket whose number the system is free to hand out again.
  run_ = false;
  if (recv_thread_.joinable()) recv_thread_.join();
  if (heartbeat_thread_.joinable()) heartbeat_thread_.join();
  std::lock_guard<std::mutex> lock(mutex_);
  link_.Close();
  started_ = false;
}

bool OnlineClient::SendRaw(const void* data, int len) {
  return link_.Send(data, static_cast<size_t>(len));
}

void OnlineClient::SendRegister(bool is_host) {
  RegisterMsg msg{};
  FillHeader(msg.hdr, MsgType::kRegister);
  msg.session.session_id = session_id_;
  msg.session.virtual_ip = virtual_ip_;
  msg.session.host_port = game_port_;
  msg.session.gamemode = host_gamemode_;
  msg.session.map = host_map_;
  msg.session.max_players = host_max_;
  msg.session.cur_players = host_cur_;
  msg.session.is_host = is_host ? 1 : 0;
  std::strncpy(msg.session.name, host_name_[0] ? host_name_ : "GoldenEye",
               sizeof(msg.session.name) - 1);
  SendRaw(&msg, sizeof(msg));
}

void OnlineClient::OnBind(rex::system::XSocket* match_socket, uint16_t port) {
  EnsureStarted();
  std::lock_guard<std::mutex> lock(mutex_);
  sockets_by_port_[port] = match_socket;
  game_port_ = port;  // last bound; advertised as the host port
  SendRegister(hosting_);
  REXLOG_INFO("[ge-online] peer registered (port {})", port);
}

void OnlineClient::OnCloseSocket(rex::system::XSocket* socket) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto it = sockets_by_port_.begin(); it != sockets_by_port_.end();) {
    if (it->second == socket) {
      it = sockets_by_port_.erase(it);
    } else {
      ++it;
    }
  }
}

void OnlineClient::RegisterHost(uint32_t gamemode, uint32_t map, uint8_t max_players,
                                uint8_t cur_players, const char* name) {
  EnsureStarted();
  std::lock_guard<std::mutex> lock(mutex_);
  hosting_ = true;
  host_gamemode_ = gamemode;
  host_map_ = map;
  host_max_ = max_players;
  host_cur_ = cur_players;
  std::strncpy(host_name_, name ? name : "GoldenEye", sizeof(host_name_) - 1);
  SendRegister(true);
  REXLOG_INFO("[ge-online] REGISTER host port={} mode={} {}/{}", game_port_, gamemode, cur_players,
              max_players);
}

void OnlineClient::Unregister() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!link_.is_open()) {
    return;
  }
  RegisterMsg msg{};
  FillHeader(msg.hdr, MsgType::kUnregister);
  msg.session.session_id = session_id_;
  SendRaw(&msg, sizeof(msg));
  hosting_ = false;
}

void OnlineClient::SendRelay(uint32_t dest_vip, uint16_t port, const uint8_t* data, uint16_t len) {
  if (len > kMaxInner) {
    len = kMaxInner;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  if (!link_.is_open()) {
    return;
  }
  uint8_t buf[sizeof(RelayMsg) + kMaxInner];
  auto* rm = reinterpret_cast<RelayMsg*>(buf);
  FillHeader(rm->hdr, MsgType::kRelay);
  rm->addr = dest_vip;  // 0 = broadcast
  rm->src_port = port;  // unified deliver-to + source port
  rm->inner_len = len;
  std::memcpy(buf + sizeof(RelayMsg), data, len);
  SendRaw(buf, static_cast<int>(sizeof(RelayMsg) + len));
}

void OnlineClient::RecvLoop() {
  uint8_t buf[sizeof(RelayMsg) + kMaxInner + 64];
  while (run_) {
    // A quarter second at most, so a shutdown is noticed without having to
    // pull the socket out from under this thread.
    int n = link_.Receive(buf, sizeof(buf), 250);
    if (n < 0) {
      break;
    }
    if (n < static_cast<int>(sizeof(MsgHeader))) {
      continue;
    }
    auto* hdr = reinterpret_cast<MsgHeader*>(buf);
    if (hdr->magic != kMagic || hdr->version != kProtocolVersion) {
      continue;
    }
    switch (static_cast<MsgType>(hdr->type)) {
      case MsgType::kRegisterAck: {
        if (n >= static_cast<int>(sizeof(RegisterMsg))) {
          auto* m = reinterpret_cast<RegisterMsg*>(buf);
          std::lock_guard<std::mutex> lock(mutex_);
          if (virtual_ip_ == 0) {
            virtual_ip_ = m->session.virtual_ip;
            REXLOG_INFO("[ge-online] assigned virtual ip {}.{}.{}.{}", (virtual_ip_ >> 24) & 0xFF,
                        (virtual_ip_ >> 16) & 0xFF, (virtual_ip_ >> 8) & 0xFF, virtual_ip_ & 0xFF);
          }
        }
        break;
      }
      case MsgType::kRelayDeliver: {
        if (n >= static_cast<int>(sizeof(RelayMsg))) {
          auto* rm = reinterpret_cast<RelayMsg*>(buf);
          uint16_t inner_len = rm->inner_len;
          if (inner_len > kMaxInner ||
              n < static_cast<int>(sizeof(RelayMsg)) + inner_len) {
            break;
          }
          rex::system::XSocket* sock = nullptr;
          {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = sockets_by_port_.find(rm->src_port);
            if (it != sockets_by_port_.end()) {
              sock = it->second;
            }
          }
          if (sock) {
            // Queue the inner packet onto the matching socket so WSARecvFrom
            // returns it with the sender's virtual ip as the source address.
            sock->QueuePacket(rm->addr, rm->src_port, buf + sizeof(RelayMsg), inner_len);
          }
        }
        break;
      }
      default:
        break;
    }
  }
}

void OnlineClient::HeartbeatLoop() {
  while (run_) {
    for (int i = 0; i < 50 && run_; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));  // ~5s
    }
    if (!run_) {
      break;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (link_.is_open()) {
      RegisterMsg msg{};
      FillHeader(msg.hdr, MsgType::kHeartbeat);
      msg.session.session_id = session_id_;
      msg.session.virtual_ip = virtual_ip_;
      msg.session.host_port = game_port_;
      msg.session.gamemode = host_gamemode_;
      msg.session.map = host_map_;
      msg.session.max_players = host_max_;
      msg.session.cur_players = host_cur_;
      msg.session.is_host = hosting_ ? 1 : 0;
      std::strncpy(msg.session.name, host_name_[0] ? host_name_ : "GoldenEye",
                   sizeof(msg.session.name) - 1);
      SendRaw(&msg, sizeof(msg));
    }
  }
}

}  // namespace rex::kernel::xam

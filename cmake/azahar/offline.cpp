// SPDX-License-Identifier: GPL-3.0-only
// ROMGarden's offline implementation of Azahar's room and remote-storage
// interfaces. The local emulator still references them even without a room.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <vector>
#include "network/network.h"
#include "network/artic_base/artic_base_client.h"

namespace Network {
bool Init() { return false; }
void Shutdown() {}
std::weak_ptr<Room> GetRoom() { return {}; }
std::weak_ptr<RoomMember> GetRoomMember() { return {}; }
bool RoomMember::IsConnected() const { return false; }
RoomMember::State RoomMember::GetState() const { return State::Idle; }
const MacAddress& RoomMember::GetMacAddress() const { return NoPreferredMac; }
void RoomMember::SendGameInfo(const GameInfo&) {}
void RoomMember::SendWifiPacket(const WifiPacket&) {}
RoomMember::CallbackHandle<WifiPacket> RoomMember::BindOnWifiPacketReceived(
    std::function<void(const WifiPacket&)>) { return {}; }
template<> void RoomMember::Unbind<WifiPacket>(CallbackHandle<WifiPacket>) {}
void SocketManager::EnableSockets() {}
void SocketManager::DisableSockets() {}

namespace ArticBase {
Client::~Client() = default;
bool Client::Connect() { return false; }
void Client::StopImpl(bool) {}
void Client::LogOnServer(ArticBaseCommon::LogOnServerType, const std::string&) {}
Client::Request::Request(u32, const std::string&, size_t) : max_param_count(0) {}
bool Client::Request::AddParameterS8(s8) { return false; }
bool Client::Request::AddParameterS16(s16) { return false; }
bool Client::Request::AddParameterS32(s32) { return false; }
bool Client::Request::AddParameterS64(s64) { return false; }
bool Client::Request::AddParameterBuffer(const void*, size_t) { return false; }
std::optional<Client::Response> Client::Send(Request&) { return std::nullopt; }
std::optional<std::pair<void*, size_t>> Client::Response::GetResponseBuffer(u32) const {
    return std::nullopt;
}
std::shared_ptr<Client::UDPStream> Client::NewUDPStream(
    std::string, size_t, const std::chrono::milliseconds&) { return {}; }
void Client::UDPStream::Start() {}
} // namespace ArticBase
} // namespace Network

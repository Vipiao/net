#include "SteamTransport.h"

#include "sockets/SocketsCore.h"

#include <steam/isteamnetworkingutils.h>
#include <steam/steam_api.h>

#include <charconv>
#include <cstdint>
#include <iostream>
#include <stdexcept>

namespace {

void debugOutput(ESteamNetworkingSocketsDebugOutputType type, const char* message) {
    (void)type;
    std::cout << "[steam net] " << message << std::endl;
}

}  // namespace

SteamTransport::SteamTransport() {
    if (SteamNetworkingSockets() == nullptr) {
        throw std::runtime_error{"Steam is not running: SteamAPI_Init first"};
    }
    SteamNetworkingUtils()->SetDebugOutputFunction(
        k_ESteamNetworkingSocketsDebugOutputType_Important, debugOutput);
    // finds the relays now rather than at the first connection, so that one is quick
    SteamNetworkingUtils()->InitRelayNetworkAccess();
    m_core = std::make_unique<SocketsCore>(SteamNetworkingSockets());
}

SteamTransport::~SteamTransport() {
    m_core.reset();
}

bool SteamTransport::startServer(std::uint16_t port) {
    SteamNetworkingConfigValue_t option{m_core->statusOption()};
    if (!m_core->listenOn(m_core->sockets()->CreateListenSocketP2P(port, 1, &option))) {
        std::cerr << "Failed to listen on virtual port " << port << std::endl;
        return false;
    }
    std::cout << "Listening on virtual port " << port << std::endl;
    return true;
}

bool SteamTransport::connect(const std::string& address, std::uint16_t port) {
    std::uint64_t steamId{0};
    const char* end{address.data() + address.size()};
    const std::from_chars_result parsed{std::from_chars(address.data(), end, steamId)};
    if (parsed.ec != std::errc{} || parsed.ptr != end || steamId == 0) {
        std::cerr << "Invalid SteamID64: " << address << std::endl;
        return false;
    }
    SteamNetworkingIdentity identity{};
    identity.SetSteamID64(steamId);
    SteamNetworkingConfigValue_t option{m_core->statusOption()};
    if (!m_core->connectVia(m_core->sockets()->ConnectP2P(identity, port, 1, &option))) {
        std::cerr << "Failed to start connecting to " << address << std::endl;
        return false;
    }
    std::cout << "Connecting to " << address << " on virtual port " << port << "..."
              << std::endl;
    return true;
}

void SteamTransport::poll() {
    SteamAPI_RunCallbacks();
    m_core->receive();
}

void SteamTransport::send(ConnectionId connection, std::span<const std::byte> data,
                          bool reliable) {
    m_core->send(connection, data, reliable);
}

std::vector<INetworkTransport::Event> SteamTransport::drainEvents() {
    return m_core->drainEvents();
}

std::vector<INetworkTransport::Message> SteamTransport::drainMessages() {
    return m_core->drainMessages();
}

bool SteamTransport::isServer() const {
    return m_core->isServer();
}

void SteamTransport::shutdown() {
    m_core->shutdown();
}

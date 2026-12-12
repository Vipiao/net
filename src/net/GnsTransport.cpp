#include "GnsTransport.h"

#include "sockets/SocketsCore.h"

#include <steam/isteamnetworkingutils.h>
#include <steam/steamnetworkingsockets.h>

#include <iostream>
#include <stdexcept>

namespace {

void debugOutput(ESteamNetworkingSocketsDebugOutputType type, const char* message) {
    (void)type;
    std::cout << "[gns] " << message << std::endl;
}

}  // namespace

GnsTransport::GnsTransport() {
    SteamDatagramErrMsg errMsg;
    if (!GameNetworkingSockets_Init(nullptr, errMsg)) {
        throw std::runtime_error{std::string{"GameNetworkingSockets_Init failed: "} +
                                 errMsg};
    }
    SteamNetworkingUtils()->SetDebugOutputFunction(
        k_ESteamNetworkingSocketsDebugOutputType_Important, debugOutput);
    m_core = std::make_unique<SocketsCore>(SteamNetworkingSockets());
}

GnsTransport::~GnsTransport() {
    m_core.reset();
    GameNetworkingSockets_Kill();
}

bool GnsTransport::startServer(std::uint16_t port) {
    SteamNetworkingIPAddr address{};
    address.Clear();
    address.m_port = port;
    SteamNetworkingConfigValue_t option{m_core->statusOption()};
    if (!m_core->listenOn(m_core->sockets()->CreateListenSocketIP(address, 1, &option))) {
        std::cerr << "Failed to listen on port " << port << std::endl;
        return false;
    }
    std::cout << "Listening on port " << port << std::endl;
    return true;
}

bool GnsTransport::connect(const std::string& address, std::uint16_t port) {
    SteamNetworkingIPAddr ip{};
    ip.Clear();
    if (!ip.ParseString(address.c_str())) {
        std::cerr << "Invalid IP address: " << address << std::endl;
        return false;
    }
    ip.m_port = port;
    SteamNetworkingConfigValue_t option{m_core->statusOption()};
    if (!m_core->connectVia(m_core->sockets()->ConnectByIPAddress(ip, 1, &option))) {
        std::cerr << "Failed to start connecting to " << address << ":" << port << std::endl;
        return false;
    }
    std::cout << "Connecting to " << address << ":" << port << "..." << std::endl;
    return true;
}

void GnsTransport::poll() {
    m_core->sockets()->RunCallbacks();
    m_core->receive();
}

void GnsTransport::send(ConnectionId connection, std::span<const std::byte> data,
                        bool reliable) {
    m_core->send(connection, data, reliable);
}

std::vector<INetworkTransport::Event> GnsTransport::drainEvents() {
    return m_core->drainEvents();
}

std::vector<INetworkTransport::Message> GnsTransport::drainMessages() {
    return m_core->drainMessages();
}

bool GnsTransport::isServer() const {
    return m_core->isServer();
}

void GnsTransport::shutdown() {
    m_core->shutdown();
}

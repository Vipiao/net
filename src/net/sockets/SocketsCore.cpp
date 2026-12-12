#include "SocketsCore.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <utility>

SocketsCore* SocketsCore::s_instance{nullptr};

SocketsCore::SocketsCore(ISteamNetworkingSockets* sockets) : m_sockets{sockets} {
    if (s_instance != nullptr) {
        throw std::runtime_error{"Only one network transport instance is supported"};
    }
    assert(m_sockets != nullptr);
    s_instance = this;
}

SocketsCore::~SocketsCore() {
    shutdown();
    s_instance = nullptr;
}

SteamNetworkingConfigValue_t SocketsCore::statusOption() const {
    SteamNetworkingConfigValue_t option{};
    option.SetPtr(k_ESteamNetworkingConfig_Callback_ConnectionStatusChanged,
                  reinterpret_cast<void*>(&SocketsCore::onStatusChanged));
    return option;
}

bool SocketsCore::listenOn(HSteamListenSocket socket) {
    // Exactly one of listenOn/connectVia, exactly once.
    assert(m_listenSocket == k_HSteamListenSocket_Invalid &&
           m_clientConnection == k_HSteamNetConnection_Invalid);
    m_isServer = true;
    if (socket == k_HSteamListenSocket_Invalid) {
        return false;
    }
    m_listenSocket = socket;
    m_pollGroup = m_sockets->CreatePollGroup();
    return true;
}

bool SocketsCore::connectVia(HSteamNetConnection connection) {
    // Exactly one of listenOn/connectVia, exactly once.
    assert(m_listenSocket == k_HSteamListenSocket_Invalid &&
           m_clientConnection == k_HSteamNetConnection_Invalid);
    m_isServer = false;
    m_clientConnection = connection;
    return connection != k_HSteamNetConnection_Invalid;
}

void SocketsCore::onStatusChanged(SteamNetConnectionStatusChangedCallback_t* info) {
    s_instance->handleStatusChanged(info);
}

void SocketsCore::handleStatusChanged(SteamNetConnectionStatusChangedCallback_t* info) {
    switch (info->m_info.m_eState) {
    case k_ESteamNetworkingConnectionState_Connecting:
        // Incoming connection on the server; a client's own outgoing attempt
        // also passes through this state and needs no action.
        if (m_isServer && info->m_info.m_hListenSocket != k_HSteamListenSocket_Invalid) {
            if (m_sockets->AcceptConnection(info->m_hConn) != k_EResultOK) {
                m_sockets->CloseConnection(info->m_hConn, 0, nullptr, false);
                break;
            }
            m_sockets->SetConnectionPollGroup(info->m_hConn, m_pollGroup);
            m_acceptedConnections.push_back(info->m_hConn);
        }
        break;

    case k_ESteamNetworkingConnectionState_Connected:
        m_events.push_back(INetworkTransport::Event{
            INetworkTransport::EventType::Connected,
            INetworkTransport::ConnectionId{info->m_hConn},
            std::string{info->m_info.m_szConnectionDescription}});
        break;

    case k_ESteamNetworkingConnectionState_ClosedByPeer:
    case k_ESteamNetworkingConnectionState_ProblemDetectedLocally:
        // Only report connections the game ever saw as live or pending; then
        // always close to free the handle.
        if (info->m_eOldState == k_ESteamNetworkingConnectionState_Connected ||
            info->m_eOldState == k_ESteamNetworkingConnectionState_Connecting) {
            m_events.push_back(INetworkTransport::Event{
                INetworkTransport::EventType::Disconnected,
                INetworkTransport::ConnectionId{info->m_hConn},
                std::string{info->m_info.m_szEndDebug}});
        }
        forgetConnection(info->m_hConn);
        m_sockets->CloseConnection(info->m_hConn, 0, nullptr, false);
        break;

    default:
        break;
    }
}

void SocketsCore::forgetConnection(HSteamNetConnection connection) {
    std::erase(m_acceptedConnections, connection);
    if (m_clientConnection == connection) {
        m_clientConnection = k_HSteamNetConnection_Invalid;
    }
}

void SocketsCore::receive() {
    if (m_isServer) {
        if (m_pollGroup != k_HSteamNetPollGroup_Invalid) {
            receiveInto(m_messages, true);
        }
    } else if (m_clientConnection != k_HSteamNetConnection_Invalid) {
        receiveInto(m_messages, false);
    }
}

void SocketsCore::receiveInto(std::vector<INetworkTransport::Message>& out,
                              bool fromPollGroup) {
    while (true) {
        ISteamNetworkingMessage* incoming{nullptr};
        int count{fromPollGroup
                      ? m_sockets->ReceiveMessagesOnPollGroup(m_pollGroup, &incoming, 1)
                      : m_sockets->ReceiveMessagesOnConnection(m_clientConnection,
                                                               &incoming, 1)};
        if (count <= 0) {
            break;
        }
        INetworkTransport::Message message{INetworkTransport::ConnectionId{incoming->m_conn},
                        std::vector<std::byte>(incoming->m_cbSize),
                        (incoming->m_nFlags & k_nSteamNetworkingSend_Reliable) != 0};
        std::memcpy(message.m_data.data(), incoming->m_pData,
                    static_cast<std::size_t>(incoming->m_cbSize));
        out.push_back(std::move(message));
        incoming->Release();
    }
}

void SocketsCore::send(INetworkTransport::ConnectionId connection,
                       std::span<const std::byte> data, bool reliable) {
    assert(connection != INetworkTransport::ConnectionId{0});
    EResult result{m_sockets->SendMessageToConnection(
        static_cast<HSteamNetConnection>(connection), data.data(),
        static_cast<uint32>(data.size()),
        reliable ? k_nSteamNetworkingSend_Reliable : k_nSteamNetworkingSend_Unreliable,
        nullptr)};
    if (result != k_EResultOK) {  // temp: diagnose grid-scaling send drops
        std::cout << "[net] send rejected result=" << static_cast<int>(result)
                  << " size=" << data.size() << " reliable=" << reliable << std::endl;
    }
}

std::vector<INetworkTransport::Event> SocketsCore::drainEvents() {
    return std::exchange(m_events, {});
}

std::vector<INetworkTransport::Message> SocketsCore::drainMessages() {
    return std::exchange(m_messages, {});
}

void SocketsCore::shutdown() {
    for (HSteamNetConnection connection : m_acceptedConnections) {
        m_sockets->CloseConnection(connection, 0, "shutdown", true);
    }
    m_acceptedConnections.clear();
    if (m_clientConnection != k_HSteamNetConnection_Invalid) {
        m_sockets->CloseConnection(m_clientConnection, 0, "shutdown", true);
        m_clientConnection = k_HSteamNetConnection_Invalid;
    }
    if (m_listenSocket != k_HSteamListenSocket_Invalid) {
        m_sockets->CloseListenSocket(m_listenSocket);
        m_listenSocket = k_HSteamListenSocket_Invalid;
    }
    if (m_pollGroup != k_HSteamNetPollGroup_Invalid) {
        m_sockets->DestroyPollGroup(m_pollGroup);
        m_pollGroup = k_HSteamNetPollGroup_Invalid;
    }
}

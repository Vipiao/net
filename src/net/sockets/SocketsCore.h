// SocketsCore.h — the connection bookkeeping GnsTransport and SteamTransport share.
// GameNetworkingSockets is the open-source build of Steam's own networking, and both
// expose the same ISteamNetworkingSockets interface, so this compiles against whichever
// of the two the target including it builds with. Internal to the library: the backends
// create the listen socket or the connection and hand it over; from there on accepting,
// receiving, sending and closing are the same.
#pragma once

#include "net/INetworkTransport.h"

#include <steam/isteamnetworkingsockets.h>
#include <steam/steamnetworkingtypes.h>

#include <span>
#include <vector>

class SocketsCore {
public:
    // Only one may exist at a time: the backend delivers status changes through a plain
    // function pointer with no user data, so they reach the instance through a static.
    explicit SocketsCore(ISteamNetworkingSockets* sockets);
    ~SocketsCore();
    SocketsCore(const SocketsCore&) = delete;
    SocketsCore& operator=(const SocketsCore&) = delete;

    ISteamNetworkingSockets* sockets() const { return m_sockets; }
    // The option every listen socket and connection is created with, so its status
    // changes come here.
    SteamNetworkingConfigValue_t statusOption() const;

    // Exactly one of these, once, with what the backend created; false if that failed.
    bool listenOn(HSteamListenSocket socket);
    bool connectVia(HSteamNetConnection connection);

    // After the backend has run its callbacks: moves the arrived messages to the queue.
    void receive();
    void send(INetworkTransport::ConnectionId connection, std::span<const std::byte> data,
              bool reliable);
    std::vector<INetworkTransport::Event> drainEvents();
    std::vector<INetworkTransport::Message> drainMessages();
    bool isServer() const { return m_isServer; }
    void shutdown();

private:
    static void onStatusChanged(SteamNetConnectionStatusChangedCallback_t* info);
    void handleStatusChanged(SteamNetConnectionStatusChangedCallback_t* info);
    void forgetConnection(HSteamNetConnection connection);
    void receiveInto(std::vector<INetworkTransport::Message>& out, bool fromPollGroup);

    static SocketsCore* s_instance;

    ISteamNetworkingSockets* m_sockets{nullptr};
    HSteamListenSocket m_listenSocket{k_HSteamListenSocket_Invalid};
    HSteamNetPollGroup m_pollGroup{k_HSteamNetPollGroup_Invalid};
    HSteamNetConnection m_clientConnection{k_HSteamNetConnection_Invalid};
    std::vector<HSteamNetConnection> m_acceptedConnections{};
    bool m_isServer{false};
    std::vector<INetworkTransport::Event> m_events{};
    std::vector<INetworkTransport::Message> m_messages{};
};

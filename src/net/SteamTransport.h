// SteamTransport.h — INetworkTransport over Steam's networking: peer to peer between
// Steam users, through Steam's relays, so nobody needs to know an address or open a
// port. All Steam types live in the .cpp and in SocketsCore.
#pragma once

#include "INetworkTransport.h"

#include <memory>

class SocketsCore;

class SteamTransport : public INetworkTransport {
public:
    // Steam must already be running (SteamAPI_Init succeeded); throws
    // std::runtime_error otherwise. Only one transport may exist at a time.
    SteamTransport();
    ~SteamTransport() override;

    SteamTransport(const SteamTransport&) = delete;
    SteamTransport& operator=(const SteamTransport&) = delete;

    // port: a virtual port, any number both sides agree on, not a UDP port
    bool startServer(std::uint16_t port) override;
    // address: the host's SteamID64 in decimal
    bool connect(const std::string& address, std::uint16_t port) override;
    // Runs Steam's callbacks (SteamAPI_RunCallbacks), which deliver the connection
    // changes, then takes what arrived.
    void poll() override;
    void send(ConnectionId connection, std::span<const std::byte> data,
              bool reliable) override;
    std::vector<Event> drainEvents() override;
    std::vector<Message> drainMessages() override;
    bool isServer() const override;
    void shutdown() override;

private:
    std::unique_ptr<SocketsCore> m_core;
};

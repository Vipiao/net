// GnsTransport.h — INetworkTransport backed by Valve GameNetworkingSockets (the
// open-source standalone library), connecting straight to an IP and UDP port. All
// Valve types live in the .cpp and in SocketsCore.
#pragma once

#include "INetworkTransport.h"

#include <memory>

class SocketsCore;

class GnsTransport : public INetworkTransport {
public:
    // Initializes the GameNetworkingSockets library; throws std::runtime_error on
    // failure. Only one transport may exist at a time (global library init and a
    // static callback trampoline).
    GnsTransport();
    ~GnsTransport() override;

    GnsTransport(const GnsTransport&) = delete;
    GnsTransport& operator=(const GnsTransport&) = delete;

    bool startServer(std::uint16_t port) override;
    // address: the server's IP
    bool connect(const std::string& address, std::uint16_t port) override;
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

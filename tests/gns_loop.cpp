// gns_loop — a GnsTransport server and client on this machine, one process each, that
// exchange one reliable message and quit. Exit code 0 when the round trip arrived.
//   gns_loop server [port]     then, in another terminal,     gns_loop client [port]
#include "net/GnsTransport.h"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>

static constexpr std::uint16_t k_defaultPort{27021};
static constexpr double k_timeoutSeconds{10.0};

static std::span<const std::byte> bytesOf(const std::string& text) {
    return std::as_bytes(std::span{text.data(), text.size()});
}

static std::string textOf(const INetworkTransport::Message& message) {
    return std::string{reinterpret_cast<const char*>(message.m_data.data()),
                       message.m_data.size()};
}

int main(int argc, char** argv) {
    const std::string role{argc > 1 ? argv[1] : ""};
    if (role != "server" && role != "client") {
        std::cout << "usage: gns_loop server|client [port]" << std::endl;
        return 2;
    }
    const std::uint16_t port{argc > 2 ? static_cast<std::uint16_t>(std::stoi(argv[2]))
                                      : k_defaultPort};
    GnsTransport transport{};
    const bool started{role == "server" ? transport.startServer(port)
                                        : transport.connect("127.0.0.1", port)};
    if (!started) {
        return 1;
    }
    const std::chrono::steady_clock::time_point start{std::chrono::steady_clock::now()};
    while (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() <
           k_timeoutSeconds) {
        transport.poll();
        for (const INetworkTransport::Event& event : transport.drainEvents()) {
            std::cout << "[" << role << "] "
                      << (event.m_type == INetworkTransport::EventType::Connected
                              ? "connected: "
                              : "disconnected: ")
                      << event.m_detail << std::endl;
            if (role == "client" && event.m_type == INetworkTransport::EventType::Connected) {
                transport.send(event.m_connection, bytesOf("ping"), true);
            }
        }
        for (const INetworkTransport::Message& message : transport.drainMessages()) {
            std::cout << "[" << role << "] got " << textOf(message) << std::endl;
            if (role == "server" && textOf(message) == "ping") {
                transport.send(message.m_connection, bytesOf("pong"), true);
            }
            if (textOf(message) == (role == "server" ? "bye" : "pong")) {
                if (role == "client") {
                    transport.send(message.m_connection, bytesOf("bye"), true);
                    // gives the reliable "bye" time to leave before the connection closes
                    for (int ii{0}; ii < 20; ii++) {
                        transport.poll();
                        std::this_thread::sleep_for(std::chrono::milliseconds{10});
                    }
                }
                return 0;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    std::cout << "[" << role << "] timed out" << std::endl;
    return 1;
}

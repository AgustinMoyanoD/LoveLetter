#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

#include "envelope.hpp"
#include "p2p_session.hpp"

// Transporte P2P por red local (LAN) mediante UDP broadcast/unicast en el puerto 47777.
// Aísla Winsock2 en el .cpp para evitar colisiones con Raylib.
class LanTransport {
public:
    static constexpr uint16_t DEFAULT_PORT = 47777;
    using EnvelopeCallback = std::function<void(const Envelope&)>;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    P2PSession& session;
    EnvelopeCallback on_envelope;
    std::atomic<bool> running{false};
    std::thread worker;
    mutable std::mutex stateMutex;

    void workerLoop();

public:
    explicit LanTransport(P2PSession& sessionRef);
    ~LanTransport();

    LanTransport(const LanTransport&) = delete;
    LanTransport& operator=(const LanTransport&) = delete;

    bool start(EnvelopeCallback onEnvelopeReceived, uint16_t port = DEFAULT_PORT);
    void stop();

    bool sendEnvelope(const Envelope& env);
    bool isConnected() const;
};

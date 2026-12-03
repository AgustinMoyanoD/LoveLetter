#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "envelope.hpp"
#include "p2p_session.hpp"

// Transporte remoto por WebSocket (ws:// o wss://) usando WinHTTP nativo de Windows.
// Conecta al relay por código de sala de 4 letras e intercambia los paquetes binarios de LoveLetter.
class WsTransport {
public:
    using EnvelopeCallback = std::function<void(const Envelope&)>;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    P2PSession& session;
    EnvelopeCallback on_envelope;
    std::string serverUrl;

    std::atomic<bool> running{false};
    std::thread worker;
    mutable std::mutex sendMutex;

    void workerLoop();
    bool connectAndRun();
    void closeHandles();

public:
    explicit WsTransport(P2PSession& sessionRef);
    ~WsTransport();

    WsTransport(const WsTransport&) = delete;
    WsTransport& operator=(const WsTransport&) = delete;

    bool start(const std::string& wsUrl, EnvelopeCallback onEnvelopeReceived);
    void stop();

    bool sendEnvelope(const Envelope& env);
    bool isConnected() const;
};

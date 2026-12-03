#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include <chrono>
#include <vector>

#include "envelope_deserializer.hpp"
#include "envelope_serializer.hpp"
#include "lan_transport.hpp"

struct LanTransport::Impl {
    WSADATA wsaData{};
    bool wsaStarted = false;
    SOCKET sock = INVALID_SOCKET;
    uint16_t port = DEFAULT_PORT;

    bool hasPeerAddr = false;
    sockaddr_in peerAddr{};
};

LanTransport::LanTransport(P2PSession& sessionRef)
    : impl(std::make_unique<Impl>()), session(sessionRef) {}

LanTransport::~LanTransport() {
    stop();
}

bool LanTransport::start(EnvelopeCallback onEnvelopeReceived, uint16_t port) {
    if (running.load()) {
        return true;
    }

    on_envelope = std::move(onEnvelopeReceived);
    impl->port = port;
    impl->hasPeerAddr = false;

    if (WSAStartup(MAKEWORD(2, 2), &impl->wsaData) != 0) {
        return false;
    }
    impl->wsaStarted = true;

    impl->sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (impl->sock == INVALID_SOCKET) {
        stop();
        return false;
    }

    BOOL reuse = TRUE;
    setsockopt(impl->sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    BOOL broadcast = TRUE;
    setsockopt(impl->sock, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&broadcast), sizeof(broadcast));

    DWORD recvTimeoutMs = 100;
    setsockopt(impl->sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&recvTimeoutMs), sizeof(recvTimeoutMs));

    sockaddr_in bindAddr{};
    bindAddr.sin_family = AF_INET;
    bindAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    bindAddr.sin_port = htons(port);

    if (bind(impl->sock, reinterpret_cast<const sockaddr*>(&bindAddr), sizeof(bindAddr)) == SOCKET_ERROR) {
        stop();
        return false;
    }

    running.store(true);
    worker = std::thread(&LanTransport::workerLoop, this);
    return true;
}

void LanTransport::stop() {
    running.store(false);
    if (worker.joinable()) {
        worker.join();
    }
    if (impl->sock != INVALID_SOCKET) {
        closesocket(impl->sock);
        impl->sock = INVALID_SOCKET;
    }
    if (impl->wsaStarted) {
        WSACleanup();
        impl->wsaStarted = false;
    }
    std::lock_guard<std::mutex> lock(stateMutex);
    impl->hasPeerAddr = false;
}

bool LanTransport::sendEnvelope(const Envelope& env) {
    std::vector<uint8_t> bytes = envelope_serializer::serializeEnvelope(env);
    std::lock_guard<std::mutex> lock(stateMutex);
    if (impl->sock == INVALID_SOCKET || !impl->hasPeerAddr) {
        return false;
    }

    const int sent = sendto(
        impl->sock,
        reinterpret_cast<const char*>(bytes.data()),
        static_cast<int>(bytes.size()),
        0,
        reinterpret_cast<const sockaddr*>(&impl->peerAddr),
        sizeof(impl->peerAddr)
    );
    return sent == static_cast<int>(bytes.size());
}

bool LanTransport::isConnected() const {
    std::lock_guard<std::mutex> lock(stateMutex);
    return impl->hasPeerAddr && session.getState() == SessionState::Connected;
}

void LanTransport::workerLoop() {
    sockaddr_in bcastAddr{};
    bcastAddr.sin_family = AF_INET;
    bcastAddr.sin_port = htons(impl->port);
    bcastAddr.sin_addr.s_addr = htonl(INADDR_BROADCAST);

    auto lastBroadcast = std::chrono::steady_clock::now() - std::chrono::milliseconds(400);
    std::vector<uint8_t> rxBuffer(4096);

    while (running.load()) {
        const auto now = std::chrono::steady_clock::now();
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            if (session.getState() == SessionState::WaitingForPeer &&
                (now - lastBroadcast) >= std::chrono::milliseconds(350)) {
                const std::vector<uint8_t> handshake = session.buildHandshakePacket();
                sendto(
                    impl->sock,
                    reinterpret_cast<const char*>(handshake.data()),
                    static_cast<int>(handshake.size()),
                    0,
                    reinterpret_cast<const sockaddr*>(&bcastAddr),
                    sizeof(bcastAddr)
                );
                lastBroadcast = now;
            }
        }

        sockaddr_in fromAddr{};
        int fromLen = sizeof(fromAddr);
        const int received = recvfrom(
            impl->sock,
            reinterpret_cast<char*>(rxBuffer.data()),
            static_cast<int>(rxBuffer.size()),
            0,
            reinterpret_cast<sockaddr*>(&fromAddr),
            &fromLen
        );

        if (received <= 0) {
            continue;
        }

        std::vector<uint8_t> packet(rxBuffer.begin(), rxBuffer.begin() + received);
        const auto type = envelope_deserializer::peekPacketType(packet);

        if (type == envelope_deserializer::PacketType::Pairing) {
            envelope_deserializer::PairingPacket pairing;
            if (!envelope_deserializer::deserializePairing(packet, pairing)) {
                continue;
            }

            std::lock_guard<std::mutex> lock(stateMutex);
            if (pairing.mailboxId == session.getLocalMailboxId()) {
                continue;
            }

            const bool matchedNew = (session.getState() != SessionState::Connected) && session.handleIncomingHandshake(packet);
            const bool samePeer = (session.getState() == SessionState::Connected) &&
                                  (pairing.mailboxId == session.getPeerMailboxId()) &&
                                  (P2PSession::normalizeCode(pairing.sessionCode) == session.getSessionCode());

            if (matchedNew || samePeer) {
                impl->peerAddr = fromAddr;
                impl->hasPeerAddr = true;
                const std::vector<uint8_t> reply = session.buildHandshakePacket();
                sendto(
                    impl->sock,
                    reinterpret_cast<const char*>(reply.data()),
                    static_cast<int>(reply.size()),
                    0,
                    reinterpret_cast<const sockaddr*>(&fromAddr),
                    sizeof(fromAddr)
                );
            }
        } else if (type == envelope_deserializer::PacketType::Envelope) {
            Envelope env;
            if (envelope_deserializer::deserializeEnvelope(packet, env)) {
                if (on_envelope) {
                    on_envelope(env);
                }
            }
        }
    }
}

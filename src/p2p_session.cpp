#include "p2p_session.hpp"

#include <cctype>
#include <utility>

#include "envelope_deserializer.hpp"
#include "envelope_serializer.hpp"

P2PSession::P2PSession(std::string localId)
    : localMailboxId(std::move(localId)) {}

void P2PSession::setState(SessionState nextState) {
    if (state == nextState) {
        return;
    }
    state = nextState;
    if (on_state_changed) {
        on_state_changed(state);
    }
}

bool P2PSession::isValidCode(const std::string& code) {
    if (code.size() != CODE_LENGTH) {
        return false;
    }
    for (char c : code) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (!std::isalpha(uc)) {
            return false;
        }
    }
    return true;
}

std::string P2PSession::normalizeCode(const std::string& code) {
    std::string out;
    out.reserve(CODE_LENGTH);
    for (char c : code) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (std::isalpha(uc)) {
            out.push_back(static_cast<char>(std::toupper(uc)));
            if (out.size() == CODE_LENGTH) {
                break;
            }
        }
    }
    return out;
}

bool P2PSession::beginPairing(const std::string& code) {
    const std::string normalized = normalizeCode(code);
    if (!isValidCode(normalized)) {
        return false;
    }
    sessionCode = normalized;
    peerMailboxId.clear();
    setState(SessionState::WaitingForPeer);
    return true;
}

void P2PSession::markConnecting() {
    if (state == SessionState::WaitingForPeer) {
        setState(SessionState::Connecting);
    }
}

void P2PSession::resetSession(const std::string& newCode) {
    peerMailboxId.clear();
    sessionCode = normalizeCode(newCode);
    setState(SessionState::Disconnected);
}

std::vector<uint8_t> P2PSession::buildHandshakePacket() const {
    return envelope_serializer::serializePairing(sessionCode, localMailboxId);
}

bool P2PSession::handleIncomingHandshake(const std::vector<uint8_t>& packet) {
    envelope_deserializer::PairingPacket incoming;
    if (!envelope_deserializer::deserializePairing(packet, incoming)) {
        return false;
    }
    if (normalizeCode(incoming.sessionCode) != sessionCode || incoming.mailboxId.empty()) {
        return false;
    }
    peerMailboxId = incoming.mailboxId;
    setState(SessionState::Connected);
    return true;
}

SessionState P2PSession::getState() const {
    return state;
}

const std::string& P2PSession::getLocalMailboxId() const {
    return localMailboxId;
}

const std::string& P2PSession::getPeerMailboxId() const {
    return peerMailboxId;
}

const std::string& P2PSession::getSessionCode() const {
    return sessionCode;
}

void P2PSession::setOnStateChangedCallback(StateCallback callback) {
    on_state_changed = std::move(callback);
}

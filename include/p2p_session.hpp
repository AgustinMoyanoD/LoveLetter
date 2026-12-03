#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

enum class SessionState {
    Disconnected,
    WaitingForPeer,
    Connecting,
    Connected
};

// Modela y administra el enlace P2P mediante el código efímero de 4 letras
// y las IDs persistentes de buzón (local y remoto).
class P2PSession {
public:
    static constexpr size_t CODE_LENGTH = 4;
    using StateCallback = std::function<void(SessionState)>;

private:
    std::string localMailboxId;
    std::string peerMailboxId;
    std::string sessionCode;
    SessionState state = SessionState::Disconnected;
    StateCallback on_state_changed;

    void setState(SessionState nextState);

public:
    explicit P2PSession(std::string localId);

    static bool isValidCode(const std::string& code);
    static std::string normalizeCode(const std::string& code);

    bool beginPairing(const std::string& code);
    void markConnecting();
    void resetSession(const std::string& newCode = "");

    // Construye el paquete binario mínimo de emparejamiento (sin firma ni cuerpo).
    std::vector<uint8_t> buildHandshakePacket() const;

    // Procesa un paquete mínimo recibido y vincula las sesiones si el código coincide.
    bool handleIncomingHandshake(const std::vector<uint8_t>& packet);

    // --- Getters ---
    SessionState getState() const;
    const std::string& getLocalMailboxId() const;
    const std::string& getPeerMailboxId() const;
    const std::string& getSessionCode() const;

    void setOnStateChangedCallback(StateCallback callback);
};

#pragma once

#include <cstddef>
#include <functional>
#include <mutex>
#include <queue>
#include <string>
#include "envelope.hpp"

enum class MailboxSpriteType {
    Empty = 0,
    SingleEnvelope = 1,
    StackedEnvelopes = 2
};

// Buzón del receptor (MVC).
// Administra la identidad del destinatario (Rx) y la cola thread-safe de sobres recibidos.
class Mailbox {
public:
    using ArriveCallback = std::function<void(const Envelope&)>;
    using StateChangeCallback = std::function<void(size_t, MailboxSpriteType)>;

private:
    mutable std::mutex mtx;
    std::string owner; // Dueño (Rx)
    std::string id;    // Identificador único del buzón
    std::queue<Envelope> inbox;
    ArriveCallback on_arrived;
    StateChangeCallback on_state_changed;

    MailboxSpriteType spriteTypeUnlocked() const;
    void notifyStateChanged(size_t count, MailboxSpriteType sprite, const StateChangeCallback& cb);

public:
    Mailbox() = default;
    Mailbox(std::string ownerName, std::string mailboxId);

    // --- Identidad del buzón ---
    void setOwner(const std::string& ownerName);
    std::string getOwner() const;

    void setId(const std::string& mailboxId);
    std::string getId() const;

    // --- Cola de cartas / sobres ---
    bool receive(const Envelope& env);
    bool hasPending() const;
    size_t pendingCount() const;
    MailboxSpriteType getSpriteType() const;
    bool tryPeekNext(Envelope& outEnvelope) const;
    const Envelope* peekNext() const;
    bool popNext(Envelope& outEnvelope);
    void clear();

    // --- Suscripción para la Vista (MVC) ---
    void setOnEnvelopeArrivedCallback(ArriveCallback callback);
    void setOnStateChangedCallback(StateChangeCallback callback);
};

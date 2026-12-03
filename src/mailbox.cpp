#include "mailbox.hpp"

#include <utility>

Mailbox::Mailbox(std::string ownerName, std::string mailboxId)
    : owner(std::move(ownerName)), id(std::move(mailboxId)) {}

MailboxSpriteType Mailbox::spriteTypeUnlocked() const {
    if (inbox.empty()) {
        return MailboxSpriteType::Empty;
    }
    if (inbox.size() == 1) {
        return MailboxSpriteType::SingleEnvelope;
    }
    return MailboxSpriteType::StackedEnvelopes;
}

void Mailbox::notifyStateChanged(size_t count, MailboxSpriteType sprite, const StateChangeCallback& cb) {
    if (cb) {
        cb(count, sprite);
    }
}

void Mailbox::setOwner(const std::string& ownerName) {
    std::lock_guard<std::mutex> lock(mtx);
    owner = ownerName;
}

std::string Mailbox::getOwner() const {
    std::lock_guard<std::mutex> lock(mtx);
    return owner;
}

void Mailbox::setId(const std::string& mailboxId) {
    std::lock_guard<std::mutex> lock(mtx);
    id = mailboxId;
}

std::string Mailbox::getId() const {
    std::lock_guard<std::mutex> lock(mtx);
    return id;
}

bool Mailbox::receive(const Envelope& env) {
    ArriveCallback arriveCb;
    StateChangeCallback stateCb;
    size_t count = 0;
    MailboxSpriteType sprite = MailboxSpriteType::Empty;
    Envelope copyEnv = env;

    {
        std::lock_guard<std::mutex> lock(mtx);
        if (!id.empty() && env.getRecipientId() != id) {
            return false;
        }
        inbox.push(env);
        count = inbox.size();
        sprite = spriteTypeUnlocked();
        arriveCb = on_arrived;
        stateCb = on_state_changed;
    }

    if (arriveCb) {
        arriveCb(copyEnv);
    }
    notifyStateChanged(count, sprite, stateCb);
    return true;
}

bool Mailbox::hasPending() const {
    std::lock_guard<std::mutex> lock(mtx);
    return !inbox.empty();
}

size_t Mailbox::pendingCount() const {
    std::lock_guard<std::mutex> lock(mtx);
    return inbox.size();
}

MailboxSpriteType Mailbox::getSpriteType() const {
    std::lock_guard<std::mutex> lock(mtx);
    return spriteTypeUnlocked();
}

bool Mailbox::tryPeekNext(Envelope& outEnvelope) const {
    std::lock_guard<std::mutex> lock(mtx);
    if (inbox.empty()) {
        return false;
    }
    outEnvelope = inbox.front();
    return true;
}

const Envelope* Mailbox::peekNext() const {
    std::lock_guard<std::mutex> lock(mtx);
    if (inbox.empty()) {
        return nullptr;
    }
    return &inbox.front();
}

bool Mailbox::popNext(Envelope& outEnvelope) {
    StateChangeCallback stateCb;
    size_t count = 0;
    MailboxSpriteType sprite = MailboxSpriteType::Empty;

    {
        std::lock_guard<std::mutex> lock(mtx);
        if (inbox.empty()) {
            return false;
        }
        outEnvelope = std::move(inbox.front());
        inbox.pop();
        count = inbox.size();
        sprite = spriteTypeUnlocked();
        stateCb = on_state_changed;
    }

    notifyStateChanged(count, sprite, stateCb);
    return true;
}

void Mailbox::clear() {
    StateChangeCallback stateCb;
    {
        std::lock_guard<std::mutex> lock(mtx);
        if (inbox.empty()) {
            return;
        }
        while (!inbox.empty()) {
            inbox.pop();
        }
        stateCb = on_state_changed;
    }
    notifyStateChanged(0, MailboxSpriteType::Empty, stateCb);
}

void Mailbox::setOnEnvelopeArrivedCallback(ArriveCallback callback) {
    std::lock_guard<std::mutex> lock(mtx);
    on_arrived = std::move(callback);
}

void Mailbox::setOnStateChangedCallback(StateChangeCallback callback) {
    std::lock_guard<std::mutex> lock(mtx);
    on_state_changed = std::move(callback);
}

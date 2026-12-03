#include "editor.hpp"

#include <utility>

Editor::Editor(const Envelope& initial_envelope)
    : envelope(initial_envelope), state(EditorState::Writing), dirty(false) {}

void Editor::notifyChanged() {
    dirty = true;
    if (on_change) {
        on_change(envelope, state);
    }
}

void Editor::resetCleanState() {
    envelope.clean();
    state = EditorState::Writing;
    dirty = false;
    if (on_change) {
        on_change(envelope, state);
    }
}

void Editor::open() {
    resetCleanState();
    if (on_open) {
        on_open();
    }
}

void Editor::acceptLetter() {
    state = EditorState::AwaitingSignature;
    if (on_change) {
        on_change(envelope, state);
    }
}

void Editor::signLetter(const std::string& sender) {
    envelope.setSender(sender);
    state = EditorState::Packaging;
    if (on_change) {
        on_change(envelope, state);
    }
}

void Editor::markSealed() {
    if (state != EditorState::Packaging) {
        return;
    }
    state = EditorState::ReadyToSend;
    if (on_change) {
        on_change(envelope, state);
    }
}

void Editor::confirmSend() {
    if (on_send) {
        on_send(envelope);
    }
    resetCleanState();
    if (on_close) {
        on_close();
    }
}

void Editor::signAndSend(const std::string& sender) {
    envelope.setSender(sender);
    confirmSend();
}

void Editor::discard() {
    resetCleanState();
    if (on_close) {
        on_close();
    }
}

void Editor::loadEnvelope(const Envelope& new_envelope) {
    envelope = new_envelope;
    state = EditorState::Writing;
    dirty = false;
    if (on_change) {
        on_change(envelope, state);
    }
}

void Editor::reset() {
    resetCleanState();
}

const Envelope& Editor::getEnvelope() const {
    return envelope;
}

const Letter& Editor::getLetter() const {
    return envelope.getLetter();
}

EditorState Editor::getState() const {
    return state;
}

void Editor::setText(const std::string& text) {
    envelope.getLetter().setText(text);
    notifyChanged();
}

void Editor::appendText(const std::string& text) {
    if (text.empty()) {
        return;
    }
    envelope.getLetter().appendText(text);
    notifyChanged();
}

void Editor::clearText() {
    if (envelope.getLetter().getText().empty()) {
        return;
    }
    envelope.getLetter().setText("");
    notifyChanged();
}

void Editor::setFont(int font_id) {
    if (envelope.getLetter().getFont() == font_id) {
        return;
    }
    envelope.getLetter().setFont(font_id);
    notifyChanged();
}

void Editor::setPaperColor(uint32_t argb) {
    if (envelope.getLetter().getPaperColor() == argb) {
        return;
    }
    envelope.getLetter().setPaperColor(argb);
    notifyChanged();
}

void Editor::setFontColor(uint32_t argb) {
    if (envelope.getLetter().getFontColor() == argb) {
        return;
    }
    envelope.getLetter().setFontColor(argb);
    notifyChanged();
}

bool Editor::addSticker(int id, int x, int y) {
    if (x < 0 || x > Letter::LOGICAL_WIDTH || y < 0 || y > Letter::LOGICAL_HEIGHT) {
        return false;
    }
    if (!envelope.getLetter().addSticker(id, x, y)) {
        return false;
    }
    notifyChanged();
    return true;
}

bool Editor::removeLastSticker() {
    if (!envelope.getLetter().removeLastSticker()) {
        return false;
    }
    notifyChanged();
    return true;
}

bool Editor::removeStickerAt(int index) {
    if (!envelope.getLetter().removeStickerAt(index)) {
        return false;
    }
    notifyChanged();
    return true;
}

void Editor::clearStickers() {
    if (envelope.getLetter().getStickerCount() == 0) {
        return;
    }
    envelope.getLetter().clearStickers();
    notifyChanged();
}

void Editor::setSender(const std::string& sender) {
    if (envelope.getSender() == sender) {
        return;
    }
    envelope.setSender(sender);
    notifyChanged();
}

void Editor::setRecipientId(const std::string& id) {
    if (envelope.getRecipientId() == id) {
        return;
    }
    envelope.setRecipientId(id);
    notifyChanged();
}

void Editor::setEnvelopeColor(uint32_t argb) {
    if (envelope.getColor() == argb) {
        return;
    }
    envelope.setColor(argb);
    notifyChanged();
}

void Editor::setSealStyle(int style) {
    if (envelope.getSealStyle() == style) {
        return;
    }
    envelope.setSealStyle(style);
    notifyChanged();
}

bool Editor::isDirty() const {
    return dirty;
}

void Editor::markSaved() {
    dirty = false;
}

void Editor::setOnChangeCallback(ChangeCallback callback) {
    on_change = std::move(callback);
}

void Editor::setOnSendCallback(SendCallback callback) {
    on_send = std::move(callback);
}

void Editor::setOnOpenCallback(VisibilityCallback callback) {
    on_open = std::move(callback);
}

void Editor::setOnCloseCallback(VisibilityCallback callback) {
    on_close = std::move(callback);
}

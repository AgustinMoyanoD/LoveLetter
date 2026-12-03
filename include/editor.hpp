#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include "envelope.hpp"

enum class EditorState {
    Writing,
    AwaitingSignature,
    Packaging,
    ReadyToSend
};

// Controlador de edición de una carta dentro de su sobre (MVC).
// No depende de ninguna vista ni de la API de Windows.
class Editor {
public:
    using ChangeCallback = std::function<void(const Envelope&, EditorState)>;
    using SendCallback = std::function<void(const Envelope&)>;
    using VisibilityCallback = std::function<void()>;

private:
    Envelope envelope;
    EditorState state = EditorState::Writing;
    bool dirty = false;
    ChangeCallback on_change;
    SendCallback on_send;
    VisibilityCallback on_open;
    VisibilityCallback on_close;

    void notifyChanged();
    void resetCleanState();

public:
    Editor() = default;
    explicit Editor(const Envelope& initial_envelope);

    // --- Gestión del modelo y ciclo de vida ---
    void open();
    void acceptLetter();
    void signLetter(const std::string& sender);
    void markSealed();
    void confirmSend();
    void signAndSend(const std::string& sender);
    void discard();
    void loadEnvelope(const Envelope& new_envelope);
    void reset();

    const Envelope& getEnvelope() const;
    const Letter& getLetter() const;
    EditorState getState() const;

    // --- Edición mediante primitivas de Letter ---
    void setText(const std::string& text);
    void appendText(const std::string& text);
    void clearText();

    void setFont(int font_id);
    void setPaperColor(uint32_t argb);
    void setFontColor(uint32_t argb);

    bool addSticker(int id, int x, int y);
    bool removeLastSticker();
    bool removeStickerAt(int index);
    void clearStickers();

    // --- Edición de Envelope ---
    void setSender(const std::string& sender);
    void setRecipientId(const std::string& id);
    void setEnvelopeColor(uint32_t argb);
    void setSealStyle(int style);

    // --- Estado y suscripción para la Vista / Red (MVC) ---
    bool isDirty() const;
    void markSaved();
    void setOnChangeCallback(ChangeCallback callback);
    void setOnSendCallback(SendCallback callback);
    void setOnOpenCallback(VisibilityCallback callback);
    void setOnCloseCallback(VisibilityCallback callback);
};

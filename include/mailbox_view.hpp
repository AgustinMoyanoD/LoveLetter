#pragma once

#include <functional>
#include <string>

#include "mailbox.hpp"
#include "raylib.h"
#include "sound_manager.hpp"

// Vista Raylib para Mailbox (MVC).
// Se muestra únicamente en la esquina inferior derecha cuando hay cartas pendientes.
class MailboxView {
public:
    static constexpr int CORNER_WIDTH = 280;
    static constexpr int CORNER_HEIGHT = 220;

private:
    Mailbox& mailbox;
    SoundManager sounds;

    bool initialized = false;
    bool selected = false;
    bool shouldExit = false;

    float bobTime = 0.0f;
    float hoverAnim = 0.0f;

    Texture2D spriteSingle{};
    bool hasSpriteSingle = false;
    Texture2D spriteStack{};
    bool hasSpriteStack = false;

    Font font{};
    bool hasCustomFont = false;

    void loadResources();
    void unloadResources();
    void positionInBottomRight();

    void updateInput();
    void updateAnimations(float dt);
    void draw();

    void drawSealedEnvelopeGraphic(Vector2 center, float w, float h, float angleDeg, Color envColor, float scale) const;
    void drawWaxSeal(Vector2 center, float scale) const;

public:
    explicit MailboxView(Mailbox& mailboxRef);
    ~MailboxView();

    MailboxView(const MailboxView&) = delete;
    MailboxView& operator=(const MailboxView&) = delete;

    // Muestra el buzón mientras tenga cartas pendientes y devuelve true si el usuario
    // hizo clic para abrir la siguiente carta (extraída en outEnvelope).
    // Si checkWake devuelve true, cierra el aviso para despertar el editor.
    bool runAndSelectNext(Envelope& outEnvelope, const std::function<bool()>& checkWake = {});
};

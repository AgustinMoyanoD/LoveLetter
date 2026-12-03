#pragma once

#include <cstdint>

#include "envelope.hpp"
#include "raylib.h"
#include "sound_manager.hpp"

// Vista dedicada para abrir y leer una carta recibida (MVC).
// Flujo: corte en el borde derecho del sobre -> extracción de la carta doblada ->
// despliegue del pliegue horizontal -> lectura de la carta personalizada.
class LetterReaderView {
public:
    static constexpr int WINDOW_WIDTH = 420;
    static constexpr int WINDOW_HEIGHT = 480;

private:
    enum class ReaderPhase {
        AwaitSideCut,
        SlideOutLetter,
        UnfoldLetter,
        Reading
    };

    Envelope envelope;
    SoundManager sounds;

    bool initialized = false;
    bool shouldExit = false;
    ReaderPhase phase = ReaderPhase::AwaitSideCut;
    float phaseTimer = 0.0f;
    float hintPulseTime = 0.0f;

    float cutProgress = 0.0f;
    float cutTarget = 0.0f;
    bool isCutting = false;
    bool unfoldSoundPlayed = false;

    float closeBtnReveal = 0.0f;
    float closeHoverAnim = 0.0f;
    bool isDraggingWindow = false;
    Vector2 dragOffset{};

    Image basePaperImage{};
    bool hasBasePaperImage = false;
    Texture2D paperTexture{};
    bool hasPaperTexture = false;
    RenderTexture2D letterSnapshot{};
    bool hasLetterSnapshot = false;

    Font font{};
    bool hasCustomFont = false;
    Rectangle closeBtnRect{};

    void loadResources();
    void unloadResources();
    void buildPaperTexture(uint32_t paperColorArgb);
    void captureLetterSnapshot();
    void positionCentered();

    void updateInput(float dt);
    void updateAnimations(float dt);
    void draw();

    void drawCuttableEnvelope(float envX, float envY, float envW, float envH, float cutNorm, float stripOffsetX, float stripAlpha, float bodyAlpha, float letterSlideOutX, bool drawLetter) const;
    void drawFoldedLetter(Rectangle dstRect) const;
    void drawWaxSeal(Vector2 center, float scale) const;
    void drawLetterTextAndSignature() const;
    void drawCloseButton(Rectangle rect, float hover, float revealScale) const;

public:
    explicit LetterReaderView(const Envelope& env);
    ~LetterReaderView();

    LetterReaderView(const LetterReaderView&) = delete;
    LetterReaderView& operator=(const LetterReaderView&) = delete;

    void run();
};

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "raylib.h"
#include "sound_manager.hpp"

// Primera vista al abrir LoveLetter cuando no hay sesión P2P enlazada.
// Muestra únicamente un campo centrado ligeramente más oscuro que la hoja para
// el código de 4 letras (sin firma ni cuerpo largo).
class PairingView {
public:
    static constexpr int WINDOW_WIDTH = 420;
    static constexpr int WINDOW_HEIGHT = 480;

private:
    SoundManager sounds;

    bool initialized = false;
    bool confirmed = false;
    bool shouldExit = false;

    uint32_t paperColorArgb = 0xFFEDE8D0;
    uint32_t inkColorArgb = 0xFF8B6247;

    std::string codeText;
    std::vector<float> charAges;

    float caretTimer = 0.0f;
    float caretPunch = 0.0f;
    float caretDeletePunch = 0.0f;
    float backspaceRepeatTimer = 0.0f;
    float tickHoverAnim = 0.0f;
    float crossHoverAnim = 0.0f;

    bool isDragging = false;
    Vector2 dragOffset{};

    Rectangle fieldRect{};
    Rectangle tickBtnRect{};
    Rectangle crossBtnRect{};

    Image basePaperImage{};
    bool hasBasePaperImage = false;
    Texture2D paperTexture{};
    bool hasPaperTexture = false;

    Font font{};
    bool hasCustomFont = false;

    void loadResources();
    void unloadResources();
    void buildPaperTexture();
    void positionCentered();

    void updateInput(float dt);
    void updateAnimations(float dt);
    void draw() const;
    void drawCircleButton(Rectangle rect, bool isTick, float hoverAnim, bool enabled) const;

public:
    explicit PairingView(
        const std::string& initialCode = "",
        uint32_t paperArgb = 0xFFEDE8D0,
        uint32_t inkArgb = 0xFF8B6247
    );
    ~PairingView();

    PairingView(const PairingView&) = delete;
    PairingView& operator=(const PairingView&) = delete;

    // Ejecuta la vista hasta que el usuario confirme un código válido de 4 letras (true)
    // o cancele con la cruz (false).
    bool runAndGetCode(std::string& outCode);
};

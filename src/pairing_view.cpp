#include "pairing_view.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "embedded_assets.hpp"
#include "p2p_session.hpp"
#include "single_instance.hpp"

namespace {

constexpr float kCodeFontSize = 54.0f;
constexpr float kCharPopDuration = 0.22f;
constexpr float kCaretWidth = 14.0f;
constexpr float kLetterGap = 8.0f;

Color argbToRayColor(uint32_t argb) {
    unsigned char a = static_cast<unsigned char>((argb >> 24) & 0xFF);
    unsigned char r = static_cast<unsigned char>((argb >> 16) & 0xFF);
    unsigned char g = static_cast<unsigned char>((argb >> 8) & 0xFF);
    unsigned char b = static_cast<unsigned char>(argb & 0xFF);
    return Color{r, g, b, a};
}

Color shadeColor(Color c, float factor) {
    return Color{
        static_cast<unsigned char>(std::clamp(static_cast<int>(c.r * factor), 0, 255)),
        static_cast<unsigned char>(std::clamp(static_cast<int>(c.g * factor), 0, 255)),
        static_cast<unsigned char>(std::clamp(static_cast<int>(c.b * factor), 0, 255)),
        c.a
    };
}

float measureCodepointAdvance(const Font& f, int cp, float fontSize) {
    int idx = GetGlyphIndex(f, cp);
    float scale = fontSize / static_cast<float>(f.baseSize);
    if (f.glyphs[idx].advanceX > 0) {
        return static_cast<float>(f.glyphs[idx].advanceX) * scale;
    }
    return (f.recs[idx].width + static_cast<float>(f.glyphs[idx].offsetX)) * scale;
}

float easeOutCubic(float t) {
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

float easeOutBack(float t) {
    constexpr float c1 = 1.70158f;
    constexpr float c3 = c1 + 1.0f;
    const float u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

} // namespace

PairingView::PairingView(const std::string& initialCode, uint32_t paperArgb, uint32_t inkArgb)
    : paperColorArgb(paperArgb), inkColorArgb(inkArgb) {
    codeText = P2PSession::normalizeCode(initialCode);
    charAges.assign(codeText.size(), kCharPopDuration);

    const float fieldW = 264.0f;
    const float fieldH = 98.0f;
    fieldRect = {
        (static_cast<float>(WINDOW_WIDTH) - fieldW) * 0.5f,
        (static_cast<float>(WINDOW_HEIGHT) - fieldH) * 0.5f - 6.0f,
        fieldW,
        fieldH
    };

    const float btnSize = 36.0f;
    const float btnGap = 12.0f;
    const float rightEdge = static_cast<float>(WINDOW_WIDTH) - 34.0f;
    const float bottomEdge = static_cast<float>(WINDOW_HEIGHT) - 26.0f;
    tickBtnRect = {rightEdge - btnSize, bottomEdge - btnSize, btnSize, btnSize};
    crossBtnRect = {tickBtnRect.x - btnGap - btnSize, bottomEdge - btnSize, btnSize, btnSize};
}

PairingView::~PairingView() {
    unloadResources();
    if (initialized) {
        CloseWindow();
        initialized = false;
    }
}

bool PairingView::runAndGetCode(std::string& outCode) {
    SetConfigFlags(FLAG_WINDOW_TRANSPARENT | FLAG_WINDOW_UNDECORATED | FLAG_MSAA_4X_HINT);
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "LoveLetter - Conexión");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    initialized = true;
    confirmed = false;
    shouldExit = false;

    loadResources();
    positionCentered();
    ClearWindowState(FLAG_WINDOW_HIDDEN);
    single_instance::bringWindowToFront(GetWindowHandle());

    while (!WindowShouldClose() && !shouldExit) {
        const float dt = std::min(GetFrameTime(), 0.05f);
        updateInput(dt);
        updateAnimations(dt);

        BeginDrawing();
        ClearBackground(BLANK);
        draw();
        EndDrawing();
    }

    const bool ok = confirmed && P2PSession::isValidCode(codeText);
    if (ok) {
        outCode = codeText;
    }

    unloadResources();
    CloseWindow();
    initialized = false;
    return ok;
}

void PairingView::positionCentered() {
    const int monitor = GetCurrentMonitor();
    const Vector2 monPos = GetMonitorPosition(monitor);
    const int monW = GetMonitorWidth(monitor);
    const int monH = GetMonitorHeight(monitor);
    SetWindowPosition(
        static_cast<int>(monPos.x) + (monW - WINDOW_WIDTH) / 2,
        static_cast<int>(monPos.y) + (monH - WINDOW_HEIGHT) / 2
    );
}

void PairingView::loadResources() {
    const std::string appDir = GetApplicationDirectory();
    const std::string candidates[] = {
        appDir + "assets/letter_bg.png",
        appDir + "../assets/letter_bg.png",
        "assets/letter_bg.png"
    };

    for (const auto& path : candidates) {
        if (FileExists(path.c_str())) {
            Image img = LoadImage(path.c_str());
            if (img.data != nullptr) {
                ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
                ImageCrop(&img, Rectangle{14.0f, 5.0f, 84.0f, 96.0f});
                ImageResize(&img, WINDOW_WIDTH, WINDOW_HEIGHT);
                basePaperImage = img;
                hasBasePaperImage = true;
                break;
            }
        }
    }

    if (!hasBasePaperImage) {
        Image img = LoadImageFromMemory(".png", embedded_assets::kLetterBgPng, embedded_assets::kLetterBgPngSize);
        if (img.data != nullptr) {
            ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
            ImageCrop(&img, Rectangle{14.0f, 5.0f, 84.0f, 96.0f});
            ImageResize(&img, WINDOW_WIDTH, WINDOW_HEIGHT);
            basePaperImage = img;
            hasBasePaperImage = true;
        }
    }

    buildPaperTexture();

    std::vector<int> codepoints;
    for (int cp = 32; cp <= 255; ++cp) {
        codepoints.push_back(cp);
    }

    const char* fontPath = "C:/Windows/Fonts/segoepr.ttf";
    if (FileExists(fontPath)) {
        font = LoadFontEx(fontPath, 64, codepoints.data(), static_cast<int>(codepoints.size()));
        if (font.texture.id != 0) {
            SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
            hasCustomFont = true;
        }
    }
    if (!hasCustomFont) {
        font = GetFontDefault();
    }

    sounds.init();
}

void PairingView::unloadResources() {
    sounds.shutdown();
    if (hasPaperTexture) {
        UnloadTexture(paperTexture);
        hasPaperTexture = false;
    }
    if (hasBasePaperImage) {
        UnloadImage(basePaperImage);
        hasBasePaperImage = false;
    }
    if (hasCustomFont) {
        UnloadFont(font);
        hasCustomFont = false;
    }
}

void PairingView::buildPaperTexture() {
    if (!hasBasePaperImage) {
        return;
    }
    Image tinted = ImageCopy(basePaperImage);
    const Color target = argbToRayColor(paperColorArgb);
    Color* pixels = LoadImageColors(tinted);
    const int totalPixels = tinted.width * tinted.height;

    for (int i = 0; i < totalPixels; ++i) {
        if (pixels[i].a == 0) {
            continue;
        }
        const float rawAlpha = static_cast<float>(pixels[i].a) / 255.0f;
        const float t = std::clamp((rawAlpha - 0.42f) / (0.58f - 0.42f), 0.0f, 1.0f);
        const float crispAlpha = t * t * (3.0f - 2.0f * t);

        pixels[i].r = target.r;
        pixels[i].g = target.g;
        pixels[i].b = target.b;
        pixels[i].a = static_cast<unsigned char>(crispAlpha * 255.0f);
    }

    Image finalImg{
        pixels,
        tinted.width,
        tinted.height,
        1,
        PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };
    paperTexture = LoadTextureFromImage(finalImg);
    hasPaperTexture = (paperTexture.id != 0);
    if (hasPaperTexture) {
        SetTextureFilter(paperTexture, TEXTURE_FILTER_BILINEAR);
    }

    UnloadImageColors(pixels);
    tinted.data = nullptr;
}

void PairingView::updateInput(float dt) {
    const Vector2 mouse = GetMousePosition();
    const bool codeReady = P2PSession::isValidCode(codeText);

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (CheckCollisionPointRec(mouse, crossBtnRect)) {
            sounds.playButtonClick();
            confirmed = false;
            shouldExit = true;
            return;
        }
        if (codeReady && CheckCollisionPointRec(mouse, tickBtnRect)) {
            sounds.playButtonClick();
            confirmed = true;
            shouldExit = true;
            return;
        }
        isDragging = true;
        dragOffset = mouse;
    }

    if (isDragging) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            const Vector2 winPos = GetWindowPosition();
            SetWindowPosition(
                static_cast<int>(winPos.x + mouse.x - dragOffset.x),
                static_cast<int>(winPos.y + mouse.y - dragOffset.y)
            );
        } else {
            isDragging = false;
        }
    }

    bool modified = false;
    bool typed = false;
    bool deleted = false;

    int ch = GetCharPressed();
    while (ch > 0) {
        if (ch < 128 && std::isalpha(ch) && codeText.size() < P2PSession::CODE_LENGTH) {
            codeText.push_back(static_cast<char>(std::toupper(ch)));
            charAges.push_back(0.0f);
            modified = true;
            typed = true;
        }
        ch = GetCharPressed();
    }

    if ((IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_V)) {
        const char* clip = GetClipboardText();
        if (clip) {
            for (size_t i = 0; clip[i] != '\0' && codeText.size() < P2PSession::CODE_LENGTH; ++i) {
                const unsigned char uc = static_cast<unsigned char>(clip[i]);
                if (uc < 128 && std::isalpha(uc)) {
                    codeText.push_back(static_cast<char>(std::toupper(uc)));
                    charAges.push_back(0.0f);
                    modified = true;
                    typed = true;
                }
            }
        }
    }

    bool doBackspace = false;
    if (IsKeyPressed(KEY_BACKSPACE)) {
        doBackspace = true;
        backspaceRepeatTimer = -0.35f;
    } else if (IsKeyDown(KEY_BACKSPACE)) {
        backspaceRepeatTimer += dt;
        if (backspaceRepeatTimer >= 0.055f) {
            doBackspace = true;
            backspaceRepeatTimer = 0.0f;
        }
    } else {
        backspaceRepeatTimer = 0.0f;
    }

    if (doBackspace && !codeText.empty()) {
        codeText.pop_back();
        if (!charAges.empty()) {
            charAges.pop_back();
        }
        modified = true;
        deleted = true;
    }

    if (modified) {
        caretTimer = 0.0f;
        if (deleted) {
            caretPunch = 1.25f;
            caretDeletePunch = 0.45f;
            sounds.playBackspace();
        } else if (typed) {
            caretPunch = 1.0f;
            caretDeletePunch = 0.0f;
            sounds.playType();
        }
    }

    if (codeReady && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER))) {
        sounds.playEnter();
        confirmed = true;
        shouldExit = true;
    }
}

void PairingView::updateAnimations(float dt) {
    caretTimer += dt;
    caretPunch = std::max(0.0f, caretPunch - dt * 6.5f);
    caretDeletePunch = std::max(0.0f, caretDeletePunch - dt * 6.0f);

    for (float& age : charAges) {
        if (age < kCharPopDuration) {
            age = std::min(kCharPopDuration, age + dt);
        }
    }

    const Vector2 mouse = GetMousePosition();
    const bool codeReady = P2PSession::isValidCode(codeText);
    const float targetTick = (codeReady && CheckCollisionPointRec(mouse, tickBtnRect)) ? 1.0f : 0.0f;
    const float targetCross = CheckCollisionPointRec(mouse, crossBtnRect) ? 1.0f : 0.0f;
    tickHoverAnim += (targetTick - tickHoverAnim) * std::min(1.0f, dt * 14.0f);
    crossHoverAnim += (targetCross - crossHoverAnim) * std::min(1.0f, dt * 14.0f);
}

void PairingView::draw() const {
    const Color paperColor = argbToRayColor(paperColorArgb);
    const Color inkColor = argbToRayColor(inkColorArgb);

    if (hasPaperTexture) {
        DrawTexture(paperTexture, 0, 0, WHITE);
    } else {
        DrawRectangleRounded(
            Rectangle{12.0f, 12.0f, static_cast<float>(WINDOW_WIDTH - 24), static_cast<float>(WINDOW_HEIGHT - 24)},
            0.04f,
            8,
            paperColor
        );
    }

    // Campo centrado ligeramente más oscuro que el fondo de la carta
    const Color fieldFill = shadeColor(paperColor, 0.91f);
    const Color fieldBorder = shadeColor(paperColor, 0.80f);
    DrawRectangleRounded(fieldRect, 0.22f, 10, fieldFill);
    DrawRectangleRoundedLinesEx(fieldRect, 0.22f, 10, 1.5f, Fade(fieldBorder, 0.55f));

    // Medir ancho total del código para centrar las letras grandes en el medio del campo
    float totalTextW = 0.0f;
    std::vector<float> advances(codeText.size(), 0.0f);
    for (size_t i = 0; i < codeText.size(); ++i) {
        advances[i] = measureCodepointAdvance(font, static_cast<unsigned char>(codeText[i]), kCodeFontSize);
        totalTextW += advances[i];
        if (i + 1 < codeText.size()) {
            totalTextW += kLetterGap;
        }
    }

    const float caretSlotW = (codeText.size() < P2PSession::CODE_LENGTH) ? (kCaretWidth + 6.0f) : 0.0f;
    float x = fieldRect.x + (fieldRect.width - (totalTextW + caretSlotW)) * 0.5f;
    const float baseY = fieldRect.y + (fieldRect.height - kCodeFontSize) * 0.5f;

    for (size_t i = 0; i < codeText.size(); ++i) {
        const float age = (i < charAges.size()) ? charAges[i] : kCharPopDuration;
        const float t = std::clamp(age / kCharPopDuration, 0.0f, 1.0f);
        const float popScale = 0.55f + 0.45f * easeOutBack(t);
        const float drawSize = kCodeFontSize * popScale;
        const float popOffsetY = (1.0f - easeOutCubic(t)) * -7.0f;
        const float centerShiftX = (advances[i] - advances[i] * popScale) * 0.5f;
        const float centerShiftY = (kCodeFontSize - drawSize) * 0.5f;
        const float alpha = 0.15f + 0.85f * easeOutCubic(t);

        DrawTextCodepoint(
            font,
            static_cast<unsigned char>(codeText[i]),
            Vector2{x + centerShiftX, baseY + centerShiftY + popOffsetY},
            drawSize,
            Fade(inkColor, alpha)
        );
        x += advances[i] + kLetterGap;
    }

    if (codeText.size() < P2PSession::CODE_LENGTH) {
        const float pulse = 0.55f + 0.45f * std::cos(caretTimer * 5.2f);
        const float caretAlpha = (caretTimer < 0.3f) ? 0.94f : (0.28f + 0.65f * pulse);
        const float punchScaleY = 1.0f + caretPunch * 0.14f;
        const float punchWidth = kCaretWidth * (1.0f + caretDeletePunch * 0.15f);
        const float punchShiftX = (caretDeletePunch > 0.01f) ? (-caretDeletePunch * 2.0f) : (caretPunch * 1.8f);
        const float caretH = kCodeFontSize * 0.82f * punchScaleY;
        const float caretY = baseY + (kCodeFontSize - caretH) * 0.5f;
        Rectangle caretRect{x + 2.0f + punchShiftX, caretY, punchWidth, caretH};
        DrawRectangleRounded(caretRect, 0.18f, 4, Fade(inkColor, caretAlpha));
    }

    drawCircleButton(crossBtnRect, false, crossHoverAnim, true);
    drawCircleButton(tickBtnRect, true, tickHoverAnim, P2PSession::isValidCode(codeText));
}

void PairingView::drawCircleButton(Rectangle rect, bool isTick, float hoverAnim, bool enabled) const {
    const float scale = 1.0f + 0.08f * hoverAnim;
    const float radius = (rect.width * 0.5f) * scale;
    const Vector2 center{rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f};

    DrawCircleV(Vector2{center.x, center.y + 2.0f}, radius, Color{0, 0, 0, 36});

    const Color baseColor = isTick
        ? (enabled ? Color{102, 187, 106, 255} : Color{175, 195, 175, 200})
        : Color{239, 83, 80, 255};
    const Color hoverColor = isTick
        ? (enabled ? Color{76, 175, 80, 255} : Color{175, 195, 175, 200})
        : Color{229, 57, 53, 255};

    const Color fill{
        static_cast<unsigned char>(baseColor.r + (hoverColor.r - baseColor.r) * hoverAnim),
        static_cast<unsigned char>(baseColor.g + (hoverColor.g - baseColor.g) * hoverAnim),
        static_cast<unsigned char>(baseColor.b + (hoverColor.b - baseColor.b) * hoverAnim),
        baseColor.a
    };

    DrawCircleV(center, radius, fill);
    DrawCircleLinesV(center, radius, Color{255, 255, 255, 190});

    if (isTick) {
        Vector2 p1{center.x - 6.5f * scale, center.y + 0.5f * scale};
        Vector2 p2{center.x - 1.5f * scale, center.y + 5.5f * scale};
        Vector2 p3{center.x + 7.5f * scale, center.y - 5.0f * scale};
        DrawLineEx(p1, p2, 2.8f, WHITE);
        DrawLineEx(p2, p3, 2.8f, WHITE);
    } else {
        const float r = 5.5f * scale;
        DrawLineEx(Vector2{center.x - r, center.y - r}, Vector2{center.x + r, center.y + r}, 2.8f, WHITE);
        DrawLineEx(Vector2{center.x + r, center.y - r}, Vector2{center.x - r, center.y + r}, 2.8f, WHITE);
    }
}

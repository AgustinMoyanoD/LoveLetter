#include "letter_reader_view.hpp"
#include "embedded_assets.hpp"
#include "single_instance.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr float kFontSize = 28.0f;
constexpr float kSigFontSize = 24.0f;
constexpr float kLineSpacing = 36.0f;

constexpr float kEnvW = 300.0f;
constexpr float kEnvH = 192.0f;
constexpr float kEnvX = (LetterReaderView::WINDOW_WIDTH - kEnvW) * 0.5f;
constexpr float kEnvY = (LetterReaderView::WINDOW_HEIGHT - kEnvH) * 0.5f;
constexpr float kCutStripWidth = 20.0f;

constexpr float kSlideOutDuration = 0.68f;
constexpr float kUnfoldDuration = 0.72f;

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

void drawTriangleSafe(Vector2 a, Vector2 b, Vector2 c, Color color) {
    const float cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (cross > 0.0f) {
        DrawTriangle(a, c, b, color);
    } else {
        DrawTriangle(a, b, c, color);
    }
}

std::vector<int> decodeUtf8Codepoints(const std::string& utf8) {
    std::vector<int> cps;
    size_t i = 0;
    while (i < utf8.size()) {
        int byteCount = 0;
        int cp = GetCodepointNext(utf8.c_str() + i, &byteCount);
        if (byteCount <= 0) {
            break;
        }
        cps.push_back(cp);
        i += static_cast<size_t>(byteCount);
    }
    return cps;
}

float measureCodepointAdvance(const Font& f, int cp, float fontSize) {
    if (cp == '\n' || cp == '\r') {
        return 0.0f;
    }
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

float easeInCubic(float t) {
    return t * t * t;
}

float easeInOutCubic(float t) {
    if (t < 0.5f) {
        return 4.0f * t * t * t;
    }
    const float u = -2.0f * t + 2.0f;
    return 1.0f - (u * u * u) * 0.5f;
}

float easeOutBack(float t) {
    constexpr float c1 = 1.70158f;
    constexpr float c3 = c1 + 1.0f;
    const float u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

} // namespace

LetterReaderView::LetterReaderView(const Envelope& env)
    : envelope(env) {
    const float btnSize = 36.0f;
    closeBtnRect = {
        static_cast<float>(WINDOW_WIDTH) - 34.0f - btnSize,
        static_cast<float>(WINDOW_HEIGHT) - 26.0f - btnSize,
        btnSize,
        btnSize
    };
}

LetterReaderView::~LetterReaderView() {
    unloadResources();
    if (initialized) {
        CloseWindow();
        initialized = false;
    }
}

void LetterReaderView::run() {
    SetConfigFlags(FLAG_WINDOW_TRANSPARENT | FLAG_WINDOW_UNDECORATED | FLAG_MSAA_4X_HINT);
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "LoveLetter - Carta");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    initialized = true;
    shouldExit = false;
    phase = ReaderPhase::AwaitSideCut;
    phaseTimer = 0.0f;
    cutProgress = 0.0f;
    cutTarget = 0.0f;
    isCutting = false;
    unfoldSoundPlayed = false;
    closeBtnReveal = 0.0f;

    loadResources();
    positionCentered();
    ClearWindowState(FLAG_WINDOW_HIDDEN);
    single_instance::bringWindowToFront(GetWindowHandle());
    captureLetterSnapshot();

    while (!WindowShouldClose() && !shouldExit) {
        const float dt = std::min(GetFrameTime(), 0.05f);
        updateInput(dt);
        updateAnimations(dt);

        BeginDrawing();
        ClearBackground(BLANK);
        draw();
        EndDrawing();
    }

    unloadResources();
    CloseWindow();
    initialized = false;
}

void LetterReaderView::positionCentered() {
    const int monitor = GetCurrentMonitor();
    const Vector2 monPos = GetMonitorPosition(monitor);
    const int monW = GetMonitorWidth(monitor);
    const int monH = GetMonitorHeight(monitor);
    SetWindowPosition(
        static_cast<int>(monPos.x) + (monW - WINDOW_WIDTH) / 2,
        static_cast<int>(monPos.y) + (monH - WINDOW_HEIGHT) / 2
    );
}

void LetterReaderView::loadResources() {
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

    buildPaperTexture(envelope.getLetter().getPaperColor());

    letterSnapshot = LoadRenderTexture(WINDOW_WIDTH, WINDOW_HEIGHT);
    hasLetterSnapshot = (letterSnapshot.id != 0);
    if (hasLetterSnapshot) {
        SetTextureFilter(letterSnapshot.texture, TEXTURE_FILTER_BILINEAR);
    }

    std::vector<int> codepoints;
    for (int cp = 32; cp <= 255; ++cp) {
        codepoints.push_back(cp);
    }

    const char* fontPath = "C:/Windows/Fonts/segoepr.ttf";
    if (FileExists(fontPath)) {
        font = LoadFontEx(fontPath, 48, codepoints.data(), static_cast<int>(codepoints.size()));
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

void LetterReaderView::unloadResources() {
    sounds.shutdown();
    if (hasLetterSnapshot) {
        UnloadRenderTexture(letterSnapshot);
        hasLetterSnapshot = false;
    }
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

void LetterReaderView::buildPaperTexture(uint32_t paperColorArgb) {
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

void LetterReaderView::captureLetterSnapshot() {
    if (!hasLetterSnapshot) {
        return;
    }

    BeginTextureMode(letterSnapshot);
    ClearBackground(BLANK);

    if (hasPaperTexture) {
        DrawTexture(paperTexture, 0, 0, WHITE);
    } else {
        DrawRectangleRounded(
            Rectangle{12.0f, 12.0f, static_cast<float>(WINDOW_WIDTH - 24), static_cast<float>(WINDOW_HEIGHT - 24)},
            0.04f,
            8,
            argbToRayColor(envelope.getLetter().getPaperColor())
        );
    }

    drawLetterTextAndSignature();
    EndTextureMode();
}

void LetterReaderView::updateInput(float dt) {
    (void)dt;
    const Vector2 mouse = GetMousePosition();

    if (phase == ReaderPhase::AwaitSideCut) {
        const float cutX = kEnvX + kEnvW - kCutStripWidth;
        const Rectangle cutZone{cutX - 24.0f, kEnvY - 24.0f, 64.0f, kEnvH + 48.0f};

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mouse, cutZone)) {
                isCutting = true;
            } else {
                isDraggingWindow = true;
                dragOffset = mouse;
            }
        }

        if (isCutting) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                cutTarget = std::clamp((mouse.y - kEnvY) / kEnvH, 0.0f, 1.0f);
                if (cutTarget >= 0.88f) {
                    cutTarget = 1.0f;
                    cutProgress = 1.0f;
                    isCutting = false;
                    phase = ReaderPhase::SlideOutLetter;
                    phaseTimer = 0.0f;
                    sounds.playPaperFold();
                    return;
                }
            } else {
                isCutting = false;
                if (cutTarget >= 0.72f) {
                    cutTarget = 1.0f;
                    phase = ReaderPhase::SlideOutLetter;
                    phaseTimer = 0.0f;
                    sounds.playPaperFold();
                    return;
                }
                cutTarget = 0.0f;
            }
        }
    } else if (phase == ReaderPhase::Reading) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mouse, closeBtnRect)) {
                sounds.playButtonClick();
                shouldExit = true;
                return;
            }
            isDraggingWindow = true;
            dragOffset = mouse;
        }
    } else {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            isDraggingWindow = true;
            dragOffset = mouse;
        }
    }

    if (isDraggingWindow) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            const Vector2 winPos = GetWindowPosition();
            SetWindowPosition(
                static_cast<int>(winPos.x + mouse.x - dragOffset.x),
                static_cast<int>(winPos.y + mouse.y - dragOffset.y)
            );
        } else {
            isDraggingWindow = false;
        }
    }
}

void LetterReaderView::updateAnimations(float dt) {
    hintPulseTime += dt;

    if (phase == ReaderPhase::AwaitSideCut) {
        cutProgress += (cutTarget - cutProgress) * std::min(1.0f, dt * 18.0f);
        return;
    }

    phaseTimer += dt;
    if (phase == ReaderPhase::SlideOutLetter) {
        if (phaseTimer >= 0.14f && !unfoldSoundPlayed) {
            sounds.playEnvelopeRise();
            unfoldSoundPlayed = true;
        }
        if (phaseTimer >= kSlideOutDuration) {
            phase = ReaderPhase::UnfoldLetter;
            phaseTimer = 0.0f;
            sounds.playPaperFold();
        }
    } else if (phase == ReaderPhase::UnfoldLetter) {
        if (phaseTimer >= kUnfoldDuration) {
            phase = ReaderPhase::Reading;
            phaseTimer = 0.0f;
        }
    } else if (phase == ReaderPhase::Reading) {
        closeBtnReveal = std::min(1.0f, closeBtnReveal + dt * 4.5f);
        const Vector2 mouse = GetMousePosition();
        const float target = CheckCollisionPointRec(mouse, closeBtnRect) ? 1.0f : 0.0f;
        closeHoverAnim += (target - closeHoverAnim) * std::min(1.0f, dt * 14.0f);
    }
}

void LetterReaderView::draw() {
    const float w = static_cast<float>(WINDOW_WIDTH);
    const float h = static_cast<float>(WINDOW_HEIGHT);
    const float halfH = h * 0.5f;

    if (phase == ReaderPhase::AwaitSideCut) {
        drawCuttableEnvelope(kEnvX, kEnvY, kEnvW, kEnvH, cutProgress, 0.0f, 1.0f, 1.0f, 0.0f, false);

        // Guía visual de corte en el borde derecho
        const float cutLineX = kEnvX + kEnvW - kCutStripWidth;
        const float cutY = kEnvY + cutProgress * kEnvH;
        const float pulse = 0.5f + 0.5f * std::sin(hintPulseTime * 4.5f);

        for (float y = std::max(kEnvY + 4.0f, cutY); y < kEnvY + kEnvH - 8.0f; y += 12.0f) {
            DrawLineEx(Vector2{cutLineX, y}, Vector2{cutLineX, std::min(kEnvY + kEnvH - 4.0f, y + 6.0f)}, 2.0f, Color{255, 255, 255, 195});
        }

        if (!isCutting && cutProgress < 0.2f) {
            const Vector2 handle{cutLineX, kEnvY + 14.0f};
            DrawCircleV(handle, 13.0f + pulse * 4.0f, Color{255, 255, 255, 65});
            DrawCircleV(handle, 7.5f, Color{255, 255, 255, 210});

            const float arrowY = handle.y + 18.0f + pulse * 8.0f;
            DrawLineEx(Vector2{cutLineX, arrowY}, Vector2{cutLineX, arrowY + 22.0f}, 2.8f, Color{255, 255, 255, 220});
            DrawLineEx(Vector2{cutLineX - 6.5f, arrowY + 15.0f}, Vector2{cutLineX, arrowY + 22.0f}, 2.8f, Color{255, 255, 255, 220});
            DrawLineEx(Vector2{cutLineX + 6.5f, arrowY + 15.0f}, Vector2{cutLineX, arrowY + 22.0f}, 2.8f, Color{255, 255, 255, 220});

            DrawTextEx(font, "Cortá", Vector2{cutLineX + 26.0f, kEnvY + 6.0f}, 18.0f, 0.5f, Color{255, 255, 255, 225});
        } else {
            DrawCircleV(Vector2{cutLineX, cutY}, 8.0f, Color{255, 255, 255, 200});
        }
        return;
    }

    if (phase == ReaderPhase::SlideOutLetter) {
        const float t = std::clamp(phaseTimer / kSlideOutDuration, 0.0f, 1.0f);
        const float stripFade = 1.0f - std::clamp(t * 2.2f, 0.0f, 1.0f);
        const float stripFlyX = easeOutCubic(std::clamp(t * 2.0f, 0.0f, 1.0f)) * 46.0f;

        if (t < 0.55f) {
            const float slideT = easeInOutCubic(t / 0.55f);
            const float envShiftX = -35.0f * slideT;
            const float letterOutX = 240.0f * slideT;
            drawCuttableEnvelope(kEnvX + envShiftX, kEnvY, kEnvW, kEnvH, 1.0f, stripFlyX, stripFade, 1.0f, letterOutX, true);
        } else {
            const float settleT = (t - 0.55f) / 0.45f;
            const float envAlpha = 1.0f - easeOutCubic(settleT);
            const float envShiftX = -35.0f - 280.0f * easeInCubic(settleT);
            if (envAlpha > 0.02f) {
                drawCuttableEnvelope(kEnvX + envShiftX, kEnvY, kEnvW, kEnvH, 1.0f, 46.0f, 0.0f, envAlpha, 240.0f, false);
            }

            const float startW = kEnvW * 0.78f;
            const float startH = startW * (halfH / w);
            const float startX = (kEnvX - 35.0f) + (kEnvW - startW) * 0.5f + 240.0f;
            const float startY = kEnvY + (kEnvH - startH) * 0.5f;

            const float moveEased = easeOutBack(std::clamp(settleT, 0.0f, 1.0f));
            const float curW = startW + (w - startW) * moveEased;
            const float curH = startH + (halfH - startH) * moveEased;
            const float curX = startX + (0.0f - startX) * moveEased;
            const float curY = startY + (halfH - startY) * moveEased;
            drawFoldedLetter(Rectangle{curX, curY, curW, curH});
        }
        return;
    }

    if (phase == ReaderPhase::UnfoldLetter) {
        const float t = std::clamp(phaseTimer / kUnfoldDuration, 0.0f, 1.0f);

        // Mitad inferior estacionaria de la carta
        if (hasLetterSnapshot) {
            DrawTexturePro(
                letterSnapshot.texture,
                Rectangle{0.0f, 0.0f, w, -halfH},
                Rectangle{0.0f, halfH, w, halfH},
                Vector2{0.0f, 0.0f},
                0.0f,
                WHITE
            );
        }

        if (t < 0.5f) {
            // Reverso de la mitad superior levantándose desde la parte inferior hacia el pliegue
            const float liftT = easeInCubic(t * 2.0f);
            const float backH = std::max(1.0f, (halfH - 10.0f) * (1.0f - liftT));

            DrawRectangleRounded(
                Rectangle{24.0f, halfH + 4.0f, w - 48.0f, backH + 4.0f},
                0.04f,
                6,
                Color{0, 0, 0, static_cast<unsigned char>(30.0f * (1.0f - liftT))}
            );

            if (hasPaperTexture) {
                DrawTexturePro(
                    paperTexture,
                    Rectangle{0.0f, 0.0f, w, -halfH},
                    Rectangle{0.0f, halfH, w, backH},
                    Vector2{0.0f, 0.0f},
                    0.0f,
                    Color{242, 236, 224, 255}
                );
            }
        } else {
            // Mitad superior desplegándose hacia arriba
            const float openT = easeOutBack((t - 0.5f) * 2.0f);
            const float clamped = std::clamp(openT, 0.0f, 1.05f);
            const float topH = std::max(1.0f, halfH * clamped);
            const float topY = halfH - topH;

            if (hasLetterSnapshot) {
                DrawTexturePro(
                    letterSnapshot.texture,
                    Rectangle{0.0f, halfH, w, -halfH},
                    Rectangle{0.0f, topY, w, topH},
                    Vector2{0.0f, 0.0f},
                    0.0f,
                    WHITE
                );
            }
        }

        const float creaseAlpha = (1.0f - t) * 75.0f;
        DrawLineEx(Vector2{22.0f, halfH}, Vector2{w - 22.0f, halfH}, 2.0f, Color{120, 95, 70, static_cast<unsigned char>(creaseAlpha)});
        return;
    }

    // Lectura final de la carta desplegada
    if (hasLetterSnapshot) {
        DrawTexturePro(
            letterSnapshot.texture,
            Rectangle{0.0f, 0.0f, w, -h},
            Rectangle{0.0f, 0.0f, w, h},
            Vector2{0.0f, 0.0f},
            0.0f,
            WHITE
        );
    }

    const float btnScale = easeOutBack(std::clamp(closeBtnReveal, 0.0f, 1.0f));
    drawCloseButton(closeBtnRect, closeHoverAnim, btnScale);
}

void LetterReaderView::drawCuttableEnvelope(
    float envX,
    float envY,
    float envW,
    float envH,
    float cutNorm,
    float stripOffsetX,
    float stripAlpha,
    float bodyAlpha,
    float letterSlideOutX,
    bool drawLetter
) const {
    const Color rawEnv = argbToRayColor(envelope.getColor());
    const Color envColor = Fade(rawEnv, bodyAlpha);
    const Color innerShade = Fade(shadeColor(rawEnv, 0.70f), bodyAlpha);
    const Color sideShade = Fade(shadeColor(rawEnv, 0.93f), bodyAlpha);
    const Color botShade = Fade(shadeColor(rawEnv, 0.98f), bodyAlpha);
    const Color flapShade = Fade(shadeColor(rawEnv, 1.03f), bodyAlpha);
    const Color borderShade = Fade(shadeColor(rawEnv, 0.62f), bodyAlpha);

    const float bodyW = envW - kCutStripWidth;
    const Vector2 tl{envX, envY};
    const Vector2 trBody{envX + bodyW, envY};
    const Vector2 bl{envX, envY + envH};
    const Vector2 brBody{envX + bodyW, envY + envH};
    const Vector2 center{envX + bodyW * 0.5f, envY + envH * 0.53f};
    const Vector2 flapTip{envX + bodyW * 0.5f, envY + envH * 0.56f};

    // Sombra suave del sobre
    DrawRectangleRounded(
        Rectangle{envX + 4.0f, envY + 8.0f, bodyW, envH},
        0.04f,
        8,
        Color{0, 0, 0, static_cast<unsigned char>(40.0f * bodyAlpha)}
    );

    // Interior oscuro visible al abrirse por la derecha
    DrawRectangleRec(Rectangle{envX, envY, bodyW, envH}, innerShade);

    // Carta saliendo por el corte derecho
    if (drawLetter) {
        const float foldedW = envW * 0.78f;
        const float foldedH = foldedW * (static_cast<float>(WINDOW_HEIGHT) * 0.5f / static_cast<float>(WINDOW_WIDTH));
        const float foldedX = envX + (envW - foldedW) * 0.5f + letterSlideOutX;
        const float foldedY = envY + (envH - foldedH) * 0.5f;

        BeginScissorMode(static_cast<int>(envX + 10.0f), 0, WINDOW_WIDTH, WINDOW_HEIGHT);
        drawFoldedLetter(Rectangle{foldedX, foldedY, foldedW, foldedH});
        EndScissorMode();
    }

    // Cuerpo frontal del sobre (izquierda del corte)
    DrawRectangleRec(Rectangle{envX, envY, bodyW, envH}, envColor);
    drawTriangleSafe(tl, bl, center, sideShade);
    drawTriangleSafe(trBody, brBody, center, sideShade);
    drawTriangleSafe(bl, brBody, center, botShade);
    drawTriangleSafe(tl, trBody, flapTip, flapShade);

    DrawLineEx(tl, trBody, 1.5f, Fade(borderShade, 0.45f));
    DrawLineEx(bl, brBody, 1.5f, Fade(borderShade, 0.45f));
    DrawLineEx(bl, tl, 1.5f, Fade(borderShade, 0.45f));
    DrawLineEx(tl, flapTip, 1.4f, Fade(borderShade, 0.45f));
    DrawLineEx(trBody, flapTip, 1.4f, Fade(borderShade, 0.45f));

    drawWaxSeal(flapTip, 0.96f * bodyAlpha);

    // Tira derecha que se desprende al cortar
    if (stripAlpha > 0.02f) {
        const float peelShift = cutNorm * 6.0f + stripOffsetX;
        const float sx = trBody.x + peelShift;
        const Color stripFill = Fade(shadeColor(rawEnv, 0.96f), stripAlpha * bodyAlpha);
        DrawRectangleRec(Rectangle{sx, envY, kCutStripWidth, envH}, stripFill);
        DrawRectangleLinesEx(Rectangle{sx, envY, kCutStripWidth, envH}, 1.3f, Fade(borderShade, 0.45f * stripAlpha * bodyAlpha));
    }
}

void LetterReaderView::drawFoldedLetter(Rectangle dstRect) const {
    if (hasPaperTexture) {
        DrawTexturePro(
            paperTexture,
            Rectangle{0.0f, 0.0f, static_cast<float>(WINDOW_WIDTH), -static_cast<float>(WINDOW_HEIGHT) * 0.5f},
            dstRect,
            Vector2{0.0f, 0.0f},
            0.0f,
            Color{245, 239, 226, 255}
        );
    } else {
        DrawRectangleRounded(dstRect, 0.05f, 6, argbToRayColor(envelope.getLetter().getPaperColor()));
    }

    const Color ink = argbToRayColor(envelope.getLetter().getFontColor());
    const float lineW = dstRect.width * 0.52f;
    DrawLineEx(
        Vector2{dstRect.x + dstRect.width * 0.24f, dstRect.y + dstRect.height * 0.44f},
        Vector2{dstRect.x + dstRect.width * 0.24f + lineW, dstRect.y + dstRect.height * 0.44f},
        2.0f,
        Fade(ink, 0.26f)
    );
    DrawLineEx(
        Vector2{dstRect.x + dstRect.width * 0.30f, dstRect.y + dstRect.height * 0.60f},
        Vector2{dstRect.x + dstRect.width * 0.30f + lineW * 0.72f, dstRect.y + dstRect.height * 0.60f},
        2.0f,
        Fade(ink, 0.20f)
    );
}

void LetterReaderView::drawWaxSeal(Vector2 center, float scale) const {
    if (scale <= 0.01f) {
        return;
    }
    const float r = 18.0f * scale;
    DrawCircleV(Vector2{center.x, center.y + 2.0f}, r, Color{0, 0, 0, 42});
    DrawCircleV(center, r, Color{198, 40, 40, 255});
    DrawCircleV(center, r * 0.72f, Color{173, 28, 28, 255});
    const float hs = 4.0f * scale;
    DrawCircleV(Vector2{center.x - hs * 0.65f, center.y - hs * 0.25f}, hs * 0.65f, Color{245, 190, 190, 230});
    DrawCircleV(Vector2{center.x + hs * 0.65f, center.y - hs * 0.25f}, hs * 0.65f, Color{245, 190, 190, 230});
    drawTriangleSafe(
        Vector2{center.x - hs * 1.25f, center.y - hs * 0.05f},
        Vector2{center.x + hs * 1.25f, center.y - hs * 0.05f},
        Vector2{center.x, center.y + hs * 1.25f},
        Color{245, 190, 190, 230}
    );
}

void LetterReaderView::drawLetterTextAndSignature() const {
    const Letter& letter = envelope.getLetter();
    const Color inkColor = argbToRayColor(letter.getFontColor());

    const float leftMargin = 38.0f;
    const float topMargin = 38.0f;
    const float maxWidth = static_cast<float>(WINDOW_WIDTH) - 76.0f;
    const std::vector<int> cps = decodeUtf8Codepoints(letter.getText());

    float x = leftMargin;
    float y = topMargin;
    for (int cp : cps) {
        if (cp == '\n') {
            x = leftMargin;
            y += kLineSpacing;
            continue;
        }
        const float adv = measureCodepointAdvance(font, cp, kFontSize);
        if (x + adv > leftMargin + maxWidth && x > leftMargin) {
            x = leftMargin;
            y += kLineSpacing;
        }
        DrawTextCodepoint(font, cp, Vector2{x, y}, kFontSize, inkColor);
        x += adv + 0.5f;
    }

    const std::string& sender = envelope.getSender();
    const std::string sigLine = "Firma: " + (sender.empty() ? "Anónimo" : sender);
    DrawTextEx(
        font,
        sigLine.c_str(),
        Vector2{38.0f, static_cast<float>(WINDOW_HEIGHT) - 86.0f},
        kSigFontSize,
        0.5f,
        Fade(inkColor, 0.92f)
    );
}

void LetterReaderView::drawCloseButton(Rectangle rect, float hover, float revealScale) const {
    if (revealScale <= 0.01f) {
        return;
    }
    const float scale = (1.0f + 0.08f * hover) * revealScale;
    const float radius = (rect.width * 0.5f) * scale;
    const Vector2 center{rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f};

    DrawCircleV(Vector2{center.x, center.y + 2.0f}, radius, Color{0, 0, 0, 36});
    const Color fill{
        static_cast<unsigned char>(102 + (76 - 102) * hover),
        static_cast<unsigned char>(187 + (175 - 187) * hover),
        static_cast<unsigned char>(106 + (80 - 106) * hover),
        255
    };
    DrawCircleV(center, radius, fill);
    DrawCircleLinesV(center, radius, Color{255, 255, 255, 190});

    Vector2 p1{center.x - 6.5f * scale, center.y + 0.5f * scale};
    Vector2 p2{center.x - 1.5f * scale, center.y + 5.5f * scale};
    Vector2 p3{center.x + 7.5f * scale, center.y - 5.0f * scale};
    DrawLineEx(p1, p2, 2.8f, WHITE);
    DrawLineEx(p2, p3, 2.8f, WHITE);
}

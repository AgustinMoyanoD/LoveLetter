#include "mailbox_view.hpp"
#include "single_instance.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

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

Texture2D loadOptionalTexture(const std::string& filename, bool& outLoaded) {
    const std::string appDir = GetApplicationDirectory();
    const std::string candidates[] = {
        appDir + "assets/" + filename,
        appDir + "../assets/" + filename,
        "assets/" + filename
    };

    for (const auto& path : candidates) {
        if (FileExists(path.c_str())) {
            Texture2D tex = LoadTexture(path.c_str());
            if (tex.id != 0) {
                SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR);
                outLoaded = true;
                return tex;
            }
        }
    }
    outLoaded = false;
    return Texture2D{};
}

} // namespace

MailboxView::MailboxView(Mailbox& mailboxRef)
    : mailbox(mailboxRef) {}

MailboxView::~MailboxView() {
    unloadResources();
    if (initialized) {
        CloseWindow();
        initialized = false;
    }
}

bool MailboxView::runAndSelectNext(Envelope& outEnvelope, const std::function<bool()>& checkWake) {
    if (!mailbox.hasPending()) {
        return false;
    }

    SetConfigFlags(FLAG_WINDOW_TRANSPARENT | FLAG_WINDOW_UNDECORATED | FLAG_WINDOW_TOPMOST | FLAG_MSAA_4X_HINT);
    InitWindow(CORNER_WIDTH, CORNER_HEIGHT, "LoveLetter - Buzón");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    initialized = true;
    selected = false;
    shouldExit = false;
    bobTime = 0.0f;
    hoverAnim = 0.0f;

    loadResources();
    positionInBottomRight();
    ClearWindowState(FLAG_WINDOW_HIDDEN);
    single_instance::bringWindowToFront(GetWindowHandle());

    while (!WindowShouldClose() && !shouldExit) {
        if (checkWake && checkWake()) {
            shouldExit = true;
            break;
        }
        const float dt = std::min(GetFrameTime(), 0.05f);
        updateInput();
        updateAnimations(dt);

        BeginDrawing();
        ClearBackground(BLANK);
        draw();
        EndDrawing();
    }

    const bool didSelect = selected && mailbox.popNext(outEnvelope);

    unloadResources();
    CloseWindow();
    initialized = false;
    return didSelect;
}

void MailboxView::loadResources() {
    spriteSingle = loadOptionalTexture("mailbox_single.png", hasSpriteSingle);
    spriteStack = loadOptionalTexture("mailbox_stack.png", hasSpriteStack);

    std::vector<int> codepoints;
    for (int cp = 32; cp <= 255; ++cp) {
        codepoints.push_back(cp);
    }

    const char* fontPath = "C:/Windows/Fonts/segoepr.ttf";
    if (FileExists(fontPath)) {
        font = LoadFontEx(fontPath, 32, codepoints.data(), static_cast<int>(codepoints.size()));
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

void MailboxView::unloadResources() {
    sounds.shutdown();
    if (hasSpriteSingle) {
        UnloadTexture(spriteSingle);
        hasSpriteSingle = false;
    }
    if (hasSpriteStack) {
        UnloadTexture(spriteStack);
        hasSpriteStack = false;
    }
    if (hasCustomFont) {
        UnloadFont(font);
        hasCustomFont = false;
    }
}

void MailboxView::positionInBottomRight() {
    const int monitor = GetCurrentMonitor();
    const Vector2 monPos = GetMonitorPosition(monitor);
    const int monW = GetMonitorWidth(monitor);
    const int monH = GetMonitorHeight(monitor);
    SetWindowPosition(
        static_cast<int>(monPos.x) + monW - CORNER_WIDTH - 20,
        static_cast<int>(monPos.y) + monH - CORNER_HEIGHT - 56
    );
}

void MailboxView::updateInput() {
    if (!mailbox.hasPending()) {
        shouldExit = true;
        return;
    }

    const Vector2 mouse = GetMousePosition();
    const Rectangle hitBox{24.0f, 16.0f, CORNER_WIDTH - 48.0f, CORNER_HEIGHT - 32.0f};
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, hitBox)) {
        sounds.playButtonClick();
        selected = true;
        shouldExit = true;
    }
}

void MailboxView::updateAnimations(float dt) {
    bobTime += dt;
    const Vector2 mouse = GetMousePosition();
    const Rectangle hitBox{24.0f, 16.0f, CORNER_WIDTH - 48.0f, CORNER_HEIGHT - 32.0f};
    const float target = CheckCollisionPointRec(mouse, hitBox) ? 1.0f : 0.0f;
    hoverAnim += (target - hoverAnim) * std::min(1.0f, dt * 12.0f);
}

void MailboxView::draw() {
    Envelope nextEnv;
    if (!mailbox.tryPeekNext(nextEnv)) {
        return;
    }

    const MailboxSpriteType spriteType = mailbox.getSpriteType();
    const float bobY = std::sin(bobTime * 3.0f) * 4.5f;
    const float scale = 1.0f + hoverAnim * 0.06f;
    const Vector2 center{CORNER_WIDTH * 0.5f, CORNER_HEIGHT * 0.52f + bobY};
    const Color envColor = argbToRayColor(nextEnv.getColor());

    if (spriteType == MailboxSpriteType::SingleEnvelope && hasSpriteSingle) {
        const Rectangle src{0.0f, 0.0f, static_cast<float>(spriteSingle.width), static_cast<float>(spriteSingle.height)};
        const float drawW = 190.0f * scale;
        const float drawH = 128.0f * scale;
        DrawTexturePro(spriteSingle, src, Rectangle{center.x - drawW * 0.5f, center.y - drawH * 0.5f, drawW, drawH}, Vector2{0.0f, 0.0f}, 0.0f, WHITE);
    } else if (spriteType == MailboxSpriteType::StackedEnvelopes && hasSpriteStack) {
        const Rectangle src{0.0f, 0.0f, static_cast<float>(spriteStack.width), static_cast<float>(spriteStack.height)};
        const float drawW = 205.0f * scale;
        const float drawH = 136.0f * scale;
        DrawTexturePro(spriteStack, src, Rectangle{center.x - drawW * 0.5f, center.y - drawH * 0.5f, drawW, drawH}, Vector2{0.0f, 0.0f}, 0.0f, WHITE);
    } else {
        if (spriteType == MailboxSpriteType::StackedEnvelopes) {
            drawSealedEnvelopeGraphic(Vector2{center.x - 10.0f, center.y - 10.0f}, 168.0f, 108.0f, -6.0f, shadeColor(envColor, 0.88f), scale);
            drawSealedEnvelopeGraphic(Vector2{center.x + 8.0f, center.y - 4.0f}, 168.0f, 108.0f, 4.5f, shadeColor(envColor, 0.94f), scale);
        }
        drawSealedEnvelopeGraphic(center, 174.0f, 112.0f, 0.0f, envColor, scale);
    }

    if (spriteType == MailboxSpriteType::StackedEnvelopes) {
        const std::string badgeText = std::to_string(mailbox.pendingCount());
        const Vector2 badgePos{center.x + 74.0f * scale, center.y - 48.0f * scale};
        DrawCircleV(badgePos, 15.0f, Color{229, 57, 53, 255});
        DrawCircleLinesV(badgePos, 15.0f, Color{255, 255, 255, 220});
        const Vector2 textSz = MeasureTextEx(font, badgeText.c_str(), 18.0f, 0.5f);
        DrawTextEx(
            font,
            badgeText.c_str(),
            Vector2{badgePos.x - textSz.x * 0.5f, badgePos.y - textSz.y * 0.5f},
            18.0f,
            0.5f,
            WHITE
        );
    }
}

void MailboxView::drawSealedEnvelopeGraphic(
    Vector2 center,
    float w,
    float h,
    float angleDeg,
    Color envColor,
    float scale
) const {
    const float sw = w * scale;
    const float sh = h * scale;
    const float rad = angleDeg * (3.14159265f / 180.0f);
    const float cs = std::cos(rad);
    const float sn = std::sin(rad);

    auto rot = [&](float lx, float ly) -> Vector2 {
        return Vector2{center.x + lx * cs - ly * sn, center.y + lx * sn + ly * cs};
    };

    const float hw = sw * 0.5f;
    const float hh = sh * 0.5f;

    const Vector2 tl = rot(-hw, -hh);
    const Vector2 tr = rot(hw, -hh);
    const Vector2 bl = rot(-hw, hh);
    const Vector2 br = rot(hw, hh);
    const Vector2 mid = rot(0.0f, hh * 0.14f);
    const Vector2 flapTip = rot(0.0f, hh * 0.24f);

    const Color sideShade = shadeColor(envColor, 0.92f);
    const Color botShade = shadeColor(envColor, 0.98f);
    const Color flapShade = shadeColor(envColor, 1.03f);
    const Color lineColor = shadeColor(envColor, 0.62f);

    drawTriangleSafe(rot(-hw + 3.0f, -hh + 5.0f), rot(hw + 3.0f, -hh + 5.0f), rot(hw + 3.0f, hh + 5.0f), Color{0, 0, 0, 34});
    drawTriangleSafe(rot(-hw + 3.0f, -hh + 5.0f), rot(hw + 3.0f, hh + 5.0f), rot(-hw + 3.0f, hh + 5.0f), Color{0, 0, 0, 34});

    drawTriangleSafe(tl, tr, br, envColor);
    drawTriangleSafe(tl, br, bl, envColor);

    drawTriangleSafe(tl, bl, mid, sideShade);
    drawTriangleSafe(tr, br, mid, sideShade);
    drawTriangleSafe(bl, br, mid, botShade);
    drawTriangleSafe(tl, tr, flapTip, flapShade);

    DrawLineEx(tl, tr, 1.5f, Fade(lineColor, 0.45f));
    DrawLineEx(tr, br, 1.5f, Fade(lineColor, 0.45f));
    DrawLineEx(br, bl, 1.5f, Fade(lineColor, 0.45f));
    DrawLineEx(bl, tl, 1.5f, Fade(lineColor, 0.45f));
    DrawLineEx(tl, flapTip, 1.4f, Fade(lineColor, 0.45f));
    DrawLineEx(tr, flapTip, 1.4f, Fade(lineColor, 0.45f));

    drawWaxSeal(flapTip, scale * 0.72f);
}

void MailboxView::drawWaxSeal(Vector2 center, float scale) const {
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

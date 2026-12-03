#include "editor_view.hpp"
#include "embedded_assets.hpp"
#include "single_instance.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace {

constexpr float kFontSize = 28.0f;
constexpr float kSigFontSize = 24.0f;
constexpr float kLineSpacing = 36.0f;
constexpr float kCharPopDuration = 0.22f;
constexpr float kCaretWidth = 12.0f;
constexpr size_t kMaxSignatureChars = 32;

constexpr float kPreviewPauseDuration = 2.0f;
constexpr float kFoldDuration = 0.70f;
constexpr float kEnvRiseDuration = 0.65f;
constexpr float kInsertDuration = 0.58f;
constexpr float kSendWindUpDuration = 0.25f;
constexpr float kSendLaunchDuration = 0.65f;

constexpr float kEnvW = 310.0f;
constexpr float kEnvH = 200.0f;
constexpr float kEnvX = (EditorView::WINDOW_WIDTH - kEnvW) * 0.5f;
constexpr float kEnvBaseY = 222.0f;
constexpr float kFlapOpenHeight = 108.0f;
constexpr float kFlapClosedDepth = 112.0f;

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

std::string encodeCodepointUtf8(int codepoint) {
    int utf8Size = 0;
    const char* bytes = CodepointToUTF8(codepoint, &utf8Size);
    if (!bytes || utf8Size <= 0) {
        return {};
    }
    return std::string(bytes, static_cast<size_t>(utf8Size));
}

void popLastUtf8Char(std::string& str) {
    while (!str.empty()) {
        unsigned char last = static_cast<unsigned char>(str.back());
        str.pop_back();
        if ((last & 0xC0u) != 0x80u) {
            break;
        }
    }
}

std::string sanitizeClipboardUtf8(const char* raw, bool allowNewlines) {
    if (!raw) {
        return {};
    }
    std::string out;
    size_t i = 0;
    while (raw[i] != '\0') {
        unsigned char c = static_cast<unsigned char>(raw[i]);
        if (c == '\r') {
            ++i;
            continue;
        }
        if (c == '\n') {
            if (allowNewlines) {
                out.push_back('\n');
            }
            ++i;
            continue;
        }
        if (c < 32) {
            ++i;
            continue;
        }
        int byteCount = 0;
        int cp = GetCodepointNext(raw + i, &byteCount);
        if (byteCount <= 0) {
            break;
        }
        out += encodeCodepointUtf8(cp);
        i += static_cast<size_t>(byteCount);
    }
    return out;
}

std::string trimAsciiSpaces(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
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

float dampedImpactOffset(float impactTime) {
    if (impactTime < 0.0f || impactTime > 0.45f) {
        return 0.0f;
    }
    return std::sin(impactTime * 22.0f) * std::exp(-impactTime * 9.0f);
}

} // namespace

EditorView::EditorView(Editor& editorRef)
    : editor(editorRef) {
    const float btnSize = 36.0f;
    const float btnGap = 12.0f;

    const float rightEdge = static_cast<float>(WINDOW_WIDTH) - 34.0f;
    const float bottomEdge = static_cast<float>(WINDOW_HEIGHT) - 26.0f;
    tickBtnRect = {rightEdge - btnSize, bottomEdge - btnSize, btnSize, btnSize};
    crossBtnRect = {tickBtnRect.x - btnGap - btnSize, bottomEdge - btnSize, btnSize, btnSize};

    const float envRight = kEnvX + kEnvW - 14.0f;
    const float envBottom = kEnvBaseY + kEnvH + 14.0f;
    readyTickBtnRect = {envRight - btnSize, envBottom - btnSize, btnSize, btnSize};
    readyCrossBtnRect = {readyTickBtnRect.x - btnGap - btnSize, envBottom - btnSize, btnSize, btnSize};
}

EditorView::~EditorView() {
    unloadResources();
    if (initialized) {
        CloseWindow();
        initialized = false;
    }
}

void EditorView::show() {
    openVisible = true;
    shouldExit = false;
    if (initialized) {
        const int monitor = GetCurrentMonitor();
        const Vector2 monPos = GetMonitorPosition(monitor);
        const int monW = GetMonitorWidth(monitor);
        const int monH = GetMonitorHeight(monitor);
        SetWindowPosition(
            static_cast<int>(monPos.x) + (monW - WINDOW_WIDTH) / 2,
            static_cast<int>(monPos.y) + (monH - WINDOW_HEIGHT) / 2
        );
        ClearWindowState(FLAG_WINDOW_HIDDEN);
    }
}

void EditorView::hide() {
    openVisible = false;
    shouldExit = true;
}

void EditorView::run() {
    SetConfigFlags(FLAG_WINDOW_TRANSPARENT | FLAG_WINDOW_UNDECORATED | FLAG_MSAA_4X_HINT);
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "LoveLetter");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    initialized = true;

    const int monitor = GetCurrentMonitor();
    const Vector2 monPos = GetMonitorPosition(monitor);
    const int monW = GetMonitorWidth(monitor);
    const int monH = GetMonitorHeight(monitor);
    SetWindowPosition(
        static_cast<int>(monPos.x) + (monW - WINDOW_WIDTH) / 2,
        static_cast<int>(monPos.y) + (monH - WINDOW_HEIGHT) / 2
    );

    if (openVisible) {
        ClearWindowState(FLAG_WINDOW_HIDDEN);
        single_instance::bringWindowToFront(GetWindowHandle());
    } else {
        SetWindowState(FLAG_WINDOW_HIDDEN);
    }

    loadResources();

    editor.setOnChangeCallback([this](const Envelope& env, EditorState state) {
        syncFromModel(env, state);
    });
    syncFromModel(editor.getEnvelope(), editor.getState());

    while (!WindowShouldClose() && !shouldExit) {
        const float dt = std::min(GetFrameTime(), 0.05f);
        updateInput(dt);
        updateAnimations(dt);

        if (snapshotDirty) {
            captureLetterSnapshot();
            snapshotDirty = false;
        }

        BeginDrawing();
        ClearBackground(BLANK);
        if (openVisible) {
            draw();
        }
        EndDrawing();
    }
}

void EditorView::loadResources() {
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

    rebuildPaperTexture(editor.getLetter().getPaperColor());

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

void EditorView::unloadResources() {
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

void EditorView::rebuildPaperTexture(uint32_t paperColorArgb) {
    cachedPaperColor = paperColorArgb;
    if (hasPaperTexture) {
        UnloadTexture(paperTexture);
        hasPaperTexture = false;
    }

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

void EditorView::captureLetterSnapshot() {
    if (!hasLetterSnapshot) {
        return;
    }

    for (float& age : bodyCharAges) {
        age = kCharPopDuration;
    }
    for (float& age : sigCharAges) {
        age = kCharPopDuration;
    }
    sigRevealAnim = 1.0f;

    BeginTextureMode(letterSnapshot);
    ClearBackground(BLANK);

    if (hasPaperTexture) {
        DrawTexture(paperTexture, 0, 0, WHITE);
    } else {
        DrawRectangleRounded(
            Rectangle{12.0f, 12.0f, static_cast<float>(WINDOW_WIDTH - 24), static_cast<float>(WINDOW_HEIGHT - 24)},
            0.04f, 8, argbToRayColor(editor.getLetter().getPaperColor())
        );
    }

    const Color inkColor = argbToRayColor(editor.getLetter().getFontColor());
    drawWrappedBody(inkColor, false);
    drawSignatureArea(inkColor, false);
    EndTextureMode();
}

void EditorView::syncFromModel(const Envelope& env, EditorState state) {
    const Letter& letter = env.getLetter();
    if (initialized && letter.getPaperColor() != cachedPaperColor) {
        rebuildPaperTexture(letter.getPaperColor());
    }

    if (bodyText != letter.getText()) {
        bodyText = letter.getText();
        const size_t cpCount = decodeUtf8Codepoints(bodyText).size();
        if (syncingFromInput) {
            bodyCharAges.resize(cpCount, 0.0f);
        } else {
            bodyCharAges.assign(cpCount, kCharPopDuration);
        }
    }

    if (state == EditorState::Writing) {
        packPhase = PackPhase::None;
        packTimer = 0.0f;
        foldBounce = 0.0f;
        envImpactTime = -1.0f;
        flapProgress = 0.0f;
        flapTarget = 0.0f;
        sealPopAnim = 0.0f;
        readyBtnReveal = 0.0f;
        isDraggingFlap = false;
        sendWhooshPlayed = false;
        snapshotDirty = false;
        if (env.getSender().empty()) {
            signatureText.clear();
            sigCharAges.clear();
        }
    } else if (state == EditorState::Packaging) {
        packPhase = PackPhase::PreviewPause;
        packTimer = 0.0f;
        foldBounce = 0.0f;
        envImpactTime = -1.0f;
        flapProgress = 0.0f;
        flapTarget = 0.0f;
        sealPopAnim = 0.0f;
        readyBtnReveal = 0.0f;
        isDraggingFlap = false;
        sendWhooshPlayed = false;
        snapshotDirty = true;
    } else if (state == EditorState::ReadyToSend) {
        packPhase = PackPhase::Sealed;
        flapProgress = 1.0f;
        flapTarget = 1.0f;
        sendWhooshPlayed = false;
    }
}

Rectangle EditorView::activeTickRect() const {
    return (editor.getState() == EditorState::ReadyToSend) ? readyTickBtnRect : tickBtnRect;
}

Rectangle EditorView::activeCrossRect() const {
    return (editor.getState() == EditorState::ReadyToSend) ? readyCrossBtnRect : crossBtnRect;
}

Vector2 EditorView::getFlapTipPosition(float envX, float envY, float envW, float flapNorm) const {
    const float openTipY = envY - kFlapOpenHeight;
    const float closedTipY = envY + kFlapClosedDepth;
    const float tipY = openTipY + (closedTipY - openTipY) * flapNorm;
    return Vector2{envX + envW * 0.5f, tipY};
}

void EditorView::updateTextBuffer(
    std::string& buffer,
    std::vector<float>& ages,
    bool allowNewlines,
    size_t maxChars,
    bool syncToEditor
) {
    bool modified = false;
    bool typed = false;
    bool entered = false;
    bool deleted = false;

    int ch = GetCharPressed();
    while (ch > 0) {
        if (ch >= 32) {
            std::string candidate = buffer + encodeCodepointUtf8(ch);
            if (syncToEditor) {
                const std::string beforeText = buffer;
                syncingFromInput = true;
                editor.setText(candidate);
                syncingFromInput = false;
                if (buffer != beforeText) {
                    modified = true;
                    typed = true;
                }
            } else if (decodeUtf8Codepoints(candidate).size() <= maxChars) {
                buffer = std::move(candidate);
                ages.push_back(0.0f);
                modified = true;
                typed = true;
            }
        }
        ch = GetCharPressed();
    }

    if (allowNewlines && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER))) {
        std::string candidate = buffer + "\n";
        if (syncToEditor) {
            const std::string beforeText = buffer;
            syncingFromInput = true;
            editor.setText(candidate);
            syncingFromInput = false;
            if (buffer != beforeText) {
                modified = true;
                entered = true;
            }
        }
    }

    if ((IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_V)) {
        std::string pasted = sanitizeClipboardUtf8(GetClipboardText(), allowNewlines);
        if (!pasted.empty()) {
            if (syncToEditor) {
                const std::string beforeText = buffer;
                syncingFromInput = true;
                editor.setText(buffer + pasted);
                syncingFromInput = false;
                if (buffer != beforeText) {
                    modified = true;
                    typed = true;
                }
            } else {
                for (int cp : decodeUtf8Codepoints(pasted)) {
                    if (ages.size() >= maxChars) {
                        break;
                    }
                    buffer += encodeCodepointUtf8(cp);
                    ages.push_back(0.0f);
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
        backspaceRepeatTimer += GetFrameTime();
        if (backspaceRepeatTimer >= 0.045f) {
            doBackspace = true;
            backspaceRepeatTimer = 0.0f;
        }
    } else {
        backspaceRepeatTimer = 0.0f;
    }

    if (doBackspace && !buffer.empty()) {
        popLastUtf8Char(buffer);
        if (!ages.empty()) {
            ages.pop_back();
        }
        if (syncToEditor) {
            syncingFromInput = true;
            editor.setText(buffer);
            syncingFromInput = false;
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
        } else {
            caretPunch = 1.0f;
            caretDeletePunch = 0.0f;
            if (entered) {
                sounds.playEnter();
            } else if (typed) {
                sounds.playType();
            }
        }
    }
}

void EditorView::updatePackagingInput(float dt) {
    (void)dt;
    const Vector2 mouse = GetMousePosition();
    const EditorState state = editor.getState();

    if (state == EditorState::ReadyToSend && packPhase == PackPhase::Sealed) {
        const bool overTick = CheckCollisionPointRec(mouse, readyTickBtnRect);
        const bool overCross = CheckCollisionPointRec(mouse, readyCrossBtnRect);

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (overCross) {
                sounds.playButtonClick();
                editor.discard();
                return;
            }
            if (overTick) {
                sounds.playButtonClick();
                packPhase = PackPhase::SendLaunch;
                packTimer = 0.0f;
                sendWhooshPlayed = false;
                launchStartWinPos = GetWindowPosition();
                const int mon = GetCurrentMonitor();
                launchEndWinX = GetMonitorPosition(mon).x + static_cast<float>(GetMonitorWidth(mon)) + 40.0f;
                return;
            }
            isDragging = true;
            dragOffset = mouse;
        }
    } else if (packPhase == PackPhase::SendLaunch) {
        return;
    } else if (packPhase == PackPhase::AwaitSealDrag) {
        const Vector2 tip = getFlapTipPosition(kEnvX, kEnvBaseY, kEnvW, flapProgress);
        const Vector2 leftCorner{kEnvX, kEnvBaseY};
        const Vector2 rightCorner{kEnvX + kEnvW, kEnvBaseY};

        const float dx = mouse.x - tip.x;
        const float dy = mouse.y - tip.y;
        const bool nearTip = (dx * dx + dy * dy) <= (46.0f * 46.0f);
        const bool inFlapTri = CheckCollisionPointTriangle(mouse, leftCorner, rightCorner, tip);

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (nearTip || inFlapTri) {
                isDraggingFlap = true;
            } else {
                isDragging = true;
                dragOffset = mouse;
            }
        }

        if (isDraggingFlap) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                const float openTipY = kEnvBaseY - kFlapOpenHeight;
                const float closedTipY = kEnvBaseY + kFlapClosedDepth;
                flapTarget = std::clamp((mouse.y - openTipY) / (closedTipY - openTipY), 0.0f, 1.0f);
                if (flapTarget >= 0.94f) {
                    flapTarget = 1.0f;
                    flapProgress = 1.0f;
                    isDraggingFlap = false;
                    envImpactTime = 0.0f;
                    sealPopAnim = 0.0f;
                    sounds.playWaxSeal();
                    editor.markSealed();
                    return;
                }
            } else {
                isDraggingFlap = false;
                if (flapTarget >= 0.72f) {
                    flapTarget = 1.0f;
                    envImpactTime = 0.0f;
                    sealPopAnim = 0.0f;
                    sounds.playWaxSeal();
                    editor.markSealed();
                    return;
                }
                flapTarget = 0.0f;
            }
        }
    } else {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            isDragging = true;
            dragOffset = mouse;
        }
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
}

void EditorView::updateInput(float dt) {
    if (!openVisible) {
        return;
    }

    const EditorState state = editor.getState();
    if (state == EditorState::Packaging || state == EditorState::ReadyToSend) {
        updatePackagingInput(dt);
        return;
    }

    const Vector2 mouse = GetMousePosition();
    const bool overTick = CheckCollisionPointRec(mouse, tickBtnRect);
    const bool overCross = CheckCollisionPointRec(mouse, crossBtnRect);

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (overCross) {
            sounds.playButtonClick();
            editor.discard();
            return;
        }
        if (overTick) {
            sounds.playButtonClick();
            if (state == EditorState::Writing) {
                editor.acceptLetter();
                caretTimer = 0.0f;
            } else {
                const std::string trimmed = trimAsciiSpaces(signatureText);
                if (!trimmed.empty()) {
                    editor.signLetter(trimmed);
                }
            }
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

    if (state == EditorState::Writing) {
        updateTextBuffer(bodyText, bodyCharAges, true, Letter::MAX_CHARS, true);
    } else {
        updateTextBuffer(signatureText, sigCharAges, false, kMaxSignatureChars, false);
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
            const std::string trimmed = trimAsciiSpaces(signatureText);
            if (!trimmed.empty()) {
                sounds.playEnter();
                editor.signLetter(trimmed);
                return;
            }
        }
    }
}

void EditorView::updateAnimations(float dt) {
    caretTimer += dt;
    hintPulseTime += dt;
    caretPunch = std::max(0.0f, caretPunch - dt * 6.5f);
    caretDeletePunch = std::max(0.0f, caretDeletePunch - dt * 6.0f);

    for (float& age : bodyCharAges) {
        if (age < kCharPopDuration) {
            age = std::min(kCharPopDuration, age + dt);
        }
    }
    for (float& age : sigCharAges) {
        if (age < kCharPopDuration) {
            age = std::min(kCharPopDuration, age + dt);
        }
    }

    const EditorState state = editor.getState();
    const float targetReveal = (state != EditorState::Writing) ? 1.0f : 0.0f;
    sigRevealAnim += (targetReveal - sigRevealAnim) * std::min(1.0f, dt * 10.0f);

    if (envImpactTime >= 0.0f) {
        envImpactTime += dt;
        if (envImpactTime > 0.5f) {
            envImpactTime = -1.0f;
        }
    }

    if (state == EditorState::Packaging) {
        packTimer += dt;
        if (packPhase == PackPhase::PreviewPause) {
            if (packTimer >= kPreviewPauseDuration) {
                packPhase = PackPhase::Folding;
                packTimer = 0.0f;
                sounds.playPaperFold();
            }
        } else if (packPhase == PackPhase::Folding) {
            if (packTimer >= kFoldDuration) {
                packPhase = PackPhase::EnvelopeRise;
                packTimer = 0.0f;
                sounds.playEnvelopeRise();
            }
        } else if (packPhase == PackPhase::EnvelopeRise) {
            if (packTimer >= kEnvRiseDuration) {
                packPhase = PackPhase::InsertLetter;
                packTimer = 0.0f;
                sounds.playLetterInsert();
            }
        } else if (packPhase == PackPhase::InsertLetter) {
            if (packTimer >= kInsertDuration) {
                packPhase = PackPhase::AwaitSealDrag;
                packTimer = 0.0f;
                envImpactTime = 0.0f;
            }
        } else if (packPhase == PackPhase::AwaitSealDrag) {
            flapProgress += (flapTarget - flapProgress) * std::min(1.0f, dt * 18.0f);
        }
    } else if (state == EditorState::ReadyToSend) {
        flapProgress += (1.0f - flapProgress) * std::min(1.0f, dt * 20.0f);
        sealPopAnim = std::min(1.0f, sealPopAnim + dt * 4.5f);
        if (packPhase == PackPhase::SendLaunch) {
            packTimer += dt;
            if (packTimer < kSendWindUpDuration) {
                const float u = easeOutCubic(std::clamp(packTimer / kSendWindUpDuration, 0.0f, 1.0f));
                const int winX = static_cast<int>(launchStartWinPos.x - 44.0f * u);
                SetWindowPosition(winX, static_cast<int>(launchStartWinPos.y));
            } else {
                if (!sendWhooshPlayed) {
                    sounds.playSendWhoosh();
                    sendWhooshPlayed = true;
                }
                const float d = std::clamp((packTimer - kSendWindUpDuration) / (kSendLaunchDuration - kSendWindUpDuration), 0.0f, 1.0f);
                const float dashT = easeInCubic(d);
                const float startDashX = launchStartWinPos.x - 44.0f;
                const int winX = static_cast<int>(startDashX + (launchEndWinX - startDashX) * dashT);
                SetWindowPosition(winX, static_cast<int>(launchStartWinPos.y));
            }
            if (packTimer >= kSendLaunchDuration) {
                editor.confirmSend();
                return;
            }
        } else {
            readyBtnReveal = std::min(1.0f, readyBtnReveal + dt * 4.0f);
        }
    }

    const Vector2 mouse = GetMousePosition();
    const bool hasButtons = (state == EditorState::Writing || state == EditorState::AwaitingSignature || (state == EditorState::ReadyToSend && packPhase == PackPhase::Sealed));
    const float targetTick = (hasButtons && CheckCollisionPointRec(mouse, activeTickRect())) ? 1.0f : 0.0f;
    const float targetCross = (hasButtons && CheckCollisionPointRec(mouse, activeCrossRect())) ? 1.0f : 0.0f;
    tickHoverAnim += (targetTick - tickHoverAnim) * std::min(1.0f, dt * 14.0f);
    crossHoverAnim += (targetCross - crossHoverAnim) * std::min(1.0f, dt * 14.0f);
}

void EditorView::draw() {
    const EditorState state = editor.getState();
    if (state == EditorState::Packaging || state == EditorState::ReadyToSend) {
        drawPackagingScene();
        return;
    }

    if (hasPaperTexture) {
        DrawTexture(paperTexture, 0, 0, WHITE);
    } else {
        DrawRectangleRounded(
            Rectangle{12.0f, 12.0f, static_cast<float>(WINDOW_WIDTH - 24), static_cast<float>(WINDOW_HEIGHT - 24)},
            0.04f, 8, argbToRayColor(editor.getLetter().getPaperColor())
        );
    }

    const Color inkColor = argbToRayColor(editor.getLetter().getFontColor());
    drawWrappedBody(inkColor, state == EditorState::Writing);

    if (sigRevealAnim > 0.01f) {
        drawSignatureArea(inkColor, state == EditorState::AwaitingSignature);
    }

    const size_t charCount = bodyCharAges.size();
    const std::string counterText = std::to_string(charCount) + "/" + std::to_string(Letter::MAX_CHARS);
    DrawTextEx(
        font,
        counterText.c_str(),
        Vector2{36.0f, static_cast<float>(WINDOW_HEIGHT) - 44.0f},
        18.0f,
        0.5f,
        Fade(inkColor, 0.55f)
    );

    drawCircleButton(crossBtnRect, false, crossHoverAnim, 1.0f);
    drawCircleButton(tickBtnRect, true, tickHoverAnim, 1.0f);
}

void EditorView::drawPackagingScene() {
    const float w = static_cast<float>(WINDOW_WIDTH);
    const float h = static_cast<float>(WINDOW_HEIGHT);
    const float halfH = h * 0.5f;

    if (packPhase == PackPhase::PreviewPause) {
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
        return;
    }

    if (packPhase == PackPhase::Folding) {
        const float t = std::clamp(packTimer / kFoldDuration, 0.0f, 1.0f);

        // Mitad inferior fija de la carta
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
            const float foldT = easeInCubic(t * 2.0f);
            const float topH = std::max(1.0f, halfH * (1.0f - foldT));
            const float topY = halfH - topH;
            const unsigned char shade = static_cast<unsigned char>(255.0f - 45.0f * foldT);
            if (hasLetterSnapshot) {
                DrawTexturePro(
                    letterSnapshot.texture,
                    Rectangle{0.0f, halfH, w, -halfH},
                    Rectangle{0.0f, topY, w, topH},
                    Vector2{0.0f, 0.0f},
                    0.0f,
                    Color{shade, shade, shade, 255}
                );
            }
        } else {
            const float unfoldT = easeOutBack((t - 0.5f) * 2.0f);
            const float clamped = std::clamp(unfoldT, 0.0f, 1.06f);
            const float backH = std::max(1.0f, (halfH - 10.0f) * clamped);

            DrawRectangleRounded(
                Rectangle{24.0f, halfH + 4.0f, w - 48.0f, std::min(halfH - 12.0f, backH + 6.0f)},
                0.04f,
                6,
                Color{0, 0, 0, static_cast<unsigned char>(34.0f * std::min(1.0f, clamped))}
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
        }

        DrawLineEx(Vector2{22.0f, halfH}, Vector2{w - 22.0f, halfH}, 2.0f, Color{120, 95, 70, 80});
        return;
    }

    if (packPhase == PackPhase::EnvelopeRise) {
        const float t = std::clamp(packTimer / kEnvRiseDuration, 0.0f, 1.0f);
        const float letterEased = easeInOutCubic(t);
        const float envEased = easeOutBack(t);

        // Carta plegada se achica y retrocede hacia arriba
        const float targetW = kEnvW * 0.78f;
        const float targetH = targetW * (halfH / w);
        const float curW = w + (targetW - w) * letterEased;
        const float curH = halfH + (targetH - halfH) * letterEased;
        const float curX = (w - curW) * 0.5f;
        const float curY = halfH + (18.0f - halfH) * letterEased;
        drawFoldedLetterRect(Rectangle{curX, curY, curW, curH}, 1.0f);

        // Sobre aparece desde abajo
        const float envOffsetY = (1.0f - envEased) * 290.0f;
        drawEnvelopeScene(kEnvX, kEnvBaseY + envOffsetY, kEnvW, kEnvH, 0.0f, false, 0.0f, false);
        return;
    }

    const float impactWave = dampedImpactOffset(envImpactTime);
    const float envScaleX = 1.0f + impactWave * 0.045f;
    const float envScaleY = 1.0f - impactWave * 0.065f;
    const float envW = kEnvW * envScaleX;
    const float envH = kEnvH * envScaleY;
    const float envX = (w - envW) * 0.5f;
    const float envY = kEnvBaseY + (kEnvH - envH) * 0.5f + std::max(0.0f, impactWave) * 7.0f;

    if (packPhase == PackPhase::InsertLetter) {
        const float t = std::clamp(packTimer / kInsertDuration, 0.0f, 1.0f);
        const float dropT = easeInCubic(t);
        const float insertY = 18.0f + (kEnvBaseY + 34.0f - 18.0f) * dropT;
        drawEnvelopeScene(envX, envY, envW, envH, 0.0f, false, insertY, true);
        return;
    }

    if (packPhase == PackPhase::SendLaunch) {
        float scaleX = 1.0f;
        float scaleY = 1.0f;

        if (packTimer < kSendWindUpDuration) {
            const float u = easeOutCubic(std::clamp(packTimer / kSendWindUpDuration, 0.0f, 1.0f));
            scaleX = 1.0f - 0.08f * u;
            scaleY = 1.0f + 0.06f * u;
        } else {
            const float d = std::clamp((packTimer - kSendWindUpDuration) / (kSendLaunchDuration - kSendWindUpDuration), 0.0f, 1.0f);
            const float stretchT = std::min(1.0f, d * 2.5f);
            scaleX = 0.92f + 0.22f * stretchT;
            scaleY = 1.06f - 0.16f * stretchT;
        }

        const float launchW = kEnvW * scaleX;
        const float launchH = kEnvH * scaleY;
        const float launchX = (w - launchW) * 0.5f;
        const float launchY = kEnvBaseY + (kEnvH - launchH) * 0.5f;

        drawEnvelopeScene(launchX, launchY, launchW, launchH, 1.0f, false, 0.0f, false);
        drawWaxSeal(getFlapTipPosition(launchX, launchY, launchW, 1.0f), 1.0f);
        return;
    }

    const bool showPeek = (flapProgress < 0.65f);
    const float peekY = envY + 34.0f;
    drawEnvelopeScene(envX, envY, envW, envH, flapProgress, showPeek, peekY, showPeek);

    if (packPhase == PackPhase::AwaitSealDrag) {
        const Vector2 tip = getFlapTipPosition(envX, envY, envW, flapProgress);
        const float pulse = 0.5f + 0.5f * std::sin(hintPulseTime * 4.2f);

        if (!isDraggingFlap && flapProgress < 0.2f) {
            DrawCircleV(tip, 14.0f + pulse * 4.0f, Color{255, 255, 255, 65});
            DrawCircleV(tip, 8.0f, Color{255, 255, 255, 195});

            const float arrowY = tip.y + 18.0f + pulse * 8.0f;
            DrawLineEx(Vector2{tip.x, arrowY}, Vector2{tip.x, arrowY + 20.0f}, 2.8f, Color{255, 255, 255, 210});
            DrawLineEx(Vector2{tip.x - 7.0f, arrowY + 13.0f}, Vector2{tip.x, arrowY + 20.0f}, 2.8f, Color{255, 255, 255, 210});
            DrawLineEx(Vector2{tip.x + 7.0f, arrowY + 13.0f}, Vector2{tip.x, arrowY + 20.0f}, 2.8f, Color{255, 255, 255, 210});
        } else {
            DrawCircleV(tip, 9.0f, Color{255, 255, 255, 180});
        }
        return;
    }

    if (editor.getState() == EditorState::ReadyToSend) {
        const Vector2 sealCenter = getFlapTipPosition(envX, envY, envW, 1.0f);
        const float sealScale = easeOutBack(std::clamp(sealPopAnim, 0.0f, 1.0f));
        drawWaxSeal(sealCenter, sealScale);

        const float btnScale = easeOutBack(std::clamp(readyBtnReveal, 0.0f, 1.0f));
        drawCircleButton(readyCrossBtnRect, false, crossHoverAnim, btnScale);
        drawCircleButton(readyTickBtnRect, true, tickHoverAnim, btnScale);
    }
}

void EditorView::drawFoldedLetterRect(Rectangle dstRect, float foldShadow) const {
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
        DrawRectangleRounded(dstRect, 0.05f, 6, argbToRayColor(editor.getLetter().getPaperColor()));
    }

    const Color ink = argbToRayColor(editor.getLetter().getFontColor());
    const float lineW = dstRect.width * 0.52f;
    DrawLineEx(
        Vector2{dstRect.x + dstRect.width * 0.24f, dstRect.y + dstRect.height * 0.44f},
        Vector2{dstRect.x + dstRect.width * 0.24f + lineW, dstRect.y + dstRect.height * 0.44f},
        2.0f,
        Fade(ink, 0.28f * foldShadow)
    );
    DrawLineEx(
        Vector2{dstRect.x + dstRect.width * 0.30f, dstRect.y + dstRect.height * 0.60f},
        Vector2{dstRect.x + dstRect.width * 0.30f + lineW * 0.72f, dstRect.y + dstRect.height * 0.60f},
        2.0f,
        Fade(ink, 0.22f * foldShadow)
    );
}

void EditorView::drawEnvelopeScene(
    float envX,
    float envY,
    float envW,
    float envH,
    float flapNorm,
    bool showPeekingLetter,
    float letterInsertY,
    bool drawFoldedLetterInside
) {
    const Color envColor = argbToRayColor(editor.getEnvelope().getColor());
    const Color backShade = shadeColor(envColor, 0.80f);
    const Color innerShade = shadeColor(envColor, 0.70f);
    const Color sideShade = shadeColor(envColor, 0.93f);
    const Color bottomShade = shadeColor(envColor, 0.98f);
    const Color flapColor = shadeColor(envColor, flapNorm < 0.5f ? 0.86f : 1.03f);
    const Color borderShade = shadeColor(envColor, 0.62f);

    const Vector2 topLeft{envX, envY};
    const Vector2 topRight{envX + envW, envY};
    const Vector2 botLeft{envX, envY + envH};
    const Vector2 botRight{envX + envW, envY + envH};
    const Vector2 center{envX + envW * 0.5f, envY + envH * 0.53f};
    const Vector2 flapTip = getFlapTipPosition(envX, envY, envW, flapNorm);

    // Sombra suave debajo del sobre
    DrawRectangleRounded(
        Rectangle{envX + 4.0f, envY + 8.0f, envW, envH},
        0.04f,
        8,
        Color{0, 0, 0, 42}
    );

    // Interior oscuro del bolsillo
    DrawRectangleRec(Rectangle{envX, envY, envW, envH}, innerShade);

    // Solapa superior abierta (detrás de la carta cuando todavía apunta hacia arriba)
    if (flapNorm < 0.5f) {
        drawTriangleSafe(topLeft, topRight, flapTip, flapColor);
        DrawLineEx(topLeft, flapTip, 1.5f, Fade(borderShade, 0.45f));
        DrawLineEx(topRight, flapTip, 1.5f, Fade(borderShade, 0.45f));
    }

    // Carta plegada entrando al sobre (recortada al borde inferior del sobre)
    if (drawFoldedLetterInside || showPeekingLetter) {
        const float foldedW = envW * 0.78f;
        const float foldedH = foldedW * (static_cast<float>(WINDOW_HEIGHT) * 0.5f / static_cast<float>(WINDOW_WIDTH));
        const float foldedX = envX + (envW - foldedW) * 0.5f;

        BeginScissorMode(0, 0, WINDOW_WIDTH, static_cast<int>(envY + envH - 3.0f));
        drawFoldedLetterRect(Rectangle{foldedX, letterInsertY, foldedW, foldedH}, 1.0f);
        EndScissorMode();
    }

    // Bolsillo frontal: solapas laterales + solapa inferior
    drawTriangleSafe(topLeft, botLeft, center, sideShade);
    drawTriangleSafe(topRight, botRight, center, sideShade);
    drawTriangleSafe(botLeft, botRight, center, bottomShade);

    // Líneas sutiles de pliegue del bolsillo
    DrawLineEx(topLeft, center, 1.4f, Fade(borderShade, 0.35f));
    DrawLineEx(topRight, center, 1.4f, Fade(borderShade, 0.35f));
    DrawLineEx(botLeft, center, 1.4f, Fade(borderShade, 0.42f));
    DrawLineEx(botRight, center, 1.4f, Fade(borderShade, 0.42f));
    DrawRectangleLinesEx(Rectangle{envX, envY, envW, envH}, 1.5f, Fade(borderShade, 0.45f));
    (void)backShade;

    // Solapa superior plegándose por delante al sellar
    if (flapNorm >= 0.5f) {
        // Sombra de la solapa cerrándose
        drawTriangleSafe(
            topLeft,
            topRight,
            Vector2{flapTip.x, flapTip.y + 5.0f},
            Color{0, 0, 0, 28}
        );
        drawTriangleSafe(topLeft, topRight, flapTip, flapColor);
        DrawLineEx(topLeft, flapTip, 1.6f, Fade(borderShade, 0.50f));
        DrawLineEx(topRight, flapTip, 1.6f, Fade(borderShade, 0.50f));
        DrawLineEx(topLeft, topRight, 1.4f, Fade(borderShade, 0.40f));
    }
}

void EditorView::drawWaxSeal(Vector2 center, float scale) const {
    if (scale <= 0.01f) {
        return;
    }
    const float r = 19.0f * scale;
    DrawCircleV(Vector2{center.x, center.y + 2.5f}, r, Color{0, 0, 0, 48});
    DrawCircleV(center, r, Color{198, 40, 40, 255});
    DrawCircleV(center, r * 0.72f, Color{173, 28, 28, 255});
    DrawCircleLinesV(center, r * 0.72f, Color{239, 154, 154, 140});

    // Corazón pequeño en relieve dentro del sello
    const float hs = 4.2f * scale;
    DrawCircleV(Vector2{center.x - hs * 0.65f, center.y - hs * 0.25f}, hs * 0.65f, Color{245, 190, 190, 230});
    DrawCircleV(Vector2{center.x + hs * 0.65f, center.y - hs * 0.25f}, hs * 0.65f, Color{245, 190, 190, 230});
    drawTriangleSafe(
        Vector2{center.x - hs * 1.25f, center.y - hs * 0.05f},
        Vector2{center.x + hs * 1.25f, center.y - hs * 0.05f},
        Vector2{center.x, center.y + hs * 1.25f},
        Color{245, 190, 190, 230}
    );
}

void EditorView::drawWrappedBody(Color inkColor, bool showCaret) {
    const float leftMargin = 38.0f;
    const float topMargin = 38.0f;
    const float maxWidth = static_cast<float>(WINDOW_WIDTH) - 76.0f;

    const std::vector<int> cps = decodeUtf8Codepoints(bodyText);
    const float bodyAlpha = (editor.getState() == EditorState::AwaitingSignature) ? 0.78f : 1.0f;

    float x = leftMargin;
    float y = topMargin;

    for (size_t i = 0; i < cps.size(); ++i) {
        const int cp = cps[i];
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

        const float age = (i < bodyCharAges.size()) ? bodyCharAges[i] : kCharPopDuration;
        const float t = std::clamp(age / kCharPopDuration, 0.0f, 1.0f);
        const float popScale = 0.55f + 0.45f * easeOutBack(t);
        const float drawSize = kFontSize * popScale;
        const float popOffsetY = (1.0f - easeOutCubic(t)) * -6.0f;
        const float centerShiftX = (adv - adv * popScale) * 0.5f;
        const float centerShiftY = (kFontSize - drawSize) * 0.5f;
        const float alpha = (0.15f + 0.85f * easeOutCubic(t)) * bodyAlpha;

        DrawTextCodepoint(
            font,
            cp,
            Vector2{x + centerShiftX, y + centerShiftY + popOffsetY},
            drawSize,
            Fade(inkColor, alpha)
        );
        x += adv + 0.5f;
    }

    if (showCaret) {
        const float pulse = 0.55f + 0.45f * std::cos(caretTimer * 5.2f);
        const float caretAlpha = (caretTimer < 0.3f) ? 0.94f : (0.28f + 0.65f * pulse);
        const float punchScaleY = 1.0f + caretPunch * 0.14f;
        const float punchWidth = kCaretWidth * (1.0f + caretDeletePunch * 0.15f);
        const float punchShiftX = (caretDeletePunch > 0.01f) ? (-caretDeletePunch * 2.0f) : (caretPunch * 1.8f);
        const float caretH = kFontSize * 0.9f * punchScaleY;
        const float caretY = y + 3.0f - (caretH - kFontSize * 0.9f) * 0.5f;
        Rectangle caretRect{x + 1.0f + punchShiftX, caretY, punchWidth, caretH};
        DrawRectangleRounded(caretRect, 0.18f, 4, Fade(inkColor, caretAlpha));
    }
}

void EditorView::drawSignatureArea(Color inkColor, bool showCaret) {
    const float slideOffset = (1.0f - easeOutCubic(sigRevealAnim)) * 12.0f;
    const float alpha = std::clamp(sigRevealAnim, 0.0f, 1.0f);

    const float baseY = static_cast<float>(WINDOW_HEIGHT) - 86.0f + slideOffset;
    const float labelX = 38.0f;
    const float inputX = 114.0f;
    const float lineEndX = static_cast<float>(WINDOW_WIDTH) - 120.0f;

    DrawTextEx(font, "Firma:", Vector2{labelX, baseY}, kSigFontSize, 0.5f, Fade(inkColor, alpha * 0.9f));
    DrawLineEx(
        Vector2{inputX, baseY + 28.0f},
        Vector2{lineEndX, baseY + 28.0f},
        1.5f,
        Fade(inkColor, alpha * 0.45f)
    );

    const std::vector<int> cps = decodeUtf8Codepoints(signatureText);
    float x = inputX + 2.0f;

    for (size_t i = 0; i < cps.size(); ++i) {
        const float adv = measureCodepointAdvance(font, cps[i], kSigFontSize);
        if (x + adv > lineEndX - kCaretWidth - 2.0f) {
            break;
        }
        const float age = (i < sigCharAges.size()) ? sigCharAges[i] : kCharPopDuration;
        const float t = std::clamp(age / kCharPopDuration, 0.0f, 1.0f);
        const float popScale = 0.55f + 0.45f * easeOutBack(t);
        const float drawSize = kSigFontSize * popScale;
        const float popOffsetY = (1.0f - easeOutCubic(t)) * -6.0f;
        const float centerShiftX = (adv - adv * popScale) * 0.5f;
        const float centerShiftY = (kSigFontSize - drawSize) * 0.5f;
        const float charAlpha = alpha * (0.15f + 0.85f * easeOutCubic(t));

        DrawTextCodepoint(
            font,
            cps[i],
            Vector2{x + centerShiftX, baseY + centerShiftY + popOffsetY},
            drawSize,
            Fade(inkColor, charAlpha)
        );
        x += adv + 0.5f;
    }

    if (showCaret) {
        const float pulse = 0.55f + 0.45f * std::cos(caretTimer * 5.2f);
        const float caretAlpha = ((caretTimer < 0.3f) ? 0.94f : (0.28f + 0.65f * pulse)) * alpha;
        const float punchScaleY = 1.0f + caretPunch * 0.14f;
        const float punchWidth = kCaretWidth * (1.0f + caretDeletePunch * 0.15f);
        const float punchShiftX = (caretDeletePunch > 0.01f) ? (-caretDeletePunch * 2.0f) : (caretPunch * 1.8f);
        const float caretH = kSigFontSize * 0.9f * punchScaleY;
        const float caretY = baseY + 2.0f - (caretH - kSigFontSize * 0.9f) * 0.5f;
        Rectangle caretRect{x + 1.0f + punchShiftX, caretY, punchWidth, caretH};
        DrawRectangleRounded(caretRect, 0.18f, 4, Fade(inkColor, caretAlpha));
    }
}

void EditorView::drawCircleButton(Rectangle rect, bool isTick, float hoverAnim, float revealScale) const {
    if (revealScale <= 0.01f) {
        return;
    }

    const float scale = (1.0f + 0.08f * hoverAnim) * revealScale;
    const float radius = (rect.width * 0.5f) * scale;
    const Vector2 center{rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f};

    DrawCircleV(Vector2{center.x, center.y + 2.0f}, radius, Color{0, 0, 0, 36});

    const Color baseColor = isTick ? Color{102, 187, 106, 255} : Color{239, 83, 80, 255};
    const Color hoverColor = isTick ? Color{76, 175, 80, 255} : Color{229, 57, 53, 255};
    const Color fill{
        static_cast<unsigned char>(baseColor.r + (hoverColor.r - baseColor.r) * hoverAnim),
        static_cast<unsigned char>(baseColor.g + (hoverColor.g - baseColor.g) * hoverAnim),
        static_cast<unsigned char>(baseColor.b + (hoverColor.b - baseColor.b) * hoverAnim),
        255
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

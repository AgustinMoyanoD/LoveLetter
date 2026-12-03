#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "editor.hpp"
#include "raylib.h"
#include "sound_manager.hpp"

// Vista Raylib para Editor (MVC).
// Ventana sin bordes y transparente donde la carta y luego el sobre son toda la interfaz.
class EditorView {
public:
    static constexpr int WINDOW_WIDTH = 420;
    static constexpr int WINDOW_HEIGHT = 480;

private:
    enum class PackPhase {
        None,
        PreviewPause,
        Folding,
        EnvelopeRise,
        InsertLetter,
        AwaitSealDrag,
        Sealed,
        SendLaunch
    };

    Editor& editor;

    bool initialized = false;
    bool openVisible = false;
    bool shouldExit = false;
    bool syncingFromInput = false;

    Image basePaperImage{};
    bool hasBasePaperImage = false;
    Texture2D paperTexture{};
    bool hasPaperTexture = false;
    uint32_t cachedPaperColor = 0;

    RenderTexture2D letterSnapshot{};
    bool hasLetterSnapshot = false;
    bool snapshotDirty = false;

    Font font{};
    bool hasCustomFont = false;
    SoundManager sounds;

    std::string bodyText;
    std::vector<float> bodyCharAges;
    std::string signatureText;
    std::vector<float> sigCharAges;

    float caretTimer = 0.0f;
    float caretPunch = 0.0f;
    float caretDeletePunch = 0.0f;
    float backspaceRepeatTimer = 0.0f;
    float sigRevealAnim = 0.0f;
    float tickHoverAnim = 0.0f;
    float crossHoverAnim = 0.0f;

    PackPhase packPhase = PackPhase::None;
    float packTimer = 0.0f;
    float foldBounce = 0.0f;
    float envImpactTime = -1.0f;
    float flapProgress = 0.0f;
    float flapTarget = 0.0f;
    float sealPopAnim = 0.0f;
    float readyBtnReveal = 0.0f;
    float hintPulseTime = 0.0f;
    bool isDraggingFlap = false;
    bool sendWhooshPlayed = false;

    bool isDragging = false;
    Vector2 dragOffset{};
    Vector2 launchStartWinPos{};
    float launchEndWinX = 0.0f;

    Rectangle tickBtnRect{};
    Rectangle crossBtnRect{};
    Rectangle readyTickBtnRect{};
    Rectangle readyCrossBtnRect{};

    void loadResources();
    void unloadResources();
    void rebuildPaperTexture(uint32_t paperColorArgb);
    void captureLetterSnapshot();
    void syncFromModel(const Envelope& env, EditorState state);

    void updateInput(float dt);
    void updatePackagingInput(float dt);
    void updateTextBuffer(std::string& buffer, std::vector<float>& ages, bool allowNewlines, size_t maxChars, bool syncToEditor);
    void updateAnimations(float dt);
    void draw();

    void drawWrappedBody(Color inkColor, bool showCaret);
    void drawSignatureArea(Color inkColor, bool showCaret);
    void drawPackagingScene();
    void drawFoldedLetterRect(Rectangle dstRect, float foldShadow) const;
    void drawEnvelopeScene(float envX, float envY, float envW, float envH, float flapNorm, bool showPeekingLetter, float letterInsertY, bool drawFoldedLetterInside);
    void drawWaxSeal(Vector2 center, float scale) const;
    void drawCircleButton(Rectangle rect, bool isTick, float hoverAnim, float revealScale) const;

    Rectangle activeTickRect() const;
    Rectangle activeCrossRect() const;
    Vector2 getFlapTipPosition(float envX, float envY, float envW, float flapNorm) const;

public:
    explicit EditorView(Editor& editorRef);
    ~EditorView();

    EditorView(const EditorView&) = delete;
    EditorView& operator=(const EditorView&) = delete;

    void show();
    void hide();
    void run();
};

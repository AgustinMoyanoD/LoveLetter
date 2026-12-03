#pragma once

#include <array>
#include <string>
#include "raylib.h"

class SoundManager {
private:
    static constexpr int TYPE_POOL_SIZE = 4;

    bool audioReady = false;
    std::array<Sound, TYPE_POOL_SIZE> typePool{};
    int typePoolIdx = 0;

    Sound sfxType{};
    Sound sfxBackspace{};
    Sound sfxEnter{};
    Sound sfxButtonClick{};
    Sound sfxPaperFold{};
    Sound sfxEnvelopeRise{};
    Sound sfxLetterInsert{};
    Sound sfxWaxSeal{};
    Sound sfxSendWhoosh{};

    bool hasType = false;
    bool hasBackspace = false;
    bool hasEnter = false;
    bool hasButtonClick = false;
    bool hasPaperFold = false;
    bool hasEnvelopeRise = false;
    bool hasLetterInsert = false;
    bool hasWaxSeal = false;
    bool hasSendWhoosh = false;

    Sound loadOrSynthesize(const std::string& wavName, Sound (*synthFn)(), bool& outLoaded);

public:
    SoundManager() = default;
    ~SoundManager();

    SoundManager(const SoundManager&) = delete;
    SoundManager& operator=(const SoundManager&) = delete;

    void init();
    void shutdown();

    void playType();
    void playBackspace();
    void playEnter();
    void playButtonClick();
    void playPaperFold();
    void playEnvelopeRise();
    void playLetterInsert();
    void playWaxSeal();
    void playSendWhoosh();
};

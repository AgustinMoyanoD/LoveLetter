#include "sound_manager.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace {

constexpr int kSampleRate = 44100;
constexpr float kTwoPi = 6.28318530718f;

float nextRandSigned(uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return (static_cast<float>((state >> 8) & 0xFFFFu) / 32767.5f) - 1.0f;
}

Sound buildSoundFromFloatSamples(const std::vector<float>& samples) {
    std::vector<int16_t> pcm(samples.size(), 0);
    for (size_t i = 0; i < samples.size(); ++i) {
        const float clamped = std::clamp(samples[i], -0.95f, 0.95f);
        pcm[i] = static_cast<int16_t>(clamped * 32767.0f);
    }

    Wave wave{};
    wave.frameCount = static_cast<unsigned int>(pcm.size());
    wave.sampleRate = kSampleRate;
    wave.sampleSize = 16;
    wave.channels = 1;
    wave.data = pcm.data();

    return LoadSoundFromWave(wave);
}

// Tecla cálida tipo máquina de escribir / madera suave (~38 ms)
Sound synthType() {
    const int n = static_cast<int>(kSampleRate * 0.038f);
    std::vector<float> s(n, 0.0f);
    uint32_t rng = 0x1234567u;
    float lp = 0.0f;

    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float attack = std::min(1.0f, t / 0.002f);
        const float env = attack * std::exp(-t * 95.0f);
        const float body = std::sin(kTwoPi * (260.0f + 160.0f * std::exp(-t * 140.0f)) * t);
        const float rawNoise = nextRandSigned(rng);
        lp += 0.28f * (rawNoise - lp);
        s[i] = (body * 0.24f + lp * 0.22f) * env;
    }
    return buildSoundFromFloatSamples(s);
}

// Borrado más grave y apagado (~45 ms)
Sound synthBackspace() {
    const int n = static_cast<int>(kSampleRate * 0.045f);
    std::vector<float> s(n, 0.0f);
    uint32_t rng = 0x7654321u;
    float lp = 0.0f;

    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float attack = std::min(1.0f, t / 0.002f);
        const float env = attack * std::exp(-t * 80.0f);
        const float thump = std::sin(kTwoPi * (175.0f * std::exp(-t * 45.0f) + 75.0f) * t);
        const float rawNoise = nextRandSigned(rng);
        lp += 0.16f * (rawNoise - lp);
        s[i] = (thump * 0.30f + lp * 0.14f) * env;
    }
    return buildSoundFromFloatSamples(s);
}

// Enter suave con toque cálido (~75 ms)
Sound synthEnter() {
    const int n = static_cast<int>(kSampleRate * 0.075f);
    std::vector<float> s(n, 0.0f);
    uint32_t rng = 0x9988776u;
    float lp = 0.0f;

    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float attack = std::min(1.0f, t / 0.002f);
        const float env = attack * std::exp(-t * 48.0f);
        const float bell = std::sin(kTwoPi * 540.0f * t) * 0.18f + std::sin(kTwoPi * 810.0f * t) * 0.08f;
        const float rawNoise = nextRandSigned(rng);
        lp += 0.25f * (rawNoise - lp);
        s[i] = (bell + lp * 0.12f) * env;
    }
    return buildSoundFromFloatSamples(s);
}

// Pop acolchado para botones tick / cruz (~45 ms)
Sound synthButtonClick() {
    const int n = static_cast<int>(kSampleRate * 0.045f);
    std::vector<float> s(n, 0.0f);

    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float attack = std::min(1.0f, t / 0.0025f);
        const float env = attack * std::exp(-t * 75.0f);
        const float freq = 420.0f + 220.0f * std::exp(-t * 90.0f);
        s[i] = std::sin(kTwoPi * freq * t) * 0.26f * env;
    }
    return buildSoundFromFloatSamples(s);
}

// Roce suave de papel plegándose (~260 ms)
Sound synthPaperFold() {
    const int n = static_cast<int>(kSampleRate * 0.26f);
    std::vector<float> s(n, 0.0f);
    uint32_t rng = 0x55AA33CCu;
    float lp1 = 0.0f;
    float lp2 = 0.0f;

    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float norm = static_cast<float>(i) / static_cast<float>(n);
        const float swell = std::sin(3.14159265f * norm);
        const float env = swell * swell;

        const float raw = nextRandSigned(rng);
        lp1 += 0.18f * (raw - lp1);
        lp2 += 0.04f * (raw - lp2);
        const float band = lp1 - lp2;
        const float crease = (t > 0.12f) ? std::sin(kTwoPi * 160.0f * (t - 0.12f)) * std::exp(-(t - 0.12f) * 65.0f) * 0.14f : 0.0f;

        s[i] = band * 0.42f * env + crease;
    }
    return buildSoundFromFloatSamples(s);
}

// Deslizamiento ascendente del sobre (~240 ms)
Sound synthEnvelopeRise() {
    const int n = static_cast<int>(kSampleRate * 0.24f);
    std::vector<float> s(n, 0.0f);
    uint32_t rng = 0x44332211u;
    float lp = 0.0f;

    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float norm = static_cast<float>(i) / static_cast<float>(n);
        const float env = std::sin(3.14159265f * norm) * 0.85f;
        const float raw = nextRandSigned(rng);
        lp += (0.04f + 0.16f * norm) * (raw - lp);
        const float tone = std::sin(kTwoPi * (190.0f + 180.0f * norm) * t) * 0.09f;
        s[i] = (lp * 0.24f + tone) * env;
    }
    return buildSoundFromFloatSamples(s);
}

// Carta entrando al bolsillo + impacto acolchado (~220 ms)
Sound synthLetterInsert() {
    const int n = static_cast<int>(kSampleRate * 0.22f);
    std::vector<float> s(n, 0.0f);
    uint32_t rng = 0xCAFEBABEu;
    float lp = 0.0f;

    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float slideEnv = std::exp(-t * 14.0f) * std::min(1.0f, t / 0.015f);
        const float raw = nextRandSigned(rng);
        lp += 0.14f * (raw - lp);

        float thud = 0.0f;
        if (t >= 0.085f) {
            const float dt = t - 0.085f;
            const float impactEnv = std::min(1.0f, dt / 0.004f) * std::exp(-dt * 36.0f);
            thud = std::sin(kTwoPi * (135.0f * std::exp(-dt * 24.0f) + 65.0f) * dt) * 0.34f * impactEnv;
        }
        s[i] = lp * 0.22f * slideEnv + thud;
    }
    return buildSoundFromFloatSamples(s);
}

// Estampado de sello de lacre + brillo cálido (~280 ms)
Sound synthWaxSeal() {
    const int n = static_cast<int>(kSampleRate * 0.28f);
    std::vector<float> s(n, 0.0f);

    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float attack = std::min(1.0f, t / 0.003f);

        const float thudEnv = attack * std::exp(-t * 32.0f);
        const float thud = std::sin(kTwoPi * (150.0f * std::exp(-t * 25.0f) + 70.0f) * t) * 0.38f * thudEnv;

        float chime = 0.0f;
        if (t >= 0.03f) {
            const float ct = t - 0.03f;
            const float chimeEnv = std::min(1.0f, ct / 0.006f) * std::exp(-ct * 15.0f);
            chime = (std::sin(kTwoPi * 660.0f * ct) * 0.14f + std::sin(kTwoPi * 990.0f * ct) * 0.08f) * chimeEnv;
        }

        s[i] = thud + chime;
    }
    return buildSoundFromFloatSamples(s);
}

// Whoosh rápido hacia la derecha al enviar (~260 ms)
Sound synthSendWhoosh() {
    const int n = static_cast<int>(kSampleRate * 0.26f);
    std::vector<float> s(n, 0.0f);
    uint32_t rng = 0x89ABCDEFu;
    float lp = 0.0f;

    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float norm = static_cast<float>(i) / static_cast<float>(n);
        const float env = std::sin(3.14159265f * norm) * std::exp(-norm * 1.4f);
        const float raw = nextRandSigned(rng);
        const float cutoff = 0.06f + 0.30f * std::sin(3.14159265f * norm);
        lp += cutoff * (raw - lp);
        const float sweep = std::sin(kTwoPi * (240.0f + 520.0f * norm * norm) * t) * 0.10f;
        s[i] = (lp * 0.34f + sweep) * env;
    }
    return buildSoundFromFloatSamples(s);
}

} // namespace

SoundManager::~SoundManager() {
    shutdown();
}

Sound SoundManager::loadOrSynthesize(const std::string& wavName, Sound (*synthFn)(), bool& outLoaded) {
    const std::string appDir = GetApplicationDirectory();
    const std::string candidates[] = {
        appDir + "assets/sfx/" + wavName,
        appDir + "../assets/sfx/" + wavName,
        "assets/sfx/" + wavName
    };

    for (const auto& path : candidates) {
        if (FileExists(path.c_str())) {
            Sound loaded = LoadSound(path.c_str());
            if (loaded.frameCount > 0) {
                outLoaded = true;
                return loaded;
            }
        }
    }

    Sound generated = synthFn();
    outLoaded = (generated.frameCount > 0);
    return generated;
}

void SoundManager::init() {
    if (audioReady) {
        return;
    }

    InitAudioDevice();
    if (!IsAudioDeviceReady()) {
        return;
    }

    sfxType = loadOrSynthesize("type.wav", &synthType, hasType);
    if (hasType) {
        for (int i = 0; i < TYPE_POOL_SIZE; ++i) {
            typePool[i] = LoadSoundAlias(sfxType);
        }
    }
    sfxBackspace = loadOrSynthesize("backspace.wav", &synthBackspace, hasBackspace);
    sfxEnter = loadOrSynthesize("enter.wav", &synthEnter, hasEnter);
    sfxButtonClick = loadOrSynthesize("click.wav", &synthButtonClick, hasButtonClick);
    sfxPaperFold = loadOrSynthesize("fold.wav", &synthPaperFold, hasPaperFold);
    sfxEnvelopeRise = loadOrSynthesize("envelope_rise.wav", &synthEnvelopeRise, hasEnvelopeRise);
    sfxLetterInsert = loadOrSynthesize("insert.wav", &synthLetterInsert, hasLetterInsert);
    sfxWaxSeal = loadOrSynthesize("seal.wav", &synthWaxSeal, hasWaxSeal);
    sfxSendWhoosh = loadOrSynthesize("send.wav", &synthSendWhoosh, hasSendWhoosh);

    audioReady = true;
}

void SoundManager::shutdown() {
    if (!audioReady) {
        return;
    }

    if (hasType) {
        for (int i = 0; i < TYPE_POOL_SIZE; ++i) {
            UnloadSoundAlias(typePool[i]);
        }
        UnloadSound(sfxType);
        hasType = false;
    }
    if (hasBackspace) {
        UnloadSound(sfxBackspace);
        hasBackspace = false;
    }
    if (hasEnter) {
        UnloadSound(sfxEnter);
        hasEnter = false;
    }
    if (hasButtonClick) {
        UnloadSound(sfxButtonClick);
        hasButtonClick = false;
    }
    if (hasPaperFold) {
        UnloadSound(sfxPaperFold);
        hasPaperFold = false;
    }
    if (hasEnvelopeRise) {
        UnloadSound(sfxEnvelopeRise);
        hasEnvelopeRise = false;
    }
    if (hasLetterInsert) {
        UnloadSound(sfxLetterInsert);
        hasLetterInsert = false;
    }
    if (hasWaxSeal) {
        UnloadSound(sfxWaxSeal);
        hasWaxSeal = false;
    }
    if (hasSendWhoosh) {
        UnloadSound(sfxSendWhoosh);
        hasSendWhoosh = false;
    }

    CloseAudioDevice();
    audioReady = false;
}

void SoundManager::playType() {
    if (!audioReady || !hasType) {
        return;
    }
    Sound& voice = typePool[typePoolIdx];
    typePoolIdx = (typePoolIdx + 1) % TYPE_POOL_SIZE;
    const float pitch = 0.93f + static_cast<float>(GetRandomValue(0, 140)) * 0.001f;
    SetSoundPitch(voice, pitch);
    SetSoundVolume(voice, 0.55f);
    PlaySound(voice);
}

void SoundManager::playBackspace() {
    if (!audioReady || !hasBackspace) {
        return;
    }
    SetSoundPitch(sfxBackspace, 0.96f + static_cast<float>(GetRandomValue(0, 80)) * 0.001f);
    SetSoundVolume(sfxBackspace, 0.6f);
    PlaySound(sfxBackspace);
}

void SoundManager::playEnter() {
    if (!audioReady || !hasEnter) {
        return;
    }
    SetSoundVolume(sfxEnter, 0.55f);
    PlaySound(sfxEnter);
}

void SoundManager::playButtonClick() {
    if (!audioReady || !hasButtonClick) {
        return;
    }
    SetSoundVolume(sfxButtonClick, 0.65f);
    PlaySound(sfxButtonClick);
}

void SoundManager::playPaperFold() {
    if (!audioReady || !hasPaperFold) {
        return;
    }
    SetSoundVolume(sfxPaperFold, 0.7f);
    PlaySound(sfxPaperFold);
}

void SoundManager::playEnvelopeRise() {
    if (!audioReady || !hasEnvelopeRise) {
        return;
    }
    SetSoundVolume(sfxEnvelopeRise, 0.65f);
    PlaySound(sfxEnvelopeRise);
}

void SoundManager::playLetterInsert() {
    if (!audioReady || !hasLetterInsert) {
        return;
    }
    SetSoundVolume(sfxLetterInsert, 0.72f);
    PlaySound(sfxLetterInsert);
}

void SoundManager::playWaxSeal() {
    if (!audioReady || !hasWaxSeal) {
        return;
    }
    SetSoundVolume(sfxWaxSeal, 0.78f);
    PlaySound(sfxWaxSeal);
}

void SoundManager::playSendWhoosh() {
    if (!audioReady || !hasSendWhoosh) {
        return;
    }
    SetSoundVolume(sfxSendWhoosh, 0.72f);
    PlaySound(sfxSendWhoosh);
}

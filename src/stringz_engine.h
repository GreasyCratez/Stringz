// stringz_engine.h - Stringz: nine-voice polyphonic string ensemble, string synth & infinite Freeze engine.
//
// SPDX-License-Identifier: MIT
//
// Signal flow:
//   in L/R --+--------------------------------------------------> DRY VOL ----------------------------------+
//            +-> mono -> StringBank (polyphonic ERB harmonics + per-band bow attack + Symphonic low-sub)    |
//                     -> Voice Voicing (violin/cello/choir formants, Crewman filter env, PCM/Floppy colour) |
//                     -> Onboard Phaser (Ensemble voice) / Vibrato (PCM) / Optical Warble (Floppy)          |
//                     -> 3-Phase BBD String Ensemble Chorus (0 / 120 / 240 deg)                             |
//                     -> 4-Line Lush String Hall / Sustain Diffuser (Ctrl 2 sustain + Space)                |
//                     -> Infinite Dual-Grain Freeze Cloud (voices 7-9 Auto/Manual Freeze + Hold latch)      |
//                     -> Tone tilt -> BENT (Rosin, Drift, Clock, Ghost, Starve, Flutter, Voicing)           |
//                     -> Wet-level governor -> EFFECT VOL -> Equal-power blend -> Level -> soft ceiling -> out
//
// Realtime: fixed-size buffers, zero allocation / locks / I/O in process(), bypass bit-exact, Bend Off bit-identical.
#pragma once

#include "stringz_bank.h"
#include "stringz_params.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace stg {

constexpr int kChunk = 16;

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float clean(float x) { return x > -8.0f && x < 8.0f ? x : (x >= 8.0f && x < 1.0e30f ? 8.0f : x <= -8.0f && x > -1.0e30f ? -8.0f : 0.0f); }

inline float fastSin(float x)
{
    x = x - 6.2831853f * std::floor(x * 0.15915494f + 0.5f);
    const float y = 1.2732395f * x - 0.4052847f * x * std::fabs(x);
    return 0.225f * (y * std::fabs(y) - y) + y;
}

struct Svf {
    float s1 = 0, s2 = 0, a1 = 1, a2 = 0, a3 = 0, k = 1;
    void set(float hz, float q, float fs)
    {
        const float g = std::tan(kPi * clampf(hz, 20.0f, 0.44f * fs) / fs);
        k = 1.0f / std::max(0.35f, q);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline void tick(float x, float& lp, float& bp, float& hp)
    {
        const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
    inline float lp(float x) { float l, b, h; tick(x, l, b, h); return l; }
    inline float bp(float x) { float l, b, h; tick(x, l, b, h); return b; }
    inline float hp(float x) { float l, b, h; tick(x, l, b, h); return h; }
    void clear() { s1 = s2 = 0.0f; }
};

// 1st-order ADAA soft clipper (x / sqrt(1 + x^2)) for alias-free Rosin bow grit
struct AdaaClip {
    float x1 = 0.0f, f1 = 1.0f;
    void clear() { x1 = 0.0f; f1 = 1.0f; }
    inline float tick(float x)
    {
        const float f = std::sqrt(1.0f + x * x), d = x - x1;
        float y;
        if (std::fabs(d) > 1.0e-3f) y = (f - f1) / d;
        else { const float m = 0.5f * (x + x1); y = m / std::sqrt(1.0f + m * m); }
        x1 = x; f1 = f;
        return y;
    }
};

// 4-stage analog phaser (Small-Stone spirit) for Ensemble voice
struct Phaser4 {
    float z[4] = {}, fb = 0.0f;
    void clear() { for (float& v : z) v = 0.0f; fb = 0.0f; }
    inline float tick(float x, float a, float res)
    {
        float y = x + fb * res;
        for (int i = 0; i < 4; ++i) { const float v = y - a * z[i]; y = a * v + z[i]; z[i] = v; }
        fb = clampf(y, -2.0f, 2.0f);
        return 0.58f * x + 0.58f * y;
    }
};

// True 3-phase (0 / 120 / 240 deg) BBD string ensemble chorus + vibrato / warble delay
struct EnsembleChorus {
    static constexpr int kLen = 4096;
    float bufL[kLen] = {}, bufR[kLen] = {};
    int w = 0;
    float phSlow = 0.0f, phFast = 0.0f;
    void clear() { std::memset(bufL, 0, sizeof bufL); std::memset(bufR, 0, sizeof bufR); w = 0; phSlow = phFast = 0.0f; }
    inline float read(const float* b, float d) const
    {
        const float p = (float)w - d + (float)kLen * 2.0f;
        const int i = (int)p; const float f = p - (float)i;
        const float a = b[i & (kLen - 1)], c = b[(i + 1) & (kLen - 1)];
        return a + f * (c - a);
    }
    void tick(float xL, float xR, float depth, float slowHz, float fastHz, float vibDepth, float fs, float& oL, float& oR)
    {
        w = (w + 1) & (kLen - 1);
        bufL[w] = xL; bufR[w] = xR;
        phSlow += 2.0f * kPi * slowHz / fs; if (phSlow > 2.0f * kPi) phSlow -= 2.0f * kPi;
        phFast += 2.0f * kPi * fastHz / fs; if (phFast > 2.0f * kPi) phFast -= 2.0f * kPi;
        const float ms = fs * 0.001f;
        const float dBase = 9.0f * ms;
        const float modS = depth * 3.8f * ms;
        const float modF = (depth * 0.65f + vibDepth * 2.4f) * ms;
        const float d0 = dBase + modS * fastSin(phSlow) + modF * fastSin(phFast);
        const float d1 = dBase + modS * fastSin(phSlow + 2.094395f) + modF * fastSin(phFast + 2.094395f);
        const float d2 = dBase + modS * fastSin(phSlow + 4.188790f) + modF * fastSin(phFast + 4.188790f);
        const float t0 = read(bufL, clampf(d0, 2.0f, (float)kLen - 4.0f));
        const float t1 = read(bufR, clampf(d1, 2.0f, (float)kLen - 4.0f));
        const float t2 = read(bufL, clampf(d2, 2.0f, (float)kLen - 4.0f));
        const float eL = 0.45f * t0 + 0.35f * t2 + 0.25f * t1;
        const float eR = 0.45f * t1 + 0.35f * t0 + 0.25f * t2;
        const float mix = clampf(depth + vibDepth * 0.8f, 0.0f, 1.0f);
        oL = xL * (1.0f - 0.65f * mix) + eL * (0.85f * mix);
        oR = xR * (1.0f - 0.65f * mix) + eR * (0.85f * mix);
    }
};

// 4-line modulated FDN string hall & lush sustain diffuser (DC-blocked feedback)
struct StringHall {
    static constexpr int kMax = 4096;
    float d[4][kMax] = {};
    int len[4] = { 1187, 1523, 1933, 2411 };
    int p[4] = {};
    float lp[4] = {}, dcX[4] = {}, dcY[4] = {};
    float lfoPh = 0.0f;
    void prepare(float fs)
    {
        const float sc = fs / 44100.0f;
        static const int kBase[4] = { 1187, 1523, 1933, 2411 };
        for (int i = 0; i < 4; ++i) len[i] = std::min(kMax - 16, std::max(64, (int)(kBase[i] * sc)));
        clear();
    }
    void clear()
    {
        std::memset(d, 0, sizeof d);
        for (int i = 0; i < 4; ++i) { p[i] = 0; lp[i] = dcX[i] = dcY[i] = 0.0f; }
        lfoPh = 0.0f;
    }
    void tick(float xL, float xR, float fb, float damp, float fs, float& oL, float& oR)
    {
        lfoPh += 2.0f * kPi * 0.42f / fs; if (lfoPh > 2.0f * kPi) lfoPh -= 2.0f * kPi;
        const float mod = 5.0f * fastSin(lfoPh);
        float y[4];
        for (int i = 0; i < 4; ++i)
        {
            const float dl = (float)len[i] - 12.0f + (i & 1 ? mod : -mod);
            const float rp = (float)p[i] - dl + (float)kMax * 2.0f;
            const int ri = (int)rp; const float fr = rp - (float)ri;
            const float a = d[i][ri & (kMax - 1)], b = d[i][(ri + 1) & (kMax - 1)];
            float v = a + fr * (b - a);
            // 25 Hz DC blocker + damping LP inside feedback loop
            const float dc = v - dcX[i] + 0.996f * dcY[i]; dcX[i] = v; dcY[i] = dc;
            lp[i] += damp * (dc - lp[i]);
            y[i] = lp[i];
        }
        // Hadamard 4x4 orthogonal mixing (norm 0.5)
        const float s0 = 0.5f * (y[0] + y[1] + y[2] + y[3]);
        const float s1 = 0.5f * (y[0] - y[1] + y[2] - y[3]);
        const float s2 = 0.5f * (y[0] + y[1] - y[2] - y[3]);
        const float s3 = 0.5f * (y[0] - y[1] - y[2] + y[3]);
        const float in[4] = { xL, xR, xL, xR };
        const float m[4] = { s0, s1, s2, s3 };
        for (int i = 0; i < 4; ++i)
        {
            d[i][p[i]] = clampf(in[i] * 0.55f + m[i] * fb, -2.5f, 2.5f);
            p[i] = (p[i] + 1) & (kMax - 1);
        }
        oL = 0.55f * (y[0] + y[2]);
        oR = 0.55f * (y[1] + y[3]);
    }
};

// Infinite Dual-Grain Freeze Buffer (for voices 7-9 + Hold latch)
struct FreezeCloud {
    static constexpr int kCap = 16384;   // ~0.34 s at 48 kHz
    float recL[kCap] = {}, recR[kCap] = {};
    float frzL[kCap] = {}, frzR[kCap] = {};
    int wp = 0;
    int grainLen = 8192;
    float phA = 0.0f, phB = 0.5f;
    float holdLevel = 0.0f;
    bool frozen = false;
    int captureCountdown = 0;
    float prevEnv = 0.0f;
    int rearmDelay = 0;

    void prepare(float fs)
    {
        grainLen = std::min(kCap - 64, std::max(2048, (int)(0.175f * fs)));
        clear();
    }
    void clear()
    {
        std::memset(recL, 0, sizeof recL); std::memset(recR, 0, sizeof recR);
        std::memset(frzL, 0, sizeof frzL); std::memset(frzR, 0, sizeof frzR);
        wp = 0; phA = 0.0f; phB = 0.5f; holdLevel = 0.0f; frozen = false;
        captureCountdown = 0; prevEnv = 0.0f; rearmDelay = 0;
    }
    void snapshot()
    {
        for (int i = 0; i < grainLen; ++i)
        {
            const int idx = (wp - grainLen + i + kCap) & (kCap - 1);
            frzL[i] = recL[idx];
            frzR[i] = recR[idx];
        }
        frozen = true;
    }
    void tick(float xL, float xR, bool freezeActive, bool autoMode, bool manualLatch, float inEnv, float glissRate, float fs, float& oL, float& oR)
    {
        recL[wp] = xL; recR[wp] = xR;
        wp = (wp + 1) & (kCap - 1);

        if (!freezeActive)
        {
            holdLevel *= 0.9992f;
            if (holdLevel < 1.0e-5f) { holdLevel = 0.0f; frozen = false; }
            oL = xL; oR = xR;
            prevEnv = inEnv;
            return;
        }

        if (rearmDelay > 0) --rearmDelay;
        if (autoMode)
        {
            // Auto Freeze: trigger fresh capture when a new note/chord arrives, or initially if sound is present
            const bool onset = inEnv > 0.015f && ((inEnv > prevEnv * 1.45f + 0.006f && rearmDelay == 0) || !frozen);
            if (onset && captureCountdown <= 0)
            {
                captureCountdown = std::max(256, (int)(0.055f * fs));   // wait 55 ms for chord to bloom
                rearmDelay = (int)(0.18f * fs);
            }
        }
        else
        {
            // Manual Freeze: latch when manualLatch turns on, or auto-grab if audio present on entry
            if ((manualLatch && !frozen && inEnv > 0.008f) || (!frozen && inEnv > 0.025f))
                captureCountdown = std::max(128, (int)(0.040f * fs));
        }
        prevEnv += (inEnv - prevEnv) * (1.0f - std::exp(-1.0f / (0.045f * fs)));

        if (captureCountdown > 0 && --captureCountdown == 0) snapshot();

        const float goal = frozen ? 1.0f : 0.0f;
        const float k = 1.0f - std::exp(-1.0f / (std::max(0.03f, glissRate) * fs));
        holdLevel += k * (goal - holdLevel);

        if (frozen && holdLevel > 1.0e-5f)
        {
            const float step = 1.0f / (float)grainLen;
            phA += step; if (phA >= 1.0f) phA -= 1.0f;
            phB += step * 1.003f; if (phB >= 1.0f) phB -= 1.0f; // subtle 5-cent drift prevents comb static
            const float wA = 0.5f - 0.5f * fastSin(2.0f * kPi * phA - 0.5f * kPi);
            const float wB = 0.5f - 0.5f * fastSin(2.0f * kPi * phB - 0.5f * kPi);
            const int iA = clampf(phA * (float)(grainLen - 2), 0.0f, (float)(grainLen - 2));
            const int iB = clampf(phB * (float)(grainLen - 2), 0.0f, (float)(grainLen - 2));
            const float fL = frzL[iA] * wA + frzL[iB] * wB;
            const float fR = frzR[iA] * wA + frzR[iB] * wB;
            // Blend frozen pad with live playing (in manual mode soloing stays live over frozen pad)
            const float liveMix = autoMode ? (1.0f - 0.55f * holdLevel) : 0.45f;
            oL = xL * liveMix + fL * holdLevel * 0.92f;
            oR = xR * liveMix + fR * holdLevel * 0.92f;
        }
        else
        {
            oL = xL; oR = xR;
        }
    }
};

struct Settings { float v[stgp::kNumParams] = {}; };

class Engine {
public:
    Engine()
    {
        common_[0].build(44100.0);
        common_[1].build(48000.0);
        t_ = &common_[0];
        prepare(44100.0);
    }

    void prepare(double fs)
    {
        fs_ = (float)(fs > 8000.0 ? fs : 48000.0);
        if (std::fabs(fs - 44100.0) < 1.0) t_ = &common_[0];
        else if (std::fabs(fs - 48000.0) < 1.0) t_ = &common_[1];
        else { if (other_.fs != fs) other_.build(fs); t_ = &other_; }
        hall_.prepare(fs_);
        freeze_.prepare(fs_);
        reset();
    }

    void reset()
    {
        bank_.clear();
        chorus_.clear();
        hall_.clear();
        freeze_.clear();
        phaserL_.clear(); phaserR_.clear();
        for (int i = 0; i < 3; ++i) { body_[i].clear(); vox_[i].clear(); }
        ctrlLp_.clear(); envFilt_.clear(); toneLpL_ = toneLpR_ = 0.0f;
        rosinL_.clear(); rosinR_.clear();
        std::memset(ghostL_, 0, sizeof ghostL_); std::memset(ghostR_, 0, sizeof ghostR_);
        ghostPos_ = 0;
        inEnv_ = inPow_ = wetPow_ = 0.0f; gov_ = 1.0f;
        engMix_ = set_.v[stgp::kEngage] >= 0.5f ? 1.0f : 0.0f;
        first_ = true;
        flutPh_ = driftPh_ = phaseLfo_ = holdClock_ = 0.0f;
        holdL_ = holdR_ = 0.0f;
        voxEnv_ = 0.0f;
        dcXL_ = dcYL_ = dcXR_ = dcYR_ = 0.0f;
        rng_ = 0x5719a11u;
    }

    void set(const Settings& s) { set_ = s; }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const bool eng = set_.v[stgp::kEngage] >= 0.5f;
        if (first_) { engMix_ = eng ? 1.0f : 0.0f; first_ = false; }
        if (!eng && engMix_ <= 0.0f)
        {
            if (outL != inL) std::memmove(outL, inL, (size_t)n * sizeof(float));
            if (outR != inR) std::memmove(outR, inR, (size_t)n * sizeof(float));
            return;
        }
        for (int i = 0; i < n; i += kChunk)
        {
            const int m = std::min(kChunk, n - i);
            processChunk(inL + i, inR + i, outL + i, outR + i, m);
        }
    }

private:
    void processChunk(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const int voice = std::clamp((int)std::lround(set_.v[stgp::kVoice]), 0, 8);
        const float dry = clampf(set_.v[stgp::kDry] * 0.01f, 0.0f, 1.0f);
        const float eff = clampf(set_.v[stgp::kEffect] * 0.01f, 0.0f, 1.0f);
        const float c1 = clampf(set_.v[stgp::kCtrl1] * 0.01f, 0.0f, 1.0f);
        const float c2 = clampf(set_.v[stgp::kCtrl2] * 0.01f, 0.0f, 1.0f);
        const float tone = clampf(set_.v[stgp::kTone] * 0.01f, 0.0f, 1.0f);
        const float ens = clampf(set_.v[stgp::kEnsemble] * 0.01f, 0.0f, 1.0f);
        const float att = clampf(set_.v[stgp::kAttack] * 0.01f, 0.0f, 1.0f);
        const float spc = clampf(set_.v[stgp::kSpace] * 0.01f, 0.0f, 1.0f);
        const float spr = clampf(set_.v[stgp::kSpread] * 0.01f, 0.0f, 1.0f);
        const bool holdBtn = set_.v[stgp::kHold] >= 0.5f;
        const float lvl = std::pow(10.0f, clampf(set_.v[stgp::kLevel], -24.0f, 12.0f) * 0.05f);
        const bool bend = set_.v[stgp::kBend] >= 0.5f;
        const float bRosin = bend ? clampf(set_.v[stgp::kBRosin] * 0.01f, 0.0f, 1.0f) : 0.0f;
        const float bDrift = bend ? clampf(set_.v[stgp::kBDrift] * 0.01f, 0.0f, 1.0f) : 0.0f;
        const float bClock = bend ? clampf(set_.v[stgp::kBClock] * 0.01f, 0.0f, 1.0f) : 0.0f;
        const float bGhost = bend ? clampf(set_.v[stgp::kBGhost] * 0.01f, 0.0f, 1.0f) : 0.0f;
        const float bStarve = bend ? clampf(set_.v[stgp::kBStarve] * 0.01f, 0.0f, 1.0f) : 0.0f;
        const float bFlut = bend ? clampf(set_.v[stgp::kBFlutter] * 0.01f, 0.0f, 1.0f) : 0.0f;
        const int bVoicing = bend ? std::clamp((int)std::lround(set_.v[stgp::kBVoicing]), 0, 2) : 0;

        // ---- Voice harmonic registration ----
        BankCtl bc;
        bc.attack = 0.004f + 0.75f * att * att;
        bc.starve = bStarve;
        float voiceTrim = 1.0f;
        float hallFb = 0.25f + 0.55f * spc;
        float hallDamp = 0.35f;
        float ensDepth = ens;
        float vibDepth = 0.0f;
        float slowHz = 0.55f, fastHz = 5.4f;
        bool usePhaser = false;
        float phaserHz = 0.0f;
        bool useEnvFilt = false;
        bool useVoxFormant = false;
        bool isFreezeVoice = voice >= 6;
        bool autoFreeze = isFreezeVoice ? (c2 <= 0.5f) : false;
        bool freezeActive = isFreezeVoice || holdBtn;

        switch (voice)
        {
            case 0: // SYMPHONIC: huge orchestra, automatic sub-octave on low range
                bc.fund = 0.80f; bc.up1 = 0.42f; bc.naz = 0.14f; bc.up2 = 0.12f; bc.dn1 = 0.65f; bc.lowSubOnly = true;
                hallFb = 0.35f + 0.52f * std::max(c2, spc * 0.85f);
                hallDamp = 0.22f + 0.48f * c1;
                ensDepth = 0.42f + 0.52f * ens;
                voiceTrim = 1.48f;
                break;
            case 1: // POLY 80s (June-O): warm poly analog synth strings, Ctrl 2 = 5-step octave config
            {
                const int octMode = std::clamp((int)std::floor(c2 * 4.99f), 0, 4);
                static const float kDn[5] = { 0.85f, 0.0f, 0.62f, 0.0f, 0.52f };
                static const float kFu[5] = { 0.30f, 0.88f, 0.72f, 0.72f, 0.68f };
                static const float kU1[5] = { 0.10f, 0.34f, 0.26f, 0.68f, 0.56f };
                static const float kU2[5] = { 0.00f, 0.12f, 0.10f, 0.28f, 0.22f };
                bc.dn1 = kDn[octMode]; bc.fund = kFu[octMode]; bc.up1 = kU1[octMode]; bc.naz = 0.20f; bc.up2 = kU2[octMode];
                hallFb = 0.22f + 0.55f * spc;
                ensDepth = 0.55f + 0.45f * ens; slowHz = 0.48f; fastHz = 0.92f;
                voiceTrim = 1.62f;
                break;
            }
            case 2: // PCM: crisp vintage digital studio strings, Ctrl 2 = vibrato depth
                bc.fund = 0.82f; bc.up1 = 0.48f; bc.naz = 0.16f; bc.up2 = 0.18f; bc.dn1 = 0.12f;
                vibDepth = 0.05f + 0.72f * c2;
                fastHz = 5.6f; slowHz = 0.45f;
                hallFb = 0.26f + 0.52f * spc;
                voiceTrim = 1.52f;
                break;
            case 3: // FLOPPY: lo-fi 70s optical-disc string playback with characteristic warble
                bc.fund = 0.88f; bc.up1 = 0.32f; bc.naz = 0.12f; bc.up2 = 0.04f; bc.dn1 = 0.18f;
                vibDepth = 0.28f; fastHz = 4.2f; slowHz = 0.72f;
                hallFb = 0.28f + 0.56f * std::max(c2, spc * 0.8f);
                hallDamp = 0.18f + 0.30f * c1;
                voiceTrim = 1.72f;
                break;
            case 4: // ENSEMBLE (Solina-style): classic 3-phase divide-down strings + onboard 4-stage Phaser
                bc.fund = 0.74f; bc.up1 = 0.58f; bc.naz = 0.28f; bc.up2 = 0.26f; bc.dn1 = 0.15f;
                usePhaser = c1 > 0.02f;
                phaserHz = 0.12f + 4.8f * c1 * c1;
                ensDepth = 0.65f + 0.35f * ens; slowHz = 0.60f; fastHz = 6.0f;
                hallFb = 0.28f + 0.56f * std::max(c2, spc * 0.8f);
                voiceTrim = 1.15f;
                break;
            case 5: // ANALOG STR (Performer-style): warm brassy string synth + dynamic filter sweep
                bc.fund = 0.76f; bc.up1 = 0.52f; bc.naz = 0.30f; bc.up2 = 0.22f; bc.dn1 = 0.24f;
                useEnvFilt = true;
                ensDepth = 0.48f + 0.46f * ens;
                hallFb = 0.26f + 0.56f * std::max(c2, spc * 0.8f);
                voiceTrim = 1.55f;
                break;
            case 6: // ORCH FREEZE: orchestral strings + infinite Freeze
                bc.fund = 0.82f; bc.up1 = 0.42f; bc.naz = 0.14f; bc.up2 = 0.12f; bc.dn1 = 0.52f; bc.lowSubOnly = true;
                hallFb = 0.48f + 0.35f * spc;
                ensDepth = 0.48f + 0.45f * ens;
                voiceTrim = 1.65f;
                break;
            case 7: // SYNTH FREEZE: lush analog string synth + infinite Freeze
                bc.fund = 0.74f; bc.up1 = 0.56f; bc.naz = 0.26f; bc.up2 = 0.24f; bc.dn1 = 0.28f;
                hallFb = 0.48f + 0.35f * spc;
                ensDepth = 0.62f + 0.35f * ens;
                voiceTrim = 1.68f;
                break;
            case 8: // VOX FREEZE: tape choir + strings + infinite Freeze
                bc.fund = 0.86f; bc.up1 = 0.38f; bc.naz = 0.12f; bc.up2 = 0.10f; bc.dn1 = 0.20f;
                useVoxFormant = true;
                hallFb = 0.52f + 0.32f * spc;
                ensDepth = 0.52f + 0.42f * ens;
                voiceTrim = 1.88f;
                break;
        }

        // BENT Flutter & Drift modulate vibrato/ensemble
        if (bFlut > 0.0f) { vibDepth = std::min(1.0f, vibDepth + bFlut * 0.75f); fastHz = 6.0f + 7.5f * bFlut; }
        if (bDrift > 0.0f) { slowHz = 0.25f + 0.9f * bDrift; ensDepth = std::min(1.0f, ensDepth + 0.5f * bDrift); }

        // Prepare chunk mono input & input power tracking
        float mono[kChunk], L[kChunk], R[kChunk];
        const float kInRms = 1.0f - std::exp(-1.0f / (0.085f * fs_));
        for (int i = 0; i < n; ++i)
        {
            L[i] = clean(inL[i]); R[i] = clean(inR[i]);
            mono[i] = 0.5f * (L[i] + R[i]);
            const float a = std::max(std::fabs(L[i]), std::fabs(R[i]));
            inEnv_ += (a - inEnv_) * (a > inEnv_ ? 0.08f : 0.0008f);
            const float p2 = 0.5f * (L[i] * L[i] + R[i] * R[i]);
            inPow_ += kInRms * (p2 - inPow_);
        }

        BankOut bo[kChunk];
        bank_.process(*t_, bc, mono, bo, n);

        // Per-chunk filter setup
        // Body resonance for orchestral/flute/choir richness
        body_[0].set(280.0f, 1.4f, fs_);
        body_[1].set(620.0f, 1.6f, fs_);
        body_[2].set(2350.0f, 1.8f, fs_);
        // Choir formants ("Ooh" -> "Aah" morph via Ctrl 1 on Vox Freeze)
        const float f1Hz = 360.0f + 370.0f * c1;
        const float f2Hz = 780.0f + 440.0f * c1;
        const float f3Hz = 2450.0f + 250.0f * c1;
        vox_[0].set(f1Hz, 4.2f, fs_);
        vox_[1].set(f2Hz, 5.2f, fs_);
        vox_[2].set(f3Hz, 5.5f, fs_);

        // Ctrl 1 tone cutoff (used on voices where Ctrl 1 is Tone: 0,1,2,3,6,7,8)
        const float toneCut = (voice == 3) ? (1400.0f + 3600.0f * c1 * c1) : (950.0f + 9800.0f * c1 * c1);
        ctrlLp_.set(toneCut, voice == 1 ? 1.15f : 0.72f, fs_);

        // Dynamic filter envelope for Analog Str (voice 5)
        if (useEnvFilt)
        {
            const float atkK = 1.0f - std::exp(-(float)n / ((0.015f + 0.35f * std::fabs(c1 - 0.5f) * 2.0f) * fs_));
            voxEnv_ += atkK * (clampf(inEnv_ * 3.5f, 0.0f, 1.0f) - voxEnv_);
            const float sweep = c1 >= 0.5f ? voxEnv_ : (1.0f - voxEnv_);
            const float fHz = 420.0f + 5600.0f * sweep * (0.4f + 0.6f * std::fabs(c1 - 0.5f) * 2.0f);
            envFilt_.set(fHz, 2.2f, fs_);
        }

        // Phaser LFO
        float phaserA = 0.5f;
        if (usePhaser)
        {
            phaseLfo_ += 2.0f * kPi * phaserHz * (float)n / fs_;
            if (phaseLfo_ > 2.0f * kPi) phaseLfo_ -= 2.0f * kPi;
            const float fPh = 240.0f * std::pow(10.0f, 0.5f + 0.5f * fastSin(phaseLfo_));
            const float w = std::tan(kPi * clampf(fPh, 80.0f, 4800.0f) / fs_);
            phaserA = (1.0f - w) / (1.0f + w);
        }

        // Master Tone tilt
        const bool toneOn = std::fabs(tone - 0.5f) > 0.01f;
        const float lpA = tone < 0.5f ? (1.0f - std::exp(-2.0f * kPi * (650.0f * std::pow(20.0f, tone * 2.0f)) / fs_))
                                      : (1.0f - std::exp(-2.0f * kPi * 2400.0f / fs_));
        const float shelf = tone > 0.5f ? (tone - 0.5f) * 2.0f * 1.45f : 0.0f;

        // BENT parameters
        const float rosinDrive = 1.0f + 7.5f * bRosin * bRosin;
        const float rosinTrim = 1.0f / std::pow(rosinDrive, 0.78f);
        const float clkStep = bClock > 0.0f ? std::pow(2.0f, -4.8f * bClock) * 0.72f : 0.0f;
        const int ghostDelay = std::min(kGhostMax - 4, (int)(0.165f * fs_));
        const float ghostMix = 0.72f * bGhost;
        const float ghostFb = 0.48f * bGhost;

        // Equal-power Dry + Effect mix normalization so turning both up stays near unity
        const float norm = 1.0f / std::max(1.0f, std::sqrt(dry * dry + eff * eff));
        const float dryG = dry * norm;
        const float effG = eff * norm;
        const float engStep = 1.0f / (0.020f * fs_);
        const float engGoal = set_.v[stgp::kEngage] >= 0.5f ? 1.0f : 0.0f;
        const float kWetPow = 1.0f - std::exp(-1.0f / (0.14f * fs_));
        const float kGov = 1.0f - std::exp(-1.0f / (0.045f * fs_));
        const float glissSec = 0.05f + 0.55f * (c2 * 2.0f);

        for (int i = 0; i < n; ++i)
        {
            float sig = bo[i].main + bo[i].sub;
            // Orchestral body warmth (Symphonic, PCM, Floppy, Orch Freeze)
            if (voice == 0 || voice == 2 || voice == 3 || voice == 6)
                sig = sig * 0.76f + 0.22f * body_[0].bp(sig) + 0.18f * body_[1].bp(sig) + 0.14f * body_[2].bp(sig);

            // Choir formant bank (Vox Freeze)
            if (useVoxFormant)
            {
                const float voxS = 0.55f * vox_[0].bp(sig) + 0.42f * vox_[1].bp(sig) + 0.22f * vox_[2].bp(sig);
                sig = 0.35f * sig + 0.95f * voxS;
            }

            // Voice-specific Tone or Dynamic Filter
            if (useEnvFilt) sig = envFilt_.lp(sig);
            else if (!usePhaser) sig = ctrlLp_.lp(sig);

            // Stereo spread from band pan + subtle side image (mono-safe)
            float wL = sig + bo[i].side * spr * 0.45f;
            float wR = sig - bo[i].side * spr * 0.45f;

            // Onboard 4-stage Phaser (Ensemble voice)
            if (usePhaser)
            {
                wL = phaserL_.tick(wL, phaserA, 0.58f);
                wR = phaserR_.tick(wR, phaserA, 0.58f);
            }

            // 3-phase BBD String Ensemble Chorus + Vibrato
            float cL, cR;
            chorus_.tick(wL, wR, ensDepth, slowHz, fastHz, vibDepth, fs_, cL, cR);
            wL = cL; wR = cR;

            // Lush 4-line String Hall / Sustain Diffuser
            float hL, hR;
            hall_.tick(wL, wR, clampf(hallFb, 0.15f, 0.86f), clampf(hallDamp, 0.12f, 0.75f), fs_, hL, hR);
            const float hMix = isFreezeVoice ? 0.52f : (0.22f + 0.46f * std::max(spc, (voice == 0 || voice == 3 || voice == 4 || voice == 5) ? c2 * 0.7f : 0.0f));
            wL = wL * (1.0f - 0.35f * hMix) + hL * hMix;
            wR = wR * (1.0f - 0.35f * hMix) + hR * hMix;

            // Infinite Dual-Grain Freeze Cloud (voices 7-9 + Hold latch)
            if (freezeActive || freeze_.holdLevel > 0.0f)
            {
                float fL, fR;
                freeze_.tick(wL, wR, freezeActive, autoFreeze, holdBtn, inEnv_, glissSec, fs_, fL, fR);
                wL = fL; wR = fR;
            }

            // Master Tone tilt
            if (toneOn)
            {
                toneLpL_ += lpA * (wL - toneLpL_); toneLpR_ += lpA * (wR - toneLpR_);
                if (tone < 0.5f) { wL = toneLpL_; wR = toneLpR_; }
                else { wL += shelf * (wL - toneLpL_); wR += shelf * (wR - toneLpR_); }
            }

            // BENT mods (strictly bypassed when bend == false -> bit-identical to stock!)
            if (bend)
            {
                if (bVoicing == 1) // Aged: warm vintage lo-fi rolloff
                {
                    toneLpL_ += 0.18f * (wL - toneLpL_); toneLpR_ += 0.18f * (wR - toneLpR_);
                    wL = toneLpL_; wR = toneLpR_;
                }
                else if (bVoicing == 2) // Glass: airy high-mid boost
                {
                    toneLpL_ += 0.14f * (wL - toneLpL_); toneLpR_ += 0.14f * (wR - toneLpR_);
                    wL = 0.78f * (wL + 1.55f * (wL - toneLpL_));
                    wR = 0.78f * (wR + 1.55f * (wR - toneLpR_));
                }
                if (bRosin > 0.0f)
                {
                    wL = rosinL_.tick(wL * rosinDrive) * rosinTrim;
                    wR = rosinR_.tick(wR * rosinDrive) * rosinTrim;
                }
                if (clkStep > 0.0f)
                {
                    holdClock_ += clkStep;
                    if (holdClock_ >= 1.0f) { holdClock_ -= (float)(int)holdClock_; holdL_ = wL; holdR_ = wR; }
                    wL = holdL_; wR = holdR_;
                }
                if (ghostMix > 0.0f)
                {
                    const int rp = (ghostPos_ - ghostDelay + kGhostMax) & (kGhostMax - 1);
                    const float gl = ghostL_[rp], gr = ghostR_[rp];
                    ghostL_[ghostPos_] = clampf(wL + gl * ghostFb, -2.0f, 2.0f);
                    ghostR_[ghostPos_] = clampf(wR + gr * ghostFb, -2.0f, 2.0f);
                    wL = wL * 0.82f + gl * ghostMix * 0.65f;
                    wR = wR * 0.82f + gr * ghostMix * 0.65f;
                    ghostPos_ = (ghostPos_ + 1) & (kGhostMax - 1);
                }
            }

            // DC block output
            const float dL = wL - dcXL_ + 0.997f * dcYL_; dcXL_ = wL; dcYL_ = dL;
            const float dR = wR - dcXR_ + 0.997f * dcYR_; dcXR_ = wR; dcYR_ = dR;
            wL = dL * voiceTrim; wR = dR * voiceTrim;

            // Wet-level governor: keeps wet loudness <= incoming audio at any setting (freeze voices keep held ref)
            const float wp2 = 0.5f * (wL * wL + wR * wR);
            wetPow_ += kWetPow * (wp2 - wetPow_);
            const float refPow = freeze_.frozen ? std::max(inPow_, 0.008f) : inPow_;
            const float targetGov = (wetPow_ > refPow * 0.95f && wetPow_ > 1.0e-10f)
                                    ? std::sqrt(std::max(refPow * 0.95f, 1.0e-11f) / wetPow_) : 1.0f;
            gov_ += (targetGov < gov_ ? (kGov * 2.5f) : kGov) * (std::min(1.0f, targetGov) - gov_);
            wL *= gov_; wR *= gov_;

            // Dry + Effect mix + Master Level + transparent peak ceiling (< 0.89)
            float el = (L[i] * dryG + wL * effG) * lvl;
            float er = (R[i] * dryG + wR * effG) * lvl;
            auto ceilSoft = [](float x) {
                const float ax = std::fabs(x);
                if (ax <= 0.78f) return x;
                const float s = x > 0.0f ? 1.0f : -1.0f;
                return s * (0.78f + 0.11f * std::tanh((ax - 0.78f) / 0.11f));
            };
            el = ceilSoft(el); er = ceilSoft(er);

            // Click-free bypass crossfade
            engMix_ = clampf(engMix_ + (engGoal > engMix_ ? engStep : -engStep), 0.0f, 1.0f);
            if (engMix_ >= 1.0f) { outL[i] = el; outR[i] = er; }
            else { outL[i] = L[i] + (el - L[i]) * engMix_; outR[i] = R[i] + (er - R[i]) * engMix_; }
        }
    }

    static constexpr int kGhostMax = 16384;
    Tables common_[2], other_;
    const Tables* t_ = nullptr;
    StringBank bank_;
    EnsembleChorus chorus_;
    StringHall hall_;
    FreezeCloud freeze_;
    Phaser4 phaserL_, phaserR_;
    Svf body_[3], vox_[3], ctrlLp_, envFilt_;
    AdaaClip rosinL_, rosinR_;
    Settings set_;
    float fs_ = 44100.0f;
    float toneLpL_ = 0, toneLpR_ = 0;
    float ghostL_[kGhostMax] = {}, ghostR_[kGhostMax] = {};
    int ghostPos_ = 0;
    float inEnv_ = 0, inPow_ = 0, wetPow_ = 0, gov_ = 1.0f, engMix_ = 1.0f;
    float flutPh_ = 0, driftPh_ = 0, phaseLfo_ = 0, holdClock_ = 0, holdL_ = 0, holdR_ = 0, voxEnv_ = 0;
    float dcXL_ = 0, dcYL_ = 0, dcXR_ = 0, dcYR_ = 0;
    uint32_t rng_ = 0x5719a11u;
    bool first_ = true;
};

}  // namespace stg

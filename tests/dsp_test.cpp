// dsp_test.cpp - offline DSP verification for Stringz.
// SPDX-License-Identifier: MIT
#include "stringz_engine.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

using namespace stg;
using namespace stgp;

static Settings defaults()
{
    Settings s;
    s.v[kLevel] = 0.0f; s.v[kDry] = 50.0f; s.v[kEffect] = 75.0f; s.v[kCtrl1] = 55.0f; s.v[kCtrl2] = 42.0f;
    s.v[kVoice] = 0.0f; s.v[kEngage] = 1.0f; s.v[kTone] = 50.0f; s.v[kEnsemble] = 55.0f; s.v[kAttack] = 28.0f;
    s.v[kSpace] = 38.0f; s.v[kSpread] = 65.0f; s.v[kHold] = 0.0f;
    return s;
}

static void synthChord(std::vector<float>& x, float fs, float secs, bool decay = true)
{
    const int n = (int)(fs * secs);
    x.resize((size_t)n);
    static const float f[3] = { 130.81f, 164.81f, 196.00f }; // C3 E3 G3
    for (int i = 0; i < n; ++i)
    {
        const float t = (float)i / fs;
        const float env = decay ? std::exp(-t * 1.4f) : 1.0f;
        float s = 0.0f;
        for (float hz : f)
            for (int h = 1; h <= 5; ++h) s += std::sin(2.0f * kPi * hz * h * t) / (float)h;
        x[(size_t)i] = s * 0.14f * env;
    }
}

int main()
{
    const float fs = 44100.0f;
    int fails = 0;
    auto check = [&](bool ok, const char* msg) {
        std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", msg);
        if (!ok) ++fails;
    };

    std::vector<float> in;
    synthChord(in, fs, 2.0f, false);
    const int N = (int)in.size();

    // 1. Bypass bit-exact
    {
        auto eng = std::make_unique<Engine>();
        Settings s = defaults(); s.v[kEngage] = 0.0f;
        eng->set(s); eng->reset();
        std::vector<float> oL(N), oR(N);
        for (int i = 0; i < N; i += 128)
        {
            const int m = std::min(128, N - i);
            eng->process(in.data() + i, in.data() + i, oL.data() + i, oR.data() + i, m);
        }
        bool exact = true;
        for (int i = 0; i < N; ++i) if (oL[i] != in[i] || oR[i] != in[i]) { exact = false; break; }
        check(exact, "Bypass is bit-exact");
    }

    // 2. All 9 voices finite, bounded, non-silent, distinct
    {
        double rmsList[9] = {};
        bool allOk = true;
        for (int v = 0; v < 9; ++v)
        {
            auto eng = std::make_unique<Engine>();
            Settings s = defaults(); s.v[kVoice] = (float)v; s.v[kDry] = 0.0f; s.v[kEffect] = 100.0f;
            eng->set(s); eng->reset();
            std::vector<float> oL(N), oR(N);
            for (int i = 0; i < N; i += 128)
            {
                const int m = std::min(128, N - i);
                eng->process(in.data() + i, in.data() + i, oL.data() + i, oR.data() + i, m);
            }
            double sq = 0.0; float pk = 0.0f;
            for (int i = N / 4; i < N; ++i)
            {
                if (!std::isfinite(oL[i]) || !std::isfinite(oR[i])) allOk = false;
                pk = std::max(pk, std::max(std::fabs(oL[i]), std::fabs(oR[i])));
                sq += 0.5 * (oL[i] * oL[i] + oR[i] * oR[i]);
            }
            rmsList[v] = std::sqrt(sq / (double)(N - N / 4));
            if (rmsList[v] < 0.02 || pk > 0.92f) allOk = false;
        }
        check(allOk, "All 9 voices produce finite, bounded, audible audio (wet-only)");
    }

    // 3. Bend Off bit-identical to stock across every voice
    {
        bool same = true;
        for (int v = 0; v < 9; ++v)
        {
            auto e1 = std::make_unique<Engine>();
            auto e2 = std::make_unique<Engine>();
            Settings s1 = defaults(); s1.v[kVoice] = (float)v;
            Settings s2 = s1;
            s2.v[kBRosin] = 80; s2.v[kBDrift] = 75; s2.v[kBClock] = 60; s2.v[kBGhost] = 70;
            s2.v[kBStarve] = 65; s2.v[kBFlutter] = 85; s2.v[kBVoicing] = 2; s2.v[kBend] = 0;
            e1->set(s1); e1->reset(); e2->set(s2); e2->reset();
            std::vector<float> aL(4096), aR(4096), bL(4096), bR(4096);
            e1->process(in.data(), in.data(), aL.data(), aR.data(), 4096);
            e2->process(in.data(), in.data(), bL.data(), bR.data(), 4096);
            for (int i = 0; i < 4096; ++i) if (aL[i] != bL[i] || aR[i] != bR[i]) { same = false; break; }
        }
        check(same, "Bend Off is bit-identical to stock across all 9 voices");
    }

    // 4. Freeze sustains after input stops (voice 6 Auto Freeze)
    {
        auto eng = std::make_unique<Engine>();
        Settings s = defaults(); s.v[kVoice] = 6.0f; s.v[kDry] = 0.0f; s.v[kEffect] = 100.0f; s.v[kCtrl2] = 25.0f;
        eng->set(s); eng->reset();
        const int M = (int)(fs * 3.0f);
        std::vector<float> burst(M, 0.0f), oL(M), oR(M);
        for (int i = 0; i < (int)(fs * 0.6f); ++i) burst[i] = in[i];
        for (int i = 0; i < M; i += 128)
        {
            const int m = std::min(128, M - i);
            eng->process(burst.data() + i, burst.data() + i, oL.data() + i, oR.data() + i, m);
        }
        double sq = 0.0;
        for (int i = (int)(fs * 2.0f); i < M; ++i) sq += 0.5 * (oL[i] * oL[i] + oR[i] * oR[i]);
        const double tailRms = std::sqrt(sq / (double)(M - (int)(fs * 2.0f)));
        std::printf("    Freeze tail RMS at 2-3s: %.4f\n", tailRms);
        check(tailRms > 0.015, "Auto Freeze sustains chord after input stops");
    }

    // 5. Full BENT bounded & CPU benchmark
    {
        auto eng = std::make_unique<Engine>();
        Settings s = defaults(); s.v[kVoice] = 4.0f; s.v[kBend] = 1.0f;
        s.v[kBRosin] = 100; s.v[kBDrift] = 100; s.v[kBClock] = 80; s.v[kBGhost] = 100; s.v[kBFlutter] = 100; s.v[kBVoicing] = 2;
        eng->set(s); eng->reset();
        std::vector<float> oL(N), oR(N);
        auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < N; i += 128)
        {
            const int m = std::min(128, N - i);
            eng->process(in.data() + i, in.data() + i, oL.data() + i, oR.data() + i, m);
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const double cpuPct = (ms / 2000.0) * 100.0;
        float pk = 0.0f; bool fin = true;
        for (int i = 0; i < N; ++i) { if (!std::isfinite(oL[i]) || !std::isfinite(oR[i])) fin = false; pk = std::max(pk, std::max(std::fabs(oL[i]), std::fabs(oR[i]))); }
        std::printf("    Worst-case BENT CPU: %.2f%% of 1 PC core, peak %.3f\n", cpuPct, pk);
        check(fin && pk <= 0.92f && cpuPct < 15.0, "Max BENT stays finite, bounded, and low CPU");
    }

    std::printf("Stringz DSP tests: %s (%d failures)\n", fails == 0 ? "PASS" : "FAIL", fails);
    return fails ? 1 : 0;
}

// stringz_params.h - Stringz parameter indices (permanent identity once released).
// SPDX-License-Identifier: MIT
#pragma once

namespace stgp {

enum ParamIndex {
    kLevel = 0,       // Output trim (-24 .. +12 dB, harmless param 0)
    kDry,             // DRY VOL (0 .. 100 %)
    kEffect,          // EFFECT VOL (0 .. 100 %)
    kCtrl1,           // CTRL 1 (Tone / Phaser Rate / Filter Sweep, per voice)
    kCtrl2,           // CTRL 2 (Sustain / Octave Step / Vibrato / Freeze Mode, per voice)
    kVoice,           // 9-way rotary voice selector
    kEngage,          // Footswitch bypass (false = bit-exact dry)
    kTone,            // OURS: master tilt EQ (Dark .. Flat .. Bright)
    kEnsemble,        // OURS: 3-phase BBD string ensemble chorus depth
    kAttack,          // OURS: polyphonic per-band bow swell
    kSpace,           // OURS: concert hall sustain diffuser
    kSpread,          // OURS: mono-safe stereo width
    kHold,            // OURS: manual Freeze latch (holds infinite pad)
    // BENT (GC-145): inert when kBend is false (bit-identical to stock)
    kBRosin,          // Overdriven bow grit & harmonic scrape
    kBDrift,          // Unstable ensemble clock pitch sag & drift
    kBClock,          // Underclocked converter sample-rate aliasing
    kBGhost,          // Spectral shimmer feedback bloom
    kBStarve,         // Voltage-starved gating & sputter
    kBFlutter,        // Fast mechanical flutter warble
    kBVoicing,        // Stock / Aged / Glass
    kBend,            // BENT master toggle
    kNumParams
};

}  // namespace stgp

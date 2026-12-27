// Stringz.cpp - Stringz: nine-voice polyphonic string ensemble & Freeze effect for standalone MPCs.
//
// SPDX-License-Identifier: MIT
//
// Transforms guitar, keys, synths or loops into nine string ensemble and string-synthesizer voices
// (Symphonic, Poly 80s, PCM, Floppy, Ensemble, Analog Str, Orch Freeze, Synth Freeze, Vox Freeze),
// with voice-adaptive Ctrl 1 and Ctrl 2, Dry and Effect mix, master Tone, Ensemble chorus, polyphonic
// bow Attack, concert hall Space, stereo Spread, manual Hold freeze latch and a BENT circuit-bending page.
//
// Thread-safe: engine buffers are built in the constructor; prepare()/reset() only set atomics handled on
// the audio thread; no allocation, locks, I/O or host calls in process(). Ends in GC_PLUGIN_ENTRY.

#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "stringz_engine.h"
#include "stringz_params.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace stgp;

class Stringz : public mpc::Plugin
{
public:
    Stringz() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        auto knob = [&](const char* id, const char* name, float def) { addParam(floatParam(id, name, 0.0f, 100.0f, def, "", 0)); };
        addParam(floatParam("level", "Level", -24.0f, 12.0f, 0.0f, "", 1));
        knob("dry", "Dry", 50);
        knob("effect", "Effect", 75);
        knob("ctrl1", "Ctrl 1", 55);
        knob("ctrl2", "Ctrl 2", 42);
        addParam(choiceParam("voice", "Voice", { "Symphonic", "Poly 80s", "PCM", "Floppy", "Ensemble",
                                                 "Analog Str", "Orch Freeze", "Synth Freeze", "Vox Freeze" }, 0));
        addParam(boolParam("engage", "Engage", true));
        knob("tone", "Tone", 50);
        knob("ensemble", "Ensemble", 55);
        knob("attack", "Attack", 28);
        knob("space", "Space", 38);
        knob("spread", "Spread", 65);
        addParam(boolParam("hold", "Hold", false));
        // BENT (GC-145)
        knob("b_rosin", "Rosin", 0);
        knob("b_drift", "Drift", 0);
        knob("b_clock", "Clock", 0);
        knob("b_ghost", "Ghost", 0);
        knob("b_starve", "Starve", 0);
        knob("b_flutter", "Flutter", 0);
        addParam(choiceParam("b_voicing", "Voicing", { "Stock", "Aged", "Glass" }, 0));
        addParam(boolParam("b_bend", "Bend", false));

        if (numParams() != kNumParams) mpc::log("Stringz: parameter count mismatch");
        engine_.reset(new stg::Engine());
        addPrograms();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 44100.0, std::memory_order_release);
        resetPending_.store(true, std::memory_order_release);
    }

    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        const double newFs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (newFs > 0.0) { engine_->prepare(newFs); resetPending_.store(false, std::memory_order_release); }
        else if (resetPending_.exchange(false, std::memory_order_acq_rel)) engine_->reset();

        stg::Settings s;
        for (int i = 0; i < kNumParams; ++i) s.v[i] = get(i);
        engine_->set(s);

        const int n = ctx.numFrames;
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        engine_->process(inL, inR, outL, outR, n);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[40];
        const int iv = (int)std::lround(v);
        auto pct = [&](float x) { std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(x)); return std::string(buf); };
        switch (index)
        {
            case kLevel: std::snprintf(buf, sizeof buf, "%+.1f dB", (double)v); out = buf; return true;
            case kDry: case kEffect: case kEnsemble: case kSpace: case kSpread:
                out = iv <= 0 ? "Off" : pct(v); return true;
            case kCtrl1:
                out = pct(v); return true;
            case kCtrl2:
                out = pct(v); return true;
            case kAttack:
            {
                const double ms = (0.004 + 0.75 * (v * 0.01) * (v * 0.01)) * 1000.0;
                if (ms < 1000.0) std::snprintf(buf, sizeof buf, "%.0f ms", ms);
                else std::snprintf(buf, sizeof buf, "%.2f s", ms * 0.001);
                out = buf; return true;
            }
            case kTone:
                if (std::fabs(v - 50.0f) < 1.5f) { out = "Flat"; return true; }
                std::snprintf(buf, sizeof buf, "%s %d", v < 50.0f ? "Dark" : "Bright", (int)std::lround(std::fabs(v - 50.0f) * 2.0f));
                out = buf; return true;
            case kBRosin: case kBDrift: case kBClock: case kBGhost: case kBStarve: case kBFlutter:
                out = iv <= 0 ? "Off" : pct(v); return true;
            default: break;
        }
        return false;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Stringz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('S', 't', 'g', 'z');
        i.version = 1000;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    void addPrograms()
    {
        std::vector<float> def((size_t)numParams());
        for (int i = 0; i < numParams(); ++i) def[(size_t)i] = param(i).def;
        struct KV { int p; float v; };
        auto prog = [&](const char* name, std::initializer_list<KV> kv) {
            std::vector<float> v = def;
            for (const KV& x : kv) v[(size_t)x.p] = x.v;
            addProgram(name, v);
        };
        prog("Init", {});
        prog("Grand Symphonic", { { kVoice, 0 }, { kDry, 30 }, { kEffect, 85 }, { kCtrl1, 62 }, { kCtrl2, 58 }, { kAttack, 38 }, { kSpace, 52 } });
        prog("Neon 80s Pad", { { kVoice, 1 }, { kDry, 20 }, { kEffect, 90 }, { kCtrl1, 58 }, { kCtrl2, 85 }, { kEnsemble, 80 }, { kAttack, 42 } });
        prog("Studio PCM Lush", { { kVoice, 2 }, { kDry, 35 }, { kEffect, 80 }, { kCtrl1, 64 }, { kCtrl2, 48 }, { kSpace, 45 } });
        prog("Optical Disc", { { kVoice, 3 }, { kDry, 25 }, { kEffect, 88 }, { kCtrl1, 45 }, { kCtrl2, 55 }, { kTone, 42 } });
        prog("Phased Ensemble", { { kVoice, 4 }, { kDry, 25 }, { kEffect, 88 }, { kCtrl1, 38 }, { kCtrl2, 52 }, { kEnsemble, 82 }, { kSpread, 85 } });
        prog("Analog Brass Swell", { { kVoice, 5 }, { kDry, 30 }, { kEffect, 85 }, { kCtrl1, 78 }, { kCtrl2, 48 }, { kAttack, 22 } });
        prog("Auto Orch Drone", { { kVoice, 6 }, { kDry, 40 }, { kEffect, 82 }, { kCtrl1, 58 }, { kCtrl2, 28 }, { kSpace, 60 } });
        prog("Synth Cloud Hold", { { kVoice, 7 }, { kDry, 35 }, { kEffect, 85 }, { kCtrl1, 65 }, { kCtrl2, 32 }, { kEnsemble, 75 } });
        prog("Cathedral Choir Pad", { { kVoice, 8 }, { kDry, 25 }, { kEffect, 88 }, { kCtrl1, 46 }, { kCtrl2, 25 }, { kSpace, 72 }, { kSpread, 85 } });
        prog("Tight Pizzicato", { { kVoice, 0 }, { kDry, 55 }, { kEffect, 72 }, { kCtrl1, 70 }, { kCtrl2, 12 }, { kAttack, 0 }, { kSpace, 15 } });
        prog("Lo-Fi Sample Glue", { { kVoice, 3 }, { kDry, 50 }, { kEffect, 65 }, { kCtrl1, 35 }, { kCtrl2, 38 }, { kTone, 36 }, { kSpread, 40 } });
        prog("Cinematic Sub Bed", { { kVoice, 1 }, { kDry, 20 }, { kEffect, 90 }, { kCtrl1, 42 }, { kCtrl2, 5 }, { kAttack, 58 }, { kSpace, 68 } });
        prog("Bent: Sawed Rosin", { { kVoice, 0 }, { kDry, 25 }, { kEffect, 85 }, { kBend, 1 }, { kBRosin, 72 }, { kBVoicing, 2 } });
        prog("Bent: Haunted Disc", { { kVoice, 3 }, { kDry, 20 }, { kEffect, 88 }, { kBend, 1 }, { kBDrift, 65 }, { kBFlutter, 58 }, { kBVoicing, 1 } });
        prog("Bent: 8-Bit Shimmer", { { kVoice, 7 }, { kDry, 25 }, { kEffect, 85 }, { kBend, 1 }, { kBClock, 62 }, { kBGhost, 68 } });
        prog("Bent: Dying Bow", { { kVoice, 4 }, { kDry, 30 }, { kEffect, 85 }, { kBend, 1 }, { kBStarve, 55 }, { kBGhost, 45 }, { kBVoicing, 1 } });
        prog("Winter Quartet", { { kVoice, 0 }, { kDry, 35 }, { kEffect, 80 }, { kCtrl1, 44 }, { kCtrl2, 45 }, { kAttack, 55 }, { kSpace, 38 }, { kTone, 44 } });
        prog("Mirrorball Lift", { { kVoice, 1 }, { kDry, 30 }, { kEffect, 82 }, { kCtrl1, 75 }, { kCtrl2, 62 }, { kEnsemble, 65 }, { kSpread, 90 } });
        prog("Slow Horn Bloom", { { kVoice, 5 }, { kDry, 20 }, { kEffect, 88 }, { kCtrl1, 52 }, { kCtrl2, 70 }, { kAttack, 65 }, { kSpace, 48 } });
        prog("Frozen Choir", { { kVoice, 8 }, { kDry, 30 }, { kEffect, 85 }, { kCtrl1, 60 }, { kCtrl2, 45 }, { kSpace, 85 }, { kTone, 58 } });
    }

    std::unique_ptr<stg::Engine> engine_;
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ true };
};

GC_PLUGIN_ENTRY(Stringz)

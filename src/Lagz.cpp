// Lagz - the same moment, three ways late: grains, a tap table and a tape head on one clocked memory.
// The sound is made in lz_engine.h; this file is the front panel: parameters, programs and the clock.
//
// input -> low cut -> clocked memory (Grain | TDL | Tape) <- Loop, Feed -> Tone -> Mix -> Volume
//
// MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "lz_engine.h"

#include <atomic>
#include <cstdio>
#include <initializer_list>
#include <utility>

namespace {
// Order and ids are permanent once released.
enum P { pLevel, pMod, pClock, pVol, pP1, pP2, pMix, pLoop, pFeed, pTone, pProg, pLeft, pBypass, pHold, pOn, pLock, pStereo, pDuck, pLowCut,
         bSlip, bBit, bCross, bTable, bLate, bLeak, bLine, bBend, kCount };
enum Lock { Free, Note, Sync };
constexpr int kDivs = 13;
const float kDiv[kDivs] = {.25f, 1 / 3.f, .375f, .5f, 2 / 3.f, .75f, 1, 4 / 3.f, 1.5f, 2, 3, 4, 8};   // in quarter notes
const char* const kDivName[kDivs] = {"1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/8.", "1/4", "1/2T", "1/4.", "1/2", "1/2.", "1 bar", "2 bars"};
const char* const kTapeName[6] = {"2x Rev", "1x Rev", "Half Rev", "Half Fwd", "1x Fwd", "2x Fwd"};

float knobClock(float v) { return lz::kClockLo * std::pow(4.f, v * .01f); }
}

class Lagz : public mpc::Plugin
{
    static mpc::PluginInfo infoForHost()
    {
        mpc::PluginInfo i;
        i.name = "Lagz"; i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('L', 'a', 'g', 'z');
        i.version = 1000; i.isInstrument = false;
        i.numInputs = i.numOutputs = 2; i.tailSamples = 44100 * 8;
        return i;
    }

    lz::Engine engine;
    float last[kCount]{};
    bool first = true;
    std::atomic<float> bpm{0};                       // the MPC's tempo; the screen asks for texts from another thread

    // The clock the memory runs at: the knob, the nearest semitone, or the nearest note value of the MPC's tempo.
    float clockHz(float knob, int lock, int prog, int* div) const
    {
        if (div) *div = -1;
        if (lock == Note) return lz::kClockLo * std::pow(2.f, std::floor(knob * .24f + .5f) / 12.f);
        const float hz = knobClock(knob), t = bpm.load(std::memory_order_relaxed);
        if (lock != Sync || t <= 0) return hz;
        const float len = prog == lz::Tdl ? float(lz::kShape) : prog == lz::Tape ? lz::kPlain : float(lz::kMem);
        float best = 1e9f, out = hz;
        for (int i = 0; i < kDivs; i++)
        {
            const float f = len / (kDiv[i] * 60.f / t);
            if (f < lz::kClockLo * .999f || f > lz::kClockHi * 1.001f) continue;
            const float d = std::fabs(std::log(f / hz));
            if (d < best) { best = d; out = f; if (div) *div = i; }
        }
        return out;
    }

public:
    Lagz() : mpc::Plugin(infoForHost())
    {
        addParam(mpc::floatParam("level", "Level", -24, 12, 0, "", 1));              // our output trim; harmless when the host nudges it
        addParam(mpc::intParam("mod", "Mod", 0, 100, 12, ""));                       // random clock vibrato
        addParam(mpc::intParam("clock", "Clock", 0, 100, 58, ""));                   // 12.5 .. 50 kHz: time and pitch of the memory
        addParam(mpc::intParam("vol", "Volume", 0, 100, 50, ""));                    // unity at noon, +16 dB at the top
        addParam(mpc::intParam("p1", "P1", 0, 100, 22, ""));                         // Move / Shape / Oct
        addParam(mpc::intParam("p2", "P2", 0, 100, 68, ""));                         // Mode / Verb / Rand
        addParam(mpc::intParam("mix", "Mix", 0, 100, 40, ""));
        addParam(mpc::intParam("loop", "Loop", 0, 100, 28, ""));                     // 75 = for ever, 100 = input closed
        addParam(mpc::intParam("feed", "Feed", 0, 100, 22, ""));                     // feedback inside the algorithm
        addParam(mpc::intParam("tone", "Tone", 0, 100, 50, ""));                     // tilt, flat at noon
        addParam(mpc::choiceParam("prog", "Prog", {"Grain", "TDL", "Tape"}, lz::Tdl));
        addParam(mpc::choiceParam("left", "Left", {"Frozen", "Endless", "Feed"}, 0));  // what the Hold switch does
        addParam(mpc::choiceParam("bypass", "Bypass Mode", {"True", "Gate", "Trail"}, 0));
        addParam(mpc::boolParam("hold", "Hold", false));
        addParam(mpc::boolParam("on", "Engage", true));
        addParam(mpc::choiceParam("lock", "Lock", {"Free", "Note", "Sync"}, 0));
        addParam(mpc::intParam("stereo", "Stereo", 0, 100, 0, ""));                  // 0 = the mono box
        addParam(mpc::intParam("duck", "Duck", 0, 100, 0, ""));
        addParam(mpc::intParam("lowcut", "Low Cut", 0, 100, 0, ""));                 // 0 = off
        addParam(mpc::intParam("b_slip", "Slip", 0, 100, 0, ""));
        addParam(mpc::intParam("b_bit", "Bit", 0, 100, 0, ""));
        addParam(mpc::intParam("b_cross", "Cross", 0, 100, 0, ""));
        addParam(mpc::intParam("b_table", "Table", 0, 100, 0, ""));
        addParam(mpc::intParam("b_late", "Late", 0, 100, 0, ""));
        addParam(mpc::intParam("b_leak", "Leak", 0, 100, 0, ""));
        addParam(mpc::choiceParam("b_line", "Line", {"Low", "Mid", "High"}, 1));
        addParam(mpc::boolParam("b_bend", "Bend", false));
        programs();
    }

    void prepare(double rate, int) override { engine.prepare(float(rate > 0 ? rate : 44100)); first = true; }
    void reset() override { engine.reset(); first = true; }

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[32];
        const int n = int(v + .5f), prog = getInt(pProg);
        const float x = v * .01f;
        if (i == pClock)
        {
            int div;
            const float hz = clockHz(v, getInt(pLock), prog, &div);
            if (div >= 0) { out = kDivName[div]; return true; }
            std::snprintf(s, sizeof s, "%.1f kHz", double(hz) / 1000);
        }
        else if (i == pP1)
        {
            if (prog == lz::Tape) { out = kTapeName[std::min(5, int(x * 6))]; return true; }
            if (prog == lz::Tdl) { if (std::abs(n - 50) <= 2) { out = "Gate"; return true; } std::snprintf(s, sizeof s, n < 50 ? "Decay %d" : "Swell %d", std::abs(n - 50) * 2); }
            else if (getInt(pP2) > 50) std::snprintf(s, sizeof s, "Scrub %d", n);
            else if (std::abs(n - 50) <= 1) { out = "Freeze"; return true; }
            else std::snprintf(s, sizeof s, n < 50 ? "Rev %d %%" : "Fwd %d %%", std::abs(n - 50) * 2);
        }
        else if (i == pP2)
        {
            const int d = std::abs(n - 50) * 2;
            if (prog == lz::Tdl) { if (d <= 4) { out = "Plain"; return true; } std::snprintf(s, sizeof s, n < 50 ? "Dense %d" : "Smear %d", d); }
            else if (prog == lz::Tape) { if (d <= 6) { out = "Fixed"; return true; } std::snprintf(s, sizeof s, n < 50 ? "Flips %d" : "Wild %d", d); }
            else { if (d <= 6) { out = "Scatter"; return true; } std::snprintf(s, sizeof s, n < 50 ? "Stretch %d" : "Scrub %d", d); }
        }
        else if (i == pLevel) std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v));
        else if (i == pVol)
        {
            const float db = 20 * std::log10(std::max(volGain(v), 1e-4f));
            if (n == 0) { out = "Off"; return true; }
            std::snprintf(s, sizeof s, db > .04f ? "+%.1f dB" : db < -.04f ? "%.1f dB" : "0.0 dB", double(db));
        }
        else if (i == pLoop && n >= 100) { out = "Closed"; return true; }
        else if (i == pLoop && n == 75) { out = "Forever"; return true; }
        else if (i == pLowCut) { if (n == 0) { out = "Off"; return true; } std::snprintf(s, sizeof s, "%d Hz", int(20 * std::pow(40.f, x) + .5f)); }
        else if (i == pStereo && n == 0) { out = "Mono"; return true; }
        else if ((i >= pProg && i <= pLock) || i == bLine || i == bBend) return false;
        else std::snprintf(s, sizeof s, "%d %%", n);
        out = s; return true;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 1 || !ctx.outputs) return;
        float t[kCount];
        for (int i = 0; i < kCount; i++) t[i] = get(i);
        if (!first)
        {
            int moved = 0;
            for (int i = 0; i < kCount; i++) moved += t[i] != last[i];
            if (moved >= 4) engine.snap();                 // a program, not a hand
        }
        std::copy(t, t + kCount, last);

        const bool tempo = ctx.transport.valid && ctx.transport.tempoValid && ctx.transport.bpm >= 20 && ctx.transport.bpm <= 400;
        bpm.store(tempo ? float(ctx.transport.bpm) : 0.f, std::memory_order_relaxed);

        lz::Settings s;
        s.level = std::pow(10.f, t[pLevel] * .05f);
        s.vol = volGain(t[pVol]);
        s.mod = t[pMod] * .01f; s.p1 = t[pP1] * .01f; s.p2 = t[pP2] * .01f; s.mix = t[pMix] * .01f; s.loop = t[pLoop] * .01f;
        s.feed = t[pFeed] * .01f; s.tone = t[pTone] * .01f;
        s.prog = int(t[pProg] + .5f); s.left = int(t[pLeft] + .5f); s.bypass = int(t[pBypass] + .5f);
        s.hold = t[pHold] > .5f; s.on = t[pOn] > .5f;
        s.clock = clockHz(t[pClock], int(t[pLock] + .5f), s.prog, nullptr);
        s.stereo = t[pStereo] * .01f; s.duck = t[pDuck] * .01f; s.lowcut = t[pLowCut] * .01f;
        if (t[bBend] > .5f)
        {
            s.slip = t[bSlip] * .01f; s.bit = t[bBit] * .01f; s.cross = t[bCross] * .01f; s.table = t[bTable] * .01f;
            s.late = t[bLate] * .01f; s.leak = t[bLeak] * .01f; s.line = int(t[bLine] + .5f);
        }

        // In-place buffers are fine: every frame is read before it is written.
        const float* in[2] = {nullptr, nullptr};
        for (int c = 0; c < 2; c++) if (ctx.inputs && ctx.numInputs > 0) in[c] = ctx.inputs[std::min(c, ctx.numInputs - 1)];
        float zero[64], spare[64];
        for (int at = 0; at < n;)
        {
            const int m = std::min(n - at, 64);
            if (!in[0] || !in[1]) std::fill(zero, zero + m, 0.f);
            engine.process(s, in[0] ? in[0] + at : zero, in[1] ? in[1] + at : zero, ctx.outputs[0] + at,
                           ctx.numOutputs > 1 && ctx.outputs[1] ? ctx.outputs[1] + at : spare, m);
            at += m;
        }
        first = false;
    }

private:
    static float volGain(float v) { return v <= 50 ? (v / 50) * (v / 50) : std::pow(10.f, (v - 50) * (16.f / 50) / 20); }

    using Set = std::initializer_list<std::pair<int, float>>;
    void prog(const char* name, Set set)
    {
        std::vector<float> v = {0, 12, 58, 50, 22, 68, 40, 28, 22, 50, float(lz::Tdl), 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0};
        for (auto& p : set) v[(size_t)p.first] = p.second;
        addProgram(name, v);
    }
    void programs()
    {
        using namespace lz;
        prog("Init", {});
        // tapped delay
        prog("Late Room", {{pP1, 18}, {pP2, 76}, {pLoop, 0}, {pFeed, 30}, {pClock, 62}, {pMix, 42}});
        prog("Gated Crate", {{pP1, 50}, {pP2, 30}, {pLoop, 0}, {pFeed, 0}, {pClock, 92}, {pMix, 46}, {pMod, 0}});
        prog("Reverse Tide", {{pP1, 92}, {pP2, 62}, {pLoop, 10}, {pFeed, 18}, {pClock, 55}, {pMix, 50}});
        prog("Smoke Stairs", {{pP1, 12}, {pP2, 92}, {pLoop, 40}, {pFeed, 34}, {pClock, 30}, {pTone, 40}, {pStereo, 70}});
        prog("Sparse Alley", {{pP1, 36}, {pP2, 50}, {pLoop, 36}, {pFeed, 12}, {pClock, 40}, {pLock, Sync}, {pStereo, 60}, {pMix, 36}});
        prog("Break Shape", {{pP1, 30}, {pP2, 18}, {pLoop, 0}, {pFeed, 10}, {pClock, 85}, {pDuck, 40}, {pLowCut, 30}, {pMod, 0}});
        prog("Slow Bloom", {{pP1, 78}, {pP2, 94}, {pLoop, 45}, {pFeed, 38}, {pClock, 18}, {pStereo, 80}, {pMix, 52}, {pMod, 28}});
        prog("Endless Hallway", {{pP1, 20}, {pP2, 84}, {pLoop, 68}, {pFeed, 24}, {pClock, 34}, {pLeft, Endless}, {pStereo, 50}});
        // grain
        prog("Dust Stretch", {{pProg, Grain}, {pP1, 70}, {pP2, 16}, {pLoop, 30}, {pFeed, 16}, {pClock, 56}, {pMix, 48}});
        prog("Held Breath", {{pProg, Grain}, {pP1, 50}, {pP2, 8}, {pLoop, 55}, {pFeed, 30}, {pClock, 46}, {pStereo, 85}, {pMix, 55}});
        prog("Back Pages", {{pProg, Grain}, {pP1, 0}, {pP2, 2}, {pLoop, 0}, {pFeed, 20}, {pClock, 58}, {pMix, 50}});
        prog("Confetti", {{pProg, Grain}, {pP1, 50}, {pP2, 50}, {pLoop, 35}, {pFeed, 30}, {pClock, 80}, {pStereo, 100}, {pMix, 45}});
        prog("Hand Scrub", {{pProg, Grain}, {pP1, 62}, {pP2, 90}, {pLoop, 20}, {pFeed, 10}, {pClock, 50}, {pMix, 50}, {pMod, 0}});
        prog("Sunken Choir", {{pProg, Grain}, {pP1, 60}, {pP2, 28}, {pLoop, 50}, {pFeed, 46}, {pClock, 8}, {pTone, 36}, {pStereo, 70}, {pMix, 52}});
        prog("Half Remembered", {{pProg, Grain}, {pP1, 74}, {pP2, 34}, {pLoop, 42}, {pFeed, 22}, {pClock, 38}, {pLock, Note}, {pStereo, 40}});
        // tape
        prog("Octave Ladder", {{pProg, Tape}, {pP1, 92}, {pP2, 50}, {pLoop, 0}, {pFeed, 48}, {pClock, 72}, {pLock, Sync}, {pMix, 40}});
        prog("Under Stairs", {{pProg, Tape}, {pP1, 58}, {pP2, 50}, {pLoop, 20}, {pFeed, 40}, {pClock, 64}, {pMix, 44}});
        prog("Straight Loop", {{pProg, Tape}, {pP1, 75}, {pP2, 50}, {pLoop, 42}, {pFeed, 0}, {pClock, 70}, {pLock, Sync}, {pMix, 36}, {pMod, 6}});
        prog("Reverse Reel", {{pProg, Tape}, {pP1, 25}, {pP2, 50}, {pLoop, 30}, {pFeed, 14}, {pClock, 66}, {pMix, 46}});
        prog("Coin Flip", {{pProg, Tape}, {pP1, 75}, {pP2, 24}, {pLoop, 36}, {pFeed, 26}, {pClock, 74}, {pStereo, 60}, {pMix, 44}});
        prog("Junk Drawer", {{pProg, Tape}, {pP1, 75}, {pP2, 88}, {pLoop, 45}, {pFeed, 30}, {pClock, 60}, {pStereo, 90}, {pMix, 48}});
        prog("Worn Ribbon", {{pProg, Tape}, {pP1, 75}, {pP2, 50}, {pLoop, 55}, {pFeed, 20}, {pClock, 6}, {pTone, 30}, {pMod, 55}, {pMix, 40}});
        prog("Send: All Late", {{pMix, 100}, {pP1, 30}, {pP2, 70}, {pLoop, 34}, {pFeed, 26}, {pStereo, 60}});
        // bent
        prog("Bent: Slipping Clock", {{bBend, 1}, {bSlip, 70}, {pLoop, 40}, {pClock, 56}});
        prog("Bent: Stuck Bit", {{bBend, 1}, {bBit, 75}, {bLine, 2}, {pProg, Grain}, {pP1, 68}, {pP2, 20}, {pLoop, 30}});
        prog("Bent: Crossed Heads", {{bBend, 1}, {bCross, 75}, {bLate, 45}, {pProg, Tape}, {pP1, 75}, {pP2, 50}, {pStereo, 40}, {pLoop, 30}});
        prog("Bent: Loose Table", {{bBend, 1}, {bTable, 100}, {bLeak, 55}, {pP1, 66}, {pP2, 40}, {pLoop, 44}, {pFeed, 30}});
    }
};
GC_PLUGIN_ENTRY(Lagz)

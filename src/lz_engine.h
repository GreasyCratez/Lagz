// lz_engine.h - the sound of Lagz: one clocked memory of fixed length, read three ways.
//
// host rate:  in -> low cut -> [mono/stereo] -> anti-alias low-pass -> resampled to the CLOCK
// clock rate: memory write = input + Loop (what was written one pass ago) + Feed (the wet sound)
//             memory read  = Grain (grains), TDL (tap table) or Tape (moving head) -> tilt Tone
// host rate:  resampled back -> low-pass -> Duck -> Mix with the dry input -> Volume
//
// The clock (12.5 .. 50 kHz) IS the sample rate of the memory, so turning it moves time and pitch together.
// No allocation outside prepare(). MIT, (c) 2026 GreasyCratez.
#pragma once
#include "gc_memory.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace lz {

constexpr int kMem = 32768, kMask = kMem - 1;     // words of memory: 2.62 s at 12.5 kHz, 0.66 s at 50 kHz
constexpr int kShape = 28672;                     // the longest tap: 2.29 s .. 0.57 s
constexpr int kBase = 20, kTaps = 2 * kBase;      // taps per side, and the second set "denser" brings in
constexpr float kClockLo = 12500.f, kClockHi = 50000.f;
constexpr float kGrain = 3072.f;                  // grain length in clock ticks
constexpr float kTapeFade = 384.f;
constexpr float kPlain = kMem - 2 * kTapeFade - 8;   // 1x forward: the delay is the whole memory, less the splice room

enum Prog { Grain, Tdl, Tape };
enum Left { Frozen, Endless, Feed };
enum Bypass { True, Gate, Trail };

struct Settings
{
    float clock = 25000, mod = 0, p1 = .5f, p2 = .5f, mix = .5f, loop = 0, feed = 0, tone = .5f;
    float stereo = 0, duck = 0, lowcut = 0, vol = 1, level = 1;
    int prog = Tdl, left = Frozen, bypass = True, line = 1;
    bool hold = false, on = true;
    float slip = 0, bit = 0, cross = 0, table = 0, late = 0, leak = 0;      // BENT; all 0 = the stock box
};

inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float flush(float v) { return std::fabs(v) < 1e-15f ? 0.f : v; }
// straight up to .9, then a rounded ceiling just under 1.4: exact copies stay exact
inline float ceilingSoft(float x)
{
    const float a = std::fabs(x);
    if (a <= .9f) return x;
    const float o = a - .9f, y = .9f + o / (1.f + 2.f * o);
    return x < 0 ? -y : y;
}
inline float hermite(const float* p, float t)     // between p[1] and p[2]
{
    const float c1 = .5f * (p[2] - p[0]);
    const float c2 = p[0] - 2.5f * p[1] + 2.f * p[2] - .5f * p[3];
    const float c3 = .5f * (p[3] - p[0]) + 1.5f * (p[1] - p[2]);
    return ((c3 * t + c2) * t + c1) * t + p[1];
}

struct Rng
{
    uint32_t s = 1;
    float next() { s = s * 1664525u + 1013904223u; return float(s >> 8) * (1.f / 16777216.f); }   // 0 .. 1
};

struct Svf                                        // zero-delay low/high-pass, safe to move every few samples
{
    float a1 = 0, a2 = 0, a3 = 0, k = 1.41f, s1 = 0, s2 = 0;
    void set(float g, float q) { k = 1.f / q; a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    float low(float x) { float v1, v2; step(x, v1, v2); return v2; }
    float high(float x) { float v1, v2; step(x, v1, v2); return x - k * v1 - v2; }
    void step(float x, float& v1, float& v2)
    {
        const float v3 = x - s2;
        v1 = a1 * s1 + a2 * v3;
        v2 = s2 + a2 * s1 + a3 * v3;
        s1 = flush(2 * v1 - s1); s2 = flush(2 * v2 - s2);
    }
    void reset() { s1 = s2 = 0; }
};

struct AllPass
{
    std::vector<float> b; int n = 0, i = 0;
    void assign(int len) { n = len; b.assign((size_t)len, 0.f); i = 0; }
    float run(float x) { const float d = b[(size_t)i], v = x + .6f * d; b[(size_t)i] = flush(v); if (++i >= n) i = 0; return d - .6f * v; }
    void reset() { std::fill(b.begin(), b.end(), 0.f); i = 0; }
};

struct Side                                       // one channel: its memory and the three readers
{
    gc::Twin<float> mem;
    Rng rng;
    // grain
    struct G { int idx = 0, age = 0, len = 1, dir = 1; bool live = false; } g[4];
    int hopLeft = 0, slot = 0;
    float pos = 0;                                // where the stretch is reading, as a delay
    // tapped delay
    int tapT[kTaps], tapS[kTaps];                 // times, and the scrambled table of the bend
    float sign[kTaps], sign2[kTaps];
    AllPass ap[4];
    // tape
    struct Head { float d = kPlain, s = 1; } head, old;
    float xf = 1, dirSign = 1, randS = 1;
    int nextEvent = 0;
    // shared
    float lpLoop = 0, tonLp = 0, wet = 0;

    void prepare(int c)
    {
        mem.assign(kMem, 0.f);
        const int len[4] = {149, 383, 1031, 2311};
        for (int k = 0; k < 4; k++) ap[k].assign(len[k] + (c ? 17 + 6 * k : 0));
        Rng r; r.s = 0x1a92u + 7919u * (uint32_t)c;
        for (int k = 0; k < 8; k++) r.next();
        for (int k = 0; k < kTaps; k++)
        {
            const int j = k % kBase;
            const float u = (j + (k < kBase ? .15f + .7f * r.next() : .15f + .7f * r.next())) / kBase;
            tapT[k] = 96 + int(u * (kShape - 96));
            sign[k] = r.next() < .5f ? -1.f : 1.f;
            tapS[k] = 96 + int(r.next() * (kShape - 96));
            sign2[k] = r.next() < .5f ? -1.f : 1.f;
        }
        tapT[kBase - 1] = kShape;                 // the shape ends exactly at its length
    }
    void clear(int w, int c)
    {
        mem.clear((size_t)w);
        for (auto& a : ap) a.reset();
        for (auto& gr : g) gr.live = false;
        hopLeft = 0; slot = 0; pos = 0; lpLoop = tonLp = wet = 0;
        head = Head(); old = Head(); xf = 1; dirSign = 1; randS = 1; nextEvent = 0;
        rng.s = 0x51f3u + 104729u * (uint32_t)c;
    }
    float read(float d, int w) const              // d ticks behind the write point, linear between words
    {
        const int di = int(d); const float f = d - di;
        const float a = mem[(size_t)((w - di) & kMask)], b = mem[(size_t)((w - di - 1) & kMask)];
        return a + (b - a) * f;
    }
};

class Engine
{
public:
    void prepare(float sampleRate)
    {
        sr = sampleRate > 1000 ? sampleRate : 44100;
        for (int c = 0; c < 2; c++) side[c].prepare(c);
        lateLen = int(sr * .1f) + 8;
        lateBuf.assign((size_t)lateLen, 0.f);
        for (int i = 0; i < 1025; i++) win[i] = .5f - .5f * std::cos(6.2831853f * i / 1024.f);
        smooth = 1 - std::exp(-1.f / (.006f * sr));
        aPow = 1 - std::exp(-1.f / (.35f * sr));
        duckUp = 1 - std::exp(-1.f / (.004f * sr));
        duckDown = 1 - std::exp(-1.f / (.22f * sr));
        dcK = 1 - 6.2831853f * 9.f / sr;
        reset();
    }

    void reset()
    {
        wipe();
        primed = false; govT = 1; fade = 1; master = 1; wiping = false; w = 0;
        for (int c = 0; c < 2; c++) side[c].clear(0, c);
    }
    void snap() { if (primed) wiping = true; }    // a preset was picked: fade, empty the memory, come back

    float clockNow() const { return clk; }

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const int maxTicks = int(n * (kClockHi * 1.6f / sr)) + 8;
        side[0].mem.tend(maxTicks); side[1].mem.tend(maxTicks);
        if (!primed) prime(s);
        for (int i = 0; i < n; i++)
        {
            if ((count++ & 15) == 0) control(s);
            gov.to(govT, govT < gov.v ? smooth * .2f : smooth * .02f);
            const float xl = sane(inL[i]), xr = sane(inR[i]);

            // ---- smoothed hands ----
            const bool gateOff = !s.on && s.bypass != Trail;
            eng.to(gateOff ? 0.f : 1.f, smooth);
            inOn.to(s.on || s.bypass == True ? 1.f : 0.f, smooth);      // True keeps listening, Gate and Trail do not
            vol.to(s.vol * s.level, smooth * .5f);
            float d, m;
            mixLaw(s.mix, d, m);
            dryG.to(d, smooth * .5f);
            wetG.to(m, smooth * .5f);
            st.to(s.stereo, smooth);
            lcMix.to(s.lowcut > 0 ? 1.f : 0.f, smooth * .5f);
            tableG.to(s.table, smooth * .25f); crossG.to(s.cross, smooth * .25f); bitG.to(s.bit, smooth * .25f); leakG.to(s.leak, smooth * .5f);
            chatter.to(chatterT, smooth * .7f);
            master += ((wiping ? 0.f : 1.f) - master) * smooth;
            if (wiping && master < 2e-3f) { wipe(); wiping = false; master = 0; }
            if (gateOff && s.bypass == Gate && eng.v == 0.f) { if (!gated) { wipeMemory(); gated = true; } }
            else gated = false;

            const float peak = std::max(std::fabs(xl), std::fabs(xr));
            env += (peak - env) * (peak > env ? duckUp : duckDown);
            env = flush(env);

            // ---- into the clock ----
            const float mono = .5f * (xl + xr);
            float feedIn[2] = {mono + st * (xl - mono), mono + st * (xr - mono)};
            for (int c = 0; c < 2; c++)
            {
                const float hp = lowCut[c].high(feedIn[c]);
                float v = feedIn[c] + lcMix * (hp - feedIn[c]);
                v = aa[c][1].low(aa[c][0].low(v));
                float* h = inHist[c];
                h[0] = h[1]; h[1] = h[2]; h[2] = h[3]; h[3] = v;
            }
            const float step = inc;
            float ph = phase + step;
            while (ph >= 1)
            {
                ph -= 1;
                const float t = clampf(1.f - ph / step, 0.f, 1.f);
                float in[2] = {hermite(inHist[0], t), hermite(inHist[1], t)}, out[2];
                tick(s, in, out);
                for (int c = 0; c < 2; c++) { float* h = outHist[c]; h[0] = h[1]; h[1] = h[2]; h[2] = h[3]; h[3] = out[c]; }
            }
            phase = ph;

            // ---- back out ----
            float wl = hermite(outHist[0], ph), wr = hermite(outHist[1], ph);
            wl = rec[0][1].low(rec[0][0].low(wl));
            wr = rec[1][1].low(rec[1][0].low(wr));
            wr = wl + st * (wr - wl);
            dcL = flush(wl - dcLx + dcK * dcL); dcLx = wl; wl = dcL;
            dcR = flush(wr - dcRx + dcK * dcR); dcRx = wr; wr = dcR;

            // one side late
            lateBuf[(size_t)lateW] = wr;
            lateD += (s.late * .08f * sr - lateD) * (smooth * .15f);
            if (lateD > .01f)
            {
                float rp = lateW - lateD; if (rp < 0) rp += lateLen;
                const int a = int(rp); const float f = rp - a;
                wr = lateBuf[(size_t)(a % lateLen)] * (1 - f) + lateBuf[(size_t)((a + 1) % lateLen)] * f;
            }
            if (++lateW >= lateLen) lateW = 0;

            const float duck = 1 - s.duck * std::min(1.f, env * 4.f);
            duckG += (duck - duckG) * smooth;
            // the repeats are never louder than what you play; a tail is left alone
            pin += (mono * mono - pin) * aPow; pwet += (.5f * (wl * wl + wr * wr) - pwet) * aPow;
            pin = flush(pin); pwet = flush(pwet);
            const float g = wetG * duckG * master * chatter * gov;
            float pl = outCeiling((xl * dryG + wl * g) * vol);
            float pr = outCeiling((xr * dryG + wr * g) * vol);
            if (eng.v == 0.f)
            {
                pl = xl; pr = xr;
                if (leakG > 0) { pl += wl * leakG * .35f * chatter; pr += wr * leakG * .35f * chatter; }
            }
            else if (eng.v < 1.f) { pl = xl + eng * (pl - xl); pr = xr + eng * (pr - xr); }
            outL[i] = pl; outR[i] = pr;
        }
    }

private:
    static void mixLaw(float x, float& dry, float& wet)      // equal power; both ends exact
    {
        dry = std::min(1.f, 2 - 2 * x); wet = std::min(1.f, 2 * x);
        const float n = 1.f / std::sqrt(dry * dry + wet * wet);
        dry *= n; wet *= n;
    }
    static float outCeiling(float x)
    {
        const float a = std::fabs(x);
        if (a <= .9f) return x;
        const float o = a - .9f, y = .9f + .049f * o / (o + .049f);
        return x < 0 ? -y : y;
    }
    static float sane(float v) { return std::fabs(v) < 16.f ? v : 0.f; }
    struct Glide                                   // two poles: no corner at either end of a move
    {
        float a = 0, v = 0;
        void jump(float t) { a = v = t; }
        float to(float t, float k)
        {
            a += (t - a) * k; v += (a - v) * k;
            if (std::fabs(v - t) < 1e-4f && std::fabs(a - t) < 1e-4f) a = v = t;
            return v;
        }
        operator float() const { return v; }
    };

    void wipeMemory()
    {
        for (int c = 0; c < 2; c++) side[c].clear(w, c);
    }
    void wipe()
    {
        wipeMemory();
        for (int c = 0; c < 2; c++)
        {
            for (int k = 0; k < 2; k++) { aa[c][k].reset(); rec[c][k].reset(); }
            lowCut[c].reset();
            for (int k = 0; k < 4; k++) inHist[c][k] = outHist[c][k] = 0;
        }
        dcL = dcR = dcLx = dcRx = 0;
        std::fill(lateBuf.begin(), lateBuf.end(), 0.f);
    }

    void prime(const Settings& s)
    {
        primed = true; count = 0; phase = 0;
        clkS = std::log2(clampf(s.clock, kClockLo, kClockHi));
        eng.jump(!s.on && s.bypass != Trail ? 0.f : 1.f);
        inOn.jump(s.on || s.bypass == True ? 1.f : 0.f);
        { float d, m; mixLaw(s.mix, d, m); vol.jump(s.vol * s.level); dryG.jump(d); wetG.jump(m); }
        gov.jump(1); pin = pinHold = pwet = 0;
        st.jump(s.stereo); lcMix.jump(s.lowcut > 0 ? 1.f : 0.f); duckG = 1; env = 0;
        lowS = s.lowcut > 0 ? s.lowcut : .5f;
        prog = prevProg = s.prog; fade = 1;
        lateD = s.late * .08f * sr; lateW = 0;
        lfo = lfoA = lfoT = 0; lfoN = 0; slipNow = slipT = 0; slipN = 0; chatter.jump(1); chatterT = 1; chatterN = 0;
        inc = clampf(s.clock, kClockLo, kClockHi) / sr;
        shapeAt = p2At = -1;
        tableG.jump(s.table); crossG.jump(s.cross); bitG.jump(s.bit); leakG.jump(s.leak);
        targets(s);
        loopG.jump(loopT); feedG.jump(feedT); degrade.jump(degradeT); gateIn.jump(gateT);
        frzT = s.hold && s.left == Frozen ? 1.f : 0.f; frz.jump(frzT);
        clk = clampf(s.clock, kClockLo, kClockHi);
        filters();
        shape(s, true);
    }

    void targets(const Settings& s)
    {
        const float L = s.loop;
        if (L <= .75f) { loopT = std::sin(L / .75f * 1.5707963f); gateT = 1; degradeT = 1; }
        else { const float a = (L - .75f) * 4; loopT = 1; gateT = 1 - a; degradeT = 1 - a; }
        float f = s.feed;
        if (s.left == Feed && !s.hold) f *= .5f;              // the trimmed rest level
        feedT = f <= 0 ? 0.f : std::pow(f, 1.2f) * 1.5f * gateT * (1 - .45f * loopT);      // Loop and Feed share the headroom
        if (s.hold && s.left == Endless) { loopT = 1; gateT = 1; degradeT = 1; }
    }

    void filters()
    {
        const float fc = std::min(.42f * clk, .45f * sr);
        const float g = std::tan(3.14159265f * fc / sr);
        for (int c = 0; c < 2; c++)
        {
            aa[c][0].set(g, .5412f); aa[c][1].set(g, 1.3066f);
            rec[c][0].set(g, .5412f); rec[c][1].set(g, 1.3066f);
        }
    }

    // every 16 samples
    void control(const Settings& s)
    {
        const float dt = 16.f / sr;
        // random clock vibrato: its own pace, whatever the clock does
        if (--lfoN <= 0) { lfoN = int((.08f + .22f * crng.next()) / dt); lfoT = crng.next() * 2 - 1; }
        lfoA += (lfoT - lfoA) * std::min(1.f, dt * 22);
        lfo += (lfoA - lfo) * std::min(1.f, dt * 22);
        glide16(modAmt, s.mod);
        if (--slipN <= 0) { slipN = int((.02f + .16f * crng.next()) / dt); slipT = crng.next() < .45f ? crng.next() : 0.f; }
        slipNow += (slipT - slipNow) * std::min(1.f, dt * 120);
        // a gate that leaks chatters
        if (--chatterN <= 0) { chatterN = int((.015f + .09f * crng.next()) / dt); chatterT = crng.next() < .4f ? 1 - s.leak * .9f : 1.f; }
        if (s.leak <= 0) chatterT = 1;

        const float want = std::log2(clampf(s.clock, kClockLo, kClockHi));
        clkS += (want - clkS) * std::min(1.f, dt / .045f);
        float bend = 0;
        if (modAmt > 0) bend = std::pow(modAmt, 1.4f) * (1.6f / 12.f) * lfo;
        clk = std::pow(2.f, clkS + bend);
        if (s.slip > 0) clk *= 1 - s.slip * .6f * slipNow;
        clk = clampf(clk, 4000.f, kClockHi * 1.2f);
        inc = clk / sr;
        filters();
        if (s.lowcut > 0) glide16(lowS, s.lowcut);          // switched off it keeps its corner while it fades out
        const float g = std::tan(3.14159265f * clampf(lowHz(lowS), 20.f, .4f * sr) / sr);
        lowCut[0].set(g, .707f); lowCut[1].set(g, .707f);

        targets(s);
        if (pin > 1e-8f && pin > .08f * pinHold) govT = std::min(1.f, std::sqrt(.75f * pinHold / std::max(pwet, 1e-9f)));
        pinHold = std::max(pin, pinHold * std::exp(-dt / 4.f));
        frzT = s.hold && s.left == Frozen ? 1.f : 0.f;
        tickK = 1 - std::exp(-1.f / (.006f * clk));
        glide16(toneT, (s.tone - .5f) * 2);
        glide16(p1S, s.p1); glide16(p2S, s.p2);
        if (s.prog != prog && fade >= 1) { prevProg = prog; prog = s.prog; fade = 0; }
        shape(s, false);
    }
    void glide16(float& v, float target) { v += (target - v) * std::min(1.f, 16.f / (.02f * sr)); if (std::fabs(v - target) < 1e-4f) v = target; }
    static float lowHz(float v) { return 20.f * std::pow(40.f, v); }

    // the tap gains: SHAPE fades out .. flat .. fades in, VERB left doubles the density, right smears
    void shape(const Settings& s, bool now)
    {
        if (now) { p1S = s.p1; p2S = s.p2; toneT = (s.tone - .5f) * 2; modAmt = s.mod; }
        const float p = p1S, v = p2S;
        const bool changed = std::fabs(p - shapeAt) > 5e-4f || std::fabs(v - p2At) > 5e-4f;
        if (!changed && !now) return;
        shapeAt = p; p2At = v;
        const float dense = clampf((.5f - v) * 2.1f, 0.f, 1.f);
        smear = clampf((v - .5f) * 2.1f, 0.f, 1.f);
        const float a = std::min(1.f, std::fabs(p - .5f) * 2.1f);
        for (int c = 0; c < 2; c++)
        {
            float e[kTaps], e2[kTaps], sum = 0, sum2 = 0;
            for (int k = 0; k < kTaps; k++)
            {
                const float w8 = k < kBase ? 1.f : dense;
                const float u = float(side[c].tapT[k]) / kShape, u2 = float(side[c].tapS[k]) / kShape;
                const float x = p < .5f ? u : 1 - u, x2 = p < .5f ? u2 : 1 - u2;
                e[k] = w8 * (1 - a + a * std::exp(-4.5f * x));
                e2[k] = w8 * (1 - a + a * std::exp(-4.5f * x2));
                sum += e[k] * e[k]; sum2 += e2[k] * e2[k];
            }
            const float n1 = 1.f / std::sqrt(sum + 1e-9f), n2 = 1.f / std::sqrt(sum2 + 1e-9f);
            for (int k = 0; k < kTaps; k++)
            {
                gainT[c][k] = e[k] * n1 * side[c].sign[k];
                gainS[c][k] = e2[k] * n2 * side[c].sign2[k];
                if (now) { gain[c][k] = gainT[c][k]; gainB[c][k] = gainS[c][k]; }
            }
        }
        ramp = 1;
    }

    // ---- the three readers -----------------------------------------------------------------------------------------
    void startGrain(Side& sd, int c, const Settings& s)
    {
        Side::G& g = sd.g[sd.slot];
        sd.slot = (sd.slot + 1) & 3;
        const float len = kGrain * (c ? 1 + .09f * st : 1.f);
        sd.hopLeft = int(len * .25f);
        g.len = int(len); g.age = 0; g.live = true;
        const float lo = 64, range = kMem - 2 * len - 256;
        const float m = p2S, move = p1S;
        float r = clampf(1.08f * (1 - std::fabs(m - .5f) * 2), 0.f, 1.f);
        const bool stretch = m <= .5f;
        float speed = stretch ? move * 2 - 1 : 0.f;
        float base = stretch ? sd.pos : (1 - move) * range;
        float d = base + r * sd.rng.next() * range + sd.rng.next() * 900.f;
        if (s.table > 0) d += s.table * sd.rng.next() * range * .5f;
        d = std::fmod(d, range); if (d < 0) d += range;
        g.dir = stretch && speed < -.02f && r < .99f ? -1 : 1;
        g.idx = (w - int(lo + d)) & kMask;
    }
    float grain(Side& sd, int c, const Settings& s)
    {
        const float m = p2S;
        if (m <= .5f)
        {
            float speed = p1S * 2 - 1;
            if (std::fabs(speed) < .03f) speed = 0;                // noon: the read point stands still
            if (speed > .97f) speed = 1; if (speed < -.97f) speed = -1;
            if (c) speed *= 1 - .03f * st;
            const float range = kMem - 2 * kGrain - 512;
            sd.pos += 1 - speed;
            if (sd.pos >= range) sd.pos -= range;
            if (sd.pos < 0) sd.pos += range;
        }
        if (--sd.hopLeft <= 0) startGrain(sd, c, s);
        float out = 0;
        for (auto& g : sd.g)
        {
            if (!g.live) continue;
            const float wp = 1024.f * g.age / g.len;
            const int wi = std::min(1023, int(wp));
            const float wv = win[wi] + (win[wi + 1] - win[wi]) * (wp - wi);
            out += wv * sd.mem[(size_t)g.idx];
            g.idx = (g.idx + g.dir) & kMask;
            if (++g.age >= g.len) g.live = false;
        }
        return out * .62f;
    }
    float tapped(Side& sd, int c)
    {
        float a = 0, b = 0;
        for (int k = 0; k < kTaps; k++) a += gain[c][k] * sd.mem[(size_t)((w - sd.tapT[k]) & kMask)];
        if (tableG > 0)
        {
            for (int k = 0; k < kTaps; k++) b += gainB[c][k] * sd.mem[(size_t)((w - sd.tapS[k]) & kMask)];
            a += tableG * (b - a);
        }
        return a;
    }
    float tape(Side& sd, int c, const Settings& s)
    {
        static const float kSpeed[6] = {-2, -1, -.5f, .5f, 1, 2};
        const int oct = std::min(5, std::max(0, int(p1S * 6)));
        const float m = p2S, amt = clampf((std::fabs(m - .5f) - .03f) / .47f, 0.f, 1.f);
        float skip = -1;
        if (amt <= 0 && s.table <= 0) { sd.dirSign = 1; sd.randS = kSpeed[oct]; sd.nextEvent = 0; }
        else if (--sd.nextEvent <= 0)
        {
            const float rate = std::max(amt, s.table);
            sd.nextEvent = int(kMem / (1 + rate * 9) * (.35f + 1.1f * sd.rng.next()));
            if (amt <= 0) sd.randS = kSpeed[oct];
            else if (m < .5f) { sd.dirSign = sd.rng.next() < .5f ? -1.f : 1.f; sd.randS = kSpeed[oct] * sd.dirSign; }
            else
            {
                sd.randS = kSpeed[int(sd.rng.next() * 5.999f)];
                if (sd.rng.next() < amt * .6f) skip = sd.rng.next();
            }
            if (s.table > 0 && sd.rng.next() < s.table) skip = sd.rng.next();
        }
        if (amt <= 0) sd.randS = kSpeed[oct];
        else if (m < .5f) sd.randS = kSpeed[oct] * sd.dirSign;
        float want = sd.randS;
        if (c) want *= 1 + .004f * st;

        auto margin = [](float v) { return 2 * kTapeFade * std::max(1.f, std::fabs(1 - v)) + 8; };      // room for this fade AND the next
        if (sd.xf >= 1)
        {
            const float mg = margin(sd.head.s), lo = sd.head.s > 1 ? mg : 2.f, hi = sd.head.s < 1 ? kMem - mg : kMem - 2.f;
            const bool end = sd.head.d < lo || sd.head.d > hi;
            const bool turned = std::fabs(want - sd.head.s) > .02f;
            if (end || turned || skip >= 0)
            {
                sd.old = sd.head; sd.xf = 0; sd.head.s = want;
                const float nm = margin(want);
                if (std::fabs(want - 1) < .02f) sd.head.d = kMem - nm;                            // the plain delay: the whole memory
                else if (skip >= 0) sd.head.d = nm + skip * (kMem - 2 * nm);
                else if (end) sd.head.d = want > 1 ? kMem - nm : nm;
                else sd.head.d = clampf(sd.head.d, nm, kMem - nm);
            }
        }
        float out = sd.read(clampf(sd.head.d, 1.f, kMem - 2.f), w);
        sd.head.d += 1 - sd.head.s;
        if (sd.xf < 1)
        {
            const float o = sd.read(clampf(sd.old.d, 1.f, kMem - 2.f), w);
            sd.old.d += 1 - sd.old.s;
            const float a = sd.xf * sd.xf * (3 - 2 * sd.xf);
            out = o + a * (out - o);
            sd.xf += 1.f / kTapeFade;
        }
        return out;
    }

    float render(int p, Side& sd, int c, const Settings& s, float taps)
    {
        if (p == Grain) return grain(sd, c, s);
        if (p == Tape) return tape(sd, c, s);
        return taps;
    }

    // ---- one clock tick --------------------------------------------------------------------------------------------
    void tick(const Settings& s, const float* in, float* out)
    {
        loopG.to(loopT, tickK); feedG.to(feedT, tickK); degrade.to(degradeT, tickK); gateIn.to(gateT, tickK); frz.to(frzT, tickK);
        if (ramp > 0)                              // new tap gains arrive over about 10 ms
        {
            const float k = 1.f / 200.f;
            for (int c = 0; c < 2; c++)
                for (int t = 0; t < kTaps; t++) { gain[c][t] += (gainT[c][t] - gain[c][t]) * k * 2; gainB[c][t] += (gainS[c][t] - gainB[c][t]) * k * 2; }
            ramp -= k * .2f;
        }
        const bool wide = st > 0;
        for (int c = 0; c < 2; c++)
        {
            Side& sd = side[c];
            float y = 0;
            if (c == 0 || wide)
            {
                float taps = tapped(sd, c), sm = taps;
                for (auto& a : sd.ap) sm = a.run(sm);
                taps += smear * (sm - taps);
                y = render(prog, sd, c, s, taps);
                if (fade < 1) y = render(prevProg, sd, c, s, taps) * (1 - fade) + y * fade;
                if (crossG > 0)                    // write and read crossed: the memory heard backwards
                {
                    const int d = (2 * w) & kMask;
                    const float nr = std::min(1.f, std::min(d, kMem - d) / 600.f);
                    y += crossG * (sd.mem[(size_t)((-w) & kMask)] * nr - y * .6f);
                }
                // tone: tilt round one corner, flat at noon
                sd.tonLp = flush(sd.tonLp + .16f * (y - sd.tonLp));
                const float hiPart = y - sd.tonLp;
                y += toneT * .8f * (hiPart - sd.tonLp);
                sd.wet = y;
            }
            else y = side[0].wet, sd.wet = y;
            out[c] = ceilingSoft(y);

            // ---- what goes back into the memory ----
            const int L = prog == Tdl ? kShape : kMem;
            float old = sd.mem[(size_t)((w - L) & kMask)];
            if (fade < 1) { const int L0 = prevProg == Tdl ? kShape : kMem; old = sd.mem[(size_t)((w - L0) & kMask)] * (1 - fade) + old * fade; }
            sd.lpLoop = flush(sd.lpLoop + .82f * (old - sd.lpLoop));
            const float back = old + degrade * (sd.lpLoop - old);
            float x = in[c] * inOn * gateIn;
            float v = x + loopG * back + feedG * std::max(-1.5f, std::min(1.5f, sd.wet));
            v = ceilingSoft(v);
            v += frz * (old - v);                  // frozen: exactly what was there
            if (leakG > 0 && frz > 0) v += frz * leakG * .25f * in[c] * chatter;
            if (bitG > 0)                          // one bit of the memory stuck high
            {
                const int bit = s.line == 0 ? 1 << 6 : s.line == 1 ? 1 << 9 : 1 << 11;
                const int q = int(clampf(v, -.999f, .999f) * 32767.f) | bit;
                v += bitG * (q * (1.f / 32767.f) - v);
            }
            sd.mem[(size_t)w] = flush(v);
        }
        w = (w + 1) & kMask;
        if (fade < 1) fade = std::min(1.f, fade + 1.f / (.025f * clk));
    }

    float sr = 44100, smooth = .004f, duckUp = .01f, duckDown = .0001f, dcK = .999f;
    Side side[2];
    int w = 0;
    bool primed = false, wiping = false, gated = false;
    uint32_t count = 0;
    Rng crng;
    float clk = 25000, clkS = 14.6f, inc = .5f, phase = 0;
    float inHist[2][4]{}, outHist[2][4]{};
    Svf aa[2][2], rec[2][2], lowCut[2];
    Glide eng, inOn, vol, dryG, wetG, st, lcMix, loopG, feedG, degrade, gateIn, frz, leakG, tableG, crossG, bitG, chatter;
    Glide gov;
    float aPow = 0, pin = 0, pinHold = 0, pwet = 0, govT = 1;
    float master = 1, duckG = 1, env = 0, lowS = .5f, tickK = .005f;
    float loopT = 0, feedT = 0, degradeT = 1, gateT = 1, frzT = 0;
    float toneT = 0, p1S = .5f, p2S = .5f, modAmt = 0;
    float lfo = 0, lfoA = 0, lfoT = 0, slipNow = 0, slipT = 0, chatterT = 1;
    int lfoN = 0, slipN = 0, chatterN = 0;
    float shapeAt = -1, p2At = -1, smear = 0, ramp = 0;
    float gain[2][kTaps]{}, gainT[2][kTaps]{}, gainB[2][kTaps]{}, gainS[2][kTaps]{};
    int prog = Tdl, prevProg = Tdl;
    float fade = 1;
    float dcL = 0, dcR = 0, dcLx = 0, dcRx = 0;
    std::vector<float> lateBuf;
    int lateLen = 8, lateW = 0;
    float lateD = 0;
    float win[1025]{};
};

}  // namespace lz

// Lagz tests (the plugin class itself, so parameters, clock and bypass are real): python tools/run_tests.py
#include "../src/Lagz.cpp"
#include <chrono>
#include <cstdio>
#include <functional>
using V = std::vector<float>;
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
struct Out { V l, r; };
struct Rig
{
    Lagz g; double bpm = 0; float sr; int block = 128;
    Rig(float rate = 44100) : sr(rate) { g.prepare(rate, 512); }
    void set(int i, float v) { g.set(i, v); }
    void plain() { set(pMod, 0); set(pMix, 100); set(pLoop, 0); set(pFeed, 0); set(pTone, 50); set(pClock, 50); }
    std::string text(int i) { std::string s; if (!g.formatValue(i, g.get(i), s)) s = "?"; return s; }
    Out run(const V& l, const V& r, std::function<void(size_t)> mv = nullptr)
    {
        Out o; o.l = l; o.r = r;
        for (size_t at = 0; at < l.size(); at += size_t(block))
        {
            const int n = int(std::min(l.size() - at, size_t(block)));
            if (mv) mv(at);
            const float* in[] = {o.l.data() + at, o.r.data() + at}; float* out[] = {o.l.data() + at, o.r.data() + at};
            mpc::ProcessContext c; c.inputs = in; c.outputs = out; c.numInputs = c.numOutputs = 2; c.numFrames = n; c.sampleRate = sr;
            if (bpm > 0) { c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = bpm; }
            g.process(c);
        }
        return o;
    }
    Out run(const V& x, std::function<void(size_t)> mv = nullptr) { return run(x, x, mv); }
};
static float rms(const V& x, float a, float b, float sr = 44100) { const size_t i0 = size_t(a * sr), i1 = std::min(x.size(), size_t(b * sr)); double s = 0; for (size_t i = i0; i < i1; i++) s += double(x[i]) * x[i]; return float(std::sqrt(s / double(i1 - i0))); }
static float db(float x) { return 20 * std::log10(std::max(x, 1e-12f)); }
static float peak(const V& x) { float m = 0; for (float v : x) m = std::max(m, std::fabs(v)); return m; }
static V sine(float f, float a, float total, float upTo = 1e9f, float sr = 44100) { V x(size_t(total * sr), 0.f); for (size_t i = 0; i < x.size(); i++) { const float t = i / sr; if (t < upTo) x[i] = a * float(std::sin(6.283185307 * f * double(i) / sr)) * std::min(1.f, std::min(t / .01f, (upTo - t) / .01f)); } return x; }
static V noise(float a, float total, float upTo, float sr = 44100) { V x(size_t(total * sr), 0.f); lz::Rng r; r.s = 99; for (size_t i = 0; i < size_t(upTo * sr) && i < x.size(); i++) x[i] = a * (r.next() * 2 - 1); return x; }
static V burst(float total, float sr = 44100) { V x(size_t(total * sr), 0.f); for (int i = 0; i < 300; i++) x[200 + i] = .4f * std::sin(6.2831853f * 1000 * i / sr) * std::sin(3.14159f * i / 300); return x; }
static float amp(const V& x, double f, float a, float b) { double c = 0, s = 0; const size_t i0 = size_t(a * 44100), i1 = size_t(b * 44100); for (size_t i = i0; i < i1; i++) { const double p = 6.283185307179586 * f * double(i) / 44100, w = .5 - .5 * std::cos(6.283185307179586 * double(i - i0) / double(i1 - i0)); c += x[i] * w * std::cos(p); s += x[i] * w * std::sin(p); } return float(4 * std::sqrt(c * c + s * s) / double(i1 - i0)); }
static double freqNear(const V& x, double f, float a, float b) { double best = f; float m = 0; for (double g = f * .96; g <= f * 1.04; g += f * .001) { const float v = amp(x, g, a, b); if (v > m) { m = v; best = g; } } return best; }

// lone steps: a second difference far above the median of the 440 samples round it
static float clicks(const V& x, size_t from, size_t to)
{
    V d(x.size(), 0.f);
    for (size_t i = 2; i < x.size(); i++) d[i] = std::fabs(x[i] - 2 * x[i - 1] + x[i - 2]);
    float worst = 0;
    for (size_t at = from; at + 110 < to; at += 110)
    {
        float m = 0; size_t k = at; for (size_t i = at; i < at + 110; i++) if (d[i] > m) { m = d[i]; k = i; }
        if (m < .0006f) continue;
        V w(d.begin() + std::ptrdiff_t(k - 220), d.begin() + std::ptrdiff_t(std::min(d.size(), k + 220)));
        std::nth_element(w.begin(), w.begin() + w.size() / 2, w.end());
        worst = std::max(worst, m / std::max(w[w.size() / 2], 1e-5f));
    }
    return worst;
}

int main()
{
    const float sr = 44100;
    std::printf("bypass and dry\n");
    { const V x = noise(.5f, 1, 1), y = sine(331, .5f, 1);
      for (int mode : {0, 1}) { Rig q; q.set(pOn, 0); q.set(pBypass, float(mode)); Out o = q.run(x, y); float m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max({m, std::fabs(o.l[i] - x[i]), std::fabs(o.r[i] - y[i])}); check(m == 0, mode ? "Gate, off: the input bit for bit" : "True, off: the input bit for bit"); }
      { Rig q; q.set(pMix, 0); Out o = q.run(x, y); float m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max({m, std::fabs(o.l[i] - x[i]), std::fabs(o.r[i] - y[i])}); check(m < 1e-6f, "Mix 0, Volume noon: the input"); }
      { Rig a, b; for (Rig* q : {&a, &b}) q->set(pLoop, 60); for (int i = bSlip; i <= bLine; i++) b.set(i, i == bLine ? 2 : 100); Out p = a.run(x), r = b.run(x); float m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max(m, std::fabs(p.l[i] - r.l[i])); check(m == 0, "Bend off: every bend at full changes nothing"); } }

    std::printf("memory time by clock (TDL, the last tap: shape all the way to swell)\n");
    for (int c : {0, 25, 50, 75, 100})
    { Rig q; q.plain(); q.set(pP1, 100); q.set(pP2, 50); q.set(pClock, float(c)); const float hz = knobClock(float(c)), want = lz::kShape / hz;
      Out o = q.run(burst(3.2f)); size_t k = 2000; for (size_t i = 2000; i < o.l.size(); i++) if (std::fabs(o.l[i]) > std::fabs(o.l[k])) k = i; const float got = (k - 350) / sr;
      std::printf("  Clock %3d  %.1f kHz: %.0f ms (want %.0f)\n", c, hz / 1000, got * 1000, want * 1000); check(std::fabs(got - want) < .006f, "within 6 ms"); }

    std::printf("pitch of what is stored: 600 Hz frozen at 25 kHz, then the clock moved\n");
    for (int c : {0, 25, 75, 100})
    { Rig q; q.plain(); q.set(pProg, lz::Tape); q.set(pP1, 75); q.set(pP2, 50); Out o = q.run(sine(600, .25f, 4, 2.f), [&](size_t at) { if (at >= size_t(2.1f * sr)) { q.set(pHold, 1); q.set(pClock, float(c)); } });
      const double want = 600 * std::pow(4., (c - 50) * .01), got = freqNear(o.l, want, 2.5f, 4.f); std::printf("  Clock %3d: %.1f Hz (want %.1f)\n", c, got, want); check(std::fabs(1200 * std::log2(got / want)) < 20, "within 20 cents"); }

    std::printf("tape steps, a steady 600 Hz\n");
    { const double ratio[6] = {2, 1, .5, .5, 1, 2};
      for (int k = 0; k < 6; k++) { Rig q; q.plain(); q.set(pProg, lz::Tape); q.set(pP1, (k + .5f) * 100 / 6); q.set(pP2, 50); Out o = q.run(sine(600, .25f, 4)); const double got = freqNear(o.l, 600 * ratio[k], 2.5f, 3.8f);
        std::printf("  %-8s %.1f Hz, %.1f dB\n", kTapeName[k], got, db(rms(o.l, 2.5f, 3.8f) / (.25f / 1.414f))); check(std::fabs(got / (600 * ratio[k]) - 1) < .02 && rms(o.l, 2.5f, 3.8f) > .06f, "pitch within 2 % and audible"); } }

    std::printf("grain: stretch speeds and level\n");
    for (float p2 : {0.f, 50.f, 90.f}) for (float p1 : {0.f, 50.f, 100.f})
    { Rig q; q.plain(); q.set(pProg, lz::Grain); q.set(pP1, p1); q.set(pP2, p2); Out o = q.run(sine(600, .25f, 5)); std::printf("  Move %3.0f Mode %3.0f: %.1f dB, peak %.2f\n", p1, p2, db(rms(o.l, 3, 5) / (.25f / 1.414f)), peak(o.l)); check(rms(o.l, 3, 5) > .04f, "audible"); }

    std::printf("tap shapes: level in the first, middle, last third of the length\n");
    { float e[3][3]; int j = 0;
      for (int p1 : {0, 50, 100}) { Rig q; q.plain(); q.set(pP1, float(p1)); q.set(pP2, 50); Out o = q.run(burst(1.6f)); const float L = lz::kShape / knobClock(50); for (int t = 0; t < 3; t++) e[j][t] = db(rms(o.l, t * L / 3 + .006f, (t + 1) * L / 3 + .015f)); std::printf("  Shape %3d: %.1f %.1f %.1f dB\n", p1, e[j][0], e[j][1], e[j][2]); j++; }
      check(e[0][0] > e[0][2] + 12, "fading out at 0"); check(std::fabs(e[1][0] - e[1][2]) < 4, "flat at noon"); check(e[2][2] > e[2][0] + 12, "fading in at 100"); }

    std::printf("frozen for 60 s\n");
    for (int p = 0; p < 3; p++)
    { Rig q; q.plain(); q.set(pProg, float(p)); q.set(pP1, p == lz::Tape ? 75.f : 50.f); q.set(pP2, p == lz::Grain ? 10.f : 50.f); if (p == lz::Grain) q.set(pP1, 80);
      Out o = q.run(noise(.25f, 66, 3), [&](size_t at) { if (at >= size_t(2.9f * sr)) q.set(pHold, 1); });
      const float a = db(rms(o.l, 5, 15)), b = db(rms(o.l, 55, 65)); std::printf("  %s: %.2f dB at 10 s, %.2f dB at 60 s\n", p == 0 ? "Grain" : p == 1 ? "TDL" : "Tape", a, b); check(a > -45 && std::fabs(a - b) < 1, "within 1 dB"); }

    std::printf("loop forever (75) and closed (100), 40 s\n");
    for (int L : {75, 100}) { Rig q; q.plain(); q.set(pP1, 50); q.set(pP2, 50); Out o = q.run(noise(.25f, 40, 2.5f), [&](size_t at) { q.set(pLoop, L == 100 && at < size_t(2 * 44100) ? 0.f : float(L)); }); const float a = db(rms(o.l, 3, 8)), b = db(rms(o.l, 33, 38)); std::printf("  Loop %d: %.1f -> %.1f dB\n", L, a, b); check(L == 100 ? std::fabs(a - b) < 1 : b > a - 14 && b < a + 3, L == 100 ? "closed: holds within 1 dB" : "forever: still there, slowly worn"); }

    std::printf("runaway: Feed and Loop at the top, everything loud\n");
    for (int p = 0; p < 3; p++) for (int c : {0, 100})
    { Rig q; q.plain(); q.set(pProg, float(p)); q.set(pClock, float(c)); q.set(pFeed, 100); q.set(pLoop, 74); q.set(pP1, p == lz::Tape ? 92.f : 70.f); q.set(pTone, 100); q.set(pStereo, 100);
      Out o = q.run(noise(.9f, 20, 4)); const float m = std::max(peak(o.l), peak(o.r)); std::printf("  prog %d Clock %d: peak %.2f, %.1f dB after 16 s\n", p, c, m, db(rms(o.l, 16, 20))); check(std::isfinite(m) && m < 1.41f, "bounded"); }

    std::printf("Gate and Trail\n");
    { for (int mode : {lz::Gate, lz::Trail, lz::True}) { Rig q; q.plain(); q.set(pBypass, float(mode)); q.set(pLoop, 75); q.set(pP1, 50); Out o = q.run(noise(.25f, 6, 2), [&](size_t at) { q.set(pOn, at >= size_t(2.5f * sr) && at < size_t(4.f * sr) ? 0.f : 1.f); });
        const float off = rms(o.l, 3, 3.9f), back = rms(o.l, 4.5f, 5.9f); std::printf("  %s: while off %.1f dB, back on %.1f dB\n", mode == 1 ? "Gate" : mode == 2 ? "Trail" : "True", db(off), db(back));
        if (mode == lz::Gate) check(off == 0 && back < 1e-4f, "Gate: silent, and the memory is empty afterwards");
        if (mode == lz::Trail) check(off > .02f && back > .02f, "Trail: the loop rings on");
        if (mode == lz::True) check(off == 0 && back > .02f, "True: silent, and the memory is kept"); } }

    std::printf("Lock\n");
    { Rig q; q.plain(); q.set(pLock, Sync); q.bpm = 120; q.run(V(4410, 0.f));
      for (int p : {lz::Tdl, lz::Tape}) { q.set(pProg, float(p)); q.set(pClock, 40); std::string t = q.text(pClock); int i = 0; while (i < kDivs && t != kDivName[i]) i++; check(i < kDivs, "Sync: the screen names a note value");
        q.set(pP1, p == lz::Tdl ? 100.f : 75.f); q.set(pP2, 50); Out w = q.run(V(size_t(3 * sr), 0.f)); Out o = q.run(burst(3.2f)); size_t k = 2000; for (size_t j = 2000; j < o.l.size(); j++) if (std::fabs(o.l[j]) > std::fabs(o.l[k])) k = j;
        const float got = (k - 350) / sr, want = i < kDivs ? kDiv[i] * .5f : 0; std::printf("  %s at 120 BPM: %s = %.0f ms, heard %.0f ms\n", p == lz::Tdl ? "TDL" : "Tape", t.c_str(), want * 1000, got * 1000); check(std::fabs(got - want) < .008f, "within 8 ms"); }
      q.set(pLock, Note); q.set(pClock, 50); check(q.text(pClock) == "25.0 kHz", "Note: an octave above the bottom is 25 kHz"); }

    std::printf("blocks and sample rates\n");
    { const V x = noise(.3f, 3, 2); V first;
      for (int b : {512, 33}) { Rig q; q.block = b; q.set(pLoop, 70); q.set(pStereo, 60); Out o = q.run(x); if (first.empty()) first = o.l; else { float m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max(m, std::fabs(o.l[i] - first[i])); check(m < 1e-6f, "block size does not change the sound"); } }
      bool fine = true; lz::Rng r; r.s = 5;
      for (float rate : {22050.f, 44100.f, 48000.f, 96000.f}) { Rig q(rate); q.block = 256; V a(size_t(rate * 6)); for (auto& v : a) v = (r.next() * 2 - 1) * (r.next() < .001f ? 9.f : .6f); a[1000] = NAN; a[2000] = INFINITY;
        Out o = q.run(a, [&](size_t at) { if ((at / 256) % 9 == 0) for (int i = 1; i < kCount; i++) if (r.next() < .3f) q.set(i, (i >= pProg && i <= pLock) || i == bLine ? float(int(r.next() * 3)) : i == pHold || i == pOn || i == bBend ? float(int(r.next() * 2)) : float(int(r.next() * 101))); q.bpm = r.next() < .5f ? 90 : 0; });
        for (size_t i = 3000; i < o.l.size(); i++) fine = fine && std::isfinite(o.l[i]) && std::isfinite(o.r[i]) && std::fabs(o.l[i]) < 16; }
      check(fine, "anything at all: always finite"); }

    std::printf("clicks: every parameter stepped each 11000 samples on a quiet 220 Hz sine\n");
    { const V x = sine(220, .1f, 3.f);
      const char* names[] = {"Level","Mod","Clock","Volume","P1","P2","Mix","Loop","Feed","Tone","Prog","Left","Bypass Mode","Hold","Engage","Lock","Stereo","Duck","Low Cut","Slip","Bit","Cross","Table","Late","Leak","Line","Bend"};
      const int bendsOnPurpose[] = {bSlip, bBit, bCross, bLine};
      float worst = 0; std::string bad;
      for (int sounding = 0; sounding < 2; sounding++) for (int p = 0; p < 3; p++)
      {
          auto setup = [&](Rig& q) { q.plain(); q.bpm = 100; q.set(pProg, float(p)); q.set(pMix, sounding ? 60.f : 0.f); q.set(pLoop, sounding ? 40.f : 0.f); q.set(pFeed, sounding ? 20.f : 0.f); q.set(pP1, p == lz::Tape ? 75.f : p == lz::Tdl ? 50.f : 65.f); q.set(pP2, p == lz::Grain ? 20.f : 50.f); q.set(bBend, 1); };
          Rig still; setup(still); Out s = still.run(x); const float base = clicks(s.l, size_t(.9f * sr), x.size() - 500);
          for (int i = 0; i < kCount; i++)
          {
              Rig q; setup(q); const float was = q.g.get(i);
              const bool sw = i == pHold || i == pOn || i == bBend;
              const bool choice = (i >= pProg && i <= pBypass) || i == pLock || i == bLine;
              const float other = sw ? 1 - was : choice ? std::fmod(was + 1, 3.f) : i == pLevel ? -6.f : was > 50 ? 5.f : 95.f;
              Out o = q.run(x, [&](size_t at) { q.set(i, (at / 11000) & 1 ? other : was); });
              const float c = clicks(o.l, size_t(.9f * sr), x.size() - 500);
              bool purpose = false; for (int b : bendsOnPurpose) purpose = purpose || b == i;
              const float limit = std::max(6.f, base * 1.5f);
              if (!purpose) worst = std::max(worst, c / limit);
              if (c > limit && !purpose) { size_t k = 0; float m = 0; for (size_t j = size_t(.9f * sr); j + 500 < o.l.size(); j++) { const float dd = std::fabs(o.l[j] - 2 * o.l[j - 1] + o.l[j - 2]); if (dd > m) { m = dd; k = j; } } std::printf("      %s prog %d: biggest %.4f at %.4f s (%zu into the step)\n", names[i], p, m, k / sr, k % 11000); }
              if (c > limit) { char t[100]; std::snprintf(t, sizeof t, "  %s%s/prog %d/%s x%.1f (still x%.1f)\n", purpose ? "(bend) " : "", names[i], p, sounding ? "sounding" : "idle", c, base); bad += t; }
          }
      }
      std::printf("%s  worst against its limit: %.2f\n", bad.c_str(), worst); check(worst <= 1, "no lone steps (bends that are glitches by nature listed, not judged)"); }

    std::printf("clock swept by hand, bottom to top and back in 4 s\n");
    for (int p = 0; p < 3; p++) { Rig q; q.plain(); q.set(pProg, float(p)); q.set(pMix, 60); q.set(pP1, p == lz::Tape ? 75.f : 50.f); q.set(pP2, p == lz::Grain ? 20.f : 50.f);
      Out o = q.run(sine(220, .1f, 5), [&](size_t at) { const float t = std::max(0.f, at / sr - .5f); q.set(pClock, std::floor(100 * std::fabs(std::fmod(t / 2 + .5f, 2.f) - 1))); }); const float c = clicks(o.l, size_t(.9f * sr), o.l.size() - 500); std::printf("  prog %d: x%.1f\n", p, c); check(c <= 6, "no zipper"); }

    std::printf("speed (this computer, one core, best of 3)\n");
    { const V x = noise(.3f, 20, 20);
      for (int p = 0; p < 3; p++) for (int heavy = 0; heavy < 2; heavy++) { float best = 1e9f; for (int k = 0; k < 3; k++) { Rig q; q.set(pProg, float(p)); q.set(pClock, heavy ? 100.f : 50.f); if (heavy) { q.set(pStereo, 100); q.set(pP2, 10); q.set(pLowCut, 40); q.set(bBend, 1); q.set(bTable, 100); q.set(bCross, 50); q.set(bLate, 50); }
            const auto t = std::chrono::steady_clock::now(); q.run(x); best = std::min(best, float(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() / 20 * 100)); }
          std::printf("  prog %d %s: %.2f %%\n", p, heavy ? "50 kHz, stereo, everything" : "defaults", best); check(best < 4, "under 4 %"); } }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}

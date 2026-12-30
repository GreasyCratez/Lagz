// Renders listening demos (own synthesised beat and chords) through some programs: build/demos/*.wav
#include "../src/Lagz.cpp"
#include <cstdio>
#include <string>
static void wav(const std::string& p, const std::vector<float>& l, const std::vector<float>& r)
{
    FILE* f = std::fopen(p.c_str(), "wb"); if (!f) return;
    const uint32_t n = uint32_t(l.size()), d = n * 4, v[11] = {0x46464952, 36 + d, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 176400, 0x00100004, 0x61746164, d};
    std::fwrite(v, 4, 11, f);
    for (uint32_t i = 0; i < n; i++) { int16_t s[2] = {int16_t(std::max(-1.f, std::min(1.f, l[i])) * 32767), int16_t(std::max(-1.f, std::min(1.f, r[i])) * 32767)}; std::fwrite(s, 2, 2, f); }
    std::fclose(f);
}
int main(int, char** a)
{
    const float sr = 44100, bpm = 88, q = 60 / bpm * sr;
    const size_t N = size_t(q * 16 + 4 * sr);
    std::vector<float> beat(N), keys(N);
    uint32_t rng = 5; auto noise = [&] { rng = rng * 1664525u + 1013904223u; return float(int32_t(rng)) / 2147483648.f; };
    auto add = [&](std::vector<float>& o, float at, float len, auto fn) { const size_t s = size_t(at * q); for (size_t i = 0; i < size_t(len * sr) && s + i < N; i++) o[s + i] += fn(float(i) / sr); };
    for (int bar = 0; bar < 4; bar++)
    {
        for (float k : {0.f, 1.75f, 2.5f}) { float ph = 0; add(beat, bar * 4 + k, .3f, [&](float t) { ph += (48 + 110 * std::exp(-t * 32)) / sr; return .55f * std::sin(6.2832f * ph) * std::exp(-t * 11); }); }
        for (float k : {1.f, 3.f}) add(beat, bar * 4 + k, .22f, [&](float t) { return .26f * noise() * std::exp(-t * 22) + .25f * std::sin(6.2832f * 190 * t) * std::exp(-t * 28); });
        for (int h = 0; h < 8; h++) { float z = 0; add(beat, bar * 4 + h * .5f + (h & 1 ? .06f : 0), .05f, [&](float t) { const float n = noise(), y = n - z; z = n; return .07f * y * std::exp(-t * 90); }); }
        static const float ch[4][4] = {{220, 261.63f, 329.63f, 392}, {174.61f, 220, 261.63f, 329.63f}, {146.83f, 220, 261.63f, 349.23f}, {164.81f, 207.65f, 293.66f, 392}};
        for (float at : {0.f, 1.5f}) for (int v = 0; v < 4; v++) { const float f = ch[bar][v]; add(keys, bar * 4 + at + v * .02f, 1.4f, [&](float t) { return .10f * std::sin(6.2832f * f * t + 1.6f * std::exp(-t * 5) * std::sin(6.2832f * f * t)) * std::min(1.f, t * 300) * std::exp(-t * 2.6f); }); }
    }
    // an 808 line of our own on the second half of the drum loop
    std::vector<float> bass(N);
    for (int bar = 0; bar < 4; bar++) for (int k = 0; k < 2; k++) { const float f = (const float[4]){55, 43.65f, 36.71f, 41.2f}[bar] * (k ? 1.5f : 1); float ph = 0; add(bass, bar * 4 + k * 2.5f, 1.3f, [&](float t) { ph += f * (1 + 2 * std::exp(-t * 40)) / sr; return .5f * std::sin(6.2832f * ph) * std::min(1.f, t * 400) * std::exp(-t * 1.8f) * std::max(0.f, std::min(1.f, (1.3f * q / sr - t) * 60)); }); }
    static const struct { const char* prog; int in; } demos[] = {{"Init", 1}, {"Late Room", 2}, {"Gated Crate", 0}, {"Break Shape", 0}, {"Endless Hallway", 2}, {"Dust Stretch", 1}, {"Held Breath", 3}, {"Octave Ladder", 1}, {"Under Stairs", 3}, {"Reverse Reel", 2}, {"Bent: Stuck Bit", 0}, {"Bent: Crossed Heads", 2}};
    const std::vector<float>* src[4] = {&beat, &keys, &keys, &bass};
    for (const auto& d : demos)
    {
        static Lagz g; int i = 0; while (i < g.numPrograms() && std::string(g.programName(i)) != d.prog) i++;
        if (i == g.numPrograms()) { std::printf("missing %s\n", d.prog); return 1; }
        g.setProgram(i); const std::string pn = d.prog;
        g.prepare(sr, 128); g.reset();
        std::vector<float> in(N), l(N), r(N);
        for (size_t k = 0; k < N; k++) in[k] = (*src[d.in])[k];
        for (size_t at = 0; at + 128 <= N; at += 128)
        {
            float* i2[2] = {&in[at], &in[at]}; float* o2[2] = {&l[at], &r[at]};
            mpc::ProcessContext c; c.inputs = i2; c.outputs = o2; c.numInputs = c.numOutputs = 2; c.numFrames = 128;
            c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = bpm;
            g.process(c);
        }
        std::string f = pn; for (char& c : f) if (c == ':' || c == ' ') c = '-';
        wav(std::string(a[1]) + "/" + f + ".wav", l, r);
        float pk = 0; for (size_t k = 0; k < N; k++) pk = std::max(pk, std::max(std::fabs(l[k]), std::fabs(r[k])));
        std::printf("%s peak %.2f\n", pn.c_str(), pk);
    }
}

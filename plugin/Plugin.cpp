/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (ZAHNARZT) */
/* ZAHNARZT: finds resonances - narrow peaks that stand out of their surroundings - and takes exactly them down, bin by
 * bin, while they last. DE-ESS does the same for the whole band of the s sounds, measured against the voice below it. */
#include "FxStft.h"
using namespace fx;

enum { DEPTH, SHARP, FLOW, FHIGH, DEESS, ATTACK, RELEASE, MIX };
const Spec &fxSpec()
{
    static const Spec s{
        "ZAHNARZT", "ZAHNARZT", "zahnarzt", "RESONANCE SUPPRESSOR + DE-ESSER", 0xff2fe0ffu, 3, Lay::L1,
        {{"depth", "Depth", 0, 1, 0.4f}, {"sharpness", "Sharpness", 0, 1, 0.5f},
         {"flow", "Focus Low", 20, 5000, 150, Unit::Hz, 400}, {"fhigh", "Focus High", 1000, 20000, 14000, Unit::Hz, 6000},
         {"deess", "De-Ess", 0, 1, 0}, {"attack", "Attack", 1, 100, 8, Unit::Ms, 12}, {"release", "Release", 20, 1000, 90, Unit::Ms, 150},
         {"mix", "Mix", 0, 1, 1}},
        -1, "", {DEPTH, SHARP, DEESS, RELEASE, MIX}, {DEPTH, SHARP, FLOW, FHIGH, DEESS, ATTACK, RELEASE, MIX},
        {{"INIT", {}},
         {"HARSH GUITARS", {{DEPTH, 0.6f}, {SHARP, 0.45f}, {FLOW, 1500}, {FHIGH, 9000}}},
         {"VOICE WITHOUT TEETH", {{DEPTH, 0.35f}, {SHARP, 0.4f}, {FLOW, 250}, {DEESS, 0.6f}, {RELEASE, 60}}},
         {"RINGING DRUMS", {{DEPTH, 0.75f}, {SHARP, 0.8f}, {FLOW, 100}, {FHIGH, 4000}, {RELEASE, 200}}}}};
    return s;
}
namespace
{
constexpr int V = 60;
struct Dentist : Engine {
    double sr = 48000; Stft st; Delay dry[2]; Smooth sMix;
    std::vector<float> dB, cut, sum, cs; float ess = 0;
    int latency() const override { return st.latency(); }
    void prepare(double r, int) override { sr = r; st.prepare(sr); const size_t n = st.power.size(); dB.assign(n, -100); cut.assign(n, 0); sum.assign(n + 1, 0); cs = cut; for (auto &d : dry) d.prepare(st.latency()); sMix.prepare(sr); reset(); }
    void reset() override { st.reset(); for (auto &d : dry) d.reset(); std::fill(cut.begin(), cut.end(), 0.0f); ess = 0; sMix.first = true; }
    void think(const float *p)
    {
        const int n = (int)st.power.size(); const float hopMs = 1000.0f * (float)st.hop / (float)sr, bin = (float)sr / (float)st.n;
        const float a = std::exp(-hopMs / p[ATTACK]), r = std::exp(-hopMs / p[RELEASE]);
        for (int k = 0; k < n; k++) dB[(size_t)k] = 10 * std::log10(st.power[(size_t)k] + 1e-11f);
        /* the surroundings: the mean in dB over a part of an octave - an octave when SHARPNESS is low, a third when high */
        sum[0] = 0; for (int k = 0; k < n; k++) sum[(size_t)k + 1] = sum[(size_t)k] + dB[(size_t)k];
        const float w = std::exp2(0.5f * (1.0f - 0.72f * p[SHARP])), thr = 9.0f - 3.0f * p[DEPTH];
        for (int k = 1; k < n; k++) {
            const int lo = std::max(1, std::min(k - 4, (int)((float)k / w))), hi = std::min(n - 1, std::max(k + 4, (int)((float)k * w)));
            const float base = (sum[(size_t)hi + 1] - sum[(size_t)lo]) / (float)(hi - lo + 1), f = (float)k * bin;
            const float in = clamp((std::log2(f / p[FLOW]) + 0.25f) * 4, 0, 1) * clamp((std::log2(p[FHIGH] / f) + 0.25f) * 4, 0, 1);
            const float over = dB[(size_t)k] - base - thr;
            const float want = over > 0 && dB[(size_t)k] > -85 ? std::min(24.0f, over * 1.5f * p[DEPTH] * in) : 0;
            cut[(size_t)k] = want + (want > cut[(size_t)k] ? a : r) * (cut[(size_t)k] - want);
        }
        /* a cut is never narrower than the window can carry (less ringing) */
        for (int k = 1; k + 1 < n; k++) cs[(size_t)k] = std::max(cut[(size_t)k], 0.5f * (cut[(size_t)k - 1] + cut[(size_t)k + 1]));
        /* the s: 4.5 to 11 kHz against 300 to 3000 Hz */
        float hi = 0, lo = 0; for (int k = 1; k < n; k++) { const float f = (float)k * bin; if (f > 4500 && f < 11000) hi += st.power[(size_t)k]; else if (f > 300 && f < 3000) lo += st.power[(size_t)k]; }
        const float d = 10 * std::log10((hi + 1e-9f) / (lo + 1e-7f)) + 9, want = hi > 1e-6f ? clamp(d * 1.4f, 0, 18) * p[DEESS] : 0;
        ess = want + (want > ess ? std::exp(-hopMs / 6) : std::exp(-hopMs / 60)) * (ess - want);
        for (int k = 0; k < n; k++) { const float f = (float)k * bin, e = clamp((f - 3600) / 1600, 0, 1) * (1 - 0.6f * clamp((f - 11000) / 4000, 0, 1)); st.gain[(size_t)k] = db2lin(-(k ? cs[(size_t)k] : 0) - ess * e); }
        for (int v = 0; v < V; v++) {
            const double l = 30 * std::pow(600.0, (double)v / V), h = 30 * std::pow(600.0, (double)(v + 1) / V); const int i0 = std::max(1, (int)(l / bin)), i1 = std::min(n - 1, std::max(i0, (int)(h / bin)));
            float q = -120, c = 0; for (int k = i0; k <= i1; k++) { q = std::max(q, dB[(size_t)k]); c = std::max(c, -lin2db(st.gain[(size_t)k])); }
            m[(size_t)v] = clamp((q + 4.5f * (float)std::log2(l / 1000) + 78) / 74, 0, 1); m[(size_t)(v + V)] = c;
        }
        m[120] = ess;
    }
    void process(float *L, float *R, int n, const float *p, const Host &) override
    {
        for (int i = 0; i < n; i++) { const float dl = dry[0](L[i]), dr = dry[1](R[i]); float l = L[i], r = R[i]; st(l, r, [&] { think(p); }); const float w = sMix(p[MIX]); L[i] = dl + w * (l - dl); R[i] = dr + w * (r - dr); }
    }
};
} // namespace
std::unique_ptr<Engine> fxMakeEngine() { return std::make_unique<Dentist>(); }

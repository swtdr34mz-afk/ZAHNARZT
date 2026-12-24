/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (D4WN COLLECTION) */
/* What every effect of the collection is made of, without JUCE (so the tests build in seconds): the description of the
 * plugin (Spec: parameters, layout, presets), the engine's interface, and the small DSP tools. */
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace fx
{
constexpr float PI = 3.14159265358979f;
inline float db2lin(float d) { return std::exp(d * 0.115129254649702f); }
inline float lin2db(float l) { return 20.0f * std::log10(std::max(1.0e-7f, l)); }
inline float clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }

/* ---------------------------------------------------------------------------- the description --- */
enum class Unit { Pct, Db, Hz, Ms, Ratio, Semi, Choice, Plain, Count };
struct Param {
    const char *id, *name;              /* the id never changes after a release */
    float min, max, def;
    Unit unit = Unit::Pct;
    float centre = 0.0f;                /* the value in the knob's middle (0: linear) */
    const char *const *names = nullptr; /* Choice: max + 1 names */
    const char *offText = nullptr;      /* what the lowest value is called (e.g. "OFF") */
};
struct PresetValue { int param; float value; };
struct Preset { const char *name; std::vector<PresetValue> v; };

enum class Lay { L1, L2, L3, L4, L5 };
struct Spec {
    const char *name;                   /* as printed (UTF-8) */
    const char *file;                   /* the product name, plain ASCII */
    const char *slug, *sub;
    unsigned accent;                    /* 0xffrrggbb */
    int neon;                           /* the lit letter of the name */
    Lay lay;
    std::vector<Param> params;
    int big;                            /* the large knob's parameter, -1: none */
    const char *bigLabel;
    std::vector<int> easy, pro;         /* the small knobs, as shown normally and with PRO */
    std::vector<Preset> presets;        /* 0 = INIT (the defaults), then the SIGNATURE sounds */
    int steps = -1;                     /* the first of sixteen switches shown as a row of step buttons (L5), -1: none */
    bool bulbs = false;                 /* a ring of bulbs round the display (L3) */
};

inline void valueText(const Param &p, float v, char *t, size_t n)
{
    if (p.offText && v <= p.min + (p.max - p.min) * 1.0e-4f) { std::snprintf(t, n, "%s", p.offText); return; }
    switch (p.unit) {
    case Unit::Pct: std::snprintf(t, n, "%.0f %%", (double)v * 100.0); break;
    case Unit::Db: std::snprintf(t, n, "%+.1f dB", (double)(std::fabs(v) < 0.05f ? 0.0f : v)); break;
    case Unit::Hz: if (v >= 1000.0f) std::snprintf(t, n, "%.2f kHz", (double)v / 1000.0); else std::snprintf(t, n, v < 10.0f ? "%.2f Hz" : "%.0f Hz", (double)v); break;
    case Unit::Ms: if (v >= 1000.0f) std::snprintf(t, n, "%.2f s", (double)v / 1000.0); else std::snprintf(t, n, v < 10.0f ? "%.2f ms" : "%.0f ms", (double)v); break;
    case Unit::Ratio: std::snprintf(t, n, "%.1f:1", (double)v); break;
    case Unit::Semi: std::snprintf(t, n, "%+.1f st", (double)v); break;
    case Unit::Choice: std::snprintf(t, n, "%s", p.names[(int)clamp(std::floor(v + 0.5f), p.min, p.max)]); break;
    case Unit::Count: std::snprintf(t, n, "%.0f", (double)v); break;
    case Unit::Plain: std::snprintf(t, n, "%.2f", (double)v); break;
    }
}
inline void presetValues(const Spec &s, int preset, float *out)
{
    for (size_t i = 0; i < s.params.size(); i++) out[i] = s.params[i].def;
    if (preset > 0 && preset < (int)s.presets.size())
        for (auto &pv : s.presets[(size_t)preset].v) out[pv.param] = pv.value;
}

/* -------------------------------------------------------------------------------- the engine --- */
struct Host {
    double bpm = 120.0, ppq = 0.0; bool playing = false; int note = -1; int hitAt = -1;
    double pull = 1.0;                                  /* the clock leans towards the host's this block (Clock) */
    double beats(double sr) const { return bpm * pull / (60.0 * sr); }      /* per sample: ppq + i * beats(sr) has no steps */
};
/* note: the last MIDI key still held; hitAt: the sample of this block where a key was struck, -1: none */

/* the song's position without jitter. Hosts report it once per block, some rounded, some late, some not moving at all:
 * small differences are leant into, only a real jump (a loop, a click in the timeline) is a jump */
class Clock
{
public:
    void reset() { rolling = false; }
    void begin(Host &h, bool playing, double ppq, int n, double sr)     /* before a block of n samples; ppq: what the host says */
    {
        h.playing = playing; h.pull = 1.0;
        if (!playing) { rolling = false; return; }                      /* standing still: it runs on by itself */
        if (rolling && ppq == said) return;                             /* (says it plays, but does not move: the same) */
        const double err = ppq - h.ppq, near = 0.02 * h.bpm / 60.0; said = ppq;
        if (!rolling || std::fabs(err) > near) { h.ppq = ppq; rolling = true; return; }
        h.pull = 1.0 + std::max(-0.04, std::min(0.04, 0.12 * err / (n * h.bpm / (60.0 * sr))));
    }
private:
    bool rolling = false; double said = 0;
};

/* the song stands still: as long as something is heard the steps run on, so one can play through them live. After a bar of
 * silence (at least two seconds) they rest too, and the first sound begins the pattern again - on its first step, to the sample */
class Rest
{
public:
    void reset() { resting = true; quiet = 0; }
    /* how many of the n samples to process in one go (while resting: only up to the first sound) */
    int before(Host &h, const float *L, const float *R, int n)
    {
        if (h.playing) { resting = false; quiet = 0; return n; }
        int i = 0; while (i < n && std::fabs(L[i]) < soft && std::fabs(R[i]) < soft) i++;
        heard = i < n;
        if (!resting || !heard) return n;
        if (i > 0) { heard = false; return i; }
        resting = false; quiet = 0; h.ppq = 4096;                       /* (a first step of every pattern, and never the place it rested at) */
        return n;
    }
    void after(Host &h, const float *L, const float *R, int n, double sr)           /* L, R: what came out; h.ppq has moved on */
    {
        if (h.playing) return;
        for (int i = 0; i < n && !heard; i++) heard = std::fabs(L[i]) >= soft || std::fabs(R[i]) >= soft;
        quiet = heard ? 0 : quiet + n;
        if (quiet > sr * std::max(2.0, 240.0 / h.bpm)) resting = true;
        if (resting) h.ppq = 0;
    }
private:
    static constexpr float soft = 0.001f;                               /* -60 dB: the hiss of an input is silence */
    bool resting = true, heard = false; double quiet = 0;
};

class Engine
{
public:
    virtual ~Engine() = default;
    virtual void prepare(double sampleRate, int maxBlock) = 0;
    virtual void reset() = 0;
    virtual int latency() const { return 0; }
    /* p: every parameter in its own unit, constant over the block (the engine smooths) */
    virtual void process(float *L, float *R, int n, const float *p, const Host &h) = 0;
    /* the emergency ceiling: only a limiter that keeps its own word may ask for another one */
    virtual float top() const { return 0.966f; }
    /* seconds it goes on after the input (infinite while it holds something): hosts may switch an effect off after that */
    virtual double tail() const { return 1; }
    /* what the display shows (written by the audio thread) */
    std::array<std::atomic<float>, 128> m{};
};

/* around every engine: broken numbers become silence and a clean restart; and an emergency ceiling at -0.3 dBFS - only
 * for what the effect itself adds: a mix that comes in hotter than that (32 bit float) may leave as hot as it came */
class Guard
{
public:
    void prepare(double sr) { fall = (float)std::exp(-1.0 / (0.3 * sr)); back = (float)std::exp(-1.0 / (0.06 * sr)); inPeak = 0; g = 1; }
    float inBlock(const float *L, const float *R, int n)
    {
        float pk = 0;
        for (int i = 0; i < n; i++) pk = std::max(pk, std::max(std::fabs(L[i]), std::fabs(R[i])));
        inPeak = std::max(pk, inPeak * std::pow(fall, (float)n));
        return pk;
    }
    bool outBlock(float *L, float *R, int n, float ceiling = 0.966f)   /* false: the engine must be reset */
    {
        const float top = std::max(ceiling, inPeak);
        for (int i = 0; i < n; i++) {
            const float a = std::max(std::fabs(L[i]), std::fabs(R[i]));
            if (!(a < 1.0e6f)) { std::fill(L, L + n, 0.0f); std::fill(R, R + n, 0.0f); g = 1; return false; }
            const float want = a > top ? top / a : 1.0f;
            g = want < g ? want : 1.0f + (g - 1.0f) * back;
            g = std::min(g, want);
            L[i] *= g; R[i] *= g;
        }
        return true;
    }
private:
    float fall = 0, back = 0, inPeak = 0, g = 1;
};

/* --------------------------------------------------------------------------------- the tools --- */
struct Smooth {                         /* a parameter without steps */
    float v = 0, k = 0; bool first = true;
    void prepare(double sr, float ms = 20.0f) { k = 1.0f - (float)std::exp(-1.0 / (0.001 * ms * sr)); first = true; }
    float operator()(float target) { if (first) { v = target; first = false; } v += k * (target - v); return v; }
};
inline float coef(float ms, double sr) { return (float)std::exp(-1.0 / (0.001 * std::max(0.01f, ms) * sr)); }

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    float operator()(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void set(double B0, double B1, double B2, double A0, double A1, double A2)
    { b0 = (float)(B0 / A0); b1 = (float)(B1 / A0); b2 = (float)(B2 / A0); a1 = (float)(A1 / A0); a2 = (float)(A2 / A0); }
    void hp(double f, double q, double sr) { const double w = om(f, sr), c = std::cos(w), a = std::sin(w) / (2 * q); set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + a, -2 * c, 1 - a); }
    void lp(double f, double q, double sr) { const double w = om(f, sr), c = std::cos(w), a = std::sin(w) / (2 * q); set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + a, -2 * c, 1 - a); }
    void bp(double f, double q, double sr) { const double w = om(f, sr), c = std::cos(w), a = std::sin(w) / (2 * q); set(a, 0, -a, 1 + a, -2 * c, 1 - a); }
    void peak(double f, double q, double dB, double sr) { const double w = om(f, sr), c = std::cos(w), a = std::sin(w) / (2 * q), A = std::pow(10.0, dB / 40); set(1 + a * A, -2 * c, 1 - a * A, 1 + a / A, -2 * c, 1 - a / A); }
    void shelf(bool high, double f, double dB, double sr, double q = 0.7071)
    {
        const double w = om(f, sr), c = (high ? -1 : 1) * std::cos(w), A = std::pow(10.0, dB / 40), a = std::sin(w) / (2 * q), r = 2 * std::sqrt(A) * a, s = high ? -1 : 1;
        set(A * ((A + 1) - (A - 1) * c + r), s * 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - r), (A + 1) + (A - 1) * c + r, s * -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - r);
    }
private:
    static double om(double f, double sr) { return 2 * 3.141592653589793 * std::min(f, sr * 0.49) / sr; }
};

/* a crossover (Linkwitz-Riley, 24 dB per octave): low + high is the input again, only its phase is turned */
struct Split {
    Biquad l1, l2, h1, h2;
    void set(double f, double sr) { l1.lp(f, 0.70710678, sr); l2 = keep(l2, l1); h1.hp(f, 0.70710678, sr); h2 = keep(h2, h1); }
    void reset() { l1.reset(); l2.reset(); h1.reset(); h2.reset(); }
    void operator()(float x, float &lo, float &hi) { lo = l2(l1(x)); hi = h2(h1(x)); }
    float whole(float x) { float a, b; (*this)(x, a, b); return a + b; }       /* the same turn of the phase, nothing split */
private:
    static Biquad keep(Biquad b, const Biquad &c) { b.b0 = c.b0; b.b1 = c.b1; b.b2 = c.b2; b.a1 = c.a1; b.a2 = c.a2; return b; }
};

/* four times the sample rate for everything that bends the wave (linear phase, 28 samples late) */
class Over4
{
public:
    static constexpr int latency = 28;
    Over4()
    {
        design(A, 23, 8.5); design(B, 7, 7.0);
    }
    void reset() { for (auto *l : {&u1, &d1}) std::fill(l->begin(), l->end(), 0.0f); for (auto *l : {&u2, &d2}) std::fill(l->begin(), l->end(), 0.0f); pu1 = pd1 = pu2 = pd2 = 0; std::fill(hold, hold + 6, 0.0f); hp = 0; }
    template <class F> float operator()(float x, F &&f)
    {
        float a[2], b[4], c[2];
        up(A, u1, pu1, x, a);
        up(B, u2, pu2, a[0], b); up(B, u2, pu2, a[1], b + 2);
        for (auto &v : b) { v = f(v); std::swap(v, hold[hp]); hp = (hp + 1) % 6; }
        c[0] = down(B, d2, pd2, b[0], b[1]); c[1] = down(B, d2, pd2, b[2], b[3]);
        return down(A, d1, pd1, c[0], c[1]);
    }
private:
    /* a half band filter of 2 * half + 1 taps, half odd: only the middle (0.5) and every second tap differ from zero */
    struct Half { int half = 0; std::vector<float> c; };       /* c[k]: the tap at +-(2k + 1) */
    Half A, B;
    std::vector<float> u1 = std::vector<float>(128), d1 = u1, u2 = u1, d2 = u1;
    int pu1 = 0, pd1 = 0, pu2 = 0, pd2 = 0, hp = 0;
    float hold[6] = {};
    static double bessel(double x) { double s = 1, t = 1; for (int k = 1; k < 30; k++) { t *= (x / 2 / k) * (x / 2 / k); s += t; } return s; }
    static void design(Half &h, int half, double beta)
    {
        h.half = half; h.c.clear(); double sum = 0;
        for (int n = 1; n <= half; n += 2) { const double w = bessel(beta * std::sqrt(1 - std::pow((double)n / (half + 1), 2))) / bessel(beta); h.c.push_back((float)(std::sin(3.141592653589793 * n / 2) / (3.141592653589793 * n) * w)); sum += 2 * h.c.back(); }
        for (auto &c : h.c) c *= (float)(0.5 / sum);
    }
    static void push(std::vector<float> &z, int &p, float x) { p = (p + 1) & 63; z[(size_t)p] = z[(size_t)p + 64] = x; }
    static float fir(const Half &h, const std::vector<float> &z, int p)       /* the newest sample is z[p + 64] */
    {
        const float *m = &z[(size_t)(p + 64 - h.half)]; float s = 0;
        for (size_t k = 0; k < h.c.size(); k++) { const int o = 2 * (int)k + 1; s += h.c[k] * (m[o] + m[-o]); }
        return s + 0.5f * m[0];
    }
    static void up(const Half &h, std::vector<float> &z, int &p, float x, float *o) { push(z, p, 2 * x); o[0] = fir(h, z, p); push(z, p, 0); o[1] = fir(h, z, p); }
    static float down(const Half &h, std::vector<float> &z, int &p, float a, float b) { push(z, p, a); const float y = fir(h, z, p); push(z, p, b); return y; }
};

/* a slow, even way between two states: 0 .. 1 in the given time, rounded at both ends */
struct Turn {
    float t = 0, d = 0.001f;
    void prepare(double sr, float ms) { d = (float)(1.0 / std::max(1.0, 0.001 * ms * sr)); }
    float operator()(bool up) { t = clamp(t + (up ? d : -d), 0, 1); return t * t * (3 - 2 * t); }
};

struct Delay {                          /* whole samples: the dry signal beside an engine with latency */
    std::vector<float> b; size_t at = 0, len = 0;
    void prepare(int samples) { len = (size_t)std::max(0, samples); b.assign(len + 1, 0.0f); at = 0; }
    void reset() { std::fill(b.begin(), b.end(), 0.0f); }
    float operator()(float x) { if (!len) return x; const float y = b[at]; b[at] = x; at = at + 1 >= len ? 0 : at + 1; return y; }
};
} // namespace fx

/* every plugin of the collection defines these (plugin/Plugin.cpp) */
const fx::Spec &fxSpec();
std::unique_ptr<fx::Engine> fxMakeEngine();

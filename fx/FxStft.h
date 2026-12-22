/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (D4WN COLLECTION) */
/* The spectrum, for the plugins that need it: Stft hands out both channels' power per bin and takes one gain per bin
 * (the same for both sides, so the picture stays); Spy only looks and never touches the sound. */
#pragma once
#include "FxCore.h"
#include <complex>

namespace fx
{
class Fft
{
public:
    explicit Fft(int size = 2048) { make(size); }
    void make(int size)
    {
        n = size; tw.resize((size_t)n / 2); rev.resize((size_t)n);
        for (int i = 0; i < n / 2; i++) tw[(size_t)i] = std::polar(1.0f, -2 * PI * (float)i / (float)n);
        int bits = 0; while ((1 << bits) < n) bits++;
        for (int i = 0; i < n; i++) { int r = 0; for (int b = 0; b < bits; b++) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t)i] = r; }
    }
    void operator()(std::complex<float> *x) const
    {
        for (int i = 0; i < n; i++) if (rev[(size_t)i] > i) std::swap(x[i], x[rev[(size_t)i]]);
        for (int len = 2; len <= n; len <<= 1) {
            const int h = len / 2, st = n / len;
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < h; k++) {
                    const auto &w = tw[(size_t)(k * st)]; auto &a = x[i + k], &b = x[i + k + h];
                    const float re = b.real() * w.real() - b.imag() * w.imag(), im = b.real() * w.imag() + b.imag() * w.real();
                    b = {a.real() - re, a.imag() - im}; a = {a.real() + re, a.imag() + im};
                }
        }
    }
    int n = 0;
private:
    std::vector<std::complex<float>> tw; std::vector<int> rev;
};

class Stft
{
public:
    int n = 2048, hop = 512;
    std::vector<float> power, gain;             /* n / 2 + 1 bins: (L^2 + R^2), scaled so a full scale sine is about 1 */
    void prepare(double sr)
    {
        n = sr > 100000 ? 8192 : sr > 50000 ? 4096 : 2048; hop = n / 4; fft.make(n);
        win.resize((size_t)n); for (int i = 0; i < n; i++) win[(size_t)i] = 0.5f - 0.5f * std::cos(2 * PI * (float)i / (float)n);
        power.assign((size_t)n / 2 + 1, 0); gain.assign((size_t)n / 2 + 1, 1);
        in.assign((size_t)n, 0); out.assign((size_t)n, 0); z.assign((size_t)n, 0); at = 0; fill = 0;
    }
    void reset() { std::fill(in.begin(), in.end(), 0.0f); std::fill(out.begin(), out.end(), 0.0f); at = fill = 0; }
    int latency() const { return n; }
    /* think(): called once per hop, reads power, writes gain */
    template <class F> void operator()(float &l, float &r, F &&think)
    {
        const std::complex<float> o = out[(size_t)at];
        out[(size_t)at] = 0; in[(size_t)at] = {l, r};
        l = o.real(); r = o.imag();
        at = (at + 1) & (n - 1);
        if (++fill < hop) return;
        fill = 0;
        for (int i = 0; i < n; i++) z[(size_t)i] = in[(size_t)((at + i) & (n - 1))] * win[(size_t)i];
        fft(z.data());
        const float sc = 16.0f / ((float)n * (float)n) * 0.5f;
        for (int k = 0; k <= n / 2; k++) power[(size_t)k] = 0.5f * (std::norm(z[(size_t)k]) + std::norm(z[(size_t)((n - k) & (n - 1))])) * sc;
        think();
        /* two real signals in one complex one: a real, even gain keeps them apart */
        for (int k = 0; k <= n / 2; k++) { z[(size_t)k] *= gain[(size_t)k]; if (k > 0 && k < n / 2) z[(size_t)(n - k)] *= gain[(size_t)k]; }
        for (auto &v : z) v = std::conj(v);
        fft(z.data());
        const float k1 = 1.0f / (1.5f * (float)n);
        for (int i = 0; i < n; i++) out[(size_t)((at + i) & (n - 1))] += std::conj(z[(size_t)i]) * (win[(size_t)i] * k1);
    }
private:
    Fft fft; std::vector<float> win; std::vector<std::complex<float>> in, out, z; int at = 0, fill = 0;
};

/* the spectrum for a display: `bands` values (0..1) from 30 Hz to 18 kHz written to the engine's meters */
class Spy
{
public:
    void prepare(double r) { sr = r; f.make(N); b.assign(N, 0); at = 0; every = (int)(sr / 30); count = 0; }
    void operator()(float x, std::atomic<float> *to, int bands)
    {
        b[(size_t)at] = x; at = (at + 1) & (N - 1);
        if (++count < every) return;
        count = 0;
        for (int i = 0; i < N; i++) z[(size_t)i] = b[(size_t)((at + i) & (N - 1))] * (0.5f - 0.5f * std::cos(2 * PI * (float)i / N));
        f(z.data());
        for (int k = 0; k < bands; k++) {
            const double lo = 30 * std::pow(600.0, (double)k / bands), hi = 30 * std::pow(600.0, (double)(k + 1) / bands);
            const int a = std::max(1, (int)(lo / sr * N)), e = std::min(N / 2 - 1, std::max(a, (int)(hi / sr * N)));
            float p = 0; for (int i = a; i <= e; i++) p = std::max(p, std::norm(z[(size_t)i]));
            const float dB = 10 * std::log10(p * 16 / ((float)N * N) + 1e-12f) + 4.5f * (float)std::log2(lo / 1000);   /* (pink reads flat) */
            to[k] = clamp((dB + 78) / 72, 0, 1);
        }
    }
private:
    static constexpr int N = 2048;
    Fft f; std::vector<float> b; std::array<std::complex<float>, N> z{}; double sr = 48000; int at = 0, every = 1600, count = 0;
};
} // namespace fx

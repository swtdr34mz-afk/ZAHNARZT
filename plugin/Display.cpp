/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (ZAHNARZT) */
/* The spectrum as a row of teeth: where a peak hurts, a drill comes down and takes it off; the number is how deep. */
#include "FxCanvas.h"
using juce::Colour;

namespace
{
struct Pic : FxDisplay {
    static constexpr int N = 60, DR = 6;
    float l[N] = {}, cut[N] = {}, ess = 0, shown = -1; struct Drill { float x = 30, y = -14, dB = 0; int bin = 0; } dr[DR]; int still = 0; float spin = 0;
    bool advance(const fx::View &v) override
    {
        float s = 0;
        for (int i = 0; i < N; i++) { const float w = v.meter(i); l[i] += (w - l[i]) * (w > l[i] ? 0.5f : 0.16f); cut[i] += (v.meter(i + N) - cut[i]) * 0.3f; s += l[i] * 7 + cut[i] * (float)(i + 1) * 0.1f; }
        ess += (v.meter(120) - ess) * 0.3f;
        for (int k = 0; k < DR; k++) { const int a = k * N / DR, e = a + N / DR; int b = dr[k].bin; if (b < a || b >= e) b = a + N / DR / 2; for (int i = a; i < e; i++) if (cut[i] > cut[b] + 0.8f) b = i;   /* (a drill stays where it is unless it hurts more elsewhere) */
            dr[k].bin = b; dr[k].dB = cut[b]; dr[k].x += ((float)b - dr[k].x) * 0.35f; const float want = cut[b] > 0.6f ? yOf(b) - 1 : -14; dr[k].y += (want - dr[k].y) * 0.3f; s += dr[k].y + dr[k].x; }
        spin += v.dt * 40; still = std::abs(s - shown) < 0.02f ? still + 1 : 0; shown = s; return still < 3;
    }
    float yOf(int i) const { return 88 - 72 * juce::jlimit(0.0f, 1.0f, l[i]); }
    void draw(const fx::View &, const fx::Layer &layer) override
    {
        const auto curve = [this](fx::Canvas &c, bool after) { juce::Path p; const auto X = [&c](float i) { return 8 + (c.A - 16) * i / (N - 1); }; const auto Y = [&](int i) { return yOf(i) + (after ? juce::jmin(88 - yOf(i), cut[i] * 72 / 74) : 0); };
            p.startNewSubPath(X(0), Y(0)); for (int i = 1; i < N; i++) { const float m = (X((float)i - 1) + X((float)i)) / 2; p.cubicTo(m, Y(i - 1), m, Y(i), X((float)i), Y(i)); } return p; };
        layer([](fx::Canvas &c) { for (int i = 1; i < 6; i++) c.line(8, 8 + (float)i * 13.5f, c.A - 8, 8 + (float)i * 13.5f, 0.2f, c.a.withAlpha(0.25f)); const float f[] = {50, 100, 200, 500, 1000, 2000, 5000, 10000}; const char *t[] = {"50", "100", "200", "500", "1k", "2k", "5k", "10k"}; for (int i = 0; i < 8; i++) c.text(t[i], 8 + (c.A - 16) * std::log(f[i] / 30) / std::log(600.0f), 96.5f, 5.6f, c.a.withAlpha(0.75f), 0.5f); }, 0);
        layer([&](fx::Canvas &c) { auto p = curve(c, true); p.lineTo(c.A - 8, 89); p.lineTo(8, 89); p.closeSubPath(); c.g.setGradientFill({c.a.withAlpha(0.75f), 0, 25, c.a.withAlpha(0.05f), 0, 89, false}); c.g.fillPath(p); }, 0.35f);
        layer([&](fx::Canvas &c) { auto p = curve(c, false), q = curve(c, true); /* what is taken off */
            juce::Path d(p); const int n = 240; for (int i = n; i >= 0; i--) { const float L = q.getLength() * (float)i / (float)n; d.lineTo(q.getPointAlongPath(L)); } d.closeSubPath(); c.fill(d, juce::Colours::white.withAlpha(0.92f)); }, 0.8f);
        layer([&](fx::Canvas &c) { c.stroke(curve(c, true), 0.7f, c.hi); }, 0.7f);
        layer([&](fx::Canvas &c) {
            for (auto &d : dr) { if (d.y < -10) continue; const float x = 8 + (c.A - 16) * d.x / (N - 1), y = d.y;
                const auto steel = [&](float x0, float w, float y0, float h) { juce::ColourGradient g(Colour(0xff303638), x0, 0, Colour(0xff1c2020), x0 + w, 0, false); g.addColour(0.35, Colour(0xffe8efef)); g.addColour(0.6, Colour(0xff707878)); c.g.setGradientFill(g); c.g.fillRect(juce::Rectangle<float>(x0, y0, w, h)); };
                steel(x - 1.7f, 3.4f, -1, juce::jmax(0.0f, y - 14)); steel(x - 0.8f, 1.6f, y - 15.5f, 8);
                juce::Path t; t.addTriangle(x - 1.5f, y - 9, x + 1.5f, y - 9, x, y); c.fill(t, Colour(0xffe0ebe8)); for (int q = 0; q < 3; q++) { const float o = std::fmod((float)q * 2 + spin, 6.0f), w = 1.4f * (1 - o / 8); c.line(x - w, y - 8.4f + o, x + w, y - 9.2f + o, 0.3f, Colour(0xff40504f)); } }
        }, 0);
        layer([&](fx::Canvas &c) { for (auto &d : dr) if (d.y > 2 && d.dB > 0.6f) { const float x = 8 + (c.A - 16) * d.x / (N - 1); c.text(juce::String(-d.dB, 1), x + 3.4f, juce::jmax(9.0f, d.y - 8), 6.0f, c.hi); } if (ess > 0.3f) c.text("DE-ESS " + juce::String(-ess, 1) + " dB", c.A - 20, 12, 6.0f, c.hi, 1); }, 0.5f);
    }
};
} // namespace
std::unique_ptr<FxDisplay> fxMakeDisplay() { return std::make_unique<Pic>(); }

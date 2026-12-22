#include "fxtest.h"
enum { DEPTH, SHARP, FLOW, FHIGH, DEESS, ATTACK, RELEASE, MIX };
void pluginTests()
{
    auto v = values(); v[DEPTH] = 0; auto in = drums(48000, 2); auto e = fxMakeEngine(); e->prepare(48000, 256); auto o = run(v, in, 48000, 256, e.get()); double d = 0; for (size_t i = 6000; i < in.L.size(); i++) d = std::max(d, (double)std::fabs(o.L[i] - in.L[i - (size_t)e->latency()])); std::printf("  DEPTH 0: differs by %.6f\n", d); CHECK(d < 1e-3, "not transparent");
    /* noise with a whistle in it: the whistle goes, the noise stays */
    Take t; std::mt19937 g(2); std::uniform_real_distribution<float> u(-1, 1); for (int i = 0; i < 48000 * 4; i++) t.L.push_back(0.1f * u(g) + 0.1f * (float)std::sin(6.283185307 * 2500 * i / 48000.0)); t.R = t.L; Take plain; std::mt19937 g2(2); for (int i = 0; i < 48000 * 4; i++) plain.L.push_back(0.1f * u(g2)); plain.R = plain.L;
    v = values(); v[DEPTH] = 1; o = run(v, t, 48000); auto q = run(v, plain, 48000); const double c = toneDb(o.L, 2500, 48000, 96000) - toneDb(t.L, 2500, 48000, 96000), k = rms(q.L, 96000) - rms(plain.L, 96000); std::printf("  a whistle in noise: %.1f dB, noise alone %.1f dB\n", c, k); CHECK(c < -9, "the whistle stays"); CHECK(k > -2.5, "eats the noise");
    v[FLOW] = 5000; o = run(v, t, 48000); CHECK(toneDb(o.L, 2500, 48000, 96000) - toneDb(t.L, 2500, 48000, 96000) > -1.5, "FOCUS LOW does not protect");
    /* an s: loud noise above 5 kHz */
    v = values(); v[DEPTH] = 0; v[DEESS] = 1; Take s; fx::Biquad h1, h2; h1.hp(5500, 0.7, 48000); h2.hp(5500, 0.7, 48000); for (int i = 0; i < 48000 * 3; i++) s.L.push_back(0.4f * h2(h1(u(g)))); s.R = s.L; o = run(v, s, 48000); std::printf("  DE-ESS on an s: %.1f dB\n", rms(o.L, 48000) - rms(s.L, 48000)); CHECK(rms(o.L, 48000) - rms(s.L, 48000) < -8, "DE-ESS");
    auto low = sine(48000, 2, 500, -10); CHECK(std::fabs(rms(run(v, low, 48000).L, 48000) - rms(low.L, 48000)) < 0.2, "DE-ESS works without an s");
}

#include "fxtest.h"
#include <chrono>
int fails = 0;
Take drums(double sr, double sec)
{
    Take t; const size_t n = (size_t)(sr * sec); t.L.resize(n); t.R.resize(n);
    std::mt19937 g(3); std::uniform_real_distribution<float> u(-1, 1); float lp = 0;
    for (size_t i = 0; i < n; i++) {
        const double s = (double)i / sr, b = std::fmod(s, 0.5), sn = std::fmod(s + 0.5, 1.0), h = std::fmod(s, 0.125);
        const float k = (float)(std::sin(6.2831853 * (50 * b + 6 * (1 - std::exp(-b * 30)))) * std::exp(-b * 9)) * 0.45f;
        const float w = u(g); lp += 0.3f * (w - lp);
        const float sd = lp * (float)std::exp(-sn * 22) * 0.5f, hh = (w - lp) * (float)std::exp(-h * 70) * 0.07f;
        t.L[i] = k + sd + hh; t.R[i] = k + sd * 0.95f + hh * 0.8f;
    }
    return t;
}
Take sine(double sr, double sec, double hz, double dB)
{
    Take t; const size_t n = (size_t)(sr * sec); t.L.resize(n);
    for (size_t i = 0; i < n; i++) t.L[i] = (float)(std::pow(10.0, dB / 20) * std::sin(6.283185307179586 * hz * (double)i / sr));
    t.R = t.L; return t;
}
Take pad(double sr, double sec, float wide)
{
    Take t; const size_t n = (size_t)(sr * sec); t.L.resize(n); t.R.resize(n); const double f[] = {130.81, 164.81, 196.0, 246.94, 293.66};
    for (size_t i = 0; i < n; i++) {
        double a = 0, b = 0; const double s = (double)i / sr * 6.283185307179586;
        for (double q : f) for (int h = 1; h < 9; h++) { a += std::sin(q * h * 1.0013 * s + h * q) / h / h; b += std::sin(q * h * 0.9987 * s + h * 2.1 * q) / h / h; }
        const double m = 0.5 * (a + b), d = 0.5 * (a - b) * wide; t.L[i] = (float)(0.06 * (m + d)); t.R[i] = (float)(0.06 * (m - d));
    }
    return t;
}
std::vector<float> values(int preset) { std::vector<float> v(fxSpec().params.size()); fx::presetValues(fxSpec(), preset, v.data()); return v; }
Take run(const std::vector<float> &p, Take t, double sr, int block, fx::Engine *keep, double bpm, double jitter)
{
    std::unique_ptr<fx::Engine> own; if (!keep) { own = fxMakeEngine(); own->prepare(sr, block); keep = own.get(); }
    fx::Host h; h.bpm = bpm; h.playing = true; fx::Clock clock; std::mt19937 g(9); std::uniform_real_distribution<double> u(-jitter, jitter);
    for (size_t at = 0; at < t.L.size(); at += (size_t)block) {
        const int n = (int)std::min((size_t)block, t.L.size() - at);
        clock.begin(h, true, (double)at / sr * bpm / 60 + (jitter > 0 ? u(g) : 0), n, sr);
        keep->process(t.L.data() + at, t.R.data() + at, n, p.data(), h);
        h.ppq += n * h.beats(sr);
    }
    return t;
}
Take stopped(const std::vector<float> &p, Take t, double sr, int block)
{
    auto e = fxMakeEngine(); e->prepare(sr, block); fx::Host h; fx::Rest r; r.reset();
    for (size_t at = 0; at < t.L.size();) {
        float *L = t.L.data() + at, *R = t.R.data() + at; const int n = r.before(h, L, R, (int)std::min((size_t)block, t.L.size() - at));
        e->process(L, R, n, p.data(), h); h.ppq += n * h.beats(sr); r.after(h, L, R, n, sr); at += (size_t)n;
    }
    return t;
}
void restCheck(const std::vector<float> &p, const char *name)
{
    const auto tone = pad(48000, 5); const auto song = run(p, tone, 48000); Buf first;
    /* the wait before it: long ones that end anywhere, the last after having played already */
    for (int wait : {100000, 150001, 333333, -200123}) {
        Take t; if (wait < 0) { t = pad(48000, 1.37); wait = -wait; } const size_t from = t.L.size() + (size_t)wait; t.L.resize(from); t.R.resize(from);
        t.L.insert(t.L.end(), tone.L.begin(), tone.L.end()); t.R.insert(t.R.end(), tone.R.begin(), tone.R.end());
        auto o = stopped(p, t, 48000).L; o.erase(o.begin(), o.begin() + (long)from); if (first.empty()) first = o;
        double d = 0; Buf off; for (size_t i = 0; i < o.size(); i++) { d = std::max(d, (double)std::fabs(o[i] - first[i])); off.push_back(o[i] - song.L[i]); }
        CHECK(d < 0.001, "%s: standing still, %d samples of silence, then a sound: another start than the last time (%.3f)", name, wait, d);
        const double far = rms(off, 24000) - rms(song.L, 24000); CHECK(far < -20, "%s: standing still, silence, then a sound: not what the song's first bar does (%.0f dB)", name, far);
    }
}
double rms(const Buf &b, size_t from, size_t to) { if (!to) to = b.size(); double s = 0; for (size_t i = from; i < to; i++) s += (double)b[i] * b[i]; return 10 * std::log10(s / (double)(to - from) + 1e-20); }
double toneDb(const Buf &b, double hz, double sr, size_t from)
{
    double re = 0, im = 0, ws = 0; const double N = (double)(b.size() - from);
    for (size_t i = from; i < b.size(); i++) { const double k = (double)(i - from), w = 0.5 - 0.5 * std::cos(6.283185307179586 * k / N), a = 6.283185307179586 * hz * (double)i / sr; re += w * b[i] * std::cos(a); im += w * b[i] * std::sin(a); ws += w; }
    return 20 * std::log10(2 * std::sqrt(re * re + im * im) / ws + 1e-12);
}
static bool finite(const Take &t, float top) { for (size_t i = 0; i < t.L.size(); i++) if (!(std::fabs(t.L[i]) < top) || !(std::fabs(t.R[i]) < top)) return false; return true; }
int main()
{
    const auto &s = fxSpec(); const int np = (int)s.params.size();
    std::printf("%s: %d parameters, %d programs\n", s.file, np, (int)s.presets.size());
    for (auto &p : s.params) CHECK(p.def >= p.min && p.def <= p.max && p.max > p.min, "default of %s outside its range", p.id);
    for (auto &pr : s.presets) for (auto &v : pr.v) CHECK(v.value >= s.params[(size_t)v.param].min && v.value <= s.params[(size_t)v.param].max, "%s: %s outside its range", pr.name, s.params[(size_t)v.param].id);
    /* every program at every rate and odd block sizes; the block size must not change the sound */
    for (int pr = 0; pr < (int)s.presets.size(); pr++)
        for (double sr : {44100.0, 48000.0, 96000.0, 192000.0}) {
            auto in = drums(sr, 1.0), a = run(values(pr), in, sr, 512), b = run(values(pr), in, sr, 64);
            CHECK(finite(a, 8) && finite(b, 8), "%s at %.0f Hz: not finite or far too loud", s.presets[(size_t)pr].name, sr);
            double d = 0; for (size_t i = 0; i < a.L.size(); i++) d = std::max(d, (double)std::fabs(a.L[i] - b.L[i]));
            CHECK(d < 0.05, "%s at %.0f Hz: another sound with another buffer size (%.3f)", s.presets[(size_t)pr].name, sr, d);
        }
    for (int pr = 0; pr < (int)s.presets.size(); pr++) {
        auto in = drums(48000, 4), o = run(values(pr), in, 48000);
        std::printf("  %-20s level %+.1f dB\n", s.presets[(size_t)pr].name, rms(o.L, 48000) - rms(in.L, 48000));
    }
    /* every parameter thrown about while it plays: finite, no DC, silence afterwards */
    { std::mt19937 g(1); std::uniform_real_distribution<float> u(0, 1); auto e = fxMakeEngine(); e->prepare(48000, 128); fx::Host h; h.playing = true;
      auto t = drums(48000, 8); auto v = values();
      for (size_t at = 0, k = 0; at + 128 <= t.L.size(); at += 128, k++) {
          if (k % 5 == 0) { auto i = (size_t)(u(g) * (float)np * 0.999f); const float r = u(g); v[i] = r < 0.15f ? s.params[i].min : r > 0.85f ? s.params[i].max : s.params[i].min + (s.params[i].max - s.params[i].min) * u(g); }
          h.ppq = (double)at / 24000.0; e->process(t.L.data() + at, t.R.data() + at, 128, v.data(), h); }
      CHECK(finite(t, 60), "parameters thrown about: not finite");
      auto q = values(); Take z; z.L.assign(48000 * 6, 0); z.R = z.L; z = run(q, z, 48000, 128, e.get());
      CHECK(rms(z.L, 48000 * 5) < -90, "still sounding five seconds after the input stopped (%.0f dB)", rms(z.L, 48000 * 5)); }
    /* it rings on no longer than it tells the host, whatever is set: a loud sound, then silence */
    { std::vector<std::vector<float>> sets; for (int pr = 0; pr < (int)s.presets.size(); pr++) sets.push_back(values(pr));
      for (size_t i = 0; i < (size_t)np; i++) for (float x : {s.params[i].min, s.params[i].max}) { auto v = values(); v[i] = x; sets.push_back(v); }
      std::mt19937 g(5); std::uniform_real_distribution<float> u(0, 1);
      for (int k = 0; k < 12; k++) { auto v = values(); for (size_t i = 0; i < (size_t)np; i++) { const float r = u(g); v[i] = s.params[i].min + (r < 0.3f ? 0 : r > 0.7f ? 1 : r) * (s.params[i].max - s.params[i].min); } sets.push_back(v); }
      double most = 0, told = 0; const size_t on = 96000;
      for (auto &v : sets) {
          auto e = fxMakeEngine(); e->prepare(48000, 256); told = e->tail(); Take t; t.L.assign(on + (size_t)(48000 * (std::min(told, 60.0) + 3)), 0);
          for (size_t i = 0; i < on; i++) { const double q = (double)i / 48000 * 6.283185307179586; t.L[i] = (float)(0.45 * std::sin(55 * q) + 0.3 * std::sin(440 * q) + 0.2 * std::sin(3000 * q)); }
          t.R = t.L; for (auto &x : t.R) x *= 0.9f;
          t = run(v, t, 48000, 256, e.get()); size_t last = on; for (size_t i = on; i < t.L.size(); i++) if (std::max(std::fabs(t.L[i]), std::fabs(t.R[i])) > 0.001f) last = i;
          most = std::max(most, (double)(last - on) / 48000); }
      std::printf("  rings on for %.2f s at most, tells the host %.0f s\n", most, told); CHECK(most <= told, "rings on for %.2f s, but tells the host %.2f", most, told); }
    /* MIX at zero: the input, delayed by the latency, bit for bit within rounding */
    for (int i = 0; i < np; i++) if (std::string(s.params[(size_t)i].id) == "mix") {
        auto v = values(); v[(size_t)i] = 0; auto e = fxMakeEngine(); e->prepare(48000, 256); auto in = drums(48000, 1), o = run(v, in, 48000, 256, e.get());
        const size_t d = (size_t)e->latency(); double w = 0; for (size_t k = d; k < in.L.size(); k++) w = std::max(w, (double)std::fabs(o.L[k] - in.L[k - d]));
        CHECK(w < 1e-5, "MIX 0 %% is not the dry signal (%.6f)", w); }
    /* the clock: a jittery or a frozen host makes no steps, a jump is a jump */
    { fx::Clock c; fx::Host h; std::mt19937 g(2); std::uniform_real_distribution<double> u(-0.012, 0.012); double worst = 0, off = 0, last = 0;
      for (int k = 0; k < 2000; k++) { const double real = k * 256 / 24000.0; c.begin(h, true, real + u(g), 256, 48000); if (k > 100) { worst = std::max(worst, std::fabs(h.ppq - last)); off = std::max(off, std::fabs(h.ppq - real)); } h.ppq += 256 * h.beats(48000); last = h.ppq; }
      CHECK(worst < 1e-9 && off < 0.012, "clock: steps of %.5f, %.4f off", worst, off);
      const double at = h.ppq; for (int k = 0; k < 50; k++) { c.begin(h, true, 5.0, 256, 48000); h.ppq += 256 * h.beats(48000); } (void)at; CHECK(std::fabs(h.ppq - 5.0 - 50 * 256 / 24000.0) < 1e-6, "clock: a frozen host stops the time");
      c.begin(h, true, 64.0, 256, 48000); CHECK(h.ppq == 64.0, "clock: does not jump along"); }
    /* the question "is it meant to run on when the song is stopped?": only as long as something is heard */
    { fx::Rest r; r.reset(); fx::Host h; Buf z(256, 0.0f), q(256, 0.0f); q[100] = 0.5f; const auto go = [&](const Buf &b, int blocks) { for (int k = 0; k < blocks; k++) for (int at = 0; at < 256;) { const int n = r.before(h, b.data() + at, b.data() + at, 256 - at); h.ppq += n * h.beats(48000); r.after(h, b.data() + at, b.data() + at, n, 48000); at += n; } };
      go(z, 50); CHECK(h.ppq == 0, "rest: runs in silence"); go(q, 1); CHECK(std::fabs(h.ppq - 4096 - 156 / 24000.0) < 1e-9, "rest: the first sound is not the first step"); go(z, 300); CHECK(h.ppq > 4099, "rest: a short pause stops it"); go(q, 1); go(z, 400); CHECK(h.ppq == 0, "rest: does not rest after a bar of silence");
      h.playing = true; h.ppq = 7; go(z, 1000); CHECK(h.ppq > 17, "rest: stops a song that plays"); }
    /* the guard */
    { fx::Guard g; g.prepare(48000); Buf a(512, 0.0f), b(512, 0.0f); a[5] = NAN; g.inBlock(b.data(), b.data(), 512); CHECK(!g.outBlock(a.data(), b.data(), 512) && a[5] == 0, "guard lets NaN through");
      Buf c(512, 3.0f), d(512, 3.0f), q(512, 0.1f); fx::Guard h; h.prepare(48000); h.inBlock(q.data(), q.data(), 512); h.outBlock(c.data(), d.data(), 512); CHECK(c[100] <= 0.967f, "guard: no ceiling");
      Buf e(512, 1.8f), f(512, 1.8f); fx::Guard k; k.prepare(48000); k.inBlock(e.data(), f.data(), 512); k.outBlock(e.data(), f.data(), 512); CHECK(std::fabs(e[100] - 1.8f) < 1e-4f, "guard clips a hot mix that only passes through"); }
    { auto in = drums(48000, 20); auto e = fxMakeEngine(); e->prepare(48000, 256); auto t0 = std::chrono::steady_clock::now(); run(values(), in, 48000, 256, e.get());
      std::printf("  cpu %.2f %% of one core\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 20 * 100); }
    pluginTests();
    std::printf(fails ? "%d FAILED\n" : "all good\n", fails);
    return fails ? 1 : 0;
}

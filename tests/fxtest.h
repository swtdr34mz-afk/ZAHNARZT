/* the checks every effect of the collection has to pass (no JUCE); a plugin's own checks come in tests/plugin_tests.cpp */
#pragma once
#include "FxCore.h"
#include <random>
#include <string>
extern int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; std::printf("FAIL  " __VA_ARGS__); std::printf("\n"); } } while (0)
using Buf = std::vector<float>;
struct Take { Buf L, R; };
Take drums(double sr, double sec);                 /* kick, snare, hats, 120 bpm, peaks near -6 dBFS */
Take sine(double sr, double sec, double hz, double dB);
Take pad(double sr, double sec, float wide = 1); /* a held chord, detuned and different on both sides (0: mono) */
Take run(const std::vector<float> &p, Take t, double sr, int block = 256, fx::Engine *keep = nullptr, double bpm = 120, double jitter = 0); /* jitter: how far (beats) the host's clock is off, another way every block */
Take stopped(const std::vector<float> &p, Take t, double sr, int block = 256);       /* the song stands still (as FxProcessor does it) */
void restCheck(const std::vector<float> &p, const char *name);          /* standing still: silence, then a sound - always the same start of the pattern */
std::vector<float> values(int preset = 0);
double rms(const Buf &b, size_t from = 0, size_t to = 0);
double toneDb(const Buf &b, double hz, double sr, size_t from);   /* the level of one frequency */
void pluginTests();

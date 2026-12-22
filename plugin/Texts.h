/* the tooltips and the short offline manual */
#pragma once
#include "SwtdHelp.h"
static const swtd::TipText kTips[] = {
    { "DEPTH", u8"How much is taken off the peaks." },
    { "SHARPNESS", u8"How narrow a peak must be to count as one. Right: only whistles. Left: broader humps too." },
    { "FOCUS LOW", u8"Nothing is touched below this." },
    { "FOCUS HIGH", u8"Nothing is touched above this." },
    { "DE-ESS", u8"Turns down sharp s sounds, measured against the voice below them." },
    { "ATTACK", u8"How fast the drill comes down." },
    { "RELEASE", u8"How fast it lets go." },
    { "MIX", u8"Dry to wet." },
    { "DISPLAY", u8"Every drill sits on a peak that hurts. The number is how much it takes off." },
    { "PRESET", u8"Click: the list, save and folder. The arrows: the one before, the next." },
    { "PRO", u8"Every control. The same sound, only more knobs." },
};
static const swtd::ManLine kManual[] = {
    { 'P', u8"Finds the resonances that hurt and takes exactly them down.", u8"" },
    { 'H', u8"No pain in 10 seconds", u8"" },
    { 'R', u8"STEP 1", u8"Load it on a harsh track (maker swtdr34mz)." },
    { 'R', u8"STEP 2", u8"Turn DEPTH up until the sharpness is gone, then back a little." },
    { 'R', u8"STEP 3", u8"On a voice, add DE-ESS." },
    { 'H', u8"Good to know", u8"" },
    { 'P', u8"It needs a short look ahead (about 43 ms). Your DAW lines that up by itself; for playing live, switch it off.", u8"" },
    { 'H', u8"Good to know", u8"" },
    { 'P', u8"Right-click a knob for MIDI Learn. Double-click: back to the default. Cmd/Ctrl-click: type a value. Shift while turning: fine.", u8"" },
    { 0, nullptr, nullptr },
};

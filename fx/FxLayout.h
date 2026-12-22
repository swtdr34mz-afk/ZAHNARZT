/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (D4WN COLLECTION) */
/* The one grid of the collection (the same numbers as in the traced case: design/fx-series/minimal/grid.py). Units: the
 * panel is 15 x 8.2, the origin in its middle, y up. Name, window, rings, buttons and tag all end on the same margin. */
#pragma once
#include "FxCore.h"

namespace fx
{
struct Layout {
    static constexpr float W = 15, H = 8.2f, M = 6.55f, HY = 3.30f, WT = 2.66f, WB = -0.46f, KY = -1.96f, LY = -2.91f, TY = -3.45f, G = 0.75f;
    static constexpr float SR = 0.54f, BR = 1.12f;
    static float ring(float r) { return r * 1.27f + (r < 0.8f ? 0.10f : 0.17f); }
    struct Rect { float x, y, w, h; bool round; };      /* centre and size */
    struct Knob { int param; float x, y, r, labelY, labelW; bool big; };
    Rect win{};
    std::vector<Knob> easy, pro;

    explicit Layout(const Spec &s)
    {
        const float bx = M - ring(BR), by = WT - ring(BR), bl = WB + 0.09f, w2 = 2 * M - 2 * ring(BR) - G, hh = WT - WB, cy = (WT + WB) / 2;
        const float l5b = TY - 0.095f, l5w = 5.95f;
        switch (s.lay) {
        case Lay::L1: win = {0, cy, 2 * M, hh, false}; break;
        case Lay::L2: win = {-M + w2 / 2, cy, w2, hh, false}; break;
        case Lay::L4: win = {M - w2 / 2, cy, w2, hh, false}; break;
        case Lay::L3: win = {0, 0, 5.7f, 5.7f, true}; break;
        case Lay::L5: win = {-M + l5w / 2, (WT + l5b) / 2, l5w, WT - l5b, false}; break;
        }
        for (int full = 0; full < 2; full++) {
            auto &out = full ? pro : easy;
            const auto &ks = full ? s.pro : s.easy;
            const int n = (int)ks.size();
            if (s.big >= 0) { const float x = s.lay == Lay::L4 ? -bx : bx; out.push_back({s.big, x, by, BR, bl - by, 3.0f, true}); }
            /* a full row spreads over the whole width, its knobs a little smaller: air between the rings */
            const float sr = n >= 8 ? 0.46f : n == 7 ? 0.50f : SR, e = M - ring(sr);
            for (int i = 0; i < n; i++) {
                Knob k{ks[(size_t)i], 0, KY, sr, LY - KY, 2.4f, false};
                if (s.lay == Lay::L3) {
                    if (n <= 4) { k.r = 0.74f; k.x = i < 2 ? -(M - ring(k.r)) : M - ring(k.r); k.y = i % 2 ? -1.25f : 1.55f; k.labelY = -1.34f; }
                    else {      /* eight: two columns on each side */
                        const int col = i / 2; const float e3 = e, in = e3 - 1.85f;
                        k.x = col == 0 ? -e3 : col == 1 ? -in : col == 2 ? in : e3; k.y = i % 2 ? -1.25f : 1.55f; k.labelY = LY - KY; k.labelW = 1.75f;
                    }
                } else if (s.lay == Lay::L5) {
                    const float a = -M + l5w + G; const int cols = n > 6 ? 4 : n > 4 ? 3 : 2;
                    k.r = n > 6 ? 0.46f : n > 4 ? SR : 0.70f;
                    const float x0 = a + ring(k.r), x1 = M - ring(k.r);
                    k.x = x0 + (x1 - x0) * (float)(i % cols) / (float)(cols - 1); k.y = i / cols ? (n > 4 ? -1.30f : -1.45f) : WT - ring(k.r) - (n > 4 ? 0.1f : 0.0f);
                    k.labelY = n > 4 ? LY - KY : -1.20f;
                    if (s.steps >= 0) { if (n <= 4) { k.r = 0.58f; k.labelY = -1.02f; k.x = i % 2 ? M - ring(k.r) : a + ring(k.r); } k.y = i / cols ? (n > 4 ? -0.35f : -0.42f) : WT - ring(k.r); } k.labelW = n > 6 ? 1.58f : n > 4 ? 2.1f : 2.4f;
                } else {
                    const float x0 = s.lay == Lay::L4 && n <= 5 ? -bx : -e, x1 = s.lay == Lay::L2 && n <= 5 ? bx : e;
                    k.x = n > 1 ? x0 + (x1 - x0) * (float)i / (float)(n - 1) : 0;
                    if (n > 1) k.labelW = std::min(3.0f, (x1 - x0) / (float)(n - 1) - 0.14f);
                }
                out.push_back(k);
            }
        }
    }
};
} // namespace fx

/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (D4WN COLLECTION) */
/* The display behind the glass: every plugin draws its own picture with this (plugin/Display.cpp), in units of a
 * hundredth of the display's height; the glow, the lines of the tube and the dark corners come by themselves. */
#pragma once
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include "FxCore.h"

namespace fx
{
struct Fonts {                              /* the collection's typeface, decoded once */
    juce::Typeface::Ptr medium, semi, bold;
    Fonts();
    static juce::Font of(const juce::Typeface::Ptr &t, float h) { return juce::Font(juce::FontOptions(t).withHeight(h)); }
};

class Canvas
{
public:
    juce::Graphics &g;
    float A;                                /* the width (the height is 100) */
    const Fonts &fonts;
    juce::Colour a, hi;                     /* the plugin's light, and its bright core */
    void line(float x0, float y0, float x1, float y1, float w, juce::Colour c) { g.setColour(c); g.drawLine(x0, y0, x1, y1, w); }
    void fill(const juce::Path &p, juce::Colour c) { g.setColour(c); g.fillPath(p); }
    void stroke(const juce::Path &p, float w, juce::Colour c) { g.setColour(c); g.strokePath(p, juce::PathStrokeType(w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
    void rect(float x, float y, float w, float h, juce::Colour c) { g.setColour(c); g.fillRect(juce::Rectangle<float>(x, y, w, h)); }
    void dot(float x, float y, float r, juce::Colour c) { g.setColour(c); g.fillEllipse(x - r, y - r, 2 * r, 2 * r); }
    /* al 0: x is the left end, 0.5 the middle, 1 the right end; y: the baseline */
    void text(const juce::String &t, float x, float y, float size, juce::Colour c, float al = 0.0f, bool semi = false);
};
/* what a display may read */
struct View {
    const Spec &spec;
    std::function<float(int)> meter, value; /* the engine's m[i]; a parameter in its unit */
    double time;                            /* seconds since the window opened */
    float dt;
};
/* one layer of the picture: glow 0 = none */
using Layer = std::function<void(std::function<void(Canvas &)>, float glow)>;
} // namespace fx

/* every plugin's own (plugin/Display.cpp): called about 30 times a second while something moves */
struct FxDisplay {
    virtual ~FxDisplay() = default;
    virtual bool advance(const fx::View &) = 0;                   /* false: nothing changed, no new picture needed */
    virtual void draw(const fx::View &, const fx::Layer &) = 0;
    /* the mouse on the glass, in the picture's units; edit(param, value 0..1, 0 begin / 1 move / 2 end) moves a parameter */
    virtual void mouse(const juce::MouseEvent &, float, float, int) {}
    virtual float lamp(int) const { return 0; }                   /* the bulbs round the glass (0..1) */
    std::function<void(int, float, int)> edit;
};
std::unique_ptr<FxDisplay> fxMakeDisplay();

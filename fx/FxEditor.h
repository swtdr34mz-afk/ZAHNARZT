/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (D4WN COLLECTION) */
/* The panel of the collection: one grid for all (FxLayout.h), the traced case and knobs as pictures (res/), the light
 * rings, the lettering and the display drawn live. PRO swaps the few knobs for all of them. */
#pragma once
#include "FxCanvas.h"
#include "FxLayout.h"
#include "FxProcessor.h"
#include "SwtdHelp.h"
#include "SwtdPicture.h"

struct FxPictures {                         /* decoded once, kept while the plugin is loaded (never in a static) */
    juce::Image panel, tag;
    std::vector<juce::Image> big, small;
    fx::Fonts fonts;
    FxPictures();
};

class FxEditor;
class FxKnob : public juce::Component
{
public:
    FxKnob(FxEditor &, int param, juce::String label, float radius, float labelY);
    ~FxKnob() override;
    void paint(juce::Graphics &) override;
    bool hitTest(int, int) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    void poll(double now);
    juce::RangedAudioParameter *parameter() const { return prm; }
    void place(float unit, float cx, float cy, float labelWidth);
    const int index;
    const juce::String label;

private:
    void set(float v01);
    FxEditor &ed;
    juce::RangedAudioParameter *prm;
    const float R, labelY;                  /* units; the label's middle below the centre */
    float u = 1, v = -1, startV = 0, lastY = 0;
    double shownUntil = 0;
    bool open = false, showValue = false;
    juce::Image light;                      /* the ring's glow, made anew only when it changes */
    int lightFor = -1;
};

class FxWindow : public juce::Component     /* the display behind the glass */
{
public:
    explicit FxWindow(FxEditor &);
    void paint(juce::Graphics &) override;
    bool hitTest(int, int) override;
    void mouseDown(const juce::MouseEvent &e) override { send(e, 0); }
    void mouseDrag(const juce::MouseEvent &e) override { send(e, 1); }
    void mouseUp(const juce::MouseEvent &e) override { send(e, 2); }
    float lamp(int i) const { return pic->lamp(i); }
    bool tick(double now, bool force);
    void render(float pixels);
private:
    void send(const juce::MouseEvent &, int);
    juce::Path glass() const;
    FxEditor &ed;
    std::unique_ptr<FxDisplay> pic = fxMakeDisplay();
    juce::Image frame, pane;
    std::vector<unsigned char> keep;
    double last = 0;
};

class FxEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FxEditor(FxProcessor &);
    ~FxEditor() override;
    void paint(juce::Graphics &) override;
    void resized() override;
    void setScaleFactor(float) override;
    void refresh();                         /* everything brought up to date at once (also for the pictures) */
    void setPro(bool);
    void presetMenu();
    void stepPreset(int);

    static constexpr int W = 1100, H = 601; /* 100 % */
    FxProcessor &proc;
    std::shared_ptr<FxPictures> pics;
    const fx::Layout grid;
    const juce::Colour accent;
    unsigned idle = 0;                      /* ticks without audio */
    double born = juce::Time::getMillisecondCounterHiRes() * 0.001;

private:
    void timerCallback() override;
    void buildKnobs();
    void extras();
    void askName();
    struct Look : juce::LookAndFeel_V4 { Look(); void drawCornerResizer(juce::Graphics &, int, int, bool, bool) override; };
    struct Pill; struct PresetBar; struct Step; struct Bulbs;
    struct Help : swtd::HelpButton { using HelpButton::HelpButton; juce::Colour acc; void paint(juce::Graphics &) override; };
    struct Kofi : swtd::KofiButton { juce::Colour acc; void paint(juce::Graphics &) override; };
    Look look;
    FxWindow window;
    std::vector<std::unique_ptr<FxKnob>> knobs;
    std::vector<std::unique_ptr<Step>> steps;
    std::unique_ptr<Bulbs> bulbs;
    std::unique_ptr<Pill> pro;
    std::unique_ptr<PresetBar> presets;
    Help help{juce::String(fxSpec().slug)};
    Kofi kofi;
    swtd::Tips tips;
    swtd::ValueEntry values{this, tips};
    juce::Image bg;
    swtd::Settle settle;
    swtd::SoftWindow softWindow{*this};      /* Windows: drawn in software (SwtdPicture.h) */
    std::unique_ptr<juce::AlertWindow> dialog;
    std::unique_ptr<juce::FileChooser> chooser;
    unsigned seen = 0;
    bool ready = false, built = false;      /* built: the knobs that stand there now are PRO's */
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FxEditor)
};

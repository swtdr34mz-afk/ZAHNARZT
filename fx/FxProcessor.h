/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (D4WN COLLECTION) */
/* The plugin around an fx::Engine, the same for the whole collection: parameters, programs (INIT, the SIGNATURE
 * sounds, then your own files in Documents/swtdr34mz/<NAME>/Presets), state, MIDI learn, bypass with the right delay. */
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "FxCore.h"
#include "SwtdMidiLearn.h"

class FxProcessor : public juce::AudioProcessor, public swtd::MidiLearnHost
{
public:
    FxProcessor();
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void reset() override { wantReset = true; }
    bool isBusesLayoutSupported(const BusesLayout &) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    void processBlockBypassed(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return spec.file; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return engine->tail(); }

    int getNumPrograms() override { return programCount(); }
    int programCount() const { return (int)spec.presets.size() + (int)user.size(); }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int) override;
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &) override;
    void setStateInformation(const void *, int) override;

    static juce::File presetFolder();
    void loadUserPresets();
    bool writePreset(const juce::String &name);
    double beat() const { return host.ppq; }        /* (for the tests) */
    bool edited() const;                    /* the knobs no longer stand where the program put them */

    juce::RangedAudioParameter *param(int i) const { return params[(size_t)i]; }
    swtd::MidiLearn &getMidiLearn() override { return midiLearn; }

    const fx::Spec &spec = fxSpec();
    std::unique_ptr<fx::Engine> engine = fxMakeEngine();
    struct User { juce::String name; std::vector<float> v; };
    std::vector<User> user;
    std::vector<juce::String> userCategories;
    juce::AudioProcessorValueTreeState apvts;
    swtd::MidiLearn midiLearn;
    std::atomic<float> uiScale{0.8f};
    std::atomic<bool> uiScaleSet{false}, uiPro{false};
    std::shared_ptr<void> uiKeep;           /* the decoded pictures, kept while the plugin is loaded */
    std::atomic<unsigned> blocks{0};        /* counts while audio runs (the display sleeps when it doesn't) */

private:
    void run(juce::AudioBuffer<float> &, bool bypassed);
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    std::vector<juce::RangedAudioParameter *> params;
    std::vector<std::atomic<float> *> raw;
    std::vector<float> now;
    fx::Guard guard;
    fx::Delay dry[2];
    juce::AudioBuffer<float> spare;
    fx::Host host;
    struct Keys {                           /* the MIDI keys held, the newest last (a fixed list: juce::Array gives memory back when it shrinks) */
        int n = 0, k[32] = {};
        void drop(int note) { int m = 0; for (int i = 0; i < n; i++) if (k[i] != note) k[m++] = k[i]; n = m; }
        void add(int note) { drop(note); if (n < 32) k[n++] = note; }
    } keys;
    fx::Clock clock; fx::Rest rest;
    fx::Turn thru, wake;                    /* thru 0: the effect, 1: the delayed input (20 ms between them) */
    bool wakeDry = false, wasBypassed = false;
    double lastRun = 0;                     /* when audio last came by: some hosts simply stop calling what is switched off */
    int program = 0, maxBlock = 512, hit = -1;
    std::atomic<bool> wantReset{false};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FxProcessor)
};

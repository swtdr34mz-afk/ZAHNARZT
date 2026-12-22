/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (D4WN COLLECTION) */
#include "FxProcessor.h"
#include "SwtdFolder.h"
#include "SwtdPresets.h"

juce::AudioProcessorValueTreeState::ParameterLayout FxProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (auto &d : fxSpec().params) {
        const juce::ParameterID id{d.id, 1};
        if (d.unit == fx::Unit::Choice) {
            juce::StringArray names;
            for (int k = 0; k <= (int)d.max; k++) names.add(d.names[k]);
            l.add(std::make_unique<juce::AudioParameterChoice>(id, d.name, names, (int)d.def));
            continue;
        }
        juce::NormalisableRange<float> r(d.min, d.max);
        if (d.centre != 0.0f && d.centre > d.min && d.centre < d.max) r.setSkewForCentre(d.centre);
        const fx::Param *p = &d;
        l.add(std::make_unique<juce::AudioParameterFloat>(id, d.name, r, d.def,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction([p](float v, int) { char t[40]; fx::valueText(*p, v, t, sizeof t); return juce::String::fromUTF8(t); })
                .withValueFromStringFunction([p](const juce::String &s) {
                    if (p->offText && s.trim().equalsIgnoreCase(p->offText)) return p->min;
                    float v = s.retainCharacters("0123456789.,-+").replaceCharacter(',', '.').getFloatValue();
                    const auto low = s.toLowerCase();
                    if (p->unit == fx::Unit::Pct) v *= 0.01f;
                    if (p->unit == fx::Unit::Hz && low.containsChar('k')) v *= 1000.0f;
                    if (p->unit == fx::Unit::Ms && low.containsChar('s') && !low.contains("ms")) v *= 1000.0f;
                    return juce::jlimit(p->min, p->max, v);
                })));
    }
    return l;
}

FxProcessor::FxProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "FX", layout())
{
    for (auto &d : spec.params) {
        params.push_back(apvts.getParameter(d.id));
        raw.push_back(apvts.getRawParameterValue(d.id));
        now.push_back(d.def);
    }
    loadUserPresets();
}

/* ----------------------------------------------------------------------------------- programs --- */
juce::File FxProcessor::presetFolder() { return swtd::folder::of(fxSpec().file).getChildFile("Presets"); }

void FxProcessor::loadUserPresets()
{
    user.clear();
    userCategories.clear();
    for (auto &f : swtd::presets::files(presetFolder(), "*.d4fx"))
        if (auto xml = juce::XmlDocument::parse(f)) {
            if (!xml->hasTagName("D4FX") || xml->getStringAttribute("plugin") != spec.slug) continue;
            User u;
            u.name = xml->getStringAttribute("name", f.getFileNameWithoutExtension());
            for (auto &d : spec.params) u.v.push_back(juce::jlimit(d.min, d.max, (float)xml->getDoubleAttribute(d.id, d.def)));
            user.push_back(std::move(u));
            userCategories.push_back(swtd::presets::categoryOf(f, presetFolder()));
        }
}

bool FxProcessor::writePreset(const juce::String &name)
{
    const auto clean = name.trim().toUpperCase().substring(0, 20);
    if (clean.isEmpty()) return false;
    juce::XmlElement xml("D4FX");
    xml.setAttribute("plugin", spec.slug);
    xml.setAttribute("name", clean);
    for (size_t i = 0; i < spec.params.size(); i++) xml.setAttribute(spec.params[i].id, (double)raw[i]->load());
    presetFolder().createDirectory();
    if (!xml.writeTo(presetFolder().getChildFile(juce::File::createLegalFileName(clean) + ".d4fx"))) return false;
    loadUserPresets();
    for (size_t i = 0; i < user.size(); i++)
        if (user[i].name == clean) program = (int)(spec.presets.size() + i);
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
    return true;
}

static std::vector<float> programValues(const FxProcessor &p, int index)
{
    std::vector<float> v(p.spec.params.size());
    const int f = (int)p.spec.presets.size();
    if (index >= f && index - f < (int)p.user.size()) return p.user[(size_t)(index - f)].v;
    fx::presetValues(p.spec, index, v.data());
    return v;
}
void FxProcessor::setCurrentProgram(int index)
{
    if (index < 0 || index >= programCount()) return;
    program = index;
    const auto v = programValues(*this, index);
    for (size_t i = 0; i < params.size(); i++) params[i]->setValueNotifyingHost(params[i]->convertTo0to1(v[i]));
}
bool FxProcessor::edited() const
{
    const auto v = programValues(*this, program);
    for (size_t i = 0; i < params.size(); i++)
        if (std::abs(params[i]->convertTo0to1(v[i]) - params[i]->getValue()) > 0.002f) return true;
    return false;
}
const juce::String FxProcessor::getProgramName(int i)
{
    const int f = (int)spec.presets.size();
    if (i >= 0 && i < f) return spec.presets[(size_t)i].name;
    return i >= f && i < programCount() ? user[(size_t)(i - f)].name : juce::String();
}

/* -------------------------------------------------------------------------------------- audio --- */
bool FxProcessor::isBusesLayoutSupported(const BusesLayout &l) const
{
    const auto o = l.getMainOutputChannelSet(), i = l.getMainInputChannelSet();
    return (o == juce::AudioChannelSet::stereo() && (i == o || i == juce::AudioChannelSet::mono())) || (o == juce::AudioChannelSet::mono() && i == o);
}
void FxProcessor::prepareToPlay(double sr, int block)
{
    maxBlock = juce::jmax(16, block);
    engine->prepare(sr, maxBlock);
    setLatencySamples(engine->latency());
    guard.prepare(sr);
    for (auto &d : dry) d.prepare(engine->latency());
    spare.setSize(4, maxBlock);
    thru.prepare(sr, 20); wake.prepare(sr, 5); thru.t = 0; wake.t = 1; lastRun = 0;
    host = {}; clock.reset();
    keys.clearQuick();
    keys.ensureStorageAllocated(40);
}
void FxProcessor::processBlock(juce::AudioBuffer<float> &b, juce::MidiBuffer &midi)
{
    hit = -1;
    for (const auto e : midi) {
        const auto m = e.getMessage();
        midiLearn.handle(m, *this, false);
        if (m.isNoteOn()) { hit = e.samplePosition; keys.removeFirstMatchingValue(m.getNoteNumber()); if (keys.size() < 32) keys.add(m.getNoteNumber()); }
        if (m.isNoteOff()) keys.removeFirstMatchingValue(m.getNoteNumber());
        if (m.isAllNotesOff() || m.isAllSoundOff()) keys.clearQuick();
    }
    host.note = keys.isEmpty() ? -1 : keys.getLast();
    midi.clear();
    run(b, false);
}
void FxProcessor::processBlockBypassed(juce::AudioBuffer<float> &b, juce::MidiBuffer &midi) { midi.clear(); run(b, true); }

void FxProcessor::run(juce::AudioBuffer<float> &b, bool bypassed)
{
    juce::ScopedNoDenormals nd;
    const int total = b.getNumSamples(), chans = b.getNumChannels();
    if (total == 0 || chans == 0 || spare.getNumSamples() == 0) return;
    for (size_t i = 0; i < raw.size(); i++) now[i] = raw[i]->load();
    bool playing = false; double ppq = 0;
    if (auto *ph = getPlayHead())
        if (auto pos = ph->getPosition()) {
            if (auto v = pos->getBpm()) if (*v > 1.0) host.bpm = *v;
            if (auto v = pos->getPpqPosition()) { ppq = *v; playing = pos->getIsPlaying(); }
        }
    clock.begin(host, playing, ppq, total, getSampleRate());
    /* a fresh start in the middle of a sound - the host asked for one or prepared it anew (many do when an effect is switched
     * on), or it did not call for a while: nothing old comes out, the effect fades in over the input, and what it records begins softly */
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    const bool asked = wantReset.exchange(false), gap = lastRun <= 0 || (!isNonRealtime() && nowMs - lastRun > 150.0 + 4000.0 * total / getSampleRate());
    if (asked || gap) {
        /* (the delayed input goes on only if it was kept running: bypassed, but called) */
        const bool old = gap || !wasBypassed; engine->reset(); if (old) for (auto &d : dry) d.reset();
        if (b.getMagnitude(0, juce::jmin(32, total)) > 3.0e-4f) { thru.t = 1; wake.t = 0; wakeDry = old && engine->latency() > 0; }
    }
    wasBypassed = bypassed;
    lastRun = nowMs;
    const bool monoIn = getTotalNumInputChannels() < 2;
    for (int at = 0; at < total;) {
        const int n = juce::jmin(maxBlock, total - at);
        float *L = b.getWritePointer(0, at), *R = chans > 1 ? b.getWritePointer(1, at) : spare.getWritePointer(2);
        if (monoIn) std::copy(L, L + n, R);
        float *dl = spare.getWritePointer(0), *dr = spare.getWritePointer(1);
        for (int i = 0; i < n; i++) {
            const float w = wake.t < 1 ? wake(true) : 1.0f, d = wakeDry ? w : 1.0f;
            dl[i] = dry[0](L[i] * d); dr[i] = dry[1](R[i] * d); L[i] *= w; R[i] *= w;
        }
        guard.inBlock(L, R, n);
        host.hitAt = hit >= at && hit < at + n ? hit - at : -1;
        engine->process(L, R, n, now.data(), host);
        if (!guard.outBlock(L, R, n, engine->top())) engine->reset();
        if (bypassed || thru.t > 0)
            for (int i = 0; i < n; i++) { const float w = thru(bypassed); L[i] += w * (dl[i] - L[i]); R[i] += w * (dr[i] - R[i]); }
        host.ppq += n * host.beats(getSampleRate());   /* (free running when the host stands still) */
        at += n;
    }
    for (int c = 2; c < chans; c++) b.clear(c, 0, total);
    blocks++;
}

/* -------------------------------------------------------------------------------------- state --- */
void FxProcessor::getStateInformation(juce::MemoryBlock &d)
{
    auto s = apvts.copyState();
    s.setProperty("program", program, nullptr);
    s.setProperty("programName", getProgramName(program), nullptr);
    s.setProperty("uiScale", uiScale.load(), nullptr);
    s.setProperty("uiScaleSet", uiScaleSet.load(), nullptr);
    s.setProperty("uiPro", uiPro.load(), nullptr);
    midiLearn.save(s, *this);
    if (auto x = s.createXml()) copyXmlToBinary(*x, d);
}
void FxProcessor::setStateInformation(const void *data, int size)
{
    auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName(apvts.state.getType())) return;
    auto s = juce::ValueTree::fromXml(*xml);
    program = juce::jlimit(0, programCount() - 1, (int)s.getProperty("program", 0));
    const auto want = s.getProperty("programName").toString();
    if (want.isNotEmpty() && getProgramName(program) != want) {
        program = 0;
        for (int i = 0; i < programCount(); i++) if (getProgramName(i) == want) { program = i; break; }
    }
    uiScale = juce::jlimit(0.3f, 3.0f, (float)s.getProperty("uiScale", 0.8f));
    uiScaleSet = (bool)s.getProperty("uiScaleSet", false);
    uiPro = (bool)s.getProperty("uiPro", false);
    midiLearn.load(s, *this);
    apvts.replaceState(s);
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new FxProcessor(); }

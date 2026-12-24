/* A picture of the editor without a window, after the plugin was driven as by a host; and the checks of the panel:
 * every control answers inside its own edge, right clicks change nothing, state goes out and in.
 *   FxShot out.png [scale] [program] [pro 0/1] */
#include "FxEditor.h"
/* switched off and on in the middle of a held chord - by the host's bypass, and by a host that just stops calling: no edge
 * louder than what the effect does by itself */
/* the song stands still: the steps run while something is heard and rest after a bar of silence */
static int resting()
{
    FxProcessor p; p.setPlayConfigDetails(2, 2, 48000, 512); p.prepareToPlay(48000, 512); juce::AudioBuffer<float> b(2, 512); juce::MidiBuffer m; double at[4] = {};
    for (int part = 0; part < 4; part++) for (int k = 0; k < 400; k++) { for (int i = 0; i < 512; i++) for (int c = 0; c < 2; c++) b.setSample(c, i, part & 1 ? 0.2f * std::sin(0.05f * (float)i) : 0.0f); p.processBlock(b, m); at[part] = p.beat(); }
    const bool ok = at[0] == 0 && at[1] > 4096 && at[3] > 4096 && std::abs(at[3] - at[1]) < 1e-6; std::printf("%sstanding still: %.2f, %.2f, %.2f, %.2f\n", ok ? "" : "FAIL ", at[0], at[1], at[2], at[3]); return ok ? 0 : 1;
}
static int switching(int program)
{
    FxProcessor p; p.setPlayConfigDetails(2, 2, 48000, 512); p.prepareToPlay(48000, 512); p.setCurrentProgram(program);
    juce::AudioBuffer<float> b(2, 512); juce::MidiBuffer m; double t = 0, calm = 0, edge = 0, level = 0; fx::Biquad h[4]; for (int k = 0; k < 4; k++) h[k].hp(8000, k & 1 ? 1.31 : 0.54, 48000);
    const int late = p.getLatencySamples();
    for (int k = 0; k < 420; k++) {
        const int part = k % 60; const bool off = part >= 30, gap = late == 0 && k >= 240;
        for (int i = 0; i < 512; i++, t += 6.283185307179586 / 48000) for (int c = 0; c < 2; c++) { double x = 0; for (double f : {130.81, 164.81, 196.0, 246.94}) for (int o = 1; o < 7; o++) x += std::sin(f * o * (c ? 1.001 : 0.999) * t + f * c * o) / o / o; b.setSample(c, i, (float)(0.09 * x * juce::jmin(1.0, t * 2))); }
        if (!gap && part == 0 && k > 0 && late == 0) { if ((k / 60) % 2 == 1) p.reset(); else p.prepareToPlay(48000, 512); }        /* (as many hosts do when an effect is switched on) */
        if (gap && off) { if (part == 30) juce::Thread::sleep(260); }        /* (the input goes past it) */
        else if (off && !gap) p.processBlockBypassed(b, m);
        else p.processBlock(b, m);
        double top = 0; for (int i = 0; i < 512; i++) { float x = b.getSample(0, i); level += x * x; for (auto &f : h) x = f(x); top = juce::jmax(top, (double)std::abs(x)); }
        if (k < 30) continue;
        const bool near = gap ? part < 6 : part % 30 < 6;       /* (a hard switch off by the host itself is the host's) */
        if (gap && part >= 30 && part < 34) continue;
        (near ? edge : calm) = juce::jmax(near ? edge : calm, top);
    }
    level = std::sqrt(level / (420 * 512)); const double e = 20 * std::log10(edge / level + 1e-9), q = 20 * std::log10(calm / level + 1e-9);
    const bool ok = e < juce::jmax(-52.0, q + 4); std::printf("%sswitching: %.0f dB (the effect alone %.0f)\n", ok ? "" : "FAIL ", e, q);
    return ok ? 0 : 1;
}
int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    int bad = 0;
    for (int k = 0; k < 4; k++) bad += switching(k);
    bad += resting();
    FxProcessor p;
    p.setPlayConfigDetails(2, 2, 48000, 512);
    p.prepareToPlay(48000, 512);
    p.setCurrentProgram(argc > 3 ? std::atoi(argv[3]) : 0);
    p.uiPro = argc > 4 && std::atoi(argv[4]) != 0;
    juce::AudioBuffer<float> b(2, 512);
    juce::Random r(3);
    double t = 0;
    const auto play = [&](int blocks) {
        for (int k = 0; k < blocks; k++) {
            for (int i = 0; i < 512; i++, t += 1 / 48000.0) {
                const double s = std::fmod(t, 0.5);
                const float x = (float)(0.6 * std::sin(6.28 * (50 * s + 6 * (1 - std::exp(-s * 30)))) * std::exp(-s * 7) + 0.12 * std::sin(6.2831 * 220 * t) + 0.08 * std::sin(6.2831 * 1330 * t)) + (r.nextFloat() - 0.5f) * 0.12f;
                b.setSample(0, i, x); b.setSample(1, i, x * 0.9f);
            }
            juce::MidiBuffer m;
            p.processBlock(b, m);
        }
    };
    play(210);
    juce::MemoryBlock st;
    p.getStateInformation(st);
    { FxProcessor q; q.setStateInformation(st.getData(), (int)st.getSize());
      for (size_t i = 0; i < p.spec.params.size(); i++) if (std::abs(q.param((int)i)->getValue() - p.param((int)i)->getValue()) > 1e-4f) { bad++; std::printf("FAIL state: %s %f %f\n", p.spec.params[i].id, (double)q.param((int)i)->getValue(), (double)p.param((int)i)->getValue()); } }
    std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
    std::printf("first window %d x %d\n", ed->getWidth(), ed->getHeight());
    if (ed->getWidth() > FxEditor::W) { bad++; std::printf("FAIL first window larger than 100 %%\n"); }
    ed->setVisible(true);
    ed->setSize(FxEditor::W, FxEditor::H);
    auto *e = dynamic_cast<FxEditor *>(ed.get());
    for (int i = 0; i < 24; i++) { play(3); e->refresh(); }
    /* just inside every edge of a control the click must reach that control, and no control may lie outside */
    for (auto *c : ed->getChildren()) {
        if (!c->isVisible() || c->getTitle().isEmpty()) continue;
        if (!ed->getLocalBounds().contains(c->getBounds().reduced(c->getWidth() / 5, c->getHeight() / 5))) { bad++; std::printf("FAIL outside: %s\n", c->getTitle().toRawUTF8()); }
        const auto m = c->getBounds().getCentre();
        for (auto d : {juce::Point<int>(1, 0), {-1, 0}, {0, 1}, {0, -1}}) {
            juce::Point<int> last = m;
            for (auto q = m; c->getBounds().contains(q) && c->hitTest(q.x - c->getX(), q.y - c->getY()); q += d) last = q;
            last -= d * 2;
            if (ed->getComponentAt(last) != c) { bad++; std::printf("FAIL edge: %s\n", c->getTitle().toRawUTF8()); }
        }
    }
    { const auto knobs = [&] { int n = 0; for (auto *c : ed->getChildren()) n += dynamic_cast<FxKnob *>(c) != nullptr; return n; };
      const bool pro = p.uiPro; const auto say = [&](bool ok, const char *what) { if (!ok) { bad++; std::printf("FAIL %s\n", what); } };
      if (p.getTailLengthSeconds() != p.engine->tail() || !(p.getTailLengthSeconds() > 0)) say(false, "the host is not told how long it rings on");
      e->setPro(false); const int few = knobs(); e->setPro(true); const int all = knobs(); e->setPro(false);
      FxProcessor q; q.uiPro = true; juce::MemoryBlock other; q.getStateInformation(other); p.setStateInformation(other.getData(), (int)other.getSize()); e->refresh(); say(knobs() == all && all >= few, "a state loaded with PRO on, the window open: its knobs follow");
      struct Count : juce::AudioProcessorParameter::Listener { int on = 0; void parameterValueChanged(int, float) override {} void parameterGestureChanged(int, bool s) override { on += s ? 1 : -1; } } n;
      FxKnob *k = nullptr; for (auto *c : ed->getChildren()) if (!k) k = dynamic_cast<FxKnob *>(c);
      k->parameter()->addListener(&n); auto *prm = k->parameter(); swtd::gestureTouch(k, prm); const int open = n.on; e->setPro(false); say(open == 1 && n.on == 0, "PRO pressed right after the wheel: the automation is let go"); prm->removeListener(&n);
      p.setStateInformation(st.getData(), (int)st.getSize()); e->setPro(pro); }
    const float s = argc > 2 ? (float)std::atof(argv[2]) : 1;
    auto im = ed->createComponentSnapshot(ed->getLocalBounds(), false, s);
    juce::File f(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "shot.png"));
    f.deleteFile();
    juce::FileOutputStream o(f);
    juce::PNGImageFormat().writeImageToStream(im, o);
    { const double a = juce::Time::getMillisecondCounterHiRes(); for (int i = 0; i < 60; i++) { play(1); e->refresh(); ed->createComponentSnapshot(ed->getLocalBounds()); } std::printf("a frame of everything: %.1f ms\n", (juce::Time::getMillisecondCounterHiRes() - a) / 60); }
    std::printf(bad ? "%d FAILED\n" : "panel ok\n", bad);
    return bad ? 1 : 0;
}

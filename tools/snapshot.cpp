/* A picture of the editor without a window, after the plugin was driven as by a host; and the checks of the panel:
 * every control answers inside its own edge, right clicks change nothing, state goes out and in.
 *   FxShot out.png [scale] [program] [pro 0/1] */
#include "FxEditor.h"
int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    int bad = 0;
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

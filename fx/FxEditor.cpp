/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (D4WN COLLECTION) */
#include "FxEditor.h"
#include "BinaryData.h"
#include "SwtdGesture.h"
#include "SwtdPresets.h"
#include "Texts.h"
#include "WindowMath.h"
#include "WindowSize.h"

namespace
{
const juce::Colour INK(0xffd9d8d2), DIM(0xff9b9b97), GREY(0xff9ea3a8);
constexpr float NAME_H = 0.50f, CAP_H = 0.225f, BIGCAP_H = 0.245f, SUB_H = 0.195f;     /* letter heights, units */
constexpr float SWEEP = 0.75f * fx::PI;                                                /* the knob: -135 .. +135 degrees */

/* a soft blur, in place (three boxes); 4 bytes per pixel. Whole rows at once: the display does this for every picture */
void blur(juce::Image &im, int r)
{
    r = juce::jmin(r, 60);
    if (r < 1) return;
    using u16 = juce::uint16;
    juce::Image::BitmapData d(im, juce::Image::BitmapData::readWrite);
    jassert(d.pixelStride == 4);
    const int w = d.width, h = d.height, n4 = w * 4;
    const unsigned k = (unsigned)(2 * r + 1), half = k / 2, inv = (65536u + k - 1) / k;          /* (x / k) */
    std::vector<unsigned char> tmp((size_t)n4 * (size_t)h);
    std::vector<u16> sum((size_t)n4);
    const auto row = [&](int y) { return tmp.data() + (size_t)y * (size_t)n4; };
    for (int pass = 0; pass < 3; pass++) {
        for (int y = 0; y < h; y++) {
            auto *o = d.getLinePointer(y), *t = row(y);
            unsigned s[4] = {};
            for (int i = 0; i < juce::jmin(r, w); i++) for (int c = 0; c < 4; c++) s[c] += o[i * 4 + c];
            for (int i = 0; i < w; i++) {
                if (i + r < w) for (int c = 0; c < 4; c++) s[c] += o[(i + r) * 4 + c];
                for (int c = 0; c < 4; c++) t[i * 4 + c] = (unsigned char)(((s[c] + half) * inv) >> 16);
                if (i - r >= 0) for (int c = 0; c < 4; c++) s[c] -= o[(i - r) * 4 + c];
            }
        }
        std::fill(sum.begin(), sum.end(), (u16)0);
        auto *s = sum.data();
        const auto add = [&](int y) { const auto *q = row(y); for (int x = 0; x < n4; x++) s[x] = (u16)(s[x] + q[x]); };
        for (int y = 0; y < juce::jmin(r, h); y++) add(y);
        for (int y = 0; y < h; y++) {
            if (y + r < h) add(y + r);
            auto *o = d.getLinePointer(y);
            for (int x = 0; x < n4; x++) o[x] = (unsigned char)(((unsigned)(u16)(s[x] + half) * inv) >> 16);
            if (y - r >= 0) { const auto *q = row(y - r); for (int x = 0; x < n4; x++) s[x] = (u16)(s[x] - q[x]); }
        }
    }
}
juce::Image softImage(int w, int h) { return juce::Image(juce::Image::ARGB, juce::jmax(1, w), juce::jmax(1, h), true, juce::SoftwareImageType()); }
void textAt(juce::Graphics &g, const juce::Font &f, const juce::String &t, float cx, float cy, float maxW, juce::Colour c)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText(f, t, 0, 0);
    auto b = ga.getBoundingBox(0, -1, true);
    const float w = juce::jmax(1.0f, b.getWidth()), k = juce::jmin(1.0f, maxW / w);
    g.setColour(c);
    ga.draw(g, juce::AffineTransform::translation(-b.getX() - w * 0.5f, f.getAscent() * 0.35f).scaled(k, 1.0f).translated(cx, cy));
}
float pixelScale(juce::Graphics &g) { return juce::jlimit(0.25f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor()); }
juce::Image res(const char *name)
{
    int n = 0;
    if (auto *d = BinaryData::getNamedResource(name, n)) return juce::ImageFileFormat::loadFrom(d, (size_t)n);
    return {};
}
juce::Typeface::Ptr face(const char *name)
{
    int n = 0;
    auto *d = BinaryData::getNamedResource(name, n);
    return juce::Typeface::createSystemTypefaceFor(d, (size_t)n);
}
} // namespace

fx::Fonts::Fonts() : medium(face("ChakraPetchMedium_ttf")), semi(face("ChakraPetchSemiBold_ttf")), bold(face("ChakraPetchBold_ttf")) {}
void fx::Canvas::text(const juce::String &t, float x, float y, float size, juce::Colour c, float al, bool isSemi)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText(Fonts::of(isSemi ? fonts.semi : fonts.medium, size), t, 0, 0);
    const float w = ga.getBoundingBox(0, -1, true).getWidth();
    g.setColour(c);
    ga.draw(g, juce::AffineTransform::translation(x - w * al, y));
}
FxPictures::FxPictures() : panel(res("panel_jpg")), tag(res("tag_png"))
{
    for (int i = 0; i < 6; i++) big.push_back(res(("big" + juce::String(i) + "_png").toRawUTF8()));
    for (int i = 0; i < 8; i++) small.push_back(res(("small" + juce::String(i) + "_png").toRawUTF8()));
}

/* ================================================================================ the knob === */
FxKnob::FxKnob(FxEditor &e, int p, juce::String l, float radius, float ly)
    : index(p), label(std::move(l)), ed(e), prm(e.proc.param(p)), R(radius), labelY(ly) { setTitle(label); setRepaintsOnMouseActivity(false); }

FxKnob::~FxKnob() { swtd::gestureEnd(prm); }     /* (PRO pressed right after the wheel) */

void FxKnob::place(float unit, float cx, float cy, float labelW)
{
    u = unit;
    const float half = juce::jmax(fx::Layout::ring(R) + 0.42f, labelW * 0.5f), up = fx::Layout::ring(R) + 0.42f, down = juce::jmax(up, -labelY + 0.2f);
    /* symmetrical round the centre, so the centre is simply the middle */
    const float v2 = juce::jmax(up, down);
    setBounds(juce::Rectangle<float>(2 * half * u, 2 * v2 * u).withCentre({(cx + 7.5f) * u, (4.1f - cy) * u}).getSmallestIntegerContainer());
    lightFor = -1;
}
bool FxKnob::hitTest(int x, int y) { return getLocalBounds().toFloat().getCentre().getDistanceFrom({(float)x, (float)y}) < R * 1.25f * u; }

void FxKnob::paint(juce::Graphics &g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const float a = -SWEEP + 2 * SWEEP * juce::jlimit(0.0f, 1.0f, v);
    const bool big = R > 0.8f;
    const auto &spec = ed.proc.spec.params[(size_t)index];
    /* the ring: lit up to the value, from the middle for a control with plus and minus */
    const int n = big ? 41 : 25;
    const bool both = spec.min < 0 && std::abs(spec.min + spec.max) < 0.01f;
    const float r0 = R * 1.27f * u, r1 = fx::Layout::ring(R) * u;
    juce::Path on, off;
    int code = 0;
    for (int i = 0; i < n; i++) {
        const float t = (float)i / (float)(n - 1);
        const bool lit = both ? (v >= 0.5f ? t >= 0.499f && t <= v + 0.001f : t <= 0.501f && t >= v - 0.001f) || i == n / 2 : t <= v + 0.001f;
        const float m = -SWEEP + 2 * SWEEP * t, w = 2 * SWEEP * (r0 + r1) * 0.5f / (float)n * 0.33f;
        juce::Path s;
        s.addRectangle(-w, -r1, 2 * w, r1 - r0);
        (lit ? on : off).addPath(s, juce::AffineTransform::rotation(m).translated(c));
        code = code * 3 + (lit ? 1 : 2) + i;
    }
    g.setColour(ed.accent.withMultipliedBrightness(0.13f).withMultipliedSaturation(0.8f));
    g.fillPath(off);
    /* the knob itself: turned as a whole (its flutes repeat, so a few pictures are enough) */
    auto &pics = big ? ed.pics->big : ed.pics->small;
    const float period = 2 * fx::PI / (big ? 27.0f : 21.0f);
    float ph = std::fmod(a / period, 1.0f);
    if (ph < 0) ph += 1;
    const auto &im = pics[(size_t)((int)(ph * (float)pics.size() + 0.5f) % (int)pics.size())];
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImage(im, juce::Rectangle<float>(3.1f * R * u, 3.1f * R * u).withCentre(c), juce::RectanglePlacement::stretchToFit);
    /* the pointer */
    {
        const float w = (0.055f + 0.02f * R) * u, l = 0.52f * R * u;
        juce::Path p;
        p.addRoundedRectangle(-w * 0.5f, -0.60f * R * u - l * 0.5f, w, l, w * 0.12f);
        g.setColour(juce::Colour(0xffe9e6dd));
        g.fillPath(p, juce::AffineTransform::rotation(a).translated(c));
    }
    g.setColour(ed.accent.interpolatedWith(juce::Colours::white, 0.12f));
    g.fillPath(on);
    /* the light it throws on the panel and into the flutes */
    const float q = 4.0f;
    if (code != lightFor || !light.isValid()) {
        lightFor = code;
        light = softImage((int)((float)getWidth() / q) + 1, (int)((float)getHeight() / q) + 1);
        {
            juce::Graphics lg(light);
            lg.addTransform(juce::AffineTransform::scale(1 / q));
            lg.setColour(ed.accent);
            lg.fillPath(on);
        }
        blur(light, juce::jmax(1, juce::roundToInt(0.045f * u / q * 1.4f)));
    }
    g.setOpacity(0.7f);
    g.drawImageTransformed(light, juce::AffineTransform::scale(q));
    g.setOpacity(1.0f);
    /* the name; its value while it is in the hand */
    const auto f = fx::Fonts::of(ed.pics->fonts.bold, (big ? BIGCAP_H : CAP_H) * u);
    textAt(g, f, showValue ? prm->getCurrentValueAsText() : label, c.x, c.y - labelY * u, (float)getWidth(), showValue ? ed.accent.interpolatedWith(juce::Colours::white, 0.25f) : INK);
}
void FxKnob::poll(double now)
{
    const float x = prm->getValue();
    const bool sv = now < shownUntil || open;
    if (x != v || sv != showValue) { v = x; showValue = sv; repaint(); }
}
void FxKnob::set(float x)
{
    x = juce::jlimit(0.0f, 1.0f, x);
    if (prm->isDiscrete()) x = prm->convertTo0to1(prm->convertFrom0to1(x));
    if (x != prm->getValue()) prm->setValueNotifyingHost(x);
    shownUntil = juce::Time::getMillisecondCounterHiRes() * 0.001 + 1.1;
}
void FxKnob::mouseDown(const juce::MouseEvent &e)
{
    if (swtd::MidiLearn::showMenu(*this, e, prm)) return;
    if (e.mods.isCommandDown() || e.mods.isCtrlDown()) return;      /* (typing a value: ValueEntry) */
    open = true;
    startV = prm->getValue();
    lastY = e.position.y - e.position.x;
    swtd::gestureBegin(prm);
}
void FxKnob::mouseDrag(const juce::MouseEvent &e)
{
    if (!open) return;
    const float at = e.position.y - e.position.x;
    startV = juce::jlimit(0.0f, 1.0f, startV + (lastY - at) / (e.mods.isShiftDown() ? 1400.0f : 260.0f));
    lastY = at;
    set(startV);
}
void FxKnob::mouseUp(const juce::MouseEvent &)
{
    if (!open) return;
    open = false;
    swtd::gestureEnd(prm);
}
void FxKnob::mouseDoubleClick(const juce::MouseEvent &e)
{
    if (e.mods.isPopupMenu() || e.mods.isCommandDown()) return;
    swtd::gestureBegin(prm);
    set(prm->getDefaultValue());
    startV = prm->getValue();
    swtd::gestureEnd(prm);
}
void FxKnob::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w)
{
    if (prm->isDiscrete()) {
        const int k = swtd::wheelSteps(this, w), n = prm->getNumSteps();
        if (k == 0) return;
        swtd::gestureTouch(this, prm);
        set(prm->getValue() + (float)k / (float)juce::jmax(1, n - 1));
        return;
    }
    if (w.isInertial) return;
    swtd::gestureTouch(this, prm);
    set(prm->getValue() + (w.isSmooth ? w.deltaY * 0.25f : (w.deltaY > 0 ? 0.02f : -0.02f)));
}

/* ============================================================================= the display === */
FxWindow::FxWindow(FxEditor &e) : ed(e)
{
    setTitle("Display");
    pic->edit = [this](int i, float v, int what) {
        auto *p = ed.proc.param(i);
        if (what == 0) swtd::gestureBegin(p);
        if (what < 2) p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v));
        else swtd::gestureEnd(p);
    };
}
juce::Path FxWindow::glass() const
{
    const auto r = getLocalBounds().toFloat();
    juce::Path p;
    if (ed.grid.win.round) { p.addEllipse(r); return p; }
    const float u = r.getWidth() / (ed.grid.win.w - 0.10f), a = 0.38f * u, b = 0.12f * u;   /* the case's cut corners */
    p.startNewSubPath(r.getRight() - a, r.getY()); p.lineTo(r.getX() + b, r.getY()); p.lineTo(r.getX(), r.getY() + b);
    p.lineTo(r.getX(), r.getBottom() - a); p.lineTo(r.getX() + a, r.getBottom()); p.lineTo(r.getRight() - b, r.getBottom());
    p.lineTo(r.getRight(), r.getBottom() - b); p.lineTo(r.getRight(), r.getY() + a); p.closeSubPath();
    return p;
}
bool FxWindow::hitTest(int x, int y) { return glass().contains((float)x, (float)y); }
void FxWindow::send(const juce::MouseEvent &e, int what) { const float k = 100.0f / (float)juce::jmax(1, getHeight()); pic->mouse(e, e.position.x * k, e.position.y * k, what); }

static fx::View viewOf(FxEditor &ed, double now, float dt)
{
    return {ed.proc.spec,
            [&ed](int i) { return ed.idle > 6 ? 0.0f : ed.proc.engine->m[(size_t)i].load(); },
            [&ed](int i) { return ed.proc.param(i)->convertFrom0to1(ed.proc.param(i)->getValue()); }, now - ed.born, dt};
}
bool FxWindow::tick(double now, bool force)
{
    const float dt = (float)juce::jlimit(0.0, 0.2, now - last);
    last = now;
    if (!pic->advance(viewOf(ed, now, dt)) && !force) return false;
    frame = {};
    repaint();
    return true;
}
void FxWindow::render(float px)
{
    const int w = juce::jmax(8, juce::roundToInt((float)getWidth() * px)), h = juce::jmax(8, juce::roundToInt((float)getHeight() * px));
    const float k = (float)h / 100.0f, A = (float)w / k;
    frame = juce::Image(juce::Image::ARGB, w, h, false, juce::SoftwareImageType());
    const auto acc = ed.accent, hi = acc.getHue() < 0.06f ? acc.interpolatedWith(juce::Colour(0xffffe2b0), 0.50f) : acc.interpolatedWith(juce::Colours::white, 0.55f);   /* (red goes to a warm white, not to pink) */
    {
        juce::Graphics g(frame);
        g.setGradientFill({juce::Colour(0xff050506), 0, 0, juce::Colour(0xff08080a).interpolatedWith(acc, 0.09f), 0, (float)h, false});
        g.fillAll();
    }
    const int Q = 4, gw = w / Q + 2, gh = h / Q + 2;
    std::vector<float> glow((size_t)(gw * gh * 4), 0.0f);      /* (in the pixels' own order of bytes) */
    fx::Layer layer = [&](std::function<void(fx::Canvas &)> f, float amount) {
        {
            juce::Graphics g(frame);
            g.addTransform(juce::AffineTransform::scale(k));
            fx::Canvas c{g, A, ed.pics->fonts, acc, hi};
            f(c);
        }
        if (amount <= 0) return;
        auto small = softImage(gw, gh);
        {
            juce::Graphics g(small);
            g.addTransform(juce::AffineTransform::scale(k / Q));
            fx::Canvas c{g, A, ed.pics->fonts, acc, hi};
            f(c);
        }
        const float s = k / Q;
        blur(small, juce::jmax(1, juce::roundToInt(1.6f * s)));
        auto wide = small.createCopy();
        blur(wide, juce::jmax(1, juce::roundToInt(7.0f * s)));
        const juce::Image::BitmapData a(small, juce::Image::BitmapData::readOnly), b(wide, juce::Image::BitmapData::readOnly);
        const float part = amount / 255.0f;
        for (int y = 0; y < gh; y++) {
            const auto *p = a.getLinePointer(y), *q = b.getLinePointer(y);
            float *o = &glow[(size_t)(y * gw * 4)];
            for (int i = 0; i < gw * 4; i++) o[i] = 1 - (1 - o[i]) * (1 - juce::jmin(1.0f, ((float)p[i] * 0.55f + (float)q[i] * 0.3f) * part));
        }
    };
    pic->draw(viewOf(ed, last, 0), layer);
    /* what lies over it, worked out once per size: the tube's lines and darker corners, the pane (a lamp far off to the
     * left, soft; the frame's shadow along the top) and the glass's outline. keep: how much of the picture is left; pane: what
     * is added */
    if (keep.size() != (size_t)(w * h * 4)) {
        keep.assign((size_t)(w * h * 4), 0);
        const float W = (float)getWidth(), H = (float)getHeight(), pitch = juce::jmax(2.0f, 0.95f * k);
        const auto p = glass();
        const auto fit = juce::AffineTransform::scale((float)w / W, (float)h / H);
        auto shape = softImage(w, h);
        pane = softImage(w, h);
        { juce::Graphics g(shape); g.addTransform(fit); g.setColour(juce::Colours::white); g.fillPath(p); }
        {
            juce::Graphics g(pane);
            g.addTransform(fit);
            juce::ColourGradient l(juce::Colours::white.withAlpha(0.055f), W * 0.10f, -H * 0.15f, juce::Colours::transparentWhite, W * 0.45f, H * 0.75f, false);
            g.setGradientFill(l);
            g.fillAll();
            g.setGradientFill({juce::Colours::black.withAlpha(0.5f), 0, 0, juce::Colours::transparentBlack, 0, H * 0.06f, false});
            g.fillAll();
            g.setColour(juce::Colours::black.withAlpha(0.65f));
            g.strokePath(p, juce::PathStrokeType(H * 0.012f));
        }
        juce::Image::BitmapData sh(shape, juce::Image::BitmapData::readOnly), pn(pane, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                const float dx = ((float)x / (float)w - 0.5f) * 1.7f, dy = ((float)y / (float)h - 0.5f) * 1.7f;
                const float v = (1 - 0.38f * juce::jlimit(0.0f, 1.0f, std::sqrt(dx * dx + dy * dy) - 0.45f)) * (pitch >= 2.5f ? 0.92f + 0.08f * std::cos((float)y / pitch * 2 * fx::PI) : 0.95f);
                const auto *in = (const juce::PixelARGB *)sh.getPixelPointer(x, y);
                auto *o = (juce::PixelARGB *)pn.getPixelPointer(x, y);
                const float cov = (float)in->getAlpha() / 255.0f, left = v * cov * (255.0f - (float)o->getAlpha());
                const auto t = [cov](juce::uint8 b) { return (juce::uint8)((float)b * cov + 0.5f); };
                const auto rest = (juce::uint8)(left + 0.5f);
                ((juce::PixelARGB *)&keep[(size_t)((y * w + x) * 4)])->setARGB(in->getAlpha(), rest, rest, rest);
                o->setARGB(0, t(o->getRed()), t(o->getGreen()), t(o->getBlue()));
            }
    }
    /* the glow enlarged and laid over the picture, then the tube and the pane */
    juce::Image::BitmapData d(frame, juce::Image::BitmapData::readWrite), pn(pane, juce::Image::BitmapData::readOnly);
    std::vector<float> line((size_t)(gw * 4)), wide((size_t)(w * 4 + 16));
    float *const l = line.data(), *const o = wide.data();
    for (int y = 0; y < h; y++) {
        const float gy = juce::jmax(0.0f, ((float)y + 0.5f) / Q - 0.5f); const int y0 = (int)gy; const float fy = gy - (float)y0;
        const float *r0 = &glow[(size_t)(y0 * gw * 4)], *r1 = r0 + gw * 4;
        for (int i = 0; i < gw * 4; i++) l[i] = r0[i] + (r1[i] - r0[i]) * fy;
        for (int x = 0; x < 2; x++) for (int j = 0; j < 4; j++) o[x * 4 + j] = l[j];
        for (int x0 = 0, x = 2; x < w; x0++, x += Q) {          /* (every cell of the glow is Q = 4 pixels wide) */
            const float *q = l + x0 * 4;
            float *t = o + x * 4;
            for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) t[i * 4 + j] = q[j] + (q[4 + j] - q[j]) * (0.125f + 0.25f * (float)i);
        }
        auto *p = d.getLinePointer(y);
        const unsigned char *m = &keep[(size_t)(y * w * 4)], *add = pn.getLinePointer(y);
        for (int i = 0; i < w * 4; i++) p[i] = (unsigned char)(int)((255.0f - (float)(255 - p[i]) * (1.0f - o[i])) * (float)m[i] * (1.0f / 255.0f) + (float)add[i]);
    }
}
void FxWindow::paint(juce::Graphics &g)
{
    if (!frame.isValid()) render(juce::jmin(1.6f, pixelScale(g)));
    g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
    g.drawImage(frame, getLocalBounds().toFloat());
}

/* ========================================================================== the small parts === */
struct FxEditor::Pill : juce::Component {
    FxEditor &ed; bool over = false;
    explicit Pill(FxEditor &e) : ed(e) { setTitle("PRO"); setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void paint(juce::Graphics &g) override
    {
        const auto r = getLocalBounds().toFloat().reduced(1.5f);
        const bool on = ed.proc.uiPro;
        const float w = r.getHeight() * 0.08f;
        if (on) { g.setColour(ed.accent); g.fillRoundedRectangle(r, r.getHeight() * 0.5f); }
        else { g.setColour(over ? ed.accent : GREY.withAlpha(0.8f)); g.drawRoundedRectangle(r.reduced(w * 0.5f), r.getHeight() * 0.5f, w); }
        textAt(g, fx::Fonts::of(ed.pics->fonts.bold, r.getHeight() * 0.72f), "PRO", r.getCentreX(), r.getCentreY(), r.getWidth(), on ? juce::Colour(0xff0d0d0f) : over ? ed.accent : GREY.brighter(0.15f));
    }
    void mouseEnter(const juce::MouseEvent &) override { over = true; repaint(); }
    void mouseExit(const juce::MouseEvent &) override { over = false; repaint(); }
    void mouseUp(const juce::MouseEvent &e) override { if (contains(e.getPosition()) && !e.mods.isPopupMenu()) ed.setPro(!ed.proc.uiPro); }
};
/* one of the sixteen steps: a click switches it, dragging paints on over the others */
struct FxEditor::Step : juce::Component {
    FxEditor &ed; const int n; juce::RangedAudioParameter *prm; bool on = false, here = false, paintTo = false, held = false;
    Step(FxEditor &e, int i) : ed(e), n(i), prm(e.proc.param(e.proc.spec.steps + i)) { setTitle("STEP " + juce::String(i + 1)); setRepaintsOnMouseActivity(false); }
    juce::Rectangle<float> key() const { return getLocalBounds().toFloat().withSizeKeepingCentre((float)getWidth() * 0.62f, (float)getHeight() * 0.62f); }
    bool hitTest(int x, int y) override { return key().contains((float)x, (float)y); }
    void paint(juce::Graphics &g) override
    {
        const auto r = key(); const float c = r.getWidth() * 0.13f, b = on ? 1.0f : 0.0f;
        if (on || here) for (int i = 5; i > 0; i--) { g.setColour((here ? juce::Colours::white : ed.accent).withAlpha(0.045f)); g.fillRoundedRectangle(r.expanded(r.getWidth() * 0.055f * (float)i), c + (float)i); }
        g.setColour(juce::Colours::black.withAlpha(0.6f)); g.fillRoundedRectangle(r.expanded(1.2f).translated(0, 0.8f), c);
        const auto col = here ? ed.accent.interpolatedWith(juce::Colours::white, on ? 0.75f : 0.25f) : on ? ed.accent : ed.accent.withMultipliedBrightness(0.17f).withMultipliedSaturation(0.7f);
        juce::ColourGradient f(col.interpolatedWith(juce::Colours::white, 0.12f * b), r.getCentreX(), r.getCentreY(), col.withMultipliedBrightness(0.78f), r.getX(), r.getY(), true); g.setGradientFill(f); g.fillRoundedRectangle(r, c);
        g.setColour(juce::Colours::white.withAlpha(0.10f + 0.18f * b)); g.drawLine(r.getX() + c, r.getY() + 0.8f, r.getRight() - c, r.getY() + 0.8f, 0.9f);
    }
    void poll(int now) { const bool o = prm->getValue() > 0.5f, h = now == n; if (o != on || h != here) { on = o; here = h; repaint(); } }
    void put(bool v) { if ((prm->getValue() > 0.5f) == v) return; swtd::gestureBegin(prm); prm->setValueNotifyingHost(v ? 1.0f : 0.0f); swtd::gestureEnd(prm); }
    void mouseDown(const juce::MouseEvent &e) override { held = !swtd::MidiLearn::showMenu(*this, e, prm); if (held) { paintTo = prm->getValue() < 0.5f; put(paintTo); } }
    void mouseDrag(const juce::MouseEvent &e) override { if (!held) return; const auto p = e.getEventRelativeTo(&ed).getPosition(); for (auto &s : ed.steps) if (s->getBounds().contains(p.x, s->getBounds().getCentreY())) s->put(paintTo); }
};
/* the bulbs of the merry-go-round, round the glass */
struct FxEditor::Bulbs : juce::Component {
    FxEditor &ed; static constexpr int N = 28; float v[N] = {};
    explicit Bulbs(FxEditor &e) : ed(e) { setInterceptsMouseClicks(false, false); }
    void poll() { bool any = false; for (int i = 0; i < N; i++) { const float x = ed.window.lamp(i); if (std::abs(x - v[i]) > 0.02f) { v[i] = x; any = true; } } if (any) repaint(); }
    void paint(juce::Graphics &g) override
    {
        const float u = (float)getWidth() / 7.4f; const auto c = getLocalBounds().toFloat().getCentre();
        for (int i = 0; i < N; i++) {
            const float t = 2 * fx::PI * (float)i / N; const juce::Point<float> p(c.x + 3.25f * u * std::cos(t), c.y - 3.25f * u * std::sin(t));
            const auto dot = [&](juce::Point<float> q, float r) { return juce::Rectangle<float>(2 * r * u, 2 * r * u).withCentre(q); };
            g.setGradientFill({ed.accent.withAlpha(0.5f * v[i]), p, ed.accent.withAlpha(0.0f), p.translated(0.32f * u, 0), true}); g.fillEllipse(dot(p, 0.32f));
            g.setColour(juce::Colour(0xff08080a)); g.fillEllipse(dot(p.translated(0, 0.02f * u), 0.115f)); g.setColour(juce::Colour(0xff3a3d42)); g.fillEllipse(dot(p, 0.10f));
            const auto on = ed.accent.withMultipliedBrightness(0.25f).interpolatedWith(ed.accent.interpolatedWith(juce::Colours::white, 0.45f), v[i]);
            g.setGradientFill({on.brighter(0.25f), p.translated(-0.02f * u, -0.03f * u), on.withMultipliedBrightness(0.6f), p.translated(0.08f * u, 0.08f * u), true}); g.fillEllipse(dot(p, 0.078f));
            g.setColour(juce::Colours::white.withAlpha(0.55f)); g.fillEllipse(dot(p.translated(-0.028f * u, -0.03f * u), 0.014f));
        }
    }
};
/* < NAME >: the arrows step, the name opens the list */
struct FxEditor::PresetBar : juce::Component {
    FxEditor &ed; int over = 0; juce::String shown;
    explicit PresetBar(FxEditor &e) : ed(e) { setTitle("Preset"); setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    int zone(float x) const { const float h = (float)getHeight() * 1.2f; return x < h ? -1 : x > (float)getWidth() - h ? 1 : 2; }
    void paint(juce::Graphics &g) override
    {
        const auto r = getLocalBounds().toFloat();
        const float h = r.getHeight(), s = h * 0.17f;
        for (int d : {-1, 1}) {
            const float x = d < 0 ? h * 0.6f : r.getWidth() - h * 0.6f, y = r.getCentreY();
            juce::Path p; p.startNewSubPath(x - (float)d * s * 0.6f, y - s); p.lineTo(x + (float)d * s * 0.6f, y); p.lineTo(x - (float)d * s * 0.6f, y + s);
            g.setColour(over == d ? ed.accent : GREY.withAlpha(0.8f));
            g.strokePath(p, juce::PathStrokeType(h * 0.075f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
        }
        textAt(g, fx::Fonts::of(ed.pics->fonts.semi, h * 0.72f), shown, r.getCentreX(), r.getCentreY(), r.getWidth() - h * 2.6f, over == 2 ? ed.accent : INK);
    }
    void poll() { auto n = ed.proc.getProgramName(ed.proc.getCurrentProgram()) + (ed.proc.edited() ? " *" : ""); if (n != shown) { shown = n; repaint(); } }
    void mouseMove(const juce::MouseEvent &e) override { const int z = zone(e.position.x); if (z != over) { over = z; repaint(); } }
    void mouseExit(const juce::MouseEvent &) override { over = 0; repaint(); }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!contains(e.getPosition())) return;
        const int z = zone(e.position.x);
        if (z == 2 || e.mods.isPopupMenu()) ed.presetMenu(); else ed.stepPreset(z);
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override { if (const int k = swtd::wheelSteps(this, w)) ed.stepPreset(-k); }
};
void FxEditor::Help::paint(juce::Graphics &g)
{
    const auto r = getLocalBounds().toFloat().reduced(1.5f);
    const auto c = isMouseOver() ? acc : GREY;
    g.setColour(c.withAlpha(0.85f)); g.drawEllipse(r.reduced(0.5f), r.getHeight() * 0.08f);
    if (auto *e = findParentComponentOfClass<FxEditor>()) textAt(g, fx::Fonts::of(e->pics->fonts.bold, r.getHeight() * 0.88f), "?", r.getCentreX(), r.getCentreY(), 99, c);
}
void FxEditor::Kofi::paint(juce::Graphics &g)
{
    const auto r = getLocalBounds().toFloat().reduced(1.5f);
    const auto c = isMouseOver() ? acc : GREY;
    const float d = r.getHeight();
    g.setColour(c.withAlpha(0.85f)); g.drawEllipse(r.reduced(0.5f), d * 0.08f);
    const auto o = r.getCentre().translated(-d * 0.035f, 0);
    juce::Path cup; cup.addRoundedRectangle(o.x - d * 0.22f, o.y - d * 0.15f, d * 0.36f, d * 0.32f, d * 0.08f, d * 0.08f, false, false, true, true);
    juce::Path ear; ear.addCentredArc(o.x + d * 0.14f, o.y - d * 0.015f, d * 0.11f, d * 0.095f, 0, 0.1f, 3.04f, true);
    g.setColour(c); g.fillPath(cup); g.strokePath(ear, juce::PathStrokeType(d * 0.055f));
}
FxEditor::Look::Look()
{
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff121316));
    setColour(juce::PopupMenu::textColourId, INK);
    setColour(juce::PopupMenu::headerTextColourId, DIM);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(fxSpec().accent));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colour(0xff0d0d0f));
    setColour(juce::AlertWindow::backgroundColourId, juce::Colour(0xff121316));
    setColour(juce::AlertWindow::textColourId, INK);
    setColour(juce::AlertWindow::outlineColourId, juce::Colour(0xff34373c));
    setColour(juce::TextButton::buttonColourId, juce::Colour(0xff24272b));
}

/* three quiet dots instead of the bright stripes in the corner */
void FxEditor::Look::drawCornerResizer(juce::Graphics &g, int w, int h, bool over, bool)
{
    g.setColour(over ? juce::Colour(fxSpec().accent) : GREY.withAlpha(0.35f));
    const float d = (float)juce::jmin(w, h) / 9.0f;
    for (int i = 0; i < 3; i++) g.fillEllipse((float)w - d * (3 + 1.9f * (float)i), (float)h - d * (3 + 1.9f * (float)(2 - i)), d, d);
}

/* =============================================================================== the editor === */
static std::shared_ptr<FxPictures> pictures(FxProcessor &p)
{
    if (!p.uiKeep) p.uiKeep = std::make_shared<FxPictures>();
    return std::static_pointer_cast<FxPictures>(p.uiKeep);
}
FxEditor::FxEditor(FxProcessor &p)
    : AudioProcessorEditor(&p), proc(p), pics(pictures(p)), grid(p.spec), accent(p.spec.accent), window(*this), tips(this, p.spec.slug, kTips)
{
    setLookAndFeel(&look);
    setOpaque(true);
    if (p.spec.bulbs) { bulbs = std::make_unique<Bulbs>(*this); addAndMakeVisible(*bulbs); }
    addAndMakeVisible(window);
    if (p.spec.steps >= 0) for (int i = 0; i < 16; i++) { steps.push_back(std::make_unique<Step>(*this, i)); addAndMakeVisible(*steps.back()); }
    pro = std::make_unique<Pill>(*this);
    presets = std::make_unique<PresetBar>(*this);
    addAndMakeVisible(*pro);
    pro->setVisible(p.spec.pro.size() > p.spec.easy.size());
    addAndMakeVisible(*presets);
    help.acc = kofi.acc = accent;
    help.withManual(kManual, juce::String::fromUTF8(p.spec.name));
    addAndMakeVisible(help);
    addAndMakeVisible(kofi);
    tips.setFinder([](juce::Component &c, juce::Point<int>) -> swtd::Found {
        if (auto *k = dynamic_cast<FxKnob *>(&c)) return {k->parameter(), k->label};
        if (dynamic_cast<FxWindow *>(&c)) return {nullptr, "DISPLAY"};
        if (auto *k = dynamic_cast<Step *>(&c)) return {k->prm, "STEP"};
        if (dynamic_cast<PresetBar *>(&c)) return {nullptr, "PRESET"};
        if (dynamic_cast<Pill *>(&c)) return {nullptr, "PRO"};
        return {};
    });
    buildKnobs();
    auto area = juce::Rectangle<int>(0, 0, 1920, 1080);
    if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) area = d->userArea;
    const auto sc = winmath::start(W, H, area.getWidth(), area.getHeight(), p.uiScaleSet, (double)p.uiScale.load(), winsize::last("D4WN-COLLECTION", -1.0));
    setResizable(true, true);
    setResizeLimits((int)(W * 0.4), (int)(H * 0.4), (int)(W * juce::jmax(0.4, sc.most)), (int)(H * juce::jmax(0.4, sc.most)));
    getConstrainer()->setFixedAspectRatio((double)W / H);
    ready = true;
    setSize((int)std::lround(W * sc.start), (int)std::lround(H * sc.start));
    swtd::fitToScreen(*this);
    refresh();
    startTimerHz(30);
}
FxEditor::~FxEditor() { stopTimer(); knobs.clear(); steps.clear(); setLookAndFeel(nullptr); }

void FxEditor::buildKnobs()
{
    knobs.clear(); built = proc.uiPro;
    for (auto &k : proc.uiPro ? grid.pro : grid.easy) {
        const auto text = k.big ? juce::String::fromUTF8(proc.spec.bigLabel) : juce::String(proc.spec.params[(size_t)k.param].name).toUpperCase();
        knobs.push_back(std::make_unique<FxKnob>(*this, k.param, text, k.r, k.labelY));
        addAndMakeVisible(*knobs.back());
    }
}
void FxEditor::setPro(bool on)
{
    proc.uiPro = on;
    buildKnobs();
    resized();
    pro->repaint();
    refresh();
}
void FxEditor::refresh()
{
    if (built != proc.uiPro) { setPro(proc.uiPro); return; }
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    for (auto &k : knobs) k->poll(now);
    extras();
    presets->poll();
    window.tick(now, true);
}
void FxEditor::timerCallback()
{
    if (!isShowing()) return;
    if (built != proc.uiPro) setPro(proc.uiPro);     /* (the host loaded another state while the window is open) */
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const unsigned b = proc.blocks;
    idle = b == seen ? idle + 1 : 0;
    seen = b;
    for (auto &k : knobs) k->poll(now);
    extras();
    presets->poll();
    window.tick(now, false);
}
void FxEditor::extras()
{
    /* (meter 127 of a plugin with steps: the step playing + 1) */
    for (auto &s : steps) s->poll(idle > 6 ? -1 : (int)proc.engine->m[127].load() - 1);
    if (bulbs) bulbs->poll();
}
void FxEditor::setScaleFactor(float s) { AudioProcessorEditor::setScaleFactor(s); swtd::fitToScreen(*this); }
void FxEditor::resized()
{
    if (!pro) return;
    const float u = (float)getWidth() / 15.0f;
    const auto at = [u](float x, float y, float w, float h) { return juce::Rectangle<float>(w * u, h * u).withCentre({(x + 7.5f) * u, (4.1f - y) * u}); };
    const auto &w = grid.win;
    window.setBounds(at(w.x, w.y, w.w - 0.10f, w.h - 0.10f).toNearestInt());
    const auto &ks = proc.uiPro ? grid.pro : grid.easy;
    for (size_t i = 0; i < knobs.size(); i++) knobs[i]->place(u, ks[i].x, ks[i].y, ks[i].labelW);
    for (int i = 0; i < (int)steps.size(); i++) { const float a = -6.55f + 5.95f + 0.75f; steps[(size_t)i]->setBounds(at(a + 0.165f + (float)i * (6.55f - a - 0.33f) / 15, -2.36f, 0.395f, 0.62f).getSmallestIntegerContainer()); }
    if (bulbs) bulbs->setBounds(at(w.x, w.y, 7.4f, 7.4f).toNearestInt());
    const float y = fx::Layout::HY;
    kofi.setBounds(at(6.55f - 0.145f, y, 0.30f, 0.30f).toNearestInt());
    help.setBounds(at(6.55f - 0.625f, y, 0.30f, 0.30f).toNearestInt());
    pro->setBounds(at(6.55f - 1.375f, y, 0.66f, 0.30f).toNearestInt());
    presets->setBounds(at(pro->isVisible() ? 3.20f : 3.95f, y, 2.9f, 0.30f).toNearestInt());
    if (!ready) return;
    proc.uiScale = (float)getWidth() / (float)W;
    proc.uiScaleSet = true;
    winsize::remember("D4WN-COLLECTION", (double)getWidth() / W);
}
void FxEditor::paint(juce::Graphics &g)
{
    const float px = pixelScale(g);
    const int w = juce::roundToInt((float)getWidth() * px), h = juce::roundToInt((float)getHeight() * px);
    if (settle.due(bg.isNull(), (float)bg.getWidth(), (float)w, [this] { repaint(); })) {      /* (while the window is resized only stretched) */
        bg = juce::Image(juce::Image::RGB, juce::jmax(1, w), juce::jmax(1, h), true, juce::SoftwareImageType());
        juce::Graphics b(bg);
        const float u = (float)w / 15.0f;
        const auto X = [u](float x) { return (x + 7.5f) * u; };
        const auto Y = [u](float y) { return (4.1f - y) * u; };
        /* (halved first: a plain resize to less than half would skip pixels) */
        auto p = pics->panel;
        while (p.getWidth() > 2 * w) p = p.rescaled(p.getWidth() / 2, p.getHeight() / 2, juce::Graphics::highResamplingQuality);
        b.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        b.drawImage(p, juce::Rectangle<float>(0, 0, (float)w, (float)h));
        /* the name, one letter lit; what it is beside it */
        const auto nf = fx::Fonts::of(pics->fonts.bold, NAME_H * u);
        const auto name = juce::String::fromUTF8(proc.spec.name);
        float x = X(-fx::Layout::M) - 0.035f * u;
        const float base = Y(fx::Layout::HY) + nf.getAscent() * 0.355f;
        for (int i = 0; i < name.length(); i++) {
            juce::GlyphArrangement ga;
            ga.addLineOfText(nf, name.substring(i, i + 1), x, base);
            if (i == proc.spec.neon) {
                auto glow = softImage(w / 2, (int)(1.4f * u / 2));
                { juce::Graphics lg(glow); lg.addTransform(juce::AffineTransform::scale(0.5f)); lg.setColour(accent); ga.draw(lg); }
                blur(glow, juce::jmax(1, juce::roundToInt(0.05f * u)));
                b.setOpacity(0.9f); b.drawImageTransformed(glow, juce::AffineTransform::scale(2.0f)); b.setOpacity(1.0f);
                b.setColour(accent.interpolatedWith(juce::Colours::white, 0.22f));
            } else b.setColour(INK);
            ga.draw(b);
            x += juce::GlyphArrangement::getStringWidth(nf, name.substring(i, i + 1)) + 0.055f * u;
        }
        b.setFont(fx::Fonts::of(pics->fonts.semi, SUB_H * u));
        b.setColour(DIM);
        b.drawSingleLineText(proc.spec.sub, juce::roundToInt(x + 0.24f * u), juce::roundToInt(base));
        /* the maker's tag */
        const float tw = 1.62f * u, th = tw * (float)pics->tag.getHeight() / (float)juce::jmax(1, pics->tag.getWidth());
        b.setOpacity(0.6f);
        b.drawImage(pics->tag, juce::Rectangle<float>(X(fx::Layout::M) - tw, Y(fx::Layout::TY) - th * 0.5f, tw, th));
    }
    g.drawImage(bg, getLocalBounds().toFloat());
}

/* ================================================================================ presets === */
void FxEditor::stepPreset(int d)
{
    const int n = proc.programCount();
    proc.setCurrentProgram((proc.getCurrentProgram() + d + n) % n);
}
void FxEditor::presetMenu()
{
    proc.loadUserPresets();
    juce::PopupMenu m;
    m.setLookAndFeel(&look);
    const int f = (int)proc.spec.presets.size(), cur = proc.getCurrentProgram();
    m.addItem(1, "INIT", true, cur == 0);
    m.addSectionHeader("SIGNATURE");
    for (int i = 1; i < f; i++) m.addItem(1 + i, proc.spec.presets[(size_t)i].name, true, cur == i);
    if (!proc.user.empty()) {
        m.addSectionHeader("YOURS");
        swtd::presets::addGrouped(m, proc.userCategories, cur - f, [this, f, cur](juce::PopupMenu &to, int i) { to.addItem(1 + f + i, proc.user[(size_t)i].name, true, cur == f + i); });
    }
    m.addSeparator();
    m.addItem(100001, "Save...");
    m.addItem(100002, "Import...");
    m.addItem(100003, "Open the folder");
    juce::Component::SafePointer<FxEditor> self(this);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(presets.get()), [self](int r) {
        if (!self || r == 0) return;
        if (r < 100000) { self->proc.setCurrentProgram(r - 1); return; }
        if (r == 100001) self->askName();
        const auto dir = FxProcessor::presetFolder();
        dir.createDirectory();
        if (r == 100003) dir.startAsProcess();
        if (r == 100002) {
            self->chooser = std::make_unique<juce::FileChooser>("Import presets", juce::File::getSpecialLocation(juce::File::userHomeDirectory), "*.d4fx");
            self->chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, [self](const juce::FileChooser &c) {
                if (!self) return;
                for (auto &file : c.getResults()) file.copyFileTo(FxProcessor::presetFolder().getChildFile(file.getFileName()));
                self->proc.loadUserPresets();
            });
        }
    });
}
void FxEditor::askName()
{
    dialog = std::make_unique<juce::AlertWindow>("Save preset", "Its name:", juce::MessageBoxIconType::NoIcon, this);
    dialog->setLookAndFeel(&look);
    dialog->addTextEditor("name", proc.getCurrentProgram() >= (int)proc.spec.presets.size() ? proc.getProgramName(proc.getCurrentProgram()) : juce::String());
    dialog->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    juce::Component::SafePointer<FxEditor> self(this);
    dialog->enterModalState(true, juce::ModalCallbackFunction::create([self](int r) {
        if (!self || !self->dialog) return;
        const auto name = self->dialog->getTextEditorContents("name");
        self->dialog->setVisible(false);
        if (r == 1) self->proc.writePreset(name);
        juce::MessageManager::callAsync([self] { if (self) { if (self->dialog) self->dialog->setLookAndFeel(nullptr); self->dialog = nullptr; } });
    }));
}

juce::AudioProcessorEditor *FxProcessor::createEditor() { return new FxEditor(*this); }

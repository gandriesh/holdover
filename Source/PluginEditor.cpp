#include "PluginEditor.h"
#include "BinaryData.h"
#include "ManualText.h"

namespace hv
{
namespace
{
const char* delayNames[] { "1/64", "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1/2D", "1 BAR", "2 BARS" };
const double delayQuarters[] { 0.0625, 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 3.0, 4.0, 8.0 };
const char* divNames[] { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
constexpr float VW = 588.0f, VH = 436.0f; // sigil virtual canvas

juce::String jpStr (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }
} // namespace

// ---- fonts -------------------------------------------------------------------
Fonts::Fonts()
{
    serifTf = juce::Typeface::createSystemTypefaceFor (BinaryData::HoldoverSerif_ttf, BinaryData::HoldoverSerif_ttfSize);
    monoTf = juce::Typeface::createSystemTypefaceFor (BinaryData::ShareTechMonoRegular_ttf, BinaryData::ShareTechMonoRegular_ttfSize);
}
juce::Font Fonts::serif (float em) const { return juce::Font (juce::FontOptions (serifTf).withPointHeight (em)); }
juce::Font Fonts::mono (float em) const { return juce::Font (juce::FontOptions (monoTf).withPointHeight (em)); }
const Fonts& fonts()
{
    static Fonts f;
    return f;
}

float textWidth (const juce::Font& f, const juce::String& s)
{
    return juce::GlyphArrangement::getStringWidth (f, s);
}

void glowText (juce::Graphics& g, const juce::String& text, const juce::Font& f, juce::Colour c,
               juce::Rectangle<float> r, juce::Justification j, float glow)
{
    g.setFont (f);
    if (glow > 0.0f)
    {
        g.setColour (c.withAlpha (glow * 0.6f));
        for (auto d : { juce::Point<float> (-1.4f, -0.7f), { 1.4f, 0.7f }, { -0.7f, 1.4f }, { 0.7f, -1.4f } })
            g.drawText (text, r.translated (d.x, d.y), j, false);
    }
    g.setColour (c);
    g.drawText (text, r, j, false);
}

float mixedText (juce::Graphics& g, float x, float top, float h, const juce::String& latin, juce::Colour lc,
                 const juce::String& jp, juce::Colour jc, float em)
{
    auto mf = fonts().mono (em);
    auto sf = fonts().serif (em);
    const float lw = textWidth (mf, latin);
    glowText (g, latin, mf, lc, { x, top, lw + 4, h }, juce::Justification::centredLeft);
    x += lw;
    if (jp.isNotEmpty())
    {
        x += em * 0.45f;
        const float jw = textWidth (sf, jp);
        glowText (g, jp, sf, jc, { x, top, jw + 4, h }, juce::Justification::centredLeft);
        x += jw;
    }
    return x;
}

// ---- look and feel -------------------------------------------------------------
void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                                    juce::Slider::SliderStyle, juce::Slider& s)
{
    const bool green = s.getProperties().getWithDefault ("green", false);
    const bool active = s.getProperties().getWithDefault ("active", true);
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float fillW = juce::jlimit (0.0f, r.getWidth() - 2, sliderPos - r.getX() - 1);
    auto fill = juce::Rectangle<float> (r.getX() + 1, r.getY() + 1, fillW, r.getHeight() - 2);

    if (green)
    {
        g.setColour (juce::Colours::black);
        g.fillRect (r);
        if (active)
        {
            g.setColour (col::green.withAlpha (0.18f));
            g.fillRect (fill.expanded (3, 3));
            g.setColour (col::green);
        }
        else
            g.setColour (juce::Colour (0xff1d3a28));
        g.fillRect (fill);
        g.setColour (juce::Colour (0xff2f5a3f));
        g.drawRect (r, 1.0f);
        return;
    }

    g.setColour (juce::Colours::black);
    g.fillRect (r);
    g.setColour (juce::Colour (0xff160900));
    for (float xx = r.getX() + 1; xx < r.getRight() - 1; xx += 5)
        g.fillRect (xx, r.getY() + 1, 3.0f, r.getHeight() - 2);

    if (fillW > 0)
    {
        g.setColour (col::orange.withAlpha (0.16f));
        g.fillRect (fill.expanded (3, 3));
        g.setColour (col::darkOrange);
        g.fillRect (fill);
        g.setColour (col::orange);
        for (float xx = fill.getX(); xx < fill.getRight(); xx += 5)
            g.fillRect (xx, fill.getY(), juce::jmin (3.0f, fill.getRight() - xx), fill.getHeight());
    }
    g.setColour (col::border);
    g.drawRect (r, 1.0f);

    const float loopPos = s.getProperties().getWithDefault ("loopPos", -1.0f);
    if (loopPos >= 0.0f)
    {
        const float lx = r.getX() + 1 + loopPos * (r.getWidth() - 2);
        g.setColour (col::green.withAlpha (0.3f));
        g.fillRect (lx - 3.0f, r.getY() - 3, 6.0f, r.getHeight() + 6);
        g.setColour (col::green);
        g.fillRect (lx - 1.0f, r.getY() - 2, 2.0f, r.getHeight() + 4);
    }
}

// ---- ParamRow ----------------------------------------------------------------------
ParamRow::ParamRow (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, juce::String l, juce::String j,
                    bool green, float labelEm)
    : label (std::move (l)), jp (std::move (j)), em (labelEm)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.getProperties().set ("green", green);
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, id, slider);
    prm = apvts.getParameter (id);
    if (prm != nullptr)
    {
        slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
        const auto unit = prm->getLabel();
        slider.textFromValueFunction = [p = prm, unit] (double v)
        {
            auto t = p->getText (p->convertTo0to1 ((float) v), 32);
            // tidy raw numbers like "80.0000000"
            if (t.containsOnly ("-0123456789.") && t.fromFirstOccurrenceOf (".", false, false).length() > 2)
            {
                const double x = t.getDoubleValue();
                if (unit == "Hz" && std::abs (x) >= 1000.0)
                    return juce::String (x / 1000.0, 1) + " kHz";
                t = std::abs (x) < 100.0 ? juce::String (x, 1) : juce::String (juce::roundToInt (x));
            }
            return unit.isNotEmpty() && t != "-inf" ? t + " " + unit : t;
        };
    }
    slider.onValueChange = [this]
    {
        if (dragging && onGestureValue && prm != nullptr) onGestureValue (prm->getValue());
        repaint();
    };
    slider.onDragStart = [this]
    {
        dragging = true;
        if (onGestureStart && prm != nullptr) onGestureStart (prm->getValue());
    };
    slider.onDragEnd = [this]
    {
        dragging = false;
        if (onGestureEnd) onGestureEnd();
    };
    slider.setTitle (label);
    setOpaque (true);
    setBufferedToImage (true);
}

void ParamRow::setLoop (bool on, float norm)
{
    if (! on && ! loopShown) return;
    loopShown = on;
    loopNorm = norm;
    slider.getProperties().set ("loopPos", on ? norm : -1.0f);
    repaint();
}

void ParamRow::resized()
{
    const int barH = getHeight() >= 26 ? 11 : 9;
    slider.setBounds (0, getHeight() - barH, getWidth(), barH);
}

void ParamRow::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
    const float top = 0, h = (float) getHeight() - (getHeight() >= 26 ? 13.0f : 11.0f);
    const bool green = slider.getProperties().getWithDefault ("green", false);
    mixedText (g, 0, top, h, label, green ? col::dim : col::orange2, jp, col::dim, em);
    auto mf = fonts().mono (em);
    if (loopShown && prm != nullptr)
        glowText (g, "LOOP " + slider.getTextFromValue (prm->convertFrom0to1 (loopNorm)), mf, col::green,
                  { 0, top, (float) getWidth(), h }, juce::Justification::centredRight, 0.2f);
    else
        glowText (g, slider.getTextFromValue (slider.getValue()), mf, col::white,
                  { 0, top, (float) getWidth(), h }, juce::Justification::centredRight, 0.15f);
}

// ---- Toggle --------------------------------------------------------------------------
Toggle::Toggle (juce::String l, juce::String j, juce::Colour on)
    : juce::Button (l), latin (std::move (l)), jp (std::move (j)), onColour (on)
{
    setClickingTogglesState (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setOpaque (true);
}

void Toggle::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    g.fillAll (juce::Colours::black);
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    const bool on = getToggleState();
    if (on)
    {
        g.setColour (onColour.withAlpha (0.2f));
        g.fillRect (r.expanded (2));
        g.setColour (onColour);
        g.fillRect (r);
    }
    else
    {
        g.setColour (juce::Colours::black);
        g.fillRect (r);
        g.setColour (highlighted ? juce::Colour (0xff888888) : juce::Colour (0xff555555));
        g.drawRect (r, 1.0f);
    }
    auto mf = fonts().mono (11.0f), sf = fonts().serif (11.0f);
    const juce::Colour tc = on ? juce::Colours::black : juce::Colour (0xffa0a0a0);
    const float lw = textWidth (mf, latin), jw = textWidth (sf, jp);
    const bool centred = getProperties().getWithDefault ("centred", false);
    float x = centred ? (r.getWidth() - lw - jw - 5) * 0.5f : 7.0f;
    g.setFont (mf);
    g.setColour (tc);
    g.drawText (latin, juce::Rectangle<float> (x, 0, lw + 2, (float) getHeight()), juce::Justification::centredLeft, false);
    g.setFont (sf);
    g.drawText (jp, juce::Rectangle<float> (x + lw + 5, 0, jw + 2, (float) getHeight()), juce::Justification::centredLeft, false);
}

// ---- TapeDeck ------------------------------------------------------------------------------
void TapeDeck::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
    const float slotW = (float) getWidth() / (float) HoldoverProcessor::numTapes;
    const float r = 18.0f;
    for (int i = 0; i < HoldoverProcessor::numTapes; ++i)
    {
        const auto info = proc.getTapeInfo (i);
        const float cx = slotW * ((float) i + 0.5f), cy = r + 3.0f;
        juce::Colour c;
        juce::String st;
        float spin = 0;
        switch (info.state)
        {
            case HoldoverProcessor::tapeArmed:
                c = col::red.withAlpha (0.55f + 0.45f * (float) std::sin (t * 8.0));
                st = "ARMED";
                break;
            case HoldoverProcessor::tapeRecording: c = col::red; st = "REC"; spin = (float) t * 5.0f; break;
            case HoldoverProcessor::tapePlaying: c = col::green; st = "LOOP"; spin = (float) t * 2.5f; break;
            default: c = juce::Colour (0xff5a5a5a); st = "EMPTY"; break;
        }

        // memory track (10 s)
        juce::Path track;
        track.addCentredArc (cx, cy, r, r, 0, 0, juce::MathConstants<float>::twoPi, true);
        g.setColour (juce::Colour (0xff1c1c1c));
        g.strokePath (track, juce::PathStrokeType (3.0f));

        auto arc = [&] (float fraction, juce::Colour ac)
        {
            if (fraction <= 0.001f) return;
            juce::Path a;
            a.addCentredArc (cx, cy, r, r, 0, 0, juce::MathConstants<float>::twoPi * juce::jmin (1.0f, fraction), true);
            g.setColour (ac.withAlpha (0.25f));
            g.strokePath (a, juce::PathStrokeType (7.0f));
            g.setColour (ac);
            g.strokePath (a, juce::PathStrokeType (3.0f));
        };
        if (info.state == HoldoverProcessor::tapeRecording)
            arc (1.0f - info.recSec / HoldoverProcessor::tapeMaxSeconds, col::orange); // memory running out
        else if (info.state == HoldoverProcessor::tapePlaying)
        {
            const float used = info.lengthSec / HoldoverProcessor::tapeMaxSeconds;
            arc (used, col::green);
            const float a = juce::MathConstants<float>::twoPi * used * (info.lengthSec > 0 ? info.phaseSec / info.lengthSec : 0.0f);
            const float px = cx + r * std::sin (a), py = cy - r * std::cos (a);
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.fillEllipse (px - 5, py - 5, 10, 10);
            g.setColour (juce::Colours::white);
            g.fillEllipse (px - 2.5f, py - 2.5f, 5, 5);
        }
        else if (info.state == HoldoverProcessor::tapeArmed)
        {
            juce::Path dashed;
            const float dl[] { 3.0f, 4.0f };
            juce::PathStrokeType (2.0f).createDashedStroke (dashed, track, dl, 2);
            g.setColour (c);
            g.fillPath (dashed);
        }

        // reel: rim, hub and spokes
        g.setColour (c.withAlpha (0.2f));
        g.drawEllipse (cx - r + 5, cy - r + 5, (r - 5) * 2, (r - 5) * 2, 3.0f);
        g.setColour (c);
        g.drawEllipse (cx - r + 5, cy - r + 5, (r - 5) * 2, (r - 5) * 2, 1.2f);
        g.fillEllipse (cx - 4, cy - 4, 8, 8);
        for (int k = 0; k < 3; ++k)
        {
            const float a = spin + (float) k * juce::MathConstants<float>::twoPi / 3.0f;
            g.drawLine (cx + 5 * std::cos (a), cy + 5 * std::sin (a), cx + (r - 6) * std::cos (a), cy + (r - 6) * std::sin (a), 1.6f);
        }

        auto mf = fonts().mono (9.0f);
        glowText (g, juce::String (i + 1).paddedLeft ('0', 2) + " " + st, mf, info.state == 0 ? juce::Colour (0xff8a8a8a) : c,
                  { cx - slotW * 0.5f, cy + r + 4, slotW, 11 }, juce::Justification::centred, 0.15f);
        if (info.state == HoldoverProcessor::tapeRecording || info.state == HoldoverProcessor::tapePlaying)
            glowText (g, paramName (info.param), mf, col::dim, { cx - slotW * 0.5f, cy + r + 15, slotW, 11 }, juce::Justification::centred, 0.1f);
    }
}

void TapeDeck::mouseDown (const juce::MouseEvent& e)
{
    const int i = juce::jlimit (0, HoldoverProcessor::numTapes - 1, (int) (e.position.x / ((float) getWidth() / HoldoverProcessor::numTapes)));
    proc.tapeClick (i);
    repaint();
}

// ---- Column ----------------------------------------------------------------------------
void Column::resized()
{
    headerRects.clear();
    int y = 0;
    for (auto& s : sections)
    {
        headerRects.push_back ({ 0, y, getWidth(), 28 });
        y += 28 + gap;
        for (size_t i = 0; i < s.items.size(); ++i)
        {
            s.items[i]->setBounds (0, y, getWidth(), s.heights[i]);
            y += s.heights[i] + gap;
        }
        y += 8;
    }
}

void Column::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
    for (size_t i = 0; i < sections.size() && i < headerRects.size(); ++i)
    {
        auto r = headerRects[i].toFloat();
        const auto& s = sections[i];
        auto mf = fonts().mono (11.0f);
        const float bw = textWidth (mf, s.num) + 8;
        auto badge = juce::Rectangle<float> (0, r.getBottom() - 20, bw, 14);
        g.setColour (col::orange.withAlpha (0.25f));
        g.fillRect (badge.expanded (2));
        g.setColour (col::orange);
        g.fillRect (badge);
        g.setColour (juce::Colours::black);
        g.setFont (mf);
        g.drawText (s.num, badge, juce::Justification::centred, false);

        auto tf = fonts().serif (19.0f);
        const float tw = textWidth (tf, s.title) * 1.0f + s.title.length() * 1.0f;
        glowText (g, s.title, tf, col::white, { bw + 8, r.getY(), tw + 10, r.getHeight() - 3 }, juce::Justification::bottomLeft, 0.16f);
        auto jf = fonts().serif (12.0f);
        glowText (g, s.jp, jf, col::orange2, { bw + 16 + tw, r.getY(), 60, r.getHeight() - 4 }, juce::Justification::bottomLeft);

        g.setColour (col::orange.withAlpha (0.25f));
        g.fillRect (0.0f, r.getBottom() - 1.5f, r.getWidth(), 3.0f);
        g.setColour (col::orange);
        g.fillRect (0.0f, r.getBottom() - 1.0f, r.getWidth(), 1.0f);
    }
}

// ---- Vis ----------------------------------------------------------------------------------
float Vis::env (bool on) const
{
    if (! on) return 0.0f;
    const float gate = juce::jlimit (0.02f, 1.0f, p.gate);
    const float a = (float) juce::jmin (1.0, attMs / stepMs);
    if (frac < gate) return a > 0.001f ? juce::jmin (1.0f, frac / a) : 1.0f;
    return std::exp (-(frac - gate) * (float) stepMs / juce::jmax (1.0f, relMs) * 4.0f);
}

juce::String Vis::sigilCode() const
{
    const uint32_t code = holdover::mix32 ((uint32_t) (p.patternSeed * 131 + N * 977 + juce::roundToInt (p.density * 100) * 31
                                                        + juce::roundToInt (p.resonance * 100) * 17 + timeIndex * 7
                                                        + juce::roundToInt (p.feedback * 100)));
    return "0x" + juce::String::toHexString ((juce::int64) code).paddedLeft ('0', 8).toUpperCase();
}

// ---- Sigil ----------------------------------------------------------------------------------
void SigilView::resized() { bgScale = 0; }

void SigilView::buildBackground (float scale)
{
    bgScale = scale;
    background = juce::Image (juce::Image::RGB, juce::jmax (1, juce::roundToInt (getWidth() * scale)), juce::jmax (1, juce::roundToInt (getHeight() * scale)), true);
    juce::Graphics g (background);
    g.fillAll (col::panel);
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() * scale / VW, (float) getHeight() * scale / VH));
    juce::Path hex = juce::Drawable::parseSVGPath ("M11 0 L22 6.3 L22 19 L11 25.3 L0 19 L0 6.3 Z M11 25.3 L11 38");
    g.setColour (col::hexLine);
    for (float y = 0; y < VH; y += 38)
        for (float x = 0; x < VW; x += 22)
            g.strokePath (hex, juce::PathStrokeType (1.0f), juce::AffineTransform::translation (x, y));
    g.setColour (juce::Colour (0xff123821));
    g.drawLine (0, 218, VW, 218, 1.0f);
    g.drawLine (294, 0, 294, VH, 1.0f);
    // dashed reticle circle and ticks
    juce::Path circle;
    circle.addEllipse (294 - 196, 218 - 196, 392, 392);
    juce::Path dashed;
    const float dl[] { 2.0f, 6.0f };
    juce::PathStrokeType (1.0f).createDashedStroke (dashed, circle, dl, 2);
    g.setColour (col::greenDim);
    g.fillPath (dashed);
    for (int q = 0; q < 72; ++q)
    {
        const float a = (float) q / 72.0f * juce::MathConstants<float>::twoPi;
        const bool big = q % 6 == 0;
        const float ra = 196, rb = big ? 208.0f : 202.0f;
        g.setColour (big ? col::orange : col::greenDim);
        g.drawLine (294 + ra * std::cos (a), 218 + ra * std::sin (a), 294 + rb * std::cos (a), 218 + rb * std::sin (a), 1.0f);
    }
}

static void glowStroke (juce::Graphics& g, const juce::Path& p, juce::Colour c, float w, float alpha, bool dashedStroke,
                        const float* dashes = nullptr, int nd = 0, bool halo = true)
{
    juce::Path src = p;
    auto strokeOnce = [&] (float width, float a)
    {
        g.setColour (c.withMultipliedAlpha (a));
        if (dashedStroke)
        {
            juce::Path d;
            juce::PathStrokeType (width).createDashedStroke (d, src, dashes, nd);
            g.fillPath (d);
        }
        else
            g.strokePath (src, juce::PathStrokeType (width, juce::PathStrokeType::curved));
    };
    // one soft solid halo (cheap) + the real stroke
    if (halo)
    {
        g.setColour (c.withMultipliedAlpha (alpha * 0.16f));
        g.strokePath (src, juce::PathStrokeType (w + 4.5f));
    }
    strokeOnce (w, alpha);
}

void SigilView::paint (juce::Graphics& g)
{
    // background (hex grid, reticle) cached at the real pixel density, blitted 1:1
    const float scale = juce::jlimit (1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (std::abs (scale - bgScale) > 0.01f || ! background.isValid()) buildBackground (scale);
    g.drawImageTransformed (background, juce::AffineTransform::scale (1.0f / scale));
    paintContent (g);
    g.setColour (col::orange.withAlpha (0.35f));
    g.drawRect (getLocalBounds().toFloat().expanded (1.5f), 2.0f);
    g.setColour (col::orange);
    g.drawRect (getLocalBounds(), 1);
}

void SigilView::paintContent (juce::Graphics& g)
{
    g.saveState();
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / VW, (float) getHeight() / VH));

    const auto& p = vis.p;
    const float cx = 294, cy = 218;
    const int N = vis.N;
    const float t = (float) vis.t;
    const int k = juce::jlimit (3, 24, juce::roundToInt (3.0f + (float) (N - 3) / 125.0f * 21.0f));
    const int echoes = p.hold ? 7 : 1 + juce::roundToInt (p.feedback * 6.0f);
    const double dq = delayQuarters[juce::jlimit (0, 14, vis.timeIndex)];
    const float spacing = 0.05f + 0.09f * (float) juce::jmin (1.0, dq / 2.0);
    const float pw = 0.4f + p.resonance * 5.0f;
    const float sx = 1.0f + p.stereo * 0.32f;
    const float swingRot = p.swing * juce::MathConstants<float>::pi / (float) k;
    const float inner = 0.18f + 0.4f * vis.lowN;
    const float reach = 0.55f + 0.45f * vis.highN;
    const uint32_t seed = (uint32_t) p.patternSeed;
    const juce::Colour colours[] { col::orange, col::orange2, col::red, juce::Colour (0xffc03050), juce::Colour (0xff8a3cc8), col::green, juce::Colour (0xff2bb36a) };
    const int delaySteps = juce::jmax (1, juce::roundToInt (dq * p.stepsPerQuarter));

    float ringTipR = 0, rot0 = 0;
    struct Ring { juce::Path path; juce::Colour c; float w, op, lv; bool dashed; };
    std::vector<Ring> rings;
    for (int i = 0; i < echoes; ++i)
    {
        const float R0 = 176.0f * juce::jmax (0.12f, 1.0f - (float) i * spacing * (1.0f + p.feedback * 0.4f));
        const float rot = (float) i * (swingRot + p.grooveSpread * 0.25f * (holdover::rand01 (seed, (uint32_t) i, 5u) - 0.5f))
                          + t * 0.04f * (i % 2 ? 1.0f : -1.0f) * (1.0f + p.variation);
        if (i == 0) rot0 = rot;
        const bool on = vis.bandOn (juce::jmin (N - 1, i * 3 + 1), vis.step - (int64_t) i * delaySteps);
        const float lv = vis.env (on);
        const float flick = 0.82f + 0.18f * holdover::rand01 ((uint32_t) (t * 18.0f), (uint32_t) i, 3u);
        juce::Path path;
        const int pts = 150;
        for (int j = 0; j <= pts; ++j)
        {
            const float th = (float) j / (float) pts * juce::MathConstants<float>::twoPi;
            float pf = std::fmod ((th + rot) / juce::MathConstants<float>::twoPi * (float) k, (float) k);
            if (pf < 0) pf += (float) k;
            const int pi = (int) pf;
            const float noise = (holdover::rand01 (seed, (uint32_t) pi, (uint32_t) i + 40u) - 0.5f) * p.variation * 0.5f;
            const float shape = std::pow (std::abs (std::cos ((float) k * (th + rot) * 0.5f)), pw);
            float r = R0 * (inner + (reach - inner) * shape * (1.0f + noise)) * (0.92f + 0.08f * lv);
            r += R0 * vis.tubeAmt * 0.07f * std::sin (5.0f * (float) k * th + (float) i);
            r += R0 * vis.wowAmt * 0.06f * std::sin (3.0f * th + t * 2.2f + (float) i * 0.7f);
            const float x = cx + r * std::cos (th) * sx, y = cy + r * std::sin (th);
            if (j == 0) path.startNewSubPath (x, y);
            else path.lineTo (x, y);
        }
        path.closeSubPath();
        if (i == 0) ringTipR = R0 * reach;
        rings.push_back ({ path, colours[i % 7],
                           (vis.compAmt > 0 ? 1.8f + vis.compAmt * 1.6f : 1.4f) + lv * 2.0f,
                           (0.45f + 0.55f * juce::jmax (lv, i == 0 ? 0.6f : 0.3f)) * flick, lv, i > 0 });
    }

    // rays from petal tips
    const float dashOff = std::fmod (t * 30.0f, 10.0f);
    for (int m = 0; m < k; ++m)
    {
        const float ang = juce::MathConstants<float>::twoPi * (float) m / (float) k - rot0;
        const bool lit = vis.bandOn (juce::jmin (N - 1, m * N / k), vis.step);
        const float e = vis.env (lit);
        juce::Path ray;
        const float r1 = ringTipR + 6.0f + dashOff, r2 = 330.0f;
        ray.startNewSubPath (cx + r1 * std::cos (ang) * sx, cy + r1 * std::sin (ang));
        ray.lineTo (cx + r2 * std::cos (ang) * sx, cy + r2 * std::sin (ang));
        const float dl[] { 4.0f, 6.0f };
        glowStroke (g, ray, lit ? col::green : juce::Colour (0xff2f7a4c), lit ? 2.0f : 1.6f, lit ? 0.5f + 0.5f * e : 0.35f, true, dl, 2, false);
    }

    // reverb halo
    if (vis.verbAmt > 0)
        for (auto& rg : rings)
        {
            g.setColour (rg.c.withAlpha (0.05f + vis.verbAmt * 0.12f));
            g.strokePath (rg.path, juce::PathStrokeType (10.0f + vis.verbAmt * 14.0f));
        }

    for (size_t i = 0; i < rings.size(); ++i)
    {
        auto& rg = rings[i];
        if (i == 0)
        {
            g.setColour (col::orange.withAlpha (0.05f + 0.12f * rg.lv));
            g.fillPath (rg.path);
            glowStroke (g, rg.path, rg.c, rg.w, rg.op, false);
        }
        else
        {
            const float dl[] { 2.0f + p.density * 14.0f, 2.0f + (1.0f - p.density) * 8.0f };
            glowStroke (g, rg.path, rg.c, rg.w, rg.op, true, dl, 2, i == 1);
        }
    }

    // core hexagon
    const float master = vis.env (vis.bandOn (0, vis.step));
    const float hr = 10.0f + 8.0f * master + p.resonance * 6.0f;
    juce::Path hexP;
    for (int h = 0; h < 6; ++h)
    {
        const float a = (float) h / 6.0f * juce::MathConstants<float>::twoPi + juce::MathConstants<float>::pi / 6.0f;
        if (h == 0) hexP.startNewSubPath (cx + hr * std::cos (a), cy + hr * std::sin (a));
        else hexP.lineTo (cx + hr * std::cos (a), cy + hr * std::sin (a));
    }
    hexP.closeSubPath();
    g.setColour (master > 0.4f ? col::orange : juce::Colour (0xff2a1000));
    g.fillPath (hexP);
    glowStroke (g, hexP, col::orange, 1.5f, 1.0f, false);

    // labels
    mixedText (g, 14, 10, 16, "SIGIL", col::orange2, jpStr ("\xe7\xb4\x8b\xe7\xab\xa0"), col::orange2, 12.0f);
    glowText (g, "/ PATTERN ANALYSIS", fonts().mono (12.0f), col::orange2, { 88, 10, 200, 16 }, juce::Justification::centredLeft);
    glowText (g, "ORDER " + juce::String (k) + " - ECHOES " + juce::String (echoes) + " - DENSITY " + juce::String (juce::roundToInt (p.density * 100)) + "%",
              fonts().mono (11.0f), col::green, { 14, 28, 400, 14 }, juce::Justification::centredLeft);
    glowText (g, vis.sigilCode(), fonts().mono (11.0f), col::dim, { 380, 412, 194, 14 }, juce::Justification::centredRight);
    if (p.hold)
        glowText (g, "HOLD - BUFFER FROZEN", fonts().mono (11.0f), col::red, { 14, 412, 300, 14 }, juce::Justification::centredLeft);


    g.restoreState();
}

// ---- Matrix -------------------------------------------------------------------------------
void MatrixView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.fillAll (col::panel);
    const int N = vis.N;
    const int64_t base = (vis.step >= 0 ? vis.step / 16 : (vis.step - 15) / 16) * 16;
    const int cur = (int) (vis.step - base);

    float x = mixedText (g, 10, 2, 20, "GATE MATRIX", col::orange2, jpStr ("\xe9\x96\x80\xe6\x89\x89\xe9\x85\x8d\xe5\x88\x97"), col::orange2, 11.0f);
    glowText (g, "- BANDS 1-" + juce::String (N) + "  - CLICK A ROW TO EDIT IT", fonts().mono (11.0f), col::orange2, { x + 6, 2, 360, 20 }, juce::Justification::centredLeft);
    glowText (g, "STEP " + juce::String (cur + 1) + "/16", fonts().mono (11.0f), col::dim, { r.getRight() - 120, 2, 110, 20 }, juce::Justification::centredRight);
    g.setColour (juce::Colour (0xff3a1a00));
    g.fillRect (0.0f, 23.0f, r.getWidth(), 1.0f);

    rowsShown = juce::jmin (N, 12);
    gridArea = juce::Rectangle<float> (0, 26, r.getWidth(), r.getHeight() - 28);
    const float labelW = 40;
    const float cw = (gridArea.getWidth() - labelW - 4) / 16.0f, ch = gridArea.getHeight() / (float) rowsShown;
    const int editBand = editBandParam != nullptr ? juce::roundToInt (editBandParam->convertFrom0to1 (editBandParam->getValue())) - 1 : -1;
    const float curEnv = vis.env (true);

    for (int b = 0; b < rowsShown; ++b)
    {
        const int band = rowsShown > 1 ? juce::roundToInt ((float) b * (float) (N - 1) / (float) (rowsShown - 1)) : 0;
        const float y = gridArea.getY() + (float) b * ch;
        const bool editing = band == editBand;
        glowText (g, (editing ? ">" : "B") + juce::String (band + 1).paddedLeft ('0', 3), fonts().mono (juce::jmin (11.0f, ch * 0.7f)),
                  editing ? col::green : col::dim, { 4, y, labelW, ch }, juce::Justification::centredLeft);
        for (int c = 0; c < 16; ++c)
        {
            const bool on = vis.bandOn (band, base + c);
            juce::Colour f;
            if (on) f = c == cur ? (curEnv > 0.5f ? juce::Colour (0xffffb35c) : col::orange) : col::darkOrange;
            else f = c == cur ? juce::Colour (0xff1e2a22) : juce::Colour (0xff0c0f0d);
            auto cell = juce::Rectangle<float> (labelW + (float) c * cw + 1, y + 1, cw - 2, juce::jmax (1.0f, ch - 2));
            if (on && c == cur)
            {
                g.setColour (col::orange.withAlpha (0.3f));
                g.fillRect (cell.expanded (3));
            }
            g.setColour (f);
            g.fillRect (cell);
        }
        if (editing)
        {
            g.setColour (col::green.withAlpha (0.7f));
            g.drawRect (juce::Rectangle<float> (labelW - 1, y, 16 * cw + 2, ch), 1.0f);
        }
    }
    g.setColour (col::orange.withAlpha (0.35f));
    g.drawRect (r.expanded (1.5f), 2.0f);
    g.setColour (col::orange);
    g.drawRect (getLocalBounds(), 1);
}

void MatrixView::mouseDown (const juce::MouseEvent& e)
{
    if (editBandParam == nullptr || ! gridArea.contains (e.position) || rowsShown <= 0) return;
    const float ch = gridArea.getHeight() / (float) rowsShown;
    const int row = juce::jlimit (0, rowsShown - 1, (int) ((e.position.y - gridArea.getY()) / ch));
    const int band = rowsShown > 1 ? juce::roundToInt ((float) row * (float) (vis.N - 1) / (float) (rowsShown - 1)) : 0;
    editBandParam->beginChangeGesture();
    editBandParam->setValueNotifyingHost (editBandParam->convertTo0to1 ((float) (band + 1)));
    editBandParam->endChangeGesture();
    repaint();
}

// ---- SquareButton -------------------------------------------------------------------------------
void SquareButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.5f);
    g.setColour (juce::Colours::black);
    g.fillRect (getLocalBounds());
    g.setColour (col::orange.withAlpha (highlighted || down ? 0.35f : 0.18f));
    g.fillRect (r);
    g.setColour (col::orange);
    g.drawRect (r, 1.5f);
    glowText (g, getButtonText(), fonts().mono (getButtonText().length() > 1 ? 12.0f : 17.0f), col::white, r, juce::Justification::centred, 0.25f);
}

// ---- ManualOverlay --------------------------------------------------------------------------------
ManualOverlay::ManualOverlay()
{
    setInterceptsMouseClicks (true, true);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, col::orange);
    addAndMakeVisible (viewport);
    addAndMakeVisible (closeBtn);
    closeBtn.onClick = [this] { if (onClose) onClose(); };
}

void ManualOverlay::resized()
{
    frame = getLocalBounds().reduced (110, 50);
    closeBtn.setBounds (frame.getRight() - 112, frame.getY() + 14, 96, 28);
    auto vr = frame.reduced (24, 0).withTrimmedTop (60).withTrimmedBottom (18);
    viewport.setBounds (vr);
    content.setSize (vr.getWidth() - 12, content.layout (vr.getWidth() - 12));
}

void ManualOverlay::mouseDown (const juce::MouseEvent& e)
{
    if (! frame.contains (e.getPosition()) && onClose) onClose();
}

void ManualOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.82f));
    auto f = frame.toFloat();
    g.setColour (juce::Colour (0xff050505));
    g.fillRect (f);
    g.setColour (col::orange.withAlpha (0.3f));
    g.drawRect (f.expanded (2), 4.0f);
    g.setColour (col::orange);
    g.drawRect (f, 2.0f);
    // hazard strip on top
    g.saveState();
    g.reduceClipRegion (frame.getX() + 2, frame.getY() + 2, frame.getWidth() - 4, 8);
    for (float x = f.getX() - 24; x < f.getRight() + 24; x += 24)
    {
        juce::Path st;
        st.startNewSubPath (x, f.getY() + 10);
        st.lineTo (x + 12, f.getY() + 10);
        st.lineTo (x + 22, f.getY());
        st.lineTo (x + 10, f.getY());
        st.closeSubPath();
        g.fillPath (st);
    }
    g.restoreState();
    auto tf = fonts().serif (26.0f);
    glowText (g, "LEGEND", tf, col::white, { f.getX() + 24, f.getY() + 14, 160, 34 }, juce::Justification::centredLeft, 0.15f);
    glowText (g, juce::String (juce::CharPointer_UTF8 ("\xe5\x87\xa1\xe4\xbe\x8b")), fonts().serif (16.0f), col::orange2,
              { f.getX() + 150, f.getY() + 20, 60, 28 }, juce::Justification::centredLeft);
    glowText (g, "HOLDOVER - WHAT EVERY CONTROL DOES", fonts().mono (11.0f), col::dim, { f.getX() + 210, f.getY() + 22, 400, 24 }, juce::Justification::centredLeft);
}

int ManualOverlay::Content::layout (int width)
{
    items.clear();
    const float nameW = 190.0f, textW = (float) width - nameW - 16.0f;
    float y = 4;
    const juce::Font body = fonts().mono (14.0f);
    for (const auto& grp : manual::groups)
    {
        Item h;
        h.heading = true;
        h.name = grp.title;
        h.jp = juce::String (juce::CharPointer_UTF8 (grp.jp));
        h.nameR = { 0, y, (float) width, 30 };
        items.push_back (std::move (h));
        y += 38;
        for (int i = 0; i < grp.count; ++i)
        {
            Item it;
            it.name = juce::String (juce::CharPointer_UTF8 (grp.entries[i].name));
            juce::AttributedString as;
            as.append (juce::String (juce::CharPointer_UTF8 (grp.entries[i].text)), body, juce::Colour (0xffe6e6e6));
            as.setLineSpacing (2.0f);
            it.text.createLayout (as, textW);
            const float th = juce::jmax (18.0f, it.text.getHeight());
            it.nameR = { 0, y, nameW, 18 };
            it.textR = { nameW + 16, y, textW, th };
            y += th + 10;
            items.push_back (std::move (it));
        }
        y += 10;
    }
    return (int) y + 10;
}

void ManualOverlay::Content::paint (juce::Graphics& g)
{
    for (auto& it : items)
    {
        if (it.heading)
        {
            auto tf = fonts().serif (19.0f);
            const float tw = textWidth (tf, it.name);
            glowText (g, it.name, tf, col::white, it.nameR.withWidth (tw + 10), juce::Justification::centredLeft, 0.15f);
            glowText (g, it.jp, fonts().serif (12.0f), col::orange2, it.nameR.withX (tw + 14).withWidth (80), juce::Justification::centredLeft);
            g.setColour (col::orange);
            g.fillRect (it.nameR.getX(), it.nameR.getBottom(), it.nameR.getWidth(), 1.0f);
            continue;
        }
        bool latin = true;
        for (auto ch : it.name) if (ch > 0x7f && ch != 0xb7) latin = false;
        glowText (g, it.name, latin ? fonts().mono (12.0f) : juce::Font (juce::FontOptions (13.0f)), col::orange2, it.nameR, juce::Justification::topLeft, 0.18f);
        it.text.draw (g, it.textR);
    }
}

// ---- Panel ------------------------------------------------------------------------------------
namespace
{
class FxLine : public juce::Component
{
public:
    FxLine (juce::AudioProcessorValueTreeState& s, const char* toggleId, const char* paramId, juce::String latin, juce::String jp, juce::String paramLabel)
        : toggle (latin, jp, col::green), row (s, paramId, paramLabel, {}, true, 10.0f)
    {
        addAndMakeVisible (toggle);
        addAndMakeVisible (row);
        att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, toggleId, toggle);
        toggle.onStateChange = [this] { row.setActive (toggle.getToggleState()); };
        row.setActive (toggle.getToggleState());
    }
    void resized() override
    {
        toggle.setBounds (0, 1, 96, getHeight() - 2);
        row.setBounds (104, 0, getWidth() - 104, getHeight());
    }
    Toggle toggle;
    ParamRow row;

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
};

class ButtonsLine : public juce::Component
{
public:
    ButtonsLine (std::vector<juce::Component*> items, int indent) : comps (std::move (items)), offset (indent)
    {
        for (auto* c : comps) addAndMakeVisible (c);
    }
    void resized() override
    {
        const int n = (int) comps.size();
        const int w = (getWidth() - offset - 4 * (n - 1)) / n;
        for (int i = 0; i < n; ++i) comps[(size_t) i]->setBounds (offset + i * (w + 4), 0, w, getHeight());
    }

private:
    std::vector<juce::Component*> comps;
    int offset;
};
} // namespace

Panel::Panel (HoldoverProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    setOpaque (true);
    startMs = juce::Time::getMillisecondCounterHiRes();
    vis.engine = &proc.getEngine();
    auto& s = proc.apvts;

    auto row = [&] (const char* id, const char* l, const char* jp) -> juce::Component*
    {
        rows.push_back (std::make_unique<ParamRow> (s, id, l, jpStr (jp)));
        addAndMakeVisible (*rows.back());
        return rows.back().get();
    };
    auto own = [&] (juce::Component* c) -> juce::Component*
    {
        owned.emplace_back (c);
        return c;
    };

    // HOLD toggle
    auto* hold = new Toggle ("HOLD", jpStr ("\xe4\xbf\x9d\xe6\x8c\x81 - FREEZE BUFFER"), col::red);
    own (hold);
    buttonAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, "hold", *hold));

    left.sections = {
        { "01", "DELAY", jpStr ("\xe9\x81\x85\xe5\xbb\xb6"),
          { row ("time", "TIME", "\xe6\x99\x82\xe9\x96\x93"), row ("glide", "GLIDE", "\xe6\xbb\x91\xe8\xb5\xb0"),
            row ("feedback", "FEEDBACK", "\xe5\xb8\xb0\xe9\x82\x84"), hold }, { 28, 28, 28, 24 } },
        { "02", "RESONATOR", jpStr ("\xe5\x85\xb1\xe9\xb3\xb4"),
          { row ("bands", "BANDS", "\xe5\xb8\xaf\xe5\x9f\x9f"), row ("lowfreq", "LOW FREQ", "\xe4\xbd\x8e\xe5\x9f\x9f"),
            row ("highfreq", "HIGH FREQ", "\xe9\xab\x98\xe5\x9f\x9f"), row ("resonance", "RESONANCE", "\xe5\x85\xb1\xe6\x8c\xaf"),
            row ("stereo", "STEREO", "\xe7\xab\x8b\xe4\xbd\x93") }, { 28, 28, 28, 28, 28 } },
    };

    auto* tube = new FxLine (s, "tubeon", "tubedrive", "TUBE", jpStr ("\xe7\x9c\x9f\xe7\xa9\xba\xe7\xae\xa1"), "DRIVE");
    auto* wob = new FxLine (s, "wobon", "wow", "WOBBLE", jpStr ("\xe6\x8f\xba\xe5\x8b\x95"), "WOW");
    auto* comp = new FxLine (s, "compon", "compthr", "COMP", jpStr ("\xe5\x9c\xa7\xe7\xb8\xae"), "THRESHOLD");
    auto* verb = new FxLine (s, "verbon", "verbmix", "REVERB", jpStr ("\xe6\xae\x8b\xe9\x9f\xbf"), "AMOUNT");
    for (auto* f : { tube, wob, comp, verb }) { own (f); fxParamRows.push_back (&f->row); }

    const char* verbNames[3] { "PLATE", "SPRING", "SPACE" };
    const char* verbJp[3] { "\xe6\x9d\xbf", "\xe7\x99\xba\xe6\x9d\xa1", "\xe5\xae\x87\xe5\xae\x99" };
    std::vector<juce::Component*> vb;
    for (int i = 0; i < 3; ++i)
    {
        verbBtns[i] = new Toggle (verbNames[i], jpStr (verbJp[i]), col::green);
        verbBtns[i]->setClickingTogglesState (false);
        verbBtns[i]->getProperties().set ("centred", true);
        own (verbBtns[i]);
        vb.push_back (verbBtns[i]);
    }
    auto* pair = new ButtonsLine (vb, 0);
    own (pair);
    if (auto* vt = s.getParameter ("verbtype"))
    {
        verbTypeAtt = std::make_unique<juce::ParameterAttachment> (*vt, [this] (float v)
        {
            for (int i = 0; i < 3; ++i) verbBtns[i]->setToggleState (juce::roundToInt (v) == i, juce::dontSendNotification);
        });
        verbTypeAtt->sendInitialUpdate();
        for (int i = 0; i < 3; ++i)
            verbBtns[i]->onClick = [this, i] { verbTypeAtt->setValueAsCompleteGesture ((float) i); };
    }
    left.sections.push_back ({ "03", "COLOUR", jpStr ("\xe8\x89\xb2\xe5\xbd\xa9"), { tube, wob, comp, verb, pair }, { 28, 28, 28, 28, 24 } });

    tapeDeck = std::make_unique<TapeDeck> (proc, [this] (int ix)
    {
        for (auto& r : rows) if (r->paramIndex() == ix) return r->getLabel();
        for (auto* f : fxParamRows) if (f->paramIndex() == ix) return f->getLabel();
        return juce::String ("-");
    });
    left.sections.push_back ({ "07", "TAPE", jpStr ("\xe9\x8c\xb2\xe9\x9f\xb3"), { tapeDeck.get() }, { 66 } });

    right.sections = {
        { "04", "RHYTHM", jpStr ("\xe5\xbe\x8b\xe5\x8b\x95"),
          { row ("division", "STEP", "\xe6\xad\xa9\xe5\xb9\x85"), row ("barsmin", "BARS MIN", "\xe6\x9c\x80\xe5\xb0\x8f"),
            row ("barsmax", "BARS MAX", "\xe6\x9c\x80\xe5\xa4\xa7"), row ("density", "DENSITY", "\xe5\xaf\x86\xe5\xba\xa6"),
            row ("variation", "VARIATION", "\xe5\xa4\x89\xe5\x8c\x96"), row ("gate", "GATE", "\xe9\x96\x80"),
            row ("swing", "SWING", "\xe6\x8f\xba"), row ("groove", "GROOVE SPREAD", "\xe6\xba\x9d"), row ("pseed", "SEED", "\xe7\xa8\xae") },
          { 28, 28, 28, 28, 28, 28, 28, 28, 28 } },
        { "05", "ENVELOPE", jpStr ("\xe5\x8c\x85\xe7\xb5\xa1"),
          { row ("attack", "ATTACK", "\xe7\xab\x8b\xe4\xb8\x8a"), row ("attspread", "ATTACK RANDOM", "\xe4\xb9\xb1"),
            row ("release", "FADE OUT", "\xe6\xb8\x9b\xe8\xa1\xb0"), row ("relspread", "FADE RANDOM", "\xe4\xb9\xb1") },
          { 28, 28, 28, 28 } },
        { "06", "OUTPUT", jpStr ("\xe5\x87\xba\xe5\x8a\x9b"),
          { row ("mix", "DRY / WET", "\xe6\xb7\xb7\xe5\x90\x88"), row ("output", "OUTPUT", "\xe9\x9f\xb3\xe9\x87\x8f") }, { 28, 28 } },
    };

    for (auto* c : { (juce::Component*) &left, (juce::Component*) &right })
        addAndMakeVisible (c);
    for (auto& sec : left.sections)
        for (auto* c : sec.items) left.addAndMakeVisible (c);
    for (auto& sec : right.sections)
        for (auto* c : sec.items) right.addAndMakeVisible (c);

    auto hook = [this] (ParamRow& r)
    {
        r.onGestureStart = [this, &r] (float v) { proc.tapeGestureStart (r.paramIndex(), v); };
        r.onGestureValue = [this, &r] (float v) { proc.tapeGestureValue (r.paramIndex(), v); };
        r.onGestureEnd = [this, &r] { proc.tapeGestureEnd (r.paramIndex()); };
    };
    for (auto& r : rows) hook (*r);
    for (auto* f : fxParamRows) hook (*f);

    addAndMakeVisible (sigil);
    matrix = std::make_unique<MatrixView> (vis, s.getParameter ("editband"));
    addAndMakeVisible (*matrix);

    left.gap = 5;

    // live header parts (repainted every frame); the rest of the header is static
    statusView.painter = [this] (juce::Graphics& g)
    {
        g.fillAll (juce::Colours::black);
        g.addTransform (juce::AffineTransform::translation (-394.0f, -18.0f));
        paintStatus (g);
    };
    maskView.painter = [this] (juce::Graphics& g)
    {
        g.fillAll (juce::Colour (0xff050505));
        paintMask (g, { 5, 4, 106, 115 });
    };
    maskView.onClick = [this]
    {
        proc.maskStyle = (proc.maskStyle.load() + 1) % 3;
        maskView.repaint();
    };
    maskView.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    maskView.setTitle ("Emblem (click to change)");
    addAndMakeVisible (statusView);
    addAndMakeVisible (maskView);
    addAndMakeVisible (helpBtn);
    helpBtn.setTitle ("Legend");
    helpBtn.setComponentID ("help");
    helpBtn.onClick = [this] { manual.setVisible (! manual.isVisible()); if (manual.isVisible()) manual.toFront (false); };
    manual.onClose = [this] { manual.setVisible (false); };
    addChildComponent (manual);

    // title paths (built once)
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (fonts().serif (98.0f), "HOLD", 0, 0);
        ga.createPath (titleHold);
        auto hb = titleHold.getBounds();
        titleHold.applyTransform (juce::AffineTransform::translation (-hb.getX(), -hb.getBottom()).scaled (0.64f, 1.0f).translated (22.0f, 100.0f));
        hb = titleHold.getBounds();
        juce::GlyphArrangement go;
        go.addLineOfText (fonts().serif (48.0f), "OVER", 0, 0);
        go.createPath (titleOver);
        auto ob = titleOver.getBounds();
        titleBarX = hb.getRight() + 10.0f;
        titleOverX = titleBarX + 14.0f;
        titleOver.applyTransform (juce::AffineTransform::translation (-ob.getX(), -ob.getY()).scaled (0.7f, 1.0f).translated (titleOverX, 24.0f));
        titleOverBottom = titleOver.getBounds().getBottom();
    }

    // CRT scanlines (alpha mask)
    scanlines = juce::Image (juce::Image::SingleChannel, 1200, 860, true);
    {
        juce::Graphics sg (scanlines);
        sg.setColour (juce::Colours::white);
        for (int y = 0; y < 860; y += 3) sg.fillRect (0, y, 1200, 1);
    }

    updateVis();
    startTimerHz (12); // light on the CPU: visuals run at 12 frames per second
}

Panel::~Panel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void Panel::resized()
{
    left.setBounds (16, 140, 270, 704);
    right.setBounds (914, 140, 270, 704);
    sigil.setBounds (300, 140, 600, 438);
    statusView.setBounds (394, 18, 688, 104);
    helpBtn.setBounds (354, 8, 28, 28);
    manual.setBounds (getLocalBounds());
    maskView.setBounds (1084, 0, 116, 122);
    matrix->setBounds (300, 590, 600, 254);
}

void Panel::updateVis()
{
    vis.p = proc.readParams();
    vis.N = juce::jlimit (holdover::kMinBands, holdover::kMaxBands, vis.p.bands);
    vis.num = proc.uiNum.load();
    vis.den = proc.uiDen.load();
    const double now = juce::Time::getMillisecondCounterHiRes();
    vis.t = (now - startMs) / 1000.0;
    const auto& eng = proc.getEngine();
    vis.bpm = juce::jlimit (20.0, 999.0, eng.uiBpm.load());
    const double blockMs = proc.uiBlockTimeMs.load();
    if (blockMs <= 0.0 || now - blockMs > 1000.0) // host not processing: free-run
        vis.ppq = vis.t * vis.bpm / 60.0;
    else
        vis.ppq = eng.uiPpq.load() + juce::jmin (0.5, (now - blockMs) / 1000.0) * vis.bpm / 60.0;
    const double steps = vis.ppq * vis.p.stepsPerQuarter;
    vis.step = (int64_t) std::floor (steps);
    vis.frac = (float) (steps - std::floor (steps));
    vis.stepMs = 60000.0 / (vis.bpm * vis.p.stepsPerQuarter);
    vis.attMs = vis.p.attackMs;
    vis.relMs = vis.p.releaseMs;
    auto norm = [this] (const char* id) { auto* prm = proc.apvts.getParameter (id); return prm != nullptr ? prm->getValue() : 0.0f; };
    vis.timeIndex = juce::roundToInt (proc.apvts.getRawParameterValue ("time")->load());
    vis.divIndex = juce::roundToInt (proc.apvts.getRawParameterValue ("division")->load());
    vis.lowN = norm ("lowfreq");
    vis.highN = norm ("highfreq");
    vis.tubeAmt = vis.p.tubeOn ? norm ("tubedrive") : 0.0f;
    vis.wowAmt = vis.p.wobbleOn ? vis.p.wow : 0.0f;
    vis.compAmt = vis.p.compOn ? 1.0f - norm ("compthr") : 0.0f;
    vis.verbAmt = vis.p.verbOn ? juce::jmax (0.05f, vis.p.verbMix) : 0.0f;
}

void Panel::timerCallback()
{
    updateVis();
    tapeDeck->t = vis.t;
    tapeDeck->repaint();
    auto showLoop = [this] (ParamRow& r)
    {
        const int ix = r.paramIndex();
        const bool on = proc.loopDrives (ix);
        r.setLoop (on, on ? proc.loopValue (ix) : 0.0f);
    };
    for (auto& r : rows) showLoop (*r);
    for (auto* f : fxParamRows) showLoop (*f);
    sigil.repaint();
    matrix->repaint();
    statusView.repaint();
    maskView.repaint();
}

void Panel::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    paintHeaderStatic (g);
    juce::ColourGradient vg (juce::Colours::transparentBlack, 600, 430, juce::Colours::black.withAlpha (0.45f), 0, 0, true);
    vg.addColour (0.55, juce::Colours::transparentBlack);
    g.setGradientFill (vg);
    g.fillRect (getLocalBounds());
}

void Panel::paintOverChildren (juce::Graphics& g)
{
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.drawImageAt (scanlines, 0, 0, true);
}

void Panel::paintMask (juce::Graphics& g, juce::Rectangle<float> area)
{
    // three original mechanical-stag emblems, drawn in a 200 x 220 design space
    g.saveState();
    g.addTransform (juce::AffineTransform::scale (area.getWidth() / 200.0f, area.getHeight() / 220.0f).translated (area.getX(), area.getY()));
    auto P = [] (const char* d) { return juce::Drawable::parseSVGPath (d); };
    auto glowLine = [&] (const juce::Path& p, juce::Colour c, float w)
    {
        g.setColour (c.withAlpha (0.18f));
        g.strokePath (p, juce::PathStrokeType (w + 5.0f, juce::PathStrokeType::beveled));
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::beveled, juce::PathStrokeType::square));
    };
    auto plate = [&] (const juce::Path& p, juce::Colour fill, juce::Colour edge, float w)
    {
        g.setColour (fill);
        g.fillPath (p);
        glowLine (p, edge, w);
    };
    auto dot = [&] (float x, float y, float r, juce::Colour c)
    {
        g.setColour (c.withAlpha (0.3f));
        g.fillEllipse (x - r * 2, y - r * 2, r * 4, r * 4);
        g.setColour (c);
        g.fillEllipse (x - r, y - r, r * 2, r * 2);
    };
    const float master = vis.env (vis.bandOn (0, vis.step));
    const bool hit = master > 0.4f;
    const int k = (int) (((vis.step % 3) + 3) % 3);
    auto tip = [&] (int i) { return i == k ? col::green : juce::Colour (0xff0f4a26); };
    const juce::Colour eye = hit ? col::green : juce::Colour (0xff1d7a45);
    const juce::Colour nose = hit ? juce::Colour (0xffff3355) : juce::Colour (0xff5a1020);

    switch (proc.maskStyle.load())
    {
        case 1: // CIRCUIT
        {
            glowLine (P ("M88 70 L88 50 L70 50 L70 30 L50 30 M70 40 L56 40 L56 52 M88 50 L88 20 L76 20 M88 34 L98 34"), col::green, 1.8f);
            glowLine (P ("M112 70 L112 50 L130 50 L130 30 L150 30 M130 40 L144 40 L144 52 M112 50 L112 20 L124 20 M112 34 L102 34"), col::green, 1.8f);
            dot (50, 30, 3.2f, tip (0)); dot (56, 52, 3.2f, tip (1)); dot (76, 20, 3.2f, tip (2));
            dot (150, 30, 3.2f, tip (2)); dot (144, 52, 3.2f, tip (0)); dot (124, 20, 3.2f, tip (1));
            plate (P ("M76 80 L50 72 L70 96 Z M124 80 L150 72 L130 96 Z"), juce::Colour (0xff090909), col::orange, 1.6f);
            plate (P ("M80 70 L120 70 L132 96 L118 170 L100 198 L82 170 L68 96 Z"), juce::Colour (0xff090909), col::orange, 2.6f);
            juce::Path visor;
            visor.addRoundedRectangle (72.0f, 100.0f, 56.0f, 12.0f, 3.0f);
            plate (visor, juce::Colours::black, col::orange, 1.6f);
            const float sx = 74.0f + (std::sin ((float) vis.t * 2.2f) * 0.5f + 0.5f) * 40.0f;
            g.setColour (col::green.withAlpha (0.35f));
            g.fillRect (sx - 2, 100.5f, 16.0f, 11.0f);
            g.setColour (col::green);
            g.fillRect (sx, 102.5f, 12.0f, 7.0f);
            glowLine (P ("M100 70 L100 96 M100 116 L100 188"), col::orange2, 1.0f);
            glowLine (P ("M86 128 L94 128 M106 128 L114 128 M88 140 L94 140 M106 140 L112 140 M90 152 L94 152 M106 152 L110 152"), col::orange2, 1.8f);
            juce::Path core;
            core.addEllipse (95, 175, 10, 10);
            plate (core, juce::Colour (0xff0d0d0d), col::orange2, 1.2f);
            dot (100, 180, hit ? 4.0f : 2.0f, nose);
            break;
        }
        case 2: // GLYPH
        {
            glowLine (P ("M84 72 C52 66 30 44 34 12"), col::orange, 5.0f);
            glowLine (P ("M116 72 C148 66 170 44 166 12"), col::orange, 5.0f);
            glowLine (P ("M60 58 L46 46 M48 40 L34 36 M140 58 L154 46 M152 40 L166 36"), col::orange, 3.6f);
            dot (34, 12, 3.2f, tip (0));
            dot (166, 12, 3.2f, tip (0));
            plate (P ("M62 74 L138 74 L100 200 Z"), juce::Colour (0xff090909), col::orange, 2.6f);
            {
                g.saveState();
                g.reduceClipRegion (juce::Rectangle<int> (74, 80, 52, 9));
                g.setColour (col::orange);
                for (float x = 64.0f; x < 130.0f; x += 8.0f)
                {
                    juce::Path st;
                    st.startNewSubPath (x, 89);
                    st.lineTo (x + 4, 89);
                    st.lineTo (x + 13, 80);
                    st.lineTo (x + 9, 80);
                    st.closeSubPath();
                    g.fillPath (st);
                }
                g.restoreState();
            }
            plate (P ("M100 104 L112 118 L100 132 L88 118 Z"), juce::Colours::black, col::orange2, 1.6f);
            g.setColour (eye.withAlpha (0.35f));
            g.fillPath (P ("M100 107 L108 118 L100 129 L92 118 Z"));
            g.setColour (eye);
            g.fillPath (P ("M100 110 L106 118 L100 126 L94 118 Z"));
            g.setColour (col::darkOrange);
            for (float y = 140.0f; y < 184.0f; y += 6.0f) g.fillRect (99.4f, y, 1.2f, 3.0f);
            dot (100, 190, hit ? 4.0f : 2.0f, nose);
            break;
        }
        default: // ARMOURED
        {
            // HOOK antlers: sweep wide, then the tip hooks back inward
            {
                auto left = P ("M90 76 C64 66 38 52 22 24 C16 14 20 6 30 2 C26 12 28 20 36 30 C50 44 66 50 80 54 L68 38 L84 52 C88 60 92 66 96 72 Z");
                auto right = left;
                right.applyTransform (juce::AffineTransform::scale (-1.0f, 1.0f).translated (200.0f, 0.0f));
                plate (left, juce::Colour (0xff2a1000), col::orange, 2.0f);
                plate (right, juce::Colour (0xff2a1000), col::orange, 2.0f);
            }
            dot (30, 3, 2.8f, tip (0)); dot (68, 38, 2.8f, tip (1));
            dot (170, 3, 2.8f, tip (1)); dot (132, 38, 2.8f, tip (2));
            plate (P ("M72 86 L34 70 L62 104 Z M128 86 L166 70 L138 104 Z"), juce::Colour (0xff1a0b00), col::orange, 1.6f);
            plate (P ("M72 76 L128 76 L142 104 L124 166 L100 200 L76 166 L58 104 Z"), juce::Colour (0xff090909), col::orange, 2.6f);
            plate (P ("M80 82 L120 82 L114 96 L86 96 Z"), juce::Colour (0xff3a1600), col::orange2, 1.0f);
            g.setColour (col::darkOrange);
            g.drawLine (100, 96, 100, 186, 1.2f);
            plate (P ("M70 106 L92 114 L90 121 L68 112 Z M130 106 L108 114 L110 121 L132 112 Z"), juce::Colours::black, col::orange, 1.4f);
            glowLine (P ("M73 110 L89 116 M127 110 L111 116"), eye, 3.0f);
            glowLine (P ("M82 140 L100 132 L118 140 M86 154 L100 148 L114 154"), col::orange2, 1.2f);
            plate (P ("M92 176 L108 176 L104 192 L96 192 Z"), juce::Colour (0xff0d0d0d), nose, 1.8f);
            break;
        }
    }
    g.restoreState();
}

void Panel::paintHeaderStatic (juce::Graphics& g)
{
    // --- title block (paths cached) ---
    for (auto* p : { &titleHold, &titleOver })
    {
        g.setColour (juce::Colour (0xffffb070).withAlpha (0.10f));
        g.strokePath (*p, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved));
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.strokePath (*p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
        g.setColour (col::white);
        g.fillPath (*p);
    }
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.fillRect (titleBarX - 2.0f, 24.0f, 8.0f, 76.0f);
    g.setColour (col::white);
    g.fillRect (titleBarX, 24.0f, 4.0f, 76.0f);
    glowText (g, jpStr ("\xe4\xbf\x9d\xe6\x8c\x81\xe9\x81\x85\xe5\xbb\xb6\xe5\x85\xb1\xe9\xb3\xb4\xe5\x99\xa8"), fonts().serif (15.0f), col::white,
              { titleOverX, titleOverBottom + 5, 200, 18 }, juce::Justification::centredLeft, 0.15f);
    glowText (g, "DELAY / RESONATOR", fonts().mono (10.0f), col::orange2, { titleOverX, titleOverBottom + 25, 200, 12 }, juce::Justification::centredLeft);

    // block borders
    auto vline = [&] (float x)
    {
        g.setColour (col::orange.withAlpha (0.25f));
        g.fillRect (x - 2.0f, 0.0f, 6.0f, 122.0f);
        g.setColour (col::orange);
        g.fillRect (x, 0.0f, 2.0f, 122.0f);
    };
    vline (392.0f);
    vline (1082.0f);
    {
        juce::ColourGradient glow (col::orange.withAlpha (0.45f), 0, 124, juce::Colours::transparentBlack, 0, 136, false);
        g.setGradientFill (glow);
        g.fillRect (0, 124, 1200, 12);
        g.setColour (col::orange);
        g.fillRect (0, 122, 1200, 2);
    }

    // hazard stripes
    {
        g.saveState();
        g.reduceClipRegion (394, 0, 688, 18);
        g.setColour (col::orange);
        for (float x = 394.0f - 24.0f; x < 1082.0f + 24.0f; x += 24.0f)
        {
            juce::Path st;
            st.startNewSubPath (x, 18);
            st.lineTo (x + 12, 18);
            st.lineTo (x + 30, 0);
            st.lineTo (x + 18, 0);
            st.closeSubPath();
            g.fillPath (st);
        }
        g.restoreState();
    }
}

void Panel::paintStatus (juce::Graphics& g)
{
    auto status = [&] (float x, const char* l, const char* jp, const juce::String& value, juce::Colour vc)
    {
        mixedText (g, x, 50, 14, l, col::dim, jpStr (jp), col::dim, 10.0f);
        glowText (g, value, fonts().mono (13.0f), vc, { x, 66, 260, 18 }, juce::Justification::centredLeft);
    };
    const int64_t base = (vis.step >= 0 ? vis.step / 16 : (vis.step - 15) / 16) * 16;
    status (414, "SYNC", "\xe5\x90\x8c\xe6\x9c\x9f", juce::String (vis.bpm, 2) + " BPM - " + juce::String (vis.num) + "/" + juce::String (vis.den), col::green);
    status (604, "STEP", "\xe6\xad\xa9", juce::String (divNames[juce::jlimit (0, 5, vis.divIndex)]) + " - " + juce::String ((int) (vis.step - base) + 1).paddedLeft ('0', 2) + "/16", col::white);
    status (764, "SIGIL", "\xe7\xb4\x8b\xe7\xab\xa0", vis.sigilCode(), col::white);
    // GATE + BANDS boxes
    {
        const bool gateOn = vis.frac < vis.p.gate && vis.bandOn (0, vis.step);
        auto gb = juce::Rectangle<float> (890, 54, 92, 28);
        if (gateOn)
        {
            g.setColour (col::red.withAlpha (0.3f));
            g.fillRect (gb.expanded (4));
            g.setColour (col::red);
            g.fillRect (gb);
        }
        g.setColour (col::red);
        g.drawRect (gb, 2.0f);
        auto mf = fonts().mono (13.0f), sf = fonts().serif (13.0f);
        const juce::Colour tc = gateOn ? juce::Colours::white : juce::Colour (0xffff3355);
        g.setColour (tc);
        g.setFont (mf);
        g.drawText ("GATE", gb.withTrimmedLeft (10).withWidth (40), juce::Justification::centredLeft, false);
        g.setFont (sf);
        g.drawText (jpStr ("\xe8\xb5\xb7\xe5\x8b\x95"), gb.withTrimmedLeft (50).withWidth (40), juce::Justification::centredLeft, false);

        auto bb = juce::Rectangle<float> (990, 54, 80, 28);
        g.setColour (col::orange.withAlpha (0.2f));
        g.drawRect (bb.expanded (2), 3.0f);
        g.setColour (col::orange);
        g.drawRect (bb, 2.0f);
        glowText (g, "BANDS " + juce::String (vis.N).paddedLeft ('0', 3), mf, col::orange2, bb, juce::Justification::centred);
    }

}

} // namespace hv

// ---- editor ---------------------------------------------------------------------------------------
HoldoverEditor::HoldoverEditor (HoldoverProcessor& p) : AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (baseW * 6 / 10, baseH * 6 / 10, baseW * 3 / 2, baseH * 3 / 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
}

HoldoverEditor::~HoldoverEditor() = default;

void HoldoverEditor::resized()
{
    panel.setBounds (0, 0, baseW, baseH);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
}

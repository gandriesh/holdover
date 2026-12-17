#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace hv
{
// ---- palette --------------------------------------------------------------
namespace col
{
    const juce::Colour orange { 0xffff6a00 }, orange2 { 0xffff8c1a }, dim { 0xffb8732e }, white { 0xfff4f4f4 },
        green { 0xff39ff88 }, red { 0xffe0002a }, darkOrange { 0xff5a2600 }, border { 0xff7a3a00 },
        bg { 0xff000000 }, panel { 0xff020302 }, hexLine { 0xff0f2a18 }, greenDim { 0xff1d5a35 };
}

struct Fonts
{
    Fonts();
    juce::Font serif (float em) const;
    juce::Font mono (float em) const;
    juce::Typeface::Ptr serifTf, monoTf;
};
const Fonts& fonts();

float textWidth (const juce::Font& f, const juce::String& s);
// draws text with a soft CRT glow (colour-matched halo)
void glowText (juce::Graphics& g, const juce::String& text, const juce::Font& f, juce::Colour c,
               juce::Rectangle<float> r, juce::Justification j, float glow = 0.22f);
// draws [latin][space][japanese] pieces left to right; returns end x
float mixedText (juce::Graphics& g, float x, float baselineTop, float h, const juce::String& latin, juce::Colour lc,
                 const juce::String& jp, juce::Colour jc, float em);

// ---- look and feel ----------------------------------------------------------
class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float sliderPos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
};

// ---- a labelled bar slider ----------------------------------------------------
class ParamRow : public juce::Component
{
public:
    ParamRow (juce::AudioProcessorValueTreeState&, const juce::String& paramId, juce::String label, juce::String jp,
              bool green = false, float labelEm = 11.0f);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::Slider slider;
    void setActive (bool a) { active = a; slider.getProperties().set ("active", a); repaint(); }
    void setLoop (bool on, float norm);
    int paramIndex() const { return prm != nullptr ? prm->getParameterIndex() : -1; }
    const juce::String& getLabel() const { return label; }
    std::function<void (float)> onGestureStart, onGestureValue;
    std::function<void()> onGestureEnd;

private:
    juce::RangedAudioParameter* prm = nullptr;
    bool dragging = false, loopShown = false;
    float loopNorm = 0;
    juce::String label, jp;
    float em;
    bool active = true;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// ---- on/off button ------------------------------------------------------------
class Toggle : public juce::Button
{
public:
    Toggle (juce::String latin, juce::String jp, juce::Colour onColour);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String latin, jp;
    juce::Colour onColour;
};

// ---- section column -----------------------------------------------------------
struct Section
{
    juce::String num, title, jp;
    std::vector<juce::Component*> items;
    std::vector<int> heights;
};

// ---- six tape machines that loop one knob each ------------------------------------
class TapeDeck : public juce::Component
{
public:
    TapeDeck (HoldoverProcessor& p, std::function<juce::String (int)> nameOf) : proc (p), paramName (std::move (nameOf))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setOpaque (true);
    }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    double t = 0;

private:
    HoldoverProcessor& proc;
    std::function<juce::String (int)> paramName;
};

class LambdaView : public juce::Component
{
public:
    LambdaView() { setOpaque (true); }
    std::function<void (juce::Graphics&)> painter;
    std::function<void()> onClick;
    void paint (juce::Graphics& g) override { if (painter) painter (g); }
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
};

class Column : public juce::Component
{
public:
    Column() { setOpaque (true); setBufferedToImage (true); }
    int gap = 7;
    std::vector<Section> sections;
    void paint (juce::Graphics&) override;
    void resized() override;
    std::vector<juce::Rectangle<int>> headerRects;
};

// ---- shared visual state (computed each frame) -----------------------------------
struct Vis
{
    holdover::Params p;
    const holdover::Engine* engine = nullptr;
    int N = 16, num = 4, den = 4;
    double t = 0;          // seconds (UI clock)
    double ppq = 0, bpm = 120;
    int64_t step = 0;
    float frac = 0;
    double stepMs = 125;
    float attMs = 5, relMs = 150;
    int timeIndex = 7, divIndex = 3;
    float lowN = .3f, highN = .78f, compAmt = 0, tubeAmt = 0, wowAmt = 0, verbAmt = 0;
    bool bandOn (int b, int64_t st) const { return engine->uiStepOn (p, b, N, num, den, st); }
    float env (bool on) const;
    juce::String sigilCode() const;
};

class SigilView : public juce::Component
{
public:
    explicit SigilView (const Vis& v) : vis (v) { setOpaque (true); }
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    const Vis& vis;
    juce::Image background, frame;
    float bgScale = 0;
    void buildBackground (float scale);
    void paintContent (juce::Graphics&);

public:
    std::function<void()> onClick;
    bool lite = false;
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
};

class MatrixView : public juce::Component
{
public:
    MatrixView (const Vis& v, juce::RangedAudioParameter* editBand) : vis (v), editBandParam (editBand) { setOpaque (true); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    const Vis& vis;
    juce::RangedAudioParameter* editBandParam;
    int rowsShown = 12;
    juce::Rectangle<float> gridArea;
};

// ---- small square button ("?", "X") ----------------------------------------------
class SquareButton : public juce::Button
{
public:
    explicit SquareButton (juce::String t) : juce::Button (t) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

// ---- legend overlay -------------------------------------------------------------------
class ManualOverlay : public juce::Component
{
public:
    ManualOverlay();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void()> onClose;

private:
    struct Content : public juce::Component
    {
        int layout (int width);
        void paint (juce::Graphics&) override;
        struct Item { juce::Rectangle<float> nameR, textR; juce::String name; juce::TextLayout text; bool heading = false; juce::String jp; };
        std::vector<Item> items;
    };
    juce::Rectangle<int> frame;
    Content content;
    juce::Viewport viewport;
    SquareButton closeBtn { "CLOSE  X" };
};

// ---- the whole 1200x860 panel ----------------------------------------------------
class Panel : public juce::Component, private juce::Timer
{
public:
    explicit Panel (HoldoverProcessor&);
    ~Panel() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void updateVis();
    void paintHeaderStatic (juce::Graphics&);
    void paintStatus (juce::Graphics&);
    void paintMask (juce::Graphics&, juce::Rectangle<float> area);

    HoldoverProcessor& proc;
    LookAndFeel lnf;
    Vis vis;
    double startMs = 0, lastPpq = -1, lastBlockMs = 0;

    std::vector<std::unique_ptr<ParamRow>> rows;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAtts;
    std::unique_ptr<juce::ParameterAttachment> verbTypeAtt;
    Toggle* verbBtns[3] {};
    SquareButton helpBtn { "?" };
    ManualOverlay manual;
    LambdaView statusView, maskView;
    juce::Path titleHold, titleOver;
    float titleBarX = 0, titleOverX = 0, titleOverBottom = 0;
    struct FxRow { Toggle* toggle; ParamRow* row; };
    std::vector<FxRow> fxRows;

    Column left, right;
    std::unique_ptr<TapeDeck> tapeDeck;
    std::vector<ParamRow*> fxParamRows;
    SigilView sigil { vis };
    std::unique_ptr<MatrixView> matrix;
    juce::Image scanlines;
};
} // namespace hv

class HoldoverEditor : public juce::AudioProcessorEditor
{
public:
    explicit HoldoverEditor (HoldoverProcessor&);
    ~HoldoverEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }

    static constexpr int baseW = 1200, baseH = 860;

private:
    hv::Panel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HoldoverEditor)
};

#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>
static void setP (HoldoverProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    HoldoverProcessor p;
    p.setPlayConfigDetails (2, 2, 48000, 256);
    p.prepareToPlay (48000, 256);
    juce::AudioBuffer<float> buf (2, 256); juce::MidiBuffer midi; juce::Random r;
    for (int bands : { 16, 128 })
    {
        setP (p, "bands", (float) bands);
        for (auto* id : { "tubeon", "wobon", "compon", "verbon" }) setP (p, id, 1.0f);
        auto t0 = juce::Time::getMillisecondCounterHiRes();
        const int blocks = 48000 * 5 / 256;
        for (int k = 0; k < blocks; ++k)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) buf.setSample (c, i, r.nextFloat() * 0.2f - 0.1f);
            p.processBlock (buf, midi);
        }
        printf ("audio %3d bands: %.1f%% of one core\n", bands, (juce::Time::getMillisecondCounterHiRes() - t0) / 5000.0 * 100.0);
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    for (float scale : { 1.0f, 2.0f })
    {
        juce::Image img (juce::Image::ARGB, (int) (1200 * scale), (int) (860 * scale), true);
        auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int k = 0; k < 30; ++k)
        {
            juce::Graphics g (img);
            g.addTransform (juce::AffineTransform::scale (scale));
            ed->paintEntireComponent (g, true);
        }
        printf ("full frame x%.0f: %.1f ms\n", scale, (juce::Time::getMillisecondCounterHiRes() - t0) / 30.0);
    }
    // per-component cost (what the timer repaints each frame)
    for (auto* c : ed->getChildren()[0]->getChildren())
    {
        for (float sc : { 1.0f, 2.0f }) {
        juce::Image img (juce::Image::ARGB, (int) (c->getWidth() * sc), (int) (c->getHeight() * sc), true);
        auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int k = 0; k < 30; ++k) { juce::Graphics g (img); g.addTransform (juce::AffineTransform::scale (sc)); c->paintEntireComponent (g, true); }
        printf ("  %-12s %4dx%-4d x%.0f: %.2f ms\n", typeid (*c).name() + 4, c->getWidth(), c->getHeight(), sc, (juce::Time::getMillisecondCounterHiRes() - t0) / 30.0); }
    }
}

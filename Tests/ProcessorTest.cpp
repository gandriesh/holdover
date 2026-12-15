#include "../Source/PluginProcessor.h"
#include <cstdio>
static void setP (HoldoverProcessor& p, const char* id, float v)
{ auto* prm = p.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); }
static float getP (HoldoverProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }
int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    int fails = 0;
    auto check = [&] (bool ok, const char* what) { printf ("%s %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++fails; };
    {
        HoldoverProcessor p;
        p.setPlayConfigDetails (2, 2, 44100, 512);
        p.prepareToPlay (44100, 512);
        juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; juce::Random r (1);
        float peak = 0; bool finite = true;
        for (int bands : { 3, 128, 40 })
        {
            const bool fx = bands == 128;
            for (auto* id : { "tubeon", "wobon", "compon", "verbon" }) setP (p, id, fx ? 1.0f : 0.0f);
            if (fx)
            {
                setP (p, "tubedrive", 24.0f); setP (p, "wow", 1.0f); setP (p, "flutter", 1.0f); setP (p, "wobtarget", 1.0f);
                setP (p, "compmakeup", 24.0f); setP (p, "comppos", 1.0f); setP (p, "verbdecay", 1.0f); setP (p, "verbmix", 1.0f);
                setP (p, "verbtype", (float) (bands % 2));
            }
            setP (p, "bands", (float) bands); setP (p, "resonance", 1.0f); setP (p, "feedback", 1.0f);
            for (int k = 0; k < 200; ++k)
            {
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) buf.setSample (c, i, r.nextFloat() * 2 - 1);
                p.processBlock (buf, midi);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { float v = buf.getSample (c, i); finite &= std::isfinite (v); peak = std::max (peak, std::abs (v)); }
            }
        }
        check (finite, "output finite: max resonance+feedback, all effects maxed, band count changes");
        printf ("     peak=%.2f\n", peak);
        check (peak < 20.0f, "feedback stays bounded");

        // edit band 5 then band 9, then come back to 5
        setP (p, "editband", 5); juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        setP (p, "blevel", -12.0f); setP (p, "batt", 4.0f);
        setP (p, "editband", 9); juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        check (std::abs (getP (p, "blevel")) < 0.01f, "band 9 sliders show defaults");
        setP (p, "bseed", 7);
        setP (p, "editband", 5); juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        check (std::abs (getP (p, "blevel") + 12.0f) < 0.1f && std::abs (getP (p, "batt") - 4.0f) < 0.05f, "band 5 values remembered");

        juce::MemoryBlock mb; p.getStateInformation (mb);
        HoldoverProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        setP (q, "editband", 9); juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        check ((int) getP (q, "bseed") == 7, "band 9 variant restored from saved state");
        check ((int) getP (q, "bands") == 40, "bands restored");
    }
    printf (fails ? "FAILED\n" : "ALL PASSED\n");
    return fails;
}

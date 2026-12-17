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
    {
        // tape machine: arm, record a knob gesture, loop it, save/restore, erase
        HoldoverProcessor p;
        p.setPlayConfigDetails (2, 2, 48000, 480);
        p.prepareToPlay (48000, 480);
        auto* prm = p.apvts.getParameter ("density");
        const int ix = prm->getParameterIndex();
        p.tapeClick (2);
        check (p.getTapeInfo (2).state == HoldoverProcessor::tapeArmed, "tape armed by click");
        p.tapeGestureStart (ix, 0.1f);
        check (p.getTapeInfo (2).state == HoldoverProcessor::tapeRecording, "touching a knob starts recording");
        for (int k = 1; k <= 30; ++k) { juce::Thread::sleep (10); p.tapeGestureValue (ix, 0.1f + 0.025f * k); }
        p.tapeGestureEnd (ix);
        auto info = p.getTapeInfo (2);
        check (info.state == HoldoverProcessor::tapePlaying, "release starts the loop");
        printf ("     loop length %.2f s\n", info.lengthSec);
        check (info.lengthSec > 0.2f && info.lengthSec < 1.5f, "loop length = gesture length");
        juce::AudioBuffer<float> buf (2, 480); juce::MidiBuffer midi;
        float mn = 1, mx = 0;
        for (int k = 0; k < 200; ++k) { buf.clear(); p.processBlock (buf, midi); float v = p.loopValue (ix); mn = std::min (mn, v); mx = std::max (mx, v); }
        printf ("     loop range %.2f..%.2f\n", mn, mx);
        check (p.loopDrives (ix) && mn < 0.2f && mx > 0.7f, "loop plays the recorded movement");
        check (std::abs (p.readParams().density - prm->convertFrom0to1 (p.loopValue (ix))) < 0.02f, "loop drives the sound");
        p.tapeGestureStart (ix, 0.5f);
        check (! p.loopDrives (ix), "hand on the knob: loop yields");
        p.tapeGestureEnd (ix);
        buf.clear(); p.processBlock (buf, midi);
        check (p.loopDrives (ix), "released: loop resumes");
        juce::MemoryBlock mb; p.getStateInformation (mb);
        HoldoverProcessor q; q.setPlayConfigDetails (2, 2, 48000, 480); q.prepareToPlay (48000, 480);
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.getTapeInfo (2).state == HoldoverProcessor::tapePlaying && std::abs (q.getTapeInfo (2).lengthSec - info.lengthSec) < 0.02f, "loop saved with the project");
        p.tapeClick (2);
        buf.clear(); p.processBlock (buf, midi);
        check (p.getTapeInfo (2).state == HoldoverProcessor::tapeEmpty && ! p.loopDrives (ix), "click erases the loop");
    }
    {
        // render the editor to PNG (visual check)
        HoldoverProcessor p;
        p.setPlayConfigDetails (2, 2, 48000, 512);
        p.prepareToPlay (48000, 512);
        setP (p, "tubeon", 1); setP (p, "verbon", 1); setP (p, "feedback", 0.6f);
        { auto* d = p.apvts.getParameter ("density"); int ix = d->getParameterIndex();
          p.tapeClick (0); p.tapeGestureStart (ix, 0.2f); juce::Thread::sleep (300); p.tapeGestureValue (ix, 0.8f); p.tapeGestureEnd (ix);
          p.tapeClick (1);
          auto* f = p.apvts.getParameter ("feedback"); int fx = f->getParameterIndex();
          p.tapeClick (2); p.tapeGestureStart (fx, 0.3f); }
        juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
        for (int k = 0; k < 40; ++k) { buf.clear(); p.processBlock (buf, midi); }
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
        for (auto scale : { 1.0f, 0.75f })
        {
            ed->setSize ((int) (1200 * scale), (int) (860 * scale));
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::File f ("/home/claude/editor_" + juce::String (scale, 2) + ".png");
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
            check (img.getWidth() == (int) (1200 * scale), "editor renders");
        }
        ed->setSize (1200, 860);
        for (int m = 0; m < 3; ++m)
        {
            p.maskStyle = m;
            auto img = ed->createComponentSnapshot ({ 1080, 0, 120, 124 }, true, 3.0f);
            juce::File f ("/home/claude/mask_" + juce::String (m) + ".png");
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
        }
        {
            p.maskStyle = 2;
            juce::MemoryBlock mb; p.getStateInformation (mb);
            HoldoverProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
            check (q.maskStyle.load() == 2, "emblem choice saved with the project");
            p.maskStyle = 0;
        }
        if (auto* help = dynamic_cast<juce::Button*> (ed->getChildComponent (0)->findChildWithID ("help")))
            help->triggerClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        {
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::File f ("/home/claude/editor_manual.png");
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
        }
    }
    printf (fails ? "FAILED\n" : "ALL PASSED\n");
    return fails;
}

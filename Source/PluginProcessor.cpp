#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
using APF = juce::AudioParameterFloat;
using API = juce::AudioParameterInt;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;
using PID = juce::ParameterID;
using NR = juce::NormalisableRange<float>;

const juce::StringArray delayNames { "1/64", "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D",
                                     "1/4T", "1/4", "1/4D", "1/2", "1/2D", "1 bar", "2 bars" };
const double delayQuarters[] { 0.0625, 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75,
                               2.0 / 3.0, 1.0, 1.5, 2.0, 3.0, 4.0, 8.0 };
const juce::StringArray divNames { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
const int divSteps[] { 1, 2, 3, 4, 6, 8 };
const char* groupIds[] { "low", "mid", "high" };
const char* groupNames[] { "Low", "Mid", "High" };

NR msRange (float lo, float hi, float centre)
{
    NR r (lo, hi);
    r.setSkewForCentre (centre);
    return r;
}
NR hzRange (float lo, float hi)
{
    NR r (lo, hi);
    r.setSkewForCentre (std::sqrt (lo * hi));
    return r;
}
NR multRange() // 0.125x .. 8x, centred at 1x
{
    return NR (0.125f, 8.0f,
               [] (float s, float e, float v) { return s * std::pow (e / s, v); },
               [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); });
}
juce::AudioParameterFloatAttributes msAttr()
{
    return juce::AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (
        [] (float v, int) { return v < 10.0f ? juce::String (v, 1) : juce::String ((int) std::round (v)); });
}
juce::AudioParameterFloatAttributes pctAttr()
{
    return juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (
        [] (float v, int) { return juce::String ((int) std::round (v * 100.0f)); });
}
juce::AudioParameterFloatAttributes multAttr()
{
    return juce::AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return "x" + juce::String (v, v < 1.0f ? 2 : 1); });
}
juce::AudioParameterFloatAttributes dbAttr()
{
    return juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (
        [] (float v, int) { return v <= -59.5f ? juce::String ("-inf") : juce::String (v, 1); });
}
float dbToGain (float db) { return db <= -59.5f ? 0.0f : juce::Decibels::decibelsToGain (db); }
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout HoldoverProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&] (auto p) { l.add (std::move (p)); };

    // Delay
    add (std::make_unique<APC> (PID { "time", 1 }, "Delay Time", delayNames, 7));
    add (std::make_unique<APF> (PID { "feedback", 1 }, "Feedback", NR (0.0f, 1.0f), 0.55f, pctAttr()));
    add (std::make_unique<APC> (PID { "fbpath", 1 }, "Feedback Path", juce::StringArray { "Post-gate", "Pre-gate" }, 0));
    add (std::make_unique<APB> (PID { "hold", 1 }, "Hold", false));

    // Resonator bank
    add (std::make_unique<API> (PID { "bands", 1 }, "Bands", holdover::kMinBands, holdover::kMaxBands, 8));
    add (std::make_unique<APF> (PID { "lowfreq", 1 }, "Low Freq", hzRange (20.0f, 2000.0f), 80.0f,
                                juce::AudioParameterFloatAttributes().withLabel ("Hz")));
    add (std::make_unique<APF> (PID { "highfreq", 1 }, "High Freq", hzRange (300.0f, 20000.0f), 8000.0f,
                                juce::AudioParameterFloatAttributes().withLabel ("Hz")));
    add (std::make_unique<APF> (PID { "resonance", 1 }, "Resonance", NR (0.0f, 1.0f), 0.5f, pctAttr()));
    add (std::make_unique<APF> (PID { "stereo", 1 }, "Stereo Spread", NR (0.0f, 1.0f), 0.5f, pctAttr()));

    // Rhythm
    add (std::make_unique<APC> (PID { "division", 1 }, "Step", divNames, 3));
    add (std::make_unique<API> (PID { "barsmin", 1 }, "Bars Min", 2, 8, 2));
    add (std::make_unique<API> (PID { "barsmax", 1 }, "Bars Max", 2, 8, 4));
    add (std::make_unique<APF> (PID { "density", 1 }, "Density", NR (0.0f, 1.0f), 0.5f, pctAttr()));
    add (std::make_unique<APF> (PID { "variation", 1 }, "Rhythm Variation", NR (0.0f, 1.0f), 0.7f, pctAttr()));
    add (std::make_unique<APF> (PID { "gate", 1 }, "Gate Length", NR (0.02f, 1.0f), 0.6f, pctAttr()));
    add (std::make_unique<APF> (PID { "swing", 1 }, "Swing", NR (0.0f, 1.0f), 0.0f, pctAttr()));
    add (std::make_unique<APF> (PID { "groove", 1 }, "Groove Spread", NR (0.0f, 1.0f), 0.0f, pctAttr()));
    add (std::make_unique<API> (PID { "pseed", 1 }, "Pattern Seed", 1, 999, 1));

    // Envelopes
    add (std::make_unique<APF> (PID { "attack", 1 }, "Attack", msRange (0.1f, 2000.0f, 40.0f), 5.0f, msAttr()));
    add (std::make_unique<APF> (PID { "attspread", 1 }, "Attack Random", NR (0.0f, 1.0f), 0.0f, pctAttr()));
    add (std::make_unique<APF> (PID { "release", 1 }, "Fade Out", msRange (1.0f, 5000.0f, 250.0f), 150.0f, msAttr()));
    add (std::make_unique<APF> (PID { "relspread", 1 }, "Fade Out Random", NR (0.0f, 1.0f), 0.0f, pctAttr()));
    add (std::make_unique<API> (PID { "eseed", 1 }, "Envelope Seed", 1, 999, 1));

    // Groups
    for (int g = 0; g < 3; ++g)
    {
        juce::String id (groupIds[g]), nm (groupNames[g]);
        add (std::make_unique<APF> (PID { id + "dens", 1 }, nm + " Density +/-", NR (-1.0f, 1.0f), 0.0f, pctAttr()));
        add (std::make_unique<APF> (PID { id + "level", 1 }, nm + " Level", NR (-60.0f, 12.0f), 0.0f, dbAttr()));
        add (std::make_unique<APF> (PID { id + "att", 1 }, nm + " Attack x", multRange(), 1.0f, multAttr()));
        add (std::make_unique<APF> (PID { id + "rel", 1 }, nm + " Fade Out x", multRange(), 1.0f, multAttr()));
    }

    // Single band editing
    add (std::make_unique<API> (PID { "editband", 1 }, "Edit Band #", 1, holdover::kMaxBands, 1));
    add (std::make_unique<APF> (PID { "bdens", 1 }, "Band Density +/-", NR (-1.0f, 1.0f), 0.0f, pctAttr()));
    add (std::make_unique<APF> (PID { "blevel", 1 }, "Band Level", NR (-60.0f, 12.0f), 0.0f, dbAttr()));
    add (std::make_unique<APF> (PID { "batt", 1 }, "Band Attack x", multRange(), 1.0f, multAttr()));
    add (std::make_unique<APF> (PID { "brel", 1 }, "Band Fade Out x", multRange(), 1.0f, multAttr()));
    add (std::make_unique<API> (PID { "bseed", 1 }, "Band Rhythm Variant", 0, 99, 0));

    // Tube saturation
    add (std::make_unique<APB> (PID { "tubeon", 1 }, "Tube On", false));
    add (std::make_unique<APF> (PID { "tubedrive", 1 }, "Tube Drive", NR (0.0f, 24.0f), 6.0f,
                                juce::AudioParameterFloatAttributes().withLabel ("dB")));
    add (std::make_unique<APF> (PID { "tubewarmth", 1 }, "Tube Warmth", NR (0.0f, 1.0f), 0.5f, pctAttr()));

    // Tape wobble
    add (std::make_unique<APB> (PID { "wobon", 1 }, "Wobble On", false));
    add (std::make_unique<APF> (PID { "wow", 1 }, "Wow", NR (0.0f, 1.0f), 0.3f, pctAttr()));
    add (std::make_unique<APF> (PID { "wowrate", 1 }, "Wow Rate", hzRange (0.1f, 4.0f), 0.6f,
                                juce::AudioParameterFloatAttributes().withLabel ("Hz")));
    add (std::make_unique<APF> (PID { "flutter", 1 }, "Flutter", NR (0.0f, 1.0f), 0.2f, pctAttr()));
    add (std::make_unique<APC> (PID { "wobtarget", 1 }, "Wobble Target", juce::StringArray { "Delay repeats", "Whole output" }, 0));

    // Compressor
    add (std::make_unique<APB> (PID { "compon", 1 }, "Comp On", false));
    add (std::make_unique<APF> (PID { "compthr", 1 }, "Comp Threshold", NR (-48.0f, 0.0f), -18.0f,
                                juce::AudioParameterFloatAttributes().withLabel ("dB")));
    add (std::make_unique<APF> (PID { "compratio", 1 }, "Comp Ratio", msRange (1.0f, 20.0f, 4.0f), 3.0f,
                                juce::AudioParameterFloatAttributes().withLabel (":1")));
    add (std::make_unique<APF> (PID { "compatt", 1 }, "Comp Attack", msRange (0.1f, 200.0f, 10.0f), 10.0f, msAttr()));
    add (std::make_unique<APF> (PID { "comprel", 1 }, "Comp Release", msRange (10.0f, 2000.0f, 150.0f), 120.0f, msAttr()));
    add (std::make_unique<APF> (PID { "compmakeup", 1 }, "Comp Makeup", NR (0.0f, 24.0f), 0.0f,
                                juce::AudioParameterFloatAttributes().withLabel ("dB")));
    add (std::make_unique<APC> (PID { "comppos", 1 }, "Comp Position", juce::StringArray { "Wet only", "Whole output" }, 0));

    // Reverb
    add (std::make_unique<APB> (PID { "verbon", 1 }, "Reverb On", false));
    add (std::make_unique<APC> (PID { "verbtype", 1 }, "Reverb Type", juce::StringArray { "Plate", "Spring", "Space" }, 0));
    add (std::make_unique<APF> (PID { "verbsize", 1 }, "Reverb Size", NR (0.0f, 1.0f), 0.5f, pctAttr()));
    add (std::make_unique<APF> (PID { "verbdecay", 1 }, "Reverb Decay", NR (0.0f, 1.0f), 0.5f, pctAttr()));
    add (std::make_unique<APF> (PID { "verbdamp", 1 }, "Reverb Damping", NR (0.0f, 1.0f), 0.5f, pctAttr()));
    add (std::make_unique<APF> (PID { "verbpre", 1 }, "Reverb Pre-delay", NR (0.0f, 100.0f), 10.0f, msAttr()));
    add (std::make_unique<APF> (PID { "verbmix", 1 }, "Reverb Amount", NR (0.0f, 1.0f), 0.3f, pctAttr()));

    // Output
    add (std::make_unique<APF> (PID { "mix", 1 }, "Dry/Wet", NR (0.0f, 1.0f), 0.5f, pctAttr()));
    add (std::make_unique<APF> (PID { "output", 1 }, "Output", NR (-60.0f, 12.0f), 0.0f, dbAttr()));
    // added in 0.5 (kept at the end so older projects and automation stay aligned)
    add (std::make_unique<APF> (PID { "glide", 1 }, "Time Glide", msRange (10.0f, 3000.0f, 500.0f), 600.0f, msAttr()));
    return l;
}

static const char* bandParamIds[] { "bdens", "blevel", "batt", "brel", "bseed" };

HoldoverProcessor::HoldoverProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "HOLDOVER", createLayout())
{
    for (auto* id : bandParamIds)
        apvts.addParameterListener (id, this);
    for (int i = 0; i < maxParams; ++i) { loopVal[i] = 0.0f; loopOn[i] = false; held[i] = false; }
    for (auto& t : tapes) t.data.assign ((size_t) (tapeRate * tapeMaxSeconds) + 4, 0.0f);
    startTimerHz (20);
}

HoldoverProcessor::~HoldoverProcessor()
{
    stopTimer();
    for (auto* id : bandParamIds)
        apvts.removeParameterListener (id, this);
}

bool HoldoverProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void HoldoverProcessor::prepareToPlay (double sampleRate, int)
{
    sampleRateForTapes = sampleRate;
    engine.prepare (sampleRate);
}

holdover::Params HoldoverProcessor::readParams() const
{
    auto f = [this] (const char* id)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            const int ix = prm->getParameterIndex();
            if (ix >= 0 && ix < maxParams && loopOn[ix].load (std::memory_order_relaxed) && ! held[ix].load (std::memory_order_relaxed))
                return prm->convertFrom0to1 (loopVal[ix].load (std::memory_order_relaxed));
        }
        return apvts.getRawParameterValue (id)->load();
    };
    auto i = [&] (const char* id) { return (int) std::round (f (id)); };
    holdover::Params p;
    p.delayQuarters = delayQuarters[juce::jlimit (0, delayNames.size() - 1, i ("time"))];
    p.feedback = f ("feedback");
    p.glideSec = f ("glide") * 0.001f;
    p.fbPreGate = i ("fbpath") == 1;
    p.hold = f ("hold") > 0.5f;
    p.bands = i ("bands");
    p.lowFreq = f ("lowfreq");
    p.highFreq = f ("highfreq");
    p.resonance = f ("resonance");
    p.stereo = f ("stereo");
    p.stepsPerQuarter = divSteps[juce::jlimit (0, divNames.size() - 1, i ("division"))];
    p.barsMin = i ("barsmin");
    p.barsMax = i ("barsmax");
    p.density = f ("density");
    p.variation = f ("variation");
    p.gate = f ("gate");
    p.swing = f ("swing");
    p.grooveSpread = f ("groove");
    p.patternSeed = i ("pseed");
    p.attackMs = f ("attack");
    p.attackSpread = f ("attspread");
    p.releaseMs = f ("release");
    p.releaseSpread = f ("relspread");
    p.envSeed = i ("eseed");
    for (int g = 0; g < 3; ++g)
    {
        juce::String id (groupIds[g]);
        p.groupDensity[g] = f ((id + "dens").toRawUTF8());
        p.groupLevel[g] = dbToGain (f ((id + "level").toRawUTF8()));
        p.groupAttack[g] = f ((id + "att").toRawUTF8());
        p.groupRelease[g] = f ((id + "rel").toRawUTF8());
    }
    p.tubeOn = f ("tubeon") > 0.5f;
    p.tubeDrive = juce::Decibels::decibelsToGain (f ("tubedrive"));
    p.tubeWarmth = f ("tubewarmth");
    p.wobbleOn = f ("wobon") > 0.5f;
    p.wow = f ("wow");
    p.wowRate = f ("wowrate");
    p.flutter = f ("flutter");
    p.wobbleAll = i ("wobtarget") == 1;
    p.compOn = f ("compon") > 0.5f;
    p.compThr = f ("compthr");
    p.compRatio = f ("compratio");
    p.compAtt = f ("compatt");
    p.compRel = f ("comprel");
    p.compMakeup = f ("compmakeup");
    p.compMaster = i ("comppos") == 1;
    p.verbOn = f ("verbon") > 0.5f;
    p.verbType = i ("verbtype");
    p.verbSize = f ("verbsize");
    p.verbDecay = f ("verbdecay");
    p.verbDamp = f ("verbdamp");
    p.verbPre = f ("verbpre");
    p.verbMix = f ("verbmix");
    p.mix = f ("mix");
    p.output = dbToGain (f ("output"));
    return p;
}

void HoldoverProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);

    holdover::Transport t;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            if (auto sig = pos->getTimeSignature()) { t.num = sig->numerator; t.den = sig->denominator; }
            if (auto ppq = pos->getPpqPosition())
            {
                t.ppq = *ppq;
                t.hostPlaying = pos->getIsPlaying();
            }
        }
    }

    runTapes (n);
    const auto params = readParams();
    uiNum.store (t.num, std::memory_order_relaxed);
    uiDen.store (t.den, std::memory_order_relaxed);
    uiBlockTimeMs.store (juce::Time::getMillisecondCounterHiRes(), std::memory_order_relaxed);
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    if (R != nullptr)
    {
        engine.process (L, R, n, params, t);
    }
    else
    {
        juce::HeapBlock<float> tmp ((size_t) n);
        std::memcpy (tmp.get(), L, sizeof (float) * (size_t) n);
        engine.process (L, tmp.get(), n, params, t);
        for (int i = 0; i < n; ++i) L[i] = 0.5f * (L[i] + tmp[i]);
    }
}

// --- single-band editing ---------------------------------------------------
// The "Band ..." sliders always show the band chosen in "Edit Band #".
// Moving them stores the value for that band only.

void HoldoverProcessor::parameterChanged (const juce::String& id, float v)
{
    if (syncingBandParams.load()) return;
    const int b = editBandShown.load();
    if (b < 0 || b >= holdover::kMaxBands) return;
    auto& o = engine.overrides[b];
    if (id == "bdens") o.density = v;
    else if (id == "blevel") o.level = dbToGain (v);
    else if (id == "batt") o.attack = v;
    else if (id == "brel") o.release = v;
    else if (id == "bseed") o.seed = (int) std::round (v);
}

void HoldoverProcessor::timerCallback()
{
    const int b = (int) std::round (apvts.getRawParameterValue ("editband")->load()) - 1;
    if (b == editBandShown.load()) return;

    syncingBandParams = true;
    editBandShown = b;
    const auto& o = engine.overrides[b];
    const float lvl = o.level.load();
    const float values[] { o.density.load(),
                           lvl <= 0.0f ? -60.0f : juce::Decibels::gainToDecibels (lvl),
                           o.attack.load(), o.release.load(), (float) o.seed.load() };
    for (int k = 0; k < 5; ++k)
        if (auto* p = apvts.getParameter (bandParamIds[k]))
            p->setValueNotifyingHost (p->convertTo0to1 (values[k]));
    syncingBandParams = false;
}

// --- state -------------------------------------------------------------------

void HoldoverProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("BANDS"), nullptr);
    juce::ValueTree bands ("BANDS");
    for (int b = 0; b < holdover::kMaxBands; ++b)
    {
        const auto& o = engine.overrides[b];
        if (o.density.load() == 0.0f && o.level.load() == 1.0f && o.attack.load() == 1.0f
            && o.release.load() == 1.0f && o.seed.load() == 0)
            continue;
        juce::ValueTree t ("BAND");
        t.setProperty ("i", b, nullptr);
        t.setProperty ("dens", o.density.load(), nullptr);
        t.setProperty ("level", o.level.load(), nullptr);
        t.setProperty ("att", o.attack.load(), nullptr);
        t.setProperty ("rel", o.release.load(), nullptr);
        t.setProperty ("seed", o.seed.load(), nullptr);
        bands.addChild (t, -1, nullptr);
    }
    state.addChild (bands, -1, nullptr);
    state.removeChild (state.getChildWithName ("TAPES"), nullptr);
    saveTapes (state);
    state.setProperty ("maskStyle", maskStyle.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void HoldoverProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType (apvts.state.getType())) return;

    for (auto& o : engine.overrides)
    {
        o.density = 0.0f; o.level = 1.0f; o.attack = 1.0f; o.release = 1.0f; o.seed = 0;
    }
    auto bands = state.getChildWithName ("BANDS");
    for (auto t : bands)
    {
        const int b = t.getProperty ("i", -1);
        if (b < 0 || b >= holdover::kMaxBands) continue;
        auto& o = engine.overrides[b];
        o.density = (float) t.getProperty ("dens", 0.0f);
        o.level = (float) t.getProperty ("level", 1.0f);
        o.attack = (float) t.getProperty ("att", 1.0f);
        o.release = (float) t.getProperty ("rel", 1.0f);
        o.seed = (int) t.getProperty ("seed", 0);
    }
    state.removeChild (bands, nullptr);
    loadTapes (state.getChildWithName ("TAPES"));
    maskStyle = juce::jlimit (0, 2, (int) state.getProperty ("maskStyle", 0));
    state.removeProperty ("maskStyle", nullptr);
    state.removeChild (state.getChildWithName ("TAPES"), nullptr);

    syncingBandParams = true;
    apvts.replaceState (state);
    syncingBandParams = false;
    editBandShown = -1; // timer re-syncs the band sliders
}

// --- tape machines -------------------------------------------------------------------

HoldoverProcessor::TapeInfo HoldoverProcessor::getTapeInfo (int i) const
{
    TapeInfo info;
    if (i < 0 || i >= numTapes) return info;
    const auto& t = tapes[i];
    info.state = t.state.load();
    info.param = t.param;
    info.lengthSec = (float) t.len / (float) tapeRate;
    info.phaseSec = t.uiPhase.load();
    if (info.state == tapeRecording)
        info.recSec = (float) ((juce::Time::getMillisecondCounterHiRes() - t.recStartMs) / 1000.0);
    return info;
}

void HoldoverProcessor::clearTape (Tape& t)
{
    const juce::SpinLock::ScopedLockType sl (tapeLock);
    if (t.param >= 0 && t.param < maxParams) loopOn[t.param] = false;
    t.state = tapeEmpty;
    t.param = -1;
    t.len = 0;
    t.phase = 0;
    t.events.clear();
}

void HoldoverProcessor::tapeClick (int i)
{
    if (i < 0 || i >= numTapes) return;
    auto& t = tapes[i];
    switch (t.state.load())
    {
        case tapeEmpty: t.state = tapeArmed; break;
        case tapeArmed: t.state = tapeEmpty; break;
        case tapeRecording: break; // finishes when the knob is released
        case tapePlaying: clearTape (t); break;
        default: break;
    }
}

void HoldoverProcessor::tapeGestureStart (int ix, float norm)
{
    if (ix < 0 || ix >= maxParams) return;
    held[ix] = true; // the hand wins over any loop on this knob
    for (auto& t : tapes)
        if (t.state.load() == tapeRecording) return; // one recording at a time
    for (auto& t : tapes)
    {
        if (t.state.load() != tapeArmed) continue;
        // a new recording takes this knob over from any older loop
        for (auto& o : tapes)
            if (&o != &t && o.state.load() == tapePlaying && o.param == ix) clearTape (o);
        t.param = ix;
        t.events.clear();
        t.recStartMs = juce::Time::getMillisecondCounterHiRes();
        t.events.push_back ({ 0.0, norm });
        t.state = tapeRecording;
        return;
    }
}

void HoldoverProcessor::tapeGestureValue (int ix, float norm)
{
    for (auto& t : tapes)
    {
        if (t.state.load() != tapeRecording || t.param != ix) continue;
        const double el = (juce::Time::getMillisecondCounterHiRes() - t.recStartMs) / 1000.0;
        t.events.push_back ({ el, norm });
        if (el >= tapeMaxSeconds) finishRecording (t); // memory full: loop starts, hand still wins until release
    }
}

void HoldoverProcessor::tapeGestureEnd (int ix)
{
    for (auto& t : tapes)
        if (t.state.load() == tapeRecording && t.param == ix)
        {
            const double el = (juce::Time::getMillisecondCounterHiRes() - t.recStartMs) / 1000.0;
            if (! t.events.empty()) t.events.push_back ({ juce::jmin ((double) tapeMaxSeconds, el), t.events.back().second });
            finishRecording (t);
        }
    if (ix >= 0 && ix < maxParams) held[ix] = false;
}

void HoldoverProcessor::finishRecording (Tape& t)
{
    const double total = juce::jlimit (0.05, (double) tapeMaxSeconds, t.events.empty() ? 0.05 : t.events.back().first);
    const int len = juce::jlimit (2, (int) t.data.size(), (int) std::round (total * tapeRate));
    std::vector<float> d ((size_t) len);
    size_t e = 0;
    for (int k = 0; k < len; ++k)
    {
        const double tk = (double) k / tapeRate;
        while (e + 1 < t.events.size() && t.events[e + 1].first <= tk) ++e;
        if (e + 1 < t.events.size())
        {
            const auto& a = t.events[e];
            const auto& b = t.events[e + 1];
            const double span = juce::jmax (1.0e-6, b.first - a.first);
            d[(size_t) k] = (float) (a.second + (b.second - a.second) * juce::jlimit (0.0, 1.0, (tk - a.first) / span));
        }
        else
            d[(size_t) k] = t.events.empty() ? 0.0f : t.events[e].second;
    }
    {
        const juce::SpinLock::ScopedLockType sl (tapeLock);
        std::copy (d.begin(), d.end(), t.data.begin());
        t.len = len;
        t.phase = 0;
        t.state = tapePlaying;
    }
    t.events.clear();
}

void HoldoverProcessor::runTapes (int numSamples)
{
    const juce::SpinLock::ScopedTryLockType sl (tapeLock);
    if (! sl.isLocked()) return; // keep last values this block
    bool used[maxParams] = {};
    const double dt = numSamples / juce::jmax (1.0, sampleRateForTapes);
    for (auto& t : tapes)
    {
        if (t.state.load (std::memory_order_relaxed) != tapePlaying || t.len < 2 || t.param < 0 || t.param >= maxParams) continue;
        const double length = (double) t.len / tapeRate;
        t.phase = std::fmod (t.phase + dt, length);
        const double pos = t.phase * tapeRate;
        const int i0 = (int) pos % t.len;
        const int i1 = (i0 + 1) % t.len;
        const float fr = (float) (pos - std::floor (pos));
        loopVal[t.param].store (t.data[(size_t) i0] + fr * (t.data[(size_t) i1] - t.data[(size_t) i0]), std::memory_order_relaxed);
        used[t.param] = true;
        t.uiPhase.store ((float) t.phase, std::memory_order_relaxed);
    }
    for (int i = 0; i < maxParams; ++i)
        loopOn[i].store (used[i], std::memory_order_relaxed);
}

bool HoldoverProcessor::loopDrives (int ix) const
{
    return ix >= 0 && ix < maxParams && loopOn[ix].load() && ! held[ix].load();
}

float HoldoverProcessor::loopValue (int ix) const
{
    return ix >= 0 && ix < maxParams ? loopVal[ix].load() : 0.0f;
}

void HoldoverProcessor::saveTapes (juce::ValueTree& state) const
{
    juce::ValueTree tv ("TAPES");
    auto& params = getParameters();
    for (int i = 0; i < numTapes; ++i)
    {
        const auto& t = tapes[i];
        if (t.state.load() != tapePlaying || t.param < 0 || t.param >= params.size()) continue;
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (params[t.param]);
        if (rp == nullptr) continue;
        juce::StringArray vals;
        for (int k = 0; k < t.len; ++k) vals.add (juce::String (t.data[(size_t) k], 4));
        juce::ValueTree c ("TAPE");
        c.setProperty ("slot", i, nullptr);
        c.setProperty ("param", rp->getParameterID(), nullptr);
        c.setProperty ("data", vals.joinIntoString (","), nullptr);
        tv.addChild (c, -1, nullptr);
    }
    state.addChild (tv, -1, nullptr);
}

void HoldoverProcessor::loadTapes (const juce::ValueTree& tv)
{
    for (auto& t : tapes) clearTape (t);
    if (! tv.isValid()) return;
    for (auto c : tv)
    {
        const int slot = c.getProperty ("slot", -1);
        if (slot < 0 || slot >= numTapes) continue;
        auto* prm = apvts.getParameter (c.getProperty ("param").toString());
        if (prm == nullptr) continue;
        juce::StringArray vals;
        vals.addTokens (c.getProperty ("data").toString(), ",", {});
        auto& t = tapes[slot];
        const int len = juce::jmin (vals.size(), (int) t.data.size());
        if (len < 2) continue;
        const juce::SpinLock::ScopedLockType sl (tapeLock);
        for (int k = 0; k < len; ++k) t.data[(size_t) k] = juce::jlimit (0.0f, 1.0f, vals[k].getFloatValue());
        t.len = len;
        t.param = prm->getParameterIndex();
        t.phase = 0;
        t.state = tapePlaying;
    }
}

juce::AudioProcessorEditor* HoldoverProcessor::createEditor()
{
    return new HoldoverEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HoldoverProcessor();
}

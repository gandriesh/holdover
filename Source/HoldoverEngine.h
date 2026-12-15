// Holdover — rhythmic multiband delay-resonator engine (framework-independent).
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include "HoldoverEffects.h"

namespace holdover
{
static constexpr int kMaxBands = 128;
static constexpr int kMinBands = 3;

struct Params
{
    // delay
    double delayQuarters = 0.75; // delay time in quarter notes
    float glideSec = 0.6f;       // tape-style time change: how long the read head takes to settle
    float feedback = 0.5f;       // 0..1
    bool fbPreGate = false;      // feedback taken before (true) or after (false) the gates
    bool hold = false;           // freeze delay buffer

    // resonator bank
    int bands = 16;
    float lowFreq = 80.0f, highFreq = 8000.0f;
    float resonance = 0.5f; // 0..1
    float stereo = 0.5f;    // 0..1 band panning spread

    // rhythm
    int stepsPerQuarter = 4; // 1/16 = 4
    int barsMin = 2, barsMax = 4;
    float density = 0.5f, variation = 0.7f, gate = 0.6f;
    float swing = 0.0f, grooveSpread = 0.0f; // 0..1
    int patternSeed = 1;

    // envelopes (ms)
    float attackMs = 5.0f, attackSpread = 0.0f;
    float releaseMs = 150.0f, releaseSpread = 0.0f;
    int envSeed = 1;

    // groups Low/Mid/High
    float groupDensity[3] = { 0, 0, 0 };   // -1..1 offset
    float groupLevel[3] = { 1, 1, 1 };     // linear
    float groupAttack[3] = { 1, 1, 1 };    // multiplier
    float groupRelease[3] = { 1, 1, 1 };   // multiplier

    // colour
    bool tubeOn = false;  float tubeDrive = 2.0f, tubeWarmth = 0.5f;
    bool wobbleOn = false; float wow = 0.3f, flutter = 0.2f, wowRate = 0.6f; bool wobbleAll = false;
    bool compOn = false;  float compThr = -18, compRatio = 3, compAtt = 10, compRel = 120, compMakeup = 0; bool compMaster = false;
    bool verbOn = false;  int verbType = 0; float verbSize = 0.5f, verbDecay = 0.5f, verbDamp = 0.5f, verbPre = 10.0f, verbMix = 0.3f;

    float mix = 0.5f;    // 0..1
    float output = 1.0f; // linear
};

struct BandOverride
{
    std::atomic<float> density { 0.0f }; // offset -1..1
    std::atomic<float> level { 1.0f };   // linear 0..2
    std::atomic<float> attack { 1.0f };  // multiplier
    std::atomic<float> release { 1.0f }; // multiplier
    std::atomic<int> seed { 0 };         // pattern variant
};

struct Transport
{
    bool hostPlaying = false;
    double ppq = 0.0; // position in quarters at block start (valid if hostPlaying)
    double bpm = 120.0;
    int num = 4, den = 4;
};

inline uint32_t mix32 (uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
inline float rand01 (uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t h = mix32 (a * 0x9E3779B1U ^ mix32 (b + 0x632BE5ABU) ^ mix32 (c * 0x85EBCA77U + 0x1234567U));
    return (float) (h >> 8) * (1.0f / 16777216.0f);
}

class Engine
{
public:
    BandOverride overrides[kMaxBands];

    // --- for the editor (read from the message thread) ---
    std::atomic<double> uiPpq { 0.0 };  // quarter position at the start of the last block
    std::atomic<double> uiBpm { 120.0 };

    // Same pattern maths as the audio thread, computed from parameters only.
    bool uiStepOn (const Params& p, int b, int N, int num, int den, int64_t step) const
    {
        N = std::clamp (N, kMinBands, kMaxBands);
        b = std::clamp (b, 0, N - 1);
        const auto& o = overrides[b];
        const int grp = std::min (2, b * 3 / N);
        const double barQuarters = std::max (1, num) * 4.0 / std::max (1, den);
        const int64_t stepsPerBar = std::max<int64_t> (1, (int64_t) std::llround (barQuarters * p.stepsPerQuarter));
        const int bMin = std::clamp (std::min (p.barsMin, p.barsMax), 1, 16);
        const int bMax = std::clamp (std::max (p.barsMin, p.barsMax), 1, 16);
        const int bars = bMin + std::min (bMax - bMin, (int) (rand01 ((uint32_t) p.patternSeed, (uint32_t) b, 11u) * (float) (bMax - bMin + 1)));
        const int64_t loop = std::max<int64_t> (1, bars * stepsPerBar);
        const uint32_t seed = (uint32_t) p.patternSeed * 7919u + (uint32_t) o.seed.load (std::memory_order_relaxed) * 104729u;
        const float dens = std::clamp (p.density + p.groupDensity[grp] + o.density.load (std::memory_order_relaxed), 0.0f, 1.0f);
        int64_t ls = step % loop;
        if (ls < 0) ls += loop;
        const uint32_t lsu = (uint32_t) ls;
        const bool own = rand01 (seed, (uint32_t) b, lsu ^ 0xABCDu) < p.variation;
        const float r = own ? rand01 (seed, (uint32_t) b + 1000u, lsu) : rand01 ((uint32_t) p.patternSeed, 77777u, lsu);
        return r < dens;
    }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const int len = (int) (sr * 12.0) + 8;
        for (auto& d : delayBuf) d.assign ((size_t) len, 0.0f);
        writePos = 0;
        delaySmoothed = -1.0;
        delayStage1 = -1.0;
        tube.prepare (sr); wobble.prepare (sr); wobbleLine.prepare (sr);
        comp.prepare (sr); plate.prepare (sr); spring.prepare (sr); space.prepare (sr);
        internalPpq = 0.0;
        reset();
    }

    void reset()
    {
        for (auto& b : band) b = BandState {};
        for (auto& d : delayBuf) std::fill (d.begin(), d.end(), 0.0f);
    }

    void process (float* L, float* R, int n, const Params& p, const Transport& t)
    {
        const int N = std::clamp (p.bands, kMinBands, kMaxBands);
        if (N != lastBands)
        {
            for (int b = lastBands; b < N; ++b) band[b] = BandState {}; // fresh state for new bands
            lastBands = N;
        }
        updateBands (p, t, N);

        const double bpm = std::clamp (t.bpm > 0 ? t.bpm : 120.0, 20.0, 999.0);
        const double qps = bpm / 60.0 / sr; // quarters per sample
        double ppq = t.hostPlaying ? t.ppq : internalPpq;
        uiPpq.store (ppq, std::memory_order_relaxed);
        uiBpm.store (bpm, std::memory_order_relaxed);

        const int bufLen = (int) delayBuf[0].size();
        const double target = std::clamp (p.delayQuarters * 60.0 / bpm * sr, 4.0, (double) bufLen - 8.0);
        if (delaySmoothed < 0) { delaySmoothed = target; delayStage1 = target; }
        // two cascaded one-poles: the read head speeds up and slows down smoothly,
        // so a time change bends the pitch like a tape delay instead of jumping
        const double tau = std::max (0.005, (double) p.glideSec / 3.0);
        const double dSmooth = 1.0 - std::exp (-1.0 / (tau * sr));

        const double spq = (double) p.stepsPerQuarter;
        const float fb = std::clamp (p.feedback, 0.0f, 1.0f);
        const float mix = std::clamp (p.mix, 0.0f, 1.0f);
        const float gateLen = std::clamp (p.gate, 0.02f, 1.0f);

        tube.setup (p.tubeDrive, p.tubeWarmth);
        wobble.setup (p.wobbleOn ? p.wow : 0.0f, p.wobbleOn ? p.flutter : 0.0f, p.wowRate);
        comp.setup (p.compThr, p.compRatio, p.compAtt, p.compRel, p.compMakeup);
        if (p.verbType == 0) plate.setup (p.verbSize, p.verbDecay, p.verbDamp, p.verbPre);
        else if (p.verbType == 1) spring.setup (p.verbSize, p.verbDecay, p.verbDamp);
        else space.setup (p.verbSize, p.verbDecay, p.verbDamp, p.verbPre);
        const bool wobbleDelay = p.wobbleOn && ! p.wobbleAll;
        const bool wobbleOut = p.wobbleOn && p.wobbleAll;

        for (int i = 0; i < n; ++i)
        {
            delayStage1 += (target - delayStage1) * dSmooth;
            delaySmoothed += (delayStage1 - delaySmoothed) * dSmooth;
            const float inL = L[i], inR = R[i];

            float wobL = 0, wobR = 0;
            if (p.wobbleOn) wobble.tick (wobL, wobR);

            // read delay (4-point Hermite interpolation), tape wobble modulates the read head
            auto readDelay = [&] (int ch, double extra)
            {
                double rp = (double) writePos - std::max (3.0, delaySmoothed + extra);
                while (rp < 0) rp += bufLen;
                const int i1 = (int) rp;
                const float fr = (float) (rp - i1);
                const float* d = delayBuf[ch].data();
                const float xm1 = d[(i1 - 1 + bufLen) % bufLen], x0 = d[i1], x1 = d[(i1 + 1) % bufLen], x2 = d[(i1 + 2) % bufLen];
                const float c1 = 0.5f * (x1 - xm1);
                const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
                const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
                return ((c3 * fr + c2) * fr + c1) * fr + x0;
            };
            const float dL = readDelay (0, wobbleDelay ? wobL : 0.0);
            const float dR = readDelay (1, wobbleDelay ? wobR : 0.0);

            const double steps = (ppq + i * qps) * spq; // global step position
            const double pair = std::floor (steps * 0.5);
            const float pf = (float) (steps - pair * 2.0); // 0..2 within a step pair
            const int64_t pairIdx = (int64_t) pair;

            float wL = 0, wR = 0, pL = 0, pR = 0;
            for (int b = 0; b < N; ++b)
            {
                auto& s = band[b];
                const auto& c = coef[b];

                // --- gate ---
                const float split = 1.0f + c.swing;         // odd step starts later with swing
                const bool odd = pf >= split;
                const float pos = odd ? (pf - split) / (2.0f - split) : pf / split;
                const int64_t stepIdx = pairIdx * 2 + (odd ? 1 : 0);
                if (stepIdx != s.lastStep)
                {
                    s.lastStep = stepIdx;
                    int64_t ls = stepIdx % c.loopSteps;
                    if (ls < 0) ls += c.loopSteps;
                    const uint32_t lsu = (uint32_t) ls;
                    const bool own = rand01 (c.seed, (uint32_t) b, lsu ^ 0xABCDu) < p.variation;
                    const float r = own ? rand01 (c.seed, (uint32_t) b + 1000u, lsu)
                                        : rand01 ((uint32_t) p.patternSeed, 77777u, lsu);
                    s.stepOn = r < c.density;
                }
                const bool open = s.stepOn && pos < gateLen;

                // --- envelope ---
                if (open) s.env = std::min (1.0f, s.env + c.attInc);
                else
                {
                    s.env *= c.relCoef;
                    if (s.env < 1.0e-6f) s.env = 0.0f;
                }

                // --- filters (TPT SVF bandpass, unity peak) ---
                const float bl = s.f[0].tick (dL, c.a1, c.a2, c.a3) * c.k;
                const float br = s.f[1].tick (dR, c.a1, c.a2, c.a3) * c.k;
                const float g = c.gain * s.env;
                wL += bl * g * c.panL;
                wR += br * g * c.panR;
                pL += bl * c.gain;
                pR += br * c.gain;
            }

            if (p.tubeOn)
            {
                wL = tube.process (wL, 0);
                wR = tube.process (wR, 1);
            }

            float wrL, wrR;
            if (p.hold)
            {
                wrL = dL; wrR = dR;
            }
            else
            {
                const float sL = p.fbPreGate ? pL : wL;
                const float sR = p.fbPreGate ? pR : wR;
                wrL = inL + std::tanh (sL * fb);
                wrR = inR + std::tanh (sR * fb);
            }
            delayBuf[0][writePos] = wrL;
            delayBuf[1][writePos] = wrR;
            if (++writePos >= bufLen) writePos = 0;

            if (p.compOn && ! p.compMaster) comp.process (wL, wR);
            if (p.verbOn)
            {
                float rl, rr;
                if (p.verbType == 0) plate.process (wL, wR, rl, rr);
                else if (p.verbType == 1) spring.process (wL, wR, rl, rr);
                else space.process (wL, wR, rl, rr);
                wL += rl * p.verbMix;
                wR += rr * p.verbMix;
            }

            const float oL = softLimit (wL), oR = softLimit (wR);
            float outL = inL * (1.0f - mix) + oL * mix;
            float outR = inR * (1.0f - mix) + oR * mix;
            if (p.compOn && p.compMaster) comp.process (outL, outR);
            if (wobbleOut) wobbleLine.process (outL, outR, wobL, wobR);
            L[i] = softLimit (outL) * p.output;
            R[i] = softLimit (outR) * p.output;
        }

        internalPpq = ppq + n * qps;
        if (internalPpq > 1.0e7) internalPpq = 0.0;
    }

private:
    // transparent below 0 dBFS, soft ceiling at about +6 dB (safety for live use)
    static inline float softLimit (float x)
    {
        const float a = std::fabs (x);
        if (a <= 1.0f) return x;
        return std::copysign (1.0f + std::tanh (a - 1.0f), x);
    }

    struct SVF
    {
        float ic1 = 0, ic2 = 0;
        inline float tick (float v0, float a1, float a2, float a3)
        {
            const float v3 = v0 - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return v1;
        }
    };
    struct BandState
    {
        SVF f[2];
        float env = 0.0f;
        int64_t lastStep = INT64_MIN;
        bool stepOn = false;
    };
    struct BandCoef
    {
        float a1 = 0, a2 = 0, a3 = 0, k = 1, gain = 0;
        float panL = 1, panR = 1;
        float attInc = 1, relCoef = 0;
        float density = 0.5f, swing = 0;
        int64_t loopSteps = 16;
        uint32_t seed = 1;
    };

    void updateBands (const Params& p, const Transport& t, int N)
    {
        const float nyq = (float) sr * 0.45f;
        const float lo = std::clamp (std::min (p.lowFreq, p.highFreq), 20.0f, nyq);
        const float hi = std::clamp (std::max (p.lowFreq, p.highFreq), lo * 1.01f, nyq);
        const float octs = std::log2 (hi / lo);
        const float spacing = octs / (float) (N - 1);

        const float res = std::clamp (p.resonance, 0.0f, 1.0f);
        const float Q = 0.7f * std::pow (300.0f / 0.7f, res); // 0.7 .. 300
        const float k = 1.0f / Q;
        // band-sum makeup: approximate overlap compensation (tuned offline with noise)
        const float bwOct = 1.4427f * 2.0f * std::asinh (0.5f / Q);
        const float ratio = spacing / bwOct;
        const float makeup = std::clamp (ratio < 1.0f ? std::pow (ratio, 0.85f) : std::sqrt (ratio), 0.02f, 12.0f);

        const int num = std::max (1, t.num), den = std::max (1, t.den);
        const double barQuarters = num * 4.0 / den;
        const int64_t stepsPerBar = std::max<int64_t> (1, (int64_t) std::llround (barQuarters * p.stepsPerQuarter));
        const int bMin = std::clamp (std::min (p.barsMin, p.barsMax), 1, 16);
        const int bMax = std::clamp (std::max (p.barsMin, p.barsMax), 1, 16);

        for (int b = 0; b < N; ++b)
        {
            auto& c = coef[b];
            const auto& o = overrides[b];
            const int grp = std::min (2, b * 3 / N);

            const float fc = lo * std::exp2 (spacing * (float) b);
            const float g = std::tan (3.14159265f * fc / (float) sr);
            c.k = k;
            c.a1 = 1.0f / (1.0f + g * (g + k));
            c.a2 = g * c.a1;
            c.a3 = g * c.a2;
            c.gain = makeup * p.groupLevel[grp] * o.level.load (std::memory_order_relaxed);

            // panning: alternate sides with a little randomness
            const float side = (b % 2 == 0) ? -1.0f : 1.0f;
            const float pan = std::clamp (side * p.stereo * (0.6f + 0.4f * rand01 (7u, (uint32_t) b, 3u)), -1.0f, 1.0f);
            const float ang = (pan + 1.0f) * 0.78539816f;
            c.panL = std::cos (ang) * 1.41421356f;
            c.panR = std::sin (ang) * 1.41421356f;

            const uint32_t bandSeed = (uint32_t) p.patternSeed * 7919u + (uint32_t) o.seed.load (std::memory_order_relaxed) * 104729u;
            c.seed = bandSeed;
            const int bars = bMin + std::min (bMax - bMin, (int) (rand01 ((uint32_t) p.patternSeed, (uint32_t) b, 11u) * (float) (bMax - bMin + 1)));
            c.loopSteps = std::max<int64_t> (1, bars * stepsPerBar);

            c.density = std::clamp (p.density + p.groupDensity[grp] + o.density.load (std::memory_order_relaxed), 0.0f, 1.0f);
            const float sw = p.swing + p.grooveSpread * (rand01 ((uint32_t) p.patternSeed, (uint32_t) b, 21u) * 2.0f - 1.0f);
            c.swing = std::clamp (sw, 0.0f, 1.0f) * 0.66f; // max: odd step starts at 1.66 of a step pair

            const float ra = rand01 ((uint32_t) p.envSeed, (uint32_t) b, 31u) * 2.0f - 1.0f;
            const float rr = rand01 ((uint32_t) p.envSeed, (uint32_t) b, 41u) * 2.0f - 1.0f;
            const float att = std::clamp (p.attackMs * std::exp2 (ra * p.attackSpread * 3.0f)
                                              * p.groupAttack[grp] * o.attack.load (std::memory_order_relaxed), 0.05f, 10000.0f);
            const float rel = std::clamp (p.releaseMs * std::exp2 (rr * p.releaseSpread * 3.0f)
                                              * p.groupRelease[grp] * o.release.load (std::memory_order_relaxed), 1.0f, 20000.0f);
            c.attInc = 1.0f / std::max (1.0f, att * 0.001f * (float) sr);
            c.relCoef = std::exp (-6.9078f / std::max (1.0f, rel * 0.001f * (float) sr)); // -60 dB at release time
        }
    }

    double sr = 48000.0;
    TubeSaturator tube;
    TapeWobble wobble;
    WobbleLine wobbleLine;
    Compressor comp;
    PlateReverb plate;
    SpringReverb spring;
    SpaceReverb space;
    std::vector<float> delayBuf[2];
    int writePos = 0;
    double delaySmoothed = -1.0, delayStage1 = -1.0;
    double internalPpq = 0.0;
    int lastBands = 0;
    BandState band[kMaxBands];
    BandCoef coef[kMaxBands];
};
} // namespace holdover

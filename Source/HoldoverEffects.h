// Holdover — colour effects: tube saturation, tape wobble, compressor, old-school reverbs.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace holdover
{
// ---------------------------------------------------------------------------
// Tube saturation: asymmetric tanh (even + odd harmonics), unity small-signal gain,
// followed by a DC blocker.
class TubeSaturator
{
public:
    void prepare (double sampleRate)
    {
        dcCoef = (float) std::exp (-2.0 * 3.14159265 * 10.0 / sampleRate);
        x1[0] = x1[1] = y1[0] = y1[1] = 0.0f;
    }
    // drive: linear gain (1..16), bias: 0..1 (amount of asymmetry / warmth)
    inline void setup (float driveLin, float warmth)
    {
        drive = std::max (1.0f, driveLin);
        bias = 0.6f * warmth;
        const float tb = std::tanh (bias);
        offset = tb;
        comp = 1.0f / (drive * (1.0f - tb * tb));
        comp *= 1.0f + 0.15f * std::log2 (drive); // keep perceived loudness roughly even
        comp = std::min (comp, 1.0f);
    }
    inline float process (float x, int ch)
    {
        const float y = (std::tanh (x * drive + bias) - offset) * comp;
        const float out = y - x1[ch] + dcCoef * y1[ch];
        x1[ch] = y;
        y1[ch] = out;
        return out;
    }

private:
    float drive = 1, bias = 0, offset = 0, comp = 1, dcCoef = 0.999f;
    float x1[2] {}, y1[2] {};
};

// ---------------------------------------------------------------------------
// Tape wobble: slow wow (with random drift) + fast flutter. Returns a delay offset in samples.
class TapeWobble
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        phWow = 0; phF1 = 0.31f; phF2 = 0.77f; drift = 0; driftTarget = 0; driftCount = 0;
        rng = 0x1234567u;
    }
    // wow, flutter: 0..1 ; wowRateHz
    inline void setup (float wow, float flutter, float wowRateHz)
    {
        wowDepth = wow * 0.006f * sr;         // up to 6 ms
        flutDepth = flutter * 0.0006f * sr;   // up to 0.6 ms
        incWow = wowRateHz / sr;
        incF1 = 7.3f / sr;
        incF2 = 11.9f / sr;
    }
    // offsets for left and right (right slightly decorrelated)
    inline void tick (float& offL, float& offR)
    {
        phWow += incWow; if (phWow >= 1.0f) phWow -= 1.0f;
        phF1 += incF1;   if (phF1 >= 1.0f) phF1 -= 1.0f;
        phF2 += incF2;   if (phF2 >= 1.0f) phF2 -= 1.0f;
        if (--driftCount <= 0)
        {
            driftCount = (int) (sr * 0.25f);
            driftTarget = rnd() * 2.0f - 1.0f;
        }
        drift += (driftTarget - drift) * (4.0f / sr);

        const float tw = 6.2831853f;
        const float w = 0.5f * (1.0f + 0.75f * std::sin (tw * phWow) + 0.25f * drift); // 0..1
        const float fL = 0.5f * (1.0f + 0.6f * std::sin (tw * phF1) + 0.4f * std::sin (tw * phF2));
        const float fR = 0.5f * (1.0f + 0.6f * std::sin (tw * (phF1 + 0.25f)) + 0.4f * std::sin (tw * (phF2 + 0.4f)));
        const float wR = 0.5f * (1.0f + 0.75f * std::sin (tw * (phWow + 0.06f)) + 0.25f * drift);
        offL = wowDepth * w + flutDepth * fL;
        offR = wowDepth * wR + flutDepth * fR;
    }
    float maxOffset() const { return wowDepth + flutDepth; }

private:
    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float) (rng >> 8) * (1.0f / 16777216.0f); }
    float sr = 48000, phWow = 0, phF1 = 0, phF2 = 0, incWow = 0, incF1 = 0, incF2 = 0;
    float wowDepth = 0, flutDepth = 0, drift = 0, driftTarget = 0;
    int driftCount = 0;
    uint32_t rng = 1;
};

// Short modulated delay line used to apply wobble to the whole output.
class WobbleLine
{
public:
    void prepare (double sampleRate)
    {
        const int len = (int) (sampleRate * 0.03) + 4;
        for (auto& b : buf) b.assign ((size_t) len, 0.0f);
        pos = 0;
    }
    inline void process (float& l, float& r, float offL, float offR)
    {
        const int len = (int) buf[0].size();
        buf[0][pos] = l; buf[1][pos] = r;
        l = read (0, 1.0f + offL, len);
        r = read (1, 1.0f + offR, len);
        if (++pos >= len) pos = 0;
    }

private:
    inline float read (int ch, float d, int len)
    {
        float rp = (float) pos - d;
        while (rp < 0) rp += (float) len;
        const int i0 = (int) rp;
        const int i1 = (i0 + 1) % len;
        const float fr = rp - (float) i0;
        return buf[ch][i0] + fr * (buf[ch][i1] - buf[ch][i0]);
    }
    std::vector<float> buf[2];
    int pos = 0;
};

// ---------------------------------------------------------------------------
// Compressor: stereo-linked feed-forward, soft knee, log-domain smoothing.
class Compressor
{
public:
    void prepare (double sampleRate) { sr = (float) sampleRate; env = 0.0f; grDb = 0.0f; }
    inline void setup (float thresholdDb, float ratio, float attackMs, float releaseMs, float makeupDb)
    {
        thr = thresholdDb;
        slope = 1.0f - 1.0f / std::max (1.0f, ratio);
        aCoef = std::exp (-1.0f / (std::max (0.05f, attackMs) * 0.001f * sr));
        rCoef = std::exp (-1.0f / (std::max (1.0f, releaseMs) * 0.001f * sr));
        makeup = std::pow (10.0f, makeupDb / 20.0f);
    }
    inline void process (float& l, float& r)
    {
        const float peak = std::max (std::fabs (l), std::fabs (r));
        const float inDb = 20.0f * std::log10 (peak + 1.0e-9f);
        const float knee = 6.0f;
        float over = inDb - thr;
        float target;
        if (over <= -knee * 0.5f) target = 0.0f;
        else if (over >= knee * 0.5f) target = over * slope;
        else { const float t = over + knee * 0.5f; target = slope * t * t / (2.0f * knee); }
        const float c = target > grDb ? aCoef : rCoef;
        grDb = target + c * (grDb - target);
        const float g = std::pow (10.0f, -grDb / 20.0f) * makeup;
        l *= g; r *= g;
    }
    float gainReductionDb() const { return grDb; }

private:
    float sr = 48000, thr = -18, slope = 0.5f, aCoef = 0, rCoef = 0, makeup = 1, env = 0, grDb = 0;
};

// ---------------------------------------------------------------------------
// Delay-line helpers for reverbs
struct DLine
{
    std::vector<float> b;
    int p = 0;
    void init (int len) { b.assign ((size_t) std::max (4, len), 0.0f); p = 0; }
    inline void push (float x) { b[(size_t) p] = x; if (++p >= (int) b.size()) p = 0; }
    inline float tap (int d) const { int i = p - 1 - d; while (i < 0) i += (int) b.size(); return b[(size_t) i]; }
    inline float tapF (float d) const
    {
        const int di = (int) d; const float fr = d - (float) di;
        return tap (di) + fr * (tap (di + 1) - tap (di));
    }
    void clear() { std::fill (b.begin(), b.end(), 0.0f); }
};

// Allpass with internal delay line of variable length
struct Allpass
{
    DLine d;
    int len = 1;
    void init (int maxLen) { d.init (maxLen + 2); }
    inline float process (float x, float g)
    {
        const float delayed = d.tap (len - 1);
        const float v = x + g * delayed;   // note sign convention (Dattorro uses -g on input)
        d.push (v);
        return delayed - g * v;
    }
    inline float processMod (float x, float g, float lenF)
    {
        const float delayed = d.tapF (lenF - 1.0f);
        const float v = x + g * delayed;
        d.push (v);
        return delayed - g * v;
    }
};

// ---------------------------------------------------------------------------
// Plate reverb (Dattorro / Griesinger figure-eight tank)
class PlateReverb
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        k = sr / 29761.0f;
        const float maxScale = 1.0f; // lengths scaled by size (0.4..1)
        auto L = [&] (int n) { return (int) std::ceil (n * k * maxScale) + 40; };
        pre.init ((int) (sr * 0.12f) + 4);
        const int inLen[4] { 142, 107, 379, 277 };
        for (int i = 0; i < 4; ++i) inAp[i].init (L (inLen[i]));
        modAp[0].init (L (672 + 32)); modAp[1].init (L (908 + 32));
        del1[0].init (L (4453)); del1[1].init (L (4217));
        ap2[0].init (L (1800)); ap2[1].init (L (2656));
        del2[0].init (L (3720)); del2[1].init (L (3163));
        bw = 0; damp[0] = damp[1] = 0; fbL = fbR = 0; lfo = 0;
        setup (0.5f, 0.5f, 0.6f, 10.0f);
    }
    void setup (float size, float decay, float damping, float predelayMs)
    {
        scale = 0.4f + 0.6f * std::clamp (size, 0.0f, 1.0f);
        dec = 0.2f + 0.75f * std::clamp (decay, 0.0f, 1.0f);
        dampC = 0.05f + 0.9f * std::clamp (damping, 0.0f, 1.0f);
        preLen = std::clamp ((int) (predelayMs * 0.001f * sr), 1, (int) pre.b.size() - 2);
        const int inLen[4] { 142, 107, 379, 277 };
        for (int i = 0; i < 4; ++i) inAp[i].len = std::max (1, (int) (inLen[i] * k * scale));
        ap2[0].len = std::max (1, (int) (1800 * k * scale));
        ap2[1].len = std::max (1, (int) (2656 * k * scale));
        len1[0] = std::max (1, (int) (4453 * k * scale)); len1[1] = std::max (1, (int) (4217 * k * scale));
        len2[0] = std::max (1, (int) (3720 * k * scale)); len2[1] = std::max (1, (int) (3163 * k * scale));
        mLen[0] = 672 * k * scale; mLen[1] = 908 * k * scale;
    }
    inline void process (float inL, float inR, float& outL, float& outR)
    {
        pre.push ((inL + inR) * 0.5f);
        float x = pre.tap (preLen - 1);
        bw += 0.9995f * (x - bw) * 0.7f; // input bandwidth
        x = bw;
        x = inAp[0].process (x, 0.75f);
        x = inAp[1].process (x, 0.75f);
        x = inAp[2].process (x, 0.625f);
        x = inAp[3].process (x, 0.625f);

        lfo += 1.0f / sr; if (lfo >= 1.0f) lfo -= 1.0f;
        const float exc = 12.0f * k;
        const float m0 = mLen[0] + exc * (1.0f + std::sin (6.2831853f * lfo));
        const float m1 = mLen[1] + exc * (1.0f + std::cos (6.2831853f * lfo));

        // left half
        float a = x + fbR * dec;
        a = modAp[0].processMod (a, -0.7f, m0);
        del1[0].push (a);
        float t = del1[0].tap (len1[0] - 1);
        damp[0] += (1.0f - dampC) * (t - damp[0]);
        t = damp[0] * dec;
        t = ap2[0].process (t, 0.5f);
        del2[0].push (t);
        const float outA = del2[0].tap (len2[0] - 1);

        // right half
        float b = x + fbL * dec;
        b = modAp[1].processMod (b, -0.7f, m1);
        del1[1].push (b);
        float u = del1[1].tap (len1[1] - 1);
        damp[1] += (1.0f - dampC) * (u - damp[1]);
        u = damp[1] * dec;
        u = ap2[1].process (u, 0.5f);
        del2[1].push (u);
        const float outB = del2[1].tap (len2[1] - 1);

        fbL = outA;
        fbR = outB;

        auto T = [&] (int n) { return std::max (0, (int) (n * k * scale)); };
        outL = 0.6f * (del1[1].tap (T (266)) + del1[1].tap (T (2974)) - ap2[1].d.tap (T (1913))
                       + del2[1].tap (T (1996)) - del1[0].tap (T (1990)) - ap2[0].d.tap (T (187)) - del2[0].tap (T (1066)));
        outR = 0.6f * (del1[0].tap (T (353)) + del1[0].tap (T (3627)) - ap2[0].d.tap (T (1228))
                       + del2[0].tap (T (2673)) - del1[1].tap (T (2111)) - ap2[1].d.tap (T (335)) - del2[1].tap (T (121)));
    }

private:
    float sr = 48000, k = 1, scale = 1, dec = 0.5f, dampC = 0.5f, bw = 0, damp[2] {}, fbL = 0, fbR = 0, lfo = 0;
    int preLen = 1, len1[2] { 1, 1 }, len2[2] { 1, 1 };
    float mLen[2] { 1, 1 };
    DLine pre, del1[2], del2[2];
    Allpass inAp[4], modAp[2], ap2[2];
};

// ---------------------------------------------------------------------------
// Spring reverb: chirping dispersion (cascade of first-order allpasses) inside a
// feedback delay loop, two springs for stereo, thin "tank" tone.
class SpringReverb
{
public:
    static constexpr int kStages = 80;
    static constexpr int kMaxK = 16;

    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        K = std::clamp ((int) std::floor (sr / (2.0f * 4400.0f)), 1, kMaxK); // stretched allpass factor
        for (int s = 0; s < 2; ++s)
        {
            loop[s].init ((int) (sr * 0.12f) + 8);
            for (int i = 0; i < kStages; ++i) { xs[s][i].init (K + 2); ys[s][i].init (K + 2); }
            lp[s] = hp[s] = hpx[s] = 0.0f;
            fb[s] = 0.0f;
        }
        setup (0.5f, 0.5f, 0.5f);
    }
    void setup (float size, float decay, float damping)
    {
        const float base = 0.03f + 0.045f * std::clamp (size, 0.0f, 1.0f);
        len[0] = std::max (8, (int) (base * sr));
        len[1] = std::max (8, (int) (base * 1.17f * sr));
        g = 0.5f + 0.46f * std::clamp (decay, 0.0f, 1.0f);
        const float fc = 5000.0f - 3000.0f * std::clamp (damping, 0.0f, 1.0f);
        lpC = 1.0f - std::exp (-6.2831853f * fc / sr);
        hpC = std::exp (-6.2831853f * 150.0f / sr);
    }
    inline void process (float inL, float inR, float& outL, float& outR)
    {
        float out[2];
        const float in[2] { inL, inR };
        for (int s = 0; s < 2; ++s)
        {
            float x = in[s] * 0.5f + fb[s] * g;
            // dispersion: stretched allpasses  y[n] = a x[n] + x[n-K] - a y[n-K]
            for (int i = 0; i < kStages; ++i)
            {
                const float y = apA * x + xs[s][i].tap (K - 1) - apA * ys[s][i].tap (K - 1);
                xs[s][i].push (x);
                ys[s][i].push (y);
                x = y;
            }
            lp[s] += lpC * (x - lp[s]);
            float y = lp[s];
            const float h = hpC * (hp[s] + y - hpx[s]);
            hpx[s] = y; hp[s] = h;
            y = std::tanh (h);
            loop[s].push (y);
            // two taps smear the echoes like coupled springs
            fb[s] = 0.75f * loop[s].tap (len[s] - 1) + 0.25f * loop[s].tap ((len[s] * 2) / 3);
            out[s] = y;
        }
        outL = out[0] * 1.4f + out[1] * 0.3f;
        outR = out[1] * 1.4f + out[0] * 0.3f;
    }

private:
    float sr = 48000, g = 0.7f, lpC = 0.5f, hpC = 0.99f, apA = 0.6f;
    int K = 5;
    int len[2] { 1, 1 };
    DLine loop[2];
    DLine xs[2][kStages], ys[2][kStages];
    float lp[2] {}, hp[2] {}, hpx[2] {}, fb[2] {};
};
// ---------------------------------------------------------------------------
// Space reverb: 8-line feedback delay network with a Hadamard mixer, slowly
// modulated lines and input diffusion. Very long, smooth, drifting tails (2..60 s).
class SpaceReverb
{
public:
    static constexpr int kLines = 8;

    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        const float maxScale = 3.2f;
        for (int i = 0; i < kLines; ++i)
        {
            lines[i].init ((int) (baseMs[i] * 0.001f * sr * maxScale) + 64);
            lp[i] = 0.0f;
            lfoPhase[i] = (float) i / kLines;
        }
        for (int i = 0; i < 4; ++i) diff[i].init ((int) (diffMs[i] * 0.001f * sr) + 4);
        pre.init ((int) (sr * 0.25f) + 4);
        setup (0.6f, 0.7f, 0.4f, 30.0f);
    }
    void setup (float size, float decay, float damping, float predelayMs)
    {
        const float scale = 1.0f + 2.2f * std::clamp (size, 0.0f, 1.0f);
        const float t60 = 2.0f * std::pow (100.0f, std::clamp (decay, 0.0f, 1.0f)); // 2 .. 200 s nominal (damping shortens the highs)
        for (int i = 0; i < kLines; ++i)
        {
            len[i] = std::max (16.0f, baseMs[i] * 0.001f * sr * scale);
            gain[i] = std::pow (10.0f, -3.0f * (len[i] / sr) / t60);
        }
        for (int i = 0; i < 4; ++i) diff[i].len = std::max (1, (int) (diffMs[i] * 0.001f * sr));
        const float fc = 12000.0f * std::pow (0.12f, std::clamp (damping, 0.0f, 1.0f)); // 12 kHz .. ~1.4 kHz
        lpC = 1.0f - std::exp (-6.2831853f * fc / sr);
        preLen = std::clamp ((int) (predelayMs * 0.001f * sr), 1, (int) pre.b.size() - 2);
        modDepth = 0.0025f * sr * (0.5f + 0.5f * std::clamp (size, 0.0f, 1.0f)); // up to ~2.5 ms of drift
    }
    inline void process (float inL, float inR, float& outL, float& outR)
    {
        pre.push (0.5f * (inL + inR));
        float x = pre.tap (preLen - 1);
        x = diff[0].process (x, 0.7f);
        x = diff[1].process (x, 0.7f);
        x = diff[2].process (x, 0.6f);
        x = diff[3].process (x, 0.6f);
        const float side = 0.5f * (inL - inR);

        float y[kLines];
        for (int i = 0; i < kLines; ++i)
        {
            lfoPhase[i] += lfoRate[i] / sr;
            if (lfoPhase[i] >= 1.0f) lfoPhase[i] -= 1.0f;
            const float m = modDepth * (1.0f + std::sin (6.2831853f * lfoPhase[i]));
            float v = lines[i].tapF (len[i] + m);
            lp[i] += lpC * (v - lp[i]);
            y[i] = lp[i] * gain[i];
        }
        // Hadamard 8x8 (fast Walsh-Hadamard), normalised
        float h[kLines];
        for (int i = 0; i < kLines; ++i) h[i] = y[i];
        for (int span = 1; span < kLines; span <<= 1)
            for (int i = 0; i < kLines; i += span << 1)
                for (int j = i; j < i + span; ++j)
                {
                    const float a = h[j], b = h[j + span];
                    h[j] = a + b;
                    h[j + span] = a - b;
                }
        const float norm = 0.35355339f; // 1/sqrt(8)
        for (int i = 0; i < kLines; ++i)
            lines[i].push (h[i] * norm + (i % 2 == 0 ? x : (i < 4 ? side : -x)) * 0.35f);

        outL = 0.5f * (y[0] - y[2] + y[4] - y[6] + y[1]);
        outR = 0.5f * (y[1] - y[3] + y[5] - y[7] + y[2]);
    }

private:
    float sr = 48000, lpC = 0.5f, modDepth = 0;
    const float baseMs[kLines] { 41.3f, 53.9f, 61.7f, 73.1f, 83.9f, 97.3f, 109.7f, 127.1f };
    const float diffMs[4] { 4.7f, 6.1f, 8.9f, 12.3f };
    const float lfoRate[kLines] { 0.11f, 0.13f, 0.17f, 0.19f, 0.23f, 0.29f, 0.31f, 0.37f };
    DLine lines[kLines], pre;
    Allpass diff[4];
    float len[kLines] {}, gain[kLines] {}, lp[kLines] {}, lfoPhase[kLines] {};
    int preLen = 1;
};
} // namespace holdover

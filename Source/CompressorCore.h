#pragma once
// Framework-free DSP: two discrete-style VCA compressors, detector filter,
// transformer colour and loudness-matching gain.
#include <algorithm>
#include <array>
#include <cmath>

namespace tweespan
{
constexpr float kPi = 3.14159265358979f;
inline float dbToGain (float db) { return std::exp (db * 0.11512925465f); }
inline float gainToDb (float g)  { return 8.68588963807f * std::log (std::max (g, 1.0e-6f)); }

enum class Routing { serial, parallel, midSide };

struct StageParams
{
    float thresholdDb = -18, ratio = 2, attackMs = 30, releaseMs = 200, kneeDb = 6, makeupDb = 0;
    bool on = true, autoRelease = false;
};

// Per-sample exponential smoother, used for every audible gain.
struct Smoothed
{
    void prepare (double fs, float ms) { coeff = 1.0f - std::exp (-1.0f / (float) (fs * ms * 0.001)); }
    void snap (float v) { value = v; }
    float next (float target) { return value += coeff * (target - value); }
    float value = 0, coeff = 1;
};

// One VCA stage. Gain reduction is computed and smoothed in dB (positive = reduction).
class VcaStage
{
public:
    void prepare (double newFs) { fs = newFs; makeup.prepare (fs, 20); reset(); set (p); }
    void reset() { fast = {}; slow = {}; makeup.snap (p.on ? p.makeupDb : 0.0f); }

    void set (const StageParams& np)
    {
        p = np;
        slope = 1.0f - 1.0f / std::max (1.0f, p.ratio);
        attack  = coeff (p.attackMs);
        release = coeff (p.autoRelease ? 80.0f : p.releaseMs);
        slowAttack = coeff (p.attackMs * 4.0f);
        slowRelease = coeff (1300.0f);
    }

    float staticReduction (float levelDb) const
    {
        const float over = levelDb - p.thresholdDb, half = p.kneeDb * 0.5f;
        if (over <= -half) return 0.0f;
        if (over >= half)  return slope * over;
        return slope * (over + half) * (over + half) / (2.0f * p.kneeDb);
    }

    // Takes the detector signal for two channels; returns linear gains excluding make-up.
    std::array<float, 2> process (float key0, float key1, float link)
    {
        float t0 = 0, t1 = 0;
        if (p.on)
        {
            t0 = staticReduction (gainToDb (std::abs (key0)));
            t1 = staticReduction (gainToDb (std::abs (key1)));
            const float m = std::max (t0, t1);
            t0 += link * (m - t0);
            t1 += link * (m - t1);
        }
        return { dbToGain (-follow (0, t0)), dbToGain (-follow (1, t1)) };
    }

    float nextMakeup() { return dbToGain (makeup.next (p.on ? p.makeupDb : 0.0f)); }
    float reductionDb() const { return std::max (current (0), current (1)); }
    float reductionDb (int ch) const { return current (ch); }

private:
    float coeff (float ms) const { return 1.0f - std::exp (-1.0f / (float) (fs * std::max (0.01f, ms) * 0.001)); }
    float current (int c) const { return p.autoRelease ? 0.8f * fast[(size_t) c] + 0.2f * slow[(size_t) c] : fast[(size_t) c]; }

    float follow (int c, float target)
    {
        auto& f = fast[(size_t) c];
        auto& s = slow[(size_t) c];
        f += (target > f ? attack : release) * (target - f);
        // Two-stage release: 80% of the reduction lets go quickly, the last 20% takes over a second.
        s += (target > s ? slowAttack : slowRelease) * (target - s);
        return current (c);
    }

    StageParams p;
    double fs = 48000;
    float slope = 0.5f, attack = 1, release = 1, slowAttack = 1, slowRelease = 1;
    std::array<float, 2> fast {}, slow {};
    Smoothed makeup;
};

// Detector-only filter: 12 dB/oct high-pass followed by a tilt around 700 Hz.
class KeyFilter
{
public:
    void prepare (double newFs) { fs = newFs; reset(); set (hpHz, tiltDb); }
    void reset() { z1 = {}; z2 = {}; lp = {}; }

    void set (float hz, float tilt)
    {
        hpHz = hz; tiltDb = tilt;
        const float w = 2.0f * kPi * hz / (float) fs, c = std::cos (w), alpha = std::sin (w) * 0.70710678f;
        const float a0 = 1.0f + alpha;
        b0 = (1.0f + c) * 0.5f / a0; b1 = -2.0f * b0; b2 = b0;
        a1 = -2.0f * c / a0; a2 = (1.0f - alpha) / a0;
        lpCoeff = 1.0f - std::exp (-2.0f * kPi * 700.0f / (float) fs);
        lowGain = dbToGain (-tilt); highGain = dbToGain (tilt);
    }

    float process (int ch, float x)
    {
        const auto c = (size_t) ch;
        if (hpHz > 20.5f) // fully left means off
        {
            const float y = b0 * x + z1[c];
            z1[c] = b1 * x - a1 * y + z2[c];
            z2[c] = b2 * x - a2 * y;
            x = y;
        }
        lp[c] += lpCoeff * (x - lp[c]);
        return lp[c] * lowGain + (x - lp[c]) * highGain;
    }

private:
    double fs = 48000;
    float hpHz = 20, tiltDb = 0, b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, lpCoeff = 0, lowGain = 1, highGain = 1;
    std::array<float, 2> z1 {}, z2 {}, lp {};
};

// Peaking or high-shelf filter. Double precision keeps 40 Hz accurate at 8x oversampling.
class ToneFilter
{
public:
    void setBell (double fs, double hz, double q, double db)
    {
        const double A = std::pow (10.0, db / 40), w = 2 * 3.14159265358979 * hz / fs, al = std::sin (w) / (2 * q), c = std::cos (w);
        normalise (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void setHighShelf (double fs, double hz, double db)
    {
        const double A = std::pow (10.0, db / 40), w = 2 * 3.14159265358979 * hz / fs, c = std::cos (w);
        const double k = 2 * std::sqrt (A) * std::sin (w) * 0.70710678;
        normalise (A * ((A + 1) + (A - 1) * c + k), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - k),
                   (A + 1) - (A - 1) * c + k, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - k);
    }
    void reset() { z1 = {}; z2 = {}; }
    float process (size_t c, float in)
    {
        const double x = in, y = b0 * x + z1[c];
        z1[c] = b1 * x - a1 * y + z2[c];
        z2[c] = b2 * x - a2 * y;
        return (float) y;
    }
private:
    void normalise (double n0, double n1, double n2, double d0, double d1, double d2)
    { b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0; }
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    std::array<double, 2> z1 {}, z2 {};
};

// Output colour. Lows saturate before highs, as core flux does in a transformer.
// clean: least distortion, slight top-end lift. warm: even harmonics, lift near 100 Hz.
// dense: most distortion, mainly odd, lift near 40 Hz.
class Transformer
{
public:
    enum Type { off, clean, warm, dense };

    void prepare (double newFs) { fs = newFs; driveSmooth.prepare (fs, 30); updateTone(); reset(); }
    void reset() { tone.reset(); low = {}; dcX = {}; dcY = {}; driveSmooth.snap (drive); }
    void set (int t, float d) { drive = d; if (t != type) { type = t; updateTone(); } }
    // Call once per sample frame, before processing its channels.
    void tick()
    {
        const float d = driveSmooth.next (drive);
        struct Voice { float split, low, high, bias; };
        static constexpr Voice voices[] = { { 200, 0, 0, 0 }, { 120, 0.7f, 0.25f, 0.02f },
                                            { 250, 1.0f, 0.4f, 0.22f }, { 300, 4.6f, 1.5f, 0.05f } };
        const auto& v = voices[type];
        const float amount = 0.15f + 1.0f * d * d;
        split = 1.0f - std::exp (-2.0f * kPi * v.split / (float) fs);
        dLow = v.low * amount; dHigh = v.high * amount; bias = v.bias;
        dc = std::exp (-2.0f * kPi * 4.0f / (float) fs);
        tb = std::tanh (bias); norm = 1.0f / (1.0f - tb * tb);
    }

    float process (int ch, float x)
    {
        if (type == off) return x;
        const auto c = (size_t) ch;
        low[c] += split * (x - low[c]);
        const float y = shape (low[c], dLow) + shape (x - low[c], dHigh);
        const float out = y - dcX[c] + dc * dcY[c];
        dcX[c] = y; dcY[c] = out;
        return tone.process (c, out);
    }

private:
    void updateTone()
    {
        if (type == clean) tone.setHighShelf (fs, 14000, 0.5);
        else if (type == warm) tone.setBell (fs, 100, 0.7, 0.6);
        else if (type == dense) tone.setBell (fs, 40, 0.7, 0.8);
    }

    // Unity gain for small signals, soft limiting for large ones.
    float shape (float x, float d) const { return (std::tanh (d * x + bias) - tb) * norm / d; }

    double fs = 48000;
    int type = clean;
    float drive = 0, split = 0, dLow = 1, dHigh = 1, bias = 0, tb = 0, norm = 1, dc = 0;
    std::array<float, 2> low {}, dcX {}, dcY {};
    Smoothed driveSmooth;
    ToneFilter tone;
};

// Slowly matches wet RMS to dry RMS; holds its value during silence.
class AutoGain
{
public:
    void prepare (double fs) { c = 1.0f - std::exp (-1.0f / (float) (fs * 0.8)); smooth.prepare (fs, 150); reset(); }
    void reset() { dryPow = wetPow = 0; heldDb = 0; smooth.snap (0); }
    float next (bool enabled, float dry0, float dry1, float wet0, float wet1)
    {
        dryPow += c * (dry0 * dry0 + dry1 * dry1 - dryPow);
        wetPow += c * (wet0 * wet0 + wet1 * wet1 - wetPow);
        if (dryPow > 1.0e-6f && wetPow > 1.0e-7f)
            heldDb = std::clamp (0.5f * gainToDb (dryPow / wetPow), -24.0f, 24.0f);
        return dbToGain (smooth.next (enabled ? heldDb : 0.0f));
    }
private:
    float c = 0, dryPow = 0, wetPow = 0, heldDb = 0;
    Smoothed smooth;
};

// Detector + both stages + routing. Works in place on one stereo frame.
class DualCompressor
{
public:
    void prepare (double fs) { a.prepare (fs); b.prepare (fs); filter.prepare (fs); }
    void reset() { a.reset(); b.reset(); filter.reset(); }

    void process (float& l, float& r, float keyL, float keyR, bool external, float link)
    {
        keyL = filter.process (0, keyL);
        keyR = filter.process (1, keyR);
        listenL = keyL; listenR = keyR;
        const float ma = a.nextMakeup(), mb = b.nextMakeup();

        if (routing == Routing::serial)
        {
            const auto ga = a.process (keyL, keyR, link);
            // Stage B hears what stage A puts out, unless an external key drives both.
            const float k0 = external ? 1.0f : ga[0] * ma, k1 = external ? 1.0f : ga[1] * ma;
            const auto gb = b.process (keyL * k0, keyR * k1, link);
            l *= ga[0] * gb[0] * ma * mb;
            r *= ga[1] * gb[1] * ma * mb;
        }
        else if (routing == Routing::parallel)
        {
            const auto ga = a.process (keyL, keyR, link);
            const auto gb = b.process (keyL, keyR, link);
            l *= 0.5f * (ga[0] * ma + gb[0] * mb);
            r *= 0.5f * (ga[1] * ma + gb[1] * mb);
        }
        else
        {
            const float km = 0.5f * (keyL + keyR), ks = 0.5f * (keyL - keyR);
            const float m = 0.5f * (l + r) * a.process (km, km, 1.0f)[0] * ma;
            const float s = 0.5f * (l - r) * b.process (ks, ks, 1.0f)[0] * mb;
            l = m + s; r = m - s;
        }
    }

    VcaStage a, b;
    KeyFilter filter;
    Routing routing = Routing::serial;
    float listenL = 0, listenR = 0;
};
} // namespace tweespan

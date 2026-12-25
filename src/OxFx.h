// OxFx.h - the swappable effect slots, master compressor, output bus and modulators shared by
// Rift and Meltdown (ECHOSCAPE). Every control is a 0..1 knob whose curve to real units
// matches the preset format (real = lo + (hi - lo) * knob^k), so preset values load 1:1.
#pragma once

#include "Effects.h"
#include "OutputPreset.h"

#include <array>
#include <cstdint>
#include <string>

namespace ox {

using namespace sp::dsp;

// ---------------------------------------------------------------- tempo divisions
// Synced time knobs pick one of these (in quarter notes). The preset format stores an index;
// the musical value of each index is ECHOSCAPE's ladder, chosen to sit where presets expect.
struct Div { const char* name; double beats; };
inline const Div kDiv19[19] = {
    { "1/128", 1.0 / 32 }, { "1/64T", 1.0 / 24 }, { "1/64", 1.0 / 16 }, { "1/32T", 1.0 / 12 }, { "1/32", 1.0 / 8 },
    { "1/32D", 3.0 / 16 }, { "1/16T", 1.0 / 6 }, { "1/16", 0.25 }, { "1/16D", 0.375 }, { "1/8T", 1.0 / 3 },
    { "1/8", 0.5 }, { "1/8D", 0.75 }, { "1/4T", 2.0 / 3 }, { "1/4", 1.0 }, { "1/4D", 1.5 }, { "1/2T", 4.0 / 3 },
    { "1/2", 2.0 }, { "1/2D", 3.0 }, { "1 bar", 4.0 } };
inline const Div kDiv26[26] = {
    { "1/32", 0.125 }, { "1/16T", 1.0 / 6 }, { "1/16", 0.25 }, { "1/8T", 1.0 / 3 }, { "1/8", 0.5 }, { "1/8D", 0.75 },
    { "1/4T", 2.0 / 3 }, { "1/4", 1.0 }, { "1/4D", 1.5 }, { "1/2", 2.0 }, { "1/2D", 3.0 }, { "1 bar", 4.0 },
    { "1.5 bars", 6.0 }, { "2 bars", 8.0 }, { "3 bars", 12.0 }, { "4 bars", 16.0 }, { "5 bars", 20.0 }, { "6 bars", 24.0 },
    { "7 bars", 28.0 }, { "8 bars", 32.0 }, { "10 bars", 40.0 }, { "12 bars", 48.0 }, { "14 bars", 56.0 }, { "16 bars", 64.0 },
    { "24 bars", 96.0 }, { "32 bars", 128.0 } };

inline int divIndex (float knob, int count) { return std::clamp ((int) std::lround (knob * (count - 1)), 0, count - 1); }

inline float skewed (float knob, float lo, float hi, float k) { return lo + (hi - lo) * std::pow (std::clamp (knob, 0.0f, 1.0f), k); }
inline float dbToGain (float db) { return db <= -59.5f ? 0.0f : std::pow (10.0f, db / 20.0f); }

inline std::string fmtHz (float hz)
{
    char b[32];
    if (hz >= 1000.0f) std::snprintf (b, sizeof b, "%.2f kHz", hz / 1000.0f);
    else if (hz >= 100.0f) std::snprintf (b, sizeof b, "%.0f Hz", hz);
    else std::snprintf (b, sizeof b, "%.1f Hz", hz);
    return b;
}
inline std::string fmtSec (float s)
{
    char b[32];
    if (s < 0.001f) std::snprintf (b, sizeof b, "%.0f us", s * 1e6f);
    else if (s < 1.0f) std::snprintf (b, sizeof b, "%.1f ms", s * 1000.0f);
    else std::snprintf (b, sizeof b, "%.2f s", s);
    return b;
}
inline std::string fmtPct (float x) { char b[16]; std::snprintf (b, sizeof b, "%.0f%%", x * 100.0f); return b; }
inline std::string fmtDb (float x) { char b[16]; if (x <= -59.5f) return "-inf dB"; std::snprintf (b, sizeof b, "%+.1f dB", x); return b; }

// ---------------------------------------------------------------- effect types

enum Type { kOff = 0, kCrush, kChorus, kDrive, kFilter, kPhaser, kReverb, kDelay, kComp, kFlanger, kShift, kNumTypes };
inline const char* const kTypeNames[kNumTypes] = { "Off", "Bit Crush", "Chorus", "Distortion", "Filter", "Phaser", "Reverb",
                                                   "Delay", "Compressor", "Flanger", "Freq Shift" };

enum class Unit { Pct, Hz, Sec, Db, Ratio, Plain, Div19, Choice, Semi };
struct Ctl
{
    const char* key;            // preset parameter suffix (e.g. "Cutoff"); nullptr = unused
    const char* label;
    float lo, hi, k;
    Unit unit;
    const char* const* choices = nullptr;
};
struct TypeSpec { const char* node; const char* mixKey; Ctl c[5]; };

inline const char* const kClipNames[] = { "Soft", "Hard", "Tube" };
inline const char* const kFilterModes[] = { "Low Pass 12", "Low Pass 24", "High Pass", "Band Pass" };
inline const char* const kDelayTypes[] = { "Stereo", "Ping Pong" };
inline const char* const kPosNeg[] = { "Positive", "Negative" };
inline const char* const kOffOn[] = { "Off", "On" };

inline const TypeSpec& spec (int t)
{
    static const TypeSpec s[kNumTypes] = {
        { "", "", {} },
        { "BitReducer", "WetDry", { { "Bits", "Bits", 5, 500, 2, Unit::Plain }, { "SampleReduction", "Downsample", 1, 300, 2, Unit::Ratio } } },
        { "Chorus", "WetDry", { { "Rate", "Rate", 0.001f, 50, 3.846f, Unit::Hz }, { "Depth", "Depth", 0, 1, 1, Unit::Pct },
                                { "Feedback", "Feedback", 0, 0.9f, 1, Unit::Pct }, { "Width", "Width", 0, 0.5f, 1, Unit::Pct } } },
        { "DistortionBox", "WetDry", { { "ClipGain", "Clip", 0.02f, 1, 1.5f, Unit::Plain }, { "ClipType", "Curve", 0, 2, 1, Unit::Choice, kClipNames },
                                       { "TubeHighPass", "Low Cut", 20, 1247.5f, 1, Unit::Hz }, { "TubeLowPass", "High Cut", 20, 20000, 4, Unit::Hz } } },
        { "Filter", "WetDry", { { "Cutoff", "Cutoff", 30, 22000, 4, Unit::Hz }, { "Resonance", "Reso", 0, 0.9f, 1, Unit::Pct },
                                { "Mode", "Mode", 0, 3, 1, Unit::Choice, kFilterModes }, { "Drive", "Drive", 1, 10, 1, Unit::Ratio },
                                { "FollowAmount", "Follow", -3, 3, 1, Unit::Plain } } },
        { "Phaser", "WetDry", { { "CenterFrequency", "Center", 70, 16000, 4, Unit::Hz }, { "Rate", "Rate", 0.01f, 50, 3.333f, Unit::Hz },
                                { "Feedback", "Feedback", 0, 1, 1, Unit::Pct }, { "ModulationRange", "Range", 0, 1, 1, Unit::Pct },
                                { "Stages", "Stages", 1, 32, 1, Unit::Plain } } },
        { "Reverb", "DryWet", { { "Size", "Size", 0, 1, 1, Unit::Pct }, { "Damping", "Damping", 0, 1, 1, Unit::Pct },
                                { "Width", "Width", 0, 1, 1, Unit::Pct }, { "Freeze", "Freeze", 0, 1, 1, Unit::Choice, kOffOn } } },
        { "StereoDelay", "DryWet", { { "Time", "Time", 0, 18, 1, Unit::Div19 }, { "Feedback", "Feedback", 0, 1, 1, Unit::Pct },
                                     { "LowPass", "High Cut", 20, 20000, 4, Unit::Hz }, { "HighPass", "Low Cut", 20, 20000, 4, Unit::Hz },
                                     { "Type", "Type", 0, 1, 1, Unit::Choice, kDelayTypes } } },
        { "Compressor", "WetDry", { { "Threshold", "Threshold", -30, 0, 1, Unit::Db }, { "Ratio", "Ratio", 2, 20, 1, Unit::Ratio },
                                    { "Attack", "Attack", 0.00002f, 0.1f, 5, Unit::Sec }, { "Release", "Release", 0.05f, 2, 2.857f, Unit::Sec },
                                    { "MakeupGain", "Makeup", 0, 24, 1, Unit::Db } } },
        { "Flanger", "DryWet", { { "Time", "Time", 0, 1, 1, Unit::Pct }, { "Feedback", "Feedback", 0, 1, 1, Unit::Pct },
                                 { "ModFreq", "Rate", 0, 1, 1, Unit::Pct }, { "ModRange", "Depth", 0, 1, 1, Unit::Pct },
                                 { "Type", "Polarity", 0, 1, 1, Unit::Choice, kPosNeg } } },
        { "FrequencyShifter", "DryWet", { { "Frequency", "Shift", 0, 1, 1, Unit::Pct }, { "FrequencyOffset", "Offset", -0.25f, 0.25f, 1, Unit::Plain } } },
    };
    return s[std::clamp (t, 0, kNumTypes - 1)];
}

inline std::string describe (int type, int c, float knob)
{
    const Ctl& k = spec (type).c[c];
    if (! k.key) return "-";
    const float v = skewed (knob, k.lo, k.hi, k.k);
    std::string val;
    char b[32];
    switch (k.unit)
    {
        case Unit::Pct: val = fmtPct ((v - k.lo) / (k.hi - k.lo)); break;
        case Unit::Hz: val = fmtHz (v); break;
        case Unit::Sec: val = fmtSec (v); break;
        case Unit::Db: val = fmtDb (v); break;
        case Unit::Ratio: std::snprintf (b, sizeof b, "%.1f:1", v); val = b; if (type == kCrush) { std::snprintf (b, sizeof b, "%.0fx", v); val = b; } break;
        case Unit::Div19: val = kDiv19[divIndex (knob, 19)].name; break;
        case Unit::Choice: val = k.choices[std::clamp ((int) std::lround (v), 0, (int) (k.hi))]; break;
        case Unit::Semi: std::snprintf (b, sizeof b, "%+.0f st", v); val = b; break;
        default:
            if (type == kCrush) std::snprintf (b, sizeof b, "%.1f bit", std::log2 (std::max (2.0f, v)));
            else if (type == kPhaser) std::snprintf (b, sizeof b, "%.0f", v);
            else std::snprintf (b, sizeof b, "%.2f", v);
            val = b;
    }
    return std::string (k.label) + " " + val;
}

// ---------------------------------------------------------------- DSP blocks

struct OnePole
{
    float z = 0, a = 1;
    void lowpass (double fc, double sr) { a = (float) (1.0 - std::exp (-2.0 * kPi * std::clamp (fc, 5.0, sr * 0.49) / sr)); }
    float lp (float x) { z += a * (x - z); return z; }
    float hp (float x) { return x - lp (x); }
};

struct Compressor
{
    double sr = 44100;
    float env = 0, thr = 0, ratio = 4, att = 0.01f, rel = 0.1f, makeup = 1, mix = 1;
    void prepare (double s) { sr = s; env = 0; }
    void reset() { env = 0; }
    void set (float thresholdDb, float r, float attackS, float releaseS, float makeupDb, float m)
    {
        thr = thresholdDb; ratio = std::max (1.0f, r); makeup = dbToGain (makeupDb); mix = std::clamp (m, 0.0f, 1.0f);
        att = (float) (1.0 - std::exp (-1.0 / (std::max (2e-5f, attackS) * sr)));
        rel = (float) (1.0 - std::exp (-1.0 / (std::max (0.01f, releaseS) * sr)));
    }
    void process (float& l, float& r)
    {
        const float peak = std::max (std::fabs (l), std::fabs (r));
        env += (peak > env ? att : rel) * (peak - env);
        float gain = 1.0f;
        if (env > 1e-6f)
        {
            const float db = 20.0f * std::log10 (env);
            if (db > thr) gain = std::pow (10.0f, ((thr + (db - thr) / ratio) - db) / 20.0f);
        }
        const float g = lerpf (1.0f, gain * makeup, mix);
        l *= g; r *= g;
    }
};

// Hilbert pair (two 4-stage allpass chains, 90 degrees apart over ~20 Hz..20 kHz)
struct Hilbert
{
    float za[4][4] {}, zb[4][4] {}, prevA = 0;
    static float ap (float x, float c, float (&z)[4])      // y[n] = c (x[n] + y[n-2]) - x[n-2]
    {
        const float y = c * (x + z[3]) - z[1];
        z[1] = z[0]; z[0] = x; z[3] = z[2]; z[2] = y;
        return y;
    }
    void process (float x, float& re, float& im)
    {
        static const float ca[4] = { 0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f };
        static const float cb[4] = { 0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f };
        float a = x, b = x;
        for (int i = 0; i < 4; ++i) { a = ap (a, ca[i] * ca[i], za[i]); b = ap (b, cb[i] * cb[i], zb[i]); }
        re = prevA; prevA = a;      // one-sample delay aligns the two chains
        im = b;
    }
};

// One swappable effect slot.
struct Slot
{
    double sr = 44100, bpm = 120;
    int type = kOff;
    float ctl[5] {}, mix = 1, level = 1;
    // state
    DelayLine dl, dr;
    Svf fl, fr, fl2, fr2;
    Phaser phaser;
    Reverb reverb;
    Compressor comp;
    Hilbert hl, hr;
    OnePole lpL, lpR, hpL, hpR, envF;
    double phase = 0, shiftPhase = 0;
    float holdL = 0, holdR = 0, holdCount = 0, fbL = 0, fbR = 0, env = 0;
    // derived
    float p[8] {};
    int ip = 0;

    void prepare (double s)
    {
        sr = s;
        dl.prepare ((int) (s * 4.5)); dr.prepare ((int) (s * 4.5));
        phaser.prepare (s); reverb.prepare (s); comp.prepare (s);
        reset();
    }
    void reset()
    {
        dl.clear(); dr.clear(); fl.reset(); fr.reset(); fl2.reset(); fr2.reset(); phaser.reset(); reverb.clear(); comp.reset();
        hl = Hilbert {}; hr = Hilbert {};
        lpL.z = lpR.z = hpL.z = hpR.z = envF.z = 0;
        holdL = holdR = holdCount = fbL = fbR = env = 0;
    }

    float real (int c) const { const Ctl& k = spec (type).c[c]; return k.key ? skewed (ctl[c], k.lo, k.hi, k.k) : 0.0f; }

    // knobs: ctl[0..4] and mix in 0..1 preset units, levelDb in dB
    void configure (int t, const float* knobs, float m, float levelDb, double tempo)
    {
        if (t != type) { type = t; reset(); }
        for (int i = 0; i < 5; ++i) ctl[i] = knobs[i];
        mix = std::clamp (m, 0.0f, 1.0f);
        level = dbToGain (levelDb);
        bpm = tempo;
        switch (type)
        {
            case kCrush: p[0] = std::max (2.0f, real (0)) * 0.5f; p[1] = std::max (1.0f, real (1)); break;
            case kChorus: p[0] = real (0); p[1] = real (1); p[2] = real (2); p[3] = real (3); break;
            case kDrive:
                p[0] = 1.0f / std::max (0.02f, real (0)); ip = (int) std::lround (real (1));
                hpL.lowpass (real (2), sr); hpR.a = hpL.a; lpL.lowpass (real (3), sr); lpR.a = lpL.a;
                break;
            case kFilter:
                p[0] = real (0); p[1] = real (1); ip = (int) std::lround (real (2)); p[2] = real (3); p[3] = real (4);
                envF.lowpass (8.0, sr);
                break;
            case kPhaser:
                phaser.set (real (0), real (3), real (2) * 0.9, real (1), mix, (int) std::lround (real (4)));
                break;
            case kReverb:
            {
                const bool freeze = real (3) > 0.5f;
                reverb.set (0.2 * std::pow (75.0, (double) real (0)), mix, real (1) * 0.9, 1.0 - real (1) * 0.6, real (2), 0.0);
                if (freeze) { reverb.fb = 0.999f; reverb.damp = 0.0f; }
                p[0] = freeze ? 0.0f : 1.0f;
                break;
            }
            case kDelay:
            {
                p[0] = (float) (kDiv19[divIndex (ctl[0], 19)].beats * 60.0 / std::max (20.0, bpm) * sr);
                p[0] = std::min (p[0], (float) (sr * 4.0));
                p[1] = std::min (0.97f, real (1));
                lpL.lowpass (real (2), sr); lpR.a = lpL.a; hpL.lowpass (real (3), sr); hpR.a = hpL.a;
                ip = (int) std::lround (real (4));
                break;
            }
            case kComp: comp.set (real (0), real (1), real (2), real (3), real (4), mix); break;
            case kFlanger:
                p[0] = (0.0002f + 0.0098f * real (0) * real (0)) * (float) sr;    // 0.2 .. 10 ms
                p[1] = std::min (0.95f, real (1)) * (real (4) > 0.5f ? -1.0f : 1.0f);
                p[2] = 0.02f + 9.98f * real (2) * real (2) * real (2);              // Hz
                p[3] = real (3);
                break;
            case kShift: p[0] = 2000.0f * real (0) * real (0) * real (0); p[1] = real (1); break;
            default: break;
        }
    }

    void process (float& l, float& r)
    {
        if (type == kOff) return;
        const float dryL = l, dryR = r;
        float wl = l, wr = r;
        switch (type)
        {
            case kCrush:
            {
                if (--holdCount <= 0) { holdCount += p[1]; holdL = l; holdR = r; }
                wl = std::round (holdL * p[0]) / p[0];
                wr = std::round (holdR * p[0]) / p[0];
                break;
            }
            case kChorus:
            {
                dl.push (l + fbL * p[2]); dr.push (r + fbR * p[2]);
                phase += p[0] / sr; if (phase >= 1) phase -= 1;
                const double base = 0.008 * sr, depth = 0.006 * sr * p[1];
                const float ol = dl.read (base + depth * (0.5 + 0.5 * fastSin01 (phase)));
                const float orr = dr.read (base + depth * (0.5 + 0.5 * fastSin01 (phase + 0.25 + p[3])));
                fbL = ol; fbR = orr;
                wl = ol; wr = orr;
                break;
            }
            case kDrive:
            {
                auto shape = [this] (float x)
                {
                    x *= p[0];
                    if (ip == 1) return std::clamp (x, -1.0f, 1.0f);
                    if (ip == 2) return fastTanh (x + 0.25f) - fastTanh (0.25f);
                    return fastTanh (x);
                };
                wl = lpL.lp (shape (hpL.hp (l))) / std::sqrt (p[0]);
                wr = lpR.lp (shape (hpR.hp (r))) / std::sqrt (p[0]);
                wl *= 1.6f; wr *= 1.6f;
                break;
            }
            case kFilter:
            {
                env = envF.lp (std::fabs (l) + std::fabs (r));
                const double fc = p[0] * std::pow (2.0, std::clamp (p[3] * env * 4.0, -6.0, 6.0));
                const double q = 0.5 + p[1] * 12.0;
                fl.set (fc, q, sr); fr.set (fc, q, sr);
                const float g = p[2];
                double lp, bp, hp;
                auto run = [&] (Svf& a, Svf& b, float x)
                {
                    a.tick (g > 1.01f ? fastTanh (x * g) / std::sqrt (g) : x, lp, bp, hp);
                    if (ip == 1) { b.tick (lp, lp, bp, hp); return (float) lp; }     // 24 dB: two stages
                    return (float) (ip == 0 ? lp : ip == 2 ? hp : bp);
                };
                if (ip == 1) { fl2.set (fc, 0.707, sr); fr2.set (fc, 0.707, sr); }
                wl = run (fl, fl2, l);
                wr = run (fr, fr2, r);
                break;
            }
            case kPhaser: phaser.process (l, r); l *= level; r *= level; return;      // mixes internally
            case kReverb:
            {
                float il = l * p[0], ir = r * p[0];
                reverb.mix = 1.0f;
                reverb.process (il, ir);
                wl = il * 1.5f; wr = ir * 1.5f;
                break;
            }
            case kDelay:
            {
                const float tl = dl.read (p[0]), tr = dr.read (p[0]);
                const float fl2 = hpL.hp (lpL.lp (tl)), fr2 = hpR.hp (lpR.lp (tr));
                if (ip == 1) { dl.push (0.5f * (l + r) + fr2 * p[1]); dr.push (fl2 * p[1]); }
                else { dl.push (l + fl2 * p[1]); dr.push (r + fr2 * p[1]); }
                wl = tl; wr = tr;
                break;
            }
            case kComp: comp.process (l, r); l *= level; r *= level; return;
            case kFlanger:
            {
                phase += p[2] / sr; if (phase >= 1) phase -= 1;
                const double d = 2.0 + p[0] * (1.0 - p[3] * 0.5 * (1.0 + fastSin01 (phase)));
                const double d2 = 2.0 + p[0] * (1.0 - p[3] * 0.5 * (1.0 + fastSin01 (phase + 0.25)));
                const float ol = dl.read (d), orr = dr.read (d2);
                dl.push (l + ol * p[1]); dr.push (r + orr * p[1]);
                wl = 0.5f * (l + ol); wr = 0.5f * (r + orr);
                break;
            }
            case kShift:
            {
                float re, im;
                const double fL = p[0], fR = p[0] * (1.0 + p[1] * 4.0);
                shiftPhase += 1.0 / sr; if (shiftPhase > 1e4) shiftPhase -= 1e4;
                const double phL = fL * shiftPhase, phR = fR * shiftPhase;
                hl.process (l, re, im); wl = (float) (re * fastSin01 (phL + 0.25) - im * fastSin01 (phL));
                hr.process (r, re, im); wr = (float) (re * fastSin01 (phR + 0.25) - im * fastSin01 (phR));
                break;
            }
            default: break;
        }
        l = lerpf (dryL, wl, mix) * level;
        r = lerpf (dryR, wr, mix) * level;
    }
};

// Output bus: low cut / high cut on the processed signal, dry/wet against the plugin input, gain.
struct OutputBus
{
    double sr = 44100;
    Svf hl, hr, ll, lr;
    float mix = 1, gain = 1;
    void prepare (double s) { sr = s; hl.reset(); hr.reset(); ll.reset(); lr.reset(); }
    void set (float lowCutHz, float highCutHz, float m, float gainDb)
    {
        hl.set (lowCutHz, 0.707, sr); hr.set (lowCutHz, 0.707, sr); ll.set (highCutHz, 0.707, sr); lr.set (highCutHz, 0.707, sr);
        mix = std::clamp (m, 0.0f, 1.0f); gain = dbToGain (gainDb);
    }
    void process (float dryL, float dryR, float& l, float& r)
    {
        double lp, bp, hp;
        hl.tick (l, lp, bp, hp); ll.tick (hp, lp, bp, hp); l = (float) lp;
        hr.tick (r, lp, bp, hp); lr.tick (hp, lp, bp, hp); r = (float) lp;
        l = lerpf (dryL, l, mix) * gain;
        r = lerpf (dryR, r, mix) * gain;
    }
};

// Looping, tempo-synced envelope that plays a drawn shape (the preset's clickable envelope).
struct Envelope
{
    opx::Shape shape = opx::defaultShape();
    double phase = 0;
    float value = 0, jitter = 1;
    uint32_t rng = 0x2545F491u;
    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng & 0xffffff) / 16777216.0f; }
    // cycleSec: length of one loop. Returns the value at the start of the block.
    float advance (int n, double sr, double cycleSec, float humanize, bool synced, double ppq, bool playing, double cycleBeats)
    {
        if (synced && playing && cycleBeats > 0)
        {
            phase = std::fmod (ppq / cycleBeats, 1.0);
            if (phase < 0) phase += 1.0;
        }
        else
        {
            const double before = phase;
            phase += n / (sr * std::max (0.005, cycleSec)) * jitter;
            if (phase >= 1.0) { phase -= std::floor (phase); if (before < 1.0) jitter = 1.0f + humanize * (rnd() - 0.5f); }
        }
        const float x = (float) phase * opx::kShapeSize;
        const int i = (int) x % opx::kShapeSize, j = (i + 1) % opx::kShapeSize;
        value = lerpf (shape.v[i], shape.v[j], x - std::floor (x));
        return value;
    }
};

} // namespace ox

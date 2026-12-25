// Grains.h - Rift's granular engine (ECHOSCAPE). Live input is recorded into a ring buffer;
// grains are played back from it with their own pitch, length, pan and direction. Stretch mode
// plays grains from a slower moving (or frozen) read head; the feedback path sends the grain
// output back into the buffer through low and high cut filters.
#pragma once

#include "OxFx.h"

namespace ox {

inline const char* const kScaleNames[17] = { "Free", "Chromatic", "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian",
                                             "Harmonic Minor", "Major Penta", "Minor Penta", "Blues", "Whole Tone", "Octaves",
                                             "Fifths", "Octave + Fifth", "Minor Triad" };

inline float quantizeToScale (float semis, int scale)
{
    static const int sets[17][12] = {
        { 0 }, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 },
        { 0, 1, 3, 5, 7, 8, 10 }, { 0, 2, 4, 6, 7, 9, 11 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 4, 7, 9 },
        { 0, 3, 5, 7, 10 }, { 0, 3, 5, 6, 7, 10 }, { 0, 2, 4, 6, 8, 10 }, { 0 }, { 0, 7 }, { 0, 7 }, { 0, 3, 7 } };
    static const int counts[17] = { 0, 12, 7, 7, 7, 7, 7, 7, 7, 5, 5, 6, 6, 1, 2, 2, 3 };
    if (scale <= 0 || scale > 16) return semis;
    if (scale == 14)                                  // fifths: stack of fifths
        return 7.0f * std::round (semis / 7.0f);
    const float oct = std::floor (semis / 12.0f);
    const float in = semis - oct * 12.0f;
    float best = 0, bestD = 99;
    for (int k = 0; k <= counts[scale]; ++k)
    {
        const float c = k < counts[scale] ? (float) sets[scale][k] : 12.0f;
        const float d = std::fabs (c - in);
        if (d < bestD) { bestD = d; best = c; }
    }
    return oct * 12.0f + best;
}

struct GrainSettings
{
    float mix = 1;
    double intervalSec = 0.1;
    float densRand = 0;
    int perTrigger = 1;
    double sizeSec = 0.1;
    float sizeRand = 0;
    float pitch = 0, pitchRand = 0;
    int scale = 0;
    float pan = 0, panRand = 0, window = 0.5f;
    bool reverse = false;
    double offsetSec = 0;
    bool stretch = false;
    float speed = 1;
    double retrigSec = 0;
    bool delayOn = false;
    double delaySec = 0.25;
    float feedback = 0, fbLowCut = 30, fbHighCut = 22000;
    float inputGain = 1;
};

class GrainEngine
{
public:
    static constexpr int kBufBits = 19, kBuf = 1 << kBufBits, kMask = kBuf - 1, kVoices = 64;

    void prepare (double s)
    {
        sr = s;
        bufL.assign ((size_t) kBuf, 0.0f); bufR.assign ((size_t) kBuf, 0.0f);
        delayL.prepare ((int) (s * 2.2)); delayR.prepare ((int) (s * 2.2));
        reset();
    }
    void reset()
    {
        std::fill (bufL.begin(), bufL.end(), 0.0f); std::fill (bufR.begin(), bufR.end(), 0.0f);
        delayL.clear(); delayR.clear();
        for (auto& g : voices) g.on = false;
        w = 0; filled = 0; untilNext = 0; untilRetrig = 0; head = 0; fbL = fbR = 0;
        fl.reset(); fr.reset(); fh.reset(); fhr.reset();
    }
    // visualizer access: f (pan -1..1, semitones, seconds behind the write head, 0..1 through the grain)
    template <class F> void forEachGrain (F f) const
    {
        for (const auto& g : voices)
            if (g.on)
            {
                double lag = (double) w - g.pos;
                if (lag < 0) lag += kBuf;
                f (g.uiPan, g.uiSemis, (float) (lag / sr), (float) g.age / (float) std::max (1, g.len));
            }
    }
    int activeGrains() const { int n = 0; for (auto& g : voices) n += g.on ? 1 : 0; return n; }

    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const GrainSettings& s)
    {
        fh.set (s.fbLowCut, 0.6, sr); fhr.set (s.fbLowCut, 0.6, sr);
        fl.set (s.fbHighCut, 0.6, sr); fr.set (s.fbHighCut, 0.6, sr);
        const double sizeS = std::clamp (s.sizeSec, 0.004, 4.0);
        const double overlap = sizeS / std::max (0.001, s.intervalSec) * std::max (1, s.perTrigger);
        const float norm = (float) (1.0 / std::sqrt (std::max (1.0, overlap * 0.5)));
        const double delayS = std::clamp (s.delaySec, 0.001, 2.0) * sr;
        for (int i = 0; i < n; ++i)
        {
            const float dryL = inL[i], dryR = inR[i];
            // record (input plus feedback)
            bufL[(size_t) w] = dryL * s.inputGain + fbL;
            bufR[(size_t) w] = dryR * s.inputGain + fbR;
            w = (w + 1) & kMask;
            if (filled < kBuf) ++filled;

            // stretch head
            if (s.stretch)
            {
                if (s.retrigSec > 0 && --untilRetrig <= 0) { untilRetrig = s.retrigSec * sr; head = 0; }
                head += 1.0 - s.speed;                              // lag behind the write position
                const double maxLag = std::min ((double) filled, (double) kBuf) - sizeS * sr * 2.5 - 64;
                if (head > maxLag) head = 0;
                if (head < 0) head = 0;
            }
            else head = 0;

            // triggers
            if (--untilNext <= 0)
            {
                double next = s.intervalSec * sr;
                if (s.densRand > 0) next *= 1.0 + s.densRand * (rnd() * 2.0 - 1.0) * 0.9;
                untilNext += std::max (16.0, next);
                for (int k = 0; k < s.perTrigger; ++k) spawn (s, sizeS, k);
            }

            // play grains
            float wl = 0, wr = 0;
            for (auto& g : voices)
            {
                if (! g.on) continue;
                const double p = g.pos;
                const double fl0 = std::floor (p);
                const int i0 = (int) fl0 & kMask, i1 = (i0 + 1) & kMask;
                const float t = (float) (p - fl0);
                const float a = lerpf (bufL[(size_t) i0], bufL[(size_t) i1], t);
                const float b = lerpf (bufR[(size_t) i0], bufR[(size_t) i1], t);
                float env = 1.0f;
                if (g.age < g.fade) env = window (g.age / (float) g.fade);
                else if (g.len - g.age < g.fade) env = window ((g.len - g.age) / (float) g.fade);
                wl += a * env * g.gl;
                wr += b * env * g.gr;
                g.pos += g.inc;
                if (++g.age >= g.len) g.on = false;
            }
            wl *= norm; wr *= norm;

            // grain delay
            if (s.delayOn)
            {
                delayL.push (wl); delayR.push (wr);
                wl = delayL.read (delayS); wr = delayR.read (delayS);
            }

            // feedback through the filters
            double lp, bp, hp;
            fh.tick (wl, lp, bp, hp); fl.tick (hp, lp, bp, hp); fbL = fastTanh ((float) lp * s.feedback);
            fhr.tick (wr, lp, bp, hp); fr.tick (hp, lp, bp, hp); fbR = fastTanh ((float) lp * s.feedback);

            outL[i] = lerpf (dryL, wl, s.mix);
            outR[i] = lerpf (dryR, wr, s.mix);
        }
    }

private:
    struct Grain { bool on = false; double pos = 0, inc = 1; int len = 1, age = 0, fade = 1; float gl = 1, gr = 1, uiPan = 0, uiSemis = 0; };

    double sr = 44100, head = 0, untilNext = 0, untilRetrig = 0;
    std::vector<float> bufL, bufR;
    int w = 0, filled = 0;
    std::array<Grain, kVoices> voices {};
    DelayLine delayL, delayR;
    Svf fl, fr, fh, fhr;
    float fbL = 0, fbR = 0;
    uint32_t rng = 0x9E3779B9u;
    float curWindow = 0.5f;

    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng & 0xffffff) / 16777216.0f; }
    static float window (float x) { return 0.5f - 0.5f * fastSin01 (0.25 + 0.5 * std::clamp (x, 0.0f, 1.0f)); }   // raised cosine

    void spawn (const GrainSettings& s, double sizeS, int k)
    {
        Grain* g = nullptr;
        for (auto& v : voices) if (! v.on) { g = &v; break; }
        if (! g)                                             // steal the oldest
        {
            g = &voices[0];
            for (auto& v : voices) if (v.age > g->age) g = &v;
        }
        double len = sizeS * sr;
        if (s.sizeRand > 0) len *= 1.0 + s.sizeRand * (rnd() * 2.0 - 1.0) * 0.9;
        len = std::clamp (len, 32.0, (double) kBuf / 4);
        float semis = s.pitch;
        if (s.pitchRand > 0) semis += (rnd() * 2.0f - 1.0f) * s.pitchRand * 24.0f;
        if (s.perTrigger > 1 && k > 0 && s.scale > 0) semis += (float) ((k % 3) * 12 - 12) * (s.scale == 13 ? 1.0f : 0.0f);
        semis = quantizeToScale (semis, s.scale);
        const double ratio = std::pow (2.0, std::clamp (semis, -48.0f, 48.0f) / 12.0);
        const double inc = s.reverse ? -ratio : ratio;
        double lag = s.offsetSec * sr + head + 64.0;
        if (k > 0) lag += rnd() * len * 0.5;                 // spread grains of one trigger
        if (! s.reverse && ratio > 1.0) lag += (ratio - 1.0) * len;
        if (s.reverse) lag += 0.0;
        lag = std::min (lag, std::max (64.0, (double) filled - len * (ratio + 1.0) - 64.0));
        g->on = true;
        g->pos = (double) w - lag;
        if (g->pos < 0) g->pos += kBuf;
        g->inc = inc;
        g->len = (int) len;
        g->age = 0;
        g->fade = std::max (8, (int) (len * 0.5 * std::clamp (s.window, 0.005f, 1.0f)));
        float pan = s.pan;
        if (s.panRand > 0) pan += (rnd() * 2.0f - 1.0f) * s.panRand;
        pan = std::clamp (pan, -1.0f, 1.0f);
        g->uiPan = pan; g->uiSemis = semis;
        g->gl = (float) std::cos ((pan + 1.0f) * 0.25 * kPi) * 1.4142f;
        g->gr = (float) std::sin ((pan + 1.0f) * 0.25 * kPi) * 1.4142f;
    }
};

} // namespace ox

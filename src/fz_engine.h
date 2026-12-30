// fz_engine.h - Flintz's sound. Nothing here knows about the MPC or the plugin's parameters.
//
//   input --+--> clean (Blend) --------------------------------------------------------------> sum --> out
//           +--> (+ drone) -> Low Cut -> Gain -> [soft clip <> four-stage folder] (4x) -> filter (4x) -> DC -> gate -> Level
//   one LFO (two phases for Spin) and one envelope follower move the settings, sample by sample.
//
// All controls arrive as knob positions 0..1 (bipolar depths -1..1), so modulation works where a knob would.
// MIT, (c) 2026 GreasyCratez.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace fz {

constexpr float kPi = 3.14159265358979f;

// the face knobs (both layers), in knob units 0..1
enum Knob { kMode, kBlend, kCutoff, kSpin, kReso, kGate, kGain, kLevel, kDrive, kLowCut, kRate, kShape, kAttack, kSens, kKnobs };
// modulation destinations: what each source may reach
constexpr int kLfoN = 12, kEnvN = 12;
constexpr int kLfoDest[kLfoN] = {kCutoff, kMode, kReso, kGain, kLevel, kDrive, kBlend, kLowCut, kGate, kAttack, kSens, kSpin};
constexpr int kEnvDest[kEnvN] = {kCutoff, kMode, kReso, kGain, kLevel, kDrive, kBlend, kLowCut, kGate, kRate, kShape, kSpin};

struct Settings {
    float knob[kKnobs] = {1, .5f, 1, 0, 0, 0, 0, .5f, 0, 0, .3f, 0, .5f, .5f};
    float lfo[kLfoN] = {}, env[kEnvN] = {};     // bipolar depths
    int range = 1;                              // 1, 2, 4
    bool sync = false;
    double bpm = 0, ppq = -1;                   // ppq >= 0: playing, lock to it
    int envStyle = 0;                           // 0 classic, 1 comp, 2 AR
    bool choppy = false, gateDry = false, autoLevel = false;
    float lowKeep = 0, output = 1;
    bool govern = false;                        // never louder than the input: Level above noon is the only way up
    bool engaged = true;
    // drone
    bool drone = false, hold = false, hardSync = false, ring = false;
    float note = 48, width = .5f, depth = 0, droneLevel = .7f;
    int wave = 2, bits = 12, modTo = 0;         // wave: sine tri saw pulse noise; modTo: pitch width glide
    // bends, 0..1 (all zero = the stock pedal)
    float foldDead = 0, sag = 0, caps = 0, leak = 0, flip = 0, latch = 0, cross = 0;
};

inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float lowCutHz(float k) { return 12.f * std::pow(1000.f, k) - 12.f * (1 - k); }      // 0 .. 12 kHz
inline float cutoffHz(float k) { return 20.f * std::pow(1000.f, k); }                        // 20 Hz .. 20 kHz
inline float rateHz(float k) { return .1f * std::pow(2500.f, k); }                           // 0.1 .. 250 Hz
inline float gainLin(float k) { return std::pow(10.f, 2.4f * k); }                           // 0 .. +48 dB
inline float levelLin(float k) { return 4 * k * k; }                                         // noon = unity, +12 dB
inline float resoK(float r)                     // the filter's damping: 2 (soft knee) .. flat at noon .. +6 dB .. self-oscillation
{
    if (r < .5f) return 2.f - r * (2.f - 1.4142f) * 2;
    if (r < .9f) return 1.4142f + (r - .5f) * (.5f - 1.4142f) / .4f;
    return .5f + (r - .9f) * (-.05f - .5f) / .1f;
}
inline float envSensDb(float s) { return -12.f + 48.f * s; }
inline float envTimeMul(float a) { return std::pow(2.f, (a - .5f) * 6); }
inline float gateThresholdDb(float g) { return -72.f + 60.f * g; }

// synced: what the Rate knob stands for, in cycles per quarter note. Fully left: Range picks normal, half time, triplet.
inline float syncPerBeat(float rate, int range)
{
    if (rate < .02f) return range == 2 ? .5f : range == 4 ? 1.5f : 1.f;
    static const float m[5] = {1, 2, 4, 8, 16};
    return m[std::min(4, int((rate - .02f) / .98f * 5))] * float(range);
}

// ---- tables ------------------------------------------------------------------------------------------------------
template <int N> struct Table {
    float v[N + 2] = {};
    float lo = 0, scale = 1;
    template <class F> void fill(float a, float b, F f)
    {
        lo = a; scale = N / (b - a);
        for (int i = 0; i <= N; i++) v[i] = float(f(a + (b - a) * double(i) / N));
        v[N + 1] = v[N];
    }
    float operator()(float x) const
    {
        const float t = clampf((x - lo) * scale, 0.f, float(N));
        const int i = int(t);
        return v[i] + (v[i + 1] - v[i]) * (t - float(i));
    }
};

// ---- the two shapers, with their antiderivatives (first order ADAA) ----------------------------------------------
inline float softF(float x)                    // straight to 0.5, round to 1.0 at 1.5
{
    const float a = std::fabs(x);
    float y = a;
    if (a > 1.5f) y = 1; else if (a > .5f) y = a - (a - .5f) * (a - .5f) * .5f;
    return x < 0 ? -y : y;
}
inline float softI(float x)
{
    const float a = std::fabs(x);
    if (a <= .5f) return .5f * a * a;
    if (a <= 1.5f) { const float u = a - .5f; return .5f * a * a - u * u * u * (1.f / 6); }
    return a - .54166667f;
}
constexpr float kFoldEnd = 4.5f * kPi;          // turns back at 1/2, 3/2, 5/2, 7/2 pi: four folds, then clipped flat (same sign as the drive)

struct Tables {
    Table<8192> cosT, sinF;
    Table<1024> sine, g, lc, gain;
    void build(float sr, float osr)
    {
        cosT.fill(0, kFoldEnd, [](double x) { return std::cos(x); });
        sinF.fill(0, kFoldEnd, [](double x) { return std::sin(x); });
        sine.fill(0, 1, [](double p) { return std::sin(2 * 3.141592653589793 * p); });
        g.fill(0, 1, [osr](double k) { return std::tan(3.141592653589793 * std::min(20.0 * std::pow(1000.0, k), 0.45 * osr) / osr); });
        lc.fill(0, 1, [sr](double k) { const double f = std::max(1.0, 12.0 * std::pow(1000.0, k) - 12.0 * (1 - k)); const double w = std::tan(3.141592653589793 * std::min(f, 0.45 * sr) / sr); return (1 - w) / (1 + w); });
        gain.fill(0, 1, [](double k) { return std::pow(10.0, 2.4 * k); });
    }
};

struct Shaper {
    float xs = 0, Fs = 0, xf = 0, Ff = 0;
    void reset() { xs = Fs = xf = Ff = 0; }
    float soft(float x)
    {
        const float F = softI(x), d = x - xs;
        const float y = std::fabs(d) > .002f ? (F - Fs) / d : softF(.5f * (x + xs));
        xs = x; Fs = F;
        return y;
    }
    static float fold0(const Tables& t, float x) { const float a = std::fabs(x); const float y = a < kFoldEnd ? t.sinF(a) : 1.f; return x < 0 ? -y : y; }
    float fold(const Tables& t, float x)
    {
        const float a = std::fabs(x), F = a < kFoldEnd ? -t.cosT(a) : a - kFoldEnd, d = x - xf;
        const float y = std::fabs(d) > .02f ? (F - Ff) / d : fold0(t, .5f * (x + xf));
        xf = x; Ff = F;
        return y;
    }
};

// ---- 4x oversampling: one windowed sinc for up and down ----------------------------------------------------------
constexpr int kTaps = 64, kLatency = 16;       // the clean path waits this many samples, so Blend does not comb
struct Fir {
    float h[kTaps] = {}, ph[4][16] = {};
    void build()
    {
        auto i0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 30; k++) { t *= x / (2 * k); s += t * t; } return s; };
        double sum = 0, v[kTaps];
        for (int i = 0; i < kTaps; i++)
        {
            const double m = i - (kTaps - 1) / 2.0, fc = 0.113;                 // cycles per oversampled sample: 20 kHz at 44.1 k
            const double s = std::sin(2 * 3.141592653589793 * fc * m) / (3.141592653589793 * m);
            const double u = 2.0 * i / (kTaps - 1) - 1;
            v[i] = s * i0(8.0 * std::sqrt(1 - u * u)) / i0(8.0);
            sum += v[i];
        }
        for (int i = 0; i < kTaps; i++) { h[i] = float(v[i] / sum); ph[i & 3][i >> 2] = float(4 * v[i] / sum); }
    }
};
struct Over {
    float in[32] = {}, out[128] = {};
    int ip = 0, op = 0;
    void reset() { std::memset(in, 0, sizeof in); std::memset(out, 0, sizeof out); ip = op = 0; }
    void up(const Fir& f, float x, float* y)
    {
        ip = (ip + 15) & 15;
        in[ip] = in[ip + 16] = x;
        const float* s = in + ip;
        for (int p = 0; p < 4; p++) { float a = 0; for (int k = 0; k < 16; k++) a += f.ph[p][k] * s[k]; y[p] = a; }
    }
    float down(const Fir& f, const float* v)
    {
        for (int i = 0; i < 4; i++) { op = (op + 63) & 63; out[op] = out[op + 64] = v[i]; }
        const float* s = out + op;
        float a = 0;
        for (int k = 0; k < kTaps; k++) a += f.h[k] * s[k];
        return a;
    }
};

// ---- the engine --------------------------------------------------------------------------------------------------
class Engine {
public:
    void prepare(double rate)
    {
        sr = float(rate > 1000 ? rate : 44100);
        osr = sr * 4;
        t.build(sr, osr);
        fir.build();
        reset();
    }
    void reset()
    {
        for (auto& c : ch) c = Chan();
        first = true; phase = 0; cycle = 0; envC = envGate = 0; envF = -60; arOn = false; envOut = 0; trig = 0;
        gateEnv = 0; rmsIn = rmsOut = 0; autoG = 1; dph = mph = 0; noise = 0x1ACE; noiseStep = -1; freq = 0; dEnv = 0;
        pIn = pHeld = pWet = pSum = 0; fade = -1; lastLfo[0] = lastLfo[1] = 0; lfoSm[0] = lfoSm[1] = 0;
    }
    // a preset: take the new settings at once
    void snap() { first = true; }
    float envValue() const { return envOut; }
    float lfoValue(int c) const { return lastLfo[c]; }

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const float wantFade = s.engaged ? 1.f : 0.f;
        if (fade < 0) fade = wantFade;
        if (first)
        {
            for (int i = 0; i < kKnobs; i++) k[i] = s.knob[i];
            for (int i = 0; i < kLfoN; i++) ld[i] = s.lfo[i];
            for (int i = 0; i < kEnvN; i++) ed[i] = s.env[i];
            lowKeep = s.lowKeep; outG = s.output; first = false;
            std::memcpy(k1, k, sizeof k); std::memcpy(ld1, ld, sizeof ld); std::memcpy(ed1, ed, sizeof ed);
            keep1 = lowKeep; out1 = outG;
        }
        const float sm = 1 - std::exp(-1.f / (.004f * sr)), fadeStep = 1.f / (.01f * sr);
        float perBeat = 1;
        // the two governors: slow powers of input, wet (before Level) and sum, all with the same ballistics
        const float pUp = 1 - std::exp(-1.f / (.12f * sr)), pDn = pUp, pHold = std::exp(-1.f / (2.f * sr));
        auto power = [pUp, pDn](float& p, float x) { p += (x > p ? pUp : pDn) * (x - p); };
        const bool synced = s.sync && s.bpm > 20;
        double beatsPerSample = 0, ppq = s.ppq;
        if (synced) beatsPerSample = s.bpm / 60.0 / sr;
        const float envSlew = 1 - std::exp(-1.f / (.0005f * sr)), lfoSlew = 1 - std::exp(-1.f / (.00005f * sr));
        const float gUp = 1 - std::exp(-1.f / ((s.choppy ? .0003f : .002f) * sr)), gDn = 1 - std::exp(-1.f / ((s.choppy ? .0003f : .08f) * sr));
        const float detRel = std::exp(-1.f / ((s.choppy ? .004f : .06f) * sr));
        const float dcA = std::exp(-2 * kPi * 7 / sr), keepA = std::exp(-2 * kPi * 140 / sr), autoA = 1 - std::exp(-1.f / (.3f * sr));

        for (int i = 0; i < n; i++)
        {
            const float xl = inL[i], xr = inR[i];
            // two poles in a row: a moved knob starts and ends without a corner
            for (int j = 0; j < kKnobs; j++) { k1[j] += sm * (s.knob[j] - k1[j]); k[j] += sm * (k1[j] - k[j]); }
            for (int j = 0; j < kLfoN; j++) { ld1[j] += sm * (s.lfo[j] - ld1[j]); ld[j] += sm * (ld1[j] - ld[j]); }
            for (int j = 0; j < kEnvN; j++) { ed1[j] += sm * (s.env[j] - ed1[j]); ed[j] += sm * (ed1[j] - ed[j]); }
            keep1 += sm * (s.lowKeep - keep1); lowKeep += sm * (keep1 - lowKeep);
            out1 += sm * (s.output - out1); outG += sm * (out1 - outG);

            // ---- the knobs as the envelope and the LFO find them ---------------------------------------------------
            float v[2][kKnobs];
            const float l0 = lastLfo[0];
            // envelope settings, moved by the LFO (kAttack, kSens)
            const float atk = clampf(k[kAttack] + .5f * ld[9] * l0, 0, 1), sens = clampf(k[kSens] + .5f * ld[10] * l0, 0, 1);
            const float det = std::max(std::fabs(xl), std::fabs(xr));
            const float e = follow(s.envStyle, det, atk, sens, envSlew);
            envOut = clampf(e + s.flip * (1 - 2 * e), 0, 1);

            // ---- the LFO ------------------------------------------------------------------------------------------
            const float rate = clampf(k[kRate] + ed[9] * envOut, 0, 1), shape = clampf(k[kShape] + ed[10] * envOut, 0, 1);
            if (synced)
            {
                perBeat = syncPerBeat(rate, s.range);
                if (ppq >= 0)
                {
                    const double p = ppq * perBeat;
                    cycle = int64_t(std::floor(p)); phase = p - double(cycle);
                    ppq += beatsPerSample;
                }
                else advance(beatsPerSample * perBeat);
            }
            else advance(std::min(1000.f, rateHz(rate) * float(s.range)) / sr);
            const float spin = clampf(k[kSpin] + .5f * ld[11] * l0 + ed[11] * envOut, 0, 1);
            for (int c = 0; c < 2; c++)
            {
                double p = phase + (c ? double(spin) : 0.0);
                int64_t cy = cycle;
                if (p >= 1) { p -= 1; cy++; }
                if (p >= 1) { p -= 1; cy++; }
                lfoSm[c] += lfoSlew * (wave(float(p), cy, shape) - lfoSm[c]);
                lastLfo[c] = lfoSm[c];
            }
            for (int c = 0; c < 2; c++)
            {
                std::memcpy(v[c], k, sizeof k);
                const float lf = .5f * lastLfo[c];
                for (int j = 0; j < 9; j++) { v[c][kLfoDest[j]] += ld[j] * lf; v[c][kEnvDest[j]] += ed[j] * envOut; }
                for (int j : {int(kMode), int(kBlend), int(kCutoff), int(kReso), int(kGate), int(kGain), int(kLevel), int(kDrive), int(kLowCut)})
                    v[c][j] = clampf(v[c][j], 0, 1);
            }

            // ---- the drone ---------------------------------------------------------------------------------------
            float dr = 0;
            dEnv += .002f * ((s.drone ? 1.f : 0.f) - dEnv);
            if (dEnv > 1e-4f) dr = drone(s, lastLfo[0]) * dEnv * s.droneLevel * .35f * (s.hold ? 1.f : envOut);

            // ---- the wet path ------------------------------------------------------------------------------------
            gateEnv = det > gateEnv ? det : det + (gateEnv - det) * detRel;
            const float detDb = 20 * std::log10(gateEnv + 1e-9f);
            float wet[2], gg[2];
            const float in2[2] = {xl + dr + s.cross * .35f * ch[1].last, xr + dr + s.cross * .35f * ch[0].last};
            for (int c = 0; c < 2; c++)
            {
                Chan& h = ch[c];
                const float* m = v[c];
                const float x = in2[c];
                h.keep = x + (h.keep - x) * keepA;
                const float low = h.keep * lowKeep;
                const float u = x - low;
                const float a = t.lc(m[kLowCut]);
                h.hp = a * h.hp + .5f * (1 + a) * (u - h.hpx);
                h.hpx = u;
                float os[4];
                h.over.up(fir, h.hp, os);
                const float G = t.gain(m[kGain]), dv = m[kDrive], gk = t.g(m[kCutoff]), md = m[kMode], r = m[kReso];
                const float kk = resoK(r), vdp = r > .85f ? (r - .85f) * 3.f : 0.f;
                const float g1 = s.caps > 0 ? std::min(gk * (1 + 2.5f * s.caps), 8.f) : gk, g2 = s.caps > 0 ? gk / (1 + 2.5f * s.caps) : gk;
                const float bias = .18f * m[kGain], biasOut = softF(bias);
                const float wH = md < .5f ? 1 - 2 * md : 0, wB = md < .5f ? 2 * md : 2 - 2 * md, wL = md < .5f ? 0 : 2 * md - 1;
                const float makeup = 1.f / (1 + 1.1f * m[kGain]);
                for (int q = 0; q < 4; q++)
                {
                    float y = os[q] * G;
                    // the supply sags under load: the rails come in
                    float rail = 1;
                    if (s.sag > 0)
                    {
                        const float ay = std::min(std::fabs(y), 4.f);
                        h.sagE += (ay > h.sagE ? .002f : .00006f) * (ay - h.sagE);
                        rail = 1.f / (1 + 2.5f * s.sag * h.sagE);
                        y /= rail;
                    }
                    const float cl = h.sh.soft(y + bias) - biasOut;
                    float fo = h.sh.fold(t, y);
                    {
                        if (s.foldDead > 0)
                        {                                                      // the second fold stage does not turn
                            const float ay = std::fabs(y);
                            const float z = ay < kPi / 2 ? ay : ay < 1.5f * kPi ? kPi / 2 : ay - kPi;
                            const float d = Shaper::fold0(t, y < 0 ? -z : z);
                            fo += s.foldDead * (d - fo);
                        }
                    }
                    float x1 = (cl + dv * (fo - cl)) * rail;
                    x1 = clampf(x1, -1.6f, 1.6f) + 2e-6f * float(int32_t(h.rng = h.rng * 1664525u + 1013904223u)) * 4.6566e-10f;   // a little noise: the filter can start to sing
                    // the filter: two trapezoid integrators; they saturate only when pushed
                    const float kd = kk + vdp * h.bp * h.bp;
                    const float hp = (x1 - (kd + g2) * h.s1 - h.s2) / (1 + kd * g1 + g1 * g2);
                    const float bp = g1 * hp + h.s1;
                    h.s1 = sat(g1 * hp + bp);
                    const float lp = g2 * bp + h.s2;
                    h.s2 = sat(g2 * bp + lp);
                    h.bp = clampf(bp, -2.f, 2.f);
                    os[q] = wH * hp + wB * bp + wL * lp;
                }
                float y = h.over.down(fir, os) * makeup;
                h.dcY = y - h.dcX + dcA * h.dcY; h.dcX = y; y = h.dcY;
                // the gate
                const float th = gateThresholdDb(m[kGate]) ;
                bool open = true;
                if (m[kGate] > .004f) open = s.choppy ? detDb > th : (h.open ? detDb > th - 4 : detDb > th);
                h.open = open;
                h.gate += (open ? gUp : gDn) * ((open ? 1.f : 0.f) - h.gate);
                gg[c] = h.gate;
                wet[c] = y * h.gate;
            }

            // ---- governor 1: the wet, before Level, is no louder than what came in ---------------------------------
            power(pIn, .5f * (xl * xl + xr * xr));
            pHeld = std::max(pIn, pHeld * pHold);
            power(pWet, .5f * (wet[0] * wet[0] + wet[1] * wet[1]));
            const bool heard = s.govern && pHeld > 1e-7f;                 // with nothing coming in (the drone alone) it rests
            const float ref = .8f * std::max(pIn, .2f * pHeld);             // the tail keeps a little of the last loud moment
            const float g1 = heard && pWet > ref ? std::sqrt(ref / pWet) : 1.f;
            for (int c = 0; c < 2; c++) wet[c] *= g1 * levelLin(v[c][kLevel]);

            // ---- bends on the output -----------------------------------------------------------------------------
            for (int c = 0; c < 2; c++)
            {
                Chan& h = ch[c];
                if (s.latch > 0)
                {
                    if (h.latchN > 0) { h.latchN--; wet[c] = h.latchV; }
                    else if (std::fabs(wet[c]) > .8f - .7f * s.latch && (h.latchRest -= 1) <= 0)
                    {
                        h.latchN = int(sr * (.0005f + .004f * s.latch)); h.latchRest = sr * .02f;
                        h.latchV = wet[c] > 0 ? .7f : -.7f;
                    }
                }
                if (s.leak > 0) wet[c] += .12f * s.leak * lastLfo[c];
                h.last = clampf(wet[c], -1.5f, 1.5f);
            }

            // ---- auto level: the wet follows the loudness of the input ---------------------------------------------
            rmsIn += autoA * (.5f * (xl * xl + xr * xr) - rmsIn);
            rmsOut += autoA * (.5f * (wet[0] * wet[0] + wet[1] * wet[1]) - rmsOut);
            float want = 1;
            if (s.autoLevel && rmsIn > 1e-7f && rmsOut > 1e-7f) want = clampf(std::sqrt(rmsIn / rmsOut), .2f, 4.f);
            if (!s.autoLevel || rmsIn > 1e-7f) autoG += .0005f * (want - autoG);

            // ---- sum ----------------------------------------------------------------------------------------------
            float out[2], sum[2];
            for (int c = 0; c < 2; c++)
            {
                Chan& h = ch[c];
                const float dry = c ? xr : xl;
                const float late = h.dly[h.dp];
                h.dly[h.dp] = dry;
                h.dp = (h.dp + 1) & (kLatency - 1);
                float cl = late * 2 * v[c][kBlend];
                if (s.gateDry) cl *= gg[c];
                h.keepOut = late + (h.keepOut - late) * keepA;
                sum[c] = cl + wet[c] * autoG + h.keepOut * lowKeep;
            }
            // ---- governor 2: clean and wet together stay under the input, or under Level's lift above noon ---------
            power(pSum, .5f * (sum[0] * sum[0] + sum[1] * sum[1]));
            const float lift = std::max(1.f, levelLin(.5f * (v[0][kLevel] + v[1][kLevel]))), ceil = ref * lift * lift;
            const float g2 = heard && pSum > ceil ? std::sqrt(ceil / pSum) : 1.f;
            for (int c = 0; c < 2; c++) out[c] = limit(sum[c] * g2 * outG);
            fade = wantFade > fade ? std::min(wantFade, fade + fadeStep) : std::max(wantFade, fade - fadeStep);
            if (fade >= 1) { outL[i] = out[0]; outR[i] = out[1]; }
            else if (fade <= 0) { outL[i] = xl; outR[i] = xr; }
            else { outL[i] = xl + fade * (out[0] - xl); outR[i] = xr + fade * (out[1] - xr); }
        }
    }

private:
    struct Chan {
        Over over;
        Shaper sh;
        float keep = 0, keepOut = 0, hp = 0, hpx = 0, s1 = 0, s2 = 0, bp = 0, dcX = 0, dcY = 0, gate = 1, sagE = 0, last = 0, latchV = 0, latchRest = 0;
        float dly[kLatency] = {};
        int dp = 0, latchN = 0;
        uint32_t rng = 22222;
        bool open = true;
    };
    static float sat(float x)                  // straight to 1.2, then round, never past 2
    {
        const float a = std::fabs(x);
        if (a <= 1.2f) return x;
        const float u = std::min(a - 1.2f, 1.6f);
        const float y = 1.2f + u - u * u * .3125f;
        return x < 0 ? -y : y;
    }
    static float limit(float x)                // nothing under 0.84 is touched, never past 0.94
    {
        const float a = std::fabs(x);
        if (a <= .84f) return x;
        const float u = std::min(a - .84f, .2f);
        const float y = .84f + u - u * u * 2.5f;
        return x < 0 ? -y : y;
    }
    void advance(double inc) { phase += inc; while (phase >= 1) { phase -= 1; cycle++; } }
    static float hash(int64_t n)
    {
        uint32_t x = uint32_t(n) * 2654435761u + 0x9E3779B9u;
        x ^= x >> 15; x *= 0x2C1B3C6Du; x ^= x >> 12; x *= 0x297A2D39u; x ^= x >> 15;
        return float(int32_t(x)) * 4.6566128e-10f;
    }
    float one(int i, float p, int64_t cy) const
    {
        switch (i)
        {
            case 0: return t.sine(p);
            case 1: return p < .25f ? 4 * p : p < .75f ? 2 - 4 * p : 4 * p - 4;
            case 2: { const float q = p + .5f; return 2 * (q >= 1 ? q - 1 : q) - 1; }
            case 3: return p < .5f ? 1.f : -1.f;
            case 4: return hash(cy);
            default: { const float a = hash(cy), b = hash(cy + 1); return a + (b - a) * p; }
        }
    }
public:
    float wave(float p, int64_t cy, float shape) const
    {
        const float x = clampf(shape, 0, 1) * 5;
        const int i = std::min(4, int(x));
        const float f = x - float(i);
        const float a = one(i, p, cy);
        return f > 0 ? a + (one(i + 1, p, cy) - a) * f : a;
    }
private:
    float follow(int style, float det, float atk, float sens, float slew)
    {
        const float m = envTimeMul(atk);
        auto coef = [this](float sec) { return 1 - std::exp(-1.f / (sec * sr)); };
        if (atk != lastAtk || style != lastStyle)
        {
            lastAtk = atk; lastStyle = style;
            cUp = coef(style == 0 ? .015f * m : style == 1 ? .002f * m : .025f * m);
            cDn = coef(style == 0 ? .18f * m : style == 1 ? .15f * m : .16f * m);
            trigDn = coef(.03f);
        }
        float e;
        if (style == 1)
        {
            const float db = std::max(-60.f, 20 * std::log10(det + 1e-9f));
            const float d = db - envF;
            envF += (d > 0 ? cUp : cDn) * d;
            e = clampf((envF + envSensDb(sens) + 30) / 36, 0, 1);
        }
        else if (style == 2)
        {
            trig += (det > trig ? .5f : trigDn) * (det - trig);
            const float th = .12f * std::pow(10.f, -(envSensDb(sens) - 12) / 20);
            if (!arOn && trig > th) arOn = true; else if (arOn && trig < th * .5f) arOn = false;
            envC += (arOn ? cUp : cDn) * ((arOn ? 1.f : 0.f) - envC);
            e = envC;
        }
        else
        {
            envC += (det > envC ? cUp : cDn) * (det - envC);
            if (sens != lastSens) { lastSens = sens; sensLin = std::pow(10.f, envSensDb(sens) / 20); }
            e = clampf(envC * sensLin, 0, 1);
        }
        envGate += slew * (e - envGate);
        return envGate;
    }
    float drone(const Settings& s, float lfo)
    {
        float note = s.note;
        if (s.modTo == 0 && s.depth > 0) note += 12 * s.depth * lfo;
        const float target = 440.f * std::pow(2.f, (note - 69) / 12);
        if (freq <= 0 || !(s.modTo == 2 && s.depth > 0)) freq = target;
        else freq += (1 - std::exp(-1.f / (s.depth * .25f * sr))) * (target - freq);
        float width = s.width;
        if (s.modTo == 1) width = clampf(width + .45f * s.depth * lfo, .02f, .98f);
        // 4 steps per sample, averaged: enough for a voice that is about to be crushed anyway
        float sum = 0;
        const float inc = freq / (sr * 4), slave = s.hardSync ? 1.5f : 1.f;
        for (int i = 0; i < 4; i++)
        {
            mph += inc; if (mph >= 1) { mph -= 1; if (s.hardSync) dph = 0; }
            dph += inc * slave; if (dph >= 1) dph -= 1;
            float y;
            switch (s.wave)
            {
                case 0: y = t.sine(dph); break;
                case 1: y = dph < .5f ? 4 * dph - 1 : 3 - 4 * dph; break;
                case 2: y = 2 * dph - 1; break;
                case 3: y = dph < width ? 1.f : -1.f; break;
                default:
                {
                    const int st = int(dph * 16);
                    if (st != noiseStep) { noiseStep = st; const uint32_t bit = ((noise >> 22) ^ (noise >> 17)) & 1; noise = ((noise << 1) | bit) & 0x7FFFFF; }
                    y = float(noise >> 11) / 2048.f - 1;
                }
            }
            sum += y;
        }
        float y = sum * .25f;
        const float steps = float(1 << std::max(3, std::min(11, s.bits - 1)));
        y = std::floor(y * steps + .5f) / steps;
        if (s.ring && s.wave == 1) y *= lfo;
        return y;
    }

    Tables t;
    Fir fir;
    Chan ch[2];
    float sr = 44100, osr = 176400;
    float k[kKnobs] = {}, ld[kLfoN] = {}, ed[kEnvN] = {}, lowKeep = 0, outG = 1;
    float k1[kKnobs] = {}, ld1[kLfoN] = {}, ed1[kEnvN] = {}, keep1 = 0, out1 = 1;
    bool first = true;
    double phase = 0;
    int64_t cycle = 0;
    float lastLfo[2] = {}, lfoSm[2] = {};
    float envC = 0, envF = -60, envGate = 0, envOut = 0, trig = 0, lastAtk = -1, lastSens = -1, sensLin = 1, cUp = 0, cDn = 0, trigDn = 0;
    int lastStyle = -1;
    bool arOn = false;
    float gateEnv = 0, rmsIn = 0, rmsOut = 0, autoG = 1, fade = -1;
    float pIn = 0, pHeld = 0, pWet = 0, pSum = 0;
    float dph = 0, mph = 0, freq = 0, dEnv = 0;
    uint32_t noise = 0x1ACE;
    int noiseStep = -1;
};

}  // namespace fz

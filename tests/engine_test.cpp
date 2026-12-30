// Flintz engine tests: python tools/run_tests.py. Prints what it measures and fails on what must hold.
#include "../src/fz_engine.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <functional>
#include <vector>
using namespace fz;
using V = std::vector<float>;
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
static const float sr = 44100;
struct Out { V l, r; };
static Out run(Engine& e, const Settings& s, const V& l, const V& r, int block = 128, std::function<void(size_t, Settings&)> move = nullptr)
{
    Out o; o.l.resize(l.size()); o.r.resize(l.size());
    Settings now = s;
    for (size_t at = 0; at < l.size(); at += size_t(block)) { const int n = int(std::min(l.size() - at, size_t(block))); if (move) move(at, now); e.process(now, &l[at], &r[at], &o.l[at], &o.r[at], n); }
    return o;
}
static Out fresh(const Settings& s, const V& x, int block = 128) { static Engine e; e.prepare(sr); return run(e, s, x, x, block); }
static float rms(const V& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; i++) s += double(x[i]) * x[i]; return float(std::sqrt(s / double(b - a))); }
static float peak(const V& x, size_t a, size_t b) { float p = 0; for (size_t i = a; i < b; i++) p = std::max(p, std::fabs(x[i])); return p; }
static float db(float x) { return 20 * std::log10(std::max(x, 1e-12f)); }
static V sine(float f, float a, float sec) { V x(size_t(sec * sr)); for (size_t i = 0; i < x.size(); i++) x[i] = a * float(std::sin(6.283185307179586 * f * double(i) / sr)); return x; }
static float amp(const V& x, double f, size_t a, size_t b)
{
    double c = 0, s = 0, w = 0;
    for (size_t i = a; i < b; i++) { const double h = .5 - .5 * std::cos(6.283185307 * double(i - a) / double(b - a)), p = 6.283185307179586 * f * double(i) / sr; c += h * x[i] * std::cos(p); s += h * x[i] * std::sin(p); w += h; }
    return float(2 * std::sqrt(c * c + s * s) / w);
}
static void fft(std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) { const std::complex<double> wl = std::polar(1.0, -6.283185307179586 / double(len)); for (size_t i = 0; i < n; i += len) { std::complex<double> w = 1; for (size_t k = 0; k < len / 2; k++) { const auto u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl; } } }
}
// the strongest partial that is not a harmonic of f (aliasing), dB under the strongest harmonic; below 20 kHz
static float aliasDb(const V& x, double f)
{
    const size_t n = 65536;
    std::vector<std::complex<double>> a(n);
    for (size_t i = 0; i < n; i++) { const double t = 6.283185307 * double(i) / double(n); const double w = .35875 - .48829 * std::cos(t) + .14128 * std::cos(2 * t) - .01168 * std::cos(3 * t); a[i] = w * x[x.size() - n + i]; }
    fft(a);
    double good = 0, bad = 0;
    for (size_t k = 1; k < n / 2; k++)
    {
        const double hz = double(k) * sr / double(n), m = std::abs(a[k]), near = std::fabs(hz / f - std::floor(hz / f + .5)) * f;
        if (near < 6 * sr / double(n) && hz > f * .5) good = std::max(good, m); else if (hz > 30 && hz < 18000) bad = std::max(bad, m);
    }
    return float(20 * std::log10((bad + 1e-12) / (good + 1e-12)));
}
static Settings plain()
{
    Settings s;
    s.knob[kMode] = 1; s.knob[kBlend] = 0; s.knob[kCutoff] = 1; s.knob[kSpin] = 0; s.knob[kReso] = 0; s.knob[kGate] = 0; s.knob[kGain] = 0;
    s.knob[kLevel] = .5f; s.knob[kDrive] = 0; s.knob[kLowCut] = 0; s.knob[kRate] = 0; s.knob[kShape] = 0; s.knob[kAttack] = 0; s.knob[kSens] = .5f;
    return s;
}
static float knobOfCutoff(float hz) { return std::log(hz / 20) / std::log(1000.f); }

int main()
{
    Engine e; e.prepare(sr);
    std::printf("bypass and transparent\n");
    {
        V x = sine(220, .3f, 1);
        Settings s = plain(); s.engaged = false; s.knob[kGain] = 1;
        Out o = fresh(s, x); float m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max(m, std::fabs(o.l[i] - x[i])); check(m == 0, "bypassed: the input, bit for bit");
        for (float f : {100.f, 1000.f, 5000.f, 10000.f})
        { V y = sine(f, .25f, 1); o = fresh(plain(), y); const float d = db(amp(o.l, f, 22050, 44100) / .25f); std::printf("  transparent reset %6.0f Hz: %+.2f dB\n", f, d); check(d < .2f && d > -2.2f, "flat, but for the filter's soft knee at resonance 0 (-2 dB at 10 kHz)"); }
    }
    std::printf("filter (LP, resonance at noon)\n");
    for (float fc : {60.f, 250.f, 1000.f, 4000.f, 12000.f})
    {
        Settings s = plain(); s.knob[kCutoff] = knobOfCutoff(fc); s.knob[kReso] = .5f;
        auto at = [&](float f) { V y = sine(f, .1f, 1); Out o = fresh(s, y); return db(amp(o.l, f, 22050, 44100) / .1f); };
        const float g = at(fc), oct2 = fc < 4000 ? at(fc * 4) : at(fc / 4);
        // find the -3 dB frequency
        float lo = fc * .5f, hi = std::min(fc * 2, 20000.f);
        for (int i = 0; i < 9; i++) { const float m = std::sqrt(lo * hi); (at(m) > -3.01f ? lo : hi) = m; }
        std::printf("  set %7.0f Hz: at cutoff %+.2f dB, -3 dB at %7.0f Hz (%+.1f %%), %s %.1f dB\n", fc, g, lo, 100 * (lo / fc - 1), fc < 4000 ? "2 oct up" : "2 oct down", oct2);
        check(std::fabs(lo / fc - 1) < .06f, "cutoff within 6 %");
        if (fc < 4000) check(oct2 < -21 && oct2 > -27, "12 dB per octave");
    }
    std::printf("mode morph at 1 kHz cutoff (dB at 100 Hz / 1 kHz / 10 kHz)\n");
    for (float m : {0.f, .25f, .5f, .75f, 1.f})
    {
        Settings s = plain(); s.knob[kCutoff] = knobOfCutoff(1000); s.knob[kReso] = .5f; s.knob[kMode] = m;
        float g[3]; int i = 0;
        for (float f : {100.f, 1000.f, 10000.f}) { V y = sine(f, .1f, 1); Out o = fresh(s, y); g[i++] = db(amp(o.l, f, 22050, 44100) / .1f); }
        std::printf("  mode %.2f: %+6.1f %+6.1f %+6.1f\n", m, g[0], g[1], g[2]);
        if (m == 0) check(g[0] < -30 && std::fabs(g[2]) < 1.5f, "high-pass");
        if (m == .5f) check(g[0] < -15 && g[2] < -15 && g[1] > -5 && g[1] < 0, "band-pass, a few dB under");
        if (m == 1) check(std::fabs(g[0]) < 1 && g[2] < -30, "low-pass");
    }
    std::printf("resonance peak (LP 1 kHz)\n");
    for (float r : {0.f, .5f, .9f})
    { Settings s = plain(); s.knob[kCutoff] = knobOfCutoff(1000); s.knob[kReso] = r; float best = -99; for (float f = 500; f < 1600; f *= 1.06f) { V y = sine(f, .08f, 1); Out o = fresh(s, y); best = std::max(best, db(amp(o.l, f, 22050, 44100) / .08f)); } std::printf("  res %.1f: peak %+.1f dB\n", r, best); if (r == .9f) check(best > 4 && best < 8, "about +6 dB before it sings"); }
    std::printf("self-oscillation (silence in)\n");
    for (float fc : {110.f, 440.f, 1760.f, 7040.f})
    {
        Settings s = plain(); s.knob[kCutoff] = knobOfCutoff(fc); s.knob[kReso] = 1; V z(size_t(6 * sr), 0.f); Out o = fresh(s, z);
        double best = 0, bf = 0; for (double f = fc * .9; f < fc * 1.1; f *= 1.002) { const float a = amp(o.l, f, z.size() - 16384, z.size()); if (a > best) { best = a; bf = f; } }
        std::printf("  %6.0f Hz: sings at %7.1f Hz (%+.0f cents), peak %.1f dBFS\n", fc, bf, 1200 * std::log2(bf / fc), db(peak(o.l, z.size() - 16384, z.size())));
        check(best > .1 && peak(o.l, 0, z.size()) < 1.0f && std::fabs(1200 * std::log2(bf / fc)) < 50, "sings in tune, bounded");
    }
    std::printf("low cut corners\n");
    for (float k : {.25f, .5f, .75f, 1.f})
    {
        Settings s = plain(); s.knob[kLowCut] = k; const float f0 = lowCutHz(k);
        float lo = 10, hi = 19000; for (int i = 0; i < 12; i++) { const float m = std::sqrt(lo * hi); V y = sine(m, .1f, .6f); Out o = fresh(s, y); Settings q = s; q.knob[kLowCut] = 0; Out ref = fresh(q, y); (db(amp(o.l, m, 8820, y.size()) / amp(ref.l, m, 8820, y.size())) < -3.01f ? lo : hi) = m; }
        std::printf("  knob %.2f: asked %7.0f Hz, -3 dB at %7.0f Hz\n", k, f0, lo);
        check(lo > f0 * .7f && lo < f0 * 1.45f, "near the asked corner");
    }
    std::printf("gain: soft clip and folds (1 kHz, 0.3 in)\n");
    for (float d : {0.f, 1.f})
    {
        std::printf("  %s:", d > 0 ? "fold " : "drive");
        std::vector<int> turns;
        for (float g : {0.f, .25f, .4f, .55f, .7f, .85f, 1.f})
        {
            // count the turns of the shaper itself over half a sine
            Shaper sh; Tables t; t.build(sr, sr * 4);
            int n = 0; float a = 0, b = 0;
            for (int i = 0; i <= 2000; i++) { const float x = .3f * gainLin(g) * std::sin(3.14159265f * i / 2000); const float y = d > 0 ? Shaper::fold0(t, x) : softF(x); if (i > 1 && ((b > a + 1e-6f && y < b - 1e-6f) || (b < a - 1e-6f && y > b + 1e-6f))) n++; if (std::fabs(y - b) > 1e-6f) { a = b; b = y; } }
            turns.push_back(n); std::printf(" g%.2f:%d", g, n);
        }
        std::printf("\n");
        if (d > 0) check(turns.front() == 1 && turns.back() == 9 && turns[3] > turns[1], "more folds with more gain, four a side and no more");   // four going up the sine, four coming down
    }
    std::printf("aliasing, strongest wrong partial (dB under the signal), 0.3 in, gain full, filter open\n");
    for (float d : {0.f, .5f, 1.f})
    {
        std::printf("  %s:", d == 0 ? "drive" : d == 1 ? "fold " : "both ");
        float worst = -999;
        for (float f : {220.f, 1245.f, 2489.f, 4978.f}) { Settings s = plain(); s.knob[kGain] = 1; s.knob[kDrive] = d; V y = sine(f, .3f, 2); Out o = fresh(s, y); const float a = aliasDb(o.l, f); worst = std::max(worst, a); std::printf("  %5.0f Hz %6.1f", f, a); }
        std::printf("\n");
        check(worst < (d == 0 ? -40.f : -25.f), d == 0 ? "under -40 dB" : "under -25 dB (a folder at +48 dB)");
    }
    std::printf("LFO rate\n");
    for (float k : {0.f, .3f, .6f, 1.f}) for (int range : {1, 4})
    {
        Settings s = plain(); s.knob[kRate] = k; s.range = range; s.knob[kShape] = .6f;                       // square
        e.prepare(sr); const float want = std::min(1000.f, rateHz(k) * range);
        const size_t n = size_t(sr * std::max(2.f, 6 / want)); V z(1, 0.f); float o1, o2, was = 0; int ups = 0; size_t first = 0, lastUp = 0;
        for (size_t i = 0; i < n; i++) { e.process(s, z.data(), z.data(), &o1, &o2, 1); const float v = e.lfoValue(0); if (was <= 0 && v > 0 && i > 0) { if (!ups) first = i; lastUp = i; ups++; } was = v; }
        const float got = ups > 1 ? (ups - 1) * sr / float(lastUp - first) : 0;
        std::printf("  knob %.1f x%d: %9.3f Hz (asked %9.3f, %+.3f %%)\n", k, range, got, want, 100 * (got / want - 1));
        check(std::fabs(got / want - 1) < .005f, "within 0.5 %");
    }
    std::printf("LFO shapes (8 points of a cycle)\n");
    {
        static const char* const nm[6] = {"sine", "tri", "saw", "square", "s&h", "ramps"};
        e.prepare(sr);
        for (int i = 0; i < 6; i++) { std::printf("  %-6s", nm[i]); for (int k = 0; k < 8; k++) std::printf(" %+.2f", e.wave(k / 8.f, 3, i / 5.f)); std::printf("\n"); }
        float jump = 0; for (float p : {.1f, .4f, .8f}) for (int k = 0; k < 500; k++) jump = std::max(jump, std::fabs(e.wave(p, 3, (k + 1) / 500.f) - e.wave(p, 3, k / 500.f)));
        check(jump < .03f, "Shape morphs without a step");
    }
    std::printf("Spin\n");
    for (float deg : {0.f, 90.f, 180.f, 360.f})
    {
        Settings s = plain(); s.knob[kRate] = std::log(20.f) / std::log(2500.f); s.knob[kSpin] = deg / 360;    // 2 Hz
        e.prepare(sr); V z(1, 0.f); float o1, o2; double c = 0, sn = 0, c2 = 0, s2 = 0;
        for (int i = 0; i < int(sr * 2); i++) { e.process(s, z.data(), z.data(), &o1, &o2, 1); const double p = 6.283185307 * 2 * i / sr; c += e.lfoValue(0) * std::cos(p); sn += e.lfoValue(0) * std::sin(p); c2 += e.lfoValue(1) * std::cos(p); s2 += e.lfoValue(1) * std::sin(p); }
        double ph = (std::atan2(c2, s2) - std::atan2(c, sn)) * 180 / 3.14159265; while (ph < -1) ph += 360; while (ph >= 359) ph -= 360;
        std::printf("  set %3.0f: measured %6.1f deg\n", deg, ph); check(std::fabs(ph - (deg == 360 ? 0 : deg)) < 2, "right against left");
    }
    std::printf("sync (120 BPM)\n");
    for (float k : {.01f, .1f, .3f, .5f, .7f, .95f}) for (int range : {1, 2, 4})
    {
        if (range > 1 && k > .015f) continue;
        Settings s = plain(); s.sync = true; s.bpm = 120; s.ppq = 0; s.knob[kRate] = k; s.range = range; s.knob[kShape] = .6f;
        e.prepare(sr); V z(1, 0.f); float o1, o2, was = 0; std::vector<int> ups;
        for (int i = 0; i < int(sr * 8); i++) { s.ppq = i * 2.0 / sr; e.process(s, z.data(), z.data(), &o1, &o2, 1); const float v = e.lfoValue(0); if (was <= 0 && v > 0 && i > 100) ups.push_back(i); was = v; }
        const float per = (ups.back() - ups.front()) / float(ups.size() - 1) / sr, beats = per * 2, want = 1 / syncPerBeat(k, range);
        const float off = std::fmod(ups.back() / sr * 2, want); const float err = std::min(off, want - off) / 2 * 1000;
        std::printf("  rate %.2f range %d: %.4f beats a cycle (want %.4f), edge %.2f ms from the grid\n", k, range, beats, want, err);
        check(std::fabs(beats / want - 1) < .001f && err < 1.f, "locked to the tempo");
    }
    std::printf("envelope (500 Hz burst 0.5 s, 0.25 amplitude): 10-90 %% rise, 90-10 %% fall, ms\n");
    {
        static const char* const nm[3] = {"Classic", "Comp", "AR"};
        for (int st = 0; st < 3; st++) for (float a : {0.f, .5f, 1.f})
        {
            Settings s = plain(); s.envStyle = st; s.knob[kAttack] = a;
            V x = sine(500, .25f, .5f); x.resize(size_t(12 * sr), 0.f);
            e.prepare(sr); V env(x.size()); float o1, o2;
            for (size_t i = 0; i < x.size(); i++) { e.process(s, &x[i], &x[i], &o1, &o2, 1); env[i] = e.envValue(); }
            const size_t off = size_t(.5f * sr); const float top = peak(env, 0, off);
            size_t t1 = 0, t2 = 0, f1 = 0, f2 = 0;
            for (size_t i = 0; i < off; i++) { if (!t1 && env[i] > .1f * top) t1 = i; if (!t2 && env[i] > .9f * top) { t2 = i; break; } }
            for (size_t i = off; i < x.size(); i++) { if (!f1 && env[i] < .9f * top) f1 = i; if (!f2 && env[i] < .1f * top) { f2 = i; break; } }
            std::printf("  %-7s attack %.1f: top %.2f, rise %7.1f, fall %7.1f\n", nm[st], a, top, (t2 - t1) / sr * 1000, f2 ? (f2 - f1) / sr * 1000 : -1.f);
            check(top > .4f, "the envelope opens");
        }
    }
    std::printf("gate (decaying 200 Hz note, threshold -36 dB)\n");
    for (int ch = 0; ch < 2; ch++)
    {
        Settings s = plain(); s.knob[kGate] = (-36 + 72) / 60.f; s.choppy = ch;
        V x = sine(200, .3f, 3); for (size_t i = 0; i < x.size(); i++) x[i] *= std::exp(-3.f * i / sr);
        Out o = fresh(s, x);
        int flips = 0; bool was = false; size_t shut = 0;
        for (size_t i = 2000; i + 221 < x.size(); i += 221) { const bool on = rms(o.l, i, i + 221) > .3f * rms(x, i, i + 221); if (i > 2000 && on != was) flips++; if (!on && was) shut = i; was = on; }
        std::printf("  %s: %d open/shut changes, last shut at %.0f ms, silent after: %.7f\n", ch ? "choppy" : "smooth", flips, shut / sr * 1000, rms(o.l, x.size() - 22050, x.size()));
        check(rms(o.l, x.size() - 22050, x.size()) < 1e-4f && (ch || flips <= 2), ch ? "shuts" : "shuts once, no chatter");
    }
    std::printf("audio-rate modulation (cutoff, mode, resonance, gain at up to 1 kHz)\n");
    for (float rate : {.75f, .9f, 1.f})
    {
        Settings s = plain(); s.knob[kCutoff] = .55f; s.knob[kReso] = 1; s.knob[kGain] = .8f; s.knob[kDrive] = .5f; s.knob[kRate] = rate; s.range = 4; s.knob[kShape] = rate == .9f ? .6f : .8f;
        s.lfo[0] = 1; s.lfo[1] = 1; s.lfo[2] = -1; s.lfo[3] = 1; s.knob[kSpin] = .5f;
        V x = sine(110, .5f, 4); Out o = fresh(s, x); bool fin = true; for (float v : o.l) fin = fin && std::isfinite(v);
        std::printf("  rate %.2f x4: peak %.2f, rms %.1f dB\n", rate, peak(o.l, 0, x.size()), db(rms(o.l, 22050, x.size())));
        check(fin && peak(o.l, 0, x.size()) <= 1.1f && peak(o.r, 0, x.size()) <= 1.1f, "bounded, finite");
    }
    std::printf("no zipper: Cutoff and Gain jumped to new places every 100 ms\n");
    {
        Settings s = plain(); s.knob[kCutoff] = .6f; V x = sine(200, .2f, 2);
        e.prepare(sr); Out o = run(e, s, x, x, 128, [&](size_t at, Settings& m) { m.knob[kCutoff] = (at / 4410) % 2 ? .45f : .85f; m.knob[kLevel] = (at / 4410) % 3 ? .5f : .35f; });
        float d2 = 0; for (size_t i = 2002; i < x.size(); i++) d2 = std::max(d2, std::fabs(o.l[i] - 2 * o.l[i - 1] + o.l[i - 2]));
        std::printf("  worst second difference %.5f (the sine's own %.5f)\n", d2, .2f * std::pow(6.2832f * 200 / sr, 2.f));
        check(d2 < .004f, "no steps");
    }
    std::printf("drone\n");
    {
        Settings s = plain(); s.drone = true; s.hold = true; s.note = 57; V z(size_t(2 * sr), 0.f);
        for (int w = 0; w < 5; w++) { s.wave = w; Out o = fresh(s, z); const float r = rms(o.l, 44100, z.size()); std::printf("  wave %d: rms %.1f dB, 220 Hz partial %.3f\n", w, db(r), amp(o.l, 220, 44100, z.size())); check(r > .02f, "sounds"); }
        s.hold = false; s.wave = 2; Out o = fresh(s, z); check(rms(o.l, 44100, z.size()) < 1e-4f, "not held and nothing played: silent");
        s.drone = false; s.hold = true; o = fresh(s, z); check(peak(o.l, 0, z.size()) < 1e-4f, "off: silent");
    }
    std::printf("bends\n");
    {
        V x = sine(150, .3f, 2); Settings s = plain(); s.knob[kGain] = .5f; s.knob[kDrive] = .5f; s.knob[kCutoff] = .7f; s.knob[kReso] = .6f; s.lfo[0] = .5f; s.env[0] = .3f; s.knob[kRate] = .5f; s.knob[kSpin] = .3f;
        const Out base = fresh(s, x);
        static const char* const nm[7] = {"fold dead", "sag", "caps", "leak", "flip", "latch", "cross"};
        for (int b = 0; b < 7; b++)
        {
            Settings q = s; float* f[7] = {&q.foldDead, &q.sag, &q.caps, &q.leak, &q.flip, &q.latch, &q.cross}; *f[b] = 1;
            Out o = fresh(q, x); float d = 0; for (size_t i = 22050; i < x.size(); i++) d += std::fabs(o.l[i] - base.l[i]); d /= float(x.size() - 22050);
            std::printf("  %-9s changes the sound by %.4f, peak %.2f\n", nm[b], d, peak(o.l, 0, x.size()));
            check(d > .004f && peak(o.l, 0, x.size()) <= 1.1f, "heard, bounded");
        }
    }
    std::printf("silence in, silence out\n");
    { Settings s = plain(); s.knob[kGain] = 1; s.knob[kDrive] = .5f; s.knob[kReso] = .8f; s.knob[kCutoff] = .5f; V z(size_t(4 * sr), 0.f); Out o = fresh(s, z); std::printf("  gain full, res 80: rms %.1f dB\n", db(rms(o.l, z.size() - 44100, z.size()))); check(rms(o.l, z.size() - 44100, z.size()) < .002f, "quiet (under -54 dB)"); }
    std::printf("block sizes\n");
    { V x = sine(333, .3f, 1); Settings s = plain(); s.knob[kGain] = .6f; s.lfo[0] = .6f; s.knob[kRate] = .6f; s.knob[kCutoff] = .5f; Out a = fresh(s, x, 512), b = fresh(s, x, 32); float m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max(m, std::fabs(a.l[i] - b.l[i])); check(m < 1e-6f, "32 and 512 frames sound the same"); }
    std::printf("CPU (best of 5, 8 s of stereo)\n");
    {
        Settings s = plain(); s.knob[kGain] = .7f; s.knob[kDrive] = .5f; s.knob[kCutoff] = .5f; s.knob[kReso] = .7f; s.knob[kRate] = .7f; s.lfo[0] = .5f; s.env[0] = .5f; s.knob[kSpin] = .4f; s.drone = true; s.hold = true; s.sag = .5f; s.foldDead = .5f; s.autoLevel = true;
        V x = sine(220, .3f, 8);
        for (int all = 0; all < 2; all++)
        {
            if (!all) { s.drone = false; s.sag = 0; s.foldDead = 0; } else { s.drone = true; s.sag = .5f; s.foldDead = .5f; }
            double best = 1e9; for (int i = 0; i < 5; i++) { e.prepare(sr); const auto a = std::chrono::steady_clock::now(); run(e, s, x, x); best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count()); }
            std::printf("  %s: %.2f %% of one core\n", all ? "drone and bends on" : "both shapers, maps ", 100 * best / 8);
        }
    }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}

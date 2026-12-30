// Clicks on control moves (handbook, "Click tests that can see clicks"): one unbroken quiet sine, one parameter stepped
// every 11000 samples; each second difference against the median of the 440 samples round it. A step is a lone spike:
// over 6 times the median and over 0.0006. The same setting standing still is the reference.

#include "../src/Flintz.cpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

static int fails = 0;

static std::vector<float> run(int param, const std::vector<std::pair<int, float>>& setup, int steps)
{
    Flintz g;
    g.prepare(48000, 128);
    for (auto& s : setup) g.set(s.first, s.second);
    std::vector<float> out;
    long at = 0;
    float lo = 0, hi = 1, def = 0;
    if (param >= 0) { const mpc::Param& d = g.param(param); lo = d.toPlain(0); hi = d.toPlain(1); def = g.get(param); }
    const float seq[6] = {hi, lo, def, .5f * (lo + hi), lo, hi};
    int next = 11000, k = 0;
    while ((int)out.size() < 11000 * (steps + 1))
    {
        float a[128], b[128];
        for (int i = 0; i < 128; i++, at++) a[i] = b[i] = .08f * float(std::sin(6.283185307179586 * 196 * double(at) / 48000));
        if (param >= 0 && (int)out.size() >= next) { g.set(param, float(seq[k++ % 6])); next += 11000; }
        const float* in[] = {a, b}; float* o[] = {a, b};
        mpc::ProcessContext c; c.inputs = in; c.outputs = o; c.numInputs = c.numOutputs = 2; c.numFrames = 128; c.sampleRate = 48000;
        g.process(c);
        out.insert(out.end(), a, a + 128);
    }
    return out;
}

// the worst lone step: second difference over the median of its neighbourhood
static float worst(const std::vector<float>& x, float* size)
{
    std::vector<float> d(x.size(), 0.f), m;
    for (size_t i = 2; i < x.size(); i++) d[i] = std::fabs(x[i] - 2 * x[i - 1] + x[i - 2]);
    float w = 0;
    *size = 0;
    for (size_t i = 9000; i + 220 < x.size(); i++)
    {
        if (d[i] <= .0006f) continue;
        m.assign(d.begin() + (long)(i - 220), d.begin() + (long)(i + 220));
        std::nth_element(m.begin(), m.begin() + 220, m.end());
        const float r = d[i] / (m[220] + 1e-7f);
        if (r > w) { w = r; *size = d[i]; }
    }
    return w;
}

int main()
{
    const std::vector<std::pair<int, float>> idle = {{pGain, 0}, {pDrive, 0}, {pReso, 0}, {pCutoff, 20000}, {pLfo0, 0}, {pEnv0, 0}};
    const std::vector<std::pair<int, float>> busy = {{pGain, 0}, {pDrive, 0}, {pReso, 45}, {pCutoff, 900}, {pBlend, 60}};
    const char* const names[2] = {"idle", "moving"};
    const std::vector<std::pair<int, float>>* sets[2] = {&idle, &busy};
    for (int s = 0; s < 2; s++)
    {
        float sz;
        const float still = worst(run(-1, *sets[s], 6), &sz);
        std::printf("%s, standing still: %.1f\n", names[s], still);
        for (int p = 0; p < kCount; p++)
        {
            float size;
            const float r = worst(run(p, *sets[s], 6), &size);
            float ref = still, refSize = 0;       // ... and the biggest corner any of those standing settings makes
            if (r > 6)                                // a distorted or singing setting has its own corners: stand in each one
            {
                Flintz h; const mpc::Param& d = h.param(p);
                const float lo = d.toPlain(0), hi = d.toPlain(1);
                for (float v : {lo, .5f * (lo + hi), hi})
                {
                    float z; auto on = *sets[s]; on.push_back({p, v}); ref = std::max(ref, worst(run(-1, on, 6), &z)); refSize = std::max(refSize, z);
                }
            }
            if (r > 6 && r > ref * 1.2f && size > refSize * 1.1f)
            {
                Flintz g;
                std::printf("  FAIL %-12s ratio %6.1f, step %.5f\n", g.param(p).name.c_str(), r, size);
                ++fails;
            }
        }
    }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}

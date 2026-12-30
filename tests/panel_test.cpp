// The front panel: the three keys, the Preset switch, the face-only keys, the tempo. Drives the plugin class itself.
#include "../src/Flintz.cpp"
#include <cmath>
#include <cstdio>
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
struct Rig
{
    Flintz g; double bpm = 0; long at = 0; std::vector<float> l;
    Rig() { g.prepare(48000, 128); }
    void set(int i, float v) { g.set(i, v); }
    float get(int i) { return g.get(i); }
    std::string text(int i) { std::string s; g.formatValue(i, g.get(i), s); return s; }
    void play(float sec)
    {
        for (int n = int(sec * 48000 / 128), k = 0; k < n; k++)
        {
            float a[128], b[128]; for (int i = 0; i < 128; i++, at++) a[i] = b[i] = .25f * float(std::sin(6.283185307 * 220 * double(at) / 48000));
            const float* in[] = {a, b}; float* out[] = {a, b};
            mpc::ProcessContext c; c.inputs = in; c.outputs = out; c.numInputs = c.numOutputs = 2; c.numFrames = 128; c.sampleRate = 48000;
            if (bpm > 0) { c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = bpm; }
            g.process(c); l.insert(l.end(), a, a + 128);
        }
    }
    std::vector<float> take(float sec) { l.clear(); play(sec); return l; }
    void press(int i) { set(i, 1); play(.05f); }
};
static float diff(const std::vector<float>& a, const std::vector<float>& b) { float d = 0; for (size_t i = 0; i < a.size() && i < b.size(); i++) d = std::max(d, std::fabs(a[i] - b[i])); return d; }
int main()
{
    std::printf("reset knobs\n");
    { Rig q; q.play(.2f); q.set(pGain, 90); q.press(pReset); check(q.get(pGain) == 0 && q.get(pCutoff) == 20000 && q.get(pMode) == 100 && q.get(pLevel) == 50, "the transparent setting"); check(q.get(pReset) == 0, "the key springs back"); check(q.get(pLfo0) == 24, "the maps stay"); }
    std::printf("clear maps\n");
    { Rig q; q.play(.2f); q.press(pClrLfo); bool z = true; for (int j = 0; j < 12; j++) z = z && q.get(pLfo0 + j) == 0; check(z && q.get(pEnv0) == 36, "LFO map cleared, envelope map kept");
      q.press(pClrEnv); for (int j = 0; j < 12; j++) z = z && q.get(pEnv0 + j) == 0; check(z, "envelope map cleared"); check(q.get(pClrLfo) == 0 && q.get(pClrEnv) == 0, "both keys spring back"); }
    std::printf("preset switch\n");
    { Rig a, b; a.set(pPreset, 1); b.set(pPreset, 1); b.set(pGain, 100); b.set(pCutoff, 100); a.play(.3f); b.play(.3f); check(diff(a.take(.5f), b.take(.5f)) < 1e-6f, "the knobs wait while the stored setting plays");
      Rig c; c.play(.8f); Rig d; d.set(pPreset, 1); d.play(.8f); check(diff(c.take(.3f), d.take(.3f)) > .02f, "it sounds different from the knobs");
      for (int k = 0; k < 6; k++) { Rig e; e.set(pPreset, 1); e.set(pSlot, float(k)); auto x = e.take(1); bool fin = true; float pk = 0; for (float v : x) { fin = fin && std::isfinite(v); pk = std::max(pk, std::fabs(v)); } std::printf("  slot %d: peak %.2f\n", k, pk); check(fin && pk > .01f && pk <= 1.001f, "a stored setting plays"); } }
    std::printf("face keys change no sound\n");
    { Rig a, b; b.set(pLayer, 1); b.set(pView, 2); a.play(.3f); b.play(.3f); check(diff(a.take(.5f), b.take(.5f)) == 0, "Layer and Knob View are only the face"); }
    std::printf("tempo\n");
    { Rig q; q.set(pSync, 1); check(q.text(pRate).substr(0, 1) == "x", "synced: the Rate knob shows a multiple"); q.set(pRate, .1f); check(q.text(pRate) == "x1", "fully left, x1"); q.set(pRange, 1); check(q.text(pRate) == "Half", "x2: half time"); q.set(pRange, 2); check(q.text(pRate) == "Triplet", "x4: triplet");
      Rig a, b; a.set(pSync, 1); b.set(pSync, 1); a.bpm = 90; b.bpm = 150; a.play(.3f); b.play(.3f); check(diff(a.take(1), b.take(1)) > .01f, "the tempo moves the LFO"); }
    std::printf("bypass\n");
    { Rig q; q.set(pEngage, 0); auto x = q.take(.5f); bool same = true; for (size_t i = 0; i < x.size(); i++) same = same && x[i] == .25f * float(std::sin(6.283185307 * 220 * double(i) / 48000)); check(same, "bit exact"); }
    std::printf("bend off\n");
    { Rig a, b; for (int i = bFold; i < bBend; i++) b.set(i, 100); a.play(.3f); b.play(.3f); check(diff(a.take(.5f), b.take(.5f)) == 0, "Bend off: bit identical"); }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}

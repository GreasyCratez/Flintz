// Flintz - stereo drive, wavefolder and morphing filter that is moved by an LFO and an envelope follower, with a small
// one-voice drone. The sound is made in fz_engine.h; this file is the front panel: parameters, programs, the six
// Preset slots, the reset keys and the clock.
//
// input -> clean (Blend) + [drone -> Low Cut -> Gain -> Drive / Fold -> filter -> gate -> Level] -> Output
//
// MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "fz_engine.h"

#include <atomic>
#include <cstdio>
#include <initializer_list>
#include <utility>
#include <vector>

namespace {
// Order and ids are permanent once released. 0 = our output trim, then the face in panel order (black knob, white knob).
enum P { pOutput,
         pMode, pBlend, pCutoff, pSpin, pReso, pGate, pGain, pLevel, pDrive, pLowCut, pRate, pShape, pAttack, pSens,
         pEngage, pRange, pSync, pPreset, pSlot, pLayer, pView, pEnvStyle, pGateStyle, pGateDry, pReset, pClrLfo, pClrEnv, pLowKeep, pAuto,
         pLfo0, pEnv0 = pLfo0 + fz::kLfoN,
         pDrone = pEnv0 + fz::kEnvN, pHold, pHardSync, pRing, pNote, pWave, pWidth, pBits, pModTo, pModDepth, pDroneLvl,
         bFold, bSag, bCaps, bLeak, bFlip, bLatch, bCross, bBend, kCount };
enum View { Play, LfoMap, EnvMap };
constexpr int kSlots = 6;
// each program's Level (the wet output), set so that they are about equally loud
constexpr int kPrograms = 30;
constexpr int kLevels[kPrograms] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 68, 50, 50, 50, 50, 50, 55, 50, 50};
// the parameter behind each engine knob
constexpr int kKnobParam[fz::kKnobs] = {pMode, pBlend, pCutoff, pSpin, pReso, pGate, pGain, pLevel, pDrive, pLowCut, pRate, pShape, pAttack, pSens};
const char* const kNoteName[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
}

class Flintz : public mpc::Plugin
{
    static mpc::PluginInfo infoForHost()
    {
        mpc::PluginInfo i;
        i.name = "Flintz"; i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('F', 'l', 'n', 'z');
        i.version = 1000; i.isInstrument = false;
        i.numInputs = i.numOutputs = 2; i.tailSamples = 44100;
        return i;
    }

    fz::Engine engine;
    float sr = 44100;
    std::vector<mpc::Param> defs;
    std::vector<float> slots[kSlots];
    float last[kCount]{};
    bool first = true, down[3]{};

    void add(const mpc::Param& p) { defs.push_back(p); addParam(p); }
    void put(int i, float plain) { if (get(i) != plain) { set(i, plain); notifyHostParameterChanged(i); } }

public:
    Flintz() : mpc::Plugin(infoForHost())
    {
        auto pct = [](const char* id, const char* name, int def) { return mpc::intParam(id, name, 0, 100, def, ""); };
        add(mpc::floatParam("output", "Output", -24, 12, 0, "", 1));              // ours; harmless when the host nudges it
        add(pct("mode", "Mode", 100));                                            // high-pass .. band-pass .. low-pass
        add(mpc::intParam("blend", "Blend", 0, 200, 0, ""));                      // the clean path: 100 = as loud as bypass
        add(mpc::logParam("cutoff", "Cutoff", 20, 20000, 700, "", 0));
        add(mpc::intParam("spin", "Spin", 0, 360, 90, ""));                       // the LFO, left against right
        add(pct("resonance", "Resonance", 62));
        add(pct("gate", "Gate", 0));                                              // 0 = off
        add(pct("gain", "Gain", 42));
        add(pct("level", "Level", 50));                                           // wet output, noon = unity
        add(pct("drive_fold", "Drive/Fold", 50));
        add(pct("low_cut", "Low Cut", 0));
        add(mpc::logParam("rate", "Rate", .1f, 250, .4f, "", 2));
        add(pct("shape", "Shape", 0));
        add(pct("attack", "Attack", 45));
        add(pct("sens", "Sens", 50));
        add(mpc::boolParam("engage", "Engage", true));
        add(mpc::choiceParam("range", "Range", {"x1", "x2", "x4"}, 0));
        add(mpc::boolParam("lfo_sync", "LFO Sync", false));
        add(mpc::boolParam("preset", "Preset", false));                           // the left footswitch: a stored setting over the knobs
        add(mpc::choiceParam("slot", "Slot", {"Glass", "Warm", "Shaky", "Mouth", "Reel", "Pump"}, 0));
        add(mpc::boolParam("layer", "Layer", false));                             // face knobs: black or white print
        add(mpc::choiceParam("view", "Knob View", {"Play", "LFO Map", "Env Map"}, 0));
        add(mpc::choiceParam("env_style", "Env Style", {"Classic", "Comp", "AR"}, 0));
        add(mpc::choiceParam("gate_style", "Gate Style", {"Smooth", "Choppy"}, 0));
        add(mpc::boolParam("gate_dry", "Gate Dry", false));
        add(mpc::boolParam("reset", "Reset", false));                             // the transparent setting
        add(mpc::boolParam("clear_lfo", "Clear LFO", false));
        add(mpc::boolParam("clear_env", "Clear Env", false));
        add(pct("low_keep", "Low Keep", 0));
        add(mpc::boolParam("auto_level", "Auto Level", false));
        static const char* const lid[fz::kLfoN][2] = {{"l_cutoff", "LFO Cutoff"}, {"l_mode", "LFO Mode"}, {"l_reso", "LFO Reso"}, {"l_gain", "LFO Gain"},
            {"l_level", "LFO Level"}, {"l_drive", "LFO Drive"}, {"l_blend", "LFO Blend"}, {"l_lowcut", "LFO LowCut"}, {"l_gate", "LFO Gate"},
            {"l_attack", "LFO Attack"}, {"l_sens", "LFO Sens"}, {"l_spin", "LFO Spin"}};
        static const char* const eid[fz::kEnvN][2] = {{"e_cutoff", "Env Cutoff"}, {"e_mode", "Env Mode"}, {"e_reso", "Env Reso"}, {"e_gain", "Env Gain"},
            {"e_level", "Env Level"}, {"e_drive", "Env Drive"}, {"e_blend", "Env Blend"}, {"e_lowcut", "Env LowCut"}, {"e_gate", "Env Gate"},
            {"e_rate", "Env Rate"}, {"e_shape", "Env Shape"}, {"e_spin", "Env Spin"}};
        for (int i = 0; i < fz::kLfoN; i++) add(mpc::intParam(lid[i][0], lid[i][1], -100, 100, i == 0 ? 24 : 0, ""));
        for (int i = 0; i < fz::kEnvN; i++) add(mpc::intParam(eid[i][0], eid[i][1], -100, 100, i == 0 ? 36 : 0, ""));
        add(mpc::boolParam("drone", "Drone", false));
        add(mpc::boolParam("drone_hold", "Hold", false));                         // off: the drone follows the envelope
        add(mpc::boolParam("drone_hsync", "Hard Sync", false));
        add(mpc::boolParam("drone_ring", "Ring", false));                         // triangle times the LFO
        add(mpc::intParam("drone_note", "Note", 24, 96, 45, ""));
        add(mpc::choiceParam("drone_wave", "Wave", {"Sine", "Triangle", "Saw", "Pulse", "Noise"}, 2));
        add(mpc::intParam("drone_width", "Width", 5, 95, 50, ""));
        add(mpc::intParam("drone_bits", "Bits", 4, 12, 12, ""));
        add(mpc::choiceParam("drone_modto", "Mod To", {"Pitch", "Width", "Glide"}, 0));
        add(pct("drone_depth", "Depth", 0));
        add(pct("drone_level", "Drone Level", 60));
        add(pct("b_fold", "Fold Dead", 0));
        add(pct("b_sag", "Sag", 0));
        add(pct("b_caps", "Caps", 0));
        add(pct("b_leak", "LFO Leak", 0));
        add(pct("b_flip", "Env Flip", 0));
        add(pct("b_latch", "Latch", 0));
        add(pct("b_cross", "Cross", 0));
        add(mpc::boolParam("b_bend", "Bend", false));
        programs();
    }

    void prepare(double rate, int) override
    {
        sr = float(rate > 0 ? rate : 44100);
        engine.prepare(sr);
        first = true; down[0] = down[1] = down[2] = false;
    }
    void reset() override { engine.reset(); first = true; }

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[40];
        const float n = v * .01f;
        const int iv = int(v + (v < 0 ? -.5f : .5f));
        const bool map = i >= pLfo0 && i < pDrone;
        if (map) { std::snprintf(s, sizeof s, iv ? "%+d" : "0", iv); out = s; return true; }
        switch (i)
        {
            case pOutput: std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v)); break;
            case pMode:
                if (iv == 0) std::snprintf(s, sizeof s, "High-pass");
                else if (iv == 50) std::snprintf(s, sizeof s, "Band-pass");
                else if (iv == 100) std::snprintf(s, sizeof s, "Low-pass");
                else std::snprintf(s, sizeof s, iv < 50 ? "HP>BP %d" : "BP>LP %d", iv < 50 ? iv * 2 : (iv - 50) * 2);
                break;
            case pBlend: std::snprintf(s, sizeof s, "%d %%", iv); break;
            case pCutoff: std::snprintf(s, sizeof s, v < 1000 ? "%.0f Hz" : "%.2f kHz", double(v < 1000 ? v : v / 1000)); break;
            case pSpin: std::snprintf(s, sizeof s, "%d deg", iv); break;
            case pGate: if (v < .5f) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, "%.0f dB", double(fz::gateThresholdDb(n))); break;
            case pGain: std::snprintf(s, sizeof s, "+%.0f dB", double(48 * n)); break;
            case pLevel: if (v < .5f) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, "%+.1f dB", double(20 * std::log10(fz::levelLin(n)))); break;
            case pDrive:
                if (iv == 0) std::snprintf(s, sizeof s, "Drive");
                else if (iv == 100) std::snprintf(s, sizeof s, "Fold");
                else if (iv == 50) std::snprintf(s, sizeof s, "Both");
                else std::snprintf(s, sizeof s, "Fold %d%%", iv);
                break;
            case pLowCut:
            {
                const float f = fz::lowCutHz(n);
                if (v < .5f) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, f < 1000 ? "%.0f Hz" : "%.1f kHz", double(f < 1000 ? f : f / 1000));
                break;
            }
            case pRate:
                if (getInt(pSync))
                {
                    const float nr = std::log(v / .1f) / std::log(2500.f);
                    const float per = fz::syncPerBeat(nr, 1 << getInt(pRange));
                    std::snprintf(s, sizeof s, per == .5f ? "Half" : per == 1.5f ? "Triplet" : "x%d", int(per + .5f));
                }
                else
                {
                    const float hz = std::min(1000.f, v * float(1 << getInt(pRange)));
                    std::snprintf(s, sizeof s, hz < 10 ? "%.2f Hz" : "%.0f Hz", double(hz));
                }
                break;
            case pShape:
            {
                static const char* const nm[6] = {"Sine", "Triangle", "Saw", "Square", "S&H", "Ramps"};
                const float x = n * 5;
                const int z = std::min(4, int(x));
                const float f = x - float(z);
                if (f < .08f) std::snprintf(s, sizeof s, "%s", nm[z]); else if (f > .92f) std::snprintf(s, sizeof s, "%s", nm[z + 1]);
                else std::snprintf(s, sizeof s, "%.3s>%.3s", nm[z], nm[z + 1]);
                break;
            }
            case pAttack: std::snprintf(s, sizeof s, "x%.2f", double(fz::envTimeMul(n))); break;
            case pSens: std::snprintf(s, sizeof s, "%+.0f dB", double(fz::envSensDb(n))); break;
            case pNote: std::snprintf(s, sizeof s, "%s%d", kNoteName[((iv % 12) + 12) % 12], iv / 12 - 1); break;
            case pBits: std::snprintf(s, sizeof s, "%d bit", iv); break;
            case pReso: case pLowKeep: case pWidth: case pModDepth: case pDroneLvl:
            case bFold: case bSag: case bCaps: case bLeak: case bFlip: case bLatch: case bCross:
                std::snprintf(s, sizeof s, "%d %%", iv); break;
            default: return false;
        }
        out = s;
        return true;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 1 || !ctx.outputs) return;

        // ---- the three keys that change other knobs -------------------------------------------------------------
        static const int keys[3] = {pReset, pClrLfo, pClrEnv};
        for (int k = 0; k < 3; k++)
        {
            const bool now = get(keys[k]) > .5f;
            if (now && !down[k] && !first)
            {
                if (k == 0)
                {
                    static const std::pair<int, float> clear[] = {{pMode, 100}, {pCutoff, 20000}, {pReso, 0}, {pGain, 0}, {pDrive, 0}, {pRate, .1f}, {pAttack, 0},
                        {pBlend, 0}, {pSpin, 0}, {pGate, 0}, {pLevel, 50}, {pShape, 0}, {pLowCut, 0}, {pSens, 50}};
                    for (auto& c : clear) put(c.first, c.second);
                }
                else for (int j = 0; j < 12; j++) put((k == 1 ? int(pLfo0) : int(pEnv0)) + j, 0);
            }
            down[k] = now;
            if (now) put(keys[k], 0);                                     // the key springs back
        }

        float t[kCount];
        for (int i = 0; i < kCount; i++) t[i] = get(i);
        // Preset lit: the stored setting plays, the knobs wait
        const bool preset = t[pPreset] > .5f;
        const std::vector<float>& held = slots[std::max(0, std::min(kSlots - 1, int(t[pSlot] + .5f)))];
        if (preset)
        {
            for (int i = pMode; i <= pSens; i++) t[i] = held[(size_t)i];
            for (int i = pRange; i <= pSync; i++) t[i] = held[(size_t)i];
            for (int i = pEnvStyle; i <= pGateDry; i++) t[i] = held[(size_t)i];
            for (int i = pLowKeep; i < bFold; i++) t[i] = held[(size_t)i];
        }
        if (!first)
        {
            int moved = 0;
            for (int i = 0; i < kCount; i++) moved += t[i] != last[i];
            if (moved >= 8 && t[pPreset] == last[pPreset]) engine.snap();   // a program, not a hand
        }
        else engine.snap();
        std::copy(t, t + kCount, last);

        fz::Settings s;
        for (int k = 0; k < fz::kKnobs; k++) s.knob[k] = defs[(size_t)kKnobParam[k]].toNormalised(t[kKnobParam[k]]);
        for (int j = 0; j < fz::kLfoN; j++) s.lfo[j] = t[pLfo0 + j] * .01f;
        for (int j = 0; j < fz::kEnvN; j++) s.env[j] = t[pEnv0 + j] * .01f;
        s.range = 1 << int(t[pRange] + .5f);
        s.sync = t[pSync] > .5f;
        if (ctx.transport.valid && ctx.transport.tempoValid && ctx.transport.bpm >= 20 && ctx.transport.bpm <= 400)
        {
            s.bpm = ctx.transport.bpm;
            if (ctx.transport.playing && ctx.transport.ppqValid) s.ppq = ctx.transport.ppqPos;
        }
        s.envStyle = int(t[pEnvStyle] + .5f); s.choppy = t[pGateStyle] > .5f; s.gateDry = t[pGateDry] > .5f;
        s.autoLevel = t[pAuto] > .5f; s.lowKeep = t[pLowKeep] * .01f; s.output = std::pow(10.f, t[pOutput] * .05f); s.engaged = t[pEngage] > .5f;
        s.govern = true;
        s.drone = t[pDrone] > .5f; s.hold = t[pHold] > .5f; s.hardSync = t[pHardSync] > .5f; s.ring = t[pRing] > .5f;
        s.note = t[pNote]; s.wave = int(t[pWave] + .5f); s.width = t[pWidth] * .01f; s.bits = int(t[pBits] + .5f);
        s.modTo = int(t[pModTo] + .5f); s.depth = t[pModDepth] * .01f; s.droneLevel = t[pDroneLvl] * .01f;
        if (t[bBend] > .5f)
        {
            s.foldDead = t[bFold] * .01f; s.sag = t[bSag] * .01f; s.caps = t[bCaps] * .01f; s.leak = t[bLeak] * .01f;
            s.flip = t[bFlip] * .01f; s.latch = t[bLatch] * .01f; s.cross = t[bCross] * .01f;
        }

        const float* in[2] = {nullptr, nullptr};
        for (int c = 0; c < 2; c++) if (ctx.inputs && ctx.numInputs > 0) in[c] = ctx.inputs[std::min(c, ctx.numInputs - 1)];
        float zero[64], spare[64];
        for (int at = 0; at < n;)
        {
            const int m = std::min(n - at, 64);
            if (!in[0] || !in[1]) std::fill(zero, zero + m, 0.f);
            engine.process(s, in[0] ? in[0] + at : zero, in[1] ? in[1] + at : zero, ctx.outputs[0] + at,
                           ctx.numOutputs > 1 && ctx.outputs[1] ? ctx.outputs[1] + at : spare, m);
            if (s.ppq >= 0) s.ppq += m * s.bpm / 60.0 / sr;
            at += m;
        }
        first = false;
    }

private:
    using Set = std::initializer_list<std::pair<int, float>>;
    std::vector<float> make(Set set_) const
    {
        std::vector<float> v;
        for (const auto& p : defs) v.push_back(p.def);
        for (auto& p : set_) v[(size_t)p.first] = p.second;
        return v;
    }
    void prog(const char* name, Set set_) { std::vector<float> v = make(set_); v[pLevel] = kLevels[made++]; addProgram(name, v); }
    int made = 0;
    static constexpr int L(int j) { return pLfo0 + j; }
    static constexpr int E(int j) { return pEnv0 + j; }

    void programs()
    {
        // map columns: LFO 0 cutoff, 1 mode, 2 reso, 3 gain, 4 level, 5 drive, 6 blend, 7 low cut, 8 gate, 9 attack, 10 sens, 11 spin
        //              Env 0 cutoff, 1 mode, 2 reso, 3 gain, 4 level, 5 drive, 6 blend, 7 low cut, 8 gate, 9 rate, 10 shape, 11 spin
        // the six that also live under the Preset switch
        const Set glass = {{pMode, 100}, {pCutoff, 3200}, {pReso, 30}, {pGain, 46}, {pDrive, 100}, {pRate, 1.6f}, {pShape, 40}, {pBlend, 0},
                           {pSpin, 180}, {L(0), 0}, {L(4), -55}, {L(5), -20}, {E(0), 0}};
        const Set warm = {{pMode, 100}, {pCutoff, 6500}, {pReso, 20}, {pGain, 28}, {pDrive, 0}, {pLowCut, 12}, {L(0), 0}, {E(0), 14}, {pSpin, 0}};
        const Set shaky = {{pMode, 50}, {pCutoff, 900}, {pReso, 34}, {pGain, 18}, {pDrive, 0}, {pRate, 4.6f}, {pBlend, 0}, {pSpin, 180},
                           {L(0), 0}, {L(1), 100}, {E(0), 0}};
        const Set mouth = {{pMode, 72}, {pCutoff, 260}, {pReso, 82}, {pGain, 26}, {pDrive, 0}, {pSens, 62}, {pAttack, 34}, {L(0), 0}, {E(0), 48}};
        const Set reel = {{pMode, 78}, {pCutoff, 2400}, {pReso, 24}, {pGain, 56}, {pDrive, 14}, {pRate, 7.5f}, {pShape, 92}, {pLowCut, 30},
                          {L(0), 12}, {L(4), 24}, {E(0), 0}, {pGate, 24}};
        const Set pump = {{pMode, 100}, {pCutoff, 4200}, {pReso, 30}, {pGain, 34}, {pDrive, 40}, {pRate, 2}, {pShape, 20},
                          {pEnvStyle, 2}, {pSens, 60}, {L(0), 0}, {L(4), -40}, {E(0), 0}, {E(9), 34}};
        const Set* six[kSlots] = {&glass, &warm, &shaky, &mouth, &reel, &pump};
        for (int i = 0; i < kSlots; i++) { slots[i] = make(*six[i]); slots[i][pLevel] = kLevels[i + 1]; }

        prog("Init", {});
        prog("Backward Glass", glass);
        prog("Warm Tap", warm);
        prog("Two Rooms Shaking", shaky);
        prog("Mouth Open", mouth);
        prog("Wrinkled Reel", reel);
        prog("Pumping Light", pump);
        // drive and fold
        prog("Transparent", {{pMode, 100}, {pCutoff, 20000}, {pReso, 0}, {pGain, 0}, {pDrive, 0}, {pRate, .1f}, {pAttack, 0}, {pSpin, 0}, {L(0), 0}, {E(0), 0}});
        prog("Kindling", {{pGain, 58}, {pDrive, 0}, {pCutoff, 4200}, {pReso, 40}, {L(0), 0}, {E(0), 22}, {pLowKeep, 40}});
        prog("Flint Fuzz", {{pGain, 92}, {pDrive, 0}, {pCutoff, 3000}, {pReso, 46}, {pLowCut, 24}, {L(0), 0}, {E(0), 0}, {pGate, 30}, {pGateStyle, 1}});
        prog("Paper Folds", {{pGain, 44}, {pDrive, 100}, {pCutoff, 9000}, {pReso, 18}, {L(0), 0}, {E(0), 0}, {L(3), 46}, {pRate, .18f}, {pShape, 20},});
        prog("West Of The Crate", {{pGain, 50}, {pDrive, 100}, {pCutoff, 800}, {pReso, 58}, {L(0), 0}, {E(0), 56}, {E(3), 26}, {pSens, 58}, {pLowKeep, 60}});
        prog("Fold The Break", {{pGain, 54}, {pDrive, 66}, {pCutoff, 7000}, {pReso, 30}, {L(0), 0}, {E(5), 40}, {E(0), 0}, {pBlend, 70}, {pLowKeep, 50}});
        // the filter
        prog("Slow Sweep Sides", {{pGain, 26}, {pDrive, 20}, {pCutoff, 700}, {pReso, 72}, {pRate, .12f}, {pSpin, 180}, {L(0), 62}, {E(0), 0}});
        prog("Glass Peak", {{pMode, 50}, {pCutoff, 1500}, {pReso, 86}, {pGain, 14}, {pDrive, 0}, {pRate, .3f}, {L(0), 44}, {E(0), 0}, {pShape, 20}, {pSpin, 140}});
        prog("Thin Air Radio", {{pMode, 0}, {pCutoff, 900}, {pReso, 46}, {pGain, 46}, {pDrive, 0}, {pLowCut, 44}, {L(0), 14}, {E(0), 0},});
        prog("Step Lantern", {{pSync, 1}, {pRate, 2.5f}, {pShape, 80}, {pCutoff, 800}, {pReso, 78}, {pGain, 30}, {L(0), 56}, {E(0), 0}, {pSpin, 40},});
        prog("Eighth Gate Hop", {{pSync, 1}, {pRate, 1.f}, {pShape, 60}, {pCutoff, 2000}, {pReso, 40}, {pGain, 40}, {L(0), 0}, {E(0), 16}, {L(4), 64}, {pSpin, 180},});
        prog("Triplet Drips", {{pSync, 1}, {pRate, .1f}, {pRange, 2}, {pShape, 40}, {pCutoff, 1100}, {pReso, 84}, {pGain, 24}, {L(0), 48}, {E(0), 0},});
        prog("Metal Weather", {{pRate, 118}, {pRange, 1}, {pShape, 0}, {pCutoff, 1400}, {pReso, 60}, {pGain, 30}, {pDrive, 36}, {L(0), 52}, {E(0), 0}, {pSpin, 30},});
        prog("Talking Embers", {{pMode, 60}, {pCutoff, 420}, {pReso, 88}, {pGain, 36}, {pDrive, 10}, {pEnvStyle, 2}, {E(0), 44}, {E(9), 40}, {L(0), 16}, {pRate, 3}, {pShape, 100},});
        prog("Squeeze Box", {{pEnvStyle, 1}, {pAttack, 50}, {E(4), -28}, {E(0), 24}, {pGain, 48}, {pDrive, 0}, {pCutoff, 3200}, {L(0), 0},});
        prog("Play To Speed Up", {{pMode, 100}, {pCutoff, 1200}, {pReso, 64}, {pRate, .8f}, {E(9), 56}, {E(0), 0}, {L(0), 48}, {pSens, 58}, {pGain, 26},});
        // the drone
        prog("Coal Choir", {{pDrone, 1}, {pNote, 45}, {pWave, 3}, {pWidth, 30}, {pModTo, 1}, {pModDepth, 60}, {pCutoff, 900}, {pReso, 70}, {pGain, 26}, {E(0), 40}, {L(0), 20},});
        prog("Sync Siren Bed", {{pDrone, 1}, {pHold, 1}, {pDroneLvl, 34}, {pNote, 36}, {pWave, 2}, {pHardSync, 1}, {pBits, 8}, {pModTo, 0}, {pModDepth, 8}, {pRate, .15f}, {pCutoff, 1400}, {pReso, 50}, {pBlend, 90},});
        prog("Eight Bit Shadow", {{pDrone, 1}, {pNote, 33}, {pWave, 1}, {pRing, 1}, {pBits, 5}, {pRate, 110}, {pShape, 20}, {L(0), 0}, {E(0), 30}, {pCutoff, 2600}, {pGain, 20}, {pBlend, 60},});
        // bent
        prog("Bent: Dead Stage", {{bBend, 1}, {bFold, 100}, {bSag, 30}, {pGain, 62}, {pDrive, 100}, {pCutoff, 5200}, {pReso, 44},});
        prog("Bent: Flat Battery", {{bBend, 1}, {bSag, 48}, {bCaps, 25}, {pGain, 66}, {pDrive, 20}, {pCutoff, 2200}, {pReso, 36}});
        prog("Bent: Swapped Caps", {{bBend, 1}, {bCaps, 85}, {bCross, 40}, {pCutoff, 900}, {pReso, 80}, {pRate, .5f}, {L(0), 50}, {pSpin, 180},});
        prog("Bent: Stuck Relay", {{bBend, 1}, {bLatch, 62}, {bLeak, 40}, {bFlip, 100}, {pGain, 40}, {pCutoff, 3000}, {pRate, 6}, {pShape, 60}, {E(0), 46},});
    }
};
GC_PLUGIN_ENTRY(Flintz)

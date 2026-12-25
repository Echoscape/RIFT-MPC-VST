// Rift - a granular insert effect for the MPC by ECHOSCAPE, in the spirit of Output's Portal.
// Plays Portal presets (.xml) as well as its own:
//   <plugin>/Content/Presets/          ECHOSCAPE factory presets
//   <drive>/Rift Presets/              your presets
//   <drive>/Portal Presets/            copy Portal preset folders here (sub-folders are fine)
//
// Signal flow (the same as the preset format): input -> granulator (density, size, pitch, pan,
// window, reverse, offset, stretch/freeze, grain delay, filtered feedback) -> FX slot 1 -> FX slot 2
// -> master compressor -> output bus (low/high cut, dry/wet). Two drawn envelopes and two macros
// modulate any of it, using the depths stored in the preset.

#include "OxPlugin.h"
#include "Grains.h"

using namespace ox;

namespace {

const Div kSize8[8] = { { "1/64", 1.0 / 16 }, { "1/32", 0.125 }, { "1/16", 0.25 }, { "1/8", 0.5 }, { "1/4", 1.0 }, { "1/2", 2.0 }, { "1 bar", 4.0 }, { "2 bars", 8.0 } };
const Div kOffset9[9] = { { "0", 0.0 }, { "1/32", 0.125 }, { "1/16", 0.25 }, { "1/8", 0.5 }, { "1/4", 1.0 }, { "1/2", 2.0 }, { "1 bar", 4.0 }, { "2 bars", 8.0 }, { "4 bars", 16.0 } };

// Portal's effect slot order (ActiveSlot index)
const SlotFlavour kPortalSlots { { kCrush, kChorus, kDrive, kFilter, kPhaser, kReverb, kDelay } };

const std::string G = "MKUGranulatorNode_MainEngine_";
const std::string C = "MKUCompressor_MasterCompressor_";
const std::string O = "MKUOutputBus_MainOutput_";

double densityFreeHz (float k) { return 0.5 * std::pow (400.0, (double) k); }       // 0.5 .. 200 grains/s
double sizeFreeSec (float k) { return 0.005 * std::pow (400.0, (double) k); }       // 5 ms .. 2 s
double offsetFreeSec (float k) { return 2.0 * std::pow ((double) k, 4.0); }         // 0 .. 2 s
double delayFreeSec (float k) { return 0.001 * std::pow (2000.0, (double) k); }     // 1 ms .. 2 s

} // namespace

class Rift : public OxPlugin
{
public:
    Rift() : OxPlugin (makeInfo())
    {
        presetNode = "MKUGranulatorNode";
        pOutput = addParam (mpc::floatParam ("output", "Output", -24.0f, 12.0f, 0.0f, "dB", 1));
        addPresetParams();
        pMix = addPct ("mix", "Grain Mix", 88.0f, G + "DryWet");
        pDensity = addKnob ("density", "Density", 0.5f, G + "Density");
        pDensSync = addParam (mpc::boolParam ("density_sync", "Density Sync", true));
        pDensRand = addU ("density_rand", "Density Rand", 0, 100, 1.333f, 0, "%", 0, G + "DensityRandom");
        pGrains = addParam (mpc::intParam ("grains", "Grains", 1, 16, 2)); uMap[G + "NumGrains"] = pGrains;
        pSize = addKnob ("size", "Size", 0.43f, G + "GrainSize");
        pSizeSync = addParam (mpc::boolParam ("size_sync", "Size Sync", true));
        pSizeRand = addU ("size_rand", "Size Rand", 0, 100, 1.333f, 0, "%", 0, G + "GrainSizeRandom");
        pPitch = addParam (mpc::floatParam ("pitch", "Pitch", -24.0f, 24.0f, 0.0f, "st", 0));
        pPitchRand = addPct ("pitch_rand", "Pitch Rand", 0.0f, G + "PitchRandom");
        pScale = addParam (mpc::choiceParam ("scale", "Scale", { kScaleNames, kScaleNames + 17 }, 0)); uMap[G + "PitchScale"] = pScale;
        pPan = addU ("pan", "Pan", -100, 100, 1, 0, "%", 0, G + "Pan");
        pPanRand = addU ("pan_rand", "Pan Rand", 0, 100, 1.333f, 0, "%", 0, G + "PanRandom");
        pWindow = addU ("window", "Window", 0.5f, 100, 1, 50, "%", 0, G + "WindowShape");
        pReverse = addParam (mpc::boolParam ("reverse", "Reverse", false)); uMap[G + "ReverseActive"] = pReverse;
        pOffset = addKnob ("offset", "Offset", 0.0f, G + "GrainOffset");
        pOffsetSync = addParam (mpc::boolParam ("offset_sync", "Offset Sync", false));
        pStretch = addParam (mpc::boolParam ("stretch", "Stretch", false)); uMap[G + "StretchActive"] = pStretch;
        pSpeed = addKnob ("speed", "Speed", 0.5f, G + "StretchSpeed");
        pRetrig = addParam (mpc::intParam ("retrigger", "Retrigger", 0, 19, 0)); uMap[G + "StretchRetriggerRate"] = pRetrig;
        pDelayOn = addParam (mpc::boolParam ("delay", "Grain Delay", false)); uMap[G + "DelayActive"] = pDelayOn;
        pDelay = addKnob ("delay_time", "Delay Time", 0.6f, G + "DelayTime");
        pDelaySync = addParam (mpc::boolParam ("delay_sync", "Delay Sync", true));
        pFeedback = addU ("feedback", "Feedback", 0, 99, 1, 0, "%", 0, G + "Feedback");
        pFbLow = addU ("fb_lowcut", "FB Low Cut", 30, 22000, 4, 30, "Hz", 0, G + "FeedbackHighpassCutoff");
        pFbHigh = addU ("fb_highcut", "FB High Cut", 30, 22000, 4, 22000, "Hz", 0, G + "FeedbackLowpassCutoff");
        addSlot ("fx1", "FX1", kPortalSlots, "Slot1", "Slot1");
        addSlot ("fx2", "FX2", kPortalSlots, "Slot2", "Slot2");
        pCompOn = addParam (mpc::boolParam ("comp", "Comp", true));
        pThresh = addU ("comp_thresh", "Comp Thresh", -30, 0, 1, -6, "dB", 1, C + "Threshold");
        pRatio = addU ("comp_ratio", "Comp Ratio", 2, 20, 1, 4, ":1", 1, C + "Ratio");
        pAttack = addU ("comp_attack", "Comp Attack", 0.02f, 100, 5, 5, "ms", 2, C + "Attack");
        pRelease = addU ("comp_release", "Comp Release", 50, 2000, 2.857f, 200, "ms", 0, C + "Release");
        pMakeup = addU ("comp_makeup", "Comp Makeup", 0, 24, 1, 0, "dB", 1, C + "MakeupGain");
        pCompMix = addPct ("comp_mix", "Comp Mix", 100.0f, C + "WetDry");
        pInput = addU ("input", "Input", -60, 6, 1, 0, "dB", 1, "MKUInputBus_MainInput_InputGain");
        pLowCut = addU ("lowcut", "Low Cut", 30, 22000, 4, 30, "Hz", 0, O + "HighpassCutoff");
        pHighCut = addU ("highcut", "High Cut", 30, 22000, 4, 22000, "Hz", 0, O + "LowpassCutoff");
        pDryWet = addPct ("drywet", "Dry/Wet", 100.0f, O + "DryWet");
        pLevel = addU ("level", "Level", -60, 6, 1, 0, "dB", 1, O + "OutputGain");
        addModParams();
        addPerformParams();                 // 2.0: XY strip + visualizers (after every 1.0 parameter, so old projects load)
        pVisRow = addVis ("vis_row_1", "Vis Row 1", kPanPos + 1);
        for (int r = 1; r < kRows; ++r) addVis ("vis_row_" + std::to_string (r + 1), "Vis Row " + std::to_string (r + 1), kPanPos + 1);
        pVisTime = addVis ("vis_time_1", "Vis Time 1", kTimeSteps);
        for (int c = 1; c < kTimeCols; ++c) addVis ("vis_time_" + std::to_string (c + 1), "Vis Time " + std::to_string (c + 1), kTimeSteps);
        pVisGrains = addVis ("vis_grains", "Vis Grains", kRingSteps);
        pVisWindow = addVis ("vis_window", "Vis Window", kWindowFrames);

        scanLibrary ({ "Rift Presets", "Portal Presets", "Output/Portal Presets" });
        updateFolderKey();
        std::vector<float> init;
        for (int i = 0; i < numParams(); ++i) init.push_back (get (i));
        addProgram ("Init", init);
        if (! files.empty()) { loadedFile = 0; loadPresetFile (files[0]); updateFolderKey(); }
    }

    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        engine.prepare (sr);
        for (auto& s : fx) s.prepare (sr);
        comp.prepare (sr);
        bus.prepare (sr);
        outGain = dbToGain (get (pOutput));
        preparePerform (sr);
    }

    void reset() override
    {
        engine.reset();
        for (auto& s : fx) s.reset();
        comp.reset();
        visClock.holdFor (sr, 3.0);
    }

    void process (mpc::ProcessContext& ctx) override
    {
        if (ctx.numInputs < 2 || ctx.numOutputs < 2 || ctx.inputs == nullptr) return;
        const int n = ctx.numFrames;
        const auto& t = ctx.transport;
        const double bpm = (t.valid && t.tempoValid) ? std::clamp (t.bpm, 20.0, 400.0) : 120.0;
        const double beat = 60.0 / bpm;
        applyStrip();
        modulate (n, sr, t);

        GrainSettings s;
        s.mix = eff[pMix];
        s.intervalSec = getBool (pDensSync) ? kDiv19[18 - divIndex (eff[pDensity], 19)].beats * beat : 1.0 / densityFreeHz (eff[pDensity]);
        s.densRand = effPlain (pDensRand) / 100.0f;
        s.perTrigger = (int) effPlain (pGrains);
        s.sizeSec = getBool (pSizeSync) ? kSize8[divIndex (eff[pSize], 8)].beats * beat : sizeFreeSec (eff[pSize]);
        s.sizeRand = effPlain (pSizeRand) / 100.0f;
        s.pitch = effPlain (pPitch);
        s.pitchRand = eff[pPitchRand] * 0.5f;
        s.scale = (int) effPlain (pScale);
        s.pan = effPlain (pPan) / 100.0f;
        s.panRand = effPlain (pPanRand) / 100.0f;
        s.window = effPlain (pWindow) / 100.0f;
        s.reverse = eff[pReverse] >= 0.5f;
        s.offsetSec = getBool (pOffsetSync) ? kOffset9[divIndex (eff[pOffset], 9)].beats * beat : offsetFreeSec (eff[pOffset]);
        s.stretch = eff[pStretch] >= 0.5f;
        s.speed = eff[pSpeed] * 2.0f;
        const int rt = (int) effPlain (pRetrig);
        s.retrigSec = rt <= 0 ? 0.0 : kDiv26[std::min (25, rt + 3)].beats * beat;
        s.delayOn = eff[pDelayOn] >= 0.5f;
        s.delaySec = getBool (pDelaySync) ? kDiv19[divIndex (eff[pDelay], 19)].beats * beat : delayFreeSec (eff[pDelay]);
        s.feedback = effPlain (pFeedback) / 100.0f;
        s.fbLowCut = effPlain (pFbLow);
        s.fbHighCut = effPlain (pFbHigh);
        s.inputGain = dbToGain (effPlain (pInput));

        for (int k = 0; k < 2; ++k) configureSlot (fx[k], slots[(size_t) k], eff, bpm);
        comp.set (effPlain (pThresh), effPlain (pRatio), effPlain (pAttack) / 1000.0f, effPlain (pRelease) / 1000.0f, effPlain (pMakeup), eff[pCompMix]);
        bus.set (effPlain (pLowCut), effPlain (pHighCut), eff[pDryWet], effPlain (pLevel));
        const bool compOn = getBool (pCompOn);

        // keep the dry input: inputs and outputs may share buffers
        for (int i = 0; i < n && i < kMaxBlock; ++i) { dryL[i] = ctx.inputs[0][i]; dryR[i] = ctx.inputs[1][i]; }
        for (int start = 0; start < n; start += kMaxBlock)
        {
            const int m = std::min (kMaxBlock, n - start);
            if (start > 0) for (int i = 0; i < m; ++i) { dryL[i] = ctx.inputs[0][start + i]; dryR[i] = ctx.inputs[1][start + i]; }
            for (int i = 0; i < m; ++i) { mIn[0].push (dryL[i]); mIn[1].push (dryR[i]); }
            engine.process (dryL, dryR, wetL, wetR, m, s);
            const float target = dbToGain (get (pOutput));
            const float step = (target - outGain) / (float) m;
            for (int i = 0; i < m; ++i)
            {
                float l = wetL[i], r = wetR[i];
                fx[0].process (l, r);
                fx[1].process (l, r);
                if (compOn) comp.process (l, r);
                bus.process (dryL[i], dryR[i], l, r);
                outGain += step;
                ctx.outputs[0][start + i] = safety (l * outGain);
                ctx.outputs[1][start + i] = safety (r * outGain);
                mOut[0].push (ctx.outputs[0][start + i]); mOut[1].push (ctx.outputs[1][start + i]);
                specVis.push (ctx.outputs[0][start + i], ctx.outputs[1][start + i]);
            }
            outGain = target;
        }
        if (visClock.tick (n)) updateVisuals();
    }

    void parameterChanged (int index, float plain) override
    {
        if (index == pPreset) presetKnobChanged (plain);
    }

    bool formatValue (int index, float plain, std::string& out) override
    {
        if (formatCommon (index, plain, out)) return true;
        char b[40];
        if (index == pDensity)
        {
            if (getBool (pDensSync)) out = std::string ("every ") + kDiv19[18 - divIndex (plain, 19)].name;
            else { std::snprintf (b, sizeof b, "%.1f /s", densityFreeHz (plain)); out = b; }
            return true;
        }
        if (index == pSize) { out = getBool (pSizeSync) ? std::string (kSize8[divIndex (plain, 8)].name) : fmtSec ((float) sizeFreeSec (plain)); return true; }
        if (index == pOffset) { out = getBool (pOffsetSync) ? std::string (kOffset9[divIndex (plain, 9)].name) : fmtSec ((float) offsetFreeSec (plain)); return true; }
        if (index == pDelay) { out = getBool (pDelaySync) ? std::string (kDiv19[divIndex (plain, 19)].name) : fmtSec ((float) delayFreeSec (plain)); return true; }
        if (index == pSpeed) { std::snprintf (b, sizeof b, plain < 0.005f ? "Freeze" : "%.2fx", plain * 2.0f); out = b; return true; }
        if (index == pRetrig)
        {
            const int v = (int) std::lround (plain);
            out = v <= 0 ? std::string ("Off") : std::string ("every ") + kDiv26[std::min (25, v + 3)].name;
            return true;
        }
        if (index == pPitchRand) { std::snprintf (b, sizeof b, "+/-%.1f st", plain / 100.0f * 12.0f); out = b; return true; }
        return false;
    }

    void saveExtraState (std::vector<uint8_t>& out) override { saveCommon (out, "RFT1"); }
    void loadExtraState (const uint8_t* data, size_t size) override { loadCommon (data, size, "RFT1"); stripStateLoaded(); }

protected:
    void applyEngine (const opx::Preset& pr, std::map<std::string, int>& live) override
    {
        const std::string node = "MKUGranulatorNode_MainEngine";
        setB (pDensSync, pr.attr (node, "DensityCurrentMapping", 1) > 0.5f);
        setB (pSizeSync, pr.attr (node, "GrainSizeCurrentMapping", 1) > 0.5f);
        setB (pOffsetSync, pr.attr (node, "GrainOffsetCurrentMapping", 0) > 0.5f);
        setB (pDelaySync, pr.attr (node, "DelayTimeCurrentMapping", 1) > 0.5f);
        // Pitch is stored in semitones (its knob steps depend on the preset's interval setting)
        set (pPitch, std::clamp (pr.m (G + "Pitch", 0.0f), -24.0f, 24.0f)); notifyHostParameterChanged (pPitch);
        live[G + "Pitch"] = pPitch;
        setB (pCompOn, ! pr.bypassed ("MKUCompressor_MasterCompressor"));
    }

private:
    static constexpr int kRows = 12, kPanPos = 20, kTimeCols = 24, kTimeSteps = 8, kRingSteps = 17, kWindowFrames = 12;
    int pVisRow = -1, pVisTime = -1, pVisGrains = -1, pVisWindow = -1;

    void updateVisuals()
    {
        showCommon();
        int row[kRows] {}; float rowAge[kRows]; int col[kTimeCols] {};
        for (float& a : rowAge) a = 2.0f;
        int count = 0;
        engine.forEachGrain ([&] (float pan, float semis, float lagSec, float age)
        {
            ++count;
            const int r = std::clamp ((int) std::floor ((semis + 24.0f) / 48.0f * kRows), 0, kRows - 1);
            if (age < rowAge[r]) { rowAge[r] = age; row[r] = 1 + std::clamp ((int) std::floor ((pan + 1.0f) * 0.5f * kPanPos), 0, kPanPos - 1); }
            const int c = std::clamp ((int) std::floor (std::sqrt (std::max (0.0f, lagSec) / 4.0f) * kTimeCols), 0, kTimeCols - 1);
            ++col[c];
        });
        for (int r = 0; r < kRows; ++r) show (pVisRow + r, row[r], 18 + r);
        for (int c = 0; c < kTimeCols; ++c) show (pVisTime + c, std::min (kTimeSteps - 1, col[c] * 2), 30 + c);
        show (pVisGrains, std::min (kRingSteps - 1, count / 2), 54);
        show (pVisWindow, vis::step (eff[pWindow], kWindowFrames), 55);
    }

    static constexpr int kMaxBlock = 512;

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name = "Rift";
        info.vendor = "ECHOSCAPE";
        info.uniqueId = MPC_FOURCC ('E', 'R', 'f', 't');
        info.version = 2000;
        info.isInstrument = false;
        info.numInputs = 2;
        info.numOutputs = 2;
        info.tailSamples = 44100 * 10;
        return info;
    }

    static float safety (float x)
    {
        if (! std::isfinite (x)) return 0.0f;
        const float a = std::fabs (x), knee = 0.8f;
        if (a <= knee) return x;
        const float over = (a - knee) / (1.0f - knee);
        const float y = knee + (1.0f - knee) * (over / (1.0f + over));
        return x < 0 ? -y : y;
    }

    int pOutput, pMix, pDensity, pDensSync, pDensRand, pGrains, pSize, pSizeSync, pSizeRand, pPitch, pPitchRand, pScale, pPan, pPanRand,
        pWindow, pReverse, pOffset, pOffsetSync, pStretch, pSpeed, pRetrig, pDelayOn, pDelay, pDelaySync, pFeedback, pFbLow, pFbHigh,
        pCompOn, pThresh, pRatio, pAttack, pRelease, pMakeup, pCompMix, pInput, pLowCut, pHighCut, pDryWet, pLevel;

    double sr = 44100;
    GrainEngine engine;
    Slot fx[2];
    Compressor comp;
    OutputBus bus;
    float outGain = 1.0f;
    float dryL[kMaxBlock] {}, dryR[kMaxBlock] {}, wetL[kMaxBlock] {}, wetR[kMaxBlock] {};
};

MPC_PLUGIN_ENTRY (Rift)

// OxPlugin.h - shared plugin plumbing for Rift and Meltdown (ECHOSCAPE):
//   * preset library (factory folder + folders on the MPC drive), Preset knob, Folder label
//   * "u-knobs": parameters whose 0..1 position equals the preset format's unmapped value
//   * swappable effect slots, two drawn-shape envelopes, two macros and the modulation matrix
//   * state: preset name + modulation (so projects keep their sound without the preset file)
// Threads: presets are parsed on the host's parameter thread. The audio thread reads parameter
// atomics and a seqlock copy of the modulation state - no locks or allocation in process().
#pragma once

#include "mpc_plugin.h"
#include "OxFx.h"
#include "Vis.h"

#include <atomic>
#include <dirent.h>
#include <map>
#include <memory>
#include <mutex>
#include <sys/stat.h>

namespace ox {

constexpr int kMaxRoutes = 192;
constexpr int kMaxFiles = 4096;

struct ModState
{
    int count = 0;
    struct R { int16_t param; int8_t src; int8_t bipolar; float amount; } r[kMaxRoutes] {};
    opx::Shape env[2] = { opx::defaultShape(), opx::defaultShape() };
};

template <typename T>
struct SeqBox
{
    std::atomic<uint32_t> version { 0 };
    T data;
    void write (const T& v)
    {
        version.fetch_add (1, std::memory_order_acq_rel);
        std::atomic_thread_fence (std::memory_order_release);
        std::memcpy (static_cast<void*> (&data), &v, sizeof (T));
        std::atomic_thread_fence (std::memory_order_release);
        version.fetch_add (1, std::memory_order_acq_rel);
    }
    bool read (T& out) const
    {
        const uint32_t v1 = version.load (std::memory_order_acquire);
        if (v1 & 1u) return false;
        std::atomic_thread_fence (std::memory_order_acquire);
        std::memcpy (static_cast<void*> (&out), &data, sizeof (T));
        std::atomic_thread_fence (std::memory_order_acquire);
        return version.load (std::memory_order_acquire) == v1;
    }
};

inline std::string parentDir (const std::string& p) { const size_t i = p.find_last_of ('/'); return (i == std::string::npos || i == 0) ? std::string() : p.substr (0, i); }
inline std::string baseName (const std::string& p) { const size_t i = p.find_last_of ('/'); return i == std::string::npos ? p : p.substr (i + 1); }
inline uint32_t hashText (const std::string& s) { uint32_t h = 2166136261u; for (unsigned char c : s) h = (h ^ c) * 16777619u; return h; }

inline void findXml (const std::string& dir, std::vector<std::string>& out, int depth = 0)
{
    if (depth > 4 || (int) out.size() >= kMaxFiles) return;
    DIR* d = opendir (dir.c_str());
    if (! d) return;
    std::vector<std::string> files, dirs;
    while (dirent* e = readdir (d))
    {
        const std::string n = e->d_name;
        if (n.empty() || n[0] == '.' || n == "__MACOSX") continue;     // also skips macOS "._" files
        const std::string full = dir + "/" + n;
        struct stat st {};
        if (stat (full.c_str(), &st) != 0) continue;
        if (S_ISDIR (st.st_mode)) dirs.push_back (full);
        else if (n.size() > 4)
        {
            std::string ext = n.substr (n.size() - 4);
            for (auto& c : ext) c = (char) std::tolower ((unsigned char) c);
            if (ext == ".xml") files.push_back (full);
        }
    }
    closedir (d);
    auto ci = [] (const std::string& a, const std::string& b)
    {
        for (size_t i = 0; i < a.size() && i < b.size(); ++i)
        {
            const int x = std::tolower ((unsigned char) a[i]), y = std::tolower ((unsigned char) b[i]);
            if (x != y) return x < y;
        }
        return a.size() < b.size();
    };
    std::sort (files.begin(), files.end(), ci);
    std::sort (dirs.begin(), dirs.end(), ci);
    for (auto& f : files) if ((int) out.size() < kMaxFiles) out.push_back (f);
    for (auto& s : dirs) findXml (s, out, depth + 1);
}

// The types an effect slot offers, in the order of the preset format's ActiveSlot index.
struct SlotFlavour { std::vector<int> types; };

class OxPlugin : public mpc::Plugin
{
public:
    explicit OxPlugin (const mpc::PluginInfo& info) : mpc::Plugin (info) {}

protected:
    // ------------------------------------------------------------ parameter helpers
    std::vector<std::unique_ptr<std::string>> strings;
    const char* keep (const std::string& s) { strings.push_back (std::make_unique<std::string> (s)); return strings.back()->c_str(); }

    std::map<std::string, int> uMap;          // preset parameter name -> u-knob index

    // A float knob whose normalised position equals the preset value u (real = lo + (hi-lo) u^k).
    int addU (const std::string& id, const std::string& name, float lo, float hi, float k, float def, const char* unit, int decimals,
              const std::string& presetKey = std::string())
    {
        mpc::Param p = mpc::floatParam (keep (id), keep (name), lo, hi, def, unit, decimals);
        p.skew = 1.0f / k;
        const int i = addParam (p);
        if (! presetKey.empty()) uMap[presetKey] = i;
        return i;
    }
    int addPct (const std::string& id, const std::string& name, float def, const std::string& presetKey = std::string())
    {
        return addU (id, name, 0.0f, 100.0f, 1.0f, def, "%", 0, presetKey);
    }
    // 0..1 knob shown by formatValue (sync / free time knobs)
    int addKnob (const std::string& id, const std::string& name, float def, const std::string& presetKey = std::string())
    {
        const int i = addParam (mpc::floatParam (keep (id), keep (name), 0.0f, 1.0f, def, "", 3));
        if (! presetKey.empty()) uMap[presetKey] = i;
        return i;
    }
    int addLabel (const std::string& id, const std::string& name)
    {
        mpc::Param p = mpc::intParam (keep (id), keep (name), 0, 999, 0);
        p.automatable = false;
        return addParam (p);
    }

    // ------------------------------------------------------------ effect slots
    struct SlotParams
    {
        int type = -1, c[5] {}, mix = -1, level = -1;
        const SlotFlavour* flavour = nullptr;
        std::string group, instance;          // preset group ("Slot1") and node instance ("Slot1")
    };
    std::vector<SlotParams> slots;

    int addSlot (const std::string& prefix, const std::string& label, const SlotFlavour& fl, const std::string& group, const std::string& instance)
    {
        SlotParams s;
        s.flavour = &fl; s.group = group; s.instance = instance;
        std::vector<std::string> names { "Off" };
        for (int t : fl.types) names.push_back (kTypeNames[t]);
        s.type = addParam (mpc::choiceParam (keep (prefix + "_type"), keep (label + " Type"), names, 0));
        const char* letters[5] = { "A", "B", "C", "D", "E" };
        for (int i = 0; i < 5; ++i) s.c[i] = addKnob (prefix + "_" + std::string (1, (char) ('a' + i)), label + " " + letters[i], 0.5f);
        s.mix = addPct (prefix + "_mix", label + " Mix", 100.0f);
        s.level = addU (prefix + "_level", label + " Level", -60.0f, 6.0f, 1.0f, 0.0f, "dB", 1);
        slots.push_back (s);
        return (int) slots.size() - 1;
    }
    int slotType (const SlotParams& s, const float* eff) const
    {
        const int c = param (s.type).kind == mpc::Param::Kind::Choice ? (int) param (s.type).toPlain (eff[s.type]) : 0;
        return c <= 0 || c > (int) s.flavour->types.size() ? kOff : s.flavour->types[(size_t) c - 1];
    }
    void configureSlot (Slot& slot, const SlotParams& s, const float* eff, double bpm)
    {
        float k[5];
        for (int i = 0; i < 5; ++i) k[i] = eff[s.c[i]];
        slot.configure (slotType (s, eff), k, eff[s.mix], param (s.level).toPlain (eff[s.level]), bpm);
    }
    bool formatSlot (int index, float plain, std::string& out)
    {
        for (const auto& s : slots)
            for (int i = 0; i < 5; ++i)
                if (s.c[i] == index)
                {
                    float eff[1024];
                    const int n = std::min (numParams(), 1024);
                    for (int k = 0; k < n; ++k) eff[k] = getNormalised (k);
                    out = describe (slotType (s, eff), i, plain);
                    return true;
                }
        return false;
    }
    // Loads one slot from the preset and adds its live controls to `live` for modulation.
    void loadSlot (const SlotParams& s, const opx::Preset& pr, std::map<std::string, int>& live)
    {
        const opx::Group g = pr.group (s.group);
        int choice = 0;
        if (! g.bypassed && pr.groups.count (s.group) && g.active >= 0 && g.active < (int) s.flavour->types.size()) choice = g.active + 1;
        setN (s.type, param (s.type).toNormalised ((float) choice));
        if (choice == 0) return;
        const int t = s.flavour->types[(size_t) choice - 1];
        const TypeSpec& sp = spec (t);
        const std::string base = std::string ("MKU") + sp.node + "_" + s.instance + "_";
        for (int i = 0; i < 5; ++i)
        {
            if (! sp.c[i].key) { setN (s.c[i], 0.5f); continue; }
            const std::string key = base + sp.c[i].key;
            setN (s.c[i], pr.u (key, 0.5f));
            live[key] = s.c[i];
        }
        setN (s.mix, pr.u (base + sp.mixKey, 1.0f)); live[base + sp.mixKey] = s.mix;
        set (s.level, std::clamp (pr.m (base + "OutputGain", 0.0f), -60.0f, 6.0f)); notifyHostParameterChanged (s.level);
        live[base + "OutputGain"] = s.level;
    }

    // ------------------------------------------------------------ envelopes / macros / output
    int pEnvRate[2] {}, pEnvSync[2] {}, pEnvHuman[2] {}, pMacro[2] {};
    int pPreset = -1, pFolder = -1;

    void addPresetParams()
    {
        pPreset = addParam (mpc::intParam ("preset", "Preset", 1, kMaxFiles, 1));
        pFolder = addLabel ("folder", "Folder");
    }
    void addModParams()
    {
        for (int e = 0; e < 2; ++e)
        {
            const std::string n = std::to_string (e + 1), node = "MKUClickableEnvelope_Envelope" + n;
            pEnvRate[e] = addKnob ("env" + n + "_rate", "Env " + n + " Rate", 0.44f, node + "_Rate");
            pEnvSync[e] = addParam (mpc::boolParam (keep ("env" + n + "_sync"), keep ("Env " + n + " Sync"), true));
            pEnvHuman[e] = addPct ("env" + n + "_human", "Env " + n + " Human", 0.0f, node + "_Humanize");
        }
        for (int m = 0; m < 2; ++m)
        {
            const std::string n = std::to_string (m + 1);
            pMacro[m] = addPct ("macro" + n, "Macro " + n, 0.0f, "MKUMacroNode_Macro" + n + "_Macro");
        }
    }
    // ------------------------------------------------------------ PERFORM page: XY strip + visualizers
    // "XY Strip" is one automatable knob that steers the XY pad (Macro 1 = X, Macro 2 = Y) along a
    // path, so a single control (the MPC Live III touch strip, a Q-Link, MIDI) can move the dot.
    int pStrip = -1, pStripPath = -1, pVisSpec = -1, pVisIn = -1, pVisOut = -1, pVisEnv[2] { -1, -1 };
    static constexpr int kSpecSteps = 12, kMeterSteps = 16, kEnvSteps = 16;
    float lastStrip = -1.0f;
    vis::Spectrum specVis;
    vis::Meter mIn[2], mOut[2];
    vis::Clock visClock;
    int lastVis[64];

    int addVis (const std::string& id, const std::string& name, int steps)
    {
        std::vector<std::string> v;
        for (int i = 0; i < steps; ++i) v.push_back (std::to_string (i));
        mpc::Param p = mpc::choiceParam (keep (id), keep (name), v, 0);
        p.automatable = false;
        return addParam (p);
    }
    void addPerformParams()
    {
        pStrip = addParam (mpc::floatParam ("xy_strip", "XY Strip", 0.0f, 1.0f, 0.0f, "", 3));
        pStripPath = addParam (mpc::choiceParam ("strip_path", "Strip Path", { "Diagonal", "Macro 1", "Macro 2", "Orbit", "Zig-Zag" }, 0));
        pVisSpec = addVis ("vis_spec_1", "Vis Spec 1", kSpecSteps);
        for (int b = 1; b < vis::Spectrum::kBands; ++b) addVis ("vis_spec_" + std::to_string (b + 1), "Vis Spec " + std::to_string (b + 1), kSpecSteps);
        pVisIn = addVis ("vis_in", "Vis In", kMeterSteps);
        pVisOut = addVis ("vis_out", "Vis Out", kMeterSteps);
        for (int e = 0; e < 2; ++e) pVisEnv[e] = addVis ("vis_env" + std::to_string (e + 1), "Vis Env " + std::to_string (e + 1), kEnvSteps);
        for (int& v : lastVis) v = -1;
        lastStrip = 0.0f;
    }
    void preparePerform (double sr)
    {
        specVis.prepare (sr);
        for (auto& m : mIn) m.prepare (sr);
        for (auto& m : mOut) m.prepare (sr);
        visClock.prepare (sr);
    }
    // XY strip: applied from the audio thread when the knob moves (never while a state is loading)
    void applyStrip()
    {
        const float s = get (pStrip);
        if (s == lastStrip) return;
        lastStrip = s;
        float x = getNormalised (pMacro[0]), y = getNormalised (pMacro[1]);
        const double a = 2.0 * kPi * s;
        switch (getInt (pStripPath))
        {
            case 0: x = y = s; break;
            case 1: x = s; break;
            case 2: y = s; break;
            case 3: x = (float) (0.5 + 0.45 * std::sin (a)); y = (float) (0.5 - 0.45 * std::cos (a)); break;
            default: { x = s; const float t = std::fmod (s * 4.0f, 2.0f); y = t < 1.0f ? t : 2.0f - t; break; }
        }
        setN (pMacro[0], std::clamp (x, 0.0f, 1.0f));
        setN (pMacro[1], std::clamp (y, 0.0f, 1.0f));
    }
    void stripStateLoaded() { lastStrip = get (pStrip); visClock.holdFor (44100.0, 3.0); }
    void show (int index, int value, int slot)
    {
        if (slot < 0 || slot >= 64) return;
        if (lastVis[slot] != value) { lastVis[slot] = value; set (index, (float) value); }
    }
    // common visuals; slots 0..17 are used here, plugins use 18..63
    void showCommon()
    {
        for (int b = 0; b < vis::Spectrum::kBands; ++b) show (pVisSpec + b, specVis.band (b, kSpecSteps), b);
        show (pVisIn, vis::level (std::max (mIn[0].env, mIn[1].env), -48.0f, kMeterSteps), 12);
        show (pVisOut, vis::level (std::max (mOut[0].env, mOut[1].env), -48.0f, kMeterSteps), 13);
        for (int e = 0; e < 2; ++e) show (pVisEnv[e], vis::step (envOut[e], kEnvSteps), 14 + e);
        specVis.flush();
        for (auto& m : mIn) m.flush();
        for (auto& m : mOut) m.flush();
    }

    std::string envRateText (int e, float knob) const
    {
        if (getBool (pEnvSync[e])) return kDiv26[divIndex (knob, 26)].name;
        char b[24]; std::snprintf (b, sizeof b, "%.2f Hz", envFreeHz (knob)); return b;
    }
    static float envFreeHz (float knob) { return 0.05f * std::pow (400.0f, std::clamp (knob, 0.0f, 1.0f)); }

    // ------------------------------------------------------------ library
    std::vector<std::string> files;
    std::string productTag, presetNode;       // e.g. "Fragment" / node that must exist
    int loadedFile = -1;
    bool applying = false;
    std::mutex mutex;
    ModState uiMod;
    SeqBox<ModState> modBox;
    std::atomic<int> labelTick { 0 };
    std::atomic<int> folderKey { 0 };       // fingerprint of the Folder label text (set off the audio thread)
    void updateFolderKey (bool setLabel = true)           // never called on the audio thread
    {
        const int key = (int) (hashText (folderText()) % 1000u);
        folderKey.store (key, std::memory_order_relaxed);
        if (setLabel && pFolder >= 0) set (pFolder, (float) key);
    }

    // "<drive>/VST2 Plugins/<plugin>" -> "<drive>"
    std::string driveRoot() const
    {
        const std::string vst = parentDir (mpc::pluginFolder());
        const size_t slash = vst.find_last_of ('/');
        if (slash != std::string::npos && vst.substr (slash + 1) == "VST2 Plugins") return parentDir (vst);
        return std::string();
    }
    void scanLibrary (const std::vector<std::string>& driveFolders)
    {
        findXml (mpc::contentPath ("Presets"), files);
        const std::string drive = driveRoot();
        if (! drive.empty()) for (const auto& f : driveFolders) findXml (drive + "/" + f, files);
        mpc::log ("%s: %d preset files", info().name, (int) files.size());
    }
    static int wrap (int i, int n) { return n <= 0 ? 0 : ((i % n) + n) % n; }
    static std::string relName (const std::string& path) { return baseName (parentDir (path)) + "/" + baseName (path); }

    std::string presetText (int v) const
    {
        if (files.empty()) return "No presets";
        std::string n = baseName (files[(size_t) wrap (v - 1, (int) files.size())]);
        if (n.size() > 4) n.resize (n.size() - 4);
        return std::to_string (wrap (v - 1, (int) files.size()) + 1) + " " + n;
    }
    std::string folderText() const
    {
        if (files.empty()) return "Copy presets to the drive";
        return baseName (parentDir (files[(size_t) wrap (getInt (pPreset) - 1, (int) files.size())]));
    }

    void setN (int i, float norm) { setNormalised (i, std::clamp (norm, 0.0f, 1.0f)); notifyHostParameterChanged (i); }
    void setB (int i, bool on) { set (i, on ? 1.0f : 0.0f); notifyHostParameterChanged (i); }

    // Subclass: load engine parameters (beyond uMap) and add live names for modulation.
    virtual void applyEngine (const opx::Preset& pr, std::map<std::string, int>& live) = 0;

public:
    bool loadPresetFile (const std::string& path)
    {
        opx::Preset pr;
        if (! opx::load (path, pr)) { mpc::log ("%s: could not read %s", info().name, path.c_str()); return false; }
        auto it = pr.params.lower_bound (presetNode);
        if (! presetNode.empty() && (it == pr.params.end() || it->first.compare (0, presetNode.size(), presetNode) != 0))
        {
            mpc::log ("%s: %s is a preset for another plugin", info().name, path.c_str());
            return false;
        }
        applyPreset (pr);
        return true;
    }

protected:
    void applyPreset (const opx::Preset& pr)
    {
        applying = true;
        std::map<std::string, int> live = uMap;
        for (const auto& [key, idx] : uMap)
            if (pr.has (key)) setN (idx, pr.u (key));
        for (int e = 0; e < 2; ++e)
        {
            const std::string node = "MKUClickableEnvelope_Envelope" + std::to_string (e + 1);
            const bool sync = pr.attr (node, "RateCurrentMapping", 1.0f) > 0.5f;
            setB (pEnvSync[e], sync);
            if (! sync)
            {
                const float hz = std::max (0.05f, pr.m (node + "_Rate", 1.0f));
                setN (pEnvRate[e], std::log (hz / 0.05f) / std::log (400.0f));
            }
        }
        for (const auto& s : slots) loadSlot (s, pr, live);
        applyEngine (pr, live);

        ModState ms;
        for (int e = 0; e < 2; ++e)
            if (! opx::envelopeShape (pr, "MKUClickableEnvelope_Envelope" + std::to_string (e + 1), ms.env[e])) ms.env[e] = opx::defaultShape();
        for (const auto& r : opx::routes (pr))
        {
            auto it = live.find (r.param);
            if (it == live.end() || ms.count >= kMaxRoutes) continue;
            ms.r[ms.count++] = { (int16_t) it->second, (int8_t) r.source, (int8_t) (r.bipolar ? 1 : 0), r.amount };
        }
        applying = false;
        publish (ms);
        requestDisplayUpdate();
    }

    void publish (const ModState& ms)
    {
        std::lock_guard<std::mutex> lock (mutex);
        uiMod = ms;
        modBox.write (ms);
        labelTick.fetch_add (1, std::memory_order_relaxed);
    }

    void presetKnobChanged (float plain)
    {
        if (applying || files.empty()) return;
        const int f = wrap ((int) std::lround (plain) - 1, (int) files.size());
        if (f == loadedFile) return;
        loadedFile = f;
        loadPresetFile (files[(size_t) f]);
        updateFolderKey();
    }

    // ------------------------------------------------------------ audio-thread modulation
    ModState mod;
    Envelope env[2];
    float eff[1024] {};
    float envOut[2] {};
    int lastFolderKey = -1;
    bool effReady = false;

    // Fills eff[] with each parameter's position plus its modulation, and runs the envelopes.
    void modulate (int n, double sr, const mpc::Transport& t)
    {
        ModState fresh;
        if (modBox.read (fresh))
        {
            mod.count = fresh.count;
            std::memcpy (mod.r, fresh.r, sizeof (mod.r));
            env[0].shape = fresh.env[0]; env[1].shape = fresh.env[1];
        }
        const int np = std::min (numParams(), 1024);
        const double bpm = (t.valid && t.tempoValid) ? std::clamp (t.bpm, 20.0, 400.0) : 120.0;
        const bool playing = t.valid && t.playing && t.ppqValid;
        float src[4];
        for (int e = 0; e < 2; ++e)
        {
            const float rateKnob = effReady ? eff[pEnvRate[e]] : getNormalised (pEnvRate[e]);      // last block's modulated rate
            const bool sync = getBool (pEnvSync[e]);
            const double beats = kDiv26[divIndex (rateKnob, 26)].beats;
            const double cycle = sync ? beats * 60.0 / bpm : 1.0 / envFreeHz (rateKnob);
            src[e] = envOut[e] = env[e].advance (n, sr, cycle, getNormalised (pEnvHuman[e]), sync, t.ppqPos, playing, beats);
        }
        src[2] = getNormalised (pMacro[0]);
        src[3] = getNormalised (pMacro[1]);
        for (int i = 0; i < np; ++i) eff[i] = getNormalised (i);
        for (int k = 0; k < mod.count; ++k)
        {
            const auto& r = mod.r[k];
            if (r.param < 0 || r.param >= np) continue;
            float v = src[r.src & 3];
            if (r.bipolar) v = 2.0f * v - 1.0f;
            eff[r.param] += r.amount * v;
        }
        for (int i = 0; i < np; ++i) eff[i] = std::clamp (eff[i], 0.0f, 1.0f);
        effReady = true;
        // the Folder label's value is a fingerprint of the text it shows
        const int key = folderKey.load (std::memory_order_relaxed);
        if (key != lastFolderKey) { lastFolderKey = key; set (pFolder, (float) key); }
    }
    float effPlain (int i) const { return param (i).toPlain (eff[i]); }

    // ------------------------------------------------------------ state
    void saveCommon (std::vector<uint8_t>& out, const char magic[4])
    {
        std::lock_guard<std::mutex> lock (mutex);
        const std::string name = (loadedFile >= 0 && loadedFile < (int) files.size()) ? relName (files[(size_t) loadedFile]) : std::string();
        out.clear();
        out.insert (out.end(), magic, magic + 4);
        const uint32_t len = (uint32_t) name.size(), msize = (uint32_t) sizeof (ModState);
        out.insert (out.end(), (const uint8_t*) &len, (const uint8_t*) &len + 4);
        out.insert (out.end(), name.begin(), name.end());
        out.insert (out.end(), (const uint8_t*) &msize, (const uint8_t*) &msize + 4);
        out.insert (out.end(), (const uint8_t*) &uiMod, (const uint8_t*) &uiMod + sizeof (ModState));
    }
    void loadCommon (const uint8_t* data, size_t size, const char magic[4])
    {
        if (size < 12 || std::memcmp (data, magic, 4) != 0) return;
        uint32_t len = 0, msize = 0;
        std::memcpy (&len, data + 4, 4);
        if (8 + (size_t) len + 4 > size) return;
        const std::string name (reinterpret_cast<const char*> (data + 8), len);
        std::memcpy (&msize, data + 8 + len, 4);
        const size_t at = 12 + (size_t) len;
        // point the Preset knob at the saved file (it may have moved) without re-applying it
        if (! name.empty())
            for (size_t i = 0; i < files.size(); ++i)
                if (relName (files[i]) == name)
                {
                    loadedFile = (int) i;
                    if (wrap (getInt (pPreset) - 1, (int) files.size()) != (int) i) { applying = true; set (pPreset, (float) (i + 1)); applying = false; }
                    updateFolderKey (false);         // the label's value came with the state
                    break;
                }
        if (msize == sizeof (ModState) && at + msize <= size)
        {
            ModState ms;
            std::memcpy (static_cast<void*> (&ms), data + at, msize);
            ms.count = std::clamp (ms.count, 0, kMaxRoutes);
            for (int k = 0; k < ms.count; ++k)
            {
                auto& r = ms.r[k];
                if (r.param < 0 || r.param >= numParams() || ! std::isfinite (r.amount)) r.amount = 0;
                r.src = (int8_t) std::clamp ((int) r.src, 0, 3);
                r.amount = std::clamp (r.amount, -1.0f, 1.0f);
            }
            for (auto& e : ms.env) for (auto& v : e.v) v = std::isfinite (v) ? std::clamp (v, 0.0f, 1.0f) : 0.0f;
            publish (ms);
        }
    }

    bool formatCommon (int index, float plain, std::string& out)
    {
        if (index == pPreset) { out = presetText ((int) std::lround (plain)); return true; }
        if (index == pFolder) { out = folderText(); return true; }
        for (int e = 0; e < 2; ++e) if (index == pEnvRate[e]) { out = envRateText (e, plain); return true; }
        return formatSlot (index, plain, out);
    }
};

} // namespace ox

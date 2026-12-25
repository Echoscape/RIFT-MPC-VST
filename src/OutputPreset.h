// OutputPreset.h - reader for the XML preset format used by Output's Portal and Thermal
// (the same "MKU" node framework in both). Written by ECHOSCAPE from the structure of the
// preset files themselves; no Output code or data is used.
//
//   <Fragment> or <Thermal>                 root (Portal presets use <Fragment>)
//     <App_State>
//       <Parameters>  <MKU<Node>_<Instance>_<Param> unmapped_value="0..1" mapped_value="real"/>
//       <Node_Properties> <MKU<Node>_<Instance> Bypassed=".." <Param>ModAmount<N>=".." PointX1=".."/>
//       <Connections> <Connection SourceNode=".." SourceChannel=".." DestinationNode=".." DestinationChannel=".."/>
//       <Processor_Group_States> <Slot1 Bypassed="0" ActiveSlot="3"/>
//
// unmapped_value is the host-normalised 0..1 knob position; mapped_value the value in real
// units. Every knob in the ECHOSCAPE plugins uses the same 0..1 curve as the preset, so
// unmapped values load 1:1 and modulation depths (stored in 0..1 units) mean the same thing.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace opx {

struct Value { float u = 0.0f, m = 0.0f; };
struct Connection { std::string srcNode, srcChannel, dstNode, dstChannel; };
struct Group { bool bypassed = false; int active = 0; };
using Attrs = std::map<std::string, std::string>;

struct Preset
{
    std::string product;                        // root element name
    std::string name;                           // file name without extension
    std::map<std::string, Value> params;
    std::map<std::string, Attrs> nodes;
    std::map<std::string, Group> groups;
    std::vector<Connection> connections;

    bool has (const std::string& k) const { return params.count (k) != 0; }
    float u (const std::string& k, float def = 0.0f) const { auto it = params.find (k); return it == params.end() ? def : it->second.u; }
    float m (const std::string& k, float def = 0.0f) const { auto it = params.find (k); return it == params.end() ? def : it->second.m; }
    bool hasNode (const std::string& node) const { return nodes.count (node) != 0; }
    float attr (const std::string& node, const std::string& key, float def = 0.0f) const
    {
        auto n = nodes.find (node);
        if (n == nodes.end()) return def;
        auto a = n->second.find (key);
        return a == n->second.end() ? def : (float) std::atof (a->second.c_str());
    }
    bool bypassed (const std::string& node) const { return attr (node, "Bypassed", 0.0f) > 0.5f; }
    Group group (const std::string& g) const { auto it = groups.find (g); return it == groups.end() ? Group {} : it->second; }
};

namespace detail {

inline bool nameChar (char c) { return std::isalnum ((unsigned char) c) || c == '_' || c == '-' || c == '.' || c == ':'; }

// Parses attributes from p (just after the tag name) up to '>'. Returns the position after '>'.
inline size_t attributes (const std::string& s, size_t p, Attrs& out, bool& selfClose)
{
    selfClose = false;
    const size_t n = s.size();
    while (p < n)
    {
        while (p < n && std::isspace ((unsigned char) s[p])) ++p;
        if (p >= n) break;
        if (s[p] == '>') return p + 1;
        if (s[p] == '/' && p + 1 < n && s[p + 1] == '>') { selfClose = true; return p + 2; }
        const size_t k0 = p;
        while (p < n && nameChar (s[p])) ++p;
        if (p == k0) { ++p; continue; }                      // stray character
        const std::string key = s.substr (k0, p - k0);
        while (p < n && std::isspace ((unsigned char) s[p])) ++p;
        if (p < n && s[p] == '=')
        {
            ++p;
            while (p < n && std::isspace ((unsigned char) s[p])) ++p;
            if (p < n && (s[p] == '"' || s[p] == '\''))
            {
                const char q = s[p++];
                const size_t v0 = p;
                while (p < n && s[p] != q) ++p;
                out[key] = s.substr (v0, p - v0);
                if (p < n) ++p;
            }
        }
    }
    return n;
}

} // namespace detail

// Parses preset text. Returns false if it is not an MKU preset.
inline bool parse (const std::string& s, Preset& out)
{
    enum Section { kNone, kParams, kNodes, kConns, kGroups } section = kNone;
    size_t p = 0;
    const size_t n = s.size();
    while ((p = s.find ('<', p)) != std::string::npos)
    {
        ++p;
        if (p >= n) break;
        if (s[p] == '?' || s[p] == '!')                      // declaration / comment
        {
            if (s.compare (p, 3, "!--") == 0) { const size_t e = s.find ("-->", p); p = e == std::string::npos ? n : e + 3; }
            else { const size_t e = s.find ('>', p); p = e == std::string::npos ? n : e + 1; }
            continue;
        }
        const bool closing = s[p] == '/';
        if (closing) ++p;
        const size_t t0 = p;
        while (p < n && detail::nameChar (s[p])) ++p;
        const std::string tag = s.substr (t0, p - t0);
        if (closing)
        {
            if (tag == "Parameters" || tag == "Node_Properties" || tag == "Connections" || tag == "Processor_Group_States") section = kNone;
            const size_t e = s.find ('>', p); p = e == std::string::npos ? n : e + 1;
            continue;
        }
        Attrs a;
        bool selfClose = false;
        p = detail::attributes (s, p, a, selfClose);
        if (out.product.empty()) { out.product = tag; continue; }
        if (tag == "Parameters") { section = selfClose ? kNone : kParams; continue; }
        if (tag == "Node_Properties") { section = selfClose ? kNone : kNodes; continue; }
        if (tag == "Connections") { section = selfClose ? kNone : kConns; continue; }
        if (tag == "Processor_Group_States") { section = selfClose ? kNone : kGroups; continue; }
        switch (section)
        {
            case kParams:
                if (a.count ("unmapped_value"))
                {
                    Value v;
                    v.u = (float) std::atof (a["unmapped_value"].c_str());
                    v.m = a.count ("mapped_value") ? (float) std::atof (a["mapped_value"].c_str()) : v.u;
                    if (std::isfinite (v.u) && std::isfinite (v.m)) out.params[tag] = v;
                }
                break;
            case kNodes: out.nodes[tag] = std::move (a); break;
            case kConns:
                if (tag == "Connection")
                    out.connections.push_back ({ a["SourceNode"], a["SourceChannel"], a["DestinationNode"], a["DestinationChannel"] });
                break;
            case kGroups:
            {
                Group g;
                g.bypassed = std::atoi (a["Bypassed"].c_str()) != 0;
                g.active = std::atoi (a["ActiveSlot"].c_str());
                out.groups[tag] = g;
                break;
            }
            default: break;
        }
    }
    return ! out.product.empty() && ! out.params.empty();
}

inline bool readFile (const std::string& path, std::string& text, size_t maxBytes = 4u << 20)
{
    FILE* f = std::fopen (path.c_str(), "rb");
    if (! f) return false;
    std::fseek (f, 0, SEEK_END);
    const long len = std::ftell (f);
    std::fseek (f, 0, SEEK_SET);
    if (len <= 0 || (size_t) len > maxBytes) { std::fclose (f); return false; }
    text.resize ((size_t) len);
    const size_t got = std::fread (&text[0], 1, (size_t) len, f);
    std::fclose (f);
    text.resize (got);
    return got > 0;
}

inline bool load (const std::string& path, Preset& out)
{
    std::string text;
    if (! readFile (path, text)) return false;
    out = Preset {};
    if (! parse (text, out)) return false;
    size_t a = path.find_last_of ('/');
    std::string base = a == std::string::npos ? path : path.substr (a + 1);
    const size_t dot = base.find_last_of ('.');
    out.name = dot == std::string::npos ? base : base.substr (0, dot);
    return true;
}

// ---------------------------------------------------------------- envelope shapes
// MKUClickableEnvelope nodes store a looping shape as points (PointXk, PointYk) joined by
// quadratic curves whose control point is (ControlPointXk, ControlPointYk), in screen
// coordinates (y = 0 is the top, i.e. full modulation). Sampled to a table of 0..1 values.

constexpr int kShapeSize = 128;

struct Shape { float v[kShapeSize]; };

inline Shape defaultShape()                                  // a plain rise-and-fall
{
    Shape s;
    for (int i = 0; i < kShapeSize; ++i) s.v[i] = 0.5f - 0.5f * std::cos (6.283185307f * i / kShapeSize);
    return s;
}

inline bool envelopeShape (const Preset& pr, const std::string& node, Shape& out)
{
    auto it = pr.nodes.find (node);
    if (it == pr.nodes.end()) return false;
    auto num = [&] (const std::string& k, float& v) { auto a = it->second.find (k); if (a == it->second.end()) return false; v = (float) std::atof (a->second.c_str()); return true; };
    struct Pt { float x, y, cx, cy; };
    std::vector<Pt> pts;
    for (int k = 0; k < 64; ++k)
    {
        Pt p { 0, 0, 0, 0 };
        const std::string s = std::to_string (k);
        const bool hx = num ("PointX" + s, p.x), hy = num ("PointY" + s, p.y);
        if (! hx && ! hy && k > 0) break;
        if (! hx) p.x = 0.0f;
        p.cx = p.x; p.cy = p.y;
        num ("ControlPointX" + s, p.cx); num ("ControlPointY" + s, p.cy);
        pts.push_back (p);
    }
    if (pts.size() < 2) return false;
    for (int i = 0; i < kShapeSize; ++i)
    {
        const float x = (i + 0.5f) / kShapeSize;
        float y = pts.back().y;
        for (size_t k = 1; k < pts.size(); ++k)
        {
            const Pt& a = pts[k - 1];
            const Pt& b = pts[k];
            if (x > b.x && k + 1 < pts.size()) continue;
            if (b.x <= a.x) { y = b.y; break; }
            const float cx = std::clamp (b.cx, a.x, b.x);       // keep the curve a function of x
            float lo = 0, hi = 1, t = 0.5f;
            for (int it2 = 0; it2 < 24; ++it2)                   // solve Bx(t) = x
            {
                t = 0.5f * (lo + hi);
                const float bx = (1 - t) * (1 - t) * a.x + 2 * (1 - t) * t * cx + t * t * b.x;
                (bx < x ? lo : hi) = t;
            }
            y = (1 - t) * (1 - t) * a.y + 2 * (1 - t) * t * b.cy + t * t * b.y;
            break;
        }
        out.v[i] = std::clamp (1.0f - y, 0.0f, 1.0f);           // stored in screen coordinates (y down)
    }
    return true;
}

// ---------------------------------------------------------------- modulation routes
// Node attributes "<Param>ModAmount<N>" give a depth (-1..1, in 0..1 knob units) from the
// modulator connected to "<Param>ModIn<N>"; "<Param>ModBiPolar<N>" makes it swing both ways.

enum Source { kEnv1 = 0, kEnv2, kMacro1, kMacro2, kNumSources };

struct Route { std::string param; int source = 0; float amount = 0; bool bipolar = false; };

inline int sourceFromNode (const std::string& node)
{
    if (node.find ("Envelope1") != std::string::npos) return kEnv1;
    if (node.find ("Envelope2") != std::string::npos) return kEnv2;
    if (node.find ("Macro1") != std::string::npos) return kMacro1;
    if (node.find ("Macro2") != std::string::npos) return kMacro2;
    return -1;
}

inline std::vector<Route> routes (const Preset& pr)
{
    // which modulator feeds "<node>/<Param>ModIn<N>"
    std::map<std::string, int> wired;
    for (const auto& c : pr.connections)
        if (c.dstChannel.find ("ModIn") != std::string::npos)
        {
            const int s = sourceFromNode (c.srcNode);
            if (s >= 0) wired[c.dstNode + "/" + c.dstChannel] = s;
        }
    std::vector<Route> out;
    for (const auto& [node, attrs] : pr.nodes)
        for (const auto& [key, val] : attrs)
        {
            const size_t at = key.find ("ModAmount");
            if (at == std::string::npos || at == 0 || at + 10 != key.size() || ! std::isdigit ((unsigned char) key.back())) continue;
            const float amount = (float) std::atof (val.c_str());
            if (! std::isfinite (amount) || std::fabs (amount) < 1e-4f) continue;
            const std::string param = key.substr (0, at);
            const int slot = key.back() - '0';
            auto w = wired.find (node + "/" + param + "ModIn" + std::string (1, key.back()));
            Route r;
            r.param = node + "_" + param;
            r.source = w != wired.end() ? w->second : slot;          // unwired: the framework's fixed order
            if (r.source < 0 || r.source >= kNumSources) continue;
            r.amount = std::clamp (amount, -1.0f, 1.0f);
            auto b = attrs.find (param + "ModBiPolar" + std::string (1, key.back()));
            r.bipolar = b != attrs.end() && std::atoi (b->second.c_str()) != 0;
            out.push_back (r);
        }
    return out;
}

} // namespace opx

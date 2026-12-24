#include "DawProject.h"
#include "JsonText.h"

#include "AudioTools.h"
#include "Edit.h"
#include "Xml.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <set>
#include <sstream>

namespace kal::dawproject
{
namespace
{
// The shortest text that reads back as the same number, never with an exponent (0225: six
// decimals had half the notes' strengths arrive one lower in Cubase, which rounds down).
std::string num (double v)
{
    if (! std::isfinite (v) || std::abs (v) < 1.0e-12) return "0";
    char buf[64];
    std::string s;
    auto written = [&] (int decimals)
    {
        std::snprintf (buf, sizeof buf, "%.*f", decimals, v);
        s = buf;
        if (s.find ('.') != std::string::npos)
        {
            while (s.back() == '0') s.pop_back();
            if (s.back() == '.') s.pop_back();
        }
        return std::strtod (s.c_str(), nullptr) == v;
    };
    if (written (6)) return s;
    const int before = (int) std::floor (std::log10 (std::abs (v))) + 1;
    for (int digits = 15; digits <= 17; ++digits)
        if (written (std::clamp (digits - before, 0, 30))) break;
    return s;
}

// A MIDI value as a fraction of 127, whole again however it's rounded.
std::string of127 (int value)
{
    double v = value / 127.0;
    while (value > 0 && (int) (v * 127.0) < value) v = std::nextafter (v, 2.0);
    return num (v);
}

std::string colourText (std::uint32_t argb)
{
    char buf[16];
    std::snprintf (buf, sizeof buf, "#%02x%02x%02x", (argb >> 16) & 0xff, (argb >> 8) & 0xff, argb & 0xff);
    return buf;
}

std::uint32_t colourFrom (const std::string& s)
{
    if (s.size() < 7 || s[0] != '#') return 0;
    return 0xff000000u | (std::uint32_t) std::strtoul (s.substr (1, 6).c_str(), nullptr, 16);
}

double linearFromDb (double db) { return db <= -150 ? 0.0 : std::pow (10.0, db / 20.0); }
double dbFromLinear (double v) { return v <= 0.0000001 ? -150.0 : 20.0 * std::log10 (v); }

std::string fileName (const std::string& path)
{
    const auto slash = path.find_last_of ("/\\");
    return slash == std::string::npos ? path : path.substr (slash + 1);
}

std::string formatName (const std::string& f) { return f == "AudioUnit" ? "Audio Unit" : f; }
const char* roleName (DeviceRole r) { return r == DeviceRole::MidiFx ? "noteFX" : r == DeviceRole::Instrument ? "instrument" : "audioFX"; }

// Straight, a line from one level to another is a line in dB in Kalibre, and in gain in the file:
// with a point every half dB the two are within a hundredth of a dB (0225).
constexpr double dbPerPoint = 0.5, laneDb = 66.0, laneLowestDb = -60.0;

struct Writer
{
    const Project& p;
    const Options& options;
    // For Kalibre itself: in beats, loops and delays as they are. For Cubase: in seconds, once
    // the tempo changes, as it counts beats as if it never did. For the rest: in beats (0227).
    bool own = false, seconds = false;
    double delay = 0;                                         // in seconds: the clip's being written, its track's
    bool differs = false;                                     // the two aren't the same song to Kalibre
    std::vector<Tick> turns;                                  // where a line straight in beats isn't in seconds
    xml::Writer w { prolog };
    int next = 0, nextLane = 0;
    std::map<Id, std::string> channelOf, trackOf;
    // Each automatable parameter's id, for automation's targets (0084).
    std::map<Id, std::string> volumeOf, panOf, muteOf;
    std::map<std::pair<Id, Id>, std::string> sendOf;          // (track, return) -> the send's volume
    std::map<std::pair<Id, int>, std::string> paramOf;        // (device, parameter) -> its id
    nlohmann::json curves = nlohmann::json::object();         // Points id -> the lane's own points
    nlohmann::json params = nlohmann::json::object();         // a parameter's id -> Kalibre's number for it
    nlohmann::json trackNotes = nlohmann::json::object();     // Track id -> what only Kalibre has
    std::map<Id, PluginForOthers> plugins;
    std::map<std::string, std::string> pathOf;                // an audio file, and how it's changed -> its path in the zip
    std::vector<std::pair<std::string, std::vector<std::string>>> left;   // what can't go, and where
    Written out;

    bool inMaster = false, grouped = false;                   // writing the master; it's a group in this copy
    int nextOfMaster = 0;

    static constexpr const char* prolog = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";

    Writer (const Project& pr, const Options& o) : p (pr), options (o) {}

    // The master's are counted apart: it comes first in one copy, last in the other (0225).
    std::string id() { return inMaster ? "master" + std::to_string (nextOfMaster++) : "id" + std::to_string (next++); }

    //==========================================================================
    // Times.
    const char* unit() const { return seconds ? "seconds" : "beats"; }
    // In beats, and a second isn't as many of them everywhere.
    bool uneven() const { return ! seconds && p.tempo.tempos().size() > 1; }
    // A place in the song, `late` seconds after it.
    double at (Tick t, double late = 0) const
    {
        if (seconds) return p.tempo.secondsAt (t) + late;
        if (late != 0 && uneven()) return p.tempo.ticksAt (p.tempo.secondsAt (t) + late) / PPQ;
        return (double) t / PPQ + late * p.tempo.tempos().front().bpm / 60.0;
    }
    // From one place to another, in the file's unit: both as late as the clip is, which is as long
    // in seconds all through it, not in beats.
    double between (Tick a, Tick b) const
    {
        if (seconds) return p.tempo.secondsAt (b) - p.tempo.secondsAt (a);
        return delay != 0 && uneven() ? at (b, delay) - at (a, delay) : (double) (b - a) / PPQ;
    }
    // When a place in the file's unit is, in seconds.
    double moment (double place) const
    {
        if (seconds) return place;
        const double t = place * PPQ, whole = std::floor (t);
        const double from = p.tempo.secondsAt ((Tick) whole);
        return from + (t - whole) * (p.tempo.secondsAt ((Tick) whole + 1) - from);
    }
    // How many seconds a length is, from `since` on, and the other way round, from `near` on.
    double secondsOf (double length, double since) const
    {
        return seconds ? length : uneven() ? moment (since + length) - moment (since) : length * 60.0 / p.tempo.tempos().front().bpm;
    }
    double ofSeconds (double s, Tick near) const
    {
        return seconds ? s : uneven() ? at (near, delay + s) - at (near, delay) : s * p.tempo.tempos().front().bpm / 60.0;
    }

    void findTurns()
    {
        turns.clear();
        const auto& ts = p.tempo.tempos();
        for (size_t i = 0; ts.size() > 1 && i < ts.size(); ++i)
        {
            turns.push_back (ts[i].tick);
            if (! ts[i].rampToNext || i + 1 >= ts.size()) continue;
            const Tick span = ts[i + 1].tick - ts[i].tick, step = std::max<Tick> (PPQ / 4, span / 256);
            for (Tick t = step; t < span; t += step) turns.push_back (ts[i].tick + t);
        }
    }
    std::vector<Tick> turnsBetween (Tick a, Tick b) const
    {
        const auto from = std::upper_bound (turns.begin(), turns.end(), a), to = std::lower_bound (turns.begin(), turns.end(), b);
        return from < to ? std::vector<Tick> (from, to) : std::vector<Tick>{};
    }
    bool oneTempo (Tick a, Tick b) const
    {
        if (! turnsBetween (a, b).empty()) return false;
        const auto& ts = p.tempo.tempos();
        for (size_t i = ts.size(); i-- > 0;)
            if (ts[i].tick <= a) return ! ts[i].rampToNext || i + 1 >= ts.size();
        return true;
    }

    //==========================================================================
    // What can't go, said once for each track.
    void cant (const std::string& what, const std::string& where)
    {
        if (own) return;
        auto it = std::find_if (left.begin(), left.end(), [&] (auto& l) { return l.first == what; });
        if (it == left.end()) it = left.insert (left.end(), { what, {} });
        if (std::find (it->second.begin(), it->second.end(), where) == it->second.end()) it->second.push_back (where);
    }
    void sayWhatsLeft()
    {
        // Only what's playing goes: the other version of the song, and of each track, stays in Kalibre's own file (0103).
        if (p.songVersions() > 1) out.leftOut.push_back (p.songVersion == 0 ? "song version 2" : "song version 1");
        for (auto& [what, where] : left)
        {
            std::string s = what + " (";
            for (size_t i = 0; i < where.size() && i < 3; ++i) s += (i ? ", " : "") + where[i];
            if (where.size() > 3) s += " and " + std::to_string (where.size() - 3) + " more";
            out.leftOut.push_back (s + ")");
        }
    }
    void whatStays (const Track& t)
    {
        if (t.versions.size() > 1) cant ("track versions that aren't playing", t.name);
        if (t.phaseInvert) cant ("Polarity", t.name);
        if (t.mono) cant ("Mono", t.name);
        if (! t.modulators.empty()) cant ("modulators", t.name);
        if (std::any_of (t.devices.begin(), t.devices.end(), [] (const Device& d) { return d.sidechainFrom != 0; })) cant ("sidechains", t.name);
        if (t.sourceDevice != 0) cant ("an instrument's separate outputs", t.name);
        if (! t.enabled) cant ("tracks being off", t.name);
        if (! t.holdsClips()) return;
        if (t.isFx() && ! t.clips().empty()) cant ("what FX tracks switch on", t.name);
        for (auto& c : t.clips())
        {
            if (! c.isMidi()) { if (std::abs (c.audio.transpose) > 1.0e-6) cant ("transposed clips' new pitch", t.name); continue; }
            for (auto& e : c.midi.events) if (e.type != EventType::Controller) { cant ("pitch bend, pressure and program changes", t.name); break; }
            for (auto& n : c.midi.notes)
            {
                if (n.muted) cant ("muted notes", t.name);
                if (! n.expression.empty()) cant ("notes' own expression", t.name);
                if (n.delayMs != 0) cant ("notes' own delays", t.name);
                if (n.articulation >= 0) cant ("articulations", t.name);
            }
        }
    }

    //==========================================================================
    // Cubase takes a folder's fader and its lines, but not its plug-ins: spelled out, those are on
    // a group of their own, written as it writes groups, which plays into the folder (0225).
    bool pluginsApart (const Track& t) const { return ! own && options.spelledOut && (t.isFolder() || t.kind == TrackKind::Master) && ! t.devices.empty(); }
    // The channel that what plays into a track plays into.
    std::string into (Id id) const
    {
        const auto* t = id == p.master.id ? &p.master : p.track (id);
        return (t && pluginsApart (*t) ? "plugins-" : "") + channelOf.at (id);
    }
    void devicesOf (const Track& t)
    {
        w.open ("Devices");
        for (auto& d : t.devices) device (d, t);
        w.close();
    }
    std::string groups;   // those groups, for the end of the structure

    void channel (const Track& t, const std::string& role)
    {
        const auto cid = channelOf[t.id];
        xml::Writer::Attributes a { { "audioChannels", "2" }, { "role", role }, { "solo", t.solo ? "true" : "false" }, { "id", cid } };
        if (t.kind != TrackKind::Master)
        {
            Id dest = t.output != 0 ? t.output : t.parent;
            a.push_back ({ "destination", dest != 0 && channelOf.count (dest) ? into (dest) : into (p.master.id) });
        }
        else
        {
            if (grouped) a.push_back ({ "destination", "output" });
            a.push_back ({ "name", "Master" });
            a.push_back ({ "color", colourText (t.colour) });
        }
        w.open ("Channel", a);
        if (pluginsApart (t))
        {
            // Here, so that each has the name it has in Kalibre's own copy.
            xml::Writer apart { "" };
            std::swap (w, apart);
            const auto gid = into (t.id);
            w.open ("Channel", { { "audioChannels", "2" }, { "role", "submix" }, { "id", gid }, { "destination", channelOf[t.id] }, { "name", (t.kind == TrackKind::Master ? "Master" : t.name) + " Plug-ins" }, { "color", colourText (t.colour) } });
            devicesOf (t);
            w.empty ("Volume", { { "max", "2" }, { "min", "0" }, { "unit", "linear" }, { "value", "1" }, { "id", gid + "-volume" }, { "name", "Volume" } });
            w.close();
            std::swap (w, apart);
            groups += apart.str();
            differs = true;
            if (std::any_of (t.automation.begin(), t.automation.end(), [] (const AutomationLane& l) { return l.target.device != 0 && ! l.points.empty(); }))
                cant ("automated knobs on folders and the master, which some programs, Cubase among them, leave out", t.name);
        }
        else if (! t.devices.empty()) devicesOf (t);
        w.empty ("Mute", { { "value", t.mute ? "true" : "false" }, { "id", muteOf[t.id] = id() }, { "name", "Mute" } });
        w.empty ("Pan", { { "max", "1" }, { "min", "0" }, { "unit", "normalized" }, { "value", num ((t.pan + 1.0) / 2.0) }, { "id", panOf[t.id] = id() }, { "name", "Pan" } });
        if (! t.sends.empty())
        {
            w.open ("Sends");
            for (auto& s : t.sends)
            {
                if (! channelOf.count (s.target)) continue;
                w.open ("Send", { { "destination", into (s.target) }, { "type", s.preFader ? "pre" : "post" }, { "id", id() } });
                w.empty ("Enable", { { "value", s.muted ? "false" : "true" }, { "id", id() }, { "name", "On/Off" } });
                w.empty ("Volume", { { "max", "2" }, { "min", "0" }, { "unit", "linear" }, { "value", num (linearFromDb (s.gainDb)) }, { "id", sendOf[{ t.id, s.target }] = id() }, { "name", "Send" } });
                w.close();
            }
            w.close();
        }
        // The schema's order: Devices, Mute, Pan, Sends, Volume.
        w.empty ("Volume", { { "max", "2" }, { "min", "0" }, { "unit", "linear" }, { "value", num (linearFromDb (t.volumeDb)) }, { "id", volumeOf[t.id] = id() }, { "name", "Volume" } });
        w.close();
    }

    // A plug-in parameter an automation lane moves: X and Y of the morph are its first two.
    static std::pair<int, std::string> automatedParam (const AutoTarget& a)
    {
        if (a.kind == AutoTarget::Kind::MorphX) return { 0, "X" };
        if (a.kind == AutoTarget::Kind::MorphY) return { 1, "Y" };
        return { a.param, a.paramName };
    }

    // As other programs know it, asked once.
    const PluginForOthers& forOthers (const Device& d)
    {
        const auto [it, fresh] = plugins.try_emplace (d.id);
        if (fresh && options.plugin && d.plugin.format != "Kalibre") it->second = options.plugin (d);
        return it->second;
    }

    // A name no other song's preset has, unless it's the same: Bitwig unpacks every song's into one
    // folder and never replaces one, so "id14" was the first song's in the next (0227). Made of what's in it.
    static std::string presetName (const std::string& did, const PluginForOthers& known)
    {
        std::string name;
        for (const std::uint64_t start : { 0xcbf29ce484222325ull, 0x9e3779b97f4a7c15ull })
        {
            std::uint64_t h = start;   // FNV-1a, from two beginnings
            for (auto* part : { &did, &known.id, &known.preset })
            {
                for (const char ch : *part) h = (h ^ (std::uint8_t) ch) * 0x100000001b3ull;
                h = (h ^ 0xff) * 0x100000001b3ull;
            }
            char text[20];
            std::snprintf (text, sizeof text, "%016llx", (unsigned long long) h);
            name += text;
        }
        for (const size_t dash : { 20u, 16u, 12u, 8u }) name.insert (dash, "-");
        return name;
    }

    void device (const Device& d, const Track& t)
    {
        const auto& r = d.plugin;
        const auto& known = forOthers (d);
        const std::string element = r.format == "VST3" ? "Vst3Plugin" : r.format == "AudioUnit" ? "AuPlugin"
                                  : r.format == "CLAP" ? "ClapPlugin" : "BuiltinDevice";
        const auto did = id();
        w.open (element, { { "deviceID", known.id.empty() ? r.identifier : known.id }, { "deviceName", r.name }, { "deviceRole", roleName (d.role) },
                           { "deviceVendor", r.format == "Kalibre" ? std::string ("Kalibre") : r.manufacturer },
                           { "loaded", d.active ? "true" : "false" }, { "id", did }, { "name", r.name } });
        // The parameters its automation moves (0084), so the lanes have something to name.
        std::map<int, std::pair<std::string, double>> automated;
        for (auto& l : t.automation)
            if (l.target.device == d.id && (l.target.kind == AutoTarget::Kind::DeviceParam || l.target.kind == AutoTarget::Kind::MorphX || l.target.kind == AutoTarget::Kind::MorphY)
                && ! l.points.empty())
            {
                const auto [index, name] = automatedParam (l.target);
                if (index >= 0) automated[index] = { name, l.points.front().value };
            }
        if (! automated.empty())
        {
            w.open ("Parameters");
            for (auto& [index, info] : automated)
            {
                // By the plug-in's own number for it, Kalibre's kept beside (0225).
                const auto its = known.parameters.find (index);
                const auto pid = paramOf[{ d.id, index }] = id();
                if (its != known.parameters.end()) params[pid] = index;
                else if (options.plugin && r.format != "Kalibre") cant ("automated knobs, their numbers not known until the plug-in's on", r.name);
                xml::Writer::Attributes pa { { "max", "1" }, { "min", "0" }, { "unit", "normalized" }, { "value", num (info.second) },
                                             { "parameterID", its != known.parameters.end() ? its->second : std::to_string (index) }, { "id", pid } };
                if (! info.first.empty()) pa.push_back ({ "name", info.first });
                w.empty ("RealParameter", pa);
            }
            w.close();
        }
        w.empty ("Enabled", { { "value", d.bypassed ? "false" : "true" }, { "id", id() }, { "name", "On/Off" } });
        if (r.format == "Kalibre")
        {
            if (! d.state.empty())
            {
                const auto path = "plugins/" + did + ".kalibre-state";
                w.empty ("State", { { "path", path }, { "external", "false" } });
                if (! own) out.states.push_back ({ path, d.state });
            }
        }
        else
        {
            if (! known.preset.empty())
            {
                const auto path = "plugins/" + presetName (did, known) + "." + known.extension;
                w.empty ("State", { { "path", path }, { "external", "false" } });
                if (! own) out.files.push_back ({ path, known.preset });
            }
            else if (options.plugin && ! known.id.empty() && ! d.state.empty()) cant ("plug-ins' settings", r.name + ", " + formatName (r.format));
            if (options.plugin && known.id.empty()) cant ("some plug-ins, which other programs may not find", r.name + ", " + formatName (r.format));
            if (! own && ! d.state.empty()) out.states.push_back ({ "kalibre/states/" + did + ".bin", d.state });   // only Kalibre reads it back
        }
        w.close();
    }

    // What a track holds, as the file says it: "audio" or "notes". Cubase leaves out one that says
    // both, so only one that has both does (0225).
    std::string contentOf (const Track& t)
    {
        if (t.isFolder()) return "tracks";
        if (t.kind == TrackKind::Return) return "audio";
        bool audio = false, notes = false;
        if (t.holdsClips()) for (auto& c : t.clips()) (c.isMidi() ? notes : audio) = true;
        if (audio && notes) { cant ("tracks with both audio and notes, which some programs, Cubase among them, leave out", t.name); return "audio notes"; }
        if (! audio && ! notes) notes = std::any_of (t.devices.begin(), t.devices.end(), [] (const Device& d) { return d.role == DeviceRole::Instrument; });
        return notes ? "notes" : "audio";
    }

    // Whether the master does anything: its own fader, plug-ins or automation.
    bool masterWorks() const
    {
        const auto& m = p.master;
        return m.volumeDb != 0 || m.pan != 0 || m.mute || ! m.devices.empty()
            || std::any_of (m.automation.begin(), m.automation.end(), [] (const AutomationLane& l) { return ! l.points.empty(); });
    }

    void master (const std::string& role)
    {
        inMaster = true;
        whatStays (p.master);
        channel (p.master, role);
        inMaster = false;
    }

    void track (const Track& t)
    {
        const bool folder = t.isFolder();
        whatStays (t);
        auto& note = trackNotes[trackOf[t.id]];
        if (t.delayMs != 0) note["delay"] = t.delayMs;
        if (t.phaseInvert) note["polarity"] = true;
        if (t.mono) note["mono"] = true;
        if (note.is_null()) trackNotes.erase (trackOf[t.id]);
        w.open ("Track", { { "contentType", contentOf (t) }, { "loaded", "true" }, { "id", trackOf[t.id] }, { "name", t.name }, { "color", colourText (t.colour) } });
        channel (t, folder ? (options.spelledOut ? "master" : "submix") : t.kind == TrackKind::Return ? "effect" : "regular");
        for (auto& child : p.tracks)
            if (child.parent == t.id && child.kind != TrackKind::Cue) track (child);
        w.close();
    }

    //==========================================================================
    // A stretch of a clip: where its content begins, and which of the clip's ends are its own.
    // Spelled out, a warped one goes straight from one moment of its file to another.
    struct Piece { Tick start, end, base; bool loops, first, last; double fileFrom = 0, fileTo = 0; };

    // One, unless it's looped in a way the file can't say: the tempo changing under a loop
    // counted in seconds, or late by some seconds; or audio not warped. Then a clip each time round, as when every loop's
    // spelled out.
    std::vector<Piece> pieces (const Clip& c, bool late)
    {
        const Tick base = c.start - c.offset;
        const bool plain = ! c.isMidi() && c.audio.warp == WarpMode::Off;
        if (c.loopLength <= 0 || own || (! plain && ! options.spelledOut && ((! seconds && ! late) || oneTempo (base, c.end())))) return { { c.start, c.end(), base, c.loopLength > 0, true, true } };
        differs = true;
        std::vector<Piece> list;
        for (Tick b = base + (c.start - base) / c.loopLength * c.loopLength; b < c.end(); b += c.loopLength)
        {
            const Tick from = std::max (c.start, b), to = std::min (c.end(), b + c.loopLength);
            if (to > from) list.push_back ({ from, to, b, false, from == c.start, to == c.end() });
        }
        return list;
    }

    bool wholeFile (const Clip& c) const { return ! own && options.spelledOut && ! c.isMidi() && c.audio.warp != WarpMode::Off; }

    void clip (const Clip& c, const Track& t)
    {
        for (auto& piece : pieces (c, t.delayMs != 0))
            if (wholeFile (c)) for (auto& straight : straights (c, piece)) clip (c, straight, t);
            else clip (c, piece, t);
    }

    void clip (const Clip& c, const Piece& s, const Track& t)
    {
        // Late or early as its track is, its edges where they are between ticks (0054).
        const double late = own ? 0.0 : t.delayMs / 1000.0;
        const double startFine = own || c.isMidi() || ! s.first ? 0.0 : c.audio.startFine, endFine = own || c.isMidi() || ! s.last ? 0.0 : c.audio.endFine;
        if (late != 0 || startFine != 0 || endFine != 0) differs = true;
        delay = late;
        double start = at (s.start, late + startFine), length = between (s.start, s.end) + ofSeconds (endFine, s.end) - ofSeconds (startFine, s.start), cut = 0;
        // One that would begin before the song does begins with it, that much further in.
        if (start < 0) { cut = -start; length -= cut; start = 0; }
        // How long a second of the file takes, and where the file begins in the clip's content.
        double pace = 0, fileStarts = 0;
        if (wholeFile (c))
        {
            differs = true;
            if (s.fileTo <= s.fileFrom) return;
            pace = between (s.start, s.end) / (s.fileTo - s.fileFrom);
            fileStarts = between (s.base, s.start) - s.fileFrom * pace;
            // Nothing to hear before it does.
            if (const double silent = fileStarts - (between (s.base, s.start) + cut + ofSeconds (startFine, s.start)); silent > 0) { start += silent; cut += silent; length -= silent; }
        }
        if (length <= 0) return;

        xml::Writer::Attributes a { { "time", num (start) }, { "duration", num (length) }, { "name", c.name } };
        if (c.colour) a.push_back ({ "color", colourText (c.colour) });
        if (c.muted) a.push_back ({ "enable", "false" });
        const double from = between (s.base, s.start) + cut + ofSeconds (startFine, s.start);   // into its content
        const bool plain = ! c.isMidi() && c.audio.warp == WarpMode::Off;
        const double zero = at (s.base, late);                                                  // its content's beginning
        const double loop = between (s.base, s.base + c.loopLength);
        auto loops = [&] (double begin, double end) { a.push_back ({ "loopStart", num (begin) }); a.push_back ({ "loopEnd", num (end) }); };
        if (c.isMidi())
        {
            if (seconds) a.push_back ({ "contentTimeUnit", "seconds" });
            a.push_back ({ "playStart", num (from) });
            if (s.loops) loops (0, loop);
            w.open ("Clip", a);
            midi (c, s);
            w.close();
            return;
        }

        const double held = fileLength (c);
        const bool whole = wholeFile (c);
        const auto marks = plain ? Marks{} : whole ? Marks { { 0.0, 0.0 }, { held * pace, held } } : warps (c, s);
        const double begins = plain ? c.audio.sourceStart + secondsOf (from, zero) : whole ? std::max (0.0, from - fileStarts) : from;
        // How far into its file it starts: of the clip round it, Bitwig makes beats at the song's first tempo,
        // whatever its unit and wherever it is; of the clip inside, not. Said there once the tempo changes (0227).
        const bool within = ! own && options.program != Program::cubase && uneven() && plain && begins > 0;
        a.push_back ({ "contentTimeUnit", plain && ! within ? "seconds" : unit() });
        a.push_back ({ "playStart", num (within ? 0 : begins) });
        if (s.loops) { if (plain) loops (c.audio.sourceStart, c.audio.sourceStart + secondsOf (loop, zero)); else loops (0, loop); }
        // Bitwig takes these for seconds whatever their unit, and at the song's first tempo (0227).
        a.push_back ({ "fadeTimeUnit", "seconds" });
        a.push_back ({ "fadeInTime", num (s.first ? c.audio.fadeIn : 0) });
        a.push_back ({ "fadeOutTime", num (s.last ? c.audio.fadeOut : 0) });
        w.open ("Clip", a);
        // Starting further in, it's a clip inside a clip: its whole file, from its beginning.
        // Cubase, which writes it so itself, plays nothing of it otherwise (0225). Kalibre's own copy
        // says it plainly: read through another clip, a loop that isn't from its file's beginning was lost.
        const bool inside = ! own && (begins > 0 || whole);
        if (inside)
        {
            const double lasts = plain ? std::max (held, begins + secondsOf (length, start)) : whole ? marks.back().first : std::max (marks.back().first, from + length);
            w.open ("Clips", { { "id", id() } });
            xml::Writer::Attributes in { { "time", "0" }, { "duration", num (within ? length : options.fileSeconds && plain ? held : lasts) }, { "contentTimeUnit", plain ? "seconds" : unit() } };
            if (within) in.push_back ({ "playStart", num (begins) });
            w.open ("Clip", in);
        }
        // Warped (0084): the content is a Warps timeline, each Warp a moment of the clip's content
        // and the moment of the file it plays then. Not: where in the file is in seconds.
        if (! plain) w.open ("Warps", { { "contentTimeUnit", "seconds" }, { "timeUnit", unit() }, { "id", id() } });
        const char* algorithm = c.audio.warp == WarpMode::Repitch ? "repitch" : c.audio.warp == WarpMode::Granular ? "granular"
                              : c.audio.warp == WarpMode::Beats ? "beats" : c.audio.warp == WarpMode::Voice ? "voice" : c.audio.warp == WarpMode::Texture ? "texture" : "stretch";
        w.open ("Audio", { { "channels", std::to_string (c.audio.fileChannels) }, { "duration", num (held) },
                           { "sampleRate", std::to_string (std::llround (c.audio.fileSampleRate)) }, { "algorithm", algorithm }, { "id", id() } });
        w.empty ("File", { { "path", audioPath (c.audio) } });
        w.close();
        if (! plain)
        {
            for (auto& [time, moment] : marks) w.empty ("Warp", { { "time", num (time) }, { "contentTime", num (moment) } });
            w.close();
        }
        if (inside) { w.close(); w.close(); }
        w.close();
    }

    void midi (const Clip& c, const Piece& s)
    {
        const bool once = c.loopLength > 0 && ! s.loops;   // one time round of a loop
        const bool controllers = std::any_of (c.midi.events.begin(), c.midi.events.end(), [] (const MidiEvent& e) { return e.type == EventType::Controller; });
        if (controllers) w.open ("Lanes", { { "id", id() } });
        w.open ("Notes", { { "id", id() } });
        for (auto& n : c.midi.notes)
        {
            if (n.muted || (once && n.start >= c.loopLength)) continue;
            const Tick length = once ? std::min (n.length, c.loopLength - n.start) : n.length;
            w.empty ("Note", { { "time", num (between (s.base, s.base + n.start)) }, { "duration", num (between (s.base + n.start, s.base + n.start + length)) },
                               { "channel", std::to_string (n.channel & 15) }, { "key", std::to_string (n.pitch) }, { "vel", of127 (n.velocity) }, { "rel", of127 (n.velocity) } });
        }
        w.close();
        if (! controllers) return;
        std::map<std::pair<int, int>, std::vector<const MidiEvent*>> lanes;
        for (auto& e : c.midi.events)
            if (e.type == EventType::Controller && ! (once && e.tick >= c.loopLength)) lanes[{ e.channel, e.number }].push_back (&e);
        for (auto& [key, events] : lanes)
        {
            w.open ("Points", { { "unit", "normalized" }, { "id", id() } });
            w.empty ("Target", { { "expression", "channelController" }, { "channel", std::to_string (key.first) }, { "controller", std::to_string (key.second) } });
            for (auto* e : events) w.empty ("RealPoint", { { "time", num (between (s.base, s.base + e->tick)) }, { "value", of127 (e->value) }, { "interpolation", "hold" } });
            w.close();
        }
        w.close();
    }

    // What's really played: the file, or what offline effects made of it.
    static const std::string& played (const AudioData& a) { return a.renderedFile.empty() ? a.file : a.renderedFile; }

    double fileLength (const Clip& c) const
    {
        const double whole = options.fileSeconds ? options.fileSeconds (played (c.audio)) : 0.0;
        return whole > 0 ? whole : c.audio.sourceStart + c.audio.sourceLength;
    }

    // Its path in the zip. Backwards, louder or upside down has no place in a DAWproject, and
    // Cubase takes a clip's gain from it in no form: the audio itself goes in so (0225).
    std::string audioPath (const AudioData& a)
    {
        Written::Changed how { a.reversed, std::pow (10.0, a.gainDb / 20.0) * (a.inverted ? -1.0 : 1.0) };
        const bool changed = how.reversed || how.gain != 1.0;
        const auto key = played (a) + "\n" + (how.reversed ? "r" : "") + num (how.gain);
        if (const auto it = pathOf.find (key); it != pathOf.end()) return it->second;
        std::string name = fileName (played (a));
        if (changed)
        {
            if (const auto dot = name.find_last_of ('.'); dot != std::string::npos && dot > 0) name.resize (dot);
            char db[32];
            std::snprintf (db, sizeof db, " %+.1f dB", a.gainDb);
            name += (a.gainDb != 0 ? std::string (db) : std::string()) + (a.inverted ? " inverted" : "") + (a.reversed ? " reversed" : "") + ".wav";
        }
        std::string path = "audio/" + name;
        auto taken = [&] { return std::any_of (out.audio.begin(), out.audio.end(), [&] (auto& x) { return x.first == path; }); };
        for (int k = 2; taken(); ++k) path = "audio/" + std::to_string (k) + " " + name;
        out.audio.push_back ({ path, played (a) });
        if (changed) out.changed[path] = how;
        return pathOf[key] = path;
    }

    using Marks = std::vector<std::pair<double, double>>;   // a moment of a clip's content, in the file's unit, and the file's moment then

    // Cubase knows a warped clip by its file's two ends alone: a stretch that bends is a clip from
    // bend to bend, but for bends that move nothing by half a millisecond (0225).
    std::vector<Piece> straights (const Clip& c, const Piece& s) const
    {
        const auto marks = warps (c, s);
        auto moment = [&] (Tick t)
        {
            const double x = between (s.base, t);
            size_t i = 1;
            while (i + 1 < marks.size() && marks[i].first < x) ++i;
            const auto &a = marks[i - 1], &b = marks[i];
            return b.first > a.first ? a.second + (b.second - a.second) * (x - a.first) / (b.first - a.first) : a.second;
        };
        std::vector<Tick> at { s.start, s.end };
        for (auto& m : warpMarkers (c, s)) if (s.base + m.tick > s.start && s.base + m.tick < s.end) at.push_back (s.base + m.tick);
        std::sort (at.begin(), at.end());
        at.erase (std::unique (at.begin(), at.end()), at.end());
        auto straight = [&] (size_t a, size_t b)
        {
            const double x = between (s.base, at[a]), span = between (at[a], at[b]), from = moment (at[a]), to = moment (at[b]);
            for (size_t k = a + 1; k < b; ++k)
                if (std::abs (from + (to - from) * (between (s.base, at[k]) - x) / span - moment (at[k])) > 0.0005) return false;
            return true;
        };
        std::vector<Piece> list;
        for (size_t a = 0; a + 1 < at.size();)
        {
            size_t b = a + 1;
            while (b + 1 < at.size() && straight (a, b + 1)) ++b;
            list.push_back ({ at[a], at[b], s.base, false, s.first && a == 0, s.last && b + 1 == at.size(), moment (at[a]), moment (at[b]) });
            a = b;
        }
        return list;
    }

    Marks warps (const Clip& c, const Piece& s) const
    {
        Marks list;
        for (auto& m : warpMarkers (c, s)) list.push_back ({ between (s.base, s.base + m.tick), m.sourceSeconds });
        return list;
    }

    std::vector<WarpMarker> warpMarkers (const Clip& c, const Piece& s) const
    {
        auto markers = c.audio.markers;
        std::sort (markers.begin(), markers.end(), [] (const WarpMarker& x, const WarpMarker& y) { return x.tick < y.tick; });
        const Tick end = std::max<Tick> (1, s.loops ? c.loopLength : s.end - s.base);
        const bool ownSpeed = markers.size() < 2 && audiotools::sourceSecondsAt (c.audio, 0) < 0;
        if (markers.size() < 2)
        {
            // From the file's own tempo (or its own speed): where it is at each end of the content.
            auto source = [&] (Tick t)
            {
                const double x = audiotools::sourceSecondsAt (c.audio, t);
                return x >= 0 ? x : c.audio.sourceStart + p.tempo.secondsAt (s.base + t) - p.tempo.secondsAt (s.base);
            };
            markers = { { source (0), 0 }, { source (end), end } };
        }
        // Straight in beats, bent in seconds: a warp wherever the tempo turns, to the content's end.
        // In beats, only what isn't straight in them: audio at its own speed, or late.
        if (seconds || (uneven() && (ownSpeed || delay != 0)))
        {
            AudioData a = c.audio;
            a.markers = markers;
            const Tick last = markers.back().tick;
            for (const Tick t : turnsBetween (s.base + markers.front().tick, s.base + std::max (last, end)))
                if (std::none_of (markers.begin(), markers.end(), [&] (const WarpMarker& m) { return m.tick == t - s.base; }))
                    markers.push_back ({ audiotools::sourceSecondsAt (a, t - s.base), t - s.base });
            if (end > last) markers.push_back ({ audiotools::sourceSecondsAt (a, end), end });
            std::sort (markers.begin(), markers.end(), [] (const WarpMarker& x, const WarpMarker& y) { return x.tick < y.tick; });
        }
        return markers;
    }

    //==========================================================================
    // A lane as points to go straight between, whatever a program makes of "hold" (Cubase slopes
    // up to a step's next point): a step's end a point of its own, a bend (0087), a line in dB
    // and a line under a changing tempo drawn in short pieces.
    std::vector<AutoPoint> drawn (const AutomationLane& l, bool gain) const
    {
        std::vector<AutoPoint> list;
        for (size_t i = 0; i < l.points.size(); ++i)
        {
            const auto& a = l.points[i];
            list.push_back ({ a.tick, a.value, 0, a.step });
            if (i + 1 >= l.points.size()) break;
            const auto& b = l.points[i + 1];
            const Tick span = b.tick - a.tick;
            if (span <= 0 || (a.value == b.value && (a.step || std::abs (a.curve) < 1.0e-6))) continue;
            if (a.step) { list.push_back ({ b.tick, a.value, 0, false }); continue; }
            const bool bent = std::abs (a.curve) >= 1.0e-6;
            Tick parts = bent ? std::clamp<Tick> (span / (PPQ / 8), 4, 32) : 1;
            if (gain) parts = std::max (parts, (Tick) std::ceil (std::abs (b.value - a.value) * laneDb / dbPerPoint) * (bent ? 2 : 1));
            parts = std::min (parts, span);
            auto places = seconds ? turnsBetween (a.tick, b.tick) : std::vector<Tick>{};
            for (Tick k = 1; k < parts; ++k) places.push_back (a.tick + span * k / parts);
            std::sort (places.begin(), places.end());
            places.erase (std::unique (places.begin(), places.end()), places.end());
            for (const Tick t : places) list.push_back ({ t, edit::valueAt (l, t, a.value), 0, false });
        }
        return list;
    }

    // A track's automation lanes, as Points in its lanes of the arrangement (0084).
    void automation (const Track& t)
    {
        for (auto& l : t.automation)
        {
            if (l.points.empty()) continue;
            std::string target;
            bool boolean = false, gain = false;
            switch (l.target.kind)
            {
                case AutoTarget::Kind::Volume:    target = volumeOf[t.id]; gain = true; break;
                case AutoTarget::Kind::Pan:       target = panOf[t.id]; break;
                case AutoTarget::Kind::Mute:      target = muteOf[t.id]; boolean = true; break;
                case AutoTarget::Kind::SendLevel: target = sendOf.count ({ t.id, l.target.send }) ? sendOf[{ t.id, l.target.send }] : std::string(); gain = true; break;
                default:
                {
                    const auto key = std::make_pair (l.target.device, automatedParam (l.target).first);
                    if (paramOf.count (key)) target = paramOf[key];
                    break;
                }
            }
            if (target.empty()) continue;
            const auto pointsId = "auto" + std::to_string (nextLane++);   // the same in both of the song's copies
            xml::Writer::Attributes pa { { "id", pointsId } };
            if (! boolean) pa.insert (pa.begin(), { "unit", gain ? "linear" : "normalized" });
            w.open ("Points", pa);
            w.empty ("Target", { { "parameter", target } });
            if (boolean)
                for (auto& pt : l.points) w.empty ("BoolPoint", { { "time", num (at (pt.tick)) }, { "value", pt.value >= 0.5 ? "true" : "false" } });
            else
            {
                const auto list = drawn (l, gain);
                // The points as they were, for Kalibre, which takes out those that say nothing new.
                if (list.size() != l.points.size() || l.points.size() > 2)
                {
                    auto& keep = curves[pointsId] = nlohmann::json::array();
                    for (auto& pt : l.points) keep.push_back ({ pt.tick, pt.value, pt.curve, pt.step });
                }
                // Volume and send lanes run over -60..+6 dB; written as gain.
                for (auto& pt : list)
                    w.empty ("RealPoint", { { "time", num (at (pt.tick)) }, { "value", num (gain ? linearFromDb (pt.value * laneDb + laneLowestDb) : pt.value) },
                                            { "interpolation", pt.step ? "hold" : "linear" } });
            }
            w.close();
        }
    }

    //==========================================================================
    std::string render (const std::string& appVersion, bool forKalibre);
};

// The song's project.xml, for other programs or for Kalibre: ids and paths the same in both.
std::string Writer::render (const std::string& appVersion, bool forKalibre)
{
    own = forKalibre;
    const bool forCubase = own || options.program == Program::cubase, turning = p.tempo.tempos().size() > 1;
    seconds = ! own && forCubase && turning;
    if (! own && turning) differs = true;
    findTurns();
    w = xml::Writer { prolog };
    next = nextLane = nextOfMaster = 0;
    groups.clear();
    grouped = ! own && options.spelledOut && masterWorks();
    if (grouped) differs = true;
    auto name = [&] (const Track& t) { trackOf[t.id] = id(); channelOf[t.id] = id(); };
    for (auto& t : p.tracks) name (t);
    name (p.master);
    w.open ("Project", { { "version", "1.0" } });
    w.empty ("Application", { { "name", "Kalibre" }, { "version", appVersion } });
    w.open ("Transport");
    const auto tempoId = id(), meterId = id();
    w.empty ("Tempo", { { "max", "666" }, { "min", "20" }, { "unit", "bpm" }, { "value", num (p.tempo.tempos().front().bpm) }, { "id", tempoId }, { "name", "Tempo" } });
    const auto& m0 = p.tempo.meters().front();
    w.empty ("TimeSignature", { { "denominator", std::to_string (m0.denominator) }, { "numerator", std::to_string (m0.numerator) }, { "id", meterId } });
    w.close();
    w.open ("Structure");
    // The master is a channel, not a track: as one, Cubase made an empty track of it. And as a
    // channel it leaves out all that's on it, so one with anything on it is spelled out as a group
    // every track plays into, and the real one, after it, does nothing (0225).
    if (grouped)
    {
        w.open ("Track", { { "contentType", "tracks" }, { "loaded", "true" }, { "id", trackOf[p.master.id] }, { "name", "Master" }, { "color", colourText (p.master.colour) } });
        master ("master");
    }
    for (auto& t : p.tracks)
        if (t.parent == 0 && t.kind != TrackKind::Cue) track (t);
    if (grouped) w.close();
    std::istringstream lines (groups);
    for (std::string line; std::getline (lines, line);) w.raw (line);
    if (grouped)
    {
        w.open ("Channel", { { "audioChannels", "2" }, { "role", "master" }, { "id", "output" }, { "name", "Output" } });
        w.empty ("Volume", { { "max", "2" }, { "min", "0" }, { "unit", "linear" }, { "value", "1" }, { "id", "outputVolume" }, { "name", "Volume" } });
        w.close();
    }
    else master ("master");
    w.close();

    w.open ("Arrangement", { { "id", id() } });
    w.open ("Lanes", { { "timeUnit", unit() }, { "id", id() } });
    auto lanesOf = [&] (const Track& t)
    {
        const bool master = t.kind == TrackKind::Master;
        const bool clips = ! master && t.holdsClips() && ! t.clips().empty();
        const bool moves = std::any_of (t.automation.begin(), t.automation.end(), [] (const AutomationLane& l) { return ! l.points.empty(); });
        if (! clips && ! moves) return;
        xml::Writer::Attributes a { { "id", id() } };
        if (! master || grouped) a.insert (a.begin(), { "track", trackOf[t.id] });
        w.open ("Lanes", a);
        if (clips)
        {
            w.open ("Clips", { { "id", id() } });
            for (auto& c : t.clips()) clip (c, t);
            w.close();
        }
        automation (t);
        w.close();
    };
    for (auto& t : p.tracks) if (t.kind != TrackKind::Cue) lanesOf (t);
    lanesOf (p.master);
    w.close();
    // These three say their unit themselves. For Cubase always in seconds: with none, or in beats under
    // a changing tempo, it put them in the wrong places (0225). For the rest in beats: Bitwig takes the
    // tempo's and time signature's seconds for beats (0227).
    const char* its = forCubase ? "seconds" : "beats";
    auto when = [&] (Tick t) { return num (forCubase ? p.tempo.secondsAt (t) : (double) t / PPQ); };
    // The song's sections too, which a DAWproject has no place of its own for: a marker where each
    // starts, unless there's one of that name there already (UAT 23 December).
    std::vector<std::pair<Tick, std::string>> markers;
    for (auto& m : p.markers) markers.push_back ({ m.tick, m.name });
    for (auto& s : p.sections)
        if (std::find (markers.begin(), markers.end(), std::pair { s.start, s.name }) == markers.end()) markers.push_back ({ s.start, s.name });
    std::stable_sort (markers.begin(), markers.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
    if (! markers.empty())
    {
        w.open ("Markers", { { "timeUnit", its }, { "id", id() } });
        for (auto& [tick, text] : markers) w.empty ("Marker", { { "time", when (tick) }, { "name", text } });
        w.close();
    }
    if (p.tempo.tempos().size() > 1)
    {
        w.open ("TempoAutomation", { { "timeUnit", its }, { "unit", "bpm" }, { "id", id() } });
        w.empty ("Target", { { "parameter", tempoId } });
        auto point = [&] (Tick t, double bpm, bool straight) { w.empty ("RealPoint", { { "time", when (t) }, { "value", num (bpm) }, { "interpolation", straight ? "linear" : "hold" } }); };
        const TempoPoint* before = nullptr;
        for (auto& t : p.tempo.tempos())
        {
            // Bitwig goes straight on to the next, whatever "hold" says, and there's no slide beside one:
            // a step is two points at one moment, as it writes it itself (0227).
            if (! forCubase && before && ! before->rampToNext && before->bpm != t.bpm) point (t.tick, before->bpm, true);
            point (t.tick, t.bpm, ! forCubase || t.rampToNext);
            before = &t;
        }
        w.close();
    }
    if (p.tempo.meters().size() > 1)
    {
        w.open ("TimeSignatureAutomation", { { "timeUnit", its }, { "id", id() } });
        w.empty ("Target", { { "parameter", meterId } });
        for (auto& m : p.tempo.meters())
            w.empty ("TimeSignaturePoint", { { "time", when (p.tempo.barStart (m.bar)) }, { "numerator", std::to_string (m.numerator) }, { "denominator", std::to_string (m.denominator) } });
        w.close();
    }
    w.close();
    w.empty ("Scenes");
    w.close();
    return w.str();
}
} // namespace

Written write (const Project& p, const std::string& appVersion, const Options& options)
{
    Writer wr (p, options);
    wr.out.projectXml = wr.render (appVersion, false);
    wr.sayWhatsLeft();
    if (wr.differs) wr.out.kalibreXml = wr.render (appVersion, true);
    nlohmann::json side = nlohmann::json::object();
    if (! wr.curves.empty()) side["curves"] = wr.curves;
    if (! wr.params.empty()) side["parameters"] = wr.params;
    if (! wr.trackNotes.empty()) side["tracks"] = wr.trackNotes;
    if (! side.empty()) wr.out.kalibreAutomation = jsonText (side, 1);

    xml::Writer meta { "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n" };
    meta.open ("MetaData");
    const auto& md = p.metadata;
    meta.leaf ("Title", md.title.empty() ? p.name : md.title);
    if (! md.artist.empty()) meta.leaf ("Artist", md.artist);
    if (! md.album.empty()) meta.leaf ("Album", md.album);
    if (! md.genre.empty()) meta.leaf ("Genre", md.genre);
    if (md.year > 0) meta.leaf ("Year", std::to_string (md.year));
    if (! md.comment.empty()) meta.leaf ("Comment", md.comment);
    meta.close();
    wr.out.metadataXml = meta.str();
    return wr.out;
}

//==============================================================================
namespace
{
double numAttr (const xml::Node& n, const std::string& a, double fallback)
{
    const auto s = n.attr (a);
    if (s.empty()) return fallback;
    char* end = nullptr;
    const double v = std::strtod (s.c_str(), &end);
    return end == s.c_str() ? fallback : v;
}

struct Reader
{
    Read r;
    Project& p = r.project;
    std::map<std::string, Id> track, channel;   // xml id -> Kalibre track (the master is p.master.id)
    std::map<Id, std::string> wantsOutput;      // track -> destination channel's xml id
    std::vector<std::pair<Id, const xml::Node*>> sends;
    std::set<std::string> leftOut;
    bool seconds = false;
    bool ours = false;                          // written by Kalibre
    // What each parameter's id is, for automation (0084): the track it's on, and what it moves.
    std::map<std::string, std::pair<Id, AutoTarget>> parameter;
    nlohmann::json curves;       // Kalibre's own note of its curves, by Points id (0087)
    nlohmann::json parameters;   // its own numbers for plug-ins' knobs, by the parameter's id (0225)
    nlohmann::json trackNotes;   // and what only it has of a track, by the Track's id

    Tick toTick (double v, bool inSeconds) const
    {
        return inSeconds ? p.tempo.tickAt (v) : (Tick) std::llround (v * PPQ);
    }
    // A timeline's own unit, or the one it's in.
    static bool inSeconds (const xml::Node& n, const char* attribute, bool around)
    {
        const auto u = n.attr (attribute);
        return u.empty() ? around : u == "seconds";
    }

    // Where a timeline's zero is in the song, in seconds or in ticks, as its times are written.
    struct Frame
    {
        bool seconds = false;
        double origin = 0;
    };
    Tick tickIn (const Frame& f, double v) const { return f.seconds ? p.tempo.tickAt (f.origin + v) : (Tick) std::llround (f.origin + v * PPQ); }
    double secondsIn (const Frame& f, double v) const
    {
        if (f.seconds) return f.origin + v;
        const double t = f.origin + v * PPQ, whole = std::floor (t);   // between ticks too: a file can begin there
        const double from = p.tempo.secondsAt ((Tick) whole);
        return from + (t - whole) * (p.tempo.secondsAt ((Tick) whole + 1) - from);
    }
    Frame inUnit (const Frame& f, bool asSeconds) const
    {
        if (f.seconds == asSeconds) return f;
        return asSeconds ? Frame { true, secondsIn (f, 0) } : Frame { false, (double) tickIn (f, 0) };
    }

    // A clip round other clips: what's seen of them, and what it gives them.
    struct Window
    {
        double from = 0, to = 0;      // in its content
        Tick start = 0, end = 0;      // in the song
        double startSeconds = 0;
        std::string name;
        std::uint32_t colour = 0;
        bool muted = false;
        double fadeIn = 0, fadeOut = 0;
        double loop = 0;              // its content over and over; 0: once
    };

    // An equaliser with nothing turned up, down or cut, as Cubase writes one on every channel (0229).
    static bool doesNothing (const xml::Node& d)
    {
        if (d.name != "Equalizer") return false;
        const auto level = [] (const xml::Node& n, const char* what) { const auto* v = n.child (what); return v != nullptr && std::abs (numAttr (*v, "value", 0)) > 1.0e-6; };
        if (level (d, "InputGain") || level (d, "OutputGain")) return false;
        for (const auto* b : d.all ("Band"))
        {
            if (const auto* on = b->child ("Enabled"); on != nullptr && on->attr ("value") == "false") continue;
            const auto type = b->attr ("type");
            if ((type != "bell" && type != "lowShelf" && type != "highShelf") || level (*b, "Gain")) return false;
        }
        return true;
    }

    void readChannel (const xml::Node& ch, Track& t)
    {
        auto known = [&] (const xml::Node* n, AutoTarget::Kind kind)
        {
            if (! n || n->attr ("id").empty()) return;
            AutoTarget a;
            a.kind = kind;
            parameter[n->attr ("id")] = { t.id, a };
        };
        if (auto* v = ch.child ("Volume")) t.volumeDb = std::clamp (dbFromLinear (numAttr (*v, "value", 1.0)), -150.0, 12.0);
        if (auto* v = ch.child ("Pan")) t.pan = std::clamp (numAttr (*v, "value", 0.5) * 2.0 - 1.0, -1.0, 1.0);
        if (auto* v = ch.child ("Mute")) t.mute = v->attr ("value") == "true";
        known (ch.child ("Volume"), AutoTarget::Kind::Volume);
        known (ch.child ("Pan"), AutoTarget::Kind::Pan);
        known (ch.child ("Mute"), AutoTarget::Kind::Mute);
        t.solo = ch.attr ("solo") == "true";
        if (auto* devs = ch.child ("Devices"))
            for (auto& d : devs->children)
            {
                Device dev;
                dev.id = p.newId();
                const auto role = d.attr ("deviceRole");
                dev.role = role == "noteFX" ? DeviceRole::MidiFx : role == "instrument" ? DeviceRole::Instrument : DeviceRole::AudioFx;
                auto& ref = dev.plugin;
                ref.name = d.attr ("deviceName", d.attr ("name"));
                ref.manufacturer = d.attr ("deviceVendor");
                ref.identifier = d.attr ("deviceID");
                ref.isInstrument = dev.role == DeviceRole::Instrument;
                if (d.name == "Vst3Plugin") ref.format = "VST3";
                else if (d.name == "AuPlugin") ref.format = "AudioUnit";
                else if (d.name == "ClapPlugin") ref.format = "CLAP";
                else if (ref.manufacturer == "Kalibre") ref.format = "Kalibre";
                else if (doesNothing (d)) continue;
                else { leftOut.insert ("another program's own devices (" + (ref.name.empty() ? d.name : ref.name) + ")"); continue; }
                if (auto* en = d.child ("Enabled")) dev.bypassed = en->attr ("value") == "false";
                dev.active = d.attr ("loaded") != "false";
                if (auto* st = d.child ("State"); st && ! st->attr ("path").empty())
                {
                    const auto path = st->attr ("path");
                    if (ref.format == "Kalibre") r.states[dev.id] = path;
                    else if (path.ends_with (".vstpreset") || path.ends_with (".clap-preset")) r.presets[dev.id] = path;
                    else leftOut.insert ("other programs' plug-in settings (the plug-ins come in as they start)");
                }
                r.kalibreStates[dev.id] = "kalibre/states/" + d.attr ("id") + ".bin";
                // Its parameters, as automation may name them.
                if (auto* params = d.child ("Parameters"))
                    for (auto& prm : params->children)
                    {
                        if (prm.attr ("id").empty() || prm.attr ("parameterID").empty()) continue;
                        AutoTarget a;
                        a.kind = AutoTarget::Kind::DeviceParam;
                        a.device = dev.id;
                        a.param = (int) std::clamp (numAttr (prm, "parameterID", -1), -1.0, 2147483647.0);
                        if (parameters.is_object() && parameters.contains (prm.attr ("id")) && parameters[prm.attr ("id")].is_number_integer())
                            a.param = parameters[prm.attr ("id")].get<int>();
                        a.paramName = prm.attr ("name");
                        if (ref.format == "Kalibre" && ref.identifier == "xy-morph" && a.param <= 1)
                            a.kind = a.param == 0 ? AutoTarget::Kind::MorphX : AutoTarget::Kind::MorphY;
                        parameter[prm.attr ("id")] = { t.id, a };
                    }
                t.devices.push_back (dev);
            }
        if (auto* s = ch.child ("Sends"))
            for (auto& send : s->children) if (send.name == "Send") sends.push_back ({ t.id, &send });
    }

    // Tempo changes, in beats or in seconds: then each is as far on as the tempo before it goes in that time.
    void readTempo (const xml::Node& points)
    {
        const bool inSecs = inSeconds (points, "timeUnit", false);
        double tick = 0, was = 0, bpm = p.tempo.bpmAt (0);
        bool ramp = false;
        std::vector<TempoPoint> list;
        for (auto& pt : points.children)
        {
            if (pt.name != "RealPoint") continue;
            const double time = numAttr (pt, "time", 0), next = std::clamp (numAttr (pt, "value", 120), TempoMap::minBpm, TempoMap::maxBpm);
            // Straight in beats from one tempo to the next: its mean over the time is the logarithmic one.
            const double mean = ramp && std::abs (next - bpm) > 1.0e-9 ? (next - bpm) / std::log (next / bpm) : bpm;
            tick = inSecs ? tick + std::max (0.0, time - was) * mean / 60.0 * PPQ : time * PPQ;
            was = time;
            bpm = next;
            ramp = pt.attr ("interpolation") == "linear";
            // Two at one moment are a step: the first is only where the line from before it ends (0227).
            const Tick here = (Tick) std::llround (tick);
            if (! list.empty() && list.back().tick == here)
            {
                const double ended = list.back().bpm;
                list.pop_back();
                if (! list.empty() && list.back().bpm == ended) list.back().rampToNext = false;
                else if (! list.empty() && list.back().rampToNext && here - 1 > list.back().tick) list.push_back ({ here - 1, ended, false });
            }
            list.push_back ({ here, bpm, ramp });
        }
        // A line that stays level, or has nothing after it, is a tempo held.
        for (size_t i = 0; i < list.size(); ++i)
            if (i + 1 >= list.size() || list[i].bpm == list[i + 1].bpm) list[i].rampToNext = false;
        for (auto& t : list) p.tempo.setTempoAt (t.tick, t.bpm, t.rampToNext);
    }

    void readMaster (const xml::Node& ch)
    {
        p.master.name = "Master";
        if (auto c = colourFrom (ch.attr ("color")); c) p.master.colour = c;
        channel[ch.attr ("id")] = p.master.id;
        readChannel (ch, p.master);
    }

    // An effect channel no track goes with, as Studio Pro and Cubase write one: a return (0229).
    void readEffect (const xml::Node& ch)
    {
        Track t;
        t.id = p.newId();
        t.name = ch.attr ("name", "Return");
        t.kind = TrackKind::Return;
        if (auto c = colourFrom (ch.attr ("color")); c) t.colour = c;
        p.tracks.push_back (t);
        const Id id = t.id;
        channel[ch.attr ("id")] = id;
        readChannel (ch, *p.track (id));
        // Studio Pro's "solo" on one: another's solo never silences it, as with any return here.
        p.track (id)->solo = false;
        if (! ch.attr ("destination").empty()) wantsOutput[id] = ch.attr ("destination");
    }

    void readTrack (const xml::Node& n, Id parent)
    {
        const auto* ch = n.child ("Channel");
        const auto role = ch ? ch->attr ("role") : std::string();
        const bool hasChildren = n.child ("Track") != nullptr;
        // Cubase's folders are "master" too, what's in them playing into them.
        if (role == "master" && ! hasChildren && n.attr ("contentType") != "tracks")
        {
            readMaster (*ch);
            track[n.attr ("id")] = p.master.id;
            return;
        }
        Track t;
        t.id = p.newId();
        t.name = n.attr ("name", "Track");
        t.kind = hasChildren || n.attr ("contentType") == "tracks" ? TrackKind::Folder : role == "effect" ? TrackKind::Return : TrackKind::Track;
        t.parent = parent;
        if (auto c = colourFrom (n.attr ("color")); c) t.colour = c;
        if (trackNotes.is_object() && trackNotes.contains (n.attr ("id")) && trackNotes[n.attr ("id")].is_object())
        {
            const auto& note = trackNotes[n.attr ("id")];
            if (note.contains ("delay") && note["delay"].is_number()) t.delayMs = note["delay"].get<double>();
            t.phaseInvert = note.contains ("polarity");
            t.mono = note.contains ("mono");
        }
        p.tracks.push_back (t);
        const Id id = t.id;
        track[n.attr ("id")] = id;
        if (ch)
        {
            channel[ch->attr ("id")] = id;
            readChannel (*ch, *p.track (id));
            if (! ch->attr ("destination").empty()) wantsOutput[id] = ch->attr ("destination");
        }
        for (auto& child : n.children)
            if (child.name == "Track") readTrack (child, id);
    }

    // `content`: where the clip's content is; `base`: its beginning, which its ticks count from.
    void readNotes (const xml::Node& notes, Clip& c, const Frame& content, Tick base)
    {
        const auto f = inUnit (content, inSeconds (notes, "timeUnit", content.seconds));
        for (auto& e : notes.children)
        {
            if (e.name != "Note") continue;
            Note n;
            n.id = p.newId();
            const double from = numAttr (e, "time", 0);
            n.start = tickIn (f, from) - base;
            n.length = std::max<Tick> (1, tickIn (f, from + numAttr (e, "duration", 0.25)) - base - n.start);
            n.pitch = std::clamp ((int) numAttr (e, "key", 60), 0, 127);
            n.channel = std::clamp ((int) numAttr (e, "channel", 0), 0, 15);
            n.velocity = std::clamp ((int) std::lround (numAttr (e, "vel", 0.8) * 127.0), 1, 127);
            c.midi.notes.push_back (n);
        }
    }

    void readPoints (const xml::Node& pts, Clip& c, const Frame& content, Tick base)
    {
        const auto* target = pts.child ("Target");
        if (! target || target->attr ("expression") != "channelController") { leftOut.insert ("automation inside clips other than controllers"); return; }
        const int cc = std::clamp ((int) numAttr (*target, "controller", 1), 0, 127);
        const int chn = std::clamp ((int) numAttr (*target, "channel", 0), 0, 15);
        const auto f = inUnit (content, inSeconds (pts, "timeUnit", content.seconds));
        for (auto& e : pts.children)
            if (e.name == "RealPoint")
            {
                MidiEvent ev;
                ev.tick = tickIn (f, numAttr (e, "time", 0)) - base;
                ev.type = EventType::Controller;
                ev.channel = chn;
                ev.number = cc;
                ev.value = std::clamp ((int) std::lround (numAttr (e, "value", 0) * 127.0), 0, 127);
                c.midi.events.push_back (ev);
            }
    }

    // Where a clip ends, in `around`'s unit. Studio Pro gives its audio clips no length, only where in
    // their content they start and stop playing, in the content's own unit (0229).
    double clipEnd (const xml::Node& n, double t0, const Frame& around, const Window* win) const
    {
        if (n.attr ("duration").empty() && ! n.attr ("playStop").empty())
            if (const double plays = numAttr (n, "playStop", 0) - numAttr (n, "playStart", 0); plays > 0)
            {
                const bool contentSeconds = inSeconds (n, "contentTimeUnit", around.seconds);
                if (contentSeconds == around.seconds) return t0 + plays;
                if (contentSeconds) return ((double) p.tempo.tickAt (secondsIn (around, t0) + plays) - around.origin) / PPQ;
                return p.tempo.secondsAt (tickIn (around, t0) + (Tick) std::llround (plays * PPQ)) - around.origin;
            }
        return t0 + numAttr (n, "duration", win ? win->to - t0 : 4);
    }

    // One <Clip> on a track, its times counted in `around`; in a clip round it, only what's seen
    // through that (`win`), with its name, fades and loop.
    void readClip (const xml::Node& n, Id trackId, const Frame& around, const Window* win)
    {
        constexpr double near = 1.0e-6;
        const double t0 = numAttr (n, "time", 0), t1 = clipEnd (n, t0, around, win);
        const bool startCut = win && t0 <= win->from + near, endCut = win && (win->loop > 0 || t1 >= win->to - near);
        Clip c;
        c.start = startCut ? win->start : tickIn (around, t0);
        const Tick end = endCut ? win->end : tickIn (around, t1);
        if (win && (end <= win->start || c.start >= win->end || end <= c.start)) return;
        c.length = std::max<Tick> (1, end - c.start);
        const double startSeconds = startCut ? win->startSeconds : around.seconds ? around.origin + t0 : p.tempo.secondsAt (c.start);
        c.name = n.attr ("name", win ? win->name : std::string());
        c.colour = win ? win->colour : 0;
        if (auto col = colourFrom (n.attr ("color")); col) c.colour = col;
        c.muted = n.attr ("enable") == "false" || (win && win->muted);

        // Where its content is: `ps` into it, in its own unit, at the clip's start.
        const bool contentSeconds = inSeconds (n, "contentTimeUnit", around.seconds);
        const double into = startCut ? std::max (0.0, win->from - t0) : 0.0;
        const double ps = numAttr (n, "playStart", 0)
                        + (contentSeconds == around.seconds ? into
                           : into == 0 ? 0.0
                           : contentSeconds ? startSeconds - secondsIn (around, t0) : (double) (c.start - tickIn (around, t0)) / PPQ);
        const Frame content { contentSeconds, contentSeconds ? startSeconds - ps : (double) c.start - ps * PPQ };
        double ls = numAttr (n, "loopStart", 0), le = numAttr (n, "loopEnd", 0);
        if (win && win->loop > 0 && le <= ls) { ls = 0; le = contentSeconds == around.seconds ? win->loop : contentSeconds ? win->loop * 60.0 / p.tempo.bpmAt (c.start) : win->loop * p.tempo.bpmAt (c.start) / 60.0; }

        const bool fadeSeconds = n.attr ("fadeTimeUnit") != "beats";
        auto fade = [&] (const char* a, bool cutThere, double outer)
        {
            const double v = numAttr (n, a, 0);
            return cutThere ? outer : fadeSeconds ? v : v * 60.0 / p.tempo.bpmAt (c.start);
        };
        const double fadeIn = fade ("fadeInTime", startCut && win->fadeIn > 0, win ? win->fadeIn : 0), fadeOut = fade ("fadeOutTime", endCut && win->fadeOut > 0, win ? win->fadeOut : 0);

        // Clips inside it: each its own, at its own place, as much of it as is seen.
        if (auto* inner = n.child ("Clips"))
        {
            Window w { ps, 0, c.start, end, startSeconds, c.name, c.colour, c.muted, fadeIn, fadeOut, 0 };
            w.to = ps + (contentSeconds ? (around.seconds && ! startCut && ! endCut ? t1 - t0 : p.tempo.secondsAt (end) - startSeconds) : (double) (end - c.start) / PPQ);
            if (le > ls)
            {
                const auto all = inner->all ("Clip");
                if (ls == 0 && all.size() == 1 && numAttr (*all.front(), "time", 0) == 0 && numAttr (*all.front(), "playStart", 0) == 0) w.loop = le;
                else leftOut.insert ("loops of several clips together, or not from a clip's beginning");
            }
            const auto f = inUnit (content, inSeconds (*inner, "timeUnit", contentSeconds));
            if (f.seconds != contentSeconds) { w.from = 0; w.to = f.seconds ? p.tempo.secondsAt (end) - f.origin : ((double) end - f.origin) / PPQ; w.from = f.seconds ? startSeconds - f.origin : ((double) c.start - f.origin) / PPQ; }
            for (auto& x : inner->children) if (x.name == "Clip") readClip (x, trackId, f, &w);
            return;
        }
        // Its content's beginning, in ticks, and how far into it the clip starts.
        Tick base = tickIn (content, 0);
        c.offset = c.start - base;
        auto readLoop = [&]
        {
            if (le <= ls) return;
            if (ls == 0) c.loopLength = std::max<Tick> (1, tickIn (content, le) - base);
            else leftOut.insert ("loops that don't start at a clip's beginning");
        };
        const xml::Node* audio = n.child ("Audio");
        const xml::Node* warps = audio ? nullptr : n.child ("Warps");
        if (warps) audio = warps->child ("Audio");
        if (audio)
        {
            c.kind = Clip::Kind::Audio;
            if (auto* f = audio->child ("File")) c.audio.file = f->attr ("path");
            c.audio.fileSampleRate = numAttr (*audio, "sampleRate", 48000);
            c.audio.fileChannels = (int) numAttr (*audio, "channels", 2);
            c.audio.sourceLength = p.tempo.secondsAt (end) - p.tempo.secondsAt (c.start);
            c.audio.fadeIn = fadeIn;
            c.audio.fadeOut = fadeOut;
            // Warped (0084): each Warp a moment of the content and the moment of the file then.
            const bool warpSeconds = warps && inSeconds (*warps, "timeUnit", contentSeconds);
            std::vector<WarpMarker> marks;
            if (warps)
            {
                const auto f = inUnit (content, warpSeconds);
                const bool fileBeats = warps->attr ("contentTimeUnit") == "beats";
                for (auto* wp : warps->all ("Warp"))
                {
                    const double time = numAttr (*wp, "time", 0), source = numAttr (*wp, "contentTime", 0);
                    marks.push_back ({ fileBeats ? source * 60.0 / p.tempo.bpmAt (c.start) : source, warpSeconds ? tickIn (f, time) - base : (Tick) std::llround (time * PPQ) });
                }
                std::sort (marks.begin(), marks.end(), [] (const WarpMarker& x, const WarpMarker& y) { return x.tick < y.tick; });
            }
            if (marks.size() >= 2)
            {
                const auto algorithm = audio->attr ("algorithm");
                c.audio.warp = algorithm.find ("repitch") != std::string::npos || algorithm.find ("Repitch") != std::string::npos ? WarpMode::Repitch
                             : algorithm.find ("granular") != std::string::npos ? WarpMode::Granular
                             : algorithm.find ("texture") != std::string::npos ? WarpMode::Texture
                             : algorithm.find ("beats") != std::string::npos ? WarpMode::Beats
                             : algorithm.find ("voice") != std::string::npos ? WarpMode::Voice
                             : WarpMode::Spectral;
                c.audio.markers = marks;
                // Where it starts: on the warps' own line, or, that in beats and the clip in seconds,
                // in seconds of the file, found on the warps.
                if (contentSeconds && ! warpSeconds)
                {
                    Tick there = marks.front().tick;
                    for (size_t i = 0; i + 1 < marks.size(); ++i)
                        if (ps >= marks[i].sourceSeconds && ps <= marks[i + 1].sourceSeconds && marks[i + 1].sourceSeconds > marks[i].sourceSeconds)
                            there = marks[i].tick + (Tick) std::llround ((double) (marks[i + 1].tick - marks[i].tick) * (ps - marks[i].sourceSeconds) / (marks[i + 1].sourceSeconds - marks[i].sourceSeconds));
                    c.offset = std::max<Tick> (0, there);
                    base = c.start - c.offset;
                }
                const double s0 = audiotools::sourceSecondsAt (c.audio, c.offset), s1 = audiotools::sourceSecondsAt (c.audio, c.offset + c.length);
                c.audio.sourceLength = std::max (0.0, s1 - s0);
                readLoop();
            }
            else if (le > ls && ps >= ls)
            {
                // Looped, not warped: its content is what goes round.
                c.audio.sourceStart = contentSeconds ? ls : ls * 60.0 / p.tempo.bpmAt (c.start);
                const Tick begins = tickIn (content, ls);
                c.offset = c.start - begins;
                c.loopLength = std::max<Tick> (1, tickIn (content, le) - begins);
            }
            else
            {
                c.offset = 0;
                c.audio.sourceStart = contentSeconds ? ps : ps * 60.0 / p.tempo.bpmAt (c.start);
            }
            c.id = p.newId();
            p.track (trackId)->clips().push_back (c);
            return;
        }
        c.kind = Clip::Kind::Midi;
        readLoop();
        if (auto* notes = n.child ("Notes")) readNotes (*notes, c, content, base);
        if (auto* lanes = n.child ("Lanes"))
        {
            const auto f = inUnit (content, inSeconds (*lanes, "timeUnit", contentSeconds));
            for (auto& x : lanes->children)
            {
                if (x.name == "Notes") readNotes (x, c, f, base);
                else if (x.name == "Points") readPoints (x, c, f, base);
            }
        }
        std::sort (c.midi.notes.begin(), c.midi.notes.end(), [] (const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
        std::sort (c.midi.events.begin(), c.midi.events.end(), [] (const MidiEvent& a, const MidiEvent& b) { return a.tick < b.tick; });
        c.id = p.newId();
        p.track (trackId)->clips().push_back (c);
    }

    void readLanes (const xml::Node& lanes, Id trackId)
    {
        const bool before = seconds;
        if (! lanes.attr ("timeUnit").empty()) seconds = lanes.attr ("timeUnit") == "seconds";
        if (auto it = track.find (lanes.attr ("track")); it != track.end()) trackId = it->second;
        for (auto& x : lanes.children)
        {
            if (x.name == "Lanes") readLanes (x, trackId);
            else if (x.name == "Clips")
            {
                auto* t = p.track (trackId);
                if (! t || ! t->holdsClips()) { if (x.child ("Clip")) leftOut.insert ("clips on folders or the master"); continue; }
                for (auto& c : x.children) if (c.name == "Clip") readClip (c, trackId, { inSeconds (x, "timeUnit", seconds), 0 }, nullptr);
            }
            else if (x.name == "Points") readAutomation (x);
        }
        seconds = before;
    }

    // Kalibre's own points without those it drew for programs that only go straight from one to
    // the next (0225): a step's end, and any on the line between its neighbours.
    static std::vector<AutoPoint> withoutThoseDrawn (const std::vector<AutoPoint>& pts)
    {
        std::vector<AutoPoint> kept;
        for (size_t i = 0; i < pts.size(); ++i)
        {
            if (! kept.empty() && i + 1 < pts.size() && ! pts[i].step)
            {
                const auto& a = kept.back();
                const auto& b = pts[i + 1];
                if (a.step ? pts[i].tick == b.tick && std::abs (pts[i].value - a.value) < 1.0e-9
                           : b.tick > a.tick && std::abs (a.value + (b.value - a.value) * (double) (pts[i].tick - a.tick) / (double) (b.tick - a.tick) - pts[i].value) < 1.0e-9) continue;
            }
            kept.push_back (pts[i]);
        }
        return kept;
    }

    // A track's automation (0084): its Points, aimed at one of its parameters.
    void readAutomation (const xml::Node& pts)
    {
        const auto* target = pts.child ("Target");
        const auto it = target ? parameter.find (target->attr ("parameter")) : parameter.end();
        if (it == parameter.end()) { leftOut.insert ("automation of what Kalibre doesn't have (" + (target ? target->attr ("expression", "a parameter") : std::string ("nothing")) + ")"); return; }
        const auto [owner, aim] = it->second;
        Track* t = owner == p.master.id ? &p.master : p.track (owner);
        if (! t) return;
        const auto unit = pts.attr ("unit");
        const bool gain = aim.kind == AutoTarget::Kind::Volume || aim.kind == AutoTarget::Kind::SendLevel;
        const bool pointSeconds = inSeconds (pts, "timeUnit", seconds);
        AutomationLane lane;
        lane.id = p.newId();
        lane.target = aim;
        for (auto& e : pts.children)
        {
            if (e.name != "RealPoint" && e.name != "BoolPoint" && e.name != "IntegerPoint" && e.name != "EnumPoint") continue;
            AutoPoint pt;
            pt.tick = toTick (numAttr (e, "time", 0), pointSeconds);
            if (e.name == "BoolPoint") { pt.value = e.attr ("value") == "true" ? 1.0 : 0.0; pt.step = true; }
            else
            {
                double v = numAttr (e, "value", 0);
                // Volume and send lanes run over -60..+6 dB.
                if (gain) v = ((unit == "decibel" ? v : dbFromLinear (v)) + 60.0) / 66.0;
                pt.value = std::clamp (v, 0.0, 1.0);
                pt.step = e.attr ("interpolation") == "hold" || e.name != "RealPoint";
            }
            lane.points.push_back (pt);
        }
        // Written by Kalibre with bends: the points as they were, curves and all.
        if (curves.is_object() && curves.contains (pts.attr ("id")))
        {
            lane.points.clear();
            for (auto& q : curves[pts.attr ("id")])
                if (q.is_array() && q.size() == 4)
                    lane.points.push_back ({ q[0].get<Tick>(), q[1].get<double>(), q[2].get<double>(), q[3].get<bool>() });
        }
        else if (ours) lane.points = withoutThoseDrawn (lane.points);
        if (lane.points.empty()) return;
        std::stable_sort (lane.points.begin(), lane.points.end(), [] (const AutoPoint& a, const AutoPoint& b) { return a.tick < b.tick; });
        t->automation.push_back (lane);
    }
};
} // namespace

Read read (const std::string& text, const std::string& metadata, const std::string& kalibreAutomation)
{
    Reader rd;
    if (! kalibreAutomation.empty())
    {
        auto j = nlohmann::json::parse (kalibreAutomation, nullptr, false);
        if (j.is_object())
        {
            if (j.contains ("curves")) rd.curves = j["curves"];
            if (j.contains ("parameters")) rd.parameters = j["parameters"];
            if (j.contains ("tracks")) rd.trackNotes = j["tracks"];
        }
    }
    auto parsed = xml::parse (text);
    if (! parsed.root || parsed.root->name != "Project")
    {
        rd.r.error = parsed.root ? "This isn't a DAWproject: its project.xml has no Project." : "The DAWproject's project.xml couldn't be read: " + parsed.error;
        return rd.r;
    }
    const auto& root = *parsed.root;
    auto& p = rd.p;
    p.tracks.clear();
    if (auto* app = root.child ("Application"))
    {
        p.name = "From " + app->attr ("name", "another program");
        rd.ours = app->attr ("name") == "Kalibre";
    }
    if (auto* tr = root.child ("Transport"))
    {
        if (auto* t = tr->child ("Tempo")) p.tempo.setTempoAt (0, std::clamp (numAttr (*t, "value", 120), TempoMap::minBpm, TempoMap::maxBpm));
        if (auto* ts = tr->child ("TimeSignature")) p.tempo.setMeterAt (0, (int) numAttr (*ts, "numerator", 4), (int) numAttr (*ts, "denominator", 4));
    }
    if (auto* arr = root.child ("Arrangement"))
    {
        // The tempo first: everything in seconds is found by it.
        if (auto* ta = arr->child ("TempoAutomation")) rd.readTempo (*ta);
        if (auto* tsa = arr->child ("TimeSignatureAutomation"))
            for (auto& pt : tsa->children)
                if (pt.name == "TimeSignaturePoint")
                    p.tempo.setMeterAt (p.tempo.barAt (rd.toTick (numAttr (pt, "time", 0), Reader::inSeconds (*tsa, "timeUnit", false))), (int) numAttr (pt, "numerator", 4), (int) numAttr (pt, "denominator", 4));
    }
    if (auto* st = root.child ("Structure"))
        for (auto& t : st->children)
        {
            if (t.name == "Track") rd.readTrack (t, 0);
            else if (t.name == "Channel" && t.attr ("role") == "master") rd.readMaster (t);
            else if (t.name == "Channel" && t.attr ("role") == "effect") rd.readEffect (t);
            // A group as Cubase writes one: what plays into it comes in, straight to the master.
            else if (t.name == "Channel") rd.leftOut.insert ("groups with no track of their own (their faders and plug-ins)");
        }
    // Outputs and sends, now every channel is known.
    for (auto& [tid, dest] : rd.wantsOutput)
    {
        auto it = rd.channel.find (dest);
        auto* t = p.track (tid);
        if (! t || it == rd.channel.end() || it->second == p.master.id || it->second == t->parent) continue;
        t->output = it->second;
    }
    for (auto& [tid, node] : rd.sends)
    {
        auto it = rd.channel.find (node->attr ("destination"));
        if (it == rd.channel.end() || ! p.track (it->second)) continue;
        Send s;
        s.target = it->second;
        if (auto* v = node->child ("Volume"))
        {
            s.gainDb = std::clamp (dbFromLinear (numAttr (*v, "value", 0.5)), -150.0, 12.0);
            AutoTarget a;
            a.kind = AutoTarget::Kind::SendLevel;
            a.send = s.target;
            if (! v->attr ("id").empty()) rd.parameter[v->attr ("id")] = { tid, a };
        }
        if (auto* en = node->child ("Enable")) s.muted = en->attr ("value") == "false";
        s.preFader = node->attr ("type") == "pre";
        if (auto* t = (tid == p.master.id ? &p.master : p.track (tid))) t->sends.push_back (s);
    }
    if (auto* arr = root.child ("Arrangement"))
    {
        if (auto* lanes = arr->child ("Lanes")) rd.readLanes (*lanes, 0);
        if (auto* markers = arr->child ("Markers"))
            for (auto& m : markers->children)
                if (m.name == "Marker") p.markers.push_back ({ p.newId(), rd.toTick (numAttr (m, "time", 0), Reader::inSeconds (*markers, "timeUnit", false)), m.attr ("name") });
    }
    for (auto& t : p.tracks)
    {
        std::sort (t.clips().begin(), t.clips().end(), [] (const Clip& a, const Clip& b) { return a.start < b.start; });
        if (t.isFolder() && ! t.clips().empty()) t.clips().clear();
    }
    if (! metadata.empty())
        if (auto meta = xml::parse (metadata); meta.root)
        {
            auto& md = p.metadata;
            md.title = meta.root->childText ("Title");
            md.artist = meta.root->childText ("Artist");
            md.album = meta.root->childText ("Album");
            md.genre = meta.root->childText ("Genre");
            md.comment = meta.root->childText ("Comment");
            md.year = (int) meta.root->childNumber ("Year", 0);
            if (! md.title.empty()) p.name = md.title;
        }
    for (auto& s : rd.leftOut) rd.r.leftOut.push_back (s);
    rd.r.ok = true;
    return rd.r;
}

} // namespace kal::dawproject

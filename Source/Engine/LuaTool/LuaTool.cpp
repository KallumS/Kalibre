#include "Locks.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "Clock.h"
#include "Maths.h"
#include "LuaTool.h"
#include "MidiMessage.h"
#include "Messages.h"
#include "OwnTypes.h"
#include "Tree.h"
#include "ToolProcessor.h"
#include "ToolSession.h"
#include "GfxTool.h"
#include "Lively.h"
#include "Theme.h"
#include "Uikf.h"

#include "imgui.h"

#include <cfloat>
#include <map>
#include <tuple>
#include <cmath>

namespace kal
{

std::function<bool (DeviceInstance&, const ToolBlock&)> insertToolBlock;

LuaToolSpec& battlePassSpec()
{
    static LuaToolSpec spec { "daw-battle-pass", "DAW Battle Pass", "DAW Battle Pass.lua",
                              "A battle pass that rewards you for making music", false, nullptr, true };
    return spec;
}

const std::vector<LuaToolSpec>& luaTools()
{
    static const std::vector<LuaToolSpec> list {
        { "starting-blocks", "Starting Blocks", "Starting Blocks.lua",
          "The smallest useful pieces of music, played into the song" },
        { "starting-blocks-notation", "Starting Blocks Notation", "Starting Blocks Notation.lua",
          "Starting Blocks, shown as notation" },
        { "midi-catalogue", "Midi Catalogue", "Midi Catalogue.lua",
          "A catalogue of parts for every instrument, from the choices made" },
        { "good-idea", "Good Idea", "Good Idea.lua",
          "Ideas for starting a track: a motif, a phrase, eight to sixteen bars, or a drum groove" },
        { "orchestration-helper", "Orchestration Helper", "Orchestration Helper.lua",
          "Doublings, pairings and combinations, each with its source", true },
    };
    return list;
}

PluginRef luaToolRef (const LuaToolSpec& s)
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = std::string ("tool:") + s.id;
    r.name = s.name;
    r.manufacturer = "Kalibre";
    return r;
}

std::unique_ptr<DeviceInstance> makeLuaTool (const PluginRef& ref)
{
    for (const auto& s : luaTools())
    {
        if (ref.identifier != luaToolRef (s).identifier) continue;
        if (s.gfx) return std::make_unique<DeviceInstance> (std::make_unique<tools::GfxProcessor> (s));
        auto tool = std::make_unique<tools::ToolProcessor> (s);
        auto* inner = tool.get();
        auto hosted = std::make_unique<DeviceInstance> (std::move (tool));
        inner->owner = hosted.get();
        return hosted;
    }
    return nullptr;
}

template <typename P>
static P* toolOf (DeviceInstance& instance)
{
    return kfOf<P> (&instance);
}

kf::String luaToolError (DeviceInstance& instance)
{
    if (auto* t = toolOf<tools::ToolProcessor> (instance)) return t->session() ? t->session()->error() : kf::String ("no session");
    if (auto* t = toolOf<tools::GfxProcessor> (instance)) return t->session() ? t->session()->error() : kf::String ("no session");
    return "not a tool";
}

kf::String luaToolRun (DeviceInstance& instance, const kf::String& lua)
{
    if (auto* t = toolOf<tools::ToolProcessor> (instance); t && t->session()) return t->session()->run (lua);
    if (auto* t = toolOf<tools::GfxProcessor> (instance); t && t->session()) return t->session()->run (lua);
    return "not a tool";
}

int luaToolFrames (DeviceInstance& instance)
{
    if (auto* t = toolOf<tools::ToolProcessor> (instance); t && t->session()) return t->session()->framesRun;
    return 0;
}

kf::draw::Image luaToolFrame (DeviceInstance& instance, int width, int height, double scale)
{
    auto* t = toolOf<tools::GfxProcessor> (instance);
    if (t == nullptr || ! t->session()) return {};
    t->session()->frame (width, height, scale, nullptr);
    return t->session()->picture();
}

namespace tools
{

DevicePanel* makeToolEditor (DeviceInstance&, ToolProcessor&);   // below

ToolProcessor::ToolProcessor (const LuaToolSpec& s)
    : spec (s)
{
    // Its panel, by kind (its device asks for it), once.
    static const bool panel = (DeviceInstance::setPanel<ToolProcessor> ([] (DeviceInstance& held, ToolProcessor& p) { return makeToolEditor (held, p); }), true);
    (void) panel;
    out.ensureSize (8192);
    // The blocks the audio thread let go of, let go of here.
    struct Collector : kf::Timer
    {
        explicit Collector (Swap<PlayBlock>& b) : swap (b) { startTimerHz (4); }
        void timerCallback() override { swap.collect(); }
        Swap<PlayBlock>& swap;
    };
    collector = std::make_unique<Collector> (block);
    restartSession();
}

ToolProcessor::~ToolProcessor()
{
    collector.reset();
    current.reset();
}

void ToolProcessor::restartSession()
{
    current.reset();                      // runs the old script's atexit (saves its settings)
    current = std::make_unique<ToolSession> (*this);
}

// ---- the block ---------------------------------------------------------------------

void ToolProcessor::setBlock (std::vector<BlockNote> notes, double beats)
{
    std::sort (notes.begin(), notes.end(), [] (const BlockNote& a, const BlockNote& b) { return a.start < b.start; });
    auto next = std::make_unique<PlayBlock>();
    next->notes = std::move (notes);
    next->beats = beats;
    next->version = ++blockVersion;
    block.post (std::move (next));
    auditionBeats = beats;
}

void ToolProcessor::audition (bool on)
{
    auditionRequest = on ? 1 : 2;
    auditionOn = on;
    auditionShown = 0;
}

double ToolProcessor::auditionFraction() const
{
    const double b = auditionBeats.load();
    return b > 0 ? kf::limit (0.0, 1.0, auditionShown.load() / b) : 0.0;
}

std::map<kf::String, kf::String> ToolProcessor::extState() const
{
    const kf::ScopedLock sl (extLock);
    return ext;
}

void ToolProcessor::setExt (const kf::String& key, const kf::String& value)
{
    const kf::ScopedLock sl (extLock);
    ext[key] = value;
}

// ---- playing it --------------------------------------------------------------------

static int sampleAt (double beat, double from, double spb, int sample0, int numSamples)
{
    return kf::limit (0, kf::largest (0, numSamples - 1), sample0 + (int) std::floor ((beat - from) * spb));
}

// Lets go of every voice due before `upTo`.
void ToolProcessor::release (Voices& vs, double upTo, double from, double spb, int sample0, kf::midi::Buffer& o)
{
    for (int i = 0; i < vs.n;)
    {
        if (vs.v[(size_t) i].off < upTo)
        {
            const int s = sample0 + kf::largest (0, (int) std::floor ((vs.v[(size_t) i].off - from) * spb));
            o.addEvent (kf::midi::Message::noteOff (vs.v[(size_t) i].chan + 1, vs.v[(size_t) i].pitch), s);
            vs.v[(size_t) i] = vs.v[(size_t) (--vs.n)];
        }
        else ++i;
    }
}

void ToolProcessor::releaseAll (Voices& vs, int sample, kf::midi::Buffer& o)
{
    for (int i = 0; i < vs.n; ++i) o.addEvent (kf::midi::Message::noteOff (vs.v[(size_t) i].chan + 1, vs.v[(size_t) i].pitch), sample);
    vs.n = 0;
}

// The notes that start in [from, to), in quarter notes. With `repeat` the
// block repeats every beats from 0 (the song's start), lining up with its
// bars; without, it is played once from 0.
void ToolProcessor::play (Voices& vs, const PlayBlock& b, double from, double to, double spb, int sample0, int numSamples,
                          bool repeat, kf::midi::Buffer& o)
{
    release (vs, from + 1e-9, from, spb, sample0, o);   // anything already due
    const double len = b.beats;
    if (len > 0 && ! b.notes.empty())
    {
        const double k0 = repeat ? std::floor (from / len) : 0;
        const double k1 = repeat ? std::floor (to / len) : 0;
        for (double k = k0; k <= k1; k += 1)
        {
            for (const auto& n : b.notes)
            {
                const double t = k * len + n.start;
                if (t < from) continue;
                if (t >= to) break;
                const int s = sampleAt (t, from, spb, sample0, numSamples);
                for (int i = 0; i < vs.n; ++i)   // the same pitch still sounding is let go first
                    if (vs.v[(size_t) i].pitch == n.pitch && vs.v[(size_t) i].chan == n.chan)
                    {
                        o.addEvent (kf::midi::Message::noteOff (n.chan + 1, n.pitch), s);
                        vs.v[(size_t) i] = vs.v[(size_t) (--vs.n)];
                        break;
                    }
                // On its own channel (Good Idea's drums on 10, decision 0093).
                o.addEvent (kf::midi::Message::noteOn (n.chan + 1, n.pitch, (std::uint8_t) n.vel), s);
                if (vs.n < (int) vs.v.size()) vs.v[(size_t) (vs.n++)] = { n.pitch, t + kf::largest (0.001, n.len), n.chan };
            }
        }
    }
    for (int i = 0; i < vs.n;)   // notes shorter than this buffer end inside it
    {
        if (vs.v[(size_t) i].off < to)
        {
            const int s = sampleAt (vs.v[(size_t) i].off, from, spb, sample0, numSamples);
            o.addEvent (kf::midi::Message::noteOff (vs.v[(size_t) i].chan + 1, vs.v[(size_t) i].pitch), s);
            vs.v[(size_t) i] = vs.v[(size_t) (--vs.n)];
        }
        else ++i;
    }
}

void ToolProcessor::processBlock (kf::audio::Buffer<float>& buffer, kf::midi::Buffer& midi)
{
    const int n = buffer.getNumSamples();
    out.clear();
    for (const auto m : midi) if (m.samplePosition < n) out.addEvent (m.data, m.numBytes, m.samplePosition);   // what comes in still goes on

    double bpm = 120, ppq = 0;
    bool playing = false, hasPpq = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (pos->bpm) bpm = kf::largest (1.0, *pos->bpm);
            playing = pos->playing;
            if (pos->ppq) { ppq = *pos->ppq; hasPpq = true; }
            if (pos->metre)
            {
                songNum = pos->metre->numerator > 0 ? pos->metre->numerator : 4;
                songDen = pos->metre->denominator > 0 ? pos->metre->denominator : 4;
            }
        }
    songTempo = bpm;
    if (hasPpq) songPosition = ppq;
    const double spb = sampleRate * 60.0 / bpm;   // samples per quarter note
    const double span = n / spb;

    const PlayBlock* b = block.take();

    // In time with the song
    if (withSong && playing && hasPpq && b != nullptr)
    {
        const bool jumped = std::abs (ppq - lastSongEnd) > 1e-3;
        if (jumped || b->version != songVersion) releaseAll (songVoices, 0, out);
        songVersion = b->version;
        play (songVoices, *b, ppq, ppq + span, spb, 0, n, true, out);
        lastSongEnd = ppq + span;
    }
    else if (songVoices.n > 0)
    {
        releaseAll (songVoices, 0, out);
        lastSongEnd = -1;
    }

    // Audition: the block once (or round and round) from the top, at the tempo
    if (auditionRequest.exchange (0) != 0)
    {
        releaseAll (auditionVoices, 0, out);
        auditionAt = 0;
    }
    if (auditionOn && b != nullptr)
    {
        const double len = b->beats;
        const double from = auditionAt, to = from + span;
        if (len <= 0) auditionOn = false;
        else if (to < len)
        {
            play (auditionVoices, *b, from, to, spb, 0, n, false, out);
            auditionAt = to;
        }
        else
        {
            const int split = kf::limit (0, n, (int) std::floor ((len - from) * spb));
            play (auditionVoices, *b, from, len, spb, 0, n, false, out);
            releaseAll (auditionVoices, split, out);
            if (loop)
            {
                auditionAt = to - len;
                play (auditionVoices, *b, 0, auditionAt, spb, split, n, false, out);
            }
            else
            {
                auditionOn = false;
                auditionAt = 0;
            }
        }
        auditionShown = auditionAt;
    }
    else if (! auditionOn && auditionVoices.n > 0) releaseAll (auditionVoices, 0, out);

    // What it played, in place of what came in; the audio itself passes through untouched.
    midi.clear();
    for (const auto m : out) midi.addEvent (m.data, m.numBytes, m.samplePosition);
}

// ---- the project ---------------------------------------------------------------------

kf::audio::Processor::Description ToolProcessor::describe() const
{
    Description d;
    d.manufacturer = "Kalibre";
    d.identifier = kf::String ("tool:") + kf::String (spec.id);
    d.category = "MIDI Effect";
    d.descriptiveName = spec.name;
    return d;
}

std::vector<std::uint8_t> ToolProcessor::getState() const
{
    kf::ValueTree root ("KalibreTool");
    root.setProperty ("tool", spec.id, nullptr);
    root.setProperty ("editorWidth", editorWidth, nullptr);
    root.setProperty ("editorHeight", editorHeight, nullptr);
    kf::ValueTree e ("ext");
    for (auto& kv : extState())
    {
        kf::ValueTree item ("item");
        item.setProperty ("key", kv.first, nullptr);
        item.setProperty ("value", kv.second, nullptr);
        e.addChild (item, -1, nullptr);
    }
    root.addChild (e, -1, nullptr);
    const auto bytes = root.toBytes();
    return { bytes.begin(), bytes.end() };
}

void ToolProcessor::setState (const std::uint8_t* data, std::size_t size)
{
    const auto root = kf::ValueTree::readFromData (data, size);
    if (! root.hasType ("KalibreTool")) return;
    editorWidth = root.getProperty ("editorWidth", 0);
    editorHeight = root.getProperty ("editorHeight", 0);
    std::map<kf::String, kf::String> keep;
    for (const auto& item : root.getChildWithName ("ext"))
        keep[item.getProperty ("key").toString()] = item.getProperty ("value").toString();
    withSong = keep["kalibre/withSong"] == "1";
    // The script reads its settings when it starts, so it starts again.
    auto restart = [this, keep] {
        current.reset();               // its atexit saves the old settings...
        {
            const kf::ScopedLock sl (extLock);
            ext = keep;                // ...which the loaded ones replace
        }
        current = std::make_unique<ToolSession> (*this);
    };
    if (kf::messages::isThisTheMessageThread()) restart();
    else kf::messages::post (restart);
}

// Draws ImGui's triangles on Kalibre's own canvas. ImGui's own smoothing is
// off, so every shape is flat-coloured triangles (drawn as one path per run of
// a colour, so the outline is smoothed and no seams show between them) and
// text is quads cut from the font atlas, each drawn in its colour (0197
// layer 2; JUCE's drawImageTransformed with its alpha before).
namespace
{
// A glyph cut from the atlas in one colour (its alpha times the colour's),
// made once a glyph and colour: as JUCE's getClippedImage drawn with its alpha.
struct Tinted
{
    kf::draw::Image atlas;                   // whose (kept, so it's still the same one)
    uint64_t atlasId = 0;                    // its pixels' number (new when they change)
    std::vector<uint8_t> alpha;              // its alpha, row by row
    std::map<std::tuple<uint32_t, int, int, int, int>, kf::draw::PictureRef> glyphs;

    const kf::draw::PictureRef& of (const kf::draw::Image& from, uint32_t argb, kf::draw::IntRect src)
    {
        if (!(from == atlas) || (atlas.get() != nullptr && atlas.get()->id != atlasId)) {
            atlas = from;
            atlasId = from.get() != nullptr ? from.get()->id : 0;
            glyphs.clear();
            const auto& px = from.get()->pixels;
            alpha.resize(px.size());
            for (size_t i = 0; i < px.size(); ++i) alpha[i] = (uint8_t)(px[i] >> 24);
        }
        if (glyphs.size() > 4096) glyphs.clear();
        auto& p = glyphs[{argb, src.getX(), src.getY(), src.getWidth(), src.getHeight()}];
        if (p == nullptr) {
            src = src.getIntersection({0, 0, atlas.getWidth(), atlas.getHeight()});
            auto made = kf::draw::Picture::make(std::max(1, src.getWidth()), std::max(1, src.getHeight()));
            const uint32_t ca = argb >> 24, cr = (argb >> 16) & 255, cg = (argb >> 8) & 255, cb = argb & 255;
            for (int y = 0; y < src.getHeight(); ++y)
                for (int x = 0; x < src.getWidth(); ++x) {
                    const uint32_t a = alpha[(size_t)(src.getY() + y) * (size_t)atlas.getWidth() + (size_t)(src.getX() + x)] * ca / 255;
                    made->pixels[(size_t)y * (size_t)made->width + (size_t)x] =   // premultiplied, as pictures are
                        (a << 24) | ((cr * a / 255) << 16) | ((cg * a / 255) << 8) | (cb * a / 255);
                }
            p = std::move(made);
        }
        return p;
    }
};
} // namespace

void drawImGui(kf::draw::Canvas &g, ImDrawData *dd, const kf::draw::Image &atlas, bool keepGolds)
{
    if (!dd || !atlas.isValid()) return;
    static Tinted tinted;   // the message thread's
    const ImVec2 white = ImGui::GetIO().Fonts->TexUvWhitePixel;
    const float aw = (float)atlas.getWidth(), ah = (float)atlas.getHeight();
    // The tool's own colours in the theme now (theme::deviceColour).
    auto colour = [keepGolds](ImU32 c) {
        const auto its = kf::draw::Colour::fromRGBA((uint8_t)(c & 255), (uint8_t)((c >> 8) & 255),
                                                    (uint8_t)((c >> 16) & 255), (uint8_t)((c >> 24) & 255));
        return (keepGolds ? theme::deviceColourKeepingGolds(its) : theme::deviceColour(its)).getARGB();
    };
    for (int l = 0; l < dd->CmdListsCount; ++l) {
        const ImDrawList *list = dd->CmdLists[l];
        const ImDrawVert *vtx = list->VtxBuffer.Data;
        const ImDrawIdx *idx = list->IdxBuffer.Data;
        for (const ImDrawCmd &cmd : list->CmdBuffer) {
            if (cmd.UserCallback) continue;
            g.save();
            const auto clip = kf::draw::Rect(cmd.ClipRect.x, cmd.ClipRect.y, cmd.ClipRect.z - cmd.ClipRect.x,
                                                     cmd.ClipRect.w - cmd.ClipRect.y).getSmallestIntegerContainer();
            g.clipTo({(float)clip.getX(), (float)clip.getY(), (float)clip.getWidth(), (float)clip.getHeight()});
            kf::draw::Path path;
            ImU32 pathCol = 0;
            auto flush = [&] {
                if (!path.empty()) {
                    g.setColour(kf::draw::Colour(colour(pathCol)));
                    g.fillPath(path);
                    path = {};
                }
            };
            const unsigned end = cmd.IdxOffset + cmd.ElemCount;
            for (unsigned i = cmd.IdxOffset; i + 3 <= end;) {
                const ImDrawVert &a = vtx[cmd.VtxOffset + idx[i]];
                const ImDrawVert &b = vtx[cmd.VtxOffset + idx[i + 1]];
                const ImDrawVert &c = vtx[cmd.VtxOffset + idx[i + 2]];
                bool solid = a.uv.x == white.x && a.uv.y == white.y && b.uv.x == white.x &&
                             b.uv.y == white.y && c.uv.x == white.x && c.uv.y == white.y;
                if (solid) {
                    if (a.col != pathCol) { flush(); pathCol = a.col; }
                    path.moveTo(a.pos.x, a.pos.y);
                    path.lineTo(b.pos.x, b.pos.y);
                    path.lineTo(c.pos.x, c.pos.y);
                    path.close();
                    i += 3;
                    continue;
                }
                // A glyph: ImGui draws it as two triangles, top-left, top-right,
                // bottom-right first, so the first one spans the whole rectangle.
                flush();
                i += 6;
                float x0 = std::min({a.pos.x, b.pos.x, c.pos.x}), x1 = std::max({a.pos.x, b.pos.x, c.pos.x});
                float y0 = std::min({a.pos.y, b.pos.y, c.pos.y}), y1 = std::max({a.pos.y, b.pos.y, c.pos.y});
                float u0 = std::min({a.uv.x, b.uv.x, c.uv.x}), u1 = std::max({a.uv.x, b.uv.x, c.uv.x});
                float v0 = std::min({a.uv.y, b.uv.y, c.uv.y}), v1 = std::max({a.uv.y, b.uv.y, c.uv.y});
                const kf::draw::IntRect src((int)std::lround(u0 * aw), (int)std::lround(v0 * ah),
                                               (int)std::lround((u1 - u0) * aw), (int)std::lround((v1 - v0) * ah));
                if (src.isEmpty() || x1 <= x0 || y1 <= y0) continue;
                g.drawPicture(tinted.of(atlas, colour(a.col), src), {x0, y0, x1 - x0, y1 - y0}, 1.0f);
            }
            flush();
            g.restore();
        }
    }
}

// ImGui's key for one of Kalibre's own key codes, for the keys a window needs.
static ImGuiKey imguiKey(const kf::ui::Key &k)
{
    using K = kf::ui::Key;
    const int c = k.code();
    if (c == K::tab) return ImGuiKey_Tab;
    if (c == K::enter) return ImGuiKey_Enter;
    if (c == K::escape) return ImGuiKey_Escape;
    if (c == K::space) return ImGuiKey_Space;
    if (c == K::backspace) return ImGuiKey_Backspace;
    if (c == K::deleteForward) return ImGuiKey_Delete;
    if (c == K::left) return ImGuiKey_LeftArrow;
    if (c == K::right) return ImGuiKey_RightArrow;
    if (c == K::up) return ImGuiKey_UpArrow;
    if (c == K::down) return ImGuiKey_DownArrow;
    if (c == K::home) return ImGuiKey_Home;
    if (c == K::end) return ImGuiKey_End;
    if (c == K::pageUp) return ImGuiKey_PageUp;
    if (c == K::pageDown) return ImGuiKey_PageDown;
    if (c == K::numberPadAdd) return ImGuiKey_KeypadAdd;
    if (c == K::numberPadSubtract) return ImGuiKey_KeypadSubtract;
    if (c >= '0' && c <= '9') return (ImGuiKey)(ImGuiKey_0 + (c - '0'));
    if (c >= 'A' && c <= 'Z') return (ImGuiKey)(ImGuiKey_A + (c - 'A'));
    if (c >= 'a' && c <= 'z') return (ImGuiKey)(ImGuiKey_A + (c - 'a'));
    if (c == '=' || c == '+') return ImGuiKey_Equal;
    if (c == '-' || c == '_') return ImGuiKey_Minus;
    return ImGuiKey_None;
}

// The script's ImGui, drawn each frame, the mouse and keys handed to it.
// Kalibre's own view (kf::ui, 0197 layer 2).
class ImGuiView : public kf::ui::View, private kf::Timer {
public:
    explicit ImGuiView(ToolProcessor &p) : m_proc(p)
    {
        describe(kf::ui::Role::none, "Tool");
        setWantsKeyboardFocus(true);
        startTimerHz(30);
    }

    void paint(kf::draw::Canvas &g) override
    {
        g.setColour(kf::draw::Colour(theme::ground.getARGB()));
        g.fillAll();
        if (ToolSession *s = m_proc.session()) drawImGui(g, s->drawData(), s->atlas(), m_proc.spec.keepsGolds);
        m_passing.paint(g);
    }

    void resized() override
    {
        m_proc.editorWidth = getWidth();
        m_proc.editorHeight = getHeight();
    }

    // ---- input, handed to the script's ImGui ----
    void mouseMove(const kf::ui::Mouse &e) override { pos(e); }
    void mouseEnter(const kf::ui::Mouse &e) override { pos(e); }
    void mouseExit(const kf::ui::Mouse &) override
    {
        if (ToolSession *s = m_proc.session()) s->mouseMove(-FLT_MAX, -FLT_MAX);
    }
    void mouseDown(const kf::ui::Mouse &e) override
    {
        grabKeyboardFocus();
        m_passing.pressed(e.position);
        pos(e);
        if (ToolSession *s = m_proc.session()) s->mouseButton(button(e), true);
    }
    void mouseDrag(const kf::ui::Mouse &e) override { m_passing.dragged(e.position); pos(e); }
    void mouseUp(const kf::ui::Mouse &e) override
    {
        m_passing.released();
        pos(e);
        if (ToolSession *s = m_proc.session()) s->mouseButton(button(e), false);
    }
    void mouseWheel(const kf::ui::Mouse &e, const kf::ui::Wheel &w) override
    {
        pos(e);
        if (ToolSession *s = m_proc.session()) s->mouseWheel(w.deltaX * 5, w.deltaY * 5);
    }
    bool keyPressed(const kf::ui::Key &k) override
    {
        ToolSession *s = m_proc.session();
        if (!s) return false;
        // A Command key (Ctrl elsewhere) with nothing being typed in is the
        // host's: Command-W closes the window holding it, as it does each of
        // Kalibre's own (the UAT of 16 December: Battle Pass kept it).
        if (k.modifiers().isCommandDown() && !s->typing()) return false;
        modifiers(s, k.modifiers());
        ImGuiKey key = imguiKey(k);
        if (key != ImGuiKey_None) {
            s->key(key, true);
            s->key(key, false);
        }
        const char32_t c = k.character();
        if (c >= 32 && !k.modifiers().isCommandDown() && !k.modifiers().isCtrlDown())
            s->character((char32_t)c);
        // Space with nothing focused is left to the host (play/stop)
        if (key == ImGuiKey_Space && !s->wantsKeyboard()) return false;
        return true;
    }
    void focusGained() override { if (ToolSession *s = m_proc.session()) s->focus(true); }
    void focusLost() override { if (ToolSession *s = m_proc.session()) s->focus(false); }

private:
    void timerCallback() override
    {
        // Nothing to draw for a window not on screen; and a frame that cost
        // more than a few milliseconds waits that much longer before the next,
        // so several tools never hold the message thread (the UAT, a Debug build).
        if (!isShowing()) return;
        const double now = kf::time::msCounterHiRes();
        if (now < m_nextFrameAt) return;
        if (ToolSession *s = m_proc.session()) {
            // The keys held as they change, as JUCE's modifierKeysChanged told it.
            modifiers(s, kf::ui::modifiersNow());
            s->frame((float)getWidth(), (float)getHeight(), pixelScale());
            m_passing.newFrame();
            repaint();
            const double cost = kf::time::msCounterHiRes() - now;
            m_nextFrameAt = cost > 8.0 ? now + cost * 3.0 : 0.0;
        }
    }
    void modifiers(ToolSession *s, kf::ui::Modifiers m)
    {
        if (m.withoutButtons() == m_mods) return;
        m_mods = m.withoutButtons();
        s->modifiers(m);
    }
    theme::Passing m_passing { *this };   // a click's change fades in (0207)
    double m_nextFrameAt = 0;
    kf::ui::Modifiers m_mods { -1 };
    void pos(const kf::ui::Mouse &e)
    {
        if (ToolSession *s = m_proc.session()) {
            modifiers(s, e.mods);
            s->mouseMove(e.position.x, e.position.y);
        }
    }
    static int button(const kf::ui::Mouse &e)
    {
        if (e.mods.isRightButtonDown() || e.mods.isPopupMenu()) return 1;
        if (e.mods.isMiddleButtonDown()) return 2;
        return 0;
    }

    ToolProcessor &m_proc;
};

// The device's window: the view, filling it.
class Editor : public DevicePanel {
public:
    // `held` is the tool as the engine holds it (its DeviceInstance), `p` the tool itself.
    Editor(DeviceInstance& held, ToolProcessor &p) : DevicePanel (held), view(p)
    {
        // read the remembered size first: setting the limits resizes the
        // editor, and resized() records whatever size that is
        int w = p.editorWidth > 0 ? p.editorWidth : 860;
        int h = p.editorHeight > 0 ? p.editorHeight : 700;
        add (view);
        setResizable(true, true);
        ToolSession *s = p.session();
        int minW = s && s->minWidth() > 0 ? (int)s->minWidth() : 320;
        int minH = s && s->minHeight() > 0 ? (int)s->minHeight() : 240;
        setResizeLimits(kf::largest (320, minW), kf::largest (240, minH), 4096, 4096);
        setSize(w, h);
    }
    void resized() override { view.setBounds (localBounds()); }

    ImGuiView view;   // Kalibre's own view (0197)
};

DevicePanel* makeToolEditor (DeviceInstance& held, ToolProcessor& p) { return new Editor (held, p); }
std::unique_ptr<kf::ui::View> ToolProcessor::createView() { return std::make_unique<ImGuiView> (*this); }

} // namespace tools
} // namespace kal

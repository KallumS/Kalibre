// The tests' film on Windows (0199 layer 7, piece 6): an AVI of plain pictures, no
// encoder needed, that Media Foundation (Kalibre's film) and DirectShow (JUCE's) both
// read. Each second one colour, as the Mac's .mov (TestOwnLeftoversMac.mm).
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace kaltest
{
namespace
{
struct Out
{
    std::vector<uint8_t> bytes;
    void u32 (uint32_t v) { for (int i = 0; i < 4; ++i) bytes.push_back ((uint8_t) (v >> (8 * i))); }
    void u16 (uint16_t v) { bytes.push_back ((uint8_t) v); bytes.push_back ((uint8_t) (v >> 8)); }
    void tag (const char* t) { for (int i = 0; i < 4; ++i) bytes.push_back ((uint8_t) t[i]); }
    size_t open (const char* kind, const char* name = nullptr)   // a RIFF or LIST: its size filled in by close
    {
        tag (kind);
        const size_t at = bytes.size();
        u32 (0);
        if (name != nullptr) tag (name);
        return at;
    }
    void close (size_t at)
    {
        const auto n = (uint32_t) (bytes.size() - at - 4);
        for (int i = 0; i < 4; ++i) bytes[at + (size_t) i] = (uint8_t) (n >> (8 * i));
    }
};
} // namespace

bool makeTestFilm (const std::string& path, int seconds, int framesPerSecond, int width, int height, const std::vector<uint32_t>& colours)
{
    const int frames = seconds * framesPerSecond;
    const uint32_t rowBytes = (uint32_t) ((width * 3 + 3) & ~3), frameBytes = rowBytes * (uint32_t) height;
    Out o;
    const auto riff = o.open ("RIFF", "AVI ");
    const auto hdrl = o.open ("LIST", "hdrl");
    o.tag ("avih"); o.u32 (56);
    o.u32 ((uint32_t) (1000000 / framesPerSecond));   // microseconds a frame
    o.u32 (frameBytes * (uint32_t) framesPerSecond);
    o.u32 (0);
    o.u32 (0x10);                                     // AVIF_HASINDEX
    o.u32 ((uint32_t) frames);
    o.u32 (0);
    o.u32 (1);                                        // one stream
    o.u32 (frameBytes);
    o.u32 ((uint32_t) width); o.u32 ((uint32_t) height);
    for (int i = 0; i < 4; ++i) o.u32 (0);
    const auto strl = o.open ("LIST", "strl");
    o.tag ("strh"); o.u32 (56);
    o.tag ("vids"); o.tag ("DIB ");
    o.u32 (0); o.u16 (0); o.u16 (0); o.u32 (0);
    o.u32 (1); o.u32 ((uint32_t) framesPerSecond);   // scale, rate
    o.u32 (0); o.u32 ((uint32_t) frames);
    o.u32 (frameBytes); o.u32 (0xffffffff); o.u32 (0);
    o.u16 (0); o.u16 (0); o.u16 ((uint16_t) width); o.u16 ((uint16_t) height);
    o.tag ("strf"); o.u32 (40);
    o.u32 (40); o.u32 ((uint32_t) width); o.u32 ((uint32_t) height);   // bottom row first
    o.u16 (1); o.u16 (24); o.u32 (0); o.u32 (frameBytes);
    o.u32 (0); o.u32 (0); o.u32 (0); o.u32 (0);
    o.close (strl);
    o.close (hdrl);
    const auto movi = o.open ("LIST", "movi");
    const size_t moviData = movi + 4;   // offsets count from the 'movi' tag
    std::vector<std::pair<uint32_t, uint32_t>> index;
    for (int f = 0; f < frames; ++f)
    {
        const uint32_t c = colours[(size_t) (f / framesPerSecond) % colours.size()];
        index.push_back ({ (uint32_t) (o.bytes.size() - moviData), frameBytes });
        o.tag ("00db"); o.u32 (frameBytes);
        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                o.bytes.push_back ((uint8_t) c); o.bytes.push_back ((uint8_t) (c >> 8)); o.bytes.push_back ((uint8_t) (c >> 16));   // B, G, R
            }
            for (uint32_t pad = (uint32_t) width * 3; pad < rowBytes; ++pad) o.bytes.push_back (0);
        }
    }
    o.close (movi);
    o.tag ("idx1"); o.u32 ((uint32_t) index.size() * 16);
    for (auto [at, size] : index) { o.tag ("00db"); o.u32 (0x10); o.u32 (at); o.u32 (size); }   // each a key frame
    o.close (riff);
    std::FILE* file = std::fopen (path.c_str(), "wb");
    if (file == nullptr) return false;
    const bool written = std::fwrite (o.bytes.data(), 1, o.bytes.size(), file) == o.bytes.size();
    std::fclose (file);
    return written;
}
} // namespace kaltest

// Kalibre's own MP3 encoder (0200): shine's (https://github.com/toots/shine, commit
// ab5e352, LGPL-2.0, used under its section 3 as GPL; Kalibre's is the GPL v3), written
// again step for step, its names kept where they help to follow it, so what it
// writes is shine's byte for byte (Tests/App/TestOwnAudioFiles.cpp, "Kalibre's own
// MP3 encoder"). The sums are shine's, in its order, to the last bit: its 32-bit
// fixed point (a product's top 32 or 31 bits), and its few doubles, made once at the
// start (its tables) or per frame (the padding, the energies), written as shine writes
// them, so a compiler fuses or rounds them as it did shine's. Where shine reads past
// an array or would add up past 32 bits, what it does there is noted and done the same.
// Copyright of the code it follows: shine's authors (Gabriel Bouvigne, Pierre Everett,
// Romain Beauxis and others; see Kalibre's notices).
#include "Mp3Encoder.h"
#include "Mp3EncoderTables.h"
#include "Mp3Hearing.h"

#include <algorithm>
#include <array>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace kf::audio
{
namespace
{
namespace t = mp3tables;

constexpr int granuleSize = 576, sbLimit = 32, hanSize = 512, maxChannels = 2, maxGranules = 2;
constexpr int bufferSize = 4096;
// shine's own constants (theirs, not the exact values: the tables are made from these).
constexpr double PI = 3.14159265358979, PI36 = 0.087266462599717, PI64 = 0.049087385212, LN2 = 0.69314718;
constexpr int SFB_LMAX = 22, en_tot_krit = 10, en_dif_krit = 100, en_scfsi_band_krit = 10, xm_scfsi_band_krit = 10;
constexpr int MPEG_I = 3, MPEG_II = 2, MPEG_25 = 0;

// shine's multiplies (mult_noarch_gcc.h): a product's top bits.
inline std::int32_t mul (std::int32_t a, std::int32_t b) { return (std::int32_t) (((std::int64_t) a * (std::int64_t) b) >> 32); }
inline std::int32_t mulr (std::int64_t a, std::int32_t b) { return (std::int32_t) ((a * (std::int64_t) b + 0x80000000LL) >> 32); }
inline std::int32_t mulsr (std::int32_t a, std::int32_t b) { return (std::int32_t) (((std::int64_t) a * (std::int64_t) b + 0x40000000LL) >> 31); }
// A sum in 32 bits, as shine's `+=` on int32_t wraps on every compiler it's built with.
inline std::int32_t add (std::int32_t a, std::int32_t b) { return (std::int32_t) ((std::uint32_t) a + (std::uint32_t) b); }
inline std::int32_t negated (std::int32_t a) { return (std::int32_t) (0u - (std::uint32_t) a); }
// cmuls: a complex product, each part's top 31 bits.
inline void cmuls (std::int32_t& dre, std::int32_t& dim, std::int32_t are, std::int32_t aim, std::int32_t bre, std::int32_t bim)
{
    const auto tre = (std::int32_t) (((std::int64_t) are * (std::int64_t) bre - (std::int64_t) aim * (std::int64_t) bim) >> 31);
    dim = (std::int32_t) (((std::int64_t) are * (std::int64_t) bim + (std::int64_t) aim * (std::int64_t) bre) >> 31);
    dre = tre;
}

struct GrInfo
{
    unsigned part2_3_length = 0, big_values = 0, count1 = 0, global_gain = 0, scalefac_compress = 0;
    unsigned table_select[3] {};
    unsigned region0_count = 0, region1_count = 0, preflag = 0, scalefac_scale = 0, count1table_select = 0;
    unsigned part2_length = 0, sfb_lmax = 0, address1 = 0, address2 = 0, address3 = 0;
    int quantizerStepSize = 0;
    unsigned slen[4] {};
};
} // namespace

struct Mp3Encoder::State
{
    struct { int channels = 0, samplerate = 0; } wave;
    struct
    {
        int version = 0, layer = 0, granules_per_frame = 0, mode = 0, bitr = 0, emph = 0, padding = 0;
        int bits_per_frame = 0, bits_per_slot = 0;
        double frac_slots_per_frame = 0, slot_lag = 0;
        int whole_slots_per_frame = 0, bitrate_index = 0, samplerate_index = 0, crc = 0, ext = 0, mode_ext = 0;
        int copyright = 0, original = 0;
    } mpeg;
    struct
    {
        std::vector<std::uint8_t> data;
        int data_position = 0;
        std::uint32_t cache = 0;
        int cache_bits = 32;
    } bs;
    struct
    {
        unsigned private_bits = 0;
        int resvDrain = 0;
        unsigned scfsi[maxChannels][4] {};
        GrInfo tt[maxGranules][maxChannels] {};   // shine's gr[gr].ch[ch].tt
    } side_info;
    int sideinfo_len = 0, mean_bits = 0;
    struct { std::int32_t l[maxGranules][maxChannels][22]; std::int32_t s[maxGranules][maxChannels][13][3]; } scalefactor {};
    const std::int16_t* buffer[maxChannels] {};
    int l3_enc[maxChannels][maxGranules][granuleSize] {};
    std::int32_t l3_sb_sample[maxChannels][maxGranules + 1][18][sbLimit] {};
    std::int32_t mdct_freq[maxChannels][maxGranules][granuleSize] {};
    int ResvSize = 0, ResvMax = 0;
    bool whole = false;   // every byte given at the end, not as shine
    int gain = 210;   // what a quantiser's step of 0 is, as the decoder's told it
    struct
    {
        std::int32_t* xr = nullptr;
        std::int32_t xrsq[granuleSize] {}, xrabs[granuleSize] {};
        std::int32_t xrmax = 0;
        std::int32_t en_tot[maxGranules] {}, en[maxGranules][21] {}, xm[maxGranules][21] {}, xrmaxl[maxGranules] {};
        double steptab[128] {};
        // steptabi (2**(-x/4), 128) and int2idx (x**(3/4), 10000) one after the other, as in
        // shine's struct: its inner loop can ask for a step past the first's end, and reads
        // the second there (int2idx[0], 0).
        std::int32_t steptabiAndInt2idx[128 + 10000] {};
        std::int32_t* steptabi() { return steptabiAndInt2idx; }
        std::int32_t* int2idx() { return steptabiAndInt2idx + 128; }
    } l3loop;
    struct { std::int32_t cos_l[18][36] {}; } mdct;
    struct { int off[maxChannels] {}; std::int32_t fl[sbLimit][64] {}; std::int32_t x[maxChannels][hanSize] {}; } subband;
};

namespace
{
using State = Mp3Encoder::State;

//==============================================================================
// bitstream.c
void putbits (State& c, unsigned int val, unsigned int N)
{
    // Nothing to write (shine shifts by 32 here, a 0 by its sums: the same)
    if (N == 0) return;
    auto& bs = c.bs;
    if (bs.cache_bits > (int) N)
    {
        bs.cache_bits -= (int) N;
        bs.cache |= val << bs.cache_bits;
    }
    else
    {
        if (bs.data_position + (int) sizeof (std::uint32_t) >= (int) bs.data.size())
            bs.data.resize (bs.data.size() + bs.data.size() / 2);
        N -= (unsigned) bs.cache_bits;
        bs.cache |= val >> N;
        const std::uint32_t v = bs.cache;   // big-endian, as shine's SWAB32 on a little-endian machine
        const std::uint8_t b[4] { (std::uint8_t) (v >> 24), (std::uint8_t) (v >> 16), (std::uint8_t) (v >> 8), (std::uint8_t) v };
        std::memcpy (bs.data.data() + bs.data_position, b, 4);
        bs.data_position += 4;
        bs.cache_bits = 32 - (int) N;
        if (N != 0) bs.cache = val << bs.cache_bits;
        else bs.cache = 0;
    }
}
int bitsCount (const State& c) { return c.bs.data_position * 8 + 32 - c.bs.cache_bits; }

//==============================================================================
// layer3.c's look-ups
int mpegVersionOf (int samplerate_index)
{
    if (samplerate_index < 3) return MPEG_I;
    if (samplerate_index < 6) return MPEG_II;
    return MPEG_25;
}
int samplerateIndex (int freq)
{
    for (int i = 0; i < 9; ++i)
        if (freq == t::sampleRates[i]) return i;
    return -1;
}
int bitrateIndex (int bitr, int mpeg_version)
{
    for (int i = 0; i < 16; ++i)
        if (bitr == t::bitRates[i][mpeg_version]) return i;
    return -1;
}

//==============================================================================
// l3subband.c
void subbandInitialise (State& c)
{
    for (int i = maxChannels; i--;)
    {
        c.subband.off[i] = 0;
        std::memset (c.subband.x[i], 0, sizeof (c.subband.x[i]));
    }
    for (int i = sbLimit; i--;)
        for (int j = 64; j--;)
        {
            double filter;
            if ((filter = 1e9 * std::cos ((double) ((2 * i + 1) * (16 - j) * PI64))) >= 0)
                std::modf (filter + 0.5, &filter);
            else
                std::modf (filter - 0.5, &filter);
            c.subband.fl[i][j] = (std::int32_t) (filter * (0x7fffffff * 1e-9));
        }
}

void windowFilterSubband (const std::int16_t** buffer, std::int32_t s[sbLimit], int ch, State& c, int stride)
{
    std::int32_t y[64];
    const std::int16_t* ptr = *buffer;
    auto& sb = c.subband;
    // the 32 oldest samples replaced by 32 new ones
    for (int i = 32; i--;)
    {
        sb.x[ch][i + sb.off[ch]] = (std::int32_t) ((std::uint32_t) (std::int32_t) *ptr << 16);
        ptr += stride;
    }
    *buffer = ptr;
    for (int i = 64; i--;)
    {
        std::int32_t v = mul (sb.x[ch][(sb.off[ch] + i + (0 << 6)) & (hanSize - 1)], t::window[i + (0 << 6)]);
        for (int k = 1; k < 8; ++k)
            v = add (v, mul (sb.x[ch][(sb.off[ch] + i + (k << 6)) & (hanSize - 1)], t::window[i + (k << 6)]));
        y[i] = v;
    }
    sb.off[ch] = (sb.off[ch] + 480) & (hanSize - 1);
    for (int i = sbLimit; i--;)
    {
        std::int32_t v = mul (sb.fl[i][63], y[63]);
        for (int j = 63; j; j -= 7)
            for (int k = 1; k <= 7; ++k)
                v = add (v, mul (sb.fl[i][j - k], y[j - k]));
        s[i] = v;
    }
}

//==============================================================================
// l3mdct.c
std::int32_t mdctCA (double coef) { return (std::int32_t) (coef / std::sqrt (1.0 + (coef * coef)) * 0x7fffffff); }
std::int32_t mdctCS (double coef) { return (std::int32_t) (1.0 / std::sqrt (1.0 + (coef * coef)) * 0x7fffffff); }
constexpr double aliasCoefficients[8] { -0.6, -0.535, -0.33, -0.185, -0.095, -0.041, -0.0142, -0.0037 };

// Shine's MDCT gives 9/8 of what the standard's decoder turns back into the same sound:
// 8/9 here, once, makes an MP3 as loud as what it's made from (UAT 22 December). And a quarter,
// told to the decoder in each granule's gain: a loud low tone's one number filled all 32 bits and
// went round to the other end, as noise (UAT 23 December).
constexpr double headroom = 0.25;
constexpr int headroomGain = 8;   // in its steps of 2^(1/4)
void mdctInitialise (State& c, bool asShine)
{
    const double level = asShine ? 1.0 : 8.0 / 9.0 * headroom;
    c.gain = 210 + (asShine ? 0 : headroomGain);
    for (int m = 18; m--;)
        for (int k = 36; k--;)
            c.mdct.cos_l[m][k] = (std::int32_t) (std::sin (PI36 * (k + 0.5)) * std::cos ((PI / 72) * (2 * k + 19) * (2 * m + 1)) * level * 0x7fffffff);
}

void mdctSub (State& c, int stride)
{
    std::int32_t mdct_in[36];
    std::int32_t cs[8], ca[8];
    for (int i = 0; i < 8; ++i) { cs[i] = mdctCS (aliasCoefficients[i]); ca[i] = mdctCA (aliasCoefficients[i]); }
    for (int ch = c.wave.channels; ch--;)
    {
        for (int gr = 0; gr < c.mpeg.granules_per_frame; gr++)
        {
            auto* mdct_enc = (std::int32_t (*)[18]) c.mdct_freq[ch][gr];
            // polyphase filtering
            for (int k = 0; k < 18; k += 2)
            {
                windowFilterSubband (&c.buffer[ch], &c.l3_sb_sample[ch][gr + 1][k][0], ch, c, stride);
                windowFilterSubband (&c.buffer[ch], &c.l3_sb_sample[ch][gr + 1][k + 1][0], ch, c, stride);
                // the analysis filter's inversion undone (every odd band of every odd k)
                for (int band = 1; band < 32; band += 2)
                    c.l3_sb_sample[ch][gr + 1][k + 1][band] = negated (c.l3_sb_sample[ch][gr + 1][k + 1][band]);
            }
            // the MDCT of the 18 last subband samples and the 18 new ones
            for (int band = 0; band < 32; band++)
            {
                for (int k = 18; k--;)
                {
                    mdct_in[k] = c.l3_sb_sample[ch][gr][k][band];
                    mdct_in[k + 18] = c.l3_sb_sample[ch][gr + 1][k][band];
                }
                for (int k = 18; k--;)
                {
                    std::int32_t vm = mul (mdct_in[35], c.mdct.cos_l[k][35]);
                    for (int j = 35; j; j -= 7)
                        for (int n = 1; n <= 7; ++n)
                            vm = add (vm, mul (mdct_in[j - n], c.mdct.cos_l[k][j - n]));
                    mdct_enc[band][k] = vm;
                }
                // the aliasing butterfly
                if (band != 0)
                    for (int i = 0; i < 8; ++i)
                        cmuls (mdct_enc[band][i], mdct_enc[band - 1][17 - i], mdct_enc[band][i], mdct_enc[band - 1][17 - i], cs[i], ca[i]);
            }
        }
        // the last granule's subband samples kept for the next call
        std::memcpy (c.l3_sb_sample[ch][0], c.l3_sb_sample[ch][c.mpeg.granules_per_frame], sizeof (c.l3_sb_sample[0][0]));
    }
}

//==============================================================================
// reservoir.c
int maxReservoirBits (State& c)
{
    int mean_bits = c.mean_bits;
    mean_bits /= c.wave.channels;
    int max_bits = mean_bits;
    if (max_bits > 4095) max_bits = 4095;
    if (! c.ResvMax) return max_bits;
    // shine's reservoir is never given room (ResvMax stays 0), so it ends above; the rest
    // of shine_max_reservoir_bits, which uses its psychoacoustic entropy (always 0), never runs.
    return max_bits;
}
void resvAdjust (GrInfo& gi, State& c) { c.ResvSize += (c.mean_bits / c.wave.channels) - (int) gi.part2_3_length; }
void resvFrameEnd (State& c)
{
    auto& l3_side = c.side_info;
    const int ancillary_pad = 0;
    // just in case mean_bits is odd
    if ((c.wave.channels == 2) && (c.mean_bits & 1)) c.ResvSize += 1;
    int over_bits = c.ResvSize - c.ResvMax;
    if (over_bits < 0) over_bits = 0;
    c.ResvSize -= over_bits;
    int stuffingBits = over_bits + ancillary_pad;
    // byte aligned
    if ((over_bits = c.ResvSize % 8))
    {
        stuffingBits += over_bits;
        c.ResvSize -= over_bits;
    }
    if (stuffingBits)
    {
        // plan a: all into the first granule
        auto& gi = l3_side.tt[0][0];
        if ((int) gi.part2_3_length + stuffingBits < 4095)
            gi.part2_3_length += (unsigned) stuffingBits;
        else
        {
            // plan b: spread through the granules
            for (int gr = 0; gr < c.mpeg.granules_per_frame; gr++)
                for (int ch = 0; ch < c.wave.channels; ch++)
                {
                    auto& g = l3_side.tt[gr][ch];
                    if (! stuffingBits) break;
                    const int extraBits = 4095 - (int) g.part2_3_length;
                    const int bitsThisGr = extraBits < stuffingBits ? extraBits : stuffingBits;
                    g.part2_3_length += (unsigned) bitsThisGr;
                    stuffingBits -= bitsThisGr;
                }
            l3_side.resvDrain = stuffingBits;
        }
    }
}

//==============================================================================
// l3loop.c
void loopInitialise (State& c)
{
    for (int i = 128; i--;)
    {
        c.l3loop.steptab[i] = std::pow (2.0, (double) (127 - i) / 4);
        if ((c.l3loop.steptab[i] * 2) > 0x7fffffff)
            c.l3loop.steptabi()[i] = 0x7fffffff;
        else
            c.l3loop.steptabi()[i] = (std::int32_t) ((c.l3loop.steptab[i] * 2) + 0.5);
    }
    for (int i = 10000; i--;)
        c.l3loop.int2idx()[i] = (int) (std::sqrt (std::sqrt ((double) i) * (double) i) - 0.0946 + 0.5);
}

// The largest value quantised; ix as quantised.
int quantize (int ix[granuleSize], int stepsize, State& c)
{
    int max;
    // steptabi[stepsize + 127], read on into int2idx as shine's does past its end
    const std::int32_t scalei = c.l3loop.steptabiAndInt2idx[stepsize + 127];
    if ((mulr (c.l3loop.xrmax, scalei)) > 165140)   // 8192**(4/3)
        max = 16384;   // the step's too small: no point going on
    else
    {
        max = 0;
        for (int i = 0; i < granuleSize; i++)
        {
            // labs, of a long: 64 bits on the Mac and Linux, so the most negative sample's is positive
            const int ln = mulr (std::llabs ((long long) c.l3loop.xr[i]), scalei);
            if (ln < 10000)
                ix[i] = c.l3loop.int2idx()[ln];
            else
            {
                const double scale = c.l3loop.steptab[stepsize + 127];
                const double dbl = ((double) c.l3loop.xrabs[i]) * scale * 4.656612875e-10;
                ix[i] = (int) std::sqrt (std::sqrt (dbl) * dbl);
            }
            if (max < ix[i]) max = ix[i];
        }
    }
    return max;
}

int ixMax (const int ix[granuleSize], unsigned begin, unsigned end)
{
    int max = 0;
    for (unsigned i = begin; i < end; i++)
        if (max < ix[i]) max = ix[i];
    return max;
}

void calcRunlen (const int ix[granuleSize], GrInfo& cod_info)
{
    int i;
    for (i = granuleSize; i > 1; i -= 2)
        if (! ix[i - 1] && ! ix[i - 2]) {}
        else break;
    cod_info.count1 = 0;
    for (; i > 3; i -= 4)
        if (ix[i - 1] <= 1 && ix[i - 2] <= 1 && ix[i - 3] <= 1 && ix[i - 4] <= 1)
            cod_info.count1++;
        else
            break;
    cod_info.big_values = (unsigned) (i >> 1);
}

int count1Bitcount (const int ix[granuleSize], GrInfo& cod_info)
{
    int sum0 = 0, sum1 = 0;
    unsigned k = 0;
    for (int i = (int) (cod_info.big_values << 1); k < cod_info.count1; i += 4, k++)
    {
        const int v = ix[i], w = ix[i + 1], x = ix[i + 2], y = ix[i + 3];
        const int p = v + (w << 1) + (x << 2) + (y << 3);
        int signbits = 0;
        if (v != 0) signbits++;
        if (w != 0) signbits++;
        if (x != 0) signbits++;
        if (y != 0) signbits++;
        sum0 += signbits;
        sum1 += signbits;
        sum0 += t::huffman[32].hlen[p];
        sum1 += t::huffman[33].hlen[p];
    }
    if (sum0 < sum1) { cod_info.count1table_select = 0; return sum0; }
    cod_info.count1table_select = 1;
    return sum1;
}

void subdivide (GrInfo& cod_info, const State& c)
{
    static constexpr struct { unsigned region0_count, region1_count; } subdv_table[23] = {
        { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 1 }, { 1, 2 }, { 2, 2 }, { 2, 3 }, { 2, 3 },
        { 3, 4 }, { 3, 4 }, { 3, 4 }, { 4, 5 }, { 4, 5 }, { 4, 6 }, { 5, 6 }, { 5, 6 }, { 5, 7 }, { 6, 7 }, { 6, 7 },
    };
    if (! cod_info.big_values)
    {
        // no big values; the addresses are left as they were, as shine leaves them
        cod_info.region0_count = 0;
        cod_info.region1_count = 0;
    }
    else
    {
        const int* scalefac_band_long = &t::scaleFactorBands[c.mpeg.samplerate_index][0];
        const int bigvalues_region = 2 * (int) cod_info.big_values;
        int scfb_anz = 0;
        while (scalefac_band_long[scfb_anz] < bigvalues_region) scfb_anz++;
        unsigned thiscount;
        for (thiscount = subdv_table[scfb_anz].region0_count; thiscount; thiscount--)
            if (scalefac_band_long[thiscount + 1] <= bigvalues_region) break;
        cod_info.region0_count = thiscount;
        cod_info.address1 = (unsigned) scalefac_band_long[thiscount + 1];
        scalefac_band_long += cod_info.region0_count + 1;
        for (thiscount = subdv_table[scfb_anz].region1_count; thiscount; thiscount--)
            if (scalefac_band_long[thiscount + 1] <= bigvalues_region) break;
        cod_info.region1_count = thiscount;
        cod_info.address2 = (unsigned) scalefac_band_long[thiscount + 1];
        cod_info.address3 = (unsigned) bigvalues_region;
    }
}

int countBit (const int ix[granuleSize], unsigned start, unsigned end, unsigned table)
{
    if (! table) return 0;
    const auto& h = t::huffman[table];
    int sum = 0;
    const unsigned ylen = h.ylen, linbits = h.linbits;
    if (table > 15)
    {
        for (unsigned i = start; i < end; i += 2)
        {
            int x = ix[i], y = ix[i + 1];
            if (x > 14) { x = 15; sum += (int) linbits; }
            if (y > 14) { y = 15; sum += (int) linbits; }
            sum += h.hlen[((unsigned) x * ylen) + (unsigned) y];
            if (x) sum++;
            if (y) sum++;
        }
    }
    else
    {
        for (unsigned i = start; i < end; i += 2)
        {
            const int x = ix[i], y = ix[i + 1];
            sum += h.hlen[((unsigned) x * ylen) + (unsigned) y];
            if (x != 0) sum++;
            if (y != 0) sum++;
        }
    }
    return sum;
}

int newChooseTable (const int ix[granuleSize], unsigned begin, unsigned end)
{
    int max = ixMax (ix, begin, end);
    if (! max) return 0;
    int choice[2] { 0, 0 }, sum[2] { 0, 0 };
    if (max < 15)
    {
        // the tables with no linbits: as shine, the highest below 14 that's big enough
        for (int i = 14; i--;)
            if ((int) t::huffman[i].xlen > max) { choice[0] = i; break; }
        sum[0] = countBit (ix, begin, end, (unsigned) choice[0]);
        switch (choice[0])
        {
            case 2: sum[1] = countBit (ix, begin, end, 3); if (sum[1] <= sum[0]) choice[0] = 3; break;
            case 5: sum[1] = countBit (ix, begin, end, 6); if (sum[1] <= sum[0]) choice[0] = 6; break;
            case 7:
                sum[1] = countBit (ix, begin, end, 8);
                if (sum[1] <= sum[0]) { choice[0] = 8; sum[0] = sum[1]; }
                sum[1] = countBit (ix, begin, end, 9);
                if (sum[1] <= sum[0]) choice[0] = 9;
                break;
            case 10:
                sum[1] = countBit (ix, begin, end, 11);
                if (sum[1] <= sum[0]) { choice[0] = 11; sum[0] = sum[1]; }
                sum[1] = countBit (ix, begin, end, 12);
                if (sum[1] <= sum[0]) choice[0] = 12;
                break;
            case 13: sum[1] = countBit (ix, begin, end, 15); if (sum[1] <= sum[0]) choice[0] = 15; break;
            default: break;
        }
    }
    else
    {
        // the tables with linbits
        max -= 15;
        for (int i = 15; i < 24; i++)
            if ((int) t::huffman[i].linmax >= max) { choice[0] = i; break; }
        for (int i = 24; i < 32; i++)
            if ((int) t::huffman[i].linmax >= max) { choice[1] = i; break; }
        sum[0] = countBit (ix, begin, end, (unsigned) choice[0]);
        sum[1] = countBit (ix, begin, end, (unsigned) choice[1]);
        if (sum[1] < sum[0]) choice[0] = choice[1];
    }
    return choice[0];
}

void bigvTabSelect (const int ix[granuleSize], GrInfo& cod_info)
{
    cod_info.table_select[0] = 0;
    cod_info.table_select[1] = 0;
    cod_info.table_select[2] = 0;
    if (cod_info.address1 > 0) cod_info.table_select[0] = (unsigned) newChooseTable (ix, 0, cod_info.address1);
    if (cod_info.address2 > cod_info.address1) cod_info.table_select[1] = (unsigned) newChooseTable (ix, cod_info.address1, cod_info.address2);
    if (cod_info.big_values << 1 > cod_info.address2) cod_info.table_select[2] = (unsigned) newChooseTable (ix, cod_info.address2, cod_info.big_values << 1);
}

int bigvBitcount (const int ix[granuleSize], const GrInfo& gi)
{
    int bits = 0;
    unsigned table;
    if ((table = gi.table_select[0])) bits += countBit (ix, 0, gi.address1, table);
    if ((table = gi.table_select[1])) bits += countBit (ix, gi.address1, gi.address2, table);
    if ((table = gi.table_select[2])) bits += countBit (ix, gi.address2, gi.address3, table);
    return bits;
}

int binSearchStepSize (int desired_rate, int ix[granuleSize], GrInfo& cod_info, State& c)
{
    int bit, next = -120, count = 120;
    do
    {
        const int half = count / 2;
        if (quantize (ix, next + half, c) > 8192)
            bit = 100000;
        else
        {
            calcRunlen (ix, cod_info);
            bit = count1Bitcount (ix, cod_info);
            subdivide (cod_info, c);
            bigvTabSelect (ix, cod_info);
            bit += bigvBitcount (ix, cod_info);
        }
        if (bit < desired_rate) count = half;
        else { next += half; count -= half; }
    } while (count > 1);
    return next;
}

int part2Length (int gr, int ch, const State& c)
{
    const auto& gi = c.side_info.tt[gr][ch];
    int bits = 0;
    const int slen1 = t::slen1Table[gi.scalefac_compress], slen2 = t::slen2Table[gi.scalefac_compress];
    if (! gr || ! (c.side_info.scfsi[ch][0])) bits += (6 * slen1);
    if (! gr || ! (c.side_info.scfsi[ch][1])) bits += (5 * slen1);
    if (! gr || ! (c.side_info.scfsi[ch][2])) bits += (5 * slen2);
    if (! gr || ! (c.side_info.scfsi[ch][3])) bits += (5 * slen2);
    return bits;
}

int innerLoop (int ix[granuleSize], int max_bits, GrInfo& cod_info, State& c)
{
    int bits;
    if (max_bits < 0) cod_info.quantizerStepSize--;
    do
    {
        while (quantize (ix, ++cod_info.quantizerStepSize, c) > 8192) {}
        calcRunlen (ix, cod_info);
        bits = count1Bitcount (ix, cod_info);
        subdivide (cod_info, c);
        bigvTabSelect (ix, cod_info);
        bits += bigvBitcount (ix, cod_info);
    } while (bits > max_bits);
    return bits;
}

int outerLoop (int max_bits, int ix[granuleSize], int gr, int ch, State& c)
{
    auto& cod_info = c.side_info.tt[gr][ch];
    cod_info.quantizerStepSize = binSearchStepSize (max_bits, ix, cod_info, c);
    cod_info.part2_length = (unsigned) part2Length (gr, ch, c);
    const int huff_bits = max_bits - (int) cod_info.part2_length;
    const int bits = innerLoop (ix, huff_bits, cod_info, c);
    cod_info.part2_3_length = cod_info.part2_length + (unsigned) bits;
    return (int) cod_info.part2_3_length;
}

// calc_scfsi, with no psychoacoustic model: the allowed distortion (xmin) is 0 everywhere.
void calcScfsi (int ch, int gr, State& c)
{
    static constexpr int scfsi_band_long[5] { 0, 6, 11, 16, 21 };
    auto& lp = c.l3loop;
    const int* scalefac_band_long = &t::scaleFactorBands[c.mpeg.samplerate_index][0];
    lp.xrmaxl[gr] = lp.xrmax;
    int temp = 0;
    for (int i = granuleSize; i--;) temp += lp.xrsq[i] >> 10;
    if (temp) lp.en_tot[gr] = (std::int32_t) (std::log ((double) temp * 4.768371584e-7) / LN2);
    else lp.en_tot[gr] = 0;
    for (int sfb = 21; sfb--;)
    {
        const int start = scalefac_band_long[sfb], end = scalefac_band_long[sfb + 1];
        temp = 0;
        for (int i = start; i < end; i++) temp += lp.xrsq[i] >> 10;
        if (temp) lp.en[gr][sfb] = (std::int32_t) (std::log ((double) temp * 4.768371584e-7) / LN2);
        else lp.en[gr][sfb] = 0;
        lp.xm[gr][sfb] = 0;   // log of an allowed distortion that's always 0: 0, as shine takes it
    }
    if (gr == 1)
    {
        int condition = 0;
        for (int gr2 = 2; gr2--;)
        {
            if (lp.xrmaxl[gr2]) condition++;
            condition++;
        }
        if (std::abs (lp.en_tot[0] - lp.en_tot[1]) < en_tot_krit) condition++;
        int tp = 0;
        for (int sfb = 21; sfb--;) tp += std::abs (lp.en[0][sfb] - lp.en[1][sfb]);
        if (tp < en_dif_krit) condition++;
        if (condition == 6)
        {
            for (int scfsi_band = 0; scfsi_band < 4; scfsi_band++)
            {
                int sum0 = 0, sum1 = 0;
                c.side_info.scfsi[ch][scfsi_band] = 0;
                for (int sfb = scfsi_band_long[scfsi_band]; sfb < scfsi_band_long[scfsi_band + 1]; sfb++)
                {
                    sum0 += std::abs (lp.en[0][sfb] - lp.en[1][sfb]);
                    sum1 += std::abs (lp.xm[0][sfb] - lp.xm[1][sfb]);
                }
                c.side_info.scfsi[ch][scfsi_band] = (sum0 < en_scfsi_band_krit && sum1 < xm_scfsi_band_krit) ? 1u : 0u;
            }
        }
        else
            for (int scfsi_band = 0; scfsi_band < 4; scfsi_band++) c.side_info.scfsi[ch][scfsi_band] = 0;
    }
}

void iterationLoop (State& c)
{
    for (int ch = c.wave.channels; ch--;)
    {
        for (int gr = 0; gr < c.mpeg.granules_per_frame; gr++)
        {
            int* ix = c.l3_enc[ch][gr];
            auto& lp = c.l3loop;
            lp.xr = c.mdct_freq[ch][gr];
            lp.xrmax = 0;
            for (int i = granuleSize; i--;)
            {
                lp.xrsq[i] = mulsr (lp.xr[i], lp.xr[i]);
                lp.xrabs[i] = (std::int32_t) std::llabs ((long long) lp.xr[i]);   // labs, kept to 32 bits
                if (lp.xrabs[i] > lp.xrmax) lp.xrmax = lp.xrabs[i];
            }
            auto& cod_info = c.side_info.tt[gr][ch];
            cod_info.sfb_lmax = SFB_LMAX - 1;
            if (c.mpeg.version == MPEG_I) calcScfsi (ch, gr, c);
            const int max_bits = maxReservoirBits (c);
            std::memset (c.scalefactor.l[gr][ch], 0, sizeof (c.scalefactor.l[gr][ch]));
            std::memset (c.scalefactor.s[gr][ch], 0, sizeof (c.scalefactor.s[gr][ch]));
            for (int i = 4; i--;) cod_info.slen[i] = 0;
            cod_info.part2_3_length = 0;
            cod_info.big_values = 0;
            cod_info.count1 = 0;
            cod_info.scalefac_compress = 0;
            cod_info.table_select[0] = cod_info.table_select[1] = cod_info.table_select[2] = 0;
            cod_info.region0_count = 0;
            cod_info.region1_count = 0;
            cod_info.part2_length = 0;
            cod_info.preflag = 0;
            cod_info.scalefac_scale = 0;
            cod_info.count1table_select = 0;
            // all spectral values zero? (then the step stays as the last granule left it, as shine's)
            if (lp.xrmax) cod_info.part2_3_length = (unsigned) outerLoop (max_bits, ix, gr, ch, c);
            resvAdjust (cod_info, c);
            cod_info.global_gain = (unsigned) (cod_info.quantizerStepSize + c.gain);
        }
    }
    resvFrameEnd (c);
}

//==============================================================================
// l3bitstream.c
unsigned absAndSign (int& x)
{
    if (x > 0) return 0;
    x = -x;
    return 1;
}

void huffmanCoderCount1 (State& c, const t::Huffman& h, int v, int w, int x, int y)
{
    const unsigned signv = absAndSign (v), signw = absAndSign (w), signx = absAndSign (x), signy = absAndSign (y);
    unsigned code = 0;
    int cbits = 0;
    const int p = v + (w << 1) + (x << 2) + (y << 3);
    putbits (c, h.table[p], h.hlen[p]);
    if (v) { code = signv; cbits = 1; }
    if (w) { code = (code << 1) | signw; cbits++; }
    if (x) { code = (code << 1) | signx; cbits++; }
    if (y) { code = (code << 1) | signy; cbits++; }
    putbits (c, code, (unsigned) cbits);
}

void huffmanCode (State& c, int table_select, int x, int y)
{
    int cbits = 0, xbits = 0;
    unsigned code = 0, ext = 0;
    const unsigned signx = absAndSign (x), signy = absAndSign (y);
    const auto& h = t::huffman[table_select];
    const unsigned ylen = h.ylen;
    if (table_select > 15)
    {
        unsigned linbitsx = 0, linbitsy = 0;
        const unsigned linbits = h.linbits;
        if (x > 14) { linbitsx = (unsigned) (x - 15); x = 15; }
        if (y > 14) { linbitsy = (unsigned) (y - 15); y = 15; }
        const unsigned idx = ((unsigned) x * ylen) + (unsigned) y;
        code = h.table[idx];
        cbits = h.hlen[idx];
        if (x > 14) { ext |= linbitsx; xbits += (int) linbits; }
        if (x != 0) { ext <<= 1; ext |= signx; xbits += 1; }
        if (y > 14) { ext <<= linbits; ext |= linbitsy; xbits += (int) linbits; }
        if (y != 0) { ext <<= 1; ext |= signy; xbits += 1; }
        putbits (c, code, (unsigned) cbits);
        putbits (c, ext, (unsigned) xbits);
    }
    else
    {
        const unsigned idx = ((unsigned) x * ylen) + (unsigned) y;
        code = h.table[idx];
        cbits = h.hlen[idx];
        if (x != 0) { code <<= 1; code |= signx; cbits += 1; }
        if (y != 0) { code <<= 1; code |= signy; cbits += 1; }
        putbits (c, code, (unsigned) cbits);
    }
}

void huffmanCodeBits (State& c, const int* ix, const GrInfo& gi)
{
    const int* scalefac = &t::scaleFactorBands[c.mpeg.samplerate_index][0];
    int bits = bitsCount (c);
    // 1: the big values
    const int bigvalues = (int) (gi.big_values << 1);
    unsigned scalefac_index = gi.region0_count + 1;
    const int region1Start = scalefac[scalefac_index];
    scalefac_index += gi.region1_count + 1;
    const int region2Start = scalefac[scalefac_index];
    for (int i = 0; i < bigvalues; i += 2)
    {
        const int idx = (i >= region1Start) + (i >= region2Start);
        const unsigned tableindex = gi.table_select[idx];
        if (tableindex) huffmanCode (c, (int) tableindex, ix[i], ix[i + 1]);
    }
    // 2: the count1 area
    const auto& h = t::huffman[gi.count1table_select + 32];
    const int count1End = bigvalues + (int) (gi.count1 << 2);
    for (int i = bigvalues; i < count1End; i += 4)
        huffmanCoderCount1 (c, h, ix[i], ix[i + 1], ix[i + 2], ix[i + 3]);
    bits = bitsCount (c) - bits;
    bits = (int) gi.part2_3_length - (int) gi.part2_length - bits;
    // Padded with ones. (shine's would loop on, for words to pad by, were there fewer bits
    // than written; never so, as its counts are the bits it writes.)
    if (bits > 0)
    {
        int stuffingWords = bits / 32;
        const int remainingBits = bits % 32;
        while (stuffingWords--) putbits (c, ~0u, 32);
        if (remainingBits) putbits (c, (unsigned) ((1UL << remainingBits) - 1), (unsigned) remainingBits);
    }
}

void encodeSideInfo (State& c)
{
    const auto& si = c.side_info;
    putbits (c, 0x7ff, 11);
    putbits (c, (unsigned) c.mpeg.version, 2);
    putbits (c, (unsigned) c.mpeg.layer, 2);
    putbits (c, ! c.mpeg.crc, 1);
    putbits (c, (unsigned) c.mpeg.bitrate_index, 4);
    putbits (c, (unsigned) (c.mpeg.samplerate_index % 3), 2);
    putbits (c, (unsigned) c.mpeg.padding, 1);
    putbits (c, (unsigned) c.mpeg.ext, 1);
    putbits (c, (unsigned) c.mpeg.mode, 2);
    putbits (c, (unsigned) c.mpeg.mode_ext, 2);
    putbits (c, (unsigned) c.mpeg.copyright, 1);
    putbits (c, (unsigned) c.mpeg.original, 1);
    putbits (c, (unsigned) c.mpeg.emph, 2);
    if (c.mpeg.version == MPEG_I)
    {
        putbits (c, 0, 9);
        putbits (c, si.private_bits, c.wave.channels == 2 ? 3 : 5);
    }
    else
    {
        putbits (c, 0, 8);
        putbits (c, si.private_bits, c.wave.channels == 2 ? 2 : 1);
    }
    if (c.mpeg.version == MPEG_I)
        for (int ch = 0; ch < c.wave.channels; ch++)
            for (int scfsi_band = 0; scfsi_band < 4; scfsi_band++) putbits (c, si.scfsi[ch][scfsi_band], 1);
    for (int gr = 0; gr < c.mpeg.granules_per_frame; gr++)
        for (int ch = 0; ch < c.wave.channels; ch++)
        {
            const auto& gi = si.tt[gr][ch];
            putbits (c, gi.part2_3_length, 12);
            putbits (c, gi.big_values, 9);
            putbits (c, gi.global_gain, 8);
            putbits (c, gi.scalefac_compress, c.mpeg.version == MPEG_I ? 4 : 9);
            putbits (c, 0, 1);
            for (int region = 0; region < 3; region++) putbits (c, gi.table_select[region], 5);
            putbits (c, gi.region0_count, 4);
            putbits (c, gi.region1_count, 3);
            if (c.mpeg.version == MPEG_I) putbits (c, gi.preflag, 1);
            putbits (c, gi.scalefac_scale, 1);
            putbits (c, gi.count1table_select, 1);
        }
}

void encodeMainData (State& c)
{
    const auto& si = c.side_info;
    for (int gr = 0; gr < c.mpeg.granules_per_frame; gr++)
        for (int ch = 0; ch < c.wave.channels; ch++)
        {
            const auto& gi = si.tt[gr][ch];
            const unsigned slen1 = (unsigned) t::slen1Table[gi.scalefac_compress], slen2 = (unsigned) t::slen2Table[gi.scalefac_compress];
            const int* ix = &c.l3_enc[ch][gr][0];
            if (gr == 0 || si.scfsi[ch][0] == 0) for (int sfb = 0; sfb < 6; sfb++) putbits (c, (unsigned) c.scalefactor.l[gr][ch][sfb], slen1);
            if (gr == 0 || si.scfsi[ch][1] == 0) for (int sfb = 6; sfb < 11; sfb++) putbits (c, (unsigned) c.scalefactor.l[gr][ch][sfb], slen1);
            if (gr == 0 || si.scfsi[ch][2] == 0) for (int sfb = 11; sfb < 16; sfb++) putbits (c, (unsigned) c.scalefactor.l[gr][ch][sfb], slen2);
            if (gr == 0 || si.scfsi[ch][3] == 0) for (int sfb = 16; sfb < 21; sfb++) putbits (c, (unsigned) c.scalefactor.l[gr][ch][sfb], slen2);
            huffmanCodeBits (c, ix, gi);
        }
}

void formatBitstream (State& c)
{
    for (int ch = 0; ch < c.wave.channels; ch++)
        for (int gr = 0; gr < c.mpeg.granules_per_frame; gr++)
        {
            int* pi = &c.l3_enc[ch][gr][0];
            const std::int32_t* pr = &c.mdct_freq[ch][gr][0];
            for (int i = 0; i < granuleSize; i++)
                if ((pr[i] < 0) && (pi[i] > 0)) pi[i] = -pi[i];
        }
    encodeSideInfo (c);
    encodeMainData (c);
}
} // namespace

//==============================================================================
int Mp3Encoder::mpegVersion (int sampleRate, int kbps)
{
    const int samplerate_index = samplerateIndex (sampleRate);
    if (samplerate_index < 0) return -1;
    const int mpeg_version = mpegVersionOf (samplerate_index);
    if (bitrateIndex (kbps, mpeg_version) < 0) return -1;
    return mpeg_version;
}

Mp3Encoder::Mp3Encoder (const Settings& s)
{
    if (mpegVersion (s.sampleRate, s.kbps) < 0 || (s.channels != 1 && s.channels != 2)) return;
    stereo = s.channels == 2;
    if (! s.asShine && mpegVersion (s.sampleRate, s.kbps) == MPEG_I)
    {
        hearing = std::make_unique<Mp3Hearing> (s.channels, s.sampleRate, s.kbps,
                                                (std::uint8_t) (((unsigned) (s.channels == 1 ? Mode::mono : s.mode) << 6) | (s.copyright ? 8u : 0u) | (s.original ? 4u : 0u) | (unsigned) s.emphasis));
        return;
    }
    auto c = std::make_unique<State>();
    subbandInitialise (*c);
    mdctInitialise (*c, s.asShine);
    loopInitialise (*c);
    c->wave.channels = s.channels;
    c->wave.samplerate = s.sampleRate;
    c->mpeg.mode = (int) s.mode;
    c->mpeg.bitr = s.kbps;
    c->mpeg.emph = (int) s.emphasis;
    c->mpeg.copyright = s.copyright ? 1 : 0;
    c->mpeg.original = s.original ? 1 : 0;
    c->ResvMax = 0;
    c->ResvSize = 0;
    c->mpeg.layer = 1;   // LAYER_III
    c->mpeg.crc = 0;
    c->mpeg.ext = 0;
    c->mpeg.mode_ext = 0;
    c->mpeg.bits_per_slot = 8;
    c->mpeg.samplerate_index = samplerateIndex (c->wave.samplerate);
    c->mpeg.version = mpegVersionOf (c->mpeg.samplerate_index);
    c->mpeg.bitrate_index = bitrateIndex (c->mpeg.bitr, c->mpeg.version);
    static constexpr int granules_per_frame[4] { 1, -1, 1, 2 };
    c->mpeg.granules_per_frame = granules_per_frame[c->mpeg.version];
    // the average number of slots a frame
    const double avg_slots_per_frame = ((double) c->mpeg.granules_per_frame * granuleSize / ((double) c->wave.samplerate))
                                     * (1000 * (double) c->mpeg.bitr / (double) c->mpeg.bits_per_slot);
    c->mpeg.whole_slots_per_frame = (int) avg_slots_per_frame;
    c->mpeg.frac_slots_per_frame = avg_slots_per_frame - (double) c->mpeg.whole_slots_per_frame;
    if (! s.asShine)
    {
        // In whole numbers: 32 kHz at 192 kbps is 864 bytes a frame, which came out as 863
        // and a fraction, and the frames a byte short.
        const long long bytesBySecond = (long long) c->mpeg.granules_per_frame * granuleSize * 1000 * c->mpeg.bitr / c->mpeg.bits_per_slot;
        c->mpeg.whole_slots_per_frame = (int) (bytesBySecond / c->wave.samplerate);
        c->mpeg.frac_slots_per_frame = (double) (bytesBySecond % c->wave.samplerate) / c->wave.samplerate;
    }
    c->whole = ! s.asShine;
    c->mpeg.slot_lag = -c->mpeg.frac_slots_per_frame;
    if (c->mpeg.frac_slots_per_frame == 0) c->mpeg.padding = 0;
    c->bs.data.assign (bufferSize, 0);
    c->bs.data_position = 0;
    c->bs.cache = 0;
    c->bs.cache_bits = 32;
    c->side_info = {};
    if (c->mpeg.granules_per_frame == 2) c->sideinfo_len = 8 * ((c->wave.channels == 1) ? 4 + 17 : 4 + 32);   // MPEG 1
    else c->sideinfo_len = 8 * ((c->wave.channels == 1) ? 4 + 9 : 4 + 17);                                    // MPEG 2
    state = std::move (c);
}

Mp3Encoder::~Mp3Encoder() = default;

int Mp3Encoder::samplesPerPass() const { return hearing != nullptr ? Mp3Hearing::frame : state != nullptr ? state->mpeg.granules_per_frame * granuleSize : 0; }

std::span<const std::uint8_t> Mp3Encoder::encodePass (int stride)
{
    auto& c = *state;
    if (c.mpeg.frac_slots_per_frame != 0)
    {
        c.mpeg.padding = (c.mpeg.slot_lag <= (c.mpeg.frac_slots_per_frame - 1.0));
        c.mpeg.slot_lag += (c.mpeg.padding - c.mpeg.frac_slots_per_frame);
    }
    c.mpeg.bits_per_frame = 8 * (c.mpeg.whole_slots_per_frame + c.mpeg.padding);
    c.mean_bits = (c.mpeg.bits_per_frame - c.sideinfo_len) / c.mpeg.granules_per_frame;
    mdctSub (c, stride);
    iterationLoop (c);
    formatBitstream (c);
    const int written = c.bs.data_position;
    c.bs.data_position = 0;
    return { c.bs.data.data(), (size_t) written };
}

std::span<const std::uint8_t> Mp3Encoder::encode (const float* const* channels)
{
    if (hearing != nullptr) return hearing->encode (channels);
    if (state == nullptr) return {};
    std::array<std::array<std::int16_t, maxGranules * granuleSize>, maxChannels> whole {};
    for (int ch = 0; ch < state->wave.channels; ++ch)
        for (int i = 0; i < samplesPerPass(); ++i) whole[(size_t) ch][(size_t) i] = (std::int16_t) std::lround (std::clamp (channels[ch][i], -1.0f, 1.0f) * 32767.0f);
    const std::int16_t* const both[] { whole[0].data(), whole[1].data() };
    return encode (both);
}

// Shine's 16 bits for the way that hears, one channel after `stride` others.
static std::span<const std::uint8_t> heard (Mp3Hearing& h, const std::int16_t* left, const std::int16_t* right, int stride)
{
    std::array<std::array<float, Mp3Hearing::frame>, 2> x {};
    for (size_t i = 0; i < x[0].size(); ++i)
    {
        x[0][i] = (float) left[(size_t) stride * i] / 32767.0f;
        if (right != nullptr) x[1][i] = (float) right[(size_t) stride * i] / 32767.0f;
    }
    const float* const both[] { x[0].data(), x[1].data() };
    return h.encode (both);
}

std::span<const std::uint8_t> Mp3Encoder::encode (const std::int16_t* const* channels)
{
    if (hearing != nullptr) return heard (*hearing, channels[0], stereo ? channels[1] : nullptr, 1);
    if (state == nullptr) return {};
    state->buffer[0] = channels[0];
    if (state->wave.channels == 2) state->buffer[1] = channels[1];
    return encodePass (1);
}

std::span<const std::uint8_t> Mp3Encoder::encodeInterleaved (const std::int16_t* samples)
{
    if (hearing != nullptr) return heard (*hearing, samples, stereo ? samples + 1 : nullptr, stereo ? 2 : 1);
    if (state == nullptr) return {};
    state->buffer[0] = samples;
    if (state->wave.channels == 2) state->buffer[1] = samples + 1;
    return encodePass (state->wave.channels);
}

std::span<const std::uint8_t> Mp3Encoder::flush()
{
    if (hearing != nullptr) return hearing->flush();
    if (state == nullptr) return {};
    if (state->whole)
        // The whole bytes still in the cache too: without them the last frame was short by up to three.
        for (auto& bs = state->bs; bs.cache_bits <= 24; bs.cache_bits += 8, bs.cache <<= 8)
        {
            if (bs.data_position >= (int) bs.data.size()) bs.data.resize (bs.data.size() + 8);
            bs.data[(size_t) bs.data_position++] = (std::uint8_t) (bs.cache >> 24);
        }
    const int written = state->bs.data_position;
    state->bs.data_position = 0;
    return { state->bs.data.data(), (size_t) written };
}
} // namespace kf::audio

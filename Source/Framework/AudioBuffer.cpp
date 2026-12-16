// kf::audio::Buffer's sums (decision 0199, layer 3): the same samples as JUCE's
// FloatVectorOperations on each system. On the Mac, the Mac's own vector maths
// (vDSP, as JUCE uses there); elsewhere a step at a time, a multiply and an add
// never fused into one (as JUCE's SSE does them): CMake builds this file with
// fused multiply-adds off.
#include "AudioBuffer.h"

#if defined (__APPLE__)
 #include <Accelerate/Accelerate.h>
#endif

namespace kf::audio::vec
{
#if defined (__APPLE__)
void clear (float* d, int n)                                      { vDSP_vclr (d, 1, (vDSP_Length) n); }
void clear (double* d, int n)                                     { vDSP_vclrD (d, 1, (vDSP_Length) n); }
void multiply (float* d, float m, int n)                          { vDSP_vsmul (d, 1, &m, d, 1, (vDSP_Length) n); }
void multiply (double* d, double m, int n)                        { vDSP_vsmulD (d, 1, &m, d, 1, (vDSP_Length) n); }
void copyWithMultiply (float* d, const float* s, float m, int n)  { vDSP_vsmul (s, 1, &m, d, 1, (vDSP_Length) n); }
void copyWithMultiply (double* d, const double* s, double m, int n) { vDSP_vsmulD (s, 1, &m, d, 1, (vDSP_Length) n); }
void addWithMultiply (float* d, const float* s, float m, int n)   { vDSP_vsma (s, 1, &m, d, 1, d, 1, (vDSP_Length) n); }
void add (float* d, const float* s, int n)                        { vDSP_vadd (d, 1, s, 1, d, 1, (vDSP_Length) n); }
void add (double* d, const double* s, int n)                      { vDSP_vaddD (d, 1, s, 1, d, 1, (vDSP_Length) n); }
void addWithMultiply (double* d, const double* s, double m, int n) { vDSP_vsmaD (s, 1, &m, d, 1, d, 1, (vDSP_Length) n); }
#else
template <typename T> static void clearT (T* d, int n)                         { if (n > 0) std::memset (d, 0, (std::size_t) n * sizeof (T)); }
template <typename T> static void multiplyT (T* d, T m, int n)                 { for (int i = 0; i < n; ++i) d[i] = d[i] * m; }
template <typename T> static void copyWithMultiplyT (T* d, const T* s, T m, int n) { for (int i = 0; i < n; ++i) d[i] = s[i] * m; }
template <typename T> static void addWithMultiplyT (T* d, const T* s, T m, int n)
{
    for (int i = 0; i < n; ++i)
    {
        const T product = s[i] * m;   // rounded, then added: never one fused step
        d[i] = d[i] + product;
    }
}
void clear (float* d, int n)                                      { clearT (d, n); }
void clear (double* d, int n)                                     { clearT (d, n); }
void multiply (float* d, float m, int n)                          { multiplyT (d, m, n); }
void multiply (double* d, double m, int n)                        { multiplyT (d, m, n); }
void copyWithMultiply (float* d, const float* s, float m, int n)  { copyWithMultiplyT (d, s, m, n); }
void copyWithMultiply (double* d, const double* s, double m, int n) { copyWithMultiplyT (d, s, m, n); }
void addWithMultiply (float* d, const float* s, float m, int n)   { addWithMultiplyT (d, s, m, n); }
void add (float* d, const float* s, int n)                        { for (int i = 0; i < n; ++i) d[i] = d[i] + s[i]; }
void add (double* d, const double* s, int n)                      { for (int i = 0; i < n; ++i) d[i] = d[i] + s[i]; }
void addWithMultiply (double* d, const double* s, double m, int n) { addWithMultiplyT (d, s, m, n); }
#endif
void copy (float* d, const float* s, int n)                       { if (n > 0) std::memcpy (d, s, (std::size_t) n * sizeof (float)); }
void copy (double* d, const double* s, int n)                     { if (n > 0) std::memcpy (d, s, (std::size_t) n * sizeof (double)); }
} // namespace kf::audio::vec

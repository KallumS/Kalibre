/*
    kf::audio::ScopedNoDenormals - numbers too small to matter treated as 0
    while sound is worked out, Kalibre's own (stage 6, decision 0199, layer 7,
    piece 5a). docs/framework/envelope.md (with the envelope and the other
    sound helpers).

    JUCE's ScopedNoDenormals: on Intel and AMD the SSE control register's
    flush-to-zero and denormals-are-zero bits (0x8040), on Arm the FPCR's FZ
    bit (1 << 24) (Windows on Arm: _control87's denormal bits), set while it
    lives and put back as they were after. Very small numbers otherwise make
    the processor slow (a reverb's tail fading out). The register is read and
    set as JUCE does, so inside one the register holds what it holds inside
    JUCE's (proved in Tests/App/TestOwnSoundTypes.cpp).

    No JUCE. The audio thread's: no allocation, no lock.
*/

#pragma once

#include <cstdint>

#if defined (_MSC_VER)
 #include <float.h>
 #if defined (_M_X64) || defined (_M_IX86)
  #include <immintrin.h>
 #endif
#elif defined (__x86_64__) || defined (__i386__)
 #include <immintrin.h>
#endif

namespace kf::audio
{

inline std::intptr_t getFpStatusRegister() noexcept
{
    std::intptr_t fpsr = 0;
   #if defined (__x86_64__) || defined (__i386__) || defined (_M_X64) || defined (_M_IX86)
    fpsr = static_cast<std::intptr_t> (_mm_getcsr());
   #elif defined (_MSC_VER) && (defined (_M_ARM64) || defined (_M_ARM))
    fpsr = (std::intptr_t) (_control87 (0, 0) & _MCW_DN);
   #elif defined (__aarch64__)
    asm volatile ("mrs %0, fpcr" : "=r" (fpsr));
   #elif defined (__arm__)
    asm volatile ("vmrs %0, fpscr" : "=r" (fpsr));
   #endif
    return fpsr;
}

inline void setFpStatusRegister ([[maybe_unused]] std::intptr_t fpsr) noexcept
{
   #if defined (__x86_64__) || defined (__i386__) || defined (_M_X64) || defined (_M_IX86)
    volatile auto value = static_cast<std::uint32_t> (fpsr);
    _mm_setcsr (value);
   #elif defined (_MSC_VER) && (defined (_M_ARM64) || defined (_M_ARM))
    _control87 ((unsigned int) fpsr, _MCW_DN);
   #elif defined (__aarch64__)
    asm volatile ("msr fpcr, %0" : : "ri" (fpsr));
   #elif defined (__arm__)
    asm volatile ("vmsr fpscr, %0" : : "ri" (fpsr));
   #endif
}

class ScopedNoDenormals
{
public:
    ScopedNoDenormals() noexcept
    {
       #if defined (__x86_64__) || defined (__i386__) || defined (_M_X64) || defined (_M_IX86)
        const std::intptr_t mask = 0x8040;
       #else
        const std::intptr_t mask = (1 << 24);   // FZ
       #endif
        fpsr = getFpStatusRegister();
        setFpStatusRegister (fpsr | mask);
    }

    ~ScopedNoDenormals() noexcept { setFpStatusRegister (fpsr); }

    ScopedNoDenormals (const ScopedNoDenormals&) = delete;
    ScopedNoDenormals& operator= (const ScopedNoDenormals&) = delete;

private:
    std::intptr_t fpsr = 0;
};

} // namespace kf::audio

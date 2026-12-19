/*
    Which system Kalibre is being built for (0199, layer 7): KF_MAC,
    KF_WINDOWS, KF_LINUX and KF_BSD are 1 on theirs and 0 elsewhere, and
    KF_DEBUG is 1 in a debug build, as JUCE's JUCE_MAC, JUCE_WINDOWS,
    JUCE_LINUX, JUCE_BSD and JUCE_DEBUG were (juce_TargetPlatform.h: the
    same tests of the compiler's own names), so `#if KF_MAC` reads as
    `#if JUCE_MAC` did. No JUCE. docs/framework/built-for.md.
*/
#pragma once

#if defined (_WIN32) || defined (_WIN64)
 #define KF_WINDOWS 1
#elif defined (__APPLE__)
 #define KF_MAC 1
#elif defined (__FreeBSD__) || defined (__OpenBSD__)
 #define KF_BSD 1
#elif defined (LINUX) || defined (__linux__)
 #define KF_LINUX 1
#endif

#ifndef KF_WINDOWS
 #define KF_WINDOWS 0
#endif
#ifndef KF_MAC
 #define KF_MAC 0
#endif
#ifndef KF_LINUX
 #define KF_LINUX 0
#endif
#ifndef KF_BSD
 #define KF_BSD 0
#endif

// A debug build, by JUCE's rules: on the Mac DEBUG or _DEBUG, or no NDEBUG; elsewhere _DEBUG.
#if KF_MAC
 #if defined (DEBUG) || defined (_DEBUG) || ! (defined (NDEBUG) || defined (_NDEBUG))
  #define KF_DEBUG 1
 #endif
#elif defined (_DEBUG)
 #define KF_DEBUG 1
#endif
#ifndef KF_DEBUG
 #define KF_DEBUG 0
#endif

// kf::system (System.h; docs/framework/system.md): each answer read where
// JUCE's SystemStats reads it, worded as JUCE's.

#include "System.h"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #if defined (_M_IX86) || defined (_M_X64)
  #include <intrin.h>
 #endif
#else
 #include <unistd.h>
#endif

#if defined (__APPLE__)
 #include <sys/sysctl.h>
 #include <CoreFoundation/CoreFoundation.h>
#endif

namespace kf::system
{
namespace
{
#if defined (_WIN32)
    std::wstring wide (const String& s)
    {
        const std::string& u = s.toStdString();
        std::wstring w ((std::size_t) MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), nullptr, 0), L'\0');
        MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), w.data(), (int) w.size());
        return w;
    }

    String narrow (const wchar_t* w, int length)
    {
        return String::fromUTF16 (reinterpret_cast<const char16_t*> (w), length);
    }

    RTL_OSVERSIONINFOW versionInfo()
    {
        using RtlGetVersion = LONG (WINAPI*) (PRTL_OSVERSIONINFOW);
        static const auto get = [] () -> RtlGetVersion
        {
            if (auto* module = ::GetModuleHandleW (L"ntdll.dll"))
                return reinterpret_cast<RtlGetVersion> (reinterpret_cast<void*> (::GetProcAddress (module, "RtlGetVersion")));
            return nullptr;
        }();

        RTL_OSVERSIONINFOW info = {};
        info.dwOSVersionInfoSize = sizeof (info);
        if (get == nullptr || get (&info) != 0) info = {};
        return info;
    }
#endif

#if defined (__linux__)
    // JUCE's readPosixConfigFileValue: the last line whose key matches, ignoring case.
    String cpuInfo (const char* key)
    {
        std::ifstream in ("/proc/cpuinfo");
        std::vector<String> lines;
        for (std::string line; std::getline (in, line);) lines.push_back (String (line));

        for (auto i = lines.size(); i-- > 0;)
            if (lines[i].upToFirstOccurrenceOf (":", false, false).trim().equalsIgnoreCase (key))
                return lines[i].fromFirstOccurrenceOf (":", false, false).trim();

        return {};
    }
#endif

    struct Counts { int logical = 0, physical = 0; };

    Counts countCpus()
    {
        Counts c;
       #if defined (__APPLE__)
        int n = 0;  size_t size = sizeof (n);
        if (sysctlbyname ("hw.activecpu", &n, &size, nullptr, 0) >= 0) c.logical = n;   // NSProcessInfo's activeProcessorCount
        n = 0;  size = sizeof (n);
        if (sysctlbyname ("hw.physicalcpu", &n, &size, nullptr, 0) >= 0) c.physical = n;
       #elif defined (_WIN32)
        SYSTEM_INFO info {};
        GetNativeSystemInfo (&info);
        c.logical = (int) info.dwNumberOfProcessors;

        DWORD bytes = 0;
        GetLogicalProcessorInformation (nullptr, &bytes);
        std::vector<SYSTEM_LOGICAL_PROCESSOR_INFORMATION> all (bytes / sizeof (SYSTEM_LOGICAL_PROCESSOR_INFORMATION));
        if (! all.empty() && GetLogicalProcessorInformation (all.data(), &bytes))
            for (const auto& i : all)
                if (i.Relationship == RelationProcessorCore) ++c.physical;
       #else
        c.logical = cpuInfo ("processor").getIntValue() + 1;
        c.physical = cpuInfo ("cpu cores").getIntValue() * (cpuInfo ("physical id").getIntValue() + 1);
       #endif
        if (c.physical <= 0) c.physical = c.logical;
        return c;
    }

    const Counts& counts() { static const Counts c = countCpus(); return c; }
}

String environment (const String& name, const String& otherwise)
{
   #if defined (_WIN32)
    const auto key = wide (name);
    auto length = GetEnvironmentVariableW (key.c_str(), nullptr, 0);
    if (length == 0) return otherwise;
    std::vector<wchar_t> buffer (length);
    length = GetEnvironmentVariableW (key.c_str(), buffer.data(), length);
    return narrow (buffer.data(), (int) length);
   #else
    if (const char* s = std::getenv (name.toRawUTF8()))
        return String (s);
    return otherwise;
   #endif
}

String operatingSystemName()
{
   #if defined (__APPLE__)
    // JUCE's: SystemVersion.plist's ProductVersion.
    String version;
    const char path[] = "/System/Library/CoreServices/SystemVersion.plist";
    if (auto url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) path, (CFIndex) sizeof (path) - 1, false))
    {
        if (auto stream = CFReadStreamCreateWithFile (nullptr, url))
        {
            if (CFReadStreamOpen (stream))
            {
                if (auto list = CFPropertyListCreateWithStream (nullptr, stream, 0, kCFPropertyListImmutable, nullptr, nullptr))
                {
                    if (CFGetTypeID (list) == CFDictionaryGetTypeID())
                        if (auto v = (CFStringRef) CFDictionaryGetValue ((CFDictionaryRef) list, CFSTR ("ProductVersion")))
                            if (CFGetTypeID (v) == CFStringGetTypeID())
                            {
                                char text[64] = {};
                                if (CFStringGetCString (v, text, sizeof (text), kCFStringEncodingUTF8))
                                    version = text;
                            }
                    CFRelease (list);
                }
                CFReadStreamClose (stream);
            }
            CFRelease (stream);
        }
        CFRelease (url);
    }
    return "Mac OSX " + version;
   #elif defined (_WIN32)
    const auto v = versionInfo();
    const auto major = v.dwMajorVersion, minor = v.dwMinorVersion, build = v.dwBuildNumber;
    if (major == 10 && build >= 22000) return "Windows 11";
    if (major == 10)                   return "Windows 10";
    if (major == 6 && minor == 3)      return "Windows 8.1";
    if (major == 6 && minor == 2)      return "Windows 8.0";
    if (major == 6 && minor == 1)      return "Windows 7";
    if (major == 6 && minor == 0)      return "Windows Vista";
    if (major == 5 && minor == 1)      return "Windows XP";
    if (major == 5 && minor == 0)      return "Windows 2000";
    return "Unknown OS";
   #else
    return "Linux";
   #endif
}

String cpuModel()
{
   #if defined (__APPLE__)
    char name[65] = {};
    size_t size = sizeof (name) - 1;
    if (sysctlbyname ("machdep.cpu.brand_string", &name, &size, nullptr, 0) >= 0)
        return String (name);
    return {};
   #elif defined (_WIN32) && (defined (_M_IX86) || defined (_M_X64))
    char name[65] = {};
    int info[4] = {};
    __cpuid (info, (int) 0x80000000);
    if ((unsigned) info[0] < 0x80000004) return {};
    for (int i = 0; i < 3; ++i)
    {
        __cpuid (info, (int) (0x80000002 + i));
        std::memcpy (name + 16 * i, info, sizeof (info));
    }
    return String (name).trim();
   #elif defined (_WIN32)
    static const String model = []
    {
        wchar_t text[256] = {};
        DWORD bytes = sizeof (text) - sizeof (wchar_t);
        String m;
        if (RegGetValueW (HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString",
                          RRF_RT_REG_SZ, nullptr, text, &bytes) == ERROR_SUCCESS)
            m = String (narrow (text, -1)).trim();
        return m.isEmpty() ? String ("Unknown Model") : m;
    }();
    return model;
   #else
    return cpuInfo ("model name");
   #endif
}

String computerName()
{
   #if defined (_WIN32)
    wchar_t text[128] = {};
    DWORD length = (DWORD) (sizeof (text) / sizeof (text[0])) - 1;
    GetComputerNameExW (ComputerNamePhysicalDnsHostname, text, &length);
    return narrow (text, (int) length);
   #else
    char name[256] = {};
    if (gethostname (name, sizeof (name) - 1) == 0)
       #if defined (__APPLE__)
        return String (name).upToLastOccurrenceOf (".local", false, true);
       #else
        return String (name);
       #endif
    return {};
   #endif
}

int numCpus() { return counts().logical; }
int numPhysicalCpus() { return counts().physical; }
} // namespace kf::system

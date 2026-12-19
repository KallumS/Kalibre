#include "PluginApartWorkgroup.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#if KF_MAC
 #include <CoreAudio/CoreAudio.h>
 #include <mach/mach.h>
 #include <os/workgroup.h>
 #include <servers/bootstrap.h>
 #include <unistd.h>

 #include <atomic>
 #include <mutex>
 #include <thread>
 #include <vector>

using namespace juce;

namespace kal::apartworkgroup
{
namespace
{
std::mutex deviceLock;
kf::String deviceName;
std::atomic<uint32> deviceVersion { 1 };

// A name from the system, as JUCE's String::fromCFString reads it: its UTF-8 bytes, whole.
kf::String fromCF (CFStringRef s)
{
    if (s == nullptr) return {};
    const CFRange range = { 0, CFStringGetLength (s) };
    CFIndex bytesNeeded = 0;
    CFStringGetBytes (s, range, kCFStringEncodingUTF8, 0, false, nullptr, 0, &bytesNeeded);
    std::string utf8 ((size_t) bytesNeeded + 1, '\0');
    CFStringGetBytes (s, range, kCFStringEncodingUTF8, 0, false, (UInt8*) utf8.data(), bytesNeeded + 1, nullptr);
    utf8.resize ((size_t) bytesNeeded);
    return kf::String (std::move (utf8));
}

// The audio device of that name's I/O workgroup, in this process (os_release it), or null.
os_workgroup_t workgroupOf (const kf::String& name)
{
    if (name.isEmpty()) return nullptr;
    AudioObjectPropertyAddress a { kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize (kAudioObjectSystemObject, &a, 0, nullptr, &size) != noErr || size == 0) return nullptr;
    std::vector<AudioObjectID> ids (size / sizeof (AudioObjectID));
    if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &a, 0, nullptr, &size, ids.data()) != noErr) return nullptr;
    for (auto id : ids)
    {
        CFStringRef n = nullptr;
        UInt32 s = sizeof (n);
        AudioObjectPropertyAddress na { kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        if (AudioObjectGetPropertyData (id, &na, 0, nullptr, &s, &n) != noErr || n == nullptr) continue;
        const bool same = fromCF (n) == name;
        CFRelease (n);
        if (! same) continue;
        os_workgroup_t wg = nullptr;
        UInt32 ws = sizeof (wg);
        AudioObjectPropertyAddress wa { kAudioDevicePropertyIOThreadOSWorkgroup, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        if (AudioObjectGetPropertyData (id, &wa, 0, nullptr, &ws, &wg) != noErr) return nullptr;
        return wg;
    }
    return nullptr;
}

// Kalibre's own: JUCE plays through a private device of this process's (named for
// its pid), whose workgroup is the one its audio thread is in; else the device named.
os_workgroup_t kalibresWorkgroup()
{
    if (auto wg = workgroupOf ("_JucePrivateAggregateDevice_" + kf::String ((int) getpid()))) return wg;
    std::lock_guard<std::mutex> l (deviceLock);
    return workgroupOf (deviceName);
}

struct Reply
{
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t port;
};

// Kalibre: answers each ask with the workgroup's port, from a thread of its own.
struct Service
{
    kf::String name;
    mach_port_t port = MACH_PORT_NULL;

    Service()
    {
        const kf::String n = "com.kalibre.apart.workgroup." + kf::String ((int) getpid());
        if (bootstrap_check_in (bootstrap_port, n.toRawUTF8(), &port) != KERN_SUCCESS) return;
        name = n;
        std::thread ([p = port]
        {
            for (;;)
            {
                union { mach_msg_header_t h; char bytes[512]; } in {};
                if (mach_msg (&in.h, MACH_RCV_MSG, 0, sizeof (in), p, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL) != KERN_SUCCESS) continue;
                const mach_port_t reply = in.h.msgh_remote_port;
                if (reply == MACH_PORT_NULL) { mach_msg_destroy (&in.h); continue; }
                mach_port_t shared = MACH_PORT_NULL;
                if (auto wg = kalibresWorkgroup())
                {
                    if (os_workgroup_copy_port (wg, &shared) != 0) shared = MACH_PORT_NULL;
                    os_release (wg);
                }
                Reply r {};
                r.header.msgh_bits = MACH_MSGH_BITS_SET (MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0, MACH_MSGH_BITS_COMPLEX);
                r.header.msgh_size = sizeof (r);
                r.header.msgh_remote_port = reply;
                r.body.msgh_descriptor_count = 1;
                r.port.name = shared;
                r.port.disposition = MACH_MSG_TYPE_MOVE_SEND;
                r.port.type = MACH_MSG_PORT_DESCRIPTOR;
                if (mach_msg (&r.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof (r), 0, MACH_PORT_NULL, 1000, MACH_PORT_NULL) != KERN_SUCCESS)
                    mach_msg_destroy (&r.header);
            }
        }).detach();
    }
};

// The helper: every workgroup fetched is kept to the end (a device change or two
// at most), so the playing thread never holds one that's gone.
std::mutex fetchedLock;
std::vector<os_workgroup_t> fetched;
std::atomic<os_workgroup_t> newest { nullptr };
std::atomic<uint32_t> newestVersion { 0 };
} // namespace

void setDevice (const kf::String& name)
{
    std::lock_guard<std::mutex> l (deviceLock);
    deviceName = name;
    deviceVersion.fetch_add (1);
}

uint32 version() { return deviceVersion.load(); }

kf::String serviceName()
{
    static Service service;
    return service.name;
}

bool fetch (const kf::String& service)
{
    if (service.isEmpty()) return false;
    mach_port_t kalibre = MACH_PORT_NULL;
    if (bootstrap_look_up (bootstrap_port, service.toRawUTF8(), &kalibre) != KERN_SUCCESS) return false;
    mach_port_t answer = MACH_PORT_NULL;
    mach_port_allocate (mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &answer);
    union { mach_msg_header_t h; Reply r; char bytes[512]; } m {};
    m.h.msgh_bits = MACH_MSGH_BITS (MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    m.h.msgh_size = sizeof (mach_msg_header_t);
    m.h.msgh_remote_port = kalibre;
    m.h.msgh_local_port = answer;
    const auto kr = mach_msg (&m.h, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                              sizeof (mach_msg_header_t), sizeof (m), answer, 2000, MACH_PORT_NULL);
    mach_port_deallocate (mach_task_self(), kalibre);
    os_workgroup_t wg = nullptr;
    if (kr == KERN_SUCCESS && (m.h.msgh_bits & MACH_MSGH_BITS_COMPLEX) != 0 && m.r.body.msgh_descriptor_count == 1)
    {
        const mach_port_t shared = m.r.port.name;
        if (shared != MACH_PORT_NULL)
        {
            wg = os_workgroup_create_with_port ("Kalibre plug-in helper", shared);
            mach_port_deallocate (mach_task_self(), shared);
        }
    }
    mach_port_mod_refs (mach_task_self(), answer, MACH_PORT_RIGHT_RECEIVE, -1);
    if (wg == nullptr) return false;
    std::lock_guard<std::mutex> l (fetchedLock);
    fetched.push_back (wg);
    newest.store (wg);
    newestVersion.fetch_add (1);
    return true;
}

bool joinNewest()
{
    static thread_local uint32_t seen = 0;
    static thread_local os_workgroup_t joined = nullptr;
    static thread_local os_workgroup_join_token_s token {};
    const uint32_t v = newestVersion.load (std::memory_order_acquire);
    if (v != seen)
    {
        seen = v;
        if (joined != nullptr) { os_workgroup_leave (joined, &token); joined = nullptr; }
        if (auto wg = newest.load(); wg != nullptr && os_workgroup_join (wg, &token) == 0) joined = wg;
    }
    return joined != nullptr;
}

kf::String defaultOutputDevice()
{
    AudioObjectPropertyAddress a { kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    AudioObjectID id = kAudioObjectUnknown;
    UInt32 size = sizeof (id);
    if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &a, 0, nullptr, &size, &id) != noErr || id == kAudioObjectUnknown) return {};
    CFStringRef n = nullptr;
    UInt32 s = sizeof (n);
    AudioObjectPropertyAddress na { kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    if (AudioObjectGetPropertyData (id, &na, 0, nullptr, &s, &n) != noErr || n == nullptr) return {};
    const auto name = fromCF (n);
    CFRelease (n);
    return name;
}
} // namespace kal::apartworkgroup

#else
namespace kal::apartworkgroup
{
void setDevice (const kf::String&) {}
kf::String serviceName() { return {}; }
std::uint32_t version() { return 0; }
bool fetch (const kf::String&) { return false; }
bool joinNewest() { return false; }
kf::String defaultOutputDevice() { return {}; }
} // namespace kal::apartworkgroup
#endif

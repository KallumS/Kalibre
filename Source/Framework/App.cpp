// kf::app (decision 0199, layer 7, piece 7): what every system shares. JUCE's
// JUCEApplicationBase (juce_ApplicationBase.cpp) and the order of its
// MessageManager's posting, step for step; each system's loop is in AppMac.mm,
// AppWin.cpp and AppLinux.cpp. docs/framework/app.md.
#include "App.h"

#include "BuiltFor.h"
#include "Folders.h"

#include <atomic>
#include <cerrno>
#include <string>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

#if KF_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include <fcntl.h>
 #include <unistd.h>
#endif

namespace kf::app
{
namespace
{
std::atomic<Application*> instance { nullptr };
std::atomic<bool> quitting { false };

// The queue every system's loop runs. As JUCE's: a list under a lock, the
// system told once until it has emptied it (Linux's socketSignalled, Windows'
// posted message; the Mac's run-loop source is told every time, as JUCE's is).
struct Queue
{
    std::mutex lock;
    std::vector<std::shared_ptr<detail::Item>> items;
    size_t next = 0;   // items before it have run
    bool signalled = false;
};

Queue& queue()
{
    static auto* q = [] { auto* made = new Queue(); made->items.reserve (1024); return made; }();   // never deleted: a thread may post as the program ends
    return *q;
}

struct FunctionItem final : detail::Item
{
    explicit FunctionItem (std::function<void()> f) : function (std::move (f)) {}
    std::function<void()> function;
    void run() override { if (function) function(); }
};

// One message made once and posted again (an AsyncUpdater's): nothing made each time.
struct Prepared final : messages::Prepared
{
    explicit Prepared (std::function<void()> f) : item (std::make_shared<FunctionItem> (std::move (f))) {}
    std::shared_ptr<FunctionItem> item;
    bool post() override
    {
        if (quitting) return false;
        if (detail::push (item)) system::wake();
        return true;
    }
};

std::atomic<std::thread::id>& messageThread()
{
    static std::atomic<std::thread::id> id {};
    return id;
}

struct SystemLoop final : messages::Loop
{
    bool post (std::function<void()> f) override
    {
        if (quitting) return false;   // as JUCE's MessageBase::post once quit was asked
        if (detail::push (std::make_shared<FunctionItem> (std::move (f)))) system::wake();
        return true;
    }
    bool isMessageThread() override { return messageThread().load() == std::this_thread::get_id(); }
    void runDispatchLoopUntil (int milliseconds) override { system::runFor (milliseconds); }
    std::unique_ptr<messages::Prepared> prepare (std::function<void()> f) override { return std::make_unique<Prepared> (std::move (f)); }
    bool watch (int descriptor, std::function<void (int)> ready) override { return system::watch (descriptor, std::move (ready)); }
    void unwatch (int descriptor) override { system::unwatch (descriptor); }
};

//==============================================================================
// One at a time: a lock on a file in Kalibre's own folder, held for the app's life.
struct Lock
{
    explicit Lock (const File& f)
    {
        f.create();
       #if KF_WINDOWS
        const std::string u = f.getFullPathName().toStdString();
        std::wstring w ((size_t) MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), nullptr, 0), L'\0');
        if (! w.empty()) MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), w.data(), (int) w.size());
        handle = CreateFileW (w.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        held = handle != INVALID_HANDLE_VALUE;
       #else
        descriptor = ::open (f.getFullPathName().toRawUTF8(), O_RDWR);
        if (descriptor < 0) { held = true; return; }   // no file to lock: as JUCE, not a second copy
        struct flock fl {};
        fl.l_whence = SEEK_SET;
        fl.l_type = F_WRLCK;
        for (;;)
        {
            if (fcntl (descriptor, F_SETLK, &fl) >= 0) { held = true; return; }
            if (errno == EINTR) continue;
            if (errno == EBADF || errno == ENOTSUP) { held = true; return; }   // a file system that can't lock
            break;
        }
        ::close (descriptor);
        descriptor = -1;
       #endif
    }
    ~Lock()
    {
       #if KF_WINDOWS
        if (handle != INVALID_HANDLE_VALUE) CloseHandle (handle);
       #else
        if (descriptor >= 0) ::close (descriptor);
       #endif
    }
    bool held = false;
   #if KF_WINDOWS
    HANDLE handle = INVALID_HANDLE_VALUE;
   #else
    int descriptor = -1;
   #endif
};

std::unique_ptr<Lock> held;
String lockName;   // the app's name, the prefix of what a second copy hands on
} // namespace

//==============================================================================
void Application::systemRequestedQuit() { quit(); }
void Application::anotherInstanceStarted (const String&) {}

Application* current() { return instance.load(); }
bool isQuitting() { return quitting.load(); }

void quit()
{
    system::stop();
    quitting = true;
}

String joinedArguments (int argc, const char* argv[])
{
    String s;
    for (int i = 1; i < argc; ++i)
    {
        const String arg = String::fromUTF8 (argv[i]);
        const auto first = arg.trimStart();
        const bool isQuoted = first.startsWith ("\"") || first.startsWith ("'");   // JUCE's isQuotedString
        s += (arg.containsChar (' ') && ! isQuoted ? arg.quoted ('"') : arg) + " ";
    }
    return s.trim();
}

String detail::broadcastName()
{
    // Tied to the lock's file, so two copies with different folders (a test's) never meet.
    return "kf_app_" + String::toHexString (folders::support().getChildFile (lockName + ".lock").getFullPathName().hashCode64());
}

void detail::handOn (const String& message)
{
    auto* app = instance.load();
    if (app != nullptr && message.startsWith (lockName + "/"))
        app->anotherInstanceStarted (message.substring (lockName.length() + 1));
}

//==============================================================================
bool detail::push (std::shared_ptr<Item> item)
{
    auto& q = queue();
    const std::lock_guard<std::mutex> l (q.lock);
    q.items.push_back (std::move (item));
    return ! std::exchange (q.signalled, true);
}

std::shared_ptr<detail::Item> detail::pop (bool* drained)
{
    auto& q = queue();
    const std::lock_guard<std::mutex> l (q.lock);
    if (drained != nullptr) *drained = false;
    if (q.next >= q.items.size())
    {
        if (drained != nullptr) *drained = q.signalled;
        q.signalled = false;
        return nullptr;
    }
    auto item = std::move (q.items[q.next++]);
    if (q.next >= q.items.size())
    {
        q.items.clear();   // keeps its room: nothing made the next time
        q.next = 0;
        if (drained != nullptr) *drained = q.signalled;
        q.signalled = false;
    }
    return item;
}

bool detail::empty()
{
    auto& q = queue();
    const std::lock_guard<std::mutex> l (q.lock);
    return q.next >= q.items.size();
}

void detail::takeAll (std::vector<std::shared_ptr<Item>>& out)
{
    auto& q = queue();
    const std::lock_guard<std::mutex> l (q.lock);
    out.assign (std::make_move_iterator (q.items.begin() + (std::ptrdiff_t) q.next), std::make_move_iterator (q.items.end()));
    q.items.clear();
    q.next = 0;
    q.signalled = false;
}

void detail::runItem (Item& item)
{
    try { item.run(); }
    catch (...) {}   // as JUCE's JUCE_CATCH_EXCEPTION: the loop goes on
}

//==============================================================================
messages::Loop& system::loop()
{
    static auto* l = new SystemLoop();   // never deleted, as JUCE's queue outlives the posts
    return *l;
}

void system::becomeMessageThread() { messageThread() = std::this_thread::get_id(); }

void useSystemLoop (int argc, const char* argv[])
{
    system::becomeMessageThread();
    system::start (argc, argv);
    messages::setLoop (&system::loop());
}

int run (std::function<std::unique_ptr<Application>()> make, int argc, const char* argv[])
{
    useSystemLoop (argc, argv);
    auto app = make();
    instance = app.get();
    lockName = app->getApplicationName();

    // JUCE's initialiseApp: a second copy hands its command line on and ends.
    if (! app->moreThanOneInstanceAllowed())
    {
        held = std::make_unique<Lock> (folders::support().getChildFile (lockName + ".lock"));
        if (! held->held)
        {
            detail::broadcast (lockName + "/" + system::commandLine (argc, argv));
            held.reset();
            instance = nullptr;
            return 0;
        }
    }
    app->initialise (system::commandLine (argc, argv));
    if (! quitting)
    {
        if (held != nullptr) detail::listenForBroadcasts();
        system::runUntilQuit();
    }
    return detail::finish();
}

void detail::forTests (Application* a, const String& name)
{
    instance = a;
    lockName = name;
}

bool detail::lockForTests()
{
    held = std::make_unique<Lock> (folders::support().getChildFile (lockName + ".lock"));
    if (! held->held) held.reset();
    return held != nullptr;
}

void detail::releaseForTests() { held.reset(); }

void detail::unquitForTests()
{
    quitting = false;
    system::unstop();
}

int detail::finish()
{
    static std::atomic<bool> done { false };
    if (done.exchange (true)) return 0;
    if (auto* app = instance.load())
    {
        try { app->shutdown(); } catch (...) {}
    }
    instance = nullptr;
    held.reset();
    return 0;
}
} // namespace kf::app

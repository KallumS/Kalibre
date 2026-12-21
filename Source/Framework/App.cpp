// kf::app (decision 0199, layer 7, piece 7; written again for Kalibre, 0201): what every
// system shares, the queue of what's posted, the app's start and end, and one Kalibre at a
// time. Each system's loop is in AppMac.mm, AppWin.cpp and AppLinux.cpp. docs/framework/app.md.
#include "App.h"

#include "BuiltFor.h"
#include "Folders.h"

#include <atomic>
#include <cerrno>
#include <exception>
#include <mutex>
#include <string>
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
std::atomic<Application*> theApp { nullptr };
std::atomic<bool> quitting { false };

//==============================================================================
// What's posted, in order, under a lock. The system's loop is told when the first goes in,
// and not again until it has taken the queue dry (Linux's byte, Windows' message; the Mac
// tells its run-loop source each time all the same).
class Queue
{
public:
    Queue() { items.reserve (1024); }

    bool push (std::shared_ptr<detail::Item> item)
    {
        const std::lock_guard<std::mutex> l (lock);
        items.push_back (std::move (item));
        return ! std::exchange (told, true);
    }

    std::shared_ptr<detail::Item> pop (bool* drained)
    {
        const std::lock_guard<std::mutex> l (lock);
        std::shared_ptr<detail::Item> item;
        if (next < items.size()) item = std::move (items[next++]);
        const bool dry = next >= items.size();
        if (drained != nullptr) *drained = dry && told;
        if (dry)
        {
            items.clear();   // its room kept: nothing made next time
            next = 0;
            told = false;
        }
        return item;
    }

    bool empty()
    {
        const std::lock_guard<std::mutex> l (lock);
        return next >= items.size();
    }

    void takeAll (std::vector<std::shared_ptr<detail::Item>>& into)
    {
        const std::lock_guard<std::mutex> l (lock);
        into.assign (std::make_move_iterator (items.begin() + (std::ptrdiff_t) next), std::make_move_iterator (items.end()));
        items.clear();
        next = 0;
        told = false;
    }

private:
    std::mutex lock;
    std::vector<std::shared_ptr<detail::Item>> items;
    size_t next = 0;   // those before it have been taken
    bool told = false;
};

Queue& queue()
{
    static auto* const q = new Queue();   // never deleted: a thread may post as the program ends
    return *q;
}

struct Call final : detail::Item
{
    explicit Call (std::function<void()> f) : function (std::move (f)) {}
    void run() override
    {
        if (function) function();
    }
    std::function<void()> function;
};

bool postItem (std::shared_ptr<detail::Item> item)
{
    if (quitting) return false;   // once quit is asked, nothing more is taken
    if (detail::push (std::move (item))) system::wake();
    return true;
}

// A message made once and posted again and again (an AsyncUpdater's).
struct Reused final : messages::Prepared
{
    explicit Reused (std::function<void()> f) : call (std::make_shared<Call> (std::move (f))) {}
    bool post() override { return postItem (call); }
    std::shared_ptr<Call> call;
};

std::atomic<std::thread::id>& messageThread()
{
    static std::atomic<std::thread::id> id {};
    return id;
}

struct SystemLoop final : messages::Loop
{
    bool post (std::function<void()> f) override { return postItem (std::make_shared<Call> (std::move (f))); }
    bool isMessageThread() override { return messageThread().load() == std::this_thread::get_id(); }
    void runDispatchLoopUntil (int milliseconds) override { system::runFor (milliseconds); }
    std::unique_ptr<messages::Prepared> prepare (std::function<void()> f) override { return std::make_unique<Reused> (std::move (f)); }
    bool watch (int descriptor, std::function<void (int)> ready) override { return system::watch (descriptor, std::move (ready)); }
    void unwatch (int descriptor) override { system::unwatch (descriptor); }
};

//==============================================================================
// One Kalibre at a time: a file in Kalibre's own folder, locked for the app's life. Where
// it can't be opened, or the disk can't lock, this copy counts as the first.
class OneAtATime
{
public:
    explicit OneAtATime (const File& f)
    {
        f.create();
       #if KF_WINDOWS
        const std::string utf8 = f.getFullPathName().toStdString();
        std::wstring path ((size_t) MultiByteToWideChar (CP_UTF8, 0, utf8.data(), (int) utf8.size(), nullptr, 0), L'\0');
        if (! path.empty()) MultiByteToWideChar (CP_UTF8, 0, utf8.data(), (int) utf8.size(), path.data(), (int) path.size());
        handle = CreateFileW (path.c_str(), GENERIC_READ | GENERIC_WRITE, 0 /* shared with no one */, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        first = handle != INVALID_HANDLE_VALUE;
       #else
        descriptor = ::open (f.getFullPathName().toRawUTF8(), O_RDWR);
        if (descriptor < 0)
        {
            first = true;
            return;
        }
        struct flock whole {};
        whole.l_whence = SEEK_SET;
        whole.l_type = F_WRLCK;
        int answer;
        do answer = fcntl (descriptor, F_SETLK, &whole);
        while (answer < 0 && errno == EINTR);
        first = answer >= 0 || errno == EBADF || errno == ENOTSUP;
        if (answer < 0 && ! first)
        {
            ::close (descriptor);
            descriptor = -1;
        }
       #endif
    }

    ~OneAtATime()
    {
       #if KF_WINDOWS
        if (handle != INVALID_HANDLE_VALUE) CloseHandle (handle);
       #else
        if (descriptor >= 0) ::close (descriptor);
       #endif
    }

    bool first = false;

private:
   #if KF_WINDOWS
    HANDLE handle = INVALID_HANDLE_VALUE;
   #else
    int descriptor = -1;
   #endif
};

std::unique_ptr<OneAtATime> lockHeld;
String appName;   // what a second copy's message starts with

File lockFile() { return folders::support().getChildFile (appName + ".lock"); }
} // namespace

//==============================================================================
void Application::systemRequestedQuit() { quit(); }
void Application::anotherInstanceStarted (const String&) {}

Application* current() { return theApp.load(); }
bool isQuitting() { return quitting.load(); }

void quit()
{
    system::stop();
    quitting = true;
}

String joinedArguments (int argc, const char* argv[])
{
    String line;
    for (int i = 1; i < argc; ++i)
    {
        const auto arg = String::fromUTF8 (argv[i]);
        const auto start = arg.trimStart();
        const bool quotedAlready = start.startsWith ("\"") || start.startsWith ("'");
        line += (arg.containsChar (' ') && ! quotedAlready ? arg.quoted ('"') : arg) + " ";
    }
    return line.trim();
}

// Named after the lock's file, so two copies with different folders (a test's) never meet.
String detail::broadcastName() { return "kf_app_" + String::toHexString (lockFile().getFullPathName().hashCode64()); }

void detail::handOn (const String& message)
{
    auto* app = theApp.load();
    if (app != nullptr && message.startsWith (appName + "/"))
        app->anotherInstanceStarted (message.substring (appName.length() + 1));
}

//==============================================================================
bool detail::push (std::shared_ptr<Item> item) { return queue().push (std::move (item)); }
std::shared_ptr<detail::Item> detail::pop (bool* drained) { return queue().pop (drained); }
bool detail::empty() { return queue().empty(); }
void detail::takeAll (std::vector<std::shared_ptr<Item>>& into) { queue().takeAll (into); }

void detail::runItem (Item& item)
{
    try { item.run(); }
    catch (...) {}   // a message that throws: the loop goes on
}

//==============================================================================
messages::Loop& system::loop()
{
    static auto* const l = new SystemLoop();   // never deleted, as the queue isn't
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
    theApp = app.get();
    appName = app->getApplicationName();
    if (! app->moreThanOneInstanceAllowed())
    {
        lockHeld = std::make_unique<OneAtATime> (lockFile());
        if (! lockHeld->first)   // a second copy: its command line to the first, and gone
        {
            detail::broadcast (appName + "/" + system::commandLine (argc, argv));
            lockHeld.reset();
            theApp = nullptr;
            return 0;
        }
    }
    app->initialise (system::commandLine (argc, argv));
    if (! quitting)
    {
        if (lockHeld != nullptr) detail::listenForBroadcasts();
        system::runUntilQuit();
    }
    return detail::finish();
}

int detail::finish()
{
    static std::atomic<bool> finished { false };
    if (finished.exchange (true)) return 0;
    if (auto* app = theApp.load())
    {
        try { app->shutdown(); }
        catch (...) {}
    }
    theApp = nullptr;
    lockHeld.reset();
    return 0;
}

void detail::forTests (Application* a, const String& name)
{
    theApp = a;
    appName = name;
}

bool detail::lockForTests()
{
    lockHeld = std::make_unique<OneAtATime> (lockFile());
    if (! lockHeld->first) lockHeld.reset();
    return lockHeld != nullptr;
}

void detail::releaseForTests() { lockHeld.reset(); }

void detail::unquitForTests()
{
    quitting = false;
    system::unstop();
}
} // namespace kf::app

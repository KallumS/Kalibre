// kf's sockets (decision 0199, layer 6, piece 5; written again for Kalibre, 0201): TCP
// connections and listeners, and datagrams, on each system's own sockets, by the rules in
// Sockets.h and docs/framework/sockets.md.
#include "Sockets.h"

#include <algorithm>
#include <cstring>
#include <string>

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <winsock2.h>
 #include <ws2tcpip.h>
#else
 #include <arpa/inet.h>
 #include <cerrno>
 #include <fcntl.h>
 #include <netdb.h>
 #include <netinet/in.h>
 #include <netinet/tcp.h>
 #include <poll.h>
 #include <sys/socket.h>
 #include <sys/types.h>
 #include <unistd.h>
#endif

#ifndef AI_NUMERICSERV   // missing from older Mac SDKs
 #define AI_NUMERICSERV 0x1000
#endif

namespace kf
{
namespace
{
//==============================================================================
// Each system's sockets

#if defined (_WIN32)
using Handle = SOCKET;
using AddressLength = int;
using ByteCount = int;
constexpr Handle noSocket = INVALID_SOCKET;
#else
using Handle = int;
using AddressLength = socklen_t;
using ByteCount = socklen_t;
constexpr Handle noSocket = -1;
#endif

// A write to a peer that has gone answers -1, never SIGPIPE (which would end Kalibre);
// the Mac's sockets are told so as they're made ready.
#if defined (__linux__)
constexpr int sendFlags = MSG_NOSIGNAL;
#else
constexpr int sendFlags = 0;
#endif

Handle asHandle (std::intptr_t h) { return (Handle) h; }
bool none (std::intptr_t h) { return h == -1 || asHandle (h) == noSocket; }

void startSockets()
{
   #if defined (_WIN32)
    [[maybe_unused]] static const bool started = []
    {
        WSADATA data;
        return WSAStartup (MAKEWORD (2, 2), &data) == 0;
    }();
   #endif
}

void closeNow (Handle h)
{
   #if defined (_WIN32)
    closesocket (h);
   #else
    ::close (h);
   #endif
}

template <typename T>
bool setOption (Handle h, int level, int option, T value)
{
    return setsockopt (h, level, option, reinterpret_cast<const char*> (&value), sizeof (value)) == 0;
}

bool turnOn (Handle h, int level, int option) { return setOption (h, level, option, (int) 1); }

// What a buffer size is, if it's at least 64 KB; 64 KB if it's less or can't be read.
int roomOf (Handle h, int option)
{
    int room = 0;
    auto length = (AddressLength) sizeof (room);
    const bool read = getsockopt (h, SOL_SOCKET, option, reinterpret_cast<char*> (&room), &length) == 0 && length == (AddressLength) sizeof (room);
    return read ? std::max (room, 65536) : 65536;
}

// Room to receive and send of at least 64 KB each, and no wait to gather small writes
// (TCP) or broadcasting if asked (datagrams).
bool makeReady (Handle h, bool datagram, bool broadcast)
{
    if (h == noSocket) return false;
    const int receiveRoom = roomOf (h, SO_RCVBUF), sendRoom = roomOf (h, SO_SNDBUF);
   #if defined (__APPLE__)
    turnOn (h, SOL_SOCKET, SO_NOSIGPIPE);
   #endif
    if (! setOption (h, SOL_SOCKET, SO_RCVBUF, receiveRoom) || ! setOption (h, SOL_SOCKET, SO_SNDBUF, sendRoom)) return false;
    if (! datagram) return turnOn (h, IPPROTO_TCP, TCP_NODELAY);
    return ! broadcast || turnOn (h, SOL_SOCKET, SO_BROADCAST);
}

bool setBlocking (Handle h, bool block)
{
   #if defined (_WIN32)
    u_long nonBlocking = block ? 0 : 1;
    return ioctlsocket (h, (long) FIONBIO, &nonBlocking) == 0;
   #else
    const int flags = fcntl (h, F_GETFL, 0);
    return flags != -1 && fcntl (h, F_SETFL, block ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK)) == 0;
   #endif
}

// Windows can't say whether a socket blocks, so there it's set every time.
void blockAsAsked (Handle h, bool block)
{
   #if ! defined (_WIN32)
    if (((fcntl (h, F_GETFL, 0) & O_NONBLOCK) == 0) == block) return;
   #endif
    setBlocking (h, block);
}

// IPv4 only: the address given, or any.
bool bindIPv4 (Handle h, int port, const String& address)
{
    if (h == noSocket || port < 0 || port >= 65536) return false;
    sockaddr_in where {};
    where.sin_family = PF_INET;
    where.sin_port = htons ((std::uint16_t) port);
    where.sin_addr.s_addr = address.isNotEmpty() ? ::inet_addr (address.toRawUTF8()) : htonl (INADDR_ANY);
    return ::bind (h, reinterpret_cast<sockaddr*> (&where), sizeof (where)) >= 0;
}

int portBoundTo (Handle h)
{
    if (h == noSocket) return -1;
    sockaddr_in where {};
    AddressLength length = sizeof (where);
    return getsockname (h, reinterpret_cast<sockaddr*> (&where), &length) == 0 ? ntohs (where.sin_port) : -1;
}

String addressText (const sockaddr_in& a)
{
    char text[INET_ADDRSTRLEN] {};
    return inet_ntop (AF_INET, (void*) &a.sin_addr, text, sizeof (text)) != nullptr ? String (text) : String ("0.0.0.0");
}

addrinfo* lookUp (const String& hostName, int port, bool datagram)
{
    addrinfo hints {};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = datagram ? SOCK_DGRAM : SOCK_STREAM;
    hints.ai_flags = AI_NUMERICSERV;
    addrinfo* found = nullptr;
    return getaddrinfo (hostName.toRawUTF8(), std::to_string (port).c_str(), &hints, &found) == 0 ? found : nullptr;
}

//==============================================================================
// Reading and waiting, shared by both kinds

struct From
{
    String* address = nullptr;
    int* port = nullptr;
};

// Blocking or not as asked. Not blocking: what has come (0 if nothing). Blocking: round
// until all of it has come, -1 if nothing did. Nothing is read while a close holds the
// lock, or once the socket isn't connected.
int receive (Handle h, void* into, int most, const std::atomic<bool>& connected, bool block, std::recursive_mutex& readLock, From from = {})
{
    blockAsAsked (h, block);
    int got = 0;
    while (got < most)
    {
        auto* const at = static_cast<char*> (into) + got;
        const auto room = (ByteCount) (most - got);
        long now = -1;
        if (readLock.try_lock())
        {
            if (from.address == nullptr || from.port == nullptr) now = (long) ::recv (h, at, room, 0);
            else
            {
                sockaddr_in sender {};
                AddressLength length = sizeof (sockaddr);
                now = (long) ::recvfrom (h, at, room, 0, reinterpret_cast<sockaddr*> (&sender), &length);
                *from.address = addressText (sender);
                *from.port = ntohs (sender.sin_port);
            }
            readLock.unlock();
        }
        if (now <= 0 || ! connected) return got == 0 && block ? -1 : got;
        got += (int) now;
        if (! block) return got;
    }
    return got;
}

// 1 ready, 0 not in time, -1 an error, a close holding the lock, or the socket shut while
// waiting (its handle is looked at again after the wait: Build 884, on Linux).
int waitReady (const std::atomic<std::intptr_t>& socket, std::recursive_mutex& readLock, bool forReading, int timeoutMs)
{
    const std::unique_lock<std::recursive_mutex> held (readLock, std::try_to_lock);
    if (! held.owns_lock()) return -1;
    const auto broken = [&socket]
    {
        const auto now = socket.load();
        if (none (now)) return true;
        int error = 0;
        AddressLength length = sizeof (error);
        return getsockopt (asHandle (now), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*> (&error), &length) < 0 || error != 0;
    };
    const auto h = asHandle (socket.load());
   #if defined (_WIN32)
    // select: WSAPoll misses a connection refused.
    timeval wait {};
    if (timeoutMs >= 0)
    {
        wait.tv_sec = timeoutMs / 1000;
        wait.tv_usec = (timeoutMs % 1000) * 1000;
    }
    fd_set ready;
    FD_ZERO (&ready);
    FD_SET (h, &ready);
    const int said = select ((int) h + 1, forReading ? &ready : nullptr, forReading ? nullptr : &ready, nullptr, timeoutMs >= 0 ? &wait : nullptr);
    if (said < 0 || broken()) return -1;
    return FD_ISSET (h, &ready) ? 1 : 0;
   #else
    const short wanted = forReading ? POLLIN : POLLOUT;
    pollfd watched { h, wanted, 0 };
    int said;
    do said = poll (&watched, 1, timeoutMs);
    while (said < 0 && errno == EINTR);
    if (said < 0 || broken()) return -1;
    return (watched.revents & wanted) != 0 ? 1 : 0;
   #endif
}

//==============================================================================
// Connecting and closing

// Each address the name gives, in turn, without blocking, waited for up to the time
// given; the first that answers kept, blocking again and made ready.
bool connectTo (std::atomic<std::intptr_t>& socket, std::recursive_mutex& readLock, const String& hostName, int port, int timeoutMs)
{
    addrinfo* const found = lookUp (hostName, port, false);
    if (found == nullptr) return false;
    bool connected = false;
    for (auto* a = found; a != nullptr && ! connected; a = a->ai_next)
    {
        const Handle h = ::socket (a->ai_family, a->ai_socktype, 0);
        if (h == noSocket) continue;
        setBlocking (h, false);
        const auto said = ::connect (h, a->ai_addr, (AddressLength) a->ai_addrlen);
        connected = said >= 0;
       #if defined (_WIN32)
        const bool underWay = said == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK;
       #else
        const bool underWay = errno == EINPROGRESS;
       #endif
        if (! connected && underWay)
        {
            const std::atomic<std::intptr_t> trying { (std::intptr_t) h };
            connected = waitReady (trying, readLock, false, timeoutMs) == 1;
        }
        if (connected) socket = (std::intptr_t) h;
        else closeNow (h);
    }
    freeaddrinfo (found);
    if (connected)
    {
        setBlocking (asHandle (socket), true);
        makeReady (asHandle (socket), false, false);
    }
    return connected;
}

// The socket shut and closed. A listener is first woken from accept() by a connection to
// itself; a read in progress is let finish (the lock) before the socket goes: on Linux
// before it's closed, on the Mac after (shutdown doesn't wake its select).
void shut (std::atomic<std::intptr_t>& socket, std::recursive_mutex& readLock, bool listener, int port, std::atomic<bool>& connected)
{
    const auto h = socket.exchange (-1);
   #if defined (_WIN32)
    if (! none (h) || connected) closesocket (asHandle (h));
    const std::lock_guard<std::recursive_mutex> waited (readLock);
    connected = false;
    (void) listener;
    (void) port;
   #else
    if (connected.exchange (false) && listener)
    {
        StreamingSocket wakeUp;
        wakeUp.connect ("127.0.0.1", port, 1000);
    }
    if (h < 0) return;
    ::shutdown ((int) h, SHUT_RDWR);
   #if defined (__linux__)
    const std::lock_guard<std::recursive_mutex> waited (readLock);
    ::close ((int) h);
   #else
    ::close ((int) h);
    const std::lock_guard<std::recursive_mutex> waited (readLock);
   #endif
   #endif
}
} // namespace

//==============================================================================
// StreamingSocket

StreamingSocket::StreamingSocket() { startSockets(); }

// One a listener accepted: connected already.
StreamingSocket::StreamingSocket (const String& host, int port, std::intptr_t socketHandle)
    : hostName (host), portNumber (port), handle (socketHandle), connected (true)
{
    startSockets();
    makeReady (asHandle (socketHandle), false, false);
}

StreamingSocket::~StreamingSocket() { close(); }

int StreamingSocket::read (void* destBuffer, int maxBytesToRead, bool block)
{
    if (! connected || isListener) return -1;
    return receive (asHandle (handle), destBuffer, maxBytesToRead, connected, block, readLock);
}

int StreamingSocket::write (const void* sourceBuffer, int numBytesToWrite)
{
    if (! connected || isListener) return -1;
    return (int) ::send (asHandle (handle), (const char*) sourceBuffer, (ByteCount) numBytesToWrite, sendFlags);
}

int StreamingSocket::waitUntilReady (bool readyForReading, int timeoutMsecs)
{
    return connected ? waitReady (handle, readLock, readyForReading, timeoutMsecs) : -1;
}

bool StreamingSocket::bindToPort (int port, const String& address) { return ! none (handle) && bindIPv4 (asHandle (handle), port, address); }

int StreamingSocket::getBoundPort() const noexcept { return none (handle) ? -1 : portBoundTo (asHandle (handle)); }

bool StreamingSocket::connect (const String& remoteHostName, int remotePortNumber, int timeOutMillisecs)
{
    if (isListener) return false;
    if (connected) close();
    hostName = remoteHostName;
    portNumber = remotePortNumber;
    connected = connectTo (handle, readLock, remoteHostName, remotePortNumber, timeOutMillisecs);
    if (! connected) return false;
    if (makeReady (asHandle (handle), false, false)) return true;
    close();
    return false;
}

void StreamingSocket::close()
{
    if (! none (handle)) shut (handle, readLock, isListener, portNumber, connected);
    handle = -1;
    hostName.clear();
    portNumber = 0;
    isListener = false;
}

// On any address or the one given; the address may be used again at once, but on Windows,
// where that lets another program take the port too.
bool StreamingSocket::createListener (int newPortNumber, const String& localHostName)
{
    if (connected) close();
    hostName = "listener";
    portNumber = newPortNumber;
    isListener = true;
    const Handle h = ::socket (AF_INET, SOCK_STREAM, 0);
    handle = h == noSocket ? -1 : (std::intptr_t) h;
    if (h == noSocket) return false;
   #if ! defined (_WIN32)
    turnOn (h, SOL_SOCKET, SO_REUSEADDR);
   #endif
    if (bindIPv4 (h, portNumber, localHostName) && ::listen (h, SOMAXCONN) >= 0)
    {
        connected = true;
        return true;
    }
    close();
    return false;
}

std::unique_ptr<StreamingSocket> StreamingSocket::waitForNextConnection() const
{
    if (! connected || ! isListener) return nullptr;
    sockaddr_storage from {};
    AddressLength length = sizeof (from);
    const Handle h = ::accept (asHandle (handle), reinterpret_cast<sockaddr*> (&from), &length);
    if (h == noSocket) return nullptr;
    if (! connected)   // the listener closed meanwhile
    {
        closeNow (h);
        return nullptr;
    }
    return std::unique_ptr<StreamingSocket> (new StreamingSocket (addressText (*reinterpret_cast<const sockaddr_in*> (&from)), portNumber, (std::intptr_t) h));
}

//==============================================================================
// DatagramSocket

DatagramSocket::DatagramSocket (bool enableBroadcasting)
{
    startSockets();
    const Handle h = ::socket (AF_INET, SOCK_DGRAM, 0);
    if (h == noSocket) return;
    handle = (std::intptr_t) h;
    makeReady (h, true, enableBroadcasting);
    turnOn (h, SOL_SOCKET, SO_REUSEADDR);
}

DatagramSocket::~DatagramSocket()
{
    if (lastServerAddress != nullptr) freeaddrinfo (static_cast<addrinfo*> (lastServerAddress));
    shutdown();
}

void DatagramSocket::shutdown()
{
    if (none (handle)) return;
    std::atomic<std::intptr_t> closing { handle.exchange (-1) };
    std::atomic<bool> notConnected { false };
    shut (closing, readLock, false, 0, notConnected);
    isBound = false;
}

bool DatagramSocket::bindToPort (int port, const String& address)
{
    if (none (handle) || ! bindIPv4 (asHandle (handle), port, address)) return false;
    isBound = true;
    lastBindAddress = address;
    return true;
}

int DatagramSocket::getBoundPort() const noexcept { return none (handle) || ! isBound ? -1 : portBoundTo (asHandle (handle)); }

int DatagramSocket::waitUntilReady (bool readyForReading, int timeoutMsecs)
{
    return none (handle) ? -1 : waitReady (handle, readLock, readyForReading, timeoutMsecs);
}

int DatagramSocket::read (void* destBuffer, int maxBytesToRead, bool block)
{
    if (none (handle) || ! isBound) return -1;
    const std::atomic<bool> open { true };
    return receive (asHandle (handle), destBuffer, maxBytesToRead, open, block, readLock);
}

int DatagramSocket::read (void* destBuffer, int maxBytesToRead, bool block, String& senderIPAddress, int& senderPortNumber)
{
    if (none (handle) || ! isBound) return -1;
    const std::atomic<bool> open { true };
    return receive (asHandle (handle), destBuffer, maxBytesToRead, open, block, readLock, { &senderIPAddress, &senderPortNumber });
}

// The address looked up again only when the host or port changes: looking up can be slow.
int DatagramSocket::write (const String& remoteHostname, int remotePortNumber, const void* sourceBuffer, int numBytesToWrite)
{
    if (none (handle)) return -1;
    auto* to = static_cast<addrinfo*> (lastServerAddress);
    if (to == nullptr || remoteHostname != lastServerHost || remotePortNumber != lastServerPort)
    {
        if (to != nullptr) freeaddrinfo (to);
        lastServerAddress = to = lookUp (remoteHostname, remotePortNumber, true);
        if (to == nullptr) return -1;
        lastServerHost = remoteHostname;
        lastServerPort = remotePortNumber;
    }
    return (int) ::sendto (asHandle (handle), (const char*) sourceBuffer, (ByteCount) numBytesToWrite, sendFlags, to->ai_addr, (AddressLength) to->ai_addrlen);
}

} // namespace kf

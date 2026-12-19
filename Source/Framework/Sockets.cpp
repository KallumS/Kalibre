// kf's sockets, made as JUCE's (juce_Socket.cpp) on each system: docs/framework/sockets.md.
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

#ifndef AI_NUMERICSERV   // (missing in older Mac SDKs, as JUCE says)
 #define AI_NUMERICSERV 0x1000
#endif

namespace kf
{
namespace
{
#if defined (_WIN32)
using Handle = SOCKET;
using SockLen = int;
using IoSize = int;
const Handle invalid = INVALID_SOCKET;
#else
using Handle = int;
using SockLen = socklen_t;
using IoSize = socklen_t;
const Handle invalid = -1;
#endif

// A peer that has gone answers a write with -1, never SIGPIPE (which would end Kalibre).
#if defined (__linux__)
const int sendFlags = MSG_NOSIGNAL;
#else
const int sendFlags = 0;
#endif

Handle raw (std::intptr_t h) { return (Handle) h; }
bool isInvalid (std::intptr_t h) { return h == -1 || raw (h) == invalid; }

void initSockets()
{
   #if defined (_WIN32)
    static const bool started = []
    {
        WSADATA data;
        return WSAStartup (MAKEWORD (2, 2), &data) == 0;
    }();
    (void) started;
   #endif
}

bool isValidPort (int port) { return port >= 0 && port < 65536; }

template <typename T>
bool setOption (Handle h, int level, int property, T value)
{
    return setsockopt (h, level, property, reinterpret_cast<const char*> (&value), sizeof (value)) == 0;
}

int bufferSizeAtLeast64k (Handle h, int property)
{
    int result = 0;
    auto size = (SockLen) sizeof (result);
    if (getsockopt (h, SOL_SOCKET, property, reinterpret_cast<char*> (&result), &size) != 0 || size != (SockLen) sizeof (result))
        return 65536;
    return std::max (result, 65536);
}

// JUCE's resetSocketOptions: receive and send room of at least 64 KB, TCP_NODELAY or
// broadcasting; and (not JUCE's) no SIGPIPE on the Mac.
bool resetOptions (Handle h, bool isDatagram, bool allowBroadcast)
{
    if (h == invalid) return false;
    const int receive = bufferSizeAtLeast64k (h, SO_RCVBUF), send = bufferSizeAtLeast64k (h, SO_SNDBUF);
   #if defined (__APPLE__)
    setOption (h, SOL_SOCKET, SO_NOSIGPIPE, (int) 1);
   #endif
    return setOption (h, SOL_SOCKET, SO_RCVBUF, receive)
        && setOption (h, SOL_SOCKET, SO_SNDBUF, send)
        && (isDatagram ? (! allowBroadcast || setOption (h, SOL_SOCKET, SO_BROADCAST, (int) 1))
                       : setOption (h, IPPROTO_TCP, TCP_NODELAY, (int) 1));
}

void makeReusable (Handle h) { setOption (h, SOL_SOCKET, SO_REUSEADDR, (int) 1); }

void closeHandle (Handle h)
{
   #if defined (_WIN32)
    closesocket (h);
   #else
    ::close (h);
   #endif
}

bool setBlocking (Handle h, bool shouldBlock)
{
   #if defined (_WIN32)
    u_long nonBlocking = shouldBlock ? 0 : 1;
    return ioctlsocket (h, (long) FIONBIO, &nonBlocking) == 0;
   #else
    int flags = fcntl (h, F_GETFL, 0);
    if (flags == -1) return false;
    flags = shouldBlock ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK);
    return fcntl (h, F_SETFL, flags) == 0;
   #endif
}

#if ! defined (_WIN32)
bool isBlocking (Handle h) { return (fcntl (h, F_GETFL, 0) & O_NONBLOCK) == 0; }
#endif

bool bindTo (Handle h, int port, const String& address)
{
    if (h == invalid || ! isValidPort (port)) return false;
    sockaddr_in addr {};
    addr.sin_family = PF_INET;
    addr.sin_port = htons ((std::uint16_t) port);
    addr.sin_addr.s_addr = address.isNotEmpty() ? ::inet_addr (address.toRawUTF8()) : htonl (INADDR_ANY);
    return ::bind (h, (sockaddr*) &addr, sizeof (addr)) >= 0;
}

int boundPort (Handle h)
{
    if (h == invalid) return -1;
    sockaddr_in addr {};
    SockLen len = sizeof (addr);
    if (getsockname (h, (sockaddr*) &addr, &len) == 0) return ntohs (addr.sin_port);
    return -1;
}

String ipOf (const sockaddr_in& a)
{
    char text[INET_ADDRSTRLEN] {};
    if (inet_ntop (AF_INET, (void*) &a.sin_addr, text, sizeof (text)) == nullptr) return String ("0.0.0.0");
    return String (text);
}

// JUCE's readSocket: blocking set as asked; for a blocking read, round until all have come.
int readFrom (Handle h, void* dest, int maxBytes, const std::atomic<bool>& connected, bool block,
              std::recursive_mutex& readLock, String* senderIP = nullptr, int* senderPort = nullptr)
{
   #if ! defined (_WIN32)
    if (block != isBlocking (h))
   #endif
        setBlocking (h, block);
    int bytesRead = 0;
    while (bytesRead < maxBytes)
    {
        long thisTime = -1;
        auto* buffer = static_cast<char*> (dest) + bytesRead;
        const auto toRead = (IoSize) (maxBytes - bytesRead);
        if (readLock.try_lock())   // a close in progress: as JUCE's, no read
        {
            if (senderIP == nullptr || senderPort == nullptr)
                thisTime = (long) ::recv (h, buffer, toRead, 0);
            else
            {
                sockaddr_in client {};
                SockLen clientLen = sizeof (sockaddr);
                thisTime = (long) ::recvfrom (h, buffer, toRead, 0, (sockaddr*) &client, &clientLen);
                *senderIP = ipOf (client);
                *senderPort = ntohs (client.sin_port);
            }
            readLock.unlock();
        }
        if (thisTime <= 0 || ! connected)
        {
            if (bytesRead == 0 && block) bytesRead = -1;
            break;
        }
        bytesRead += (int) thisTime;
        if (! block) break;
    }
    return bytesRead;
}

// JUCE's waitForReadiness: 1 ready, 0 not yet, -1 an error (the socket's own included).
// The handle is read again after the wait, as JUCE's: a socket shut while another thread
// waits on it answers -1 (Build 884, Linux: read once, it answered 1).
int waitFor (const std::atomic<std::intptr_t>& socketHandle, std::recursive_mutex& readLock, bool forReading, int timeoutMsecs)
{
    std::unique_lock<std::recursive_mutex> held (readLock, std::try_to_lock);
    if (! held.owns_lock()) return -1;
    auto errorOn = [&socketHandle]
    {
        const auto now = socketHandle.load();
        if (isInvalid (now)) return true;
        int opt = 0;
        SockLen len = sizeof (opt);
        return getsockopt (raw (now), SOL_SOCKET, SO_ERROR, (char*) &opt, &len) < 0 || opt != 0;
    };
    const auto h = raw (socketHandle.load());
   #if defined (_WIN32)
    timeval timeout {};
    timeval* timeoutp = nullptr;
    if (timeoutMsecs >= 0)
    {
        timeout.tv_sec = timeoutMsecs / 1000;
        timeout.tv_usec = (timeoutMsecs % 1000) * 1000;
        timeoutp = &timeout;
    }
    fd_set rset, wset;
    FD_ZERO (&rset);
    FD_SET (h, &rset);
    FD_ZERO (&wset);
    FD_SET (h, &wset);
    // As JUCE's: select, WSAPoll being broken on Windows.
    if (select ((int) h + 1, forReading ? &rset : nullptr, forReading ? nullptr : &wset, nullptr, timeoutp) < 0 || errorOn())
        return -1;
    return FD_ISSET (h, forReading ? &rset : &wset) ? 1 : 0;
   #else
    const short events = forReading ? POLLIN : POLLOUT;
    pollfd pfd { h, events, 0 };
    int result = 0;
    for (;;)
    {
        result = poll (&pfd, 1, timeoutMsecs);
        if (result >= 0 || errno != EINTR) break;
    }
    if (result < 0 || errorOn()) return -1;
    return (pfd.revents & events) != 0 ? 1 : 0;
   #endif
}

addrinfo* lookUp (bool isDatagram, const String& hostName, int port)
{
    addrinfo hints {};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = isDatagram ? SOCK_DGRAM : SOCK_STREAM;
    hints.ai_flags = AI_NUMERICSERV;
    addrinfo* info = nullptr;
    if (getaddrinfo (hostName.toRawUTF8(), std::to_string (port).c_str(), &hints, &info) == 0) return info;
    return nullptr;
}

bool connectTo (std::atomic<std::intptr_t>& handle, std::recursive_mutex& readLock, const String& hostName, int port, int timeOutMs)
{
    bool success = false;
    auto* info = lookUp (false, hostName, port);
    if (info == nullptr) return false;
    for (auto* i = info; i != nullptr; i = i->ai_next)
    {
        const auto h = ::socket (i->ai_family, i->ai_socktype, 0);
        if (h == invalid) continue;
        setBlocking (h, false);
        const auto result = ::connect (h, i->ai_addr, (SockLen) i->ai_addrlen);
        success = result >= 0;
        if (! success)
        {
           #if defined (_WIN32)
            if (result == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK)
           #else
            if (errno == EINPROGRESS)
           #endif
            {
                const std::atomic<std::intptr_t> waitingOn { (std::intptr_t) h };   // a copy, as JUCE's cvHandle
                success = waitFor (waitingOn, readLock, false, timeOutMs) == 1;
            }
        }
        if (success)
        {
            handle = (std::intptr_t) h;
            break;
        }
        closeHandle (h);
    }
    freeaddrinfo (info);
    if (success)
    {
        setBlocking (raw (handle), true);
        resetOptions (raw (handle), false, false);
    }
    return success;
}

// JUCE's closeSocket: a listener woken from accept() by a connection to itself, a read
// in progress let finish (the lock) before the socket goes.
void closeSocket (std::atomic<std::intptr_t>& handle, std::recursive_mutex& readLock, bool isListener, int port,
                  std::atomic<bool>& connected)
{
    const auto h = handle.load();
    handle = -1;
   #if defined (_WIN32)
    if (! isInvalid (h) || connected) closesocket (raw (h));
    const std::lock_guard<std::recursive_mutex> l (readLock);
    connected = false;
    (void) isListener;
    (void) port;
   #else
    if (connected)
    {
        connected = false;
        if (isListener)
        {
            StreamingSocket temp;
            temp.connect ("127.0.0.1", port, 1000);
        }
    }
    if (h >= 0)
    {
        ::shutdown ((int) h, SHUT_RDWR);
       #if defined (__linux__)
        const std::lock_guard<std::recursive_mutex> l (readLock);
        ::close ((int) h);
       #else
        // On the Mac shutdown doesn't wake a select, so the lock comes after (as JUCE's).
        ::close ((int) h);
        const std::lock_guard<std::recursive_mutex> l (readLock);
       #endif
    }
   #endif
}
} // namespace

//==============================================================================
StreamingSocket::StreamingSocket() { initSockets(); }

StreamingSocket::StreamingSocket (const String& host, int port, std::intptr_t socketHandle)
    : hostName (host), portNumber (port), handle (socketHandle), connected (true)
{
    initSockets();
    resetOptions (raw (socketHandle), false, false);
}

StreamingSocket::~StreamingSocket() { close(); }

int StreamingSocket::read (void* destBuffer, int maxBytesToRead, bool block)
{
    return (connected && ! isListener) ? readFrom (raw (handle), destBuffer, maxBytesToRead, connected, block, readLock) : -1;
}

int StreamingSocket::write (const void* sourceBuffer, int numBytesToWrite)
{
    if (isListener || ! connected) return -1;
    return (int) ::send (raw (handle), (const char*) sourceBuffer, (IoSize) numBytesToWrite, sendFlags);
}

int StreamingSocket::waitUntilReady (bool readyForReading, int timeoutMsecs)
{
    return connected ? waitFor (handle, readLock, readyForReading, timeoutMsecs) : -1;
}

bool StreamingSocket::bindToPort (int port, const String& addr)
{
    return ! isInvalid (handle) && bindTo (raw (handle), port, addr);
}

int StreamingSocket::getBoundPort() const noexcept { return isInvalid (handle) ? -1 : boundPort (raw (handle)); }

bool StreamingSocket::connect (const String& remoteHostName, int remotePortNumber, int timeOutMillisecs)
{
    if (isListener) return false;   // a listener can't connect to another
    if (connected) close();
    hostName = remoteHostName;
    portNumber = remotePortNumber;
    isListener = false;
    connected = connectTo (handle, readLock, remoteHostName, remotePortNumber, timeOutMillisecs);
    if (! connected) return false;
    if (! resetOptions (raw (handle), false, false))
    {
        close();
        return false;
    }
    return true;
}

void StreamingSocket::close()
{
    if (! isInvalid (handle)) closeSocket (handle, readLock, isListener, portNumber, connected);
    hostName.clear();
    portNumber = 0;
    handle = -1;
    isListener = false;
}

bool StreamingSocket::createListener (int newPortNumber, const String& localHostName)
{
    if (connected) close();
    hostName = "listener";
    portNumber = newPortNumber;
    isListener = true;
    const auto h = ::socket (AF_INET, SOCK_STREAM, 0);
    if (h == invalid) { handle = -1; return false; }
    handle = (std::intptr_t) h;
   #if ! defined (_WIN32)   // as JUCE's: on Windows this option behaves otherwise
    makeReusable (h);
   #endif
    if (bindTo (h, portNumber, localHostName) && ::listen (h, SOMAXCONN) >= 0)
    {
        connected = true;
        return true;
    }
    close();
    return false;
}

std::unique_ptr<StreamingSocket> StreamingSocket::waitForNextConnection() const
{
    if (connected && isListener)
    {
        sockaddr_storage address {};
        SockLen len = sizeof (address);
        const auto newSocket = ::accept (raw (handle), (sockaddr*) &address, &len);
        if (newSocket != invalid && connected)
            return std::unique_ptr<StreamingSocket> (new StreamingSocket (ipOf (*(const sockaddr_in*) &address), portNumber, (std::intptr_t) newSocket));
        if (newSocket != invalid) closeHandle (newSocket);   // the listener closed meanwhile (JUCE's leaks it)
    }
    return nullptr;
}

//==============================================================================
DatagramSocket::DatagramSocket (bool canBroadcast)
{
    initSockets();
    const auto h = ::socket (AF_INET, SOCK_DGRAM, 0);
    if (h != invalid)
    {
        handle = (std::intptr_t) h;
        resetOptions (h, true, canBroadcast);
        makeReusable (h);
    }
}

DatagramSocket::~DatagramSocket()
{
    if (lastServerAddress != nullptr) freeaddrinfo (static_cast<addrinfo*> (lastServerAddress));
    shutdown();
}

void DatagramSocket::shutdown()
{
    if (isInvalid (handle)) return;
    std::atomic<std::intptr_t> copy { handle.load() };
    handle = -1;
    std::atomic<bool> connected { false };
    closeSocket (copy, readLock, false, 0, connected);
    isBound = false;
}

bool DatagramSocket::bindToPort (int port, const String& addr)
{
    if (isInvalid (handle)) return false;
    if (! bindTo (raw (handle), port, addr)) return false;
    isBound = true;
    lastBindAddress = addr;
    return true;
}

int DatagramSocket::getBoundPort() const noexcept
{
    return (! isInvalid (handle) && isBound) ? boundPort (raw (handle)) : -1;
}

int DatagramSocket::waitUntilReady (bool readyForReading, int timeoutMsecs)
{
    if (isInvalid (handle)) return -1;
    return waitFor (handle, readLock, readyForReading, timeoutMsecs);
}

int DatagramSocket::read (void* destBuffer, int maxBytesToRead, bool block)
{
    if (isInvalid (handle) || ! isBound) return -1;
    const std::atomic<bool> connected { true };
    return readFrom (raw (handle), destBuffer, maxBytesToRead, connected, block, readLock);
}

int DatagramSocket::read (void* destBuffer, int maxBytesToRead, bool block, String& senderIPAddress, int& senderPort)
{
    if (isInvalid (handle) || ! isBound) return -1;
    const std::atomic<bool> connected { true };
    return readFrom (raw (handle), destBuffer, maxBytesToRead, connected, block, readLock, &senderIPAddress, &senderPort);
}

int DatagramSocket::write (const String& remoteHostname, int remotePortNumber, const void* sourceBuffer, int numBytesToWrite)
{
    if (isInvalid (handle)) return -1;
    auto*& info = reinterpret_cast<addrinfo*&> (lastServerAddress);
    // Looking an address up can be slow, so the last one is kept (as JUCE's).
    if (info == nullptr || remoteHostname != lastServerHost || remotePortNumber != lastServerPort)
    {
        if (info != nullptr) freeaddrinfo (info);
        if ((info = lookUp (true, remoteHostname, remotePortNumber)) == nullptr) return -1;
        lastServerHost = remoteHostname;
        lastServerPort = remotePortNumber;
    }
    return (int) ::sendto (raw (handle), (const char*) sourceBuffer, (IoSize) numBytesToWrite, sendFlags,
                           info->ai_addr, (SockLen) info->ai_addrlen);
}

} // namespace kf

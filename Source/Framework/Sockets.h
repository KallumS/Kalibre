/*
    kf's sockets - a connection to another program (TCP) and datagrams (UDP),
    in place of JUCE's StreamingSocket and DatagramSocket (stage 6, decision
    0199, layer 6, piece 5). docs/framework/sockets.md explains them.

    What Kalibre talks over: the MCP server agents reach it through (a
    listener on 127.0.0.1, each request a connection), the bridge that passes
    an agent's messages to it, OSC control surfaces (datagrams, Osc.h) and the
    network MIDI session off the Mac (datagrams on a pair of ports).

    Made as JUCE's are, call for call, on each system: the same socket options
    (receive and send room of at least 64 KB, TCP_NODELAY, SO_REUSEADDR on a
    listener but Windows' and on every datagram socket), a connection made
    without blocking and waited for, poll (select on Windows) for
    waitUntilReady, a read that blocks or not as asked, a listener woken from
    accept() by a connection to itself when it's closed, a lock that lets a
    close wait for a read in progress. The answers are JUCE's: -1 for an
    error or a closed socket, 0 for nothing yet, a read of a closed peer 0
    (or -1 when asked to block for an amount). Unlike JUCE's, writing to a
    peer that has gone never raises SIGPIPE (which would end Kalibre): it
    answers -1.

    Only IPv4 for listening and datagrams, as JUCE's; a connection goes to
    whatever the host name gives (getaddrinfo), as JUCE's.

    Proved against JUCE's in Tests/App/TestOwnNetwork.cpp (each talking to
    the other on this computer). No JUCE. Not for the audio thread.
*/

#pragma once

#include "Text.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>

namespace kf
{

class StreamingSocket
{
public:
    StreamingSocket();
    ~StreamingSocket();
    StreamingSocket (const StreamingSocket&) = delete;
    StreamingSocket& operator= (const StreamingSocket&) = delete;

    // As JUCE's: only a socket that has one already (a connected one) can be bound.
    bool bindToPort (int port, const String& localAddress = {});
    int getBoundPort() const noexcept;                  // -1 if not bound

    // Connects, waiting at most this long. Closes what was open first.
    bool connect (const String& remoteHostName, int remotePortNumber, int timeOutMillisecs = 3000);
    bool isConnected() const noexcept { return connected; }
    void close();

    const String& getHostName() const noexcept { return hostName; }   // "listener" for a listener
    int getPort() const noexcept { return portNumber; }

    // 1 ready, 0 timed out, -1 an error or closed. A negative time waits for ever.
    int waitUntilReady (bool readyForReading, int timeoutMsecs);
    // How many were read: 0 none yet (or the peer has gone, when not blocking), -1 an error.
    // Blocking reads until all have come (or the peer goes).
    int read (void* destBuffer, int maxBytesToRead, bool blockUntilSpecifiedAmountHasArrived);
    int write (const void* sourceBuffer, int numBytesToWrite);   // how many went; -1 an error

    // Listens on this port (any address, or the one given, "127.0.0.1" for this computer only).
    bool createListener (int portNumber, const String& localHostName = {});
    // Waits for the next connection; nullptr once the listener is closed.
    std::unique_ptr<StreamingSocket> waitForNextConnection() const;

    std::intptr_t getRawSocketHandle() const noexcept { return handle; }

private:
    StreamingSocket (const String& host, int port, std::intptr_t socketHandle);
    String hostName;
    int portNumber = 0;
    std::atomic<std::intptr_t> handle { -1 };
    std::atomic<bool> connected { false };
    bool isListener = false;
    mutable std::recursive_mutex readLock;
};

class DatagramSocket
{
public:
    explicit DatagramSocket (bool enableBroadcasting = false);
    ~DatagramSocket();
    DatagramSocket (const DatagramSocket&) = delete;
    DatagramSocket& operator= (const DatagramSocket&) = delete;

    // 0 for any free port (getBoundPort then says which).
    bool bindToPort (int port, const String& localAddress = {});
    int getBoundPort() const noexcept;                  // -1 if not bound

    int waitUntilReady (bool readyForReading, int timeoutMsecs);
    // A datagram (or as much of it as fits); -1 when not bound or closed.
    int read (void* destBuffer, int maxBytesToRead, bool blockUntilSpecifiedAmountHasArrived);
    int read (void* destBuffer, int maxBytesToRead, bool blockUntilSpecifiedAmountHasArrived,
              String& senderIPAddress, int& senderPortNumber);
    // Sent to that host and port (its address looked up once and kept, as JUCE's).
    int write (const String& remoteHostname, int remotePortNumber, const void* sourceBuffer, int numBytesToWrite);

    // Closed, waking a read or wait in progress.
    void shutdown();

    std::intptr_t getRawSocketHandle() const noexcept { return handle; }

private:
    std::atomic<std::intptr_t> handle { -1 };
    bool isBound = false;
    String lastBindAddress, lastServerHost;
    int lastServerPort = -1;
    void* lastServerAddress = nullptr;   // the addrinfo looked up for lastServerHost
    mutable std::recursive_mutex readLock;
};

} // namespace kf

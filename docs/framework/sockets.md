# Network sockets (`kf::StreamingSocket`, `kf::DatagramSocket`)

**In one sentence:** the connections Kalibre makes over the network: the
agents' MCP server on this computer, OSC to a control surface app and
network MIDI's sessions, made as JUCE's sockets made them.

**Status:** Kalibre's own, no JUCE (0199, layer 6, its fifth piece); proved
against JUCE's `StreamingSocket` and `DatagramSocket` on this computer, both
ways; the MCP server, OSC and network MIDI (Windows and Linux) use it.
**Code:** `Source/Framework/Sockets.h`, `Sockets.cpp` · **Tests:** "stage 6
(0199, layer 6): kf's TCP sockets talk to JUCE's…" and "…kf's datagram
sockets talk to JUCE's…" (`Tests/App/TestOwnNetwork.cpp`), the "agents: "
tests · **Decision:** 0199

## What it does

- `kf::StreamingSocket`: TCP. A listener (`createListener`) waits for a
  connection (`waitForNextConnection`); a client `connect`s with a time
  limit; both `read`, `write` and `waitUntilReady`. The MCP server (0099)
  listens on 127.0.0.1 only.
- `kf::DatagramSocket`: UDP. `bindToPort`, `read` (with who sent it),
  `write` to a host and port, `shutdown`. OSC ([osc.md](osc.md)) and network
  MIDI's RTP-MIDI sessions (`NetworkMidiRtp`) use it.

It replaced JUCE's `StreamingSocket` (7 uses) and `DatagramSocket` (4).

## How to use it

```cpp
kf::StreamingSocket listener;
if (! listener.createListener (port, "127.0.0.1")) { /* the port is taken */ }
if (auto client = listener.waitForNextConnection())   // nullptr once the listener is closed
    client->write ("hello", 5);

kf::DatagramSocket udp (false);
udp.bindToPort (0);                      // any free port: udp.getBoundPort()
udp.write ("127.0.0.1", 9000, bytes, n);
kf::String from; int fromPort = 0;
if (udp.waitUntilReady (true, 100) == 1) udp.read (buffer, size, false, from, fromPort);
```

As JUCE's: `read` and `write` give -1 when the socket isn't connected or the
other end has gone (a blocking read of a closed connection -1, a
non-blocking read with nothing 0); `waitUntilReady` 1 ready, 0 timed out, -1
an error or the socket closed meanwhile; `connect` false when refused or
timed out.

## Threads

Any thread. One thread may wait in `waitForNextConnection` or
`waitUntilReady` while another `close`s or `shutdown`s the socket: the wait
ends (-1, or nullptr), as JUCE's. Not for the audio thread.

## Each system

| | Mac | Windows | Linux |
| --- | --- | --- | --- |
| The sockets | BSD sockets | Winsock 2.2 (`ws2_32`, started once) | BSD sockets |
| Waiting | `poll` | `select` (as JUCE's: `WSAPoll` is broken) | `poll` |
| A write to a peer that has gone | -1 (`SO_NOSIGPIPE`) | -1 | -1 (`MSG_NOSIGNAL`) |
| Closing a listener | woken by a connection to itself, then closed | `closesocket` wakes it | woken the same way, then shut and closed under the read lock |

## Switches and settings

None: Kalibre's own is the only one. The MCP server's port and switch are
the musician's (Settings > Agents).

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| An agent can't reach Kalibre | The MCP server is off, or another program has its port | Settings > Agents; the message line says when the port is taken |
| Network MIDI or OSC hears nothing | A firewall, or the wrong port | Check the ports; datagrams say nothing when they're lost |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/network/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Listening, connecting (by number and by `localhost`), reading and writing 20 blocks each way, kf to JUCE's, JUCE's to kf and each to itself | "stage 6 (0199, layer 6): kf's TCP sockets talk to JUCE's on this computer both ways: …" | passes | passes |
| Nothing yet, timed out, the end of a closed connection, a closed listener's wait, refused | the same test | passes | passes |
| A write to a peer that has gone | the same test (Kalibre's only: JUCE's ends the program with SIGPIPE on the Mac and Linux) | ends the program | better: -1 |
| Whole datagrams, 300 each way, and who sent them | "stage 6 (0199, layer 6): kf's datagram sockets talk to JUCE's on this computer both ways: …" | passes | passes |
| Part of one read, nothing yet, an unbound read, a port that isn't one, shut while another thread waits | the same test | passes | passes |
| The MCP server: requests, answers, refusals | the "agents: " tests (8) | passes | passes |

Not copied from JUCE's: SIGPIPE; a connection accepted just as its listener
closes is closed (JUCE's leaks it). Only this computer's addresses are
used by the tests.

Since piece 8 of layer 7 (20 December), JUCE's own conversations, its
listener with its client and its datagram sockets with each other, are
kept a file per system (`Tests/App/References/network/tcp-mac.txt`,
`udp-mac.txt`: they rest on the system's own sockets), and Kalibre's with
Kalibre's must say the same, as must Kalibre's with JUCE's while JUCE is
here. Each conversation, JUCE's and Kalibre's, must also go as it should
(a block read whole, refused at once, the end read).

## Measures

None yet.

## History

- 15 December 2026, Build 0 (local): written and proved against JUCE's on
  this Mac (0199, layer 6, piece 5); the MCP server and network MIDI moved
  onto it. Windows' and Linux's code checked by compiling with stand-in
  headers only; CI runs them.
- 21 December 2026 (0201): `Sockets.cpp` written again for Kalibre, not after
  JUCE's code; the same answers (its tests and the agents', OSC's and the
  surfaces' pass unchanged).

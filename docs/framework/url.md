# Web addresses (`kf::URL`)

**In one sentence:** a web or file address taken apart, written out, and
its `%20`s put in and taken out, as JUCE's `URL` did; and opened in the
browser.

**Status:** Kalibre's own, no JUCE (0199, layer 6, its fifth piece); proved
against JUCE's `URL` on 30,000 addresses made by chance; the MCP server's
origin check, Help > Kalibre on GitHub, Final Cut XML's file
addresses and the patch library's SQLite addresses use it.
**Code:** `Source/Framework/Url.h`, `Url.cpp` · **Tests:** "stage 6 (0199,
layer 6): kf::URL reads, writes, escapes and unescapes addresses as JUCE's
URL, …" (`Tests/App/TestOwnNetwork.cpp`), "agents: " · **Decision:** 0199

## What it does

Only what Kalibre uses: no downloading (Kalibre downloads nothing).

- `kf::URL (text)`: the address, its anchor (`#…`) and its parameters
  (`?a=1&b=2`) read apart as JUCE's; `getScheme`, `getDomain`, `getPort`,
  `getSubPath`, `getQueryString`, `toString`.
- `kf::URL::addEscapeChars` and `removeEscapeChars`: JUCE's escaping, with
  its choices (a parameter or not, round brackets or not).
- `launchInDefaultBrowser`: the browser, or the mail app for `mailto:`,
  through `kf::openDocument` ([programs.md](programs.md)).

## How to use it

```cpp
const kf::URL u ("http://localhost:3000/a?b=1");
u.getDomain();                                     // "localhost"
kf::URL::addEscapeChars (path, false, false);      // "/My%20Music/…"
kf::URL::removeEscapeChars ("file:///My%20Music"); // "file:///My Music"
kf::URL ("https://github.com/KallumS/Kalibre").launchInDefaultBrowser();
```

## Threads

Any thread; nothing is shared.

## Each system

The same on all three; opening differs ([programs.md](programs.md)).

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A Final Cut XML's file isn't found | Its address unescaped to a path that isn't there | Check the path in the file; `%XX` is read as JUCE read it |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/network/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Addresses read and written, with and without parameters; scheme, domain, port, path, anchor, parameters, 30,000 by chance | "stage 6 (0199, layer 6): kf::URL reads, writes, escapes and unescapes addresses as JUCE's URL, …" | passes | passes |
| Escaping, every choice; unescaping, `%00` and `%zz` too | the same test | passes | passes |
| An address whose `%XX` unescapes to a broken UTF-8 byte, written out again | left out of the test (fewer than 6,000 of the 30,000, the test makes sure) | reads past its text's end (two `%00`s more) | writes only what's there |
| The MCP server's check of a web page's origin | "agents: Kalibre listens on this Mac only when switched on; a web page is refused; …" | passes | passes |
| Mail addresses and the browser opened | by hand: Help > Kalibre on GitHub | passes | not tried by a test |

Since piece 8 of layer 7 (20 December), JUCE's answers for the 30,000
addresses are kept (`Tests/App/References/network/urls.txt`, a line a
case: written with and without parameters, domain, scheme, port, path,
parameters, escaped four ways and unescaped).

## Measures

None.

## History

- 15 December 2026, Build 0 (local): written and proved against JUCE's on
  this Mac (0199, layer 6, piece 5). Found on the way: JUCE's escaping reads
  past the end of text holding a broken UTF-8 byte.

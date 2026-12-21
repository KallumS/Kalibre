# Third-party code kept with Kalibre

Each folder has the library's own licence beside it. The licences, and
where each came from, are gathered when Kalibre is built into `Licences.txt`
(`cmake/Licences.cmake`), shipped with each download and shown by About.

| Folder | What | Version | Licence | From |
| --- | --- | --- | --- | --- |
| `codecs/flac` | FLAC's decoder and encoder | 1.5.0 | BSD-3-Clause (`COPYING.Xiph`) | the release from xiph.org, unchanged (21 December 2026; `UPSTREAM.txt`) |
| `codecs/ogg` | libogg | 1.3.6 | BSD-3-Clause (`COPYING`) | the same |
| `codecs/vorbis` | libvorbis | 1.3.7 | BSD-3-Clause (`COPYING`) | the release from xiph.org, with two changes of Kalibre's own (`UPSTREAM.txt`) |
| `codecs/opus/opus` | libopus | 1.6.1 | BSD-3-Clause (`COPYING`) | the release from xiph.org, unchanged (21 December 2026; `UPSTREAM.txt`) |
| `codecs/opus/opusfile` | opusfile | 0.12+ (commit 6dfd29e) | BSD-3-Clause (`COPYING`) | its own repository at that commit, unchanged (`UPSTREAM.txt`) |
| `codecs/opus/libopusenc` | libopusenc, Opus's writer, with its Speex resampler | 0.3 | BSD-3-Clause (`COPYING`) | the release from xiph.org, unchanged (first copied 20 December, piece 8, for Kalibre's own Opus writer) |
| `zlib` | zlib | 1.4 (updated 21 December 2026 from JUCE's 1.3.2) | zlib (`LICENSE`) | zlib.net, unchanged (`UPSTREAM.txt`) |
| `vst3sdk` | the VST3 SDK's interfaces and the parts a host uses | 3.8 | MIT (`LICENSE.txt`) | the same, Steinberg's files unchanged (`UPSTREAM.txt`); Kalibre builds four of its files into itself (`cmake/App.cmake`: ids, the interfaces' names, `moduleinfoparser.cpp`), which JUCE's library built until it went |
| `lv2` | LV2's headers, lilv, serd, sord, sratom, zix | LV2 1.18.10, lilv 0.28.0, serd 0.32.10, sord 0.16.22, sratom 0.6.22, zix 0.8.2 (updated 21 December 2026 from JUCE's lilv 0.24.12, serd 0.30.10, sord 0.16.9, sratom 0.6.8; `UPSTREAM.txt`) | ISC (each `COPYING`) | unchanged, each library's own `src/*_config.h` used; `lv2_settings.h` beside them is Kalibre's own; the .ttl files are still LV2 1.18.2's, as JUCE carried, and are also built into Kalibre (`Source/Engine/Lv2Bundles.h`, by `tools/lv2_bundles.py`); the libraries are built as `KalibreLv2Libs` (`cmake/App.cmake`), each C file alone, where JUCE's library built them inside itself until it went |
| `AudioUnitSDK` | Apple's Audio Unit SDK, for the test plug-in's Audio Unit only (Kalibre itself hosts with Apple's own system headers) | 1.4.0 (21 December 2026, in place of the copy JUCE 9.0.5 carried) | Apache-2.0 (`LICENSE.txt`) | Apple's release on GitHub, unchanged (`UPSTREAM.txt`) |
| `shine` | shine's licence only (`COPYING`, LGPL-2.0): Kalibre's own MP3 encoder, `Source/Framework/Mp3Encoder.*`, is shine's written again in C++ (0200) | commit ab5e352 | LGPL-2.0, used under its section 3 as GPL | github.com/toots/shine (20 December 2026, when its download went) |
| `lua` | Lua | 5.4.7 | MIT (in `lua.h`) | lua.org |
| `nlohmann` | JSON for Modern C++ | 3.12.0 | MIT | GitHub |
| `InstantVirtualInstrument`, `ScaleView` | the family's own plug-ins, the originals Kalibre's copies follow (built into the tests while JUCE was here; since 0199 layer 7, piece 9, kept for `tools/update_engines.py` only, their answers kept in `Tests/App/References/ivi/` and `family/`) | | GPL-3.0 | KallumS |

Copied into Kalibre on 16 December 2026 (0199, layer 7, piece 1) so the build
no longer reaches into JUCE's download for them: the same files, byte for byte. On 21
December (0201, step 11) FLAC, libogg, libvorbis, libopus, opusfile, libopusenc, zlib and the VST3 SDK were
put back to their makers' own files, compared with each release, and JUCE's
changes to them taken out. The Audio Unit SDK was moved on to Apple's 1.4.0 the same day.

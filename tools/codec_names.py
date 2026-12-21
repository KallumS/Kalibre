#!/usr/bin/env python3
"""Writes Source/Framework/codecs/CodecNames.h: "kf_" in front of every
global name in Kalibre's own copy of FLAC, libogg and libvorbis (0195,
layer 4) and of libopus and opusfile (layer 5), so no other copy in the
program can meet them.

Builds the codec files without the names, for both of the Mac's
processors (Apple silicon and Intel, which between them use every one of
FLAC's processor-specific files), lists each object's global names with
`nm`, and adds what's only built on Windows (win_utf8_io.c, read from the
source). Run it on a Mac after the codecs in ThirdParty/codecs change
(docs/framework/audio-files.md, "When it goes wrong"):

    python3 tools/codec_names.py
"""
import os, re, subprocess, sys, tempfile

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
carried = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, 'ThirdParty/codecs')   # since 0199 layer 7
codecs = os.path.join(root, 'Source/Framework/codecs')
names = set()

VORBIS = ['analysis', 'bitrate', 'block', 'codebook', 'envelope', 'floor0', 'floor1', 'info', 'lpc', 'lsp',
          'mapping0', 'mdct', 'psy', 'registry', 'res0', 'sharedbook', 'smallft', 'synthesis', 'vorbisenc',
          'vorbisfile', 'window']   # as cmake/App.cmake builds them, each on its own

with tempfile.TemporaryDirectory() as tmp:
    # Ogg's config_types.h, as cmake/App.cmake makes it from Ogg's own config_types.h.in.
    os.makedirs(os.path.join(tmp, 'ogg'))
    types = open(os.path.join(carried, 'ogg/include/ogg/config_types.h.in')).read()
    for key, value in (('INCLUDE_INTTYPES_H', '0'), ('INCLUDE_STDINT_H', '1'), ('INCLUDE_SYS_TYPES_H', '0'),
                       ('USIZE16', 'uint16_t'), ('USIZE32', 'uint32_t'), ('USIZE64', 'uint64_t'),
                       ('SIZE16', 'int16_t'), ('SIZE32', 'int32_t'), ('SIZE64', 'int64_t')):
        types = types.replace('@' + key + '@', value)
    open(os.path.join(tmp, 'ogg/config_types.h'), 'w').write(types)
    folders = ['-I' + codecs, '-I' + carried, '-I' + tmp] + ['-I' + os.path.join(carried, d) for d in
               ('flac/include', 'flac/src/libFLAC/include', 'ogg/include', 'vorbis/include')]
    sources = [(os.path.join(codecs, f), []) for f in ('KfFlac.c', 'KfFlacEncoder.c', 'KfOgg.c')]
    # libopus, opusfile and libopusenc, each file on its own, opened by the same small file
    # cmake/App.cmake makes for it (its lists read from there, so the two stay in step).
    cmake = open(os.path.join(root, 'cmake/App.cmake')).read()
    def cmakeList(name):
        return re.search(r'set\(' + name + r'\s+([^)]*)\)', cmake).group(1).split()
    opus = os.path.join(carried, 'opus')
    opusFolders = ['-I' + os.path.join(opus, d) for d in ('opus/include', 'opusfile/include', 'libopusenc/include')]
    def made(name, text):
        path = os.path.join(tmp, name.replace('/', '-'))
        open(path, 'w').write('#include "OpusSettings.h"\n' + text)
        return path
    version = cmakeList('_kalibre_opus_version')[0]
    neon, sse = cmakeList('_kalibre_opus_neon'), cmakeList('_kalibre_opus_sse')
    for f in cmakeList('_kalibre_opus_files') + neon + sse:
        guard = 'OPUS_ARM_PRESUME_NEON_INTR' if f in neon else 'OPUS_X86_PRESUME_SSE2' if f in sse else '1'
        text = f'#define PACKAGE_VERSION "{version}"\n#if {guard}\n#include "{os.path.join(opus, "opus", f)}"\n#endif\n'
        sources.append((made('opus-' + f, text), opusFolders + ['-I' + os.path.join(opus, 'opus', d) for d in ('', 'celt', 'silk', 'silk/float')]))
    for f in cmakeList('_kalibre_opusfile_files'):
        sources.append((made(f'opusfile-{f}.c', f'#include "{os.path.join(opus, "opusfile/src", f + ".c")}"\n'), opusFolders))
    version = cmakeList('_kalibre_opusenc_version')[0]
    for f in cmakeList('_kalibre_opusenc_files'):
        text = (f'#define PACKAGE_NAME "libopusenc"\n#define PACKAGE_VERSION "{version}"\n#define RANDOM_PREFIX libopusenc\n'
                f'#define OUTSIDE_SPEEX 1\n#include "{os.path.join(opus, "libopusenc/src", f + ".c")}"\n')
        sources.append((made(f'opusenc-{f}.c', text), opusFolders))
    sources += [(os.path.join(carried, 'vorbis/lib', f + '.c'), ['-I' + os.path.join(carried, 'vorbis/lib'),
                 '-include', os.path.join(codecs, 'CodecSettings.h'), '-include', 'tgmath.h']) for f in VORBIS]
    for arch in ('arm64', 'x86_64'):
        for source, first in sources:
            out = os.path.join(tmp, f'{os.path.basename(source)}-{arch}.o')
            subprocess.run(['clang', '-arch', arch, '-c', '-O1', '-w', '-DKF_CODEC_NAMES_OFF'] + folders + first + [source, '-o', out],
                           check=True)
            for line in subprocess.run(['nm', '-g', '-U', out], check=True, capture_output=True, text=True).stdout.splitlines():
                parts = line.split()
                if len(parts) == 3:
                    names.add(parts[2][1:] if parts[2].startswith('_') else parts[2])

# Windows only: FLAC's UTF-8 file functions.
win = open(os.path.join(carried, 'flac/src/share/win_utf8_io/win_utf8_io.c'), errors='replace').read()
for m in re.finditer(r'^(?!static)[A-Za-z_][\w \*]*?\b([A-Za-z_]\w*)\s*\([^;{]*\)\s*\{', win, re.M):
    names.add(m.group(1))

with open(os.path.join(codecs, 'CodecNames.h'), 'w') as f:
    f.write('// Made by tools/codec_names.py: "kf_" in front of every global name in\n'
            '// Kalibre\'s own copy of FLAC, libogg and libvorbis (0195, layer 4)\n'
            '// and of libopus and opusfile (layer 5).\n'
            '#pragma once\n\n')
    for n in sorted(names):
        f.write(f'#define {n} kf_{n}\n')
print(len(names), 'names')

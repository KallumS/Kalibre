#!/usr/bin/env python3
"""Writes Source/Framework/codecs/CodecNames.h: "kf_" in front of every
global name in Kalibre's own copy of FLAC, libogg and libvorbis (0195,
layer 4) and of libopus and opusfile (layer 5), so it and JUCE's copy can be
in one program.

Builds the codec files without the names, for both of the Mac's
processors (Apple silicon and Intel, which between them use every one of
FLAC's processor-specific files), lists each object's global names with
`nm`, and adds what's only built on Windows (win_utf8_io.c, read from the
source). Run it on a Mac after JUCE's codecs change, as when JUCE is updated
(docs/framework/audio-files.md, "When it goes wrong"):

    python3 tools/codec_names.py build/_deps/juce-src/modules
"""
import os, re, subprocess, sys, tempfile

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
modules = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, 'build/_deps/juce-src/modules')
codecs = os.path.join(root, 'Source/Framework/codecs')
names = set()

with tempfile.TemporaryDirectory() as tmp:
    for arch in ('arm64', 'x86_64'):
        for source, compiler in (('KfFlac.c', 'clang'), ('KfFlacEncoder.c', 'clang'), ('KfOgg.c', 'clang'), ('KfVorbis.cpp', 'clang++'),
                                 ('KfOpus.c', 'clang'), ('KfOpusFile.c', 'clang')):
            out = os.path.join(tmp, f'{source}-{arch}.o')
            args = [compiler, '-arch', arch, '-c', '-O1', '-DKF_CODEC_NAMES_OFF', '-I' + codecs, '-I' + modules,
                    os.path.join(codecs, source), '-o', out]
            if compiler == 'clang++':
                args.insert(1, '-std=c++20')
            subprocess.run(args, check=True)
            for line in subprocess.run(['nm', '-g', '-U', out], check=True, capture_output=True, text=True).stdout.splitlines():
                parts = line.split()
                if len(parts) == 3:
                    name = parts[2][1:] if parts[2].startswith('_') else parts[2]
                    if not name.startswith('_Z'):   # C++ names are kf::vorbis's already
                        names.add(name)

# Windows only: FLAC's UTF-8 file functions.
win = open(os.path.join(modules, 'juce_audio_formats/codecs/flac/win_utf8_io/win_utf8_io.c'), errors='replace').read()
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

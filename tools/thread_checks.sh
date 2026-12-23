#!/bin/sh
# Plays the engine's tests with ThreadSanitizer watching: two threads at the
# same thing at once, which ordinary tests rarely show (0220). On the Mac.
#
#   tools/thread_checks.sh <build folder> ["<filter>" ...]
#
# The first run builds everything again into <build folder> (about 500 MB, a
# quarter of an hour); after that, only what's changed. GitHub does the same
# for the core's tests ("Memory and threads (Linux)"). Left out: "a busy song
# plays… nothing allocated", which counts memory in a way the checker can't share.
set -u
cd "$(dirname "$0")/.." || exit 1
out=${1:?"say where to build"}; shift
[ $# -gt 0 ] || set -- "engine: " "ahead (0204): " "own graph (0193, layer 2): " "quick changes (0193, layer 3): " \
    "resting (0202)" "sample accurate: " "delay compensation: " "modulators: " "sidechain" "freeze" "container" "sampler: " "drum" \
    "clip launcher" "warping (0219)" "apart" "review (0220)"
[ -e "$out/build.ninja" ] || cmake -B "$out" -G Ninja -DCMAKE_CXX_FLAGS="-fsanitize=thread -O1 -g" -DCMAKE_C_FLAGS="-fsanitize=thread -O1 -g" || exit 1
cmake --build "$out" --target KalibreAppTests || exit 1
tests=$(find "$out/KalibreAppTests_artefacts" -name KalibreAppTests -type f | head -1)
bad=0
for f in "$@"; do
    files=$(mktemp -d); said=$(mktemp)   # its settings and songs in a folder of its own, never yours
    KALIBRE_FOLDERS=$files TSAN_OPTIONS="suppressions='$PWD/tools/thread_checks.txt' history_size=4 abort_on_error=0" "$tests" "$f" > "$said" 2>&1 < /dev/null
    found=$(grep -c "WARNING: ThreadSanitizer" "$said")
    echo "$f: $(grep -E 'tests passed|failure' "$said" | tail -1), $found report(s)"
    if [ "$found" -gt 0 ]; then bad=1; echo "  the reports: $said"; else rm -f "$said"; fi
    rm -rf "$files"
done
exit $bad

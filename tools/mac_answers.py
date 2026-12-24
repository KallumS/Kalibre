"""A macOS's own kept answers (0226): written by the tests on one macOS, then set beside another's.

  python3 -I tools/mac_answers.py write <KalibreAppTests> <out>        run the tests below, their answers and sound into <out>
  python3 -I tools/mac_answers.py compare <old> <new> <report.md>      how far <new> is from <old>, in dB, sound by sound

The tests: what changes with Apple's compiler, decoders, Audio Units and windows.
"""
import array, math, os, pathlib, re, subprocess, sys

TESTS = {
    "apple-units": "own hosting (0199, layer 4): Apple's own Audio Units",
    "lv2-window": "own LV2 (0199, layer 4): its window is chosen, made and opened",
    "fft": "stage 6 (0199, layer 3): Kalibre's own FFT gives JUCE's results",
    "opus-read": "audio files (0195, layer 5): hundreds of made-up Opus files",
    "any-file": "audio files (0195, layer 6): any file, of every kind",
    "system-files": "audio files (0195, layer 5): every MP3, M4A",
    "caf-files": "audio files (0195, layer 5): thousands of made-up CAF",
    "opus-written": "audio files (0199, layer 7, piece 8): Kalibre's own Ogg Vorbis and Opus writers",
    "settings-windows": "ui (0197, layer 7): the settings windows are Kalibre's own",
    "ivi-engine": "stage 6 (0199, layer 4): Instant Virtual Instrument's engine",
    "ivi-export": "stage 6 (0199, layer 4): Instant Virtual Instrument's export",
    "ivi-processor": "stage 6 (0199, layer 4): Instant Virtual Instrument's processor",
}


def write(binary, out):
    out = pathlib.Path(out).resolve()
    ran = 0
    for key, name in TESTS.items():
        to = out / key
        (to / "folders").mkdir(parents=True)
        (to / "pictures").mkdir()
        env = dict(os.environ, KALIBRE_FOLDERS=str(to / "folders"), KALIBRE_WRITE_ANSWERS=str(to), KALIBRE_OWN_PICTURES=str(to / "pictures"))
        try:
            r = subprocess.run([os.path.abspath(binary), name], env=env, capture_output=True, text=True, errors="replace", timeout=600)
            said = r.stdout + r.stderr
        except subprocess.TimeoutExpired:
            said = "TIMEOUT"
        (to / "said.txt").write_text(said, encoding="utf-8")
        last = [l for l in said.splitlines() if l.endswith("tests passed") or "failure(s) in" in l]
        ran += bool(last) and not last[-1].startswith("0 tests")
        subprocess.run(["rm", "-rf", str(to / "folders")])
        print(f"{key}: {last[-1] if last else 'no result'}", flush=True)
    return 0 if ran == len(TESTS) else 1


def sounds(folder):
    """{(label, which of it): (kind, channels, bytes)} in order."""
    found, nth = {}, {}
    index = folder / "raw.txt"
    if not index.exists():
        return found
    with open(folder / "raw.bin", "rb") as raw:
        for line in index.read_text(encoding="utf-8").splitlines():
            kind, size, channels, label = line.split("\t", 3)
            n = nth[label] = nth.get(label, -1) + 1
            found[(label, n)] = (kind, int(channels), raw.read(int(size)))
    return found


def numbers(kind, data):
    if kind == "floats":
        return array.array("f", data)
    at, fmt = data.find(b"data"), data.find(b"fmt ")
    if data[:4] == b"RIFF" and at > 0 and fmt > 0:   # a WAV: its samples, by its own format
        code, bits = int.from_bytes(data[fmt + 8:fmt + 10], "little"), int.from_bytes(data[fmt + 22:fmt + 24], "little")
        body = data[at + 8:at + 8 + int.from_bytes(data[at + 4:at + 8], "little")]
        if bits == 24:
            return [int.from_bytes(body[i:i + 3], "little", signed=True) / 8388608.0 for i in range(0, len(body) - 2, 3)]
        if bits == 16:
            return [v / 32768.0 for v in array.array("h", body[:len(body) // 2 * 2])]
        if bits == 32 and code != 1:
            return array.array("f", body[:len(body) // 4 * 4])
    return None


def db(x):
    return 20 * math.log10(x) if x > 0 else float("-inf")


def compare(old, new, report):
    old, new = pathlib.Path(old), pathlib.Path(new)
    lines = ["# A macOS's answers beside another's", "", f"Old: `{old.name}`. New: `{new.name}`. The most any sample differs by, in dB below the loudest sample of the same sound (and of full scale).", ""]
    for key in TESTS:
        a, b = sounds(old / key), sounds(new / key)
        both = [k for k in b if k in a]
        rows, same, words = [], 0, 0
        for k in both:
            if a[k][2] == b[k][2]:
                same += 1
                continue
            x, y = numbers(a[k][0], a[k][2]), numbers(b[k][0], b[k][2])
            if x is None or y is None:
                rows.append((float("inf"), float("inf"), k, "bytes that aren't sound"))
                continue
            if len(x) != len(y):
                rows.append((float("inf"), float("inf"), k, f"{len(x)} numbers, now {len(y)}"))
                continue
            apart = [abs(p - q) for p, q in zip(x, y) if p != q and math.isfinite(p) and math.isfinite(q)]
            worst, loud = max(apart, default=0.0), max((abs(p) for p in x if math.isfinite(p)), default=0.0)
            mean = math.sqrt(sum(d * d for d in apart) / len(x)) if len(x) else 0.0
            rows.append((db(worst / loud) if loud > 0 else db(worst), db(worst), k, f"average {db(mean):.1f} dB of full scale"))
        rows.sort(key=lambda r: -r[0])
        only = [k for k in a if k not in b], [k for k in b if k not in a]
        over = [r for r in rows if max(r[0], r[1]) > -120]
        lines += [f"## {key}", "", f"{len(both)} sounds in both: {same} the same to the bit, {len(rows)} apart, {len(over)} of them by more than -120 dB."
                  + (f" The furthest: {rows[0][0]:.1f} dB of its loudest, {rows[0][1]:.1f} dB of full scale." if rows else "")]
        for which, ks in zip(("Only in the old", "Only in the new"), only):
            if ks:
                lines.append(f"{which}: {len(ks)} (" + ", ".join(f"{k[0]} {k[1]}" for k in ks[:12]) + ")")
        lines += [f"- {r[2][0]} (sound {r[2][1]}): {r[0]:.1f} dB of its loudest, {r[1]:.1f} dB of full scale; {r[3]}" for r in rows[:400] if max(r[0], r[1]) > -120]
        # the words kept, line by line (fingerprints aside)
        for f in sorted((new / key).rglob("*.txt")):
            rel = f.relative_to(new / key)
            if rel.name in ("raw.txt", "said.txt"):
                continue
            g = old / key / rel
            m, n = (g.read_text(encoding="utf-8", errors="replace").splitlines() if g.exists() else []), f.read_text(encoding="utf-8", errors="replace").splitlines()
            apart = [i for i in range(max(len(m), len(n))) if (m[i:i + 1] or ["(none)"]) != (n[i:i + 1] or ["(none)"])]
            lines.append(f"- kept lines, `{rel}`: {len(n)}, {len(apart)} apart")
            shown = [i for i in apart if not re.fullmatch(r"#?[0-9a-f]{16}", (n[i:i + 1] or ["x"])[0]) and not (n[i:i + 1] or [""])[0].startswith(("~ ", "sound "))]
            lines += [f"  - {i}: `{(m[i:i + 1] or ['(none)'])[0][:160]}` now `{(n[i:i + 1] or ['(none)'])[0][:160]}`" for i in shown[:20]]
        lines.append("")
    text = "\n".join(lines) + "\n"
    pathlib.Path(report).write_text(text, encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "write":
        sys.exit(write(sys.argv[2], sys.argv[3]))
    if len(sys.argv) == 5 and sys.argv[1] == "compare":
        sys.exit(compare(*sys.argv[2:]))
    sys.exit(__doc__)

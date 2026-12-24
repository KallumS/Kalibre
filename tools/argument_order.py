"""A call that gives something away in one argument and reads it in another.

    python3 tools/argument_order.py

C++ doesn't say which argument is worked out first: Clang (the Mac) goes left to
right, GCC and MSVC (Linux, Windows) often right to left. So
`when (! four.empty(), row (std::move (four)))` is right on the Mac, and always
nothing on the other two (Build 943: the mixer's version buttons). Lists in curly
brackets go left to right everywhere, and aren't looked at.
"""
import pathlib, re, sys

root = pathlib.Path(__file__).resolve().parent.parent
found = 0
for f in sorted(p for d in ("Source", "Tests") for p in (root / d).rglob("*") if p.suffix in (".cpp", ".h", ".mm")):
    s = f.read_text(encoding="utf-8", errors="replace")
    blank = lambda m: re.sub(r"[^\n]", " ", m.group())
    s = re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])\'', blank, s, flags=re.S)
    pair, stack = {}, []
    for i, ch in enumerate(s):
        if ch in "([{": stack.append(i)
        elif ch in ")]}" and stack: pair[stack.pop()] = i
    parent = {}
    stack = []
    for i, ch in enumerate(s):
        if ch in "([{": parent[i] = stack[-1] if stack else None; stack.append(i)
        elif ch in ")]}" and stack: stack.pop()
    for m in re.finditer(r"std::move \((\w+)\)", s):
        name, at = m.group(1), m.start()
        o = parent.get(m.end(1) - len(name) - 1)
        while o is not None and o in pair:
            if s[o] == "{" and re.search(r"[)\w]\s*$|\)\s*(mutable|const|noexcept|override)?\s*$", s[max(0, o - 40):o]) and ";" in s[o:pair[o]]: break  # a body
            if s[o] == "(" and re.search(r"[\w>\]]\s*$", s[max(0, o - 20):o]) and not re.search(r"\b(if|for|while|switch|return)\s*$", s[max(0, o - 20):o]):
                parts, start, i = [], o + 1, o + 1
                while i < pair[o]:
                    if s[i] in "([{" and i in pair: i = pair[i]
                    elif s[i] == ",": parts.append((start, i)); start = i + 1
                    i += 1
                parts.append((start, pair[o]))
                for a, b in parts:
                    if not a <= at < b and re.search(r"(?<![\w.>:])" + name + r"\b(?!\s*=[^=])", s[a:b]) and ";" not in s[o:pair[o]].split("{")[0]:
                        print(f"{f.relative_to(root)}:{s.count(chr(10), 0, at) + 1}: {name}: {' '.join(s[o:pair[o] + 1].split())[:150]}")
                        found += 1
                        break
            o = parent.get(o)
print(f"{found} found")
sys.exit(1 if found else 0)

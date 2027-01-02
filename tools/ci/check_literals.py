#!/usr/bin/env python3
"""Keeps the engine buildable with Visual Studio 2022 (MSVC 19.4x), which refuses a
string literal piece over 16,380 bytes and a whole literal (adjacent pieces joined)
over 65,535 (error C2026). Newer compilers take longer ones, so CI alone wouldn't notice.

  python tools/ci/check_literals.py          check engine/ and game/ (exit 1 if any is too long)
  python tools/ci/check_literals.py --fix    split every too-long `constexpr const char* kX = R"TAG(...)TAG";`
                                             into an `inline const std::string kX` joined from pieces of
                                             at most ~12 KB, cut at line ends (the text stays the same)
"""
import pathlib
import re
import sys

PIECE = 16000   # MSVC: 16,380 bytes a piece (a little headroom)
WHOLE = 65000   # MSVC: 65,535 bytes after joining
CHUNK = 12000   # what --fix cuts to
ROOTS = ["engine", "game", "tests", "tools"]
SUFFIXES = {".cpp", ".h", ".hpp", ".inl"}
RAW = re.compile(r'R"([A-Za-z0-9_]{0,16})\((.*?)\)\1"', re.S)
DECL = re.compile(r'constexpr const char\* (k\w+) = R"([A-Za-z0-9_]{0,16})\((.*?)\)\2";', re.S)


def pieces(text):
    out, start = [], 0
    while len(text[start:].encode("utf-8")) > CHUNK:
        cut = text.rfind("\n", start, start + CHUNK)
        if cut <= start:
            cut = start + CHUNK - 1
        out.append(text[start:cut + 1])
        start = cut + 1
    out.append(text[start:])
    return out


def fix(path, src):
    def repl(m):
        name, tag, body = m.group(1), m.group(2), m.group(3)
        if len(body.encode("utf-8")) <= PIECE:
            return m.group(0)
        parts = pieces(body)
        joined = ' +\n'.join('R"%s(%s)%s"' % (tag, p, tag) for p in parts)
        return ('// (joined from pieces: Visual Studio 2022 refuses one literal over 16 KB, tools/ci/check_literals.py)\n'
                'inline const std::string %s = std::string(%s;' % (name, joined.replace(' +\n', ') +\n', 1)))
    return DECL.sub(repl, src)


def main():
    fixing = "--fix" in sys.argv
    repo = pathlib.Path(__file__).resolve().parents[2]
    bad = 0
    for root in ROOTS:
        for p in sorted((repo / root).rglob("*")):
            if p.suffix not in SUFFIXES or not p.is_file():
                continue
            src = p.read_text(encoding="utf-8", errors="replace")
            if fixing:
                new = fix(p, src)
                if new != src:
                    p.write_text(new, encoding="utf-8", newline="")
                    print(f"split: {p.relative_to(repo)}")
                    src = new
            for m in RAW.finditer(src):
                n = len(m.group(2).encode("utf-8"))
                if n > PIECE:
                    line = src.count("\n", 0, m.start()) + 1
                    print(f"{p.relative_to(repo)}:{line}: string literal piece of {n} bytes (Visual Studio 2022 stops at 16,380)")
                    bad += 1
            # Adjacent pieces with nothing but space between them are one literal to the compiler.
            for m in re.finditer(r'(?:R"([A-Za-z0-9_]{0,16})\(.*?\)\1"\s*){2,}', src, re.S):
                n = sum(len(x.group(2).encode("utf-8")) for x in RAW.finditer(m.group(0)))
                if n > WHOLE:
                    line = src.count("\n", 0, m.start()) + 1
                    print(f"{p.relative_to(repo)}:{line}: adjacent string literals join to {n} bytes (limit 65,535)")
                    bad += 1
    if bad:
        print(f"{bad} literal(s) too long for Visual Studio 2022: run python tools/ci/check_literals.py --fix")
        return 1
    print("String literals: all within Visual Studio 2022's limits")
    return 0


if __name__ == "__main__":
    sys.exit(main())

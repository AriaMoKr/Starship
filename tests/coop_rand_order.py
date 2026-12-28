#!/usr/bin/env python3
"""Checks that the game draws its random numbers in the same order with every compiler.

Where one statement asks for several random numbers, C leaves it to the compiler which one it takes first. Microsoft's
(the Windows version) goes from the last to the first, Clang (Android, macOS) from the first to the last. Copies of the
game that play together (src/port/net/CoopNet.h) would get other numbers then, and that's another game. So RAND_ORDER(n)
stands in front of such a statement (include/macros.h), and gives out its n numbers in the order of Windows. (GCC mostly
does the same as Microsoft's. In four places it didn't, and there the numbers are drawn one by one now.)

  python tests/coop_rand_order.py

lists the statements that ask for several numbers, but have no RAND_ORDER, or one with a wrong number. The result is 0 if
there are none. Whoever adds such a statement puts RAND_ORDER in front, with the number of RAND_...s in it.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DRAW = re.compile(r"\b(?:RAND_(?!ORDER)\w+|Rand_ZeroOne(?:Seeded)?)\s*\(")
# In these, both compilers begin with the first one: one number chooses the sign, the next one says how much. (The last
# line: only one of the two is ever drawn)
FINE = (re.compile(r"\(\(Rand_ZeroOne\(\) < 0\.5f\) \? -1(?:\.0f)? : 1(?:\.0f)?\) \* "),
        re.compile(r"\) \? RAND_\w+\([^)]*\)[^?:]* : RAND_\w+\([^)]*\)[^?:]*$"))


def without_comments(text):
    """The same text with the same lines, but empty where a comment or a string was"""
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'',
                  lambda found: re.sub(r"[^\n]", " ", found[0]), text, flags=re.S)


def statements(text):
    start, depth = 0, 0
    for at, char in enumerate(text):
        depth += (char == "(") - (char == ")")
        if char in ";{}" and (depth <= 0 or char == ";"):
            yield start, text[start:at]
            start = at + 1
            depth = depth if char == ";" else 0


def main():
    wrong = several = 0
    for folder in ("engine", "overlays", "sys", "mods", "port/mods"):
        for place, _, names in os.walk(os.path.join(ROOT, "src", *folder.split("/"))):
            for name in sorted(names):
                if not name.endswith((".c", ".inc", ".h")):
                    continue
                path = os.path.join(place, name)
                short = os.path.relpath(path, ROOT).replace(os.sep, "/")
                with open(path, encoding="utf-8", errors="replace") as file:
                    text = without_comments(file.read())
                before = ""
                for start, statement in statements(text):
                    words = " ".join(statement.split())
                    count = len(DRAW.findall(statement))
                    marker = re.search(r"\bRAND_ORDER(?:_SEEDED)?\((\d+)\)$", before)
                    before = words
                    if words.startswith("#") or count < 2 or any(fine.search(words) for fine in FINE):
                        continue
                    several += 1
                    given = int(marker[1]) if marker else 0
                    if given != count:
                        wrong += 1
                        line = text.count("\n", 0, start + len(statement) - len(statement.lstrip())) + 1
                        print(f"{short}:{line}: {count} random numbers, "
                              f"{f'but RAND_ORDER({given})' if marker else 'without RAND_ORDER'}: {words[:90]}")
    print(f"{several} statements ask for several random numbers, {wrong} of them without the right RAND_ORDER")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())

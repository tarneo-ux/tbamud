#!/usr/bin/env python3
"""Convert stock tbaMUD object files to the 3.5 armor class and saves.

Stock objects count armor class down in tenths and have five percentage saves,
where a lower number is better. The game now counts both up in whole points and
has three saves. This rewrites the "A" (affect) entries that need it:

    17 armor class          -> 17 deflection bonus
    20 paralysis            -> 20 Fortitude
    21 rods and staves      -> 22 Will
    22 petrification        -> 20 Fortitude
    23 breath               -> 21 Reflex
    24 spells               -> 22 Will

A modifier changes sign, and each 5 points or part of 5 become 1.

The zones in lib/world/obj are converted already. Run this once, and only once,
on a stock .obj file from elsewhere:

    python3 tools/convert_objects_35.py path/to/file.obj ...
"""
import re
import sys

LOCATIONS = {17: 17, 20: 20, 21: 22, 22: 20, 23: 21, 24: 22}


def convert_modifier(value):
    size = (abs(value) + 4) // 5
    return size if value < 0 else -size


def convert(text):
    """Return the converted text and how many entries changed."""
    lines = text.split("\n")
    changed = 0
    for i in range(len(lines) - 1):
        if lines[i].strip() != "A":
            continue
        entry = re.fullmatch(r"\s*(\d+)\s+(-?\d+)\s*?(\r?)", lines[i + 1])
        if not entry or int(entry[1]) not in LOCATIONS:
            continue
        lines[i + 1] = "%d %d%s" % (LOCATIONS[int(entry[1])],
                                    convert_modifier(int(entry[2])), entry[3])
        changed += 1
    return "\n".join(lines), changed


def main(paths):
    if not paths:
        sys.exit(__doc__)
    for path in paths:
        with open(path, encoding="latin-1", newline="") as f:
            text, changed = convert(f.read())
        if changed:
            with open(path, "w", encoding="latin-1", newline="") as f:
                f.write(text)
            print("%s: %d converted" % (path, changed))


if __name__ == "__main__":
    main(sys.argv[1:])

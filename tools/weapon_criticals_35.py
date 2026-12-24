#!/usr/bin/env python3
"""Give stock tbaMUD weapons the critical hits of the SRD.

A weapon's first value was unused in stock tbaMUD, and files have leftover
numbers there. It is now the type of critical hit, one of the CRIT_ numbers in
src/d20.h. This sets it from the weapon's name ("a rusty scimitar"), or from
its attack type when the name says nothing.

The zones in lib/world/obj are done already. To do stock .obj files from
elsewhere, which also replaces any type a builder has picked in oedit:

    python3 tools/weapon_criticals_35.py path/to/file.obj ...
"""
import re
import sys

ITEM_WEAPON = "5"
CRIT_20_X2, CRIT_19_X2, CRIT_18_X2, CRIT_20_X3, CRIT_20_X4 = range(5)

# The first one found in the name wins, wherever it is in this list.
NAMES = {
    CRIT_20_X2: r"mace|\w*staff|whip|club|flail|trident|sickle|dart",
    CRIT_19_X2: r"\w*sword|\w*knife|dagger|dirk|stiletto|kris|blade|claymore"
                r"|katana|cleaver|crossbow",
    CRIT_18_X2: r"rapier|scimitar|sabre|saber|falchion|kukri|cutlass",
    CRIT_20_X3: r"\w*axe|hatchet|tomahawk|spear|lance|pike|javelin|halberd"
                r"|bardiche|guisarme|glaive|ranseur|\w*hammer|bow|longbow"
                r"|shortbow",
    CRIT_20_X4: r"pick|pickaxe|scythe",
}
NAME = re.compile(r"\b(?:%s)s?\b" % "|".join(
    "(%s)" % words for words in NAMES.values()))
ATTACKS = {"3": CRIT_19_X2, "14": CRIT_19_X2}  # slash and stab


def critical_type(name, attack):
    name = re.sub(r"[@\t].", "", name).lower()  # color codes
    # "pickaxe" also ends in "axe".
    name = name.replace("pickaxe", "pick")
    found = NAME.search(name)
    if found:
        return list(NAMES)[found.lastindex - 1]
    return ATTACKS.get(attack, CRIT_20_X2)


def convert(text):
    """Return the converted text and how many weapons it has."""
    lines = text.split("\n")
    weapons = 0
    for start, line in enumerate(lines):
        if not re.fullmatch(r"#\d+\s*", line):
            continue
        # Four strings, each ending in a ~, come before the type line.
        i, strings = start, 0
        while strings < 4 and i + 3 < len(lines):
            i += 1
            strings += lines[i].count("~")
        values = re.fullmatch(r"\s*-?\d+(\s+-?\d+\s+-?\d+\s+(-?\d+).*)",
                              lines[i + 2], re.DOTALL)
        if lines[i + 1].split()[:1] != [ITEM_WEAPON] or not values:
            continue
        name = lines[start + 2].rstrip("\r~")
        lines[i + 2] = "%d%s" % (critical_type(name, values[2]), values[1])
        weapons += 1
    return "\n".join(lines), weapons


def main(paths):
    if not paths:
        sys.exit(__doc__)
    for path in paths:
        with open(path, encoding="latin-1", newline="") as f:
            text, weapons = convert(f.read())
        if weapons:
            with open(path, "w", encoding="latin-1", newline="") as f:
                f.write(text)
            print("%s: %d weapons" % (path, weapons))


if __name__ == "__main__":
    main(sys.argv[1:])

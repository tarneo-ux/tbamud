#!/usr/bin/env python3
"""Give stock tbaMUD weapons the damage dice and critical hits of the 3.5 SRD.

A weapon's kind comes from its name ("a rusty scimitar"), or from its attack
type when the name says nothing. That sets its critical hit, one of the CRIT_
numbers in src/structs.h, in the first value, which stock tbaMUD never used.

The kind also sets its dice. A stock weapon stronger than its kind moves up
the SRD's damage steps for larger weapons (a longsword goes 1d8, 2d6, 3d6, 4d6,
6d6, 8d6) to whichever is closest to its old average, so better weapons are
still better. No weapon goes below the dice of its kind, except the ones that
always did a single point of damage.

The zones in lib/world/obj are converted already. Run this once, and only once,
on a stock .obj file from elsewhere:

    python3 tools/weapons_35.py path/to/file.obj ...
"""
import re
import sys

ITEM_WEAPON = "5"
CRIT_20_X2, CRIT_19_X2, CRIT_18_X2, CRIT_20_X3, CRIT_20_X4 = range(5)

STEPS = {
    "1d3": ["1d3", "1d4", "1d6", "1d8", "2d6", "3d6", "4d6", "6d6", "8d6"],
    "1d4": ["1d4", "1d6", "1d8", "2d6", "3d6", "4d6", "6d6", "8d6"],
    "1d6": ["1d6", "1d8", "2d6", "3d6", "4d6", "6d6", "8d6"],
    "1d8": ["1d8", "2d6", "3d6", "4d6", "6d6", "8d6"],
    "2d4": ["2d4", "2d6", "3d6", "4d6", "6d6", "8d6"],
    "1d10": ["1d10", "2d8", "3d8", "4d8", "6d8"],
    "1d12": ["1d12", "3d6", "4d6", "6d6", "8d6"],
    "2d6": ["2d6", "3d6", "4d6", "6d6", "8d6"],
}

# The first row to match the name wins, so the longer names come first.
KINDS = [
    (r"great ?sword|two-handed sword|claymore", "2d6", CRIT_19_X2),
    (r"bastard ?sword|katana", "1d10", CRIT_19_X2),
    (r"short ?sword|small sword", "1d6", CRIT_19_X2),
    (r"pick|pickaxe|icepick", "1d6", CRIT_20_X4),
    (r"scythe", "2d4", CRIT_20_X4),
    (r"rapier|foil|epee", "1d6", CRIT_18_X2),
    (r"scimitar|sabre|saber|lightsabre|cutlass", "1d6", CRIT_18_X2),
    (r"falchion", "2d4", CRIT_18_X2),
    (r"kukri", "1d4", CRIT_18_X2),
    (r"battle ?axe|poleaxe", "1d8", CRIT_20_X3),
    (r"great ?axe", "1d12", CRIT_20_X3),
    (r"hand ?axe|hatchet|tomahawk", "1d6", CRIT_20_X3),
    (r"halberd|bardiche|glaive|lochaber|polearm", "1d10", CRIT_20_X3),
    (r"(?:bill-)?guisarme|ranseur|fauchard|bec de corbin", "2d4", CRIT_20_X3),
    (r"(?:awl-)?pike|spear|lance", "1d8", CRIT_20_X3),
    (r"javelin", "1d6", CRIT_20_X2),
    (r"warhammer|war hammer|axe", "1d8", CRIT_20_X3),
    (r"long ?bow", "1d8", CRIT_20_X3),
    (r"short ?bow|bow", "1d6", CRIT_20_X3),
    (r"crossbow|arbalest", "1d8", CRIT_19_X2),
    (r"trident|mace|venommace|morning ?star|flail", "1d8", CRIT_20_X2),
    (r"\w*staff|club|cudgel|nightstick|baton|sickle", "1d6", CRIT_20_X2),
    (r"hammer|mallet|maul", "1d6", CRIT_20_X2),
    (r"whip|bullwhip", "1d3", CRIT_20_X2),
    (r"dart|sling|slingshot", "1d4", CRIT_20_X2),
    (r"\w*dagger|dirk|stiletto|kris|\w*knife|cleaver", "1d4", CRIT_19_X2),
    (r"\w*sword|\w*blade", "1d8", CRIT_19_X2),
]
KINDS = [(re.compile(r"\b(?:%s)s?\b" % names), dice, crit)
         for names, dice, crit in KINDS]

# By attack type, as numbered in attack_hit_text in src/fight.c.
SLASH, PIERCE, STAB = "3", "11", "14"
ATTACKS = {
    SLASH: ("1d6", CRIT_19_X2),
    PIERCE: ("1d4", CRIT_19_X2),
    STAB: ("1d4", CRIT_19_X2),
}
OTHER = ("1d6", CRIT_20_X2)


def kind_of(name, attack):
    """The base dice and critical hit of a weapon."""
    name = re.sub(r"[@\t].", "", name).lower()  # color codes
    for pattern, dice, crit in KINDS:
        if pattern.search(name):
            return dice, crit
    return ATTACKS.get(attack, OTHER)


def average(dice):
    count, size = map(int, dice.split("d"))
    return count * (size + 1) / 2


def convert_weapon(name, count, size, attack):
    """Return the type of critical hit and the dice for a stock weapon."""
    base, crit = kind_of(name, attack)
    old = count * (size + 1) / 2
    if old <= 1:
        return crit, count, size    # a prop, or a joke
    dice = min(STEPS[base], key=lambda d: abs(average(d) - old))
    return (crit, *map(int, dice.split("d")))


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
        values = re.fullmatch(r"\s*-?\d+\s+(-?\d+)\s+(-?\d+)\s+(-?\d+)(.*)",
                              lines[i + 2], re.DOTALL)
        if lines[i + 1].split()[:1] != [ITEM_WEAPON] or not values:
            continue
        # The name is the second string, after the keywords.
        name = "\n".join(lines[start + 1:i + 1]).split("~")[1].strip()
        crit, count, size = convert_weapon(
            name, int(values[1]), int(values[2]), values[3])
        lines[i + 2] = "%d %d %d %s%s" % (crit, count, size, values[3],
                                          values[4])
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

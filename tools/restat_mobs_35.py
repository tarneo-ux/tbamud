#!/usr/bin/env python3
"""Rescale stock tbaMUD monsters to levels 1-50 and the 3.5 table.

Stock monsters stop around level 30 and follow the stock formulas for hit
points, damage, THAC0 and armor class. The game now has monsters of level 1 to
50, with bosses up to 55, measured against the table in src/moblevel.c. For
every monster this rewrites

    level       1-30 becomes 1-50, and 31 or more becomes 52-55
    the rest    the table's numbers for the new level

A monster that was tougher or weaker than the stock formulas stays tougher or
weaker than the table by the same measure, within limits. Gold is left alone.
Give it a .zon file and it rescales the zone's recommended levels.

The zones in lib/world are converted already. Run this once, and only once, on
stock .mob and .zon files from elsewhere:

    python3 tools/restat_mobs_35.py path/to/file.mob path/to/file.zon ...

After changing the table in src/moblevel.c, this puts every monster in a file
exactly on it, whatever its numbers were. Levels stay as they are:

    python3 tools/restat_mobs_35.py --table path/to/file.mob ...
"""
import os
import re
import sys

MAX_MORTAL, NEW_MAX, MAX_MOB = 30, 50, 55
SIZE_MODIFIERS = (8, 4, 2, 1, 0, -1, -2, -4, -8)
SIZE_FINE, SIZE_MEDIUM, SIZE_COLOSSAL = -4, 0, 4
DEFAULT_STR = 11

TABLE_ROW = re.compile(r"/\*\s*(\d+)\s*\*/\s*\{([-\d,\s]+)\}")
# level thac0 ac hp damage, then gold and experience on the next line
STATS = re.compile(r"\s*(\d+)\s+(-?\d+)\s+(-?\d+)\s+(\d+)d(\d+)\+(-?\d+)"
                   r"\s+(\d+)d(\d+)\+(-?\d+)\s*?(\r?)")
GOLD_EXP = re.compile(r"\s*(-?\d+)\s+(-?\d+)\s*?(\r?)")
ESPEC = re.compile(r"\s*(Str|Size)\s*:\s*(-?\d+)\s*")
ZONE = re.compile(r"(\d+ \d+ \d+ \d+ \S+ \S+ \S+ \S+) (-?\d+) (-?\d+)(\s*)")


def read_table():
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                        os.pardir, "src", "moblevel.c")
    with open(path, encoding="latin-1") as f:
        rows = {int(level): [int(n) for n in row.split(",")]
                for level, row in TABLE_ROW.findall(f.read())}
    if sorted(rows) != list(range(1, MAX_MOB + 1)):
        sys.exit("%s: expected a row for each level 1 to %d" % (path, MAX_MOB))
    return rows


def clamp(value, low, high):
    return max(low, min(high, value))


def average(count, size, add):
    return count * (size + 1) / 2 + add


def new_level(level):
    if level < 1:
        return 1
    return min(MAX_MOB, round(1 + (level - 1) * (NEW_MAX - 1) / (MAX_MORTAL - 1)))


def stock_numbers(level):
    """What stock medit gave a monster: hp, damage, attack, AC, experience."""
    level = max(1, level)
    dice = max(1, level // 5)
    sides = max(2, level // 6)
    return (average(dice, dice, level * 10),
            average(max(1, level // 6), sides, level // 6),
            level // 3, 10 + level * 6 // 10, level * level * 100)


def with_average(total, count, size, add):
    """Dice like the ones given, with their bonus moved to average total."""
    bonus = round(total - average(count, size, 0))
    if bonus < min(0, add):
        return 1, max(1, round(2 * total) - 1), 0
    return count, size, bonus


def restat(stats, exp, strength, size, table, to_table):
    level, thac0, ac_column = stats[:3]
    target_level = clamp(level, 1, MAX_MOB) if to_table else new_level(level)
    attack, ac, hn, hs, ha, dn, ds, da, target_exp = table[target_level]
    hit_points = average(hn, hs, ha)
    damage = average(dn, ds, da)

    if not to_table:
        old = stock_numbers(level)
        old_hit_points = average(*stats[3:6])
        if old_hit_points <= 1:
            hit_points = 1      # a prop, meant to fall over
        else:
            hit_points *= clamp(old_hit_points / old[0], 0.25, 5)
        damage *= clamp(average(*stats[6:9]) / old[1], 0.5, 2)
        attack += clamp(20 - thac0 - old[2], -5, 5)
        ac += clamp(20 - ac_column - old[3], -5, 5)
        target_exp = round(target_exp * clamp(exp / old[4], 0, 2))

    hn, hs, ha = with_average(hit_points, hn, hs, ha)
    dn, ds, da = with_average(damage, dn, ds, da)
    # The table has totals, and the game adds strength and size to these.
    strength_mod = (strength - 10) // 2
    size_mod = SIZE_MODIFIERS[clamp(size, SIZE_FINE, SIZE_COLOSSAL) - SIZE_FINE]
    base_attack = attack - strength_mod - size_mod
    return ("%d %d %d %dd%d+%d %dd%d+%d" % (
        target_level, 20 - base_attack, 20 - ac, hn, hs, ha,
        dn, ds, da - strength_mod), target_exp)


def convert_mobs(text, table, to_table):
    lines = text.split("\n")
    changed = 0
    for i in range(len(lines) - 1):
        stats = STATS.fullmatch(lines[i])
        money = GOLD_EXP.fullmatch(lines[i + 1])
        if not stats or not money:
            continue
        strength, size = DEFAULT_STR, SIZE_MEDIUM
        for line in lines[i + 3:]:
            if line.strip() == "E" or line[:1] in "#$":
                break
            espec = ESPEC.fullmatch(line)
            if espec and espec[1] == "Str":
                strength = int(espec[2])
            elif espec:
                size = int(espec[2])
        first, exp = restat([int(n) for n in stats.groups()[:9]], int(money[2]),
                            strength, size, table, to_table)
        lines[i] = first + stats[10]
        lines[i + 1] = "%s %d%s" % (money[1], exp, money[3])
        changed += 1
    return "\n".join(lines), changed


def convert_zone(text):
    """Only the first line of numbers has the recommended levels."""
    lines = text.split("\n")
    for i, line in enumerate(lines):
        numbers = ZONE.fullmatch(line)
        if numbers:
            low, high = (new_level(int(n)) if int(n) > 0 else int(n)
                         for n in numbers.group(2, 3))
            lines[i] = "%s %d %d%s" % (numbers[1], low, high, numbers[4])
            return "\n".join(lines), 1
    return text, 0


def main(paths):
    to_table = "--table" in paths
    paths = [path for path in paths if path != "--table"]
    if not paths:
        sys.exit(__doc__)
    table = read_table()
    for path in paths:
        with open(path, encoding="latin-1", newline="") as f:
            text = f.read()
        if path.endswith(".zon"):
            text, changed = (text, 0) if to_table else convert_zone(text)
        else:
            text, changed = convert_mobs(text, table, to_table)
        if changed:
            with open(path, "w", encoding="latin-1", newline="") as f:
                f.write(text)
            print("%s: %d converted" % (path, changed))


if __name__ == "__main__":
    main(sys.argv[1:])

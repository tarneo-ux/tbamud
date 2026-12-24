#!/usr/bin/env python3
"""Move stock tbaMUD's thirty mortal levels to fifty.

Mortal levels used to end at 30, with immortals from 31 to 34. Mortals now have
50 levels and immortals are 51 to 54. This moves the levels in data files:

  .obj       the least level to use an object, and the caster level of its
             spells if it is a scroll, wand, staff or potion
  .trg       triggers that pick a spell by the level of whoever they strike.
             Triggers that test %actor.level% in other ways are left alone, and
             listed, for someone to decide what they were meant to say.
  .qst       the levels a quest is for
  help.hlp   the least level to read each entry

The files that come with the game are done already, and doing one twice moves
its levels twice. To do files from elsewhere:

    python3 tools/levels_50.py path/to/file ...
"""
import re
import sys

OLD_IMMORTAL, NEW_IMMORTAL = 31, 51
MAGIC_ITEMS = ("2", "3", "4", "10")  # scroll, wand, staff, potion
SWITCH = re.compile(r"^(\s*)switch %actor\.level%(\r?)$", re.MULTILINE)
LEVEL_TEST = re.compile(r"%actor\.level%\s*(?:[<>]=?|==|!=)\s*(\d+)")


def new_level(level):
    """Level 1 stays 1 and 30 becomes 50. 0 means that there is no limit."""
    if level < 1:
        return level
    if level >= OLD_IMMORTAL:
        return level + NEW_IMMORTAL - OLD_IMMORTAL
    return 1 + round((level - 1) * 49 / 29)


def replace_number(line, which):
    """Move the level that is one of the numbers on a line."""
    numbers = list(re.finditer(r"-?\d+", line))
    if which >= len(numbers):
        return line
    found = numbers[which]
    return "%s%d%s" % (line[:found.start()], new_level(int(found[0])), line[found.end():])


def convert_objects(text):
    lines = text.split("\n")
    for start, line in enumerate(lines):
        if not re.fullmatch(r"#\d+\s*", line):
            continue
        # Four strings, each ending in a ~, come before the type line.
        i, strings = start, 0
        while strings < 4 and i + 3 < len(lines):
            i += 1
            strings += lines[i].count("~")
        if lines[i + 1].split()[:1] and lines[i + 1].split()[0] in MAGIC_ITEMS:
            lines[i + 2] = replace_number(lines[i + 2], 0)
        lines[i + 3] = replace_number(lines[i + 3], 3)
    return "\n".join(lines)


def convert_triggers(text):
    return SWITCH.sub(
        r"\1* These cases were laid out for thirty levels.\2\n"
        r"\1eval spell_level (%actor.level% * 3 + 4) / 5\2\n"
        r"\1switch %spell_level%\2", text)


def convert_help(text):
    return re.sub(r"^#(\d+)(?=\r?$)", lambda m: "#%d" % new_level(int(m[1])), text,
                  flags=re.MULTILINE)


def convert_quests(text):
    """The line after a quest's seven numbers has its lowest and highest level."""
    lines = text.split("\n")
    for i, line in enumerate(lines):
        if (re.fullmatch(r"-?\d+( -?\d+){6}\s*", line) and i > 0 and lines[i - 1].endswith(("~", "~\r"))
                and i + 1 < len(lines)):
            lines[i + 1] = replace_number(replace_number(lines[i + 1], 2), 3)
    return "\n".join(lines)


def main(paths):
    if not paths:
        sys.exit(__doc__)
    for path in paths:
        convert = (convert_objects if path.endswith(".obj") else
                   convert_triggers if path.endswith(".trg") else
                   convert_quests if path.endswith(".qst") else
                   convert_help if path.endswith(".hlp") else None)
        if not convert:
            sys.exit("%s: do not know what to do with this file" % path)
        with open(path, encoding="latin-1", newline="") as f:
            old = f.read()
        new = convert(old)
        if new != old:
            with open(path, "w", encoding="latin-1", newline="") as f:
                f.write(new)
            print("%s: %d lines" % (path, sum(a != b for a, b in zip(
                old.split("\n"), new.split("\n"))) if new.count("\n") == old.count("\n")
                else new.count("\n") - old.count("\n")))
        if path.endswith(".trg"):
            for number, line in enumerate(new.split("\n"), 1):
                found = LEVEL_TEST.search(line)
                if found and int(found[1]) > 5:
                    print("  look at %s:%d: %s" % (path, number, line.strip()))


if __name__ == "__main__":
    main(sys.argv[1:])

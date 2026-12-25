/**************************************************************************
*  File: race.c                                            Part of tbaMUD *
*  Usage: The seven player races of the 3.5 SRD.                          *
*                                                                         *
*  All rights reserved.  See license for complete information.            *
**************************************************************************/

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "spells.h"
#include "d20.h"
#include "feats.h"
#include "psionics.h"
#include "warlock.h"
#include "race.h"

/* In the order of the RACE_ defines, which are saved in player files. */
const struct race_info race_table[NUM_RACES] = {
  /*                                Str Dex Con Int Wis Cha */
  { "Human",    "Hu", 'H', {  0,  0,  0,  0,  0,  0 }, SIZE_MEDIUM, FALSE, FALSE,
    "an extra feat, and an extra practice every other level" },
  { "Dwarf",    "Dw", 'D', {  0,  0,  2,  0,  0, -2 }, SIZE_MEDIUM, TRUE,  FALSE,
    "Con +2, Cha -2, darkvision, hardy against poison and spells" },
  { "Elf",      "El", 'E', {  0,  2, -2,  0,  0,  0 }, SIZE_MEDIUM, FALSE, TRUE,
    "Dex +2, Con -2, cannot be put to sleep, sees well at night" },
  { "Gnome",    "Gn", 'G', { -2,  0,  2,  0,  0,  0 }, SIZE_SMALL,  FALSE, TRUE,
    "Con +2, Str -2, small, resists illusions, sees well at night" },
  { "Half-Elf", "He", 'A', {  0,  0,  0,  0,  0,  0 }, SIZE_MEDIUM, FALSE, TRUE,
    "cannot be put to sleep, alert, sees well at night" },
  { "Half-Orc", "Ho", 'O', {  2,  0,  0, -2,  0, -2 }, SIZE_MEDIUM, TRUE,  FALSE,
    "Str +2, Int -2, Cha -2, darkvision" },
  { "Halfling", "Ha", 'L', { -2,  2,  0,  0,  0,  0 }, SIZE_SMALL,  FALSE, FALSE,
    "Dex +2, Str -2, small, stealthy, lucky on every saving throw" },
};

/* A race is stored in one byte of the player file, so it may be anything. */
static const struct race_info *race_of(const struct char_data *ch)
{
  if (IS_NPC(ch) || GET_RACE(ch) < 0 || GET_RACE(ch) >= NUM_RACES)
    return NULL;

  return &race_table[(int) GET_RACE(ch)];
}

static bool is_race(struct char_data *ch, int race)
{
  return !IS_NPC(ch) && GET_RACE(ch) == race;
}

const char *race_name(struct char_data *ch)
{
  const struct race_info *race = race_of(ch);

  return race ? race->name : "Unknown";
}

const char *race_abbrev(struct char_data *ch)
{
  const struct race_info *race = race_of(ch);

  return race ? race->abbrev : "--";
}

/* A menu letter, or the start of a race's name. */
int parse_race(const char *arg)
{
  int i;

  if (!*arg)
    return RACE_UNDEFINED;

  if (!arg[1]) {
    for (i = 0; i < NUM_RACES; i++)
      if (UPPER(*arg) == race_table[i].letter)
        return i;
    return RACE_UNDEFINED;
  }

  for (i = 0; i < NUM_RACES; i++)
    if (!strn_cmp(arg, race_table[i].name, strlen(arg)))
      return i;

  return RACE_UNDEFINED;
}

/* The question a new player is asked. Returns the length of the text. */
size_t race_menu(char *buf, size_t size)
{
  size_t len = strlcpy(buf, "\r\nSelect a race:\r\n", size);
  int i;

  for (i = 0; i < NUM_RACES && len < size; i++)
    len += snprintf(buf + len, size - len, "  [\t(%c\t)] %-9s %s\r\n",
        race_table[i].letter, race_table[i].name, race_table[i].summary);
  if (len < size)
    len += snprintf(buf + len, size - len, "\r\nRace: ");

  return MIN(len, size);
}

/* Add a race's ability adjustments to ch's own scores, or with a sign of -1
 * take them away. */
void apply_race(struct char_data *ch, int race, int sign)
{
  int i;
  sbyte *score;

  if (race < 0 || race >= NUM_RACES)
    return;

  for (i = 0; i < NUM_ABILITIES; i++) {
    score = ability_score(&ch->real_abils, i);
    *score = MAX(ABILITY_MIN, MIN(ABILITY_MAX, *score + sign * race_table[race].ability[i]));
  }
}

/* Turn ch into another race. The caller runs affect_total(). */
void set_race(struct char_data *ch, int race)
{
  apply_race(ch, GET_RACE(ch), -1);
  GET_RACE(ch) = race;
  apply_race(ch, race, 1);
  GET_SIZE(ch) = race_table[race].size;
}

/* Low-light vision is starlight and moonlight, so it is no use in a room that
 * is dark by day as well. */
bool race_sees_in_dark(const struct char_data *ch)
{
  const struct race_info *race = race_of(ch);

  if (!race)
    return FALSE;
  if (race->darkvision)
    return TRUE;

  return race->low_light && VALID_ROOM_RNUM(IN_ROOM(ch)) &&
         OUTSIDE(ch) && !ROOM_FLAGGED(IN_ROOM(ch), ROOM_DARK);
}

bool race_resists_sleep(struct char_data *ch)
{
  return is_race(ch, RACE_ELF) || is_race(ch, RACE_HALF_ELF);
}

/* Spells, powers and gifts that work on the mind. */
bool is_enchantment(int spellnum)
{
  return spellnum == SPELL_CHARM || spellnum == SPELL_SLEEP || spellnum == POWER_CHARM ||
         spellnum == GIFT_BEGUILE;
}

/* What a race adds to one saving throw. The spell or power being resisted is
 * 0 for anything else. */
int race_save_bonus(struct char_data *ch, int save, int spellnum)
{
  int bonus = 0;

  if (IS_NPC(ch))
    return 0;

  switch (GET_RACE(ch)) {
  case RACE_DWARF:
    /* Against poison, and against spells and spell-like effects. The SRD
     * counts powers with spells. */
    if (spellnum > 0 && spellnum <= MAX_SPELLS)
      bonus = 2;
    break;
  case RACE_ELF:
  case RACE_HALF_ELF:
    /* Enchantments. */
    if (is_enchantment(spellnum))
      bonus = 2;
    break;
  case RACE_GNOME:
    /* Illusions: tricks played on the eyes. */
    if (spellnum == SPELL_COLOR_SPRAY || spellnum == SPELL_BLINDNESS)
      bonus = 2;
    break;
  case RACE_HALFLING:
    bonus = (spellnum == POWER_DEMORALIZE) ? 3 : 1;
    break;
  }

  return bonus;
}

/* What a race adds to a skill, in percent. */
int race_skill_bonus(struct char_data *ch, int skill)
{
  int bonus = 0;

  if (IS_NPC(ch))
    return 0;

  switch (GET_RACE(ch)) {
  case RACE_DWARF:
    if (skill == SKILL_PICK_LOCK)
      bonus = 10;   /* Stonecunning, and a way with mechanisms */
    break;
  case RACE_ELF:
    if (skill == SKILL_TRACK)
      bonus = 10;   /* Keen senses */
    break;
  case RACE_HALF_ELF:
    if (skill == SKILL_TRACK)
      bonus = 5;
    break;
  case RACE_HALFLING:
    if (skill == SKILL_SNEAK || skill == SKILL_HIDE)
      bonus = 10;
    break;
  }

  /* The small are harder to spot. */
  if (skill == SKILL_HIDE && GET_SIZE(ch) < SIZE_MEDIUM)
    bonus += 20;

  return bonus;
}

/* Dwarves stand firm against being knocked over. */
int race_stability(struct char_data *ch)
{
  return is_race(ch, RACE_DWARF) ? 4 : 0;
}

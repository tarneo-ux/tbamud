/**************************************************************************
*  File: race.c                                            Part of tbaMUD *
*  Usage: The player races: the seven that anyone can choose, and four    *
*  more for those who remort.                                             *
*                                                                         *
*  The seven are from the 3.5 SRD, and so is what the aasimar, vampire    *
*  and half-dragon are built on. The SRD's vampire and half-dragon are    *
*  worth many levels, so here they are cut down to begin at level 1, and  *
*  grow. The SRD has no half-troll: its rules were written for this game. *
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
  { "Human",    "Hu", 'H', {  0,  0,  0,  0,  0,  0 }, SIZE_MEDIUM, FALSE, FALSE, FALSE,
    "an extra feat, and an extra practice every other level" },
  { "Dwarf",    "Dw", 'D', {  0,  0,  2,  0,  0, -2 }, SIZE_MEDIUM, TRUE,  FALSE, FALSE,
    "Con +2, Cha -2, darkvision, hardy against poison and spells" },
  { "Elf",      "El", 'E', {  0,  2, -2,  0,  0,  0 }, SIZE_MEDIUM, FALSE, TRUE,  FALSE,
    "Dex +2, Con -2, cannot be put to sleep, sees well at night" },
  { "Gnome",    "Gn", 'G', { -2,  0,  2,  0,  0,  0 }, SIZE_SMALL,  FALSE, TRUE,  FALSE,
    "Con +2, Str -2, small, resists illusions, sees well at night" },
  { "Half-Elf", "He", 'A', {  0,  0,  0,  0,  0,  0 }, SIZE_MEDIUM, FALSE, TRUE,  FALSE,
    "cannot be put to sleep, alert, sees well at night" },
  { "Half-Orc", "Ho", 'O', {  2,  0,  0, -2,  0, -2 }, SIZE_MEDIUM, TRUE,  FALSE, FALSE,
    "Str +2, Int -2, Cha -2, darkvision" },
  { "Halfling", "Ha", 'L', { -2,  2,  0,  0,  0,  0 }, SIZE_SMALL,  FALSE, FALSE, FALSE,
    "Dex +2, Str -2, small, stealthy, lucky on every saving throw" },

  { "Aasimar",     "As", 'S', {  0,  0,  0,  0,  2,  2 }, SIZE_MEDIUM, TRUE,  FALSE, TRUE,
    "Wis +2, Cha +2, resists acid, cold, lightning; 'daylight'" },
  { "Vampire",     "Va", 'V', {  2,  2, -2,  0,  0,  2 }, SIZE_MEDIUM, TRUE,  FALSE, TRUE,
    "Str, Dex, Cha +2, Con -2, heals by blood, weak in the sun" },
  { "Half-Dragon", "Hd", 'R', {  2,  0,  2,  0,  0,  2 }, SIZE_MEDIUM, TRUE,  TRUE,  TRUE,
    "Str, Con, Cha +2, scales, immune to fire; 'firebreath'" },
  { "Half-Troll",  "Ht", 'T', {  4,  0,  2, -2,  0, -2 }, SIZE_MEDIUM, TRUE,  FALSE, TRUE,
    "Str +4, Con +2, Int, Cha -2, regenerates, fears fire" },
};

/* A race is stored in one byte of the player file, so it may be anything. */
static const struct race_info *race_of(const struct char_data *ch)
{
  if (IS_NPC(ch) || GET_RACE(ch) < 0 || GET_RACE(ch) >= NUM_RACES)
    return NULL;

  return &race_table[(int) GET_RACE(ch)];
}

bool is_race(const struct char_data *ch, int race)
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

/* Only someone who begins again can choose these. */
bool is_remort_race(int race)
{
  return race >= 0 && race < NUM_RACES && race_table[race].remort;
}

/* The question a new player is asked, or with remort someone who begins again.
 * Returns the length of the text. */
size_t race_menu(char *buf, size_t size, bool remort)
{
  size_t len = strlcpy(buf, "\r\nSelect a race:\r\n", size);
  int i;

  for (i = 0; i < NUM_RACES && len < size; i++)
    if (remort || !is_remort_race(i))
      len += snprintf(buf + len, size - len, "  [\t(%c\t)] %-11s %s\r\n",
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
  return is_race(ch, RACE_ELF) || is_race(ch, RACE_HALF_ELF) ||
         is_race(ch, RACE_VAMPIRE) || is_race(ch, RACE_HALF_DRAGON);
}

/* Spells, powers and gifts that work on the mind. */
bool is_enchantment(int spellnum)
{
  return spellnum == SPELL_CHARM || spellnum == SPELL_SLEEP || spellnum == POWER_CHARM ||
         spellnum == GIFT_BEGUILE;
}

/* Sunlight does not kill a vampire here, or half the world would be closed to
 * them for half the day. It takes this from attacks and saving throws, and
 * blood does nothing for them until they are out of it. */
int sun_penalty(struct char_data *ch)
{
  if (!is_race(ch, RACE_VAMPIRE) || !VALID_ROOM_RNUM(IN_ROOM(ch)) || !OUTSIDE(ch) ||
      ROOM_FLAGGED(IN_ROOM(ch), ROOM_DARK) || weather_info.sunlight != SUN_LIGHT ||
      weather_info.sky >= SKY_RAINING)
    return 0;

  return 2;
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
  case RACE_VAMPIRE:
    if (is_enchantment(spellnum))
      bonus = 2;
    bonus -= sun_penalty(ch);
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
  case RACE_VAMPIRE:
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

/* Hide or scales, which thicken with level. */
int race_natural_armor(struct char_data *ch)
{
  int level = MIN(GET_LEVEL(ch), LVL_IMMORT - 1);

  if (is_race(ch, RACE_HALF_DRAGON))
    return 2 + level / 25;
  if (is_race(ch, RACE_VAMPIRE) || is_race(ch, RACE_HALF_TROLL))
    return 1 + level / 25;

  return 0;
}

/* Hit points a half-troll gets back each round. */
int race_regeneration(struct char_data *ch)
{
  return is_race(ch, RACE_HALF_TROLL) ? 1 + MIN(GET_LEVEL(ch), LVL_IMMORT - 1) / 10 : 0;
}

/* Hit points a vampire takes with each blow that draws blood. */
int race_blood_drain(struct char_data *ch)
{
  if (!is_race(ch, RACE_VAMPIRE) || sun_penalty(ch))
    return 0;

  return 1 + MIN(GET_LEVEL(ch), LVL_IMMORT - 1) / 15;
}

/* The kind of energy that a spell, power or ability does its damage with. A
 * power that lets a psion choose counts as fire, the usual choice. */
int energy_type(int attacktype)
{
  switch (attacktype) {
  case SPELL_BURNING_HANDS:
  case SPELL_FIREBALL:
  case POWER_ENERGY_RAY:
  case POWER_ENERGY_MISSILE:
  case POWER_ENERGY_PUSH:
  case POWER_ENERGY_BOLT:
  case POWER_ENERGY_BURST:
  case POWER_ENERGY_BALL:
  case POWER_ENERGY_WAVE:
  case SKILL_BREATHE_FIRE:
    return ENERGY_FIRE;
  case SPELL_CHILL_TOUCH:
    return ENERGY_COLD;
  case SPELL_CALL_LIGHTNING:
  case SPELL_CHAIN_LIGHTNING:
  case SPELL_LIGHTNING_BOLT:
  case SPELL_SHOCKING_GRASP:
  case POWER_ENERGY_CURRENT:
    return ENERGY_ELECTRICITY;
  case POWER_BREATH_OF_THE_DRAGON:
    return ENERGY_ACID;
  case SPELL_SEARING_LIGHT:
  case SKILL_DAYLIGHT:
    return ENERGY_LIGHT;
  default:
    return ENERGY_NONE;
  }
}

/* What is left of damage from an attack, or what it grows to, for someone of
 * ch's race. */
int race_energy_damage(struct char_data *ch, int dam, int attacktype)
{
  int energy = energy_type(attacktype), resist = (GET_LEVEL(ch) >= 25) ? 10 : 5;

  if (IS_NPC(ch) || energy == ENERGY_NONE)
    return dam;

  switch (GET_RACE(ch)) {
  case RACE_AASIMAR:
    if (energy == ENERGY_ACID || energy == ENERGY_COLD || energy == ENERGY_ELECTRICITY)
      return MAX(0, dam - resist);
    break;
  case RACE_VAMPIRE:
    if (energy == ENERGY_COLD || energy == ENERGY_ELECTRICITY)
      return MAX(0, dam - resist);
    if (energy == ENERGY_LIGHT)
      return dam + dam / 2;
    break;
  case RACE_HALF_DRAGON:
    if (energy == ENERGY_FIRE)
      return 0;
    break;
  case RACE_HALF_TROLL:
    if (energy == ENERGY_FIRE || energy == ENERGY_ACID)
      return dam + dam / 2;
    break;
  }

  return dam;
}

/* Fire and acid stop a half-troll's wounds from closing. */
bool stops_regeneration(int attacktype)
{
  int energy = energy_type(attacktype);

  return energy == ENERGY_FIRE || energy == ENERGY_ACID;
}

bool immune_to_poison(struct char_data *ch)
{
  return is_race(ch, RACE_VAMPIRE) || has_feat(ch, FEAT_DIAMOND_BODY);
}

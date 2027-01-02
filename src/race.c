/**
* @file race.c
* Player races: the creation menus, and what each kind of each race does.
*
* Nothing here changes a player's stored ability scores. affect_total() adds
* the racial part on top each time, so rerolling a player or changing their
* race needs no undoing.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "constants.h"
#include "db.h"
#include "interpreter.h"
#include "spells.h"
#include "race.h"

/* How well a race sees without light. */
#define SIGHT_NORMAL  0
#define SIGHT_NIGHT   1  /* Outdoors at night, but not in a dark room. */
#define SIGHT_DARK    2  /* Anywhere. */

struct race_family_info {
  const char *name;
  const char *shared;   /* What every kind of the race gets, for the menu. */
};

struct race_info {
  const char *name;
  int family;
  int raised;           /* APPLY_ score that gains RACE_SCORE_CHANGE, or none. */
  int lowered;          /* APPLY_ score that loses it, or none. */
  int fort, reflex, will;
  int sight;
  int exp_bonus;        /* Percent. */
  const char *text;     /* The rest of its menu entry. */
  int resists;          /* The DAMAGE_ type it takes half of, if any. */
  int also_raised;      /* A second score that gains the same, or none. */
};

#define RACE_SCORE_CHANGE  2

/* What the three kinds of wrought have in common. */
#define WROUGHT_TEXT \
    "     Immune to poison and sleep spells, and never hungry or thirsty. Healing\r\n" \
    "     spells restore 25% less, and lightning does 25% more damage."

static const struct race_family_info families[NUM_RACE_FAMILIES] = {
  { "Human",    "Learns 5% faster. Half-elves and half-orcs are kinds of human." },
  { "Elf",      "+2 Will, immune to sleep spells, and sees outdoors at night." },
  { "Dwarf",    "+2 Fortitude, sees in the dark, and is hard to bash down." },
  { "Halfling", "+1 to all three saving throws." },
  { "Tiefling", "+1 Will, sees in the dark, and resists one dark power." },
  { "Dragonborn", "+1 Fortitude, resists one element, and breathes it." }
};

/* Indexed by the RACE_ numbers, which player files store. A race without a family
 * is not on the menus for a new character: remort.c offers the last ones. */
static const struct race_info races[NUM_RACES] = {
  { "None", -1, APPLY_NONE, APPLY_NONE, 0, 0, 0, SIGHT_NORMAL, 0, "" },
  { "Human", RACE_FAMILY_HUMAN, APPLY_NONE, APPLY_NONE, 0, 0, 0, SIGHT_NORMAL, 10,
    "+2 to a score you choose.\r\n"
    "     Learns 10% faster in all, with an extra practice every 3 levels." },
  { "Half-Elf", RACE_FAMILY_HUMAN, APPLY_NONE, APPLY_NONE, 0, 0, 1, SIGHT_NIGHT, 5,
    "+1 Will. Shops charge 10% less.\r\n"
    "     Immune to sleep spells, and sees outdoors at night." },
  { "Half-Orc", RACE_FAMILY_HUMAN, APPLY_STR, APPLY_WIS, 0, 0, 0, SIGHT_DARK, 5,
    "+2 Strength, -2 Wisdom. Sees in the dark.\r\n"
    "     Survives a blow that should have felled them, once every 15 minutes." },
  { "Hill Dwarf", RACE_FAMILY_DWARF, APPLY_CON, APPLY_DEX, 2, 0, 0, SIGHT_DARK, 0,
    "+2 Constitution, -2 Dexterity.\r\n"
    "     1 extra hit point each level." },
  { "Mountain Dwarf", RACE_FAMILY_DWARF, APPLY_STR, APPLY_DEX, 2, 0, 0, SIGHT_DARK, 0,
    "+2 Strength, -2 Dexterity.\r\n"
    "     1 better armor class." },
  { "Lightfoot Halfling", RACE_FAMILY_HALFLING, APPLY_DEX, APPLY_STR, 1, 1, 1, SIGHT_NORMAL, 0,
    "+2 Dexterity, -2 Strength.\r\n"
    "     10% better at sneaking and hiding." },
  { "Deep Halfling", RACE_FAMILY_HALFLING, APPLY_CON, APPLY_STR, 1, 1, 1, SIGHT_DARK, 0,
    "+2 Constitution, -2 Strength. Sees in the dark.\r\n"
    "     Recovers hit points 25% faster." },
  { "High Elf", RACE_FAMILY_ELF, APPLY_INT, APPLY_CON, 0, 0, 2, SIGHT_NIGHT, 0,
    "+2 Intelligence, -2 Constitution.\r\n"
    "     Spells cost 10% less mana." },
  { "Wood Elf", RACE_FAMILY_ELF, APPLY_DEX, APPLY_CON, 0, 0, 2, SIGHT_NIGHT, 0,
    "+2 Dexterity, -2 Constitution.\r\n"
    "     10% better at sneaking, hiding and tracking.\r\n"
    "     Half the movement cost in forests, fields and hills." },
  { "Drow", RACE_FAMILY_ELF, APPLY_WIS, APPLY_CON, 0, 2, 2, SIGHT_DARK, 0,
    "+2 Wisdom, -2 Constitution. Sees in any darkness. Also +2 Reflex.\r\n"
    "     Outdoors by day, loses the Will and Reflex bonuses, and 1 from attacks." },
  { "Infernal Tiefling", RACE_FAMILY_TIEFLING, APPLY_INT, APPLY_WIS, 0, 0, 1, SIGHT_DARK, 0,
    "+2 Intelligence, -2 Wisdom.\r\n"
    "     Takes half damage from fire.",
    DAMAGE_FIRE },
  { "Abyssal Tiefling", RACE_FAMILY_TIEFLING, APPLY_CON, APPLY_WIS, 0, 0, 1, SIGHT_DARK, 0,
    "+2 Constitution, -2 Wisdom.\r\n"
    "     Takes half damage from poison.",
    DAMAGE_POISON },
  { "Grave Tiefling", RACE_FAMILY_TIEFLING, APPLY_WIS, APPLY_STR, 0, 0, 1, SIGHT_DARK, 0,
    "+2 Wisdom, -2 Strength.\r\n"
    "     Takes half damage from death magic: energy drain and harm.",
    DAMAGE_DEATH },
  { "Red Dragonborn", RACE_FAMILY_DRAGONBORN, APPLY_STR, APPLY_DEX, 1, 0, 0, SIGHT_NORMAL, 0,
    "+2 Strength, -2 Dexterity.\r\n"
    "     Takes half damage from fire, and breathes it on every enemy in the room.",
    DAMAGE_FIRE },
  { "Blue Dragonborn", RACE_FAMILY_DRAGONBORN, APPLY_STR, APPLY_DEX, 1, 0, 0, SIGHT_NORMAL, 0,
    "+2 Strength, -2 Dexterity.\r\n"
    "     Takes half damage from lightning, and breathes it at one enemy, with bigger dice.",
    DAMAGE_LIGHTNING },
  { "White Dragonborn", RACE_FAMILY_DRAGONBORN, APPLY_STR, APPLY_DEX, 1, 0, 0, SIGHT_NORMAL, 0,
    "+2 Strength, -2 Dexterity.\r\n"
    "     Takes half damage from cold, and breathes it on every enemy in the room.",
    DAMAGE_COLD },
  { "Green Dragonborn", RACE_FAMILY_DRAGONBORN, APPLY_STR, APPLY_DEX, 1, 0, 0, SIGHT_NORMAL, 0,
    "+2 Strength, -2 Dexterity.\r\n"
    "     Takes half damage from poison, and breathes it on every enemy in the room.",
    DAMAGE_POISON },
  { "Vampire", -1, APPLY_STR, APPLY_NONE, 0, 0, 0, SIGHT_DARK, 0,
    "+2 Strength, +2 Dexterity. Sees in the dark.\r\n"
    "     Every blow heals you for 10% of its damage. Immune to poison, and never\r\n"
    "     hungry. Outdoors by day, loses 2 from attacks and saving throws, and blows\r\n"
    "     do not heal.",
    DAMAGE_NONE, APPLY_DEX },
  { "Unbound", -1, APPLY_DEX, APPLY_NONE, 1, 1, 1, SIGHT_NORMAL, 0,
    "+2 Dexterity, +2 Wisdom. +1 to all three saving throws.\r\n"
    "     Can never be slept, charmed or slowed. Protective spells last half as long\r\n"
    "     on you.",
    DAMAGE_NONE, APPLY_WIS },
  { "Revenant", -1, APPLY_CON, APPLY_NONE, 0, 0, 0, SIGHT_NORMAL, 0,
    "+2 Constitution, +2 Strength. Immune to sleep spells.\r\n"
    "     A killing blow leaves you at a quarter of your hit points instead, once\r\n"
    "     every 30 minutes. Takes half damage from death magic: energy drain and\r\n"
    "     harm. Healing spells restore 25% less.",
    DAMAGE_DEATH, APPLY_STR },
  { "Aasimar", -1, APPLY_WIS, APPLY_NONE, 0, 0, 0, SIGHT_DARK, 0,
    "+2 Wisdom, +2 Intelligence. Burns every enemy in the room with\r\n"
    "     daylight, once every 2 minutes. Takes half damage from death magic: energy\r\n"
    "     drain and harm. Always glows, which lights the way but makes you 20% worse\r\n"
    "     at sneaking and hiding.",
    DAMAGE_DEATH, APPLY_INT },
  { "Dragonsouled", -1, APPLY_CON, APPLY_NONE, 0, 0, 0, SIGHT_NORMAL, 0,
    "+2 Constitution, and +2 to a score you choose.\r\n"
    "     Immune to the element you were born with, and breathes it with two more\r\n"
    "     dice. Takes 25% more damage from cold if that is fire or lightning, and\r\n"
    "     from fire if it is cold or poison." },
  { "Half-Troll", -1, APPLY_CON, APPLY_NONE, 0, 0, 0, SIGHT_NORMAL, 0,
    "+2 Constitution, +2 Strength. In a fight, heals 1% of their\r\n"
    "     hit points every 3 rounds. Takes 25% more damage from fire, which also stops\r\n"
    "     the healing for 3 rounds.",
    DAMAGE_NONE, APPLY_STR },
  { "Ironwrought", -1, APPLY_CON, APPLY_NONE, 0, 0, 0, SIGHT_NORMAL, 0,
    "made of plate and rivets. +2 Constitution, +2 Strength.\r\n"
    "     1 better armor class, and can't be bashed down.\r\n" WROUGHT_TEXT,
    DAMAGE_NONE, APPLY_STR },
  { "Bonewrought", -1, APPLY_CON, APPLY_NONE, 0, 0, 0, SIGHT_NORMAL, 0,
    "made of carved bone and wire. +2 Constitution, +2 Dexterity.\r\n"
    "     10% better at sneaking and hiding. The first blow that would land in a\r\n"
    "     fight goes right through.\r\n" WROUGHT_TEXT,
    DAMAGE_NONE, APPLY_DEX },
  { "Glasswrought", -1, APPLY_INT, APPLY_NONE, 0, 0, 0, SIGHT_NORMAL, 0,
    "blown glass with a light inside. +2 Intelligence, +2 Wisdom.\r\n"
    "     10% more mana at each level, and spells cost 10% less.\r\n" WROUGHT_TEXT,
    DAMAGE_NONE, APPLY_WIS }
};

/* The spells each kind learns by itself, in the order it learns them. Indexed
 * by the RACE_ numbers. An empty place has spell 0. */
static const struct {
  int spell;
  int level;
} race_spells[NUM_RACES][MAX_RACE_SPELLS] = {
  { { 0, 0 } },  /* None */
  { { 0, 0 } },  /* Human */
  { { SPELL_DETECT_MAGIC, 5 }, { SPELL_INVISIBLE, 15 } },  /* Half-Elf */
  { { SPELL_STRENGTH, 8 }, { SPELL_SENSE_LIFE, 20 } },  /* Half-Orc */
  { { SPELL_DETECT_POISON, 5 }, { SPELL_REMOVE_POISON, 15 } },  /* Hill Dwarf */
  { { SPELL_DETECT_INVIS, 5 }, { SPELL_STRENGTH, 12 } },  /* Mountain Dwarf */
  { { SPELL_INVISIBLE, 8 }, { SPELL_WORD_OF_RECALL, 15 } },  /* Lightfoot Halfling */
  { { SPELL_CREATE_FOOD, 5 }, { SPELL_CURE_CRITIC, 15 } },  /* Deep Halfling */
  { { SPELL_BLESS, 8 }, { SPELL_WORD_OF_RECALL, 15 } },  /* High Elf */
  { { SPELL_CURE_LIGHT, 5 }, { SPELL_WATERWALK, 15 } },  /* Wood Elf */
  { { SPELL_FAERIE_FIRE, 2 }, { SPELL_DARKNESS, 8 }, { SPELL_INVISIBLE, 15 } },  /* Drow */
  { { SPELL_BURNING_HANDS, 8 }, { SPELL_DARKNESS, 15 } },  /* Infernal Tiefling */
  { { SPELL_STRENGTH, 8 }, { SPELL_POISON, 15 } },  /* Abyssal Tiefling */
  { { SPELL_CHILL_TOUCH, 5 }, { SPELL_ENERGY_DRAIN, 18 } },  /* Grave Tiefling */
  { { SPELL_BURNING_HANDS, 10 } },  /* Red Dragonborn */
  { { SPELL_SHOCKING_GRASP, 10 } },  /* Blue Dragonborn */
  { { SPELL_CHILL_TOUCH, 10 } },  /* White Dragonborn */
  { { SPELL_POISON, 15 } },  /* Green Dragonborn */
  { { SPELL_DARKNESS, 8 }, { SPELL_CHARM, 18 } },  /* Vampire */
  { { SPELL_DETECT_INVIS, 5 }, { SPELL_WORD_OF_RECALL, 15 } },  /* Unbound */
  { { SPELL_SENSE_LIFE, 8 }, { SPELL_CURSE, 18 } },  /* Revenant */
  { { SPELL_CURE_LIGHT, 5 }, { SPELL_REMOVE_CURSE, 18 } },  /* Aasimar */
  { { SPELL_BURNING_HANDS, 8 }, { SPELL_FLY, 25 } },  /* Dragonsouled: see spell_of_race() */
  { { SPELL_STRENGTH, 8 }, { SPELL_EARTHQUAKE, 20 } },  /* Half-Troll */
  { { SPELL_STRENGTH, 8 }, { SPELL_DETECT_INVIS, 15 } },  /* Ironwrought */
  { { SPELL_INVISIBLE, 8 }, { SPELL_SENSE_LIFE, 15 } },  /* Bonewrought */
  { { SPELL_DETECT_MAGIC, 5 }, { SPELL_MIRROR_IMAGE, 20 } }  /* Glasswrought */
};

/* What a dragonsouled has from the dragonborn they were. The first is for anyone who
 * became one without ever being a dragonborn, which takes an immortal. */
static const struct dragon_blood {
  int race;
  int immune, weak;     /* DAMAGE_ types. */
  int breath, spell;
} bloods[] = {
  { RACE_RED_DRAGONBORN,   DAMAGE_FIRE,      DAMAGE_COLD, SPELL_FIRE_BREATH,      SPELL_BURNING_HANDS },
  { RACE_BLUE_DRAGONBORN,  DAMAGE_LIGHTNING, DAMAGE_COLD, SPELL_LIGHTNING_BREATH, SPELL_SHOCKING_GRASP },
  { RACE_WHITE_DRAGONBORN, DAMAGE_COLD,      DAMAGE_FIRE, SPELL_FROST_BREATH,     SPELL_CHILL_TOUCH },
  { RACE_GREEN_DRAGONBORN, DAMAGE_POISON,    DAMAGE_FIRE, SPELL_POISON_BREATH,    SPELL_POISON }
};
#define NUM_BLOODS ((int) (sizeof(bloods) / sizeof(bloods[0])))

/* The scores a human can raise, in menu order. */
static const struct {
  int apply;
  const char *name;
  const char *use;
} human_scores[] = {
  { APPLY_STR, "Strength",     "damage, chance to hit, and carrying weight" },
  { APPLY_DEX, "Dexterity",    "armor class, Reflex saves and thief skills" },
  { APPLY_CON, "Constitution", "hit points each level, and Fortitude saves" },
  { APPLY_INT, "Intelligence", "mana and spell strength for arcane magic" },
  { APPLY_WIS, "Wisdom",       "Will saves; mana and spell strength for holy magic" },
  { APPLY_CHA, "Charisma",     "almost nothing, apart from controlling charmed monsters" }
};
#define NUM_HUMAN_SCORES ((int) (sizeof(human_scores) / sizeof(human_scores[0])))

static const struct race_info *race_of(const struct char_data *ch)
{
  int race = IS_NPC(ch) ? RACE_NONE : GET_RACE(ch);

  return &races[race > RACE_NONE && race < NUM_RACES ? race : RACE_NONE];
}

static bool is_race(const struct char_data *ch, int race)
{
  return !IS_NPC(ch) && GET_RACE(ch) == race;
}

static bool is_wrought(const struct char_data *ch)
{
  return is_race(ch, RACE_IRONWROUGHT) || is_race(ch, RACE_BONEWROUGHT) || is_race(ch, RACE_GLASSWROUGHT);
}

/* The race ch was in their first life, which may be this one. */
int first_race(const struct char_data *ch)
{
  return GET_REMORTS(ch) > 0 ? GET_FIRST_RACE(ch) : GET_RACE(ch);
}

/* What runs in the veins of someone who is a dragonsouled, or is about to be. */
static const struct dragon_blood *blood_of(const struct char_data *ch)
{
  int i;

  for (i = 0; i < NUM_BLOODS; i++)
    if (bloods[i].race == first_race(ch))
      return &bloods[i];
  return &bloods[0];
}

const char *race_name(int race)
{
  return races[race > RACE_NONE && race < NUM_RACES ? race : RACE_NONE].name;
}

int race_family(int race)
{
  return race > RACE_NONE && race < NUM_RACES ? races[race].family : RACE_CHOICE_NONE;
}

void show_race_menu(struct descriptor_data *d)
{
  int i;

  write_to_output(d, "\r\nSelect a race:\r\n");
  for (i = 0; i < NUM_RACE_FAMILIES; i++)
    write_to_output(d, "  \t(%d\t)) %-10s %s\r\n", i + 1, families[i].name, families[i].shared);
  write_to_output(d, "\r\nRace: ");
}

/* The num'th spell that ch would have as the given race, or 0. */
static int spell_of_race(const struct char_data *ch, int race, int num)
{
  return race == RACE_DRAGONSOULED && num == 0 ? blood_of(ch)->spell : race_spells[race][num].spell;
}

/* The menu line for the spells of a kind, if it has any. */
static void show_menu_spells(struct descriptor_data *d, int race)
{
  int i;

  for (i = 0; i < MAX_RACE_SPELLS && race_spells[race][i].spell; i++)
    write_to_output(d, "%s%s at level %d", i ? ", " : "     Spells: ",
      skill_name(spell_of_race(d->character, race, i)), race_spells[race][i].level);
  if (i)
    write_to_output(d, ".\r\n");
}

void show_race_kind_menu(struct descriptor_data *d, int family)
{
  int race, num = 0;

  write_to_output(d, "\r\n%s: %s\r\n\r\nSelect a kind:\r\n",
    families[family].name, families[family].shared);
  for (race = RACE_NONE + 1; race < NUM_RACES; race++)
    if (races[race].family == family) {
      write_to_output(d, "  \t(%d\t)) %s: %s\r\n", ++num, races[race].name, races[race].text);
      show_menu_spells(d, race);
    }
  write_to_output(d, "  \t(0\t)) Go back and pick another race.\r\n\r\nKind: ");
}

/* What a race is like, as the menus say it. */
void show_race(struct descriptor_data *d, int race)
{
  write_to_output(d, "%s: %s\r\n", races[race].name, races[race].text);
  show_menu_spells(d, race);
}

void show_human_score_menu(struct descriptor_data *d)
{
  int i;

  write_to_output(d, "\r\nHumans add 2 to one ability score. Select a score to raise:\r\n");
  for (i = 0; i < NUM_HUMAN_SCORES; i++)
    write_to_output(d, "  \t(%d\t)) %-13s %s\r\n", i + 1, human_scores[i].name, human_scores[i].use);
  write_to_output(d, "\r\nScore: ");
}

int parse_race_family(const char *arg)
{
  int i;

  for (i = 0; i < NUM_RACE_FAMILIES; i++)
    if (is_abbrev(arg, families[i].name) &&
        /* Human and Halfling both start with an h. */
        (LOWER(*arg) != 'h' || strlen(arg) > 1))
      return i;

  i = is_number(arg) ? atoi(arg) : 0;
  return i >= 1 && i <= NUM_RACE_FAMILIES ? i - 1 : RACE_CHOICE_NONE;
}

/* The race whose name arg is, or is the start of. An abbreviation that fits
 * more than one race names none. With a family, only its kinds count. */
static int find_race(int family, const char *arg)
{
  int race, found = RACE_NONE;

  for (race = RACE_NONE + 1; race < NUM_RACES; race++) {
    if (family != RACE_CHOICE_NONE && races[race].family != family)
      continue;
    if (!str_cmp(arg, races[race].name))
      return race;
    if (is_abbrev(arg, races[race].name))
      found = found == RACE_NONE ? race : RACE_CHOICE_NONE;
  }
  return found > RACE_NONE ? found : RACE_NONE;
}

int parse_race_kind(int family, const char *arg)
{
  int race, num;

  if (!is_number(arg))
    return find_race(family, arg);

  num = atoi(arg);
  for (race = RACE_NONE + 1; race < NUM_RACES; race++)
    if (races[race].family == family && --num == 0)
      return race;
  return RACE_NONE;
}

int parse_race(const char *arg)
{
  return find_race(RACE_CHOICE_NONE, arg);
}

/* The APPLY_ value of the chosen score, or APPLY_NONE. */
int parse_human_score(const char *arg)
{
  int i;

  for (i = 0; i < NUM_HUMAN_SCORES; i++)
    /* One letter would not tell Constitution from Charisma. */
    if (strlen(arg) >= 3 && is_abbrev(arg, human_scores[i].name))
      return human_scores[i].apply;

  i = is_number(arg) ? atoi(arg) : 0;
  return i >= 1 && i <= NUM_HUMAN_SCORES ? human_scores[i - 1].apply : APPLY_NONE;
}

/* The name of an APPLY_ score, or an empty string. */
const char *score_name(int apply)
{
  int i;

  for (i = 0; i < NUM_HUMAN_SCORES; i++)
    if (human_scores[i].apply == apply)
      return human_scores[i].name;
  return "";
}

/* A human who has not picked their score yet: anyone from before races. */
bool needs_human_score(const struct char_data *ch)
{
  return is_race(ch, RACE_HUMAN) && GET_HUMAN_SCORE(ch) == APPLY_NONE;
}

/* What ch's race adds to the given APPLY_ score. */
int race_score_bonus(const struct char_data *ch, int apply)
{
  const struct race_info *race = race_of(ch);

  if (apply == APPLY_NONE)
    return 0;
  if (apply == race->raised || apply == race->also_raised ||
      ((is_race(ch, RACE_HUMAN) || is_race(ch, RACE_DRAGONSOULED)) && apply == GET_HUMAN_SCORE(ch)))
    return RACE_SCORE_CHANGE;
  if (apply == race->lowered)
    return -RACE_SCORE_CHANGE;
  return 0;
}

/* Add the racial part to aff_abils, fresh from real_abils. */
void apply_race_scores(struct char_data *ch)
{
  /* A penalty stops at 3, the lowest anyone can roll. */
#define ADD_RACE_SCORE(field, apply) do { \
    int bonus = race_score_bonus(ch, (apply)); \
    if (bonus > 0) \
      ch->aff_abils.field += bonus; \
    else if (bonus < 0 && ch->aff_abils.field > 3) \
      ch->aff_abils.field = MAX(3, ch->aff_abils.field + bonus); \
  } while (0)

  ADD_RACE_SCORE(str, APPLY_STR);
  ADD_RACE_SCORE(dex, APPLY_DEX);
  ADD_RACE_SCORE(intel, APPLY_INT);
  ADD_RACE_SCORE(wis, APPLY_WIS);
  ADD_RACE_SCORE(con, APPLY_CON);
  ADD_RACE_SCORE(cha, APPLY_CHA);
#undef ADD_RACE_SCORE
}

/* What a score is without gear and spells, but with the race. The same sums as
 * apply_race_scores() and the first limit in affect_total(). */
int base_score(const struct char_data *ch, int apply)
{
  const struct char_ability_data *real = &ch->real_abils;
  int score, bonus = race_score_bonus(ch, apply);

  switch (apply) {
  case APPLY_STR: score = real->str; break;
  case APPLY_DEX: score = real->dex; break;
  case APPLY_INT: score = real->intel; break;
  case APPLY_WIS: score = real->wis; break;
  case APPLY_CON: score = real->con; break;
  case APPLY_CHA: score = real->cha; break;
  default:        return 0;
  }

  if (bonus > 0)
    score += bonus;
  else if (bonus < 0 && score > 3)
    score = MAX(3, score + bonus);

  return MAX(0, MIN(score, MAX_BASE_SCORE));
}

int race_save_bonus(const struct char_data *ch, int type)
{
  const struct race_info *race = race_of(ch);

  /* Vampires have no bonuses to lose, and daylight is worse for them. */
  if (weakened_by_daylight(ch))
    return is_race(ch, RACE_VAMPIRE) ? -2 : 0;

  switch (type) {
  case SAVING_FORT:   return race->fort;
  case SAVING_REFLEX: return race->reflex;
  case SAVING_WILL:   return race->will;
  default:            return 0;
  }
}

/* Can ch's own eyes make out the given dark room? */
bool race_sees_in_dark(const struct char_data *ch, room_rnum room)
{
  switch (race_of(ch)->sight) {
  case SIGHT_DARK:
    return TRUE;
  case SIGHT_NIGHT:
    /* The darkness spell marks a room as dark, so it still works on them. */
    return VALID_ROOM_RNUM(room) && !ROOM_FLAGGED(room, ROOM_INDOORS) &&
      !ROOM_FLAGGED(room, ROOM_DARK);
  default:
    return FALSE;
  }
}

/* Extra experience, in percent. */
int race_exp_bonus(const struct char_data *ch)
{
  return race_of(ch)->exp_bonus;
}

/* Is ch a drow or a vampire out in the sun? A darkness spell marks its room as dark, which
 * shelters them. */
bool weakened_by_daylight(const struct char_data *ch)
{
  room_rnum room = IN_ROOM(ch);

  return (is_race(ch, RACE_DROW) || is_race(ch, RACE_VAMPIRE)) && VALID_ROOM_RNUM(room) &&
    (weather_info.sunlight == SUN_RISE || weather_info.sunlight == SUN_LIGHT) &&
    SECT(room) != SECT_INSIDE &&
    !ROOM_FLAGGED(room, ROOM_INDOORS) && !ROOM_FLAGGED(room, ROOM_DARK);
}

int race_attack_bonus(const struct char_data *ch)
{
  if (!weakened_by_daylight(ch))
    return 0;
  return is_race(ch, RACE_VAMPIRE) ? -2 : -1;
}

int race_armor_bonus(const struct char_data *ch)
{
  return is_race(ch, RACE_MOUNTAIN_DWARF) || is_race(ch, RACE_IRONWROUGHT) ? 1 : 0;
}

/* Extra hit points for gaining any level. */
int race_level_hit_points(const struct char_data *ch)
{
  return is_race(ch, RACE_HILL_DWARF) ? 1 : 0;
}

/* The mana ch gains at a level, when it would be the given number for anyone else. */
int race_level_mana(const struct char_data *ch, int mana)
{
  return is_race(ch, RACE_GLASSWROUGHT) ? (mana * 11 + 5) / 10 : mana;
}

/* Extra practice sessions for reaching the given level. */
int race_level_practices(const struct char_data *ch, int level)
{
  return is_race(ch, RACE_HUMAN) && level % 3 == 0 ? 1 : 0;
}

int race_skill_bonus(const struct char_data *ch, int skill)
{
  if ((is_race(ch, RACE_LIGHTFOOT_HALFLING) || is_race(ch, RACE_BONEWROUGHT)) &&
      (skill == SKILL_SNEAK || skill == SKILL_HIDE))
    return 10;
  if (is_race(ch, RACE_WOOD_ELF) &&
      (skill == SKILL_SNEAK || skill == SKILL_HIDE || skill == SKILL_TRACK))
    return 10;
  if (is_race(ch, RACE_AASIMAR) && (skill == SKILL_SNEAK || skill == SKILL_HIDE))
    return -20;
  return 0;
}

/* What ch pays for a spell that costs anyone else the given mana. */
int race_mana_cost(const struct char_data *ch, int mana)
{
  return is_race(ch, RACE_HIGH_ELF) || is_race(ch, RACE_GLASSWROUGHT) ? (mana * 9 + 5) / 10 : mana;
}

/* Twice the movement ch loses in the given sector. Doubled so that half of an
 * odd number is not rounded before the two rooms of a step are averaged. */
int race_movement_loss(const struct char_data *ch, int sector)
{
  if (is_race(ch, RACE_WOOD_ELF) &&
      (sector == SECT_FOREST || sector == SECT_FIELD || sector == SECT_HILLS))
    return movement_loss[sector];
  return 2 * movement_loss[sector];
}

/* Hit points recovered each game hour, given what anyone else would recover. */
int race_hit_gain(const struct char_data *ch, int gain)
{
  return is_race(ch, RACE_DEEP_HALFLING) ? gain * 5 / 4 : gain;
}

/* The chance, in percent, that a bash knocks vict down. */
int race_bash_chance(const struct char_data *vict, int chance)
{
  if (is_race(vict, RACE_IRONWROUGHT))
    return 0;
  return race_of(vict)->family == RACE_FAMILY_DWARF ? chance / 2 : chance;
}

/* What a shop asks ch for something it sells for the given price. */
int race_shop_price(const struct char_data *ch, int price)
{
  return is_race(ch, RACE_HALF_ELF) ? (int) ((long long) price * 9 / 10) : price;
}

/* The num'th spell of ch's race, counted from 0, or 0 if there are fewer. */
int race_spell(const struct char_data *ch, int num)
{
  int race = IS_NPC(ch) ? RACE_NONE : GET_RACE(ch);

  if (race <= RACE_NONE || race >= NUM_RACES || num < 0 || num >= MAX_RACE_SPELLS)
    return 0;
  return spell_of_race(ch, race, num);
}

/* The level ch's race learns the given spell at, or 0 if it never does. */
int race_spell_level(const struct char_data *ch, int spellnum)
{
  int i;

  for (i = 0; i < MAX_RACE_SPELLS && race_spell(ch, i); i++)
    if (race_spell(ch, i) == spellnum)
      return race_spells[(int) GET_RACE(ch)][i].level;
  return 0;
}

/* Worked out from race and level each time, and never stored, so changing
 * either needs no undoing. */
bool race_knows_spell(const struct char_data *ch, int spellnum)
{
  int level = race_spell_level(ch, spellnum);

  return level > 0 && GET_LEVEL(ch) >= level;
}

/* Tell ch about the spells their race learns on reaching the given level. */
void announce_race_spells(struct char_data *ch, int level)
{
  int i, spell;

  for (i = 0; (spell = race_spell(ch, i)) != 0; i++)
    if (race_spell_level(ch, spell) == level)
      send_to_char(ch, "Your heritage awakens: you can now cast '%s'!\r\n", skill_name(spell));
}

/* Whether ch takes half damage from the given DAMAGE_ type. */
bool race_resists(const struct char_data *ch, int damage_type)
{
  return damage_type != DAMAGE_NONE && race_of(ch)->resists == damage_type;
}

/* Whether damage of the given type does nothing to ch. */
bool race_is_immune(const struct char_data *ch, int damage_type)
{
  if (damage_type == DAMAGE_NONE)
    return FALSE;
  if (is_race(ch, RACE_DRAGONSOULED))
    return blood_of(ch)->immune == damage_type;
  return damage_type == DAMAGE_POISON && (is_race(ch, RACE_VAMPIRE) || is_wrought(ch));
}

/* Whether ch takes more damage of the given type: RACE_WEAKNESS percent more. */
bool race_is_weak_to(const struct char_data *ch, int damage_type)
{
  if (damage_type == DAMAGE_NONE)
    return FALSE;
  if (is_race(ch, RACE_DRAGONSOULED))
    return blood_of(ch)->weak == damage_type;
  if (is_race(ch, RACE_HALF_TROLL))
    return damage_type == DAMAGE_FIRE;
  return is_wrought(ch) && damage_type == DAMAGE_LIGHTNING;
}

/* A round has gone by. Whether the wounds of ch, a half-troll, close a little now. That
 * happens every few rounds of a fight, unless fire has touched them. */
bool race_closes_wounds(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;

  if (s->seared) {
    if (--s->seared == 0 && FIGHTING(ch))
      send_to_char(ch, "Your flesh begins to grow again.\r\n");
    return FALSE;
  }
  if (!is_race(ch, RACE_HALF_TROLL) || !FIGHTING(ch)) {
    s->troll_rounds = 0;
    return FALSE;
  }
  if (++s->troll_rounds < TROLL_ROUNDS)
    return FALSE;
  s->troll_rounds = 0;
  return TRUE;
}

/* Fire has hurt ch. */
void race_feels_fire(struct char_data *ch)
{
  if (!is_race(ch, RACE_HALF_TROLL))
    return;
  if (!ch->char_specials.seared)
    send_to_char(ch, "The fire sears your wounds, and they stop closing.\r\n");
  /* The round that is going on does not count. */
  ch->char_specials.seared = SEARED_ROUNDS + 1;
  ch->char_specials.troll_rounds = 0;
}

/* Whether a blow that would land goes through the gaps in ch instead. That is the first
 * one of each fight for a bonewrought. stop_fighting() gets them ready for the next. */
bool race_lets_blow_through(struct char_data *ch)
{
  if (!is_race(ch, RACE_BONEWROUGHT) || ch->char_specials.first_blow)
    return FALSE;
  ch->char_specials.first_blow = TRUE;
  return TRUE;
}

bool race_resists_sleep(const struct char_data *ch)
{
  return is_wrought(ch) || is_race(ch, RACE_HALF_ELF) || is_race(ch, RACE_UNBOUND) || is_race(ch, RACE_REVENANT) ||
    race_of(ch)->family == RACE_FAMILY_ELF;
}

/* Whether nothing can charm ch or slow them down. */
bool race_is_unbound(const struct char_data *ch)
{
  return is_race(ch, RACE_UNBOUND);
}

bool race_needs_no_food(const struct char_data *ch)
{
  return is_race(ch, RACE_VAMPIRE) || is_wrought(ch);
}

bool race_needs_no_drink(const struct char_data *ch)
{
  return is_wrought(ch);
}

/* What part of a weapon's damage heals ch by race, in percent. */
int race_blood_percent(const struct char_data *ch)
{
  return is_race(ch, RACE_VAMPIRE) && !weakened_by_daylight(ch) ? 10 : 0;
}

/* How long a protective spell that would last the given hours lasts on ch. */
int race_spell_hours(const struct char_data *ch, int hours)
{
  return is_race(ch, RACE_UNBOUND) && hours > 1 ? hours / 2 : hours;
}

/* Whether ch can burn a room with daylight. */
bool race_has_daylight(const struct char_data *ch)
{
  return is_race(ch, RACE_AASIMAR);
}

/* The hit points that a healing spell gives ch, when it would give anyone else the
 * given number. */
int race_healing(const struct char_data *ch, int healing)
{
  return (is_race(ch, RACE_REVENANT) || is_wrought(ch)) && healing > 1 ? MAX(1, healing * 3 / 4) : healing;
}

/* Called before ch loses dam hit points. If they hold on instead of dropping, which
 * they can do only once in a while, this is how many hit points they have then: 1
 * for a half-orc, and a quarter for a revenant. Otherwise it is 0. */
int race_last_stand(struct char_data *ch, int dam)
{
  time_t now = time(0);
  bool revenant = is_race(ch, RACE_REVENANT);

  if ((!revenant && !is_race(ch, RACE_HALF_ORC)) || GET_HIT(ch) < 1 || GET_HIT(ch) - dam >= 1)
    return 0;
  if (GET_LAST_STAND(ch) && now < GET_LAST_STAND(ch) + (revenant ? REVENANT_WAIT : LAST_STAND_WAIT))
    return 0;

  GET_LAST_STAND(ch) = now;
  return revenant ? MAX(1, GET_MAX_HIT(ch) / 4) : 1;
}

/* The number of ch's breath weapon, or 0 for someone without one. */
int race_breath(const struct char_data *ch)
{
  if (IS_NPC(ch))
    return 0;

  switch (GET_RACE(ch)) {
  case RACE_RED_DRAGONBORN:   return SPELL_FIRE_BREATH;
  case RACE_BLUE_DRAGONBORN:  return SPELL_LIGHTNING_BREATH;
  case RACE_WHITE_DRAGONBORN: return SPELL_FROST_BREATH;
  case RACE_GREEN_DRAGONBORN: return SPELL_POISON_BREATH;
  case RACE_DRAGONSOULED:     return blood_of(ch)->breath;
  default:                    return 0;
  }
}

/* How many dice a breath weapon rolls: 2, and 1 more at every fifth level. */
int breath_dice(int level)
{
  return 2 + level / 5;
}

/* And how many ch's own rolls. */
int race_breath_dice(const struct char_data *ch)
{
  return breath_dice(GET_LEVEL(ch)) + (is_race(ch, RACE_DRAGONSOULED) ? 2 : 0);
}

/* The seconds until ch can use their breath weapon again. */
int breath_wait(const struct char_data *ch)
{
  time_t ready = GET_LAST_BREATH(ch) + BREATH_WAIT, now = time(0);

  return GET_LAST_BREATH(ch) && ready > now ? (int) (ready - now) : 0;
}

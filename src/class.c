/**************************************************************************
*  File: class.c                                           Part of tbaMUD *
*  Usage: Source file for class-specific code.                            *
*                                                                         *
*  All rights reserved.  See license for complete information.            *
*                                                                         *
*  Copyright (C) 1993, 94 by the Trustees of the Johns Hopkins University *
*  CircleMUD is based on DikuMUD, Copyright (C) 1990, 1991.               *
**************************************************************************/

/* This file attempts to concentrate most of the code which must be changed
 * in order for new classes to be added.  If you're adding a new class, you
 * should go through this entire file from beginning to end and add the
 * appropriate new special cases for your new class. */

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "spells.h"
#include "interpreter.h"
#include "constants.h"
#include "act.h"
#include "class.h"
#include "d20.h"
#include "handler.h"
#include "comm.h"
#include "feats.h"
#include "psionics.h"
#include "race.h"
#include "classfeat.h"
#include "warlock.h"

/* Names first */
const char *class_abbrevs[] = {
  "Wi",
  "Cl",
  "Ro",
  "Fi",
  "Ps",
  "Mo",
  "Pa",
  "Ra",
  "Wa",
  "\n"
};

const char *pc_class_types[] = {
  "Wizard",
  "Cleric",
  "Rogue",
  "Fighter",
  "Psion",
  "Monk",
  "Paladin",
  "Ranger",
  "Warlock",
  "\n"
};

/* The menu for choosing a class in interpreter.c. The other classes are for
 * those who remort: */
const char *class_menu =
"\r\n"
"Select a class:\r\n"
"  [\t(C\t)]leric\r\n"
"  [\t(R\t)]ogue\r\n"
"  [\t(F\t)]ighter\r\n"
"  [\t(W\t)]izard\r\n";

/* The menu for choosing a class in remort.c: */
const char *remort_class_menu =
"\r\n"
"Select a class:\r\n"
"  [\t(P\t)]sion\r\n"
"  [\t(M\t)]onk\r\n"
"  P[\t(a\t)]ladin\r\n"
"  Ra[\t(n\t)]ger\r\n"
"  War[\t(l\t)]ock\r\n";

/* The code to interpret a class letter -- used in interpreter.c when a new
 * character is selecting a class and by 'set class' in act.wizard.c. The old
 * letter for thief still works. W was the warrior and is now the wizard, and m
 * was the magic user and is now the monk. */
int parse_class(char arg)
{
  arg = LOWER(arg);

  switch (arg) {
  case 'w': return CLASS_MAGIC_USER;
  case 'c': return CLASS_CLERIC;
  case 'f': return CLASS_WARRIOR;
  case 'r':
  case 't': return CLASS_THIEF;
  case 'p': return CLASS_PSION;
  case 'm': return CLASS_MONK;
  case 'a': return CLASS_PALADIN;
  case 'n': return CLASS_RANGER;
  case 'l': return CLASS_WARLOCK;
  default:  return CLASS_UNDEFINED;
  }
}

/* Only someone who begins again can choose these, and they are
 * stronger than the rest. */
bool is_remort_class(int chclass)
{
  switch (chclass) {
  case CLASS_PSION:
  case CLASS_MONK:
  case CLASS_PALADIN:
  case CLASS_RANGER:
  case CLASS_WARLOCK:
    return TRUE;
  default:
    return FALSE;
  }
}

/* A class by its letter, or by its name or at least two letters of it. Several
 * share a first letter, so someone who types the whole word must not be given
 * another class. The names from stock tbaMUD still work. */
int parse_class_name(const char *arg)
{
  static const struct { const char *name; int chclass; } old_names[] = {
    { "mage", CLASS_MAGIC_USER }, { "magic", CLASS_MAGIC_USER },
    { "thief", CLASS_THIEF }, { "warrior", CLASS_WARRIOR },
  };
  char name[MAX_INPUT_LENGTH];
  size_t i, len;

  while (isspace(*arg))
    arg++;
  strlcpy(name, arg, sizeof(name));
  for (len = strlen(name); len > 0 && isspace(name[len - 1]); len--)
    name[len - 1] = '\0';

  if (len < 2)
    return parse_class(*name);

  for (i = 0; i < NUM_CLASSES; i++)
    if (!strn_cmp(name, pc_class_types[i], len))
      return i;
  for (i = 0; i < sizeof(old_names) / sizeof(*old_names); i++)
    if (!strn_cmp(name, old_names[i].name, len))
      return old_names[i].chclass;

  return CLASS_UNDEFINED;
}

/* bitvectors (i.e., powers of two) for each class, mainly for use in do_who
 * and do_users.  Add new classes at the end so that all classes use sequential
 * powers of two (1 << 0, 1 << 1, 1 << 2, 1 << 3, 1 << 4, 1 << 5, etc.) up to
 * the limit of your bitvector_t, typically 0-31. */
bitvector_t find_class_bitvector(const char *arg)
{
  size_t rpos, len = strlen(arg);
  bitvector_t ret = 0;

  for (rpos = 0; rpos < len; rpos++) {
    int chclass = parse_class(arg[rpos]);

    /* parse_class() answers CLASS_UNDEFINED (-1) for a letter that names no
     * class, and shifting by a negative count is undefined.  The compilers
     * this has been built with mask the count and set bit 31, which no real
     * class uses -- so `who -c x` and `users -c x` list nobody.  That is the
     * sensible answer; keep it, with a bit that is actually reserved for it
     * rather than one the shift happened to land on.
     *
     * The shift operand is bitvector_t, not int: `1` is an int, so
     * `1 << chclass` is undefined once a MUD has 31 classes -- the same
     * fault as the negative count above, waiting at the other end of the
     * range.  The header comment invites exactly that ("up to the limit of
     * your bitvector_t"), so make the type match the promise. */
    if (chclass == CLASS_UNDEFINED)
      ret |= CLASS_BIT_UNKNOWN;
    else
      ret |= ((bitvector_t)1 << chclass);
  }

  return (ret);
}

/* These are definitions which control the guildmasters for each class.
 * The  first field (top line) controls the highest percentage skill level a
 * character of the class is allowed to attain in any skill.  (After this
 * level, attempts to practice will say "You are already learned in this area."
 *
 * The second line controls the maximum percent gain in learnedness a character
 * is allowed per practice -- in other words, if the random die throw comes out
 * higher than this number, the gain will only be this number instead.
 *
 * The third line controls the minimu percent gain in learnedness a character
 * is allowed per practice -- in other words, if the random die throw comes
 * out below this number, the gain will be set up to this number.
 *
 * The fourth line simply sets whether the character knows 'spells' or 'skills'.
 * This does not affect anything except the message given to the character when
 * trying to practice (i.e. "You know of the following spells" vs. "You know of
 * the following skills" */

#define SPELL	0
#define SKILL	1

/* #define LEARNED_LEVEL	0  % known which is considered "learned" */
/* #define MAX_PER_PRAC		1  max percent gain in skill per practice */
/* #define MIN_PER_PRAC		2  min percent gain in skill per practice */
/* #define PRAC_TYPE		3  should it say 'spell' or 'skill'?	*/

int prac_params[4][NUM_CLASSES] = {
  /* MAG	CLE	THE	WAR	PSI	MON	PAL	RAN	WLK */
  { 95,		95,	85,	80,	85,	85,	85,	85,	85	},	/* learned level */
  { 100,	100,	12,	12,	12,	12,	30,	30,	12	},	/* max per practice */
  { 25,		25,	0,	0,	0,	0,	15,	15,	0	},	/* min per practice */
  { SPELL,	SPELL,	SKILL,	SKILL,	SKILL,	SKILL,	SKILL,	SKILL,	SKILL	},	/* prac name */
};

/* The appropriate rooms for each guildmaster/guildguard; controls which types
 * of people the various guildguards let through.  i.e., the first line shows
 * that from room 3017, only MAGIC_USERS are allowed to go south. Don't forget
 * to visit spec_assign.c if you create any new mobiles that should be a guild
 * master or guard so they can act appropriately. If you "recycle" the
 * existing mobs that are used in other guilds for your new guild, then you
 * don't have to change that file, only here. Guildguards are now implemented
 * via triggers. This code remains as an example. */
struct guild_info_type guild_info[] = {

/* Midgaard */
 { CLASS_MAGIC_USER,    3017,    SOUTH   },
 { CLASS_CLERIC,        3004,    NORTH   },
 { CLASS_THIEF,         3027,    EAST   },
 { CLASS_WARRIOR,       3021,    EAST   },
/* Psions study in the wizards' guild. */
 { CLASS_PSION,         3017,    SOUTH   },
/* The newest classes share guilds too. */
 { CLASS_WARLOCK,       3017,    SOUTH   },
 { CLASS_PALADIN,       3004,    NORTH   },
 { CLASS_PALADIN,       3021,    EAST   },
 { CLASS_MONK,          3021,    EAST   },
 { CLASS_RANGER,        3021,    EAST   },

/* Brass Dragon */
  { -999 /* all */ ,	5065,	WEST	},

/* this must go last -- add new guards above! */
  { -1, NOWHERE, -1}
};

/* Some initializations for characters, including initial skills */
void do_start(struct char_data *ch)
{
  int i;

  GET_LEVEL(ch) = 1;
  GET_EXP(ch) = 1;

  set_title(ch, NULL);
  /* Scores are bought at creation. Anyone who got here without buying any has
   * a spread that suits the class. Starting over also gives back what came
   * with levels: feats, powers and ability points. */
  if (point_buy_spent(&ch->real_abils) == 0) {
    default_abilities(GET_CLASS(ch), &ch->real_abils);
    apply_race(ch, GET_RACE(ch), 1);
  }
  for (i = 0; i <= MAX_FEATS; i++)
    GET_FEAT(ch, i) = 0;
  GET_ABILITY_RAISES(ch) = 0;
  ch->aff_abils = ch->real_abils;
  affect_total(ch);

  GET_MAX_HIT(ch)  = 0;
  GET_MAX_MANA(ch) = START_MANA;
  GET_MAX_MOVE(ch) = 82;
  GET_MAX_PSP(ch) = 0;

  switch (GET_CLASS(ch)) {

  case CLASS_MAGIC_USER:
    break;

  case CLASS_CLERIC:
    break;

  case CLASS_THIEF:
    SET_SKILL(ch, SKILL_SNEAK, 10);
    SET_SKILL(ch, SKILL_HIDE, 5);
    SET_SKILL(ch, SKILL_STEAL, 15);
    SET_SKILL(ch, SKILL_BACKSTAB, 10);
    SET_SKILL(ch, SKILL_PICK_LOCK, 10);
    SET_SKILL(ch, SKILL_TRACK, 10);
    break;

  case CLASS_WARRIOR:
    break;

  case CLASS_PSION:
    SET_SKILL(ch, SKILL_AUTOHYPNOSIS, 10);
    SET_SKILL(ch, SKILL_PSICRAFT, 10);
    SET_SKILL(ch, SKILL_USE_PSIONIC_DEVICE, 10);
    break;

  case CLASS_MONK:
    SET_SKILL(ch, SKILL_KICK, 10);
    SET_SKILL(ch, SKILL_SNEAK, 10);
    break;

  case CLASS_PALADIN:
    SET_SKILL(ch, SKILL_RESCUE, 10);
    /* Nobody becomes a paladin who is not good to begin with. */
    GET_ALIGNMENT(ch) = MAX(GET_ALIGNMENT(ch), 500);
    break;

  case CLASS_RANGER:
    SET_SKILL(ch, SKILL_TRACK, 20);
    SET_SKILL(ch, SKILL_SNEAK, 10);
    SET_SKILL(ch, SKILL_HIDE, 10);
    break;

  case CLASS_WARLOCK:
    SET_SKILL(ch, SKILL_USE_PSIONIC_DEVICE, 10);
    break;
  }

  advance_level(ch);

  GET_HIT(ch) = GET_MAX_HIT(ch);
  GET_MANA(ch) = GET_MAX_MANA(ch);
  GET_PSP(ch) = GET_MAX_PSP(ch);
  GET_MOVE(ch) = GET_MAX_MOVE(ch);

  GET_COND(ch, THIRST) = 24;
  GET_COND(ch, HUNGER) = 24;
  GET_COND(ch, DRUNK) = 0;

  if (CONFIG_SITEOK_ALL)
    SET_BIT_AR(PLR_FLAGS(ch), PLR_SITEOK);
}

/* Practice sessions gained on reaching a new level: two, and half the wisdom
 * modifier, whatever the class. Exposed so that anything reporting the number
 * to a player reports what levelling will actually give them. */
int practices_per_level(struct char_data *ch)
{
  /* The SRD's human learns a little more of everything. */
  int extra = (GET_RACE(ch) == RACE_HUMAN && GET_LEVEL(ch) % 2 == 1) ? 1 : 0;

  return 2 + MAX(0, ability_mod(ch->real_abils.wis) / 2) + extra;
}

/* Mana gained with each level after the first. Half casters get theirs before
 * they have spells to spend it on, and those who never will get a little. What
 * levels give depends on the character, not on what they have on. */
int mana_per_level(struct char_data *ch)
{
  int base;

  switch (GET_CLASS(ch)) {
  case CLASS_MAGIC_USER:
  case CLASS_CLERIC:
    base = 10;
    break;
  case CLASS_PALADIN:
  case CLASS_RANGER:
    base = 5;
    break;
  default:
    base = 2;
    break;
  }

  return base + MAX(0, ability_mod(ch->real_abils.intel) + ability_mod(ch->real_abils.wis));
}

/* Hit points gained on reaching a level, given what the two hit dice came to.
 * There are no dice at first level. Fighters are a little tougher than anyone
 * else at every level. */
static int level_hit_points(struct char_data *ch, int level, int dice)
{
  int hp = (level > 1 ? dice : START_HP) + ability_mod(ch->real_abils.con);

  if (GET_CLASS(ch) == CLASS_WARRIOR)
    hp++;

  return MAX(1, hp);
}

/* What each level gave before growth last changed. */
static int old_practices_per_level(struct char_data *ch)
{
  int practices = wisdom_practices(ch->real_abils.wis);

  if (IS_MAGIC_USER(ch) || IS_CLERIC(ch))
    return MAX(2, practices);

  return MIN(2, MAX(1, practices));
}

/* Bring a character saved before growth last changed up to what their levels
 * give now: the average of the dice for a mortal, and the most they could show
 * for an immortal. Feats and spells that add to either total still do.
 * Practices are only ever added. */
void recalculate_growth(struct char_data *ch)
{
  struct affected_type *af;
  int level, levels = MIN(GET_LEVEL(ch), LVL_IMMORT - 1), die = hit_die(GET_CLASS(ch));
  bool immortal = GET_LEVEL(ch) >= LVL_IMMORT;
  int hp, psp, mana;

  if (IS_NPC(ch) || GET_LEVEL(ch) < 1)
    return;

  feat_points(ch, &hp, &psp);
  for (level = 1; level <= levels; level++)
    hp += level_hit_points(ch, level, immortal ? 2 * die : die + 1);
  mana = START_MANA + (levels - 1) * mana_per_level(ch);

  for (af = ch->affected; af; af = af->next) {
    if (af->location == APPLY_HIT)
      hp += af->modifier;
    else if (af->location == APPLY_MANA)
      mana += af->modifier;
  }

  if (immortal) {
    hp = MAX(hp, GET_MAX_HIT(ch));
    mana = MAX(mana, GET_MAX_MANA(ch));
  } else
    GET_PRACTICES(ch) += levels * MAX(0,
        2 + MAX(0, ability_mod(ch->real_abils.wis) / 2) - old_practices_per_level(ch));

  GET_MAX_HIT(ch) = hp;
  GET_MAX_MANA(ch) = mana;
  /* Someone who was dying still is. */
  if (GET_HIT(ch) > 0)
    GET_HIT(ch) = hp;
  GET_MANA(ch) = mana;
}

/* Say what ch has to spend at a guildmaster, if anything. */
void show_unspent(struct char_data *ch)
{
  int feats = feats_unspent(ch), raises = ability_raises_unspent(ch), powers = powers_unspent(ch);
  int gifts = gifts_unspent(ch);

  if (feats)
    send_to_char(ch, "You can choose %d feat%s: see 'feats'.\r\n", feats, feats == 1 ? "" : "s");
  if (powers)
    send_to_char(ch, "You can learn %d psionic power%s.\r\n", powers, powers == 1 ? "" : "s");
  if (gifts)
    send_to_char(ch, "You can learn %d gift%s: see 'train gifts'.\r\n", gifts, gifts == 1 ? "" : "s");
  if (raises)
    send_to_char(ch, "You can raise %s abilit%s by a point.\r\n",
        raises == 1 ? "one" : "your", raises == 1 ? "y" : "ies");
  if (feats || powers || gifts || raises)
    send_to_char(ch, "Visit your guildmaster and type 'train'.\r\n");
}

/* A rogue learns the basics of parry and evade along with the level that opens
 * them, since neither has a command to try. Called for every level gained and
 * on entering the game, for rogues who passed those levels before the skills
 * existed. */
void learn_defenses(struct char_data *ch)
{
  static const int skills[] = { SKILL_PARRY, SKILL_EVADE };
  size_t i;

  if (IS_NPC(ch) || !IS_THIEF(ch))
    return;

  for (i = 0; i < sizeof(skills) / sizeof(*skills); i++)
    if (!GET_SKILL(ch, skills[i]) &&
        GET_LEVEL(ch) >= spell_info[skills[i]].min_level[CLASS_THIEF]) {
      SET_SKILL(ch, skills[i], DEFENSE_START);
      send_to_char(ch, "You learn the basics of %s. Practice it at your guild to get better.\r\n",
          spell_info[skills[i]].name);
    }
}

/* This function controls the change to maxmove, maxmana, and maxhp for each
 * class every time they gain a level. */
void advance_level(struct char_data *ch)
{
  int add_move = 0, die = hit_die(GET_CLASS(ch)), i;

  switch (GET_CLASS(ch)) {

  case CLASS_MAGIC_USER:
  case CLASS_CLERIC:
  case CLASS_PSION:
  case CLASS_WARLOCK:
    add_move = rand_number(0, 2);
    break;

  case CLASS_THIEF:
  case CLASS_WARRIOR:
  case CLASS_PALADIN:
  case CLASS_RANGER:
    add_move = rand_number(1, 3);
    break;

  case CLASS_MONK:
    add_move = rand_number(2, 4);
    break;
  }

  ch->points.max_hit += level_hit_points(ch, GET_LEVEL(ch), dice(2, die));
  ch->points.max_move += MAX(1, add_move);

  if (GET_LEVEL(ch) > 1)
    ch->points.max_mana += mana_per_level(ch);
  GET_MAX_PSP(ch) += psp_per_level(ch);

  GET_PRACTICES(ch) += practices_per_level(ch);

  i = class_attacks(GET_CLASS(ch), GET_LEVEL(ch));
  if (GET_LEVEL(ch) > 1 && i > class_attacks(GET_CLASS(ch), GET_LEVEL(ch) - 1))
    send_to_char(ch, "You gain the Extra Attack feat! You now attack %d times a round.\r\n", i);
  if (GET_LEVEL(ch) > 1)
    show_new_class_feats(ch);
  learn_defenses(ch);
  if (GET_LEVEL(ch) > 1 && GET_LEVEL(ch) < LVL_IMMORT)
    show_unspent(ch);

  if (GET_LEVEL(ch) >= LVL_IMMORT) {
    for (i = 0; i < 3; i++)
      GET_COND(ch, i) = (char) -1;
    SET_BIT_AR(PRF_FLAGS(ch), PRF_HOLYLIGHT);
  }

  snoop_check(ch);
  save_char(ch);
}

/* Objects and shops only know the four classes of stock tbaMUD. The others
 * count as whichever of those they are most like: what is too heavy or too
 * crude for a wizard is no better for a psion. */
int similar_class(int chclass)
{
  switch (chclass) {
  case CLASS_PSION:
  case CLASS_WARLOCK:
    return CLASS_MAGIC_USER;
  case CLASS_MONK:
    return CLASS_THIEF;
  case CLASS_PALADIN:
  case CLASS_RANGER:
    return CLASS_WARRIOR;
  default:
    return chclass;
  }
}

/* invalid_class is used by handler.c to determine if a piece of equipment is
 * usable by a particular class, based on the ITEM_ANTI_{class} bitvectors. */
int invalid_class(struct char_data *ch, struct obj_data *obj)
{
  switch (IS_NPC(ch) ? CLASS_UNDEFINED : similar_class(GET_CLASS(ch))) {
  case CLASS_MAGIC_USER:
    return OBJ_FLAGGED(obj, ITEM_ANTI_MAGIC_USER) != 0;
  case CLASS_CLERIC:
    return OBJ_FLAGGED(obj, ITEM_ANTI_CLERIC) != 0;
  case CLASS_THIEF:
    return OBJ_FLAGGED(obj, ITEM_ANTI_THIEF) != 0;
  case CLASS_WARRIOR:
    return OBJ_FLAGGED(obj, ITEM_ANTI_WARRIOR) != 0;
  default:
    return FALSE;
  }
}

/* SPELLS AND SKILLS.  This area defines which spells are assigned to which
 * classes, and the minimum level the character must be to use the spell or
 * skill. Those from stock tbaMUD, which had 30 mortal levels, are spread over
 * all 50. Psionic powers have a table of their own in psionics.c. */
void init_spell_levels(void)
{
  int i;

  /* EVERYONE */
  for (i = 0; i < NUM_CLASSES; i++)
    spell_level(SKILL_HARVEST, i, 5);

  /* MAGES */
  spell_level(SPELL_MAGIC_MISSILE, CLASS_MAGIC_USER, 1);
  spell_level(SPELL_DETECT_INVIS, CLASS_MAGIC_USER, 3);
  spell_level(SPELL_DETECT_MAGIC, CLASS_MAGIC_USER, 3);
  spell_level(SPELL_CHILL_TOUCH, CLASS_MAGIC_USER, 4);
  spell_level(SPELL_INFRAVISION, CLASS_MAGIC_USER, 4);
  spell_level(SPELL_INVISIBLE, CLASS_MAGIC_USER, 6);
  spell_level(SPELL_ARMOR, CLASS_MAGIC_USER, 6);
  spell_level(SPELL_BURNING_HANDS, CLASS_MAGIC_USER, 8);
  spell_level(SPELL_LOCATE_OBJECT, CLASS_MAGIC_USER, 9);
  spell_level(SPELL_STRENGTH, CLASS_MAGIC_USER, 9);
  spell_level(SKILL_CLEAR_MIND, CLASS_MAGIC_USER, 10);
  spell_level(SPELL_SHOCKING_GRASP, CLASS_MAGIC_USER, 11);
  spell_level(SPELL_SLEEP, CLASS_MAGIC_USER, 13);
  spell_level(SPELL_LIGHTNING_BOLT, CLASS_MAGIC_USER, 15);
  spell_level(SPELL_BLINDNESS, CLASS_MAGIC_USER, 15);
  spell_level(SPELL_DETECT_POISON, CLASS_MAGIC_USER, 16);
  spell_level(SPELL_COLOR_SPRAY, CLASS_MAGIC_USER, 18);
  spell_level(SPELL_ENERGY_DRAIN, CLASS_MAGIC_USER, 21);
  spell_level(SPELL_CURSE, CLASS_MAGIC_USER, 23);
  spell_level(SPELL_POISON, CLASS_MAGIC_USER, 23);
  spell_level(SPELL_FIREBALL, CLASS_MAGIC_USER, 25);
  spell_level(SPELL_CHARM, CLASS_MAGIC_USER, 26);
  spell_level(SPELL_IDENTIFY, CLASS_MAGIC_USER, 33);
  spell_level(SPELL_FLY, CLASS_MAGIC_USER, 36);
  spell_level(SPELL_CHAIN_LIGHTNING, CLASS_MAGIC_USER, 38);
  spell_level(SPELL_ENCHANT_WEAPON, CLASS_MAGIC_USER, 43);
  spell_level(SPELL_CLONE, CLASS_MAGIC_USER, 50);
  spell_level(SPELL_DISPEL_MAGIC, CLASS_MAGIC_USER, 13);

  /* CLERICS */
  spell_level(SPELL_CURE_LIGHT, CLASS_CLERIC, 1);
  spell_level(SPELL_ARMOR, CLASS_CLERIC, 1);
  spell_level(SPELL_CREATE_FOOD, CLASS_CLERIC, 3);
  spell_level(SPELL_CREATE_WATER, CLASS_CLERIC, 3);
  spell_level(SPELL_DETECT_POISON, CLASS_CLERIC, 4);
  spell_level(SPELL_DETECT_ALIGN, CLASS_CLERIC, 6);
  spell_level(SPELL_CURE_BLIND, CLASS_CLERIC, 6);
  spell_level(SPELL_BLESS, CLASS_CLERIC, 8);
  spell_level(SPELL_DETECT_INVIS, CLASS_CLERIC, 9);
  spell_level(SPELL_BLINDNESS, CLASS_CLERIC, 9);
  spell_level(SPELL_STRENGTH, CLASS_CLERIC, 9);
  spell_level(SPELL_RENEWAL, CLASS_CLERIC, 10);
  spell_level(SKILL_CLEAR_MIND, CLASS_CLERIC, 10);
  spell_level(SPELL_INFRAVISION, CLASS_CLERIC, 11);
  spell_level(SPELL_PROT_FROM_EVIL, CLASS_CLERIC, 13);
  spell_level(SPELL_POISON, CLASS_CLERIC, 13);
  spell_level(SPELL_SEARING_LIGHT, CLASS_CLERIC, 13);
  spell_level(SPELL_GROUP_ARMOR, CLASS_CLERIC, 15);
  spell_level(SPELL_CURE_CRITIC, CLASS_CLERIC, 15);
  spell_level(SPELL_SUMMON, CLASS_CLERIC, 16);
  spell_level(SPELL_REMOVE_POISON, CLASS_CLERIC, 16);
  spell_level(SPELL_IDENTIFY, CLASS_CLERIC, 18);
  spell_level(SPELL_WORD_OF_RECALL, CLASS_CLERIC, 20);
  spell_level(SPELL_DARKNESS, CLASS_CLERIC, 20);
  spell_level(SPELL_EARTHQUAKE, CLASS_CLERIC, 20);
  spell_level(SPELL_HARM, CLASS_CLERIC, 21);
  spell_level(SPELL_DISPEL_EVIL, CLASS_CLERIC, 23);
  spell_level(SPELL_DISPEL_GOOD, CLASS_CLERIC, 23);
  spell_level(SPELL_SANCTUARY, CLASS_CLERIC, 25);
  spell_level(SPELL_CALL_LIGHTNING, CLASS_CLERIC, 25);
  spell_level(SPELL_HEAL, CLASS_CLERIC, 26);
  spell_level(SPELL_CONTROL_WEATHER, CLASS_CLERIC, 28);
  spell_level(SPELL_SENSE_LIFE, CLASS_CLERIC, 30);
  spell_level(SPELL_GROUP_HEAL, CLASS_CLERIC, 36);
  spell_level(SPELL_REMOVE_CURSE, CLASS_CLERIC, 43);
  spell_level(SPELL_DISPEL_MAGIC, CLASS_CLERIC, 13);

  /* THIEVES */
  spell_level(SKILL_SNEAK, CLASS_THIEF, 1);
  spell_level(SKILL_PICK_LOCK, CLASS_THIEF, 3);
  spell_level(SKILL_BACKSTAB, CLASS_THIEF, 4);
  spell_level(SKILL_STEAL, CLASS_THIEF, 6);
  spell_level(SKILL_HIDE, CLASS_THIEF, 8);
  spell_level(SKILL_TRACK, CLASS_THIEF, 9);
  spell_level(SKILL_TRIP, CLASS_THIEF, 10);
  spell_level(SKILL_PARRY, CLASS_THIEF, 12);
  spell_level(SKILL_EVADE, CLASS_THIEF, 15);
  spell_level(SKILL_DISARM, CLASS_THIEF, 18);

  /* WARRIORS */
  spell_level(SKILL_KICK, CLASS_WARRIOR, 1);
  spell_level(SKILL_RESCUE, CLASS_WARRIOR, 4);
  spell_level(SKILL_TRIP, CLASS_WARRIOR, 8);
  spell_level(SKILL_BANDAGE, CLASS_WARRIOR, 11);
  spell_level(SKILL_TRACK, CLASS_WARRIOR, 15);
  spell_level(SKILL_DISARM, CLASS_WARRIOR, 15);
  spell_level(SKILL_BASH, CLASS_WARRIOR, 20);
  spell_level(SKILL_GRAPPLE, CLASS_WARRIOR, 22);
  spell_level(SKILL_WHIRLWIND, CLASS_WARRIOR, 26);

  /* PSIONS */
  spell_level(SKILL_AUTOHYPNOSIS, CLASS_PSION, 1);
  spell_level(SKILL_PSICRAFT, CLASS_PSION, 1);
  spell_level(SKILL_USE_PSIONIC_DEVICE, CLASS_PSION, 1);

  /* MONKS */
  spell_level(SKILL_KICK, CLASS_MONK, 1);
  spell_level(SKILL_SNEAK, CLASS_MONK, 3);
  spell_level(SKILL_TRIP, CLASS_MONK, 8);
  spell_level(SKILL_HIDE, CLASS_MONK, 10);
  spell_level(SKILL_GRAPPLE, CLASS_MONK, 15);
  spell_level(SKILL_DISARM, CLASS_MONK, 18);

  /* PALADINS. Their spells, and a ranger's, are the SRD's where the game has
   * them, and start at the SRD's 4th level. */
  spell_level(SKILL_RESCUE, CLASS_PALADIN, 1);
  spell_level(SKILL_KICK, CLASS_PALADIN, 4);
  spell_level(SKILL_BANDAGE, CLASS_PALADIN, 8);
  spell_level(SKILL_BASH, CLASS_PALADIN, 20);
  spell_level(SPELL_DETECT_ALIGN, CLASS_PALADIN, 1);
  spell_level(SPELL_CURE_LIGHT, CLASS_PALADIN, 10);
  spell_level(SPELL_BLESS, CLASS_PALADIN, 10);
  spell_level(SPELL_DETECT_POISON, CLASS_PALADIN, 10);
  spell_level(SPELL_CREATE_WATER, CLASS_PALADIN, 10);
  spell_level(SPELL_PROT_FROM_EVIL, CLASS_PALADIN, 13);
  spell_level(SPELL_STRENGTH, CLASS_PALADIN, 20);
  spell_level(SPELL_RENEWAL, CLASS_PALADIN, 20);
  spell_level(SPELL_CURE_BLIND, CLASS_PALADIN, 28);
  spell_level(SPELL_REMOVE_POISON, CLASS_PALADIN, 28);
  spell_level(SPELL_DISPEL_MAGIC, CLASS_PALADIN, 28);
  spell_level(SPELL_REMOVE_CURSE, CLASS_PALADIN, 30);
  spell_level(SPELL_CURE_CRITIC, CLASS_PALADIN, 35);
  spell_level(SPELL_DISPEL_EVIL, CLASS_PALADIN, 35);

  /* RANGERS */
  spell_level(SKILL_TRACK, CLASS_RANGER, 1);
  spell_level(SKILL_KICK, CLASS_RANGER, 3);
  spell_level(SKILL_SNEAK, CLASS_RANGER, 5);
  spell_level(SKILL_HIDE, CLASS_RANGER, 5);
  spell_level(SKILL_BANDAGE, CLASS_RANGER, 8);
  spell_level(SKILL_DISARM, CLASS_RANGER, 18);
  spell_level(SPELL_DETECT_POISON, CLASS_RANGER, 10);
  spell_level(SPELL_INFRAVISION, CLASS_RANGER, 13);
  spell_level(SPELL_CURE_LIGHT, CLASS_RANGER, 20);
  spell_level(SPELL_BARKSKIN, CLASS_RANGER, 20);
  spell_level(SPELL_REMOVE_POISON, CLASS_RANGER, 28);
  spell_level(SPELL_WATERWALK, CLASS_RANGER, 28);
  spell_level(SPELL_CURE_CRITIC, CLASS_RANGER, 35);

  /* WARLOCKS. Their gifts have a table of their own in warlock.c. */
  spell_level(SKILL_USE_PSIONIC_DEVICE, CLASS_WARLOCK, 1);
  spell_level(SKILL_HIDE, CLASS_WARLOCK, 8);
  spell_level(SKILL_SNEAK, CLASS_WARLOCK, 15);
}

/* This is the exp given to implementors -- it must always be greater than the
 * exp required for immortality, plus at least 20,000 or so. */
#define EXP_MAX  10000000

/* Experience a character needs in total to be of a level. Going from level n to
 * the next takes 500 * n, whatever the class, which is ten kills of monsters of
 * level n: see moblevel.c. */
int level_exp(int chclass, int level)
{
  if (level > LVL_IMPL || level < 0) {
    log("SYSERR: Requesting exp for invalid level %d!", level);
    return 0;
  }

  /* Gods have exp close to EXP_MAX.  This statement should never have to
   * changed, regardless of how many mortal or immortal levels exist. */
   if (level > LVL_IMMORT) {
     return EXP_MAX - ((LVL_IMPL - level) * 1000);
   }

  if (level <= 1)
    return level;

  return 250 * level * (level - 1);
}

/* Titles from level 21 on, for the classes and levels stock tbaMUD had none
 * for. One lasts three levels, and is the same for everyone. */
static const char *late_title(int chclass, int level)
{
  static const char *titles[NUM_CLASSES][10] = {
    { "the Warden of Wards", "the Shaper of Storms", "the Reader of Stars",
      "the Binder of Names", "the Keeper of Secrets", "the Weaver of Worlds",
      "the Master of the Arcane", "the Lore Master", "the Grand Magus", "the Archmage" },
    { "the Shepherd", "the Keeper of the Flame", "the Confessor", "the Miracle Worker",
      "the Voice of the Temple", "the Hand of the Gods", "the Oracle", "the Prophet",
      "the Saint", "the High Priest" },
    { "the Shadow", "the Spy", "the Phantom", "the Nightblade", "the Unseen",
      "the Whisper", "the Ghost", "the Guildmaster", "the Shadow Lord", "the Master Thief" },
    { "the Banneret", "the Captain", "the Commander", "the Weapon Master",
      "the Conqueror", "the Lord of Battle", "the General", "the Marshal",
      "the Warlord", "the Champion of Champions" },
    { "the Dream Walker", "the Mind Bender", "the Ectoplasmist", "the Far Hand",
      "the Thought Eater", "the Mind Lord", "the Seer Beyond", "the Transcendent",
      "the Master of Minds", "the Pure Thought" },
    { "the Iron Hand", "the Unmoved", "the Clear Water", "the Falling Leaf",
      "the Closed Circle", "the Open Palm", "the Silent Master", "the Elder of the Order",
      "the Grand Master", "the Perfected" },
    { "the Shield of the Weak", "the Oathkeeper", "the Bane of Evil", "the Blessed Blade",
      "the Radiant", "the Banner of Hope", "the Lord Protector", "the Hand of Justice",
      "the Exemplar", "the Champion of Light" },
    { "the Strider", "the Wolf's Friend", "the Beast Hunter", "the Two-Bladed",
      "the Watcher of the Marches", "the Green Shadow", "the Hunter of Hunters",
      "the Lord of the Trail", "the Warden of the Wild", "the Master of the Hunt" },
    { "the Ember-Eyed", "the Twice-Named", "the Night Caller", "the Dread Tongue",
      "the Keeper of the Pact", "the Voice Below", "the Burning Shade", "the Oathbinder",
      "the Hollow Crown", "the Lord of Witchfire" },
  };

  if (chclass < 0 || chclass >= NUM_CLASSES || level < 21 || level >= LVL_IMMORT)
    return NULL;

  return titles[chclass][(level - 21) / 3];
}

/* The classes stock tbaMUD did not have use the same titles whatever the
 * character's sex. NULL for the others, or a level without a title here. */
static const char *new_class_title(int chclass, int level)
{
  static const char *titles[][20] = {
  { "the Untested", "the Sensitive", "the Listener", "the Dowser", "the Medium",
    "the Focused", "the Thinker", "the Mind Reader", "the Adept of the Mind",
    "the Empath", "the Telepath", "the Clairsentient", "the Shaper", "the Kineticist",
    "the Nomad", "the Egoist", "the Savant", "the Mentalist", "the Visionary",
    "the Psion" },
  { "the Novice of the Hand", "the Water Carrier", "the Sweeper of Steps", "the Student",
    "the Stance Keeper", "the Quick Hand", "the Bare Fist", "the Initiate", "the Disciple",
    "the Voice of the Order", "the Breaker of Boards", "the Swift", "the Balanced",
    "the Patient", "the Still Mind", "the Leaping Crane", "the Coiled Snake",
    "the Crouching Tiger", "the Teacher", "the Monk" },
  { "the Page", "the Postulant", "the Squire", "the Shield Bearer", "the Sworn",
    "the Devoted", "the Steadfast", "the Defender", "the Vigilant", "the Knight Errant",
    "the Protector", "the Gallant", "the Just", "the Merciful", "the Undaunted",
    "the Turner of the Dead", "the Crusader", "the Guardian", "the Righteous",
    "the Paladin" },
  { "the Wanderer", "the Forager", "the Trapper", "the Scout", "the Tracker",
    "the Outrider", "the Woodwalker", "the Pathfinder", "the Bowyer", "the Hunter",
    "the Stalker", "the Hawk-Eyed", "the Trailblazer", "the Borderer", "the Forester",
    "the Skirmisher", "the Bounty Hunter", "the Foe Hunter", "the Warden", "the Ranger" },
  { "the Whisper-Touched", "the Candle Gazer", "the Curious", "the Dabbler",
    "the Bargainer", "the Marked", "the Ash-Handed", "the Hexer", "the Fire Eater",
    "the Pact-Sworn", "the Evil Eye", "the Shunned", "the Dusk Walker", "the Beguiler",
    "the Spellthief", "the Borrower", "the Cursed", "the Unhallowed", "the Dark Tongue",
    "the Warlock" },
  };
  static const char *immortals[][3] = {
    { "the Immortal Mind", "the Avatar of Thought", "the God Mind" },
    { "the Immortal Master", "the Avatar of Balance", "the Still Center" },
    { "the Immortal Defender", "the Avatar of Justice", "the Light Itself" },
    { "the Immortal Hunter", "the Avatar of the Wild", "the First Hunter" },
    { "the Immortal Patron", "the Avatar of Dusk", "the Other Side of the Bargain" },
  };

  if (chclass < CLASS_PSION || chclass >= NUM_CLASSES)
    return NULL;

  switch (level) {
  case LVL_IMMORT: return immortals[chclass - CLASS_PSION][0];
  case LVL_GOD:    return immortals[chclass - CLASS_PSION][1];
  case LVL_GRGOD:  return immortals[chclass - CLASS_PSION][2];
  default:
    return level <= 20 ? titles[chclass - CLASS_PSION][level - 1] : late_title(chclass, level);
  }
}

/* Default titles of male characters. */
const char *title_male(int chclass, int level)
{
  if (level <= 0 || level > LVL_IMPL)
    return "the Man";
  if (level == LVL_IMPL)
    return "the Implementor";
  if (new_class_title(chclass, level))
    return new_class_title(chclass, level);
  if (level >= 21 && level < LVL_IMMORT && chclass >= 0 && chclass < NUM_CLASSES)
    return late_title(chclass, level);

  switch (chclass) {

    case CLASS_MAGIC_USER:
    switch (level) {
      case  1: return "the Apprentice of Magic";
      case  2: return "the Spell Student";
      case  3: return "the Scholar of Magic";
      case  4: return "the Delver in Spells";
      case  5: return "the Medium of Magic";
      case  6: return "the Scribe of Magic";
      case  7: return "the Seer";
      case  8: return "the Sage";
      case  9: return "the Illusionist";
      case 10: return "the Abjurer";
      case 11: return "the Invoker";
      case 12: return "the Enchanter";
      case 13: return "the Conjurer";
      case 14: return "the Magician";
      case 15: return "the Creator";
      case 16: return "the Savant";
      case 17: return "the Magus";
      case 18: return "the Wizard";
      case 19: return "the Warlock";
      case 20: return "the Sorcerer";
      case LVL_IMMORT: return "the Immortal Warlock";
      case LVL_GOD: return "the Avatar of Magic";
      case LVL_GRGOD: return "the God of Magic";
      default: return "the Mage";
    }

    case CLASS_CLERIC:
    switch (level) {
      case  1: return "the Believer";
      case  2: return "the Attendant";
      case  3: return "the Acolyte";
      case  4: return "the Novice";
      case  5: return "the Missionary";
      case  6: return "the Adept";
      case  7: return "the Deacon";
      case  8: return "the Vicar";
      case  9: return "the Priest";
      case 10: return "the Minister";
      case 11: return "the Canon";
      case 12: return "the Levite";
      case 13: return "the Curate";
      case 14: return "the Monk";
      case 15: return "the Healer";
      case 16: return "the Chaplain";
      case 17: return "the Expositor";
      case 18: return "the Bishop";
      case 19: return "the Arch Bishop";
      case 20: return "the Patriarch";
      case LVL_IMMORT: return "the Immortal Cardinal";
      case LVL_GOD: return "the Inquisitor";
      case LVL_GRGOD: return "the God of Good and Evil";
      default: return "the Cleric";
    }

    case CLASS_THIEF:
    switch (level) {
      case  1: return "the Pilferer";
      case  2: return "the Footpad";
      case  3: return "the Filcher";
      case  4: return "the Pick-Pocket";
      case  5: return "the Sneak";
      case  6: return "the Pincher";
      case  7: return "the Cut-Purse";
      case  8: return "the Snatcher";
      case  9: return "the Sharper";
      case 10: return "the Rogue";
      case 11: return "the Robber";
      case 12: return "the Magsman";
      case 13: return "the Highwayman";
      case 14: return "the Burglar";
      case 15: return "the Thief";
      case 16: return "the Knifer";
      case 17: return "the Quick-Blade";
      case 18: return "the Killer";
      case 19: return "the Brigand";
      case 20: return "the Cut-Throat";
      case LVL_IMMORT: return "the Immortal Assassin";
      case LVL_GOD: return "the Demi God of Thieves";
      case LVL_GRGOD: return "the God of Thieves and Tradesmen";
      default: return "the Thief";
    }

    case CLASS_WARRIOR:
    switch(level) {
      case  1: return "the Swordpupil";
      case  2: return "the Recruit";
      case  3: return "the Sentry";
      case  4: return "the Fighter";
      case  5: return "the Soldier";
      case  6: return "the Warrior";
      case  7: return "the Veteran";
      case  8: return "the Swordsman";
      case  9: return "the Fencer";
      case 10: return "the Combatant";
      case 11: return "the Hero";
      case 12: return "the Myrmidon";
      case 13: return "the Swashbuckler";
      case 14: return "the Mercenary";
      case 15: return "the Swordmaster";
      case 16: return "the Lieutenant";
      case 17: return "the Champion";
      case 18: return "the Dragoon";
      case 19: return "the Cavalier";
      case 20: return "the Knight";
      case LVL_IMMORT: return "the Immortal Warlord";
      case LVL_GOD: return "the Extirpator";
      case LVL_GRGOD: return "the God of War";
      default: return "the Warrior";
    }
  }

  /* Default title for classes which do not have titles defined */
  return "the Classless";
}

/* Default titles of female characters. */
const char *title_female(int chclass, int level)
{
  if (level <= 0 || level > LVL_IMPL)
    return "the Woman";
  if (level == LVL_IMPL)
    return "the Implementress";
  if (new_class_title(chclass, level))
    return new_class_title(chclass, level);
  if (level >= 21 && level < LVL_IMMORT && chclass >= 0 && chclass < NUM_CLASSES)
    return late_title(chclass, level);

  switch (chclass) {

    case CLASS_MAGIC_USER:
    switch (level) {
      case  1: return "the Apprentice of Magic";
      case  2: return "the Spell Student";
      case  3: return "the Scholar of Magic";
      case  4: return "the Delveress in Spells";
      case  5: return "the Medium of Magic";
      case  6: return "the Scribess of Magic";
      case  7: return "the Seeress";
      case  8: return "the Sage";
      case  9: return "the Illusionist";
      case 10: return "the Abjuress";
      case 11: return "the Invoker";
      case 12: return "the Enchantress";
      case 13: return "the Conjuress";
      case 14: return "the Witch";
      case 15: return "the Creator";
      case 16: return "the Savant";
      case 17: return "the Craftess";
      case 18: return "the Wizard";
      case 19: return "the War Witch";
      case 20: return "the Sorceress";
      case LVL_IMMORT: return "the Immortal Enchantress";
      case LVL_GOD: return "the Empress of Magic";
      case LVL_GRGOD: return "the Goddess of Magic";
      default: return "the Witch";
    }

    case CLASS_CLERIC:
    switch (level) {
      case  1: return "the Believer";
      case  2: return "the Attendant";
      case  3: return "the Acolyte";
      case  4: return "the Novice";
      case  5: return "the Missionary";
      case  6: return "the Adept";
      case  7: return "the Deaconess";
      case  8: return "the Vicaress";
      case  9: return "the Priestess";
      case 10: return "the Lady Minister";
      case 11: return "the Canon";
      case 12: return "the Levitess";
      case 13: return "the Curess";
      case 14: return "the Nunne";
      case 15: return "the Healess";
      case 16: return "the Chaplain";
      case 17: return "the Expositress";
      case 18: return "the Bishop";
      case 19: return "the Arch Lady of the Church";
      case 20: return "the Matriarch";
      case LVL_IMMORT: return "the Immortal Priestess";
      case LVL_GOD: return "the Inquisitress";
      case LVL_GRGOD: return "the Goddess of Good and Evil";
      default: return "the Cleric";
    }

    case CLASS_THIEF:
    switch (level) {
      case  1: return "the Pilferess";
      case  2: return "the Footpad";
      case  3: return "the Filcheress";
      case  4: return "the Pick-Pocket";
      case  5: return "the Sneak";
      case  6: return "the Pincheress";
      case  7: return "the Cut-Purse";
      case  8: return "the Snatcheress";
      case  9: return "the Sharpress";
      case 10: return "the Rogue";
      case 11: return "the Robber";
      case 12: return "the Magswoman";
      case 13: return "the Highwaywoman";
      case 14: return "the Burglaress";
      case 15: return "the Thief";
      case 16: return "the Knifer";
      case 17: return "the Quick-Blade";
      case 18: return "the Murderess";
      case 19: return "the Brigand";
      case 20: return "the Cut-Throat";
      case LVL_IMMORT: return "the Immortal Assassin";
      case LVL_GOD: return "the Demi Goddess of Thieves";
      case LVL_GRGOD: return "the Goddess of Thieves and Tradesmen";
      default: return "the Thief";
    }

    case CLASS_WARRIOR:
    switch(level) {
      case  1: return "the Swordpupil";
      case  2: return "the Recruit";
      case  3: return "the Sentress";
      case  4: return "the Fighter";
      case  5: return "the Soldier";
      case  6: return "the Warrior";
      case  7: return "the Veteran";
      case  8: return "the Swordswoman";
      case  9: return "the Fenceress";
      case 10: return "the Combatess";
      case 11: return "the Heroine";
      case 12: return "the Myrmidon";
      case 13: return "the Swashbuckleress";
      case 14: return "the Mercenaress";
      case 15: return "the Swordmistress";
      case 16: return "the Lieutenant";
      case 17: return "the Lady Champion";
      case 18: return "the Lady Dragoon";
      case 19: return "the Cavalier";
      case 20: return "the Lady Knight";
      case LVL_IMMORT: return "the Immortal Lady of War";
      case LVL_GOD: return "the Queen of Destruction";
      case LVL_GRGOD: return "the Goddess of War";
      default: return "the Warrior";
    }
  }

  /* Default title for classes which do not have titles defined */
  return "the Classless";
}


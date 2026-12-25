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

/* Names first */
const char *class_abbrevs[] = {
  "Wi",
  "Cl",
  "Ro",
  "Fi",
  "Ps",
  "\n"
};

const char *pc_class_types[] = {
  "Wizard",
  "Cleric",
  "Rogue",
  "Fighter",
  "Psion",
  "\n"
};

/* The menu for choosing a class in interpreter.c: */
const char *class_menu =
"\r\n"
"Select a class:\r\n"
"  [\t(C\t)]leric\r\n"
"  [\t(R\t)]ogue\r\n"
"  [\t(F\t)]ighter\r\n"
"  [\t(W\t)]izard\r\n"
"  [\t(P\t)]sion\r\n";

/* The code to interpret a class letter -- used in interpreter.c when a new
 * character is selecting a class and by 'set class' in act.wizard.c. The old
 * letters for magic user and thief still work; w is now the wizard. */
int parse_class(char arg)
{
  arg = LOWER(arg);

  switch (arg) {
  case 'w':
  case 'm': return CLASS_MAGIC_USER;
  case 'c': return CLASS_CLERIC;
  case 'f': return CLASS_WARRIOR;
  case 'r':
  case 't': return CLASS_THIEF;
  case 'p': return CLASS_PSION;
  default:  return CLASS_UNDEFINED;
  }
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
  /* MAG	CLE	THE	WAR	PSI */
  { 95,		95,	85,	80,	85	},	/* learned level */
  { 100,	100,	12,	12,	12	},	/* max per practice */
  { 25,		25,	0,	0,	0	},	/* min per practice */
  { SPELL,	SPELL,	SKILL,	SKILL,	SKILL	},	/* prac name */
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
  GET_MAX_MANA(ch) = 100;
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

/* Practice sessions gained on reaching a new level. Wisdom sets the figure and
 * the class bounds it: a caster never gains fewer than two, and everyone else
 * gains one or two however wise they are, so wisdom past 12 buys a warrior
 * nothing. Exposed so that anything reporting the number to a player reports
 * what levelling will actually give them. */
int practices_per_level(struct char_data *ch)
{
  /* The SRD's human learns a little more of everything. */
  int extra = (GET_RACE(ch) == RACE_HUMAN && GET_LEVEL(ch) % 2 == 1) ? 1 : 0;

  if (IS_MAGIC_USER(ch) || IS_CLERIC(ch))
    return MAX(2, wisdom_practices(GET_WIS(ch))) + extra;

  return MIN(2, MAX(1, wisdom_practices(GET_WIS(ch)))) + extra;
}

/* Say what ch has to spend at a guildmaster, if anything. */
void show_unspent(struct char_data *ch)
{
  int feats = feats_unspent(ch), raises = ability_raises_unspent(ch), powers = powers_unspent(ch);

  if (feats)
    send_to_char(ch, "You can choose %d feat%s: see 'feats'.\r\n", feats, feats == 1 ? "" : "s");
  if (powers)
    send_to_char(ch, "You can learn %d psionic power%s.\r\n", powers, powers == 1 ? "" : "s");
  if (raises)
    send_to_char(ch, "You can raise %s abilit%s by a point.\r\n",
        raises == 1 ? "one" : "your", raises == 1 ? "y" : "ies");
  if (feats || powers || raises)
    send_to_char(ch, "Visit your guildmaster and type 'train'.\r\n");
}

/* This function controls the change to maxmove, maxmana, and maxhp for each
 * class every time they gain a level. */
void advance_level(struct char_data *ch)
{
  int add_hp, add_mana = 0, add_move = 0, i;

  /* A full hit die at first level and a roll after that, plus Constitution. */
  add_hp = hit_die(GET_CLASS(ch));
  if (GET_LEVEL(ch) > 1)
    add_hp = rand_number(1, add_hp);
  add_hp += ability_mod(GET_CON(ch));

  switch (GET_CLASS(ch)) {

  case CLASS_MAGIC_USER:
    add_mana = rand_number(GET_LEVEL(ch), (int)(1.5 * GET_LEVEL(ch)));
    add_mana = MIN(add_mana, 10);
    add_move = rand_number(0, 2);
    break;

  case CLASS_CLERIC:
    add_mana = rand_number(GET_LEVEL(ch), (int)(1.5 * GET_LEVEL(ch)));
    add_mana = MIN(add_mana, 10);
    add_move = rand_number(0, 2);
    break;

  case CLASS_THIEF:
    add_mana = 0;
    add_move = rand_number(1, 3);
    break;

  case CLASS_WARRIOR:
    add_mana = 0;
    add_move = rand_number(1, 3);
    break;

  case CLASS_PSION:
    add_mana = 0;
    add_move = rand_number(0, 2);
    break;
  }

  ch->points.max_hit += MAX(1, add_hp);
  ch->points.max_move += MAX(1, add_move);

  if (GET_LEVEL(ch) > 1)
    ch->points.max_mana += add_mana;
  GET_MAX_PSP(ch) += psp_per_level(ch);

  GET_PRACTICES(ch) += practices_per_level(ch);

  i = class_attacks(GET_CLASS(ch), GET_LEVEL(ch));
  if (GET_LEVEL(ch) > 1 && i > class_attacks(GET_CLASS(ch), GET_LEVEL(ch) - 1))
    send_to_char(ch, "You gain the Extra Attack feat! You now attack %d times a round.\r\n", i);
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

/* invalid_class is used by handler.c to determine if a piece of equipment is
 * usable by a particular class, based on the ITEM_ANTI_{class} bitvectors. */
int invalid_class(struct char_data *ch, struct obj_data *obj)
{
  /* What is too heavy or too crude for a wizard is no better for a psion. */
  if (OBJ_FLAGGED(obj, ITEM_ANTI_MAGIC_USER) && (IS_MAGIC_USER(ch) || IS_PSION(ch)))
    return TRUE;

  if (OBJ_FLAGGED(obj, ITEM_ANTI_CLERIC) && IS_CLERIC(ch))
    return TRUE;

  if (OBJ_FLAGGED(obj, ITEM_ANTI_WARRIOR) && IS_WARRIOR(ch))
    return TRUE;

  if (OBJ_FLAGGED(obj, ITEM_ANTI_THIEF) && IS_THIEF(ch))
    return TRUE;

  return FALSE;
}

/* SPELLS AND SKILLS.  This area defines which spells are assigned to which
 * classes, and the minimum level the character must be to use the spell or
 * skill. Those from stock tbaMUD, which had 30 mortal levels, are spread over
 * all 50. Psionic powers have a table of their own in psionics.c. */
void init_spell_levels(void)
{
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
  spell_level(SPELL_DISPEL_EVIL, CLASS_CLERIC, 23);
  spell_level(SPELL_DISPEL_GOOD, CLASS_CLERIC, 23);
  spell_level(SPELL_SANCTUARY, CLASS_CLERIC, 25);
  spell_level(SPELL_CALL_LIGHTNING, CLASS_CLERIC, 25);
  spell_level(SPELL_HEAL, CLASS_CLERIC, 26);
  spell_level(SPELL_CONTROL_WEATHER, CLASS_CLERIC, 28);
  spell_level(SPELL_SENSE_LIFE, CLASS_CLERIC, 30);
  spell_level(SPELL_HARM, CLASS_CLERIC, 31);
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
  };

  if (chclass < 0 || chclass >= NUM_CLASSES || level < 21 || level >= LVL_IMMORT)
    return NULL;

  return titles[chclass][(level - 21) / 3];
}

/* Psions have the same titles whatever their sex. */
static const char *psion_title(int level)
{
  static const char *titles[] = {
    "the Untested", "the Sensitive", "the Listener", "the Dowser", "the Medium",
    "the Focused", "the Thinker", "the Mind Reader", "the Adept of the Mind",
    "the Empath", "the Telepath", "the Clairsentient", "the Shaper", "the Kineticist",
    "the Nomad", "the Egoist", "the Savant", "the Mentalist", "the Visionary",
    "the Psion"
  };

  switch (level) {
  case LVL_IMMORT: return "the Immortal Mind";
  case LVL_GOD:    return "the Avatar of Thought";
  case LVL_GRGOD:  return "the God Mind";
  default:
    return level <= 20 ? titles[level - 1] : late_title(CLASS_PSION, level);
  }
}

/* Default titles of male characters. */
const char *title_male(int chclass, int level)
{
  if (level <= 0 || level > LVL_IMPL)
    return "the Man";
  if (level == LVL_IMPL)
    return "the Implementor";
  if (chclass == CLASS_PSION)
    return psion_title(level);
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
  if (chclass == CLASS_PSION)
    return psion_title(level);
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


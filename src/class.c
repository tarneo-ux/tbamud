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
#include "comm.h"
#include "spells.h"
#include "interpreter.h"
#include "constants.h"
#include "act.h"
#include "class.h"
#include "handler.h"
#include "race.h"
#include "hybrid.h"
#include "remort.h"

/* Names first */
const char *class_abbrevs[] = {
  "Mu",
  "Cl",
  "Th",
  "Wa",
  "Sb",
  "Rg",
  "Pa",
  "Tg",
  "Re",
  "Gw",
  "Nb",
  "In",
  "Wl",
  "Dc",
  "Mk",
  "Ps",
  "\n"
};

const char *pc_class_types[] = {
  "Magic User",
  "Cleric",
  "Thief",
  "Warrior",
  "Spellblade",
  "Runeguard",
  "Paladin",
  "Theurge",
  "Reaver",
  "Gravewarden",
  "Nightblade",
  "Inquisitor",
  "Warlock",
  "Dawncaller",
  "Monk",
  "Psion",
  "\n"
};

/* The menu for choosing a class in interpreter.c. The remort classes are not on it:
 * remort.c offers those. */
const char *class_menu =
"\r\n"
"Select a class:\r\n"
"  [\t(C\t)]leric\r\n"
"  [\t(T\t)]hief\r\n"
"  [\t(W\t)]arrior\r\n"
"  [\t(M\t)]agic-user\r\n"
"Hybrid classes, which do two jobs fairly well:\r\n"
"  [\t(S\t)]pellblade (warrior and magic user, puts spells into a weapon)\r\n"
"  [\t(R\t)]uneguard  (warrior and magic user, protects the others)\r\n"
"  [\t(P\t)]aladin    (warrior and cleric, fights with holy power)\r\n"
"  T[\t(H\t)]eurge    (magic user and cleric, harms and heals)\r\n";

/* The code to interpret a class letter -- used in interpreter.c when a new
 * character is selecting a class and by 'set class' in act.wizard.c. */
int parse_class(char arg)
{
  arg = LOWER(arg);

  switch (arg) {
  case 'm': return CLASS_MAGIC_USER;
  case 'c': return CLASS_CLERIC;
  case 'w': return CLASS_WARRIOR;
  case 't': return CLASS_THIEF;
  case 's': return CLASS_SPELLBLADE;
  case 'r': return CLASS_RUNEGUARD;
  case 'p': return CLASS_PALADIN;
  case 'h': return CLASS_THEURGE;
  case 'e': return CLASS_REAVER;
  case 'g': return CLASS_GRAVEWARDEN;
  case 'n': return CLASS_NIGHTBLADE;
  case 'i': return CLASS_INQUISITOR;
  case 'l': return CLASS_WARLOCK;
  case 'd': return CLASS_DAWNCALLER;
  case 'k': return CLASS_MONK;
  case 'o': return CLASS_PSION;
  default:  return CLASS_UNDEFINED;
  }
}

/* Whether a class is only for those who remort. */
bool is_remort_class(int chclass)
{
  return chclass >= CLASS_REAVER && chclass < NUM_CLASSES;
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
 * Only skills are practiced. A spell is learned once, so none of these apply.
 *
 * The fourth line sets whether the class learns 'spells' as well as skills, for
 * the messages given to the character when trying to practice. */

#define SPELL	0
#define SKILL	1

/* #define LEARNED_LEVEL	0  % known which is considered "learned" */
/* #define MAX_PER_PRAC		1  max percent gain in skill per practice */
/* #define MIN_PER_PRAC		2  min percent gain in skill per practice */
/* #define PRAC_TYPE		3  should it say 'spell' or 'skill'?	*/

int prac_params[4][NUM_CLASSES] = {
  /* MAG	CLE	THE	WAR	SPB	RUN	PAL	THR	REA	GRA	NIG	INQ	WLK	DAW	MNK	PSI */
  { 75,		75,	85,	80,	80,	80,	80,	75,	80,	80,	85,	85,	75,	75,	85,	75	},	/* learned level */
  { 15,		15,	15,	15,	15,	15,	15,	15,	15,	15,	15,	15,	15,	15,	15,	15	},	/* max per practice */
  { 15,		15,	15,	15,	15,	15,	15,	15,	15,	15,	15,	15,	15,	15,	15,	15	},	/* min per practice */
  { SPELL,	SPELL,	SKILL,	SKILL,	SPELL,	SPELL,	SPELL,	SPELL,	SPELL,	SPELL,	SKILL,	SPELL,	SPELL,	SPELL,	SKILL,	SPELL	},	/* prac name */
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
 { CLASS_SPELLBLADE,    3070,    NORTH   },
 { CLASS_RUNEGUARD,     3070,    EAST   },
 { CLASS_PALADIN,       3070,    WEST   },
 { CLASS_THEURGE,       3070,    UP   },
 { CLASS_REAVER,        3075,    WEST   },
 { CLASS_GRAVEWARDEN,   3075,    EAST   },
 { CLASS_NIGHTBLADE,    3075,    NORTH   },
 { CLASS_INQUISITOR,    3075,    SOUTH   },
 { CLASS_WARLOCK,       3080,    WEST   },
 { CLASS_DAWNCALLER,    3080,    EAST   },
 { CLASS_MONK,          3080,    NORTH  },
 { CLASS_PSION,         3080,    SOUTH  },

/* Brass Dragon */
  { -999 /* all */ ,	5065,	WEST	},

/* this must go last -- add new guards above! */
  { -1, NOWHERE, -1}
};

/* Base saving throw bonus: what class and level add to the d20 for a save.
 *
 * Each class is good at the saves it has in 3.5 and poor at the others. A good
 * save starts at 2 and gains a point every two levels, as in 3.5. A poor one
 * gains two points every five levels, a little faster than the one in three of
 * 3.5: spells get a point harder to resist every two levels, so any slower and
 * a poor save would be out of reach by level 50. */
int base_save_bonus(int class_num, int type, int level)
{
  bool good;

  if (level < 1)
    return 0;

  switch (class_num) {
  case CLASS_WARRIOR:
  case CLASS_RUNEGUARD:
  case CLASS_PALADIN:
  case CLASS_REAVER:
  case CLASS_GRAVEWARDEN:
    good = (type == SAVING_FORT);
    break;
  case CLASS_THIEF:
  case CLASS_SPELLBLADE:
  case CLASS_NIGHTBLADE:
  case CLASS_INQUISITOR:
  case CLASS_MONK:
    good = (type == SAVING_REFLEX);
    break;
  case CLASS_CLERIC:
    good = (type == SAVING_FORT || type == SAVING_WILL);
    break;
  case CLASS_MAGIC_USER:
  case CLASS_THEURGE:
  case CLASS_WARLOCK:
  case CLASS_DAWNCALLER:
  case CLASS_PSION:
    good = (type == SAVING_WILL);
    break;
  default:
    log("SYSERR: Unknown class %d in base_save_bonus.", class_num);
    return 0;
  }

  return good ? 2 + level / 2 : level * 2 / 5;
}

/* Base attack bonus: what class and level add to the d20 attack roll.
 *
 * Monster armor class climbs by about 3 points every 5 levels (see
 * medit_autoroll_stats), so these climb at close to the same pace. That keeps
 * the gap between the classes inside the range of a d20 at any level, and the
 * same formulas carry on past the current top level. Two levels in three
 * give warriors and the remort classes that fight hand to hand a point, against
 * three in five for clerics, thieves and the three warrior hybrids, and one in two
 * for magic users, theurges, warlocks, dawncallers and psions. */
int base_attack_bonus(int class_num, int level)
{
  if (level < 1)
    return 0;

  switch (class_num) {
  case CLASS_WARRIOR:
  case CLASS_REAVER:
  case CLASS_GRAVEWARDEN:
  case CLASS_NIGHTBLADE:
  case CLASS_INQUISITOR:
  case CLASS_MONK:
    return 1 + level * 2 / 3;
  case CLASS_CLERIC:
  case CLASS_THIEF:
  case CLASS_SPELLBLADE:
  case CLASS_RUNEGUARD:
  case CLASS_PALADIN:
    return level * 3 / 5;
  case CLASS_MAGIC_USER:
  case CLASS_THEURGE:
  case CLASS_WARLOCK:
  case CLASS_DAWNCALLER:
  case CLASS_PSION:
    return level / 2;
  default:
    log("SYSERR: Unknown class %d in base_attack_bonus.", class_num);
    return 0;
  }
}

/* Roll the 6 stats for a character... each stat is made of the sum of the best
 * 3 out of 4 rolls of a 6-sided die.  Each class then decides which priority
 * will be given for the best to worst stats. */
void roll_real_abils(struct char_data *ch)
{
  int i, j, k, temp;
  ubyte table[6];
  ubyte rolls[4];

  for (i = 0; i < 6; i++)
    table[i] = 0;

  for (i = 0; i < 6; i++) {

    for (j = 0; j < 4; j++)
      rolls[j] = rand_number(1, 6);

    temp = rolls[0] + rolls[1] + rolls[2] + rolls[3] -
      MIN(rolls[0], MIN(rolls[1], MIN(rolls[2], rolls[3])));

    for (k = 0; k < 6; k++)
      if (table[k] < temp) {
	temp ^= table[k];
	table[k] ^= temp;
	temp ^= table[k];
      }
  }

  switch (GET_CLASS(ch)) {
  case CLASS_MAGIC_USER:
    ch->real_abils.intel = table[0];
    ch->real_abils.wis = table[1];
    ch->real_abils.dex = table[2];
    ch->real_abils.str = table[3];
    ch->real_abils.con = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_CLERIC:
    ch->real_abils.wis = table[0];
    ch->real_abils.intel = table[1];
    ch->real_abils.str = table[2];
    ch->real_abils.dex = table[3];
    ch->real_abils.con = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_THIEF:
    ch->real_abils.dex = table[0];
    ch->real_abils.str = table[1];
    ch->real_abils.con = table[2];
    ch->real_abils.intel = table[3];
    ch->real_abils.wis = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_WARRIOR:
    ch->real_abils.str = table[0];
    ch->real_abils.dex = table[1];
    ch->real_abils.con = table[2];
    ch->real_abils.wis = table[3];
    ch->real_abils.intel = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_SPELLBLADE:
    ch->real_abils.str = table[0];
    ch->real_abils.intel = table[1];
    ch->real_abils.dex = table[2];
    ch->real_abils.con = table[3];
    ch->real_abils.wis = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_RUNEGUARD:
    ch->real_abils.con = table[0];
    ch->real_abils.intel = table[1];
    ch->real_abils.str = table[2];
    ch->real_abils.dex = table[3];
    ch->real_abils.wis = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_PALADIN:
    ch->real_abils.str = table[0];
    ch->real_abils.wis = table[1];
    ch->real_abils.con = table[2];
    ch->real_abils.dex = table[3];
    ch->real_abils.intel = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_THEURGE:
    ch->real_abils.intel = table[0];
    ch->real_abils.wis = table[1];
    ch->real_abils.con = table[2];
    ch->real_abils.dex = table[3];
    ch->real_abils.str = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_REAVER:
    ch->real_abils.str = table[0];
    ch->real_abils.con = table[1];
    ch->real_abils.intel = table[2];
    ch->real_abils.dex = table[3];
    ch->real_abils.wis = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_GRAVEWARDEN:
    ch->real_abils.str = table[0];
    ch->real_abils.con = table[1];
    ch->real_abils.wis = table[2];
    ch->real_abils.dex = table[3];
    ch->real_abils.intel = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_NIGHTBLADE:
    ch->real_abils.dex = table[0];
    ch->real_abils.str = table[1];
    ch->real_abils.con = table[2];
    ch->real_abils.intel = table[3];
    ch->real_abils.wis = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_INQUISITOR:
    ch->real_abils.dex = table[0];
    ch->real_abils.str = table[1];
    ch->real_abils.con = table[2];
    ch->real_abils.wis = table[3];
    ch->real_abils.intel = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_WARLOCK:
    ch->real_abils.intel = table[0];
    ch->real_abils.con = table[1];
    ch->real_abils.dex = table[2];
    ch->real_abils.wis = table[3];
    ch->real_abils.str = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_DAWNCALLER:
    ch->real_abils.wis = table[0];
    ch->real_abils.intel = table[1];
    ch->real_abils.con = table[2];
    ch->real_abils.dex = table[3];
    ch->real_abils.str = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_MONK:
    ch->real_abils.dex = table[0];
    ch->real_abils.wis = table[1];
    ch->real_abils.con = table[2];
    ch->real_abils.str = table[3];
    ch->real_abils.intel = table[4];
    ch->real_abils.cha = table[5];
    break;
  case CLASS_PSION:
    ch->real_abils.intel = table[0];
    ch->real_abils.wis = table[1];
    ch->real_abils.con = table[2];
    ch->real_abils.dex = table[3];
    ch->real_abils.str = table[4];
    ch->real_abils.cha = table[5];
    break;
  }
  /* New scores hold no points from levels, so those can be spent again. */
  if (!IS_NPC(ch))
    GET_STAT_POINTS_USED(ch) = 0;

  /* Works out aff_abils, race included. */
  affect_total(ch);
}

/* Some initializations for characters, including initial skills */
void do_start(struct char_data *ch)
{
  roll_real_abils(ch);
  begin_first_level(ch);
}

/* The same for someone who has their ability scores already. */
void begin_first_level(struct char_data *ch)
{
  GET_LEVEL(ch) = 1;
  GET_EXP(ch) = 1;

  set_title(ch, NULL);

  GET_MAX_HIT(ch)  = 10;
  GET_MAX_MANA(ch) = 100;
  GET_MAX_MOVE(ch) = 82;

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
  }

  advance_level(ch);

  GET_HIT(ch) = GET_MAX_HIT(ch);
  GET_MANA(ch) = GET_MAX_MANA(ch);
  GET_MOVE(ch) = GET_MAX_MOVE(ch);

  GET_COND(ch, THIRST) = 24;
  GET_COND(ch, HUNGER) = 24;
  GET_COND(ch, DRUNK) = 0;

  if (CONFIG_SITEOK_ALL)
    SET_BIT_AR(PLR_FLAGS(ch), PLR_SITEOK);
}

/* Practice sessions gained on reaching a new level. Thieves, warriors, the warrior
 * hybrids and most remort classes have the long skill lists, and gain three however
 * wise they are. Casters, the warlock, the dawncaller and the psion among them,
 * gain what their wisdom gives, but never fewer than two.
 * Exposed so that anything reporting the number to a player reports what levelling
 * will actually give them. */
int practices_per_level(struct char_data *ch)
{
  if (IS_MAGE(ch) || IS_CLERIC(ch))
    return MAX(2, wis_app[base_score(ch, APPLY_WIS)].bonus);

  return 3;
}

/* The points ch has earned from levels and not yet put into a score. */
int stat_points_left(struct char_data *ch)
{
  if (IS_NPC(ch))
    return 0;

  return MAX(0, MIN(GET_LEVEL(ch), LVL_IMMORT - 1) / LEVELS_PER_STAT_POINT - GET_STAT_POINTS_USED(ch));
}

/* This function controls the change to maxmove, maxmana, and maxhp for each
 * class every time they gain a level. What lasts comes from scores without gear
 * and spells, or wearing something just to gain a level would pay off for good. */
void advance_level(struct char_data *ch)
{
  int add_hp, add_mana = 0, add_move = 0, mana_score, i;

  add_hp = con_app[base_score(ch, APPLY_CON)].hitp + race_level_hit_points(ch);

  /* The score that a caster's magic comes from adds mana at the rate that
   * Constitution adds hit points. */
  mana_score = base_score(ch, IS_CLERIC(ch) || IS_PALADIN(ch) || IS_GRAVEWARDEN(ch) ||
    IS_INQUISITOR(ch) || IS_DAWNCALLER(ch) || IS_MONK(ch) ? APPLY_WIS : APPLY_INT);
  if (IS_THEURGE(ch))
    mana_score = (mana_score + base_score(ch, APPLY_WIS)) / 2;

  switch (GET_CLASS(ch)) {

  case CLASS_MAGIC_USER:
    add_hp += rand_number(3, 8);
    add_mana = rand_number(GET_LEVEL(ch), (int)(1.5 * GET_LEVEL(ch)));
    add_mana = MAX(0, MIN(add_mana, 10) + con_app[mana_score].hitp);
    add_move = rand_number(0, 2);
    break;

  case CLASS_CLERIC:
    add_hp += rand_number(5, 10);
    add_mana = rand_number(GET_LEVEL(ch), (int)(1.5 * GET_LEVEL(ch)));
    add_mana = MAX(0, MIN(add_mana, 10) + con_app[mana_score].hitp);
    add_move = rand_number(0, 2);
    break;

  case CLASS_THIEF:
    add_hp += rand_number(7, 13);
    add_mana = 0;
    add_move = rand_number(1, 3);
    break;

  case CLASS_WARRIOR:
    add_hp += rand_number(10, 15);
    add_mana = 0;
    add_move = rand_number(1, 3);
    break;

  case CLASS_SPELLBLADE:
    add_hp += rand_number(7, 12);
    add_mana = rand_number(GET_LEVEL(ch), (int)(1.5 * GET_LEVEL(ch)));
    add_mana = MAX(0, MIN(add_mana, 10) + con_app[mana_score].hitp) / 2;
    add_move = rand_number(1, 2);
    break;

  case CLASS_RUNEGUARD:
    add_hp += rand_number(9, 14);
    add_mana = rand_number(GET_LEVEL(ch), (int)(1.5 * GET_LEVEL(ch)));
    add_mana = MAX(0, MIN(add_mana, 10) + con_app[mana_score].hitp) / 2;
    add_move = rand_number(1, 2);
    break;

  case CLASS_PALADIN:
    add_hp += rand_number(8, 11);
    add_mana = rand_number(GET_LEVEL(ch), (int)(1.5 * GET_LEVEL(ch)));
    add_mana = MAX(0, MIN(add_mana, 10) + con_app[mana_score].hitp) / 2;
    add_move = rand_number(1, 2);
    break;

  case CLASS_THEURGE:
  case CLASS_WARLOCK:
  case CLASS_DAWNCALLER:
    add_hp += rand_number(4, 9);
    add_mana = rand_number(GET_LEVEL(ch), (int)(1.5 * GET_LEVEL(ch)));
    add_mana = MAX(0, MIN(add_mana, 10) + con_app[mana_score].hitp);
    add_move = rand_number(0, 2);
    break;

  case CLASS_REAVER:
  case CLASS_GRAVEWARDEN:
    add_hp += rand_number(10, 15);
    add_mana = rand_number(GET_LEVEL(ch), (int)(1.5 * GET_LEVEL(ch)));
    add_mana = MAX(0, MIN(add_mana, 10) + con_app[mana_score].hitp) / 2;
    add_move = rand_number(1, 3);
    break;

  case CLASS_NIGHTBLADE:
  case CLASS_INQUISITOR:
    add_hp += rand_number(7, 12);
    add_mana = rand_number(GET_LEVEL(ch), (int)(1.5 * GET_LEVEL(ch)));
    add_mana = MAX(0, MIN(add_mana, 10) + con_app[mana_score].hitp) / 2;
    add_move = rand_number(1, 3);
    break;

  case CLASS_MONK:
    add_hp += rand_number(8, 12);
    add_mana = rand_number(GET_LEVEL(ch), (int)(1.5 * GET_LEVEL(ch)));
    add_mana = MAX(0, MIN(add_mana, 10) + con_app[mana_score].hitp) / 2;
    add_move = rand_number(1, 3);
    break;

  case CLASS_PSION:
    add_hp += rand_number(5, 10);
    add_mana = rand_number(GET_LEVEL(ch), (int)(1.5 * GET_LEVEL(ch)));
    add_mana = MAX(0, MIN(add_mana, 10) + con_app[mana_score].hitp);
    add_move = rand_number(0, 2);
    break;
  }

  ch->points.max_hit += MAX(1, add_hp);
  ch->points.max_move += MAX(1, add_move);

  if (GET_LEVEL(ch) > 1)
    ch->points.max_mana += race_level_mana(ch, add_mana);

  GET_PRACTICES(ch) += practices_per_level(ch) + race_level_practices(ch, GET_LEVEL(ch));

  if (GET_LEVEL(ch) >= LVL_IMMORT) {
    for (i = 0; i < 3; i++)
      GET_COND(ch, i) = (char) -1;
    SET_BIT_AR(PRF_FLAGS(ch), PRF_HOLYLIGHT);
  }

  announce_race_spells(ch, GET_LEVEL(ch));
  announce_class_powers(ch, GET_LEVEL(ch));
  recall_abilities(ch, GET_LEVEL(ch));

  if (GET_LEVEL(ch) < LVL_IMMORT && GET_LEVEL(ch) % LEVELS_PER_STAT_POINT == 0)
    send_to_char(ch, "You have gained a stat point!  Type 'improve' to use it.\r\n");

  snoop_check(ch);
  save_char(ch);
}

/* This simply calculates the backstab multiplier based on a character's level.
 * This used to be an array, but was changed to be a function so that it would
 * be easier to add more levels to your MUD.  This doesn't really create a big
 * performance hit because it's not used very often. */
int backstab_mult(int level)
{
  if (level <= 7)
    return 2;	  /* level 1 - 7 */
  else if (level <= 13)
    return 3;	  /* level 8 - 13 */
  else if (level <= 20)
    return 4;	  /* level 14 - 20 */
  else if (level <= 28)
    return 5;	  /* level 21 - 28 */
  else if (level < LVL_IMMORT)
    return 6;	  /* all remaining mortal levels */
  else
    return 20;	  /* immortals */
}

/* A hybrid class can use what a class it comes from can, so that no item needs a
 * flag for it, unless the flag of the hybrid itself says otherwise. A spellblade
 * swings a warrior's weapons in a thief's armor. The remort classes use what a
 * warrior can, or a thief in the case of the hunters and the monk, and a magic user in
 * that of the casters and the psion, but fight without a shield. A monk fights without
 * a weapon as well. */
static bool barred_from_hybrid(struct char_data *ch, struct obj_data *obj)
{
  static const int own_flags[NUM_CLASSES] = { 0, 0, 0, 0,
    ITEM_ANTI_SPELLBLADE, ITEM_ANTI_RUNEGUARD, ITEM_ANTI_PALADIN, ITEM_ANTI_THEURGE,
    ITEM_ANTI_REAVER, ITEM_ANTI_GRAVEWARDEN, ITEM_ANTI_NIGHTBLADE, ITEM_ANTI_INQUISITOR,
    ITEM_ANTI_WARLOCK, ITEM_ANTI_DAWNCALLER, ITEM_ANTI_MONK, ITEM_ANTI_PSION };

  if (OBJ_FLAGGED(obj, own_flags[GET_CLASS(ch)]))
    return TRUE;
  if (is_remort_class(GET_CLASS(ch)) && CAN_WEAR(obj, ITEM_WEAR_SHIELD))
    return TRUE;
  if (IS_MONK(ch) && (GET_OBJ_TYPE(obj) == ITEM_WEAPON || CAN_WEAR(obj, ITEM_WEAR_WIELD)))
    return TRUE;

  /* Something that none of the first four classes can use was made for hybrids. */
  if (OBJ_FLAGGED(obj, ITEM_ANTI_MAGIC_USER) && OBJ_FLAGGED(obj, ITEM_ANTI_CLERIC) &&
      OBJ_FLAGGED(obj, ITEM_ANTI_THIEF) && OBJ_FLAGGED(obj, ITEM_ANTI_WARRIOR))
    return FALSE;

  /* A bool has no room for a flag itself, so this asks whether it is not 0. */
  switch (GET_CLASS(ch)) {
  case CLASS_SPELLBLADE:
    return OBJ_FLAGGED(obj, GET_OBJ_TYPE(obj) == ITEM_WEAPON ? ITEM_ANTI_WARRIOR : ITEM_ANTI_THIEF) != 0;
  case CLASS_THEURGE:
  case CLASS_WARLOCK:
  case CLASS_DAWNCALLER:
  case CLASS_PSION:
    return OBJ_FLAGGED(obj, ITEM_ANTI_MAGIC_USER) != 0;
  case CLASS_NIGHTBLADE:
  case CLASS_INQUISITOR:
  case CLASS_MONK:
    return OBJ_FLAGGED(obj, ITEM_ANTI_THIEF) != 0;
  default:
    return OBJ_FLAGGED(obj, ITEM_ANTI_WARRIOR) != 0;
  }
}

/* invalid_class is used by handler.c to determine if a piece of equipment is
 * usable by a particular class, based on the ITEM_ANTI_{class} bitvectors. */
int invalid_class(struct char_data *ch, struct obj_data *obj)
{
  if (!IS_NPC(ch) && GET_CLASS(ch) >= CLASS_SPELLBLADE && GET_CLASS(ch) < NUM_CLASSES)
    return barred_from_hybrid(ch, obj) ? TRUE : FALSE;

  if (OBJ_FLAGGED(obj, ITEM_ANTI_MAGIC_USER) && IS_MAGIC_USER(ch))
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
 * skill. */
void init_spell_levels(void)
{
  /* MAGES */
  spell_level(SPELL_MAGIC_MISSILE, CLASS_MAGIC_USER, 1);
  spell_level(SPELL_DETECT_INVIS, CLASS_MAGIC_USER, 2);
  spell_level(SPELL_DETECT_MAGIC, CLASS_MAGIC_USER, 2);
  spell_level(SKILL_MEDITATION, CLASS_MAGIC_USER, 3);
  spell_level(SKILL_ARCANE_LORE, CLASS_MAGIC_USER, 6);
  spell_level(SPELL_CHILL_TOUCH, CLASS_MAGIC_USER, 3);
  spell_level(SPELL_INFRAVISION, CLASS_MAGIC_USER, 3);
  spell_level(SPELL_INVISIBLE, CLASS_MAGIC_USER, 4);
  spell_level(SPELL_ARMOR, CLASS_MAGIC_USER, 4);
  spell_level(SPELL_BURNING_HANDS, CLASS_MAGIC_USER, 5);
  spell_level(SPELL_LOCATE_OBJECT, CLASS_MAGIC_USER, 6);
  spell_level(SPELL_STRENGTH, CLASS_MAGIC_USER, 6);
  spell_level(SPELL_SHOCKING_GRASP, CLASS_MAGIC_USER, 7);
  spell_level(SKILL_BANDAGE, CLASS_MAGIC_USER, 8);
  spell_level(SKILL_EVADE, CLASS_MAGIC_USER, 12);
  spell_level(SKILL_SCRIBE_SCROLL, CLASS_MAGIC_USER, 15);
  spell_level(SPELL_SLEEP, CLASS_MAGIC_USER, 8);
  spell_level(SPELL_SCORCHING_RAY, CLASS_MAGIC_USER, 8);
  spell_level(SPELL_LIGHTNING_BOLT, CLASS_MAGIC_USER, 9);
  spell_level(SPELL_BLINDNESS, CLASS_MAGIC_USER, 9);
  spell_level(SPELL_DETECT_POISON, CLASS_MAGIC_USER, 10);
  spell_level(SPELL_COLOR_SPRAY, CLASS_MAGIC_USER, 11);
  spell_level(SPELL_ENERGY_DRAIN, CLASS_MAGIC_USER, 13);
  spell_level(SPELL_CURSE, CLASS_MAGIC_USER, 14);
  spell_level(SPELL_POISON, CLASS_MAGIC_USER, 14);
  spell_level(SPELL_FIREBALL, CLASS_MAGIC_USER, 15);
  spell_level(SPELL_CHARM, CLASS_MAGIC_USER, 16);
  spell_level(SPELL_ICE_STORM, CLASS_MAGIC_USER, 19);
  spell_level(SPELL_IDENTIFY, CLASS_MAGIC_USER, 20);
  spell_level(SPELL_TELEPORT, CLASS_MAGIC_USER, 21);
  spell_level(SPELL_FLY, CLASS_MAGIC_USER, 22);
  spell_level(SPELL_CHAIN_LIGHTNING, CLASS_MAGIC_USER, 24);
  spell_level(SPELL_ENCHANT_WEAPON, CLASS_MAGIC_USER, 26);
  spell_level(SPELL_CLONE, CLASS_MAGIC_USER, 30);
  spell_level(SPELL_LESSER_MANA_SHIELD, CLASS_MAGIC_USER, 5);
  spell_level(SPELL_MANA_SHIELD, CLASS_MAGIC_USER, 20);
  spell_level(SPELL_GREATER_MANA_SHIELD, CLASS_MAGIC_USER, 35);
  spell_level(SPELL_FIRE_SHIELD, CLASS_MAGIC_USER, 23);
  spell_level(SPELL_ICE_SHIELD, CLASS_MAGIC_USER, 27);
  spell_level(SPELL_STORM_SHIELD, CLASS_MAGIC_USER, 32);
  spell_level(SPELL_MIRROR_IMAGE, CLASS_MAGIC_USER, 18);
  spell_level(SPELL_SLOW, CLASS_MAGIC_USER, 26);
  spell_level(SKILL_ARCANE_FOCUS, CLASS_MAGIC_USER, 31);
  spell_level(SPELL_HASTE, CLASS_MAGIC_USER, 34);
  spell_level(SPELL_MAGIC_ARMOR, CLASS_MAGIC_USER, 17);
  spell_level(SPELL_ARCANE_ARMOR, CLASS_MAGIC_USER, 33);
  spell_level(SPELL_DISINTEGRATE, CLASS_MAGIC_USER, 42);

  /* CLERICS */
  spell_level(SPELL_CURE_LIGHT, CLASS_CLERIC, 1);
  spell_level(SPELL_ARMOR, CLASS_CLERIC, 1);
  spell_level(SKILL_BANDAGE, CLASS_CLERIC, 2);
  spell_level(SPELL_CREATE_FOOD, CLASS_CLERIC, 2);
  spell_level(SPELL_CREATE_WATER, CLASS_CLERIC, 2);
  spell_level(SPELL_DETECT_POISON, CLASS_CLERIC, 3);
  spell_level(SKILL_MEDITATION, CLASS_CLERIC, 4);
  spell_level(SKILL_BLUDGEONING, CLASS_CLERIC, 6);
  spell_level(SKILL_SHIELD_BLOCK, CLASS_CLERIC, 8);
  spell_level(SPELL_DETECT_ALIGN, CLASS_CLERIC, 4);
  spell_level(SPELL_CURE_BLIND, CLASS_CLERIC, 4);
  spell_level(SPELL_BLESS, CLASS_CLERIC, 5);
  spell_level(SPELL_DETECT_INVIS, CLASS_CLERIC, 6);
  spell_level(SPELL_BLINDNESS, CLASS_CLERIC, 6);
  spell_level(SPELL_INFRAVISION, CLASS_CLERIC, 7);
  spell_level(SPELL_PROT_FROM_EVIL, CLASS_CLERIC, 8);
  spell_level(SPELL_POISON, CLASS_CLERIC, 8);
  spell_level(SPELL_GROUP_ARMOR, CLASS_CLERIC, 9);
  spell_level(SPELL_CURE_CRITIC, CLASS_CLERIC, 9);
  spell_level(SPELL_SUMMON, CLASS_CLERIC, 10);
  spell_level(SPELL_REMOVE_POISON, CLASS_CLERIC, 10);
  spell_level(SPELL_IDENTIFY, CLASS_CLERIC, 11);
  spell_level(SPELL_WORD_OF_RECALL, CLASS_CLERIC, 12);
  spell_level(SPELL_DARKNESS, CLASS_CLERIC, 12);
  spell_level(SPELL_EARTHQUAKE, CLASS_CLERIC, 8);
  spell_level(SPELL_WATERWALK, CLASS_CLERIC, 13);
  spell_level(SPELL_SMITE, CLASS_CLERIC, 14);
  spell_level(SPELL_SANCTUARY, CLASS_CLERIC, 15);
  spell_level(SPELL_SPIRIT_GUARDIANS, CLASS_CLERIC, 24);
  spell_level(SPELL_LESSER_REGENERATION, CLASS_CLERIC, 18);
  spell_level(SPELL_PROT_FROM_ELEMENTS, CLASS_CLERIC, 25);
  spell_level(SPELL_GREATER_SANCTUARY, CLASS_CLERIC, 35);
  spell_level(SPELL_GREATER_REGENERATION, CLASS_CLERIC, 38);
  spell_level(SKILL_TURN_UNDEAD, CLASS_CLERIC, 28);
  spell_level(SPELL_POWER_WORD_PAIN, CLASS_CLERIC, 31);
  spell_level(SPELL_POWER_WORD_STUN, CLASS_CLERIC, 41);
  spell_level(SPELL_HOLY_WORD, CLASS_CLERIC, 44);
  spell_level(SPELL_POWER_WORD_KILL, CLASS_CLERIC, 47);
  spell_level(SPELL_CALL_LIGHTNING, CLASS_CLERIC, 15);
  spell_level(SPELL_HEAL, CLASS_CLERIC, 16);
  spell_level(SKILL_SECOND_ATTACK, CLASS_CLERIC, 16);
  /* Control weather is left out until it has an effect. */
  spell_level(SPELL_SENSE_LIFE, CLASS_CLERIC, 18);
  spell_level(SPELL_HARM, CLASS_CLERIC, 19);
  spell_level(SPELL_GROUP_RECALL, CLASS_CLERIC, 20);
  spell_level(SPELL_FLAME_STRIKE, CLASS_CLERIC, 21);
  spell_level(SPELL_GROUP_HEAL, CLASS_CLERIC, 22);
  spell_level(SPELL_REMOVE_CURSE, CLASS_CLERIC, 26);

  /* THIEVES */
  spell_level(SKILL_SNEAK, CLASS_THIEF, 1);
  spell_level(SKILL_PICK_LOCK, CLASS_THIEF, 2);
  spell_level(SKILL_BACKSTAB, CLASS_THIEF, 3);
  spell_level(SKILL_STEAL, CLASS_THIEF, 4);
  spell_level(SKILL_HIDE, CLASS_THIEF, 5);
  spell_level(SKILL_TRACK, CLASS_THIEF, 6);
  spell_level(SKILL_SCOUT, CLASS_THIEF, 7);
  spell_level(SKILL_SHARPEN_BLADE, CLASS_THIEF, 8);
  spell_level(SKILL_DODGE, CLASS_THIEF, 8);
  spell_level(SKILL_BANDAGE, CLASS_THIEF, 9);
  spell_level(SKILL_CIRCLE, CLASS_THIEF, 7);
  spell_level(SKILL_TREAT_POISON, CLASS_THIEF, 11);
  spell_level(SKILL_POISON_BLADE, CLASS_THIEF, 16);
  spell_level(SKILL_SECOND_ATTACK, CLASS_THIEF, 9);
  spell_level(SKILL_PIERCING, CLASS_THIEF, 13);
  spell_level(SKILL_EVADE, CLASS_THIEF, 14);
  spell_level(SKILL_SECOND_BACKSTAB, CLASS_THIEF, 18);
  spell_level(SKILL_THIRD_ATTACK, CLASS_THIEF, 19);
  spell_level(SKILL_FEINT, CLASS_THIEF, 20);
  spell_level(SKILL_COUNTER_ATTACK, CLASS_THIEF, 32);
  spell_level(SKILL_DIRTY_TRICK, CLASS_THIEF, 20);
  spell_level(SKILL_CRIPPLING_STRIKE, CLASS_THIEF, 28);
  spell_level(SKILL_VANISH, CLASS_THIEF, 35);
  spell_level(SKILL_TWO_WEAPON, CLASS_THIEF, 38);

  /* WARRIORS */
  spell_level(SKILL_KICK, CLASS_WARRIOR, 1);
  spell_level(SKILL_RESCUE, CLASS_WARRIOR, 3);
  spell_level(SKILL_SLASHING, CLASS_WARRIOR, 4);
  spell_level(SKILL_SHARPEN_BLADE, CLASS_WARRIOR, 5);
  spell_level(SKILL_PIERCING, CLASS_WARRIOR, 4);
  spell_level(SKILL_BLUDGEONING, CLASS_WARRIOR, 4);
  spell_level(SKILL_SECOND_ATTACK, CLASS_WARRIOR, 6);
  spell_level(SKILL_BANDAGE, CLASS_WARRIOR, 7);
  spell_level(SKILL_TRACK, CLASS_WARRIOR, 9);
  spell_level(SKILL_PARRY, CLASS_WARRIOR, 10);
  spell_level(SKILL_BASH, CLASS_WARRIOR, 12);
  spell_level(SKILL_THIRD_ATTACK, CLASS_WARRIOR, 14);
  spell_level(SKILL_WHIRLWIND, CLASS_WARRIOR, 16);
  spell_level(SKILL_TREAT_POISON, CLASS_WARRIOR, 13);
  spell_level(SKILL_DISARM, CLASS_WARRIOR, 20);
  spell_level(SKILL_FOURTH_ATTACK, CLASS_WARRIOR, 24);
  spell_level(SKILL_ENHANCED_DAMAGE, CLASS_WARRIOR, 15);
  spell_level(SKILL_TAUNT, CLASS_WARRIOR, 18);
  spell_level(SKILL_FEINT, CLASS_WARRIOR, 22);
  spell_level(SKILL_CLEAVE, CLASS_WARRIOR, 26);
  spell_level(SKILL_COUNTER_ATTACK, CLASS_WARRIOR, 28);
  spell_level(SKILL_SECOND_WIND, CLASS_WARRIOR, 31);
  spell_level(SKILL_EXECUTE, CLASS_WARRIOR, 40);

  /* SPELLBLADES */
  spell_level(SPELL_IMBUE_FIRE, CLASS_SPELLBLADE, 1);
  spell_level(SKILL_KICK, CLASS_SPELLBLADE, 1);
  spell_level(SPELL_DETECT_MAGIC, CLASS_SPELLBLADE, 3);
  spell_level(SKILL_SLASHING, CLASS_SPELLBLADE, 5);
  spell_level(SKILL_PIERCING, CLASS_SPELLBLADE, 5);
  spell_level(SPELL_BURNING_HANDS, CLASS_SPELLBLADE, 7);
  spell_level(SPELL_ARMOR, CLASS_SPELLBLADE, 8);
  spell_level(SKILL_SECOND_ATTACK, CLASS_SPELLBLADE, 9);
  spell_level(SKILL_BANDAGE, CLASS_SPELLBLADE, 10);
  spell_level(SKILL_MEDITATION, CLASS_SPELLBLADE, 10);
  spell_level(SPELL_SHOCKING_GRASP, CLASS_SPELLBLADE, 12);
  spell_level(SPELL_IMBUE_ICE, CLASS_SPELLBLADE, 14);
  spell_level(SKILL_PARRY, CLASS_SPELLBLADE, 16);
  spell_level(SPELL_LIGHTNING_BOLT, CLASS_SPELLBLADE, 18);
  spell_level(SPELL_IMBUE_LIGHTNING, CLASS_SPELLBLADE, 20);
  spell_level(SKILL_THIRD_ATTACK, CLASS_SPELLBLADE, 22);
  spell_level(SPELL_MAGIC_ARMOR, CLASS_SPELLBLADE, 24);
  spell_level(SKILL_DISCHARGE, CLASS_SPELLBLADE, 27);
  spell_level(SPELL_MIRROR_IMAGE, CLASS_SPELLBLADE, 30);
  spell_level(SPELL_ENCHANT_WEAPON, CLASS_SPELLBLADE, 34);
  spell_level(SKILL_ARCANE_FOCUS, CLASS_SPELLBLADE, 36);
  spell_level(SKILL_COUNTER_ATTACK, CLASS_SPELLBLADE, 39);
  spell_level(SPELL_HASTE, CLASS_SPELLBLADE, 42);

  /* RUNEGUARDS */
  spell_level(SPELL_RUNE_WARDING, CLASS_RUNEGUARD, 1);
  spell_level(SPELL_DETECT_MAGIC, CLASS_RUNEGUARD, 3);
  spell_level(SKILL_RESCUE, CLASS_RUNEGUARD, 4);
  spell_level(SKILL_BLUDGEONING, CLASS_RUNEGUARD, 6);
  spell_level(SKILL_SLASHING, CLASS_RUNEGUARD, 6);
  spell_level(SKILL_SHIELD_BLOCK, CLASS_RUNEGUARD, 8);
  spell_level(SKILL_BANDAGE, CLASS_RUNEGUARD, 8);
  spell_level(SPELL_RUNE_SPITE, CLASS_RUNEGUARD, 10);
  spell_level(SPELL_ARMOR, CLASS_RUNEGUARD, 11);
  spell_level(SKILL_MEDITATION, CLASS_RUNEGUARD, 11);
  spell_level(SKILL_SECOND_ATTACK, CLASS_RUNEGUARD, 13);
  spell_level(SKILL_BASH, CLASS_RUNEGUARD, 16);
  spell_level(SKILL_TAUNT, CLASS_RUNEGUARD, 18);
  spell_level(SPELL_RUNE_HAVEN, CLASS_RUNEGUARD, 20);
  spell_level(SPELL_MAGIC_ARMOR, CLASS_RUNEGUARD, 22);
  spell_level(SKILL_PARRY, CLASS_RUNEGUARD, 24);
  spell_level(SPELL_RUNE_SEALING, CLASS_RUNEGUARD, 30);
  spell_level(SKILL_SECOND_WIND, CLASS_RUNEGUARD, 33);
  spell_level(SPELL_ARCANE_ARMOR, CLASS_RUNEGUARD, 36);
  spell_level(SKILL_SHATTER, CLASS_RUNEGUARD, 39);
  spell_level(SKILL_COUNTER_ATTACK, CLASS_RUNEGUARD, 42);

  /* PALADINS */
  spell_level(SPELL_HOLY_STRIKE, CLASS_PALADIN, 1);
  spell_level(SKILL_RESCUE, CLASS_PALADIN, 4);
  spell_level(SKILL_BLUDGEONING, CLASS_PALADIN, 5);
  spell_level(SKILL_SLASHING, CLASS_PALADIN, 5);
  spell_level(SKILL_BANDAGE, CLASS_PALADIN, 7);
  spell_level(SKILL_SHIELD_BLOCK, CLASS_PALADIN, 10);
  spell_level(SKILL_MEDITATION, CLASS_PALADIN, 10);
  spell_level(SKILL_SECOND_ATTACK, CLASS_PALADIN, 11);
  spell_level(SPELL_ARMOR, CLASS_PALADIN, 12);
  spell_level(SPELL_BLESS, CLASS_PALADIN, 13);
  spell_level(SPELL_PROT_FROM_EVIL, CLASS_PALADIN, 15);
  spell_level(SKILL_TAUNT, CLASS_PALADIN, 19);
  spell_level(SKILL_PARRY, CLASS_PALADIN, 20);
  spell_level(SKILL_THIRD_ATTACK, CLASS_PALADIN, 26);
  spell_level(SPELL_SMITE, CLASS_PALADIN, 27);
  spell_level(SKILL_TURN_UNDEAD, CLASS_PALADIN, 37);
  spell_level(SKILL_COUNTER_ATTACK, CLASS_PALADIN, 40);
  spell_level(SPELL_SANCTUARY, CLASS_PALADIN, 43);

  /* THEURGES */
  spell_level(SPELL_MAGIC_MISSILE, CLASS_THEURGE, 1);
  spell_level(SPELL_CURE_LIGHT, CLASS_THEURGE, 1);
  spell_level(SPELL_DETECT_MAGIC, CLASS_THEURGE, 3);
  spell_level(SPELL_ARMOR, CLASS_THEURGE, 5);
  spell_level(SKILL_MEDITATION, CLASS_THEURGE, 5);
  spell_level(SPELL_BLESS, CLASS_THEURGE, 7);
  spell_level(SPELL_BURNING_HANDS, CLASS_THEURGE, 8);
  spell_level(SKILL_BANDAGE, CLASS_THEURGE, 8);
  spell_level(SPELL_CURE_CRITIC, CLASS_THEURGE, 10);
  spell_level(SPELL_LIGHTNING_BOLT, CLASS_THEURGE, 13);
  spell_level(SPELL_REMOVE_POISON, CLASS_THEURGE, 15);
  spell_level(SPELL_WORD_OF_RECALL, CLASS_THEURGE, 15);
  spell_level(SPELL_SMITE, CLASS_THEURGE, 17);
  spell_level(SPELL_FIREBALL, CLASS_THEURGE, 19);
  spell_level(SPELL_MAGIC_ARMOR, CLASS_THEURGE, 20);
  spell_level(SPELL_SANCTUARY, CLASS_THEURGE, 21);
  spell_level(SPELL_MANA_SHIELD, CLASS_THEURGE, 22);
  spell_level(SPELL_HEAL, CLASS_THEURGE, 23);
  spell_level(SPELL_ICE_STORM, CLASS_THEURGE, 27);
  spell_level(SPELL_UNRAVEL, CLASS_THEURGE, 30);
  spell_level(SKILL_ARCANE_FOCUS, CLASS_THEURGE, 32);
  spell_level(SPELL_SPIRIT_GUARDIANS, CLASS_THEURGE, 33);
  spell_level(SPELL_MANABURN, CLASS_THEURGE, 35);
  spell_level(SPELL_ARCANE_ARMOR, CLASS_THEURGE, 38);
  spell_level(SPELL_POWER_WORD_PAIN, CLASS_THEURGE, 39);
  spell_level(SPELL_GREATER_MANA_SHIELD, CLASS_THEURGE, 42);
  spell_level(SPELL_SLOW, CLASS_THEURGE, 43);

  /* REAVER: hybrid.c has the powers that come with a level. */
  spell_level(SKILL_KICK, CLASS_REAVER, 1);
  spell_level(SKILL_SLASHING, CLASS_REAVER, 5);
  spell_level(SKILL_PIERCING, CLASS_REAVER, 5);
  spell_level(SKILL_BLUDGEONING, CLASS_REAVER, 5);
  spell_level(SKILL_SECOND_ATTACK, CLASS_REAVER, 8);
  spell_level(SKILL_PARRY, CLASS_REAVER, 13);
  spell_level(SKILL_ENHANCED_DAMAGE, CLASS_REAVER, 16);
  spell_level(SPELL_CURSE, CLASS_REAVER, 21);
  spell_level(SKILL_THIRD_ATTACK, CLASS_REAVER, 23);
  spell_level(SKILL_DISARM, CLASS_REAVER, 30);
  spell_level(SKILL_COUNTER_ATTACK, CLASS_REAVER, 35);
  spell_level(SKILL_EXECUTE, CLASS_REAVER, 42);

  /* GRAVEWARDEN: the same. */
  spell_level(SKILL_RESCUE, CLASS_GRAVEWARDEN, 4);
  spell_level(SKILL_SLASHING, CLASS_GRAVEWARDEN, 6);
  spell_level(SKILL_BLUDGEONING, CLASS_GRAVEWARDEN, 6);
  spell_level(SKILL_BANDAGE, CLASS_GRAVEWARDEN, 8);
  spell_level(SKILL_SECOND_ATTACK, CLASS_GRAVEWARDEN, 9);
  spell_level(SKILL_MEDITATION, CLASS_GRAVEWARDEN, 10);
  spell_level(SKILL_BASH, CLASS_GRAVEWARDEN, 14);
  spell_level(SPELL_BLESS, CLASS_GRAVEWARDEN, 15);
  spell_level(SKILL_PARRY, CLASS_GRAVEWARDEN, 17);
  spell_level(SPELL_SMITE, CLASS_GRAVEWARDEN, 20);
  spell_level(SKILL_THIRD_ATTACK, CLASS_GRAVEWARDEN, 23);
  spell_level(SKILL_TURN_UNDEAD, CLASS_GRAVEWARDEN, 30);
  spell_level(SKILL_SECOND_WIND, CLASS_GRAVEWARDEN, 35);
  spell_level(SKILL_COUNTER_ATTACK, CLASS_GRAVEWARDEN, 38);

  /* NIGHTBLADE: the same. */
  spell_level(SKILL_SNEAK, CLASS_NIGHTBLADE, 1);
  spell_level(SKILL_HIDE, CLASS_NIGHTBLADE, 2);
  spell_level(SKILL_BACKSTAB, CLASS_NIGHTBLADE, 3);
  spell_level(SKILL_CIRCLE, CLASS_NIGHTBLADE, 7);
  spell_level(SKILL_DODGE, CLASS_NIGHTBLADE, 8);
  spell_level(SKILL_SECOND_ATTACK, CLASS_NIGHTBLADE, 9);
  spell_level(SKILL_PIERCING, CLASS_NIGHTBLADE, 12);
  spell_level(SKILL_EVADE, CLASS_NIGHTBLADE, 16);
  spell_level(SKILL_THIRD_ATTACK, CLASS_NIGHTBLADE, 20);
  spell_level(SKILL_CRIPPLING_STRIKE, CLASS_NIGHTBLADE, 30);
  spell_level(SKILL_VANISH, CLASS_NIGHTBLADE, 35);

  /* INQUISITOR: the same. */
  spell_level(SKILL_SNEAK, CLASS_INQUISITOR, 2);
  spell_level(SKILL_TRACK, CLASS_INQUISITOR, 4);
  spell_level(SKILL_PIERCING, CLASS_INQUISITOR, 6);
  spell_level(SKILL_BLUDGEONING, CLASS_INQUISITOR, 6);
  spell_level(SKILL_SCOUT, CLASS_INQUISITOR, 7);
  spell_level(SKILL_DODGE, CLASS_INQUISITOR, 8);
  spell_level(SKILL_SECOND_ATTACK, CLASS_INQUISITOR, 9);
  spell_level(SKILL_MEDITATION, CLASS_INQUISITOR, 12);
  spell_level(SPELL_BLESS, CLASS_INQUISITOR, 14);
  spell_level(SKILL_EVADE, CLASS_INQUISITOR, 16);
  spell_level(SPELL_SMITE, CLASS_INQUISITOR, 18);
  spell_level(SKILL_THIRD_ATTACK, CLASS_INQUISITOR, 20);
  spell_level(SKILL_COUNTER_ATTACK, CLASS_INQUISITOR, 36);

  /* WARLOCK: the powers in hybrid.c come on top of these. */
  spell_level(SPELL_DARKFIRE, CLASS_WARLOCK, 1);
  spell_level(SKILL_MEDITATION, CLASS_WARLOCK, 3);
  spell_level(SPELL_LESSER_MANA_SHIELD, CLASS_WARLOCK, 5);
  spell_level(SKILL_ARCANE_LORE, CLASS_WARLOCK, 6);
  spell_level(SPELL_BLINDNESS, CLASS_WARLOCK, 9);
  spell_level(SKILL_EVADE, CLASS_WARLOCK, 12);
  spell_level(SPELL_DARKNESS, CLASS_WARLOCK, 13);
  spell_level(SPELL_CURSE, CLASS_WARLOCK, 14);
  spell_level(SPELL_ENERGY_DRAIN, CLASS_WARLOCK, 16);
  spell_level(SPELL_MIRROR_IMAGE, CLASS_WARLOCK, 18);
  spell_level(SPELL_MANA_SHIELD, CLASS_WARLOCK, 20);
  spell_level(SKILL_ARCANE_FOCUS, CLASS_WARLOCK, 31);
  spell_level(SPELL_POWER_WORD_PAIN, CLASS_WARLOCK, 33);
  spell_level(SPELL_GREATER_MANA_SHIELD, CLASS_WARLOCK, 36);

  /* DAWNCALLER: the same. */
  spell_level(SPELL_SUNLANCE, CLASS_DAWNCALLER, 1);
  spell_level(SPELL_FIRST_LIGHT, CLASS_DAWNCALLER, 3);
  spell_level(SKILL_MEDITATION, CLASS_DAWNCALLER, 4);
  spell_level(SPELL_CURE_BLIND, CLASS_DAWNCALLER, 4);
  spell_level(SPELL_ARMOR, CLASS_DAWNCALLER, 5);
  spell_level(SPELL_LESSER_MANA_SHIELD, CLASS_DAWNCALLER, 5);
  spell_level(SPELL_BLESS, CLASS_DAWNCALLER, 7);
  spell_level(SKILL_BANDAGE, CLASS_DAWNCALLER, 8);
  spell_level(SPELL_REMOVE_POISON, CLASS_DAWNCALLER, 10);
  spell_level(SPELL_DETECT_INVIS, CLASS_DAWNCALLER, 12);
  spell_level(SKILL_EVADE, CLASS_DAWNCALLER, 14);
  spell_level(SPELL_WORD_OF_RECALL, CLASS_DAWNCALLER, 15);
  spell_level(SPELL_SANCTUARY, CLASS_DAWNCALLER, 17);
  spell_level(SPELL_MANA_SHIELD, CLASS_DAWNCALLER, 20);
  spell_level(SPELL_HEAL, CLASS_DAWNCALLER, 24);
  spell_level(SPELL_REMOVE_CURSE, CLASS_DAWNCALLER, 26);
  spell_level(SKILL_ARCANE_FOCUS, CLASS_DAWNCALLER, 31);
  spell_level(SPELL_GREATER_MANA_SHIELD, CLASS_DAWNCALLER, 36);
  spell_level(SPELL_HOLY_WORD, CLASS_DAWNCALLER, 44);

  /* MONK: the powers in hybrid.c come on top of these. */
  spell_level(SKILL_MEDITATION, CLASS_MONK, 3);
  spell_level(SKILL_DODGE, CLASS_MONK, 7);
  spell_level(SKILL_SECOND_ATTACK, CLASS_MONK, 9);
  spell_level(SKILL_EVADE, CLASS_MONK, 12);
  spell_level(SKILL_THIRD_ATTACK, CLASS_MONK, 18);
  spell_level(SKILL_COUNTER_ATTACK, CLASS_MONK, 26);
  spell_level(SKILL_FOURTH_ATTACK, CLASS_MONK, 35);

  /* PSION: the same. */
  spell_level(SPELL_MIND_THRUST, CLASS_PSION, 1);
  spell_level(SKILL_MEDITATION, CLASS_PSION, 3);
  spell_level(SPELL_DETECT_INVIS, CLASS_PSION, 4);
  spell_level(SPELL_SLEEP, CLASS_PSION, 8);
  spell_level(SPELL_SENSE_LIFE, CLASS_PSION, 10);
  spell_level(SPELL_FORCE_WALL, CLASS_PSION, 12);
  spell_level(SKILL_EVADE, CLASS_PSION, 14);
  spell_level(SPELL_MIRROR_IMAGE, CLASS_PSION, 18);
  spell_level(SPELL_SLOW, CLASS_PSION, 24);
}

/* This is the exp given to implementors -- it must always be greater than the
 * exp required for immortality, plus at least 20,000 or so. */
#define EXP_MAX  60000000

/* The last level with its own number in the tables below. */
#define LAST_TABLE_LEVEL  8

/* From LAST_TABLE_LEVEL up, going from a level to the next costs every class
 * the level squared times a number that depends on the level. A monster's exp
 * also goes by its level squared, and with the exp for damage each level takes
 * about 25 kills of monsters of that level before level 20, and 16 after it. */
static int next_level_exp(int level)
{
  int rate;

  if (level < 20)
    rate = 1150;
  else if (level < 30)
    rate = 800;
  else
    rate = 1100;

  return rate * level * level;
}

/* Function to return the exp required for each class/level */
int level_exp(int chclass, int level)
{
  int n, exp;

  if (level > LVL_IMPL || level < 0) {
    log("SYSERR: Requesting exp for invalid level %d!", level);
    return 0;
  }

  /* Gods have exp close to EXP_MAX.  This statement should never have to
   * changed, regardless of how many mortal or immortal levels exist. */
   if (level > LVL_IMMORT) {
     return EXP_MAX - ((LVL_IMPL - level) * 1000);
   }

  if (level > LAST_TABLE_LEVEL) {
    exp = level_exp(chclass, LAST_TABLE_LEVEL);
    for (n = LAST_TABLE_LEVEL; n < level; n++)
      exp += next_level_exp(n);
    return exp;
  }

  /* A hybrid pays what one of the classes it comes from does. */
  if (chclass == CLASS_THEURGE || chclass == CLASS_WARLOCK || chclass == CLASS_DAWNCALLER ||
      chclass == CLASS_PSION)
    chclass = CLASS_MAGIC_USER;
  else if (chclass == CLASS_SPELLBLADE || chclass == CLASS_RUNEGUARD || chclass == CLASS_PALADIN ||
      is_remort_class(chclass))
    chclass = CLASS_WARRIOR;

  /* Exp required for normal mortals is below */
  switch (chclass) {

    case CLASS_MAGIC_USER:
    switch (level) {
      case  0: return 0;
      case  1: return 1;
      case  2: return 2500;
      case  3: return 5000;
      case  4: return 10000;
      case  5: return 20000;
      case  6: return 40000;
      case  7: return 60000;
      case  8: return 90000;
    }
    break;

    case CLASS_CLERIC:
    switch (level) {
      case  0: return 0;
      case  1: return 1;
      case  2: return 1500;
      case  3: return 3000;
      case  4: return 6000;
      case  5: return 13000;
      case  6: return 27500;
      case  7: return 55000;
      case  8: return 110000;
    }
    break;

    case CLASS_THIEF:
    switch (level) {
      case  0: return 0;
      case  1: return 1;
      case  2: return 1250;
      case  3: return 2500;
      case  4: return 5000;
      case  5: return 10000;
      case  6: return 20000;
      case  7: return 40000;
      case  8: return 70000;
    }
    break;

    case CLASS_WARRIOR:
    switch (level) {
      case  0: return 0;
      case  1: return 1;
      case  2: return 2000;
      case  3: return 4000;
      case  4: return 8000;
      case  5: return 16000;
      case  6: return 32000;
      case  7: return 64000;
      case  8: return 125000;
    }
    break;
  }

  /* This statement should never be reached if the exp tables in this function
   * are set up properly.  If you see exp of 123456 then the tables above are
   * incomplete. */
  log("SYSERR: XP tables not set up correctly in class.c!");
  return 123456;
}

/* A hybrid class earns a new title every five levels, the same for everyone. */
static const char *hybrid_title(int chclass, int level)
{
  static const char *titles[][(LVL_IMMORT - 1) / 5] = {
    { /* Spellblade */
      "the Spark Bearer", "the Ember Duelist",
      "the Frost Fencer", "the Runed Blade",
      "the Storm Fencer", "the Spell Duelist",
      "the Mirror Dancer", "the Master of Three Edges",
      "the Tempest Blade", "the Archon of Blades" },
    { /* Runeguard */
      "the Chisel Bearer", "the Rune Carver",
      "the Wardsmith", "the Shield of Signs",
      "the Keeper of Havens", "the Sealer",
      "the Wall of Runes", "the Breaker of Runes",
      "the Bastion", "the Last Ward" },
    { /* Paladin */
      "the Squire", "the Oathsworn",
      "the Lamp Bearer", "the Defender",
      "the Crusader", "the Champion",
      "the Dawn Knight", "the Lion of the Temple",
      "the Holy Avenger", "the Undimmed" },
    { /* Theurge */
      "the Asker of Questions", "the Student of Both Books",
      "the Celebrant", "the Hierophant",
      "the Mystic", "the Unraveler",
      "the Burner of Veils", "the Keeper of Mysteries",
      "the Voice of Two Worlds", "the Theurge Supreme" },
    { /* Reaver */
      "the Newly Thirsting", "the Blood Debtor",
      "the Red Hand", "the Harrower",
      "the Unsated", "the Gatherer of Breath",
      "the Hollow Blade", "the Feast of Crows",
      "the Devourer", "the Darklight's Hunger" },
    { /* Gravewarden */
      "the Candle Lighter", "the Mourner",
      "the Keeper of the Gate", "the Speaker of Rites",
      "the Warden of Stones", "the Vigilant",
      "the Layer of Ghosts", "the Quiet Bell",
      "the Hallowed", "the Last Watch" },
    { /* Nightblade */
      "the Unlit", "the Step Behind",
      "the Blade in the Dark", "the Shrouded",
      "the Borrowed Shadow", "the Edge of Night",
      "the Quiet Knife", "the Unseen Hand",
      "the Devourer of Stars", "the Eclipse" },
    { /* Inquisitor */
      "the Questioner", "the Finder of Tracks",
      "the Seeker", "the Opener of Eyes",
      "the Silencer", "the Lantern Bearer",
      "the Bringer of Verdicts", "the Unswerving",
      "the Relentless", "the Last Judge" },
    { /* Warlock */
      "the Curious", "the Asker",
      "the Signer of Names", "the Debtor",
      "the Sworn", "the Keeper of Accounts",
      "the Dark Flame", "the Collector",
      "the Creditor", "the Darklight's Equal" },
    { /* Dawncaller */
      "the Early Riser", "the Lamplighter",
      "the Gray Before Morning", "the Singer of First Light",
      "the Caller", "the Spear of the Sun",
      "the Golden Hour", "the High Noon",
      "the Unsetting", "the Morning" },
    { /* Monk */
      "the Empty Handed", "the Listener",
      "the Two Palms", "the Patient",
      "the Still", "the Traceless",
      "the Quiet Heart", "the Hand Between",
      "the Unmoved", "the Still Point" },
    { /* Psion */
      "the Thoughtful", "the Questioner",
      "the Divided", "the Builder of Walls",
      "the Third Thinker", "the Foreseeing",
      "the Puller of Strings", "the Loud Silence",
      "the Unclouded", "the Clear Mind" },
  };

  if (level >= LVL_IMMORT)
    return "the Immortal";
  return titles[chclass - CLASS_SPELLBLADE][(level - 1) / 5];
}

/* Default titles of male characters. */
const char *title_male(int chclass, int level)
{
  if (level <= 0 || level > LVL_IMPL)
    return "the Man";
  if (level == LVL_IMPL)
    return "the Implementor";

  if (chclass >= CLASS_SPELLBLADE && chclass < NUM_CLASSES)
    return hybrid_title(chclass, level);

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
      case 21: return "the Necromancer";
      case 22: return "the Thaumaturge";
      case 23: return "the Student of the Occult";
      case 24: return "the Disciple of the Uncanny";
      case 25: return "the Minor Elemental";
      case 26: return "the Greater Elemental";
      case 27: return "the Crafter of Magics";
      case 28: return "the Shaman";
      case 29: return "the Keeper of Talismans";
      case 30: return "the Archmage";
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
      /* no one ever thought up these titles 21-50 */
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
      /* no one ever thought up these titles 21-50 */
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
      /* no one ever thought up these titles 21-50 */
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

  if (chclass >= CLASS_SPELLBLADE && chclass < NUM_CLASSES)
    return hybrid_title(chclass, level);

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
      case 21: return "the Necromancress";
      case 22: return "the Thaumaturgess";
      case 23: return "the Student of the Occult";
      case 24: return "the Disciple of the Uncanny";
      case 25: return "the Minor Elementress";
      case 26: return "the Greater Elementress";
      case 27: return "the Crafter of Magics";
      case 28: return "Shaman";
      case 29: return "the Keeper of Talismans";
      case 30: return "Archwitch";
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
      /* no one ever thought up these titles 21-50 */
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
      /* no one ever thought up these titles 21-50 */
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
      /* no one ever thought up these titles 21-50 */
      case LVL_IMMORT: return "the Immortal Lady of War";
      case LVL_GOD: return "the Queen of Destruction";
      case LVL_GRGOD: return "the Goddess of War";
      default: return "the Warrior";
    }
  }

  /* Default title for classes which do not have titles defined */
  return "the Classless";
}


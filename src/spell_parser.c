/**************************************************************************
 *  File: spell_parser.c                                    Part of tbaMUD *
 *  Usage: Top-level magic routines; outside points of entry to magic sys. *
 *                                                                         *
 *  All rights reserved.  See license for complete information.            *
 *                                                                         *
 *  Copyright (C) 1993, 94 by the Trustees of the Johns Hopkins University *
 *  CircleMUD is based on DikuMUD, Copyright (C) 1990, 1991.               *
 **************************************************************************/

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "interpreter.h"
#include "spells.h"
#include "handler.h"
#include "comm.h"
#include "db.h"
#include "dg_scripts.h"
#include "fight.h"  /* for hit() */
#include "quest.h"
#include "race.h"
#include "hybrid.h"
#include "hunter.h"
#include "caster.h"
#include "balance.h"

#define SINFO spell_info[spellnum]

/* Global Variables definitions, used elsewhere */
struct spell_info_type spell_info[TOP_SPELL_DEFINE + 1];
char cast_arg2[MAX_INPUT_LENGTH];
const char *unused_spellname = "!UNUSED!"; /* So we can get &unused_spellname */

/* Local (File Scope) Function Prototypes */
static void say_spell(struct char_data *ch, int spellnum, struct char_data *tch,
    struct obj_data *tobj);
static void spello(int spl, const char *name, int max_mana, int min_mana,
    int mana_change, int minpos, int targets, int violent, int routines,
    const char *wearoff);

/* Local (File Scope) Variables */
struct syllable {
  const char *org;
  const char *news;
};
static struct syllable syls[] = { { " ", " " }, { "ar", "abra" },
    { "ate", "i" }, { "cau", "kada" }, { "blind", "nose" }, { "bur", "mosa" }, {
        "cu", "judi" }, { "de", "oculo" }, { "dis", "mar" },
    { "ect", "kamina" }, { "en", "uns" }, { "gro", "cra" }, { "light", "dies" },
    { "lo", "hi" }, { "magi", "kari" }, { "mon", "bar" }, { "mor", "zak" }, {
        "move", "sido" }, { "ness", "lacri" }, { "ning", "illa" }, { "per",
        "duda" }, { "ra", "gru" }, { "re", "candus" }, { "son", "sabru" }, {
        "tect", "infra" }, { "tri", "cula" }, { "ven", "nofo" }, { "word of",
        "inset" }, { "a", "i" }, { "b", "v" }, { "c", "q" }, { "d", "m" }, {
        "e", "o" }, { "f", "y" }, { "g", "t" }, { "h", "p" }, { "i", "u" }, {
        "j", "y" }, { "k", "t" }, { "l", "r" }, { "m", "w" }, { "n", "b" }, {
        "o", "a" }, { "p", "s" }, { "q", "d" }, { "r", "f" }, { "s", "g" }, {
        "t", "h" }, { "u", "e" }, { "v", "z" }, { "w", "x" }, { "x", "n" }, {
        "y", "l" }, { "z", "k" }, { "", "" } };

/* Gold a guildmaster asks for each level of a spell. Spells of level 1 are free,
 * because a new character has no gold. */
#define SPELL_COST_PER_LEVEL 50

/* Whether num is a spell a character can learn, rather than a skill or one of
 * the spells only monsters, items and scripts use. */
bool is_spell(int num)
{
  return num > 0 && num <= MAX_SPELLS && spell_info[num].name != unused_spellname;
}

/* The level at which ch gets a skill or spell: through their class, or sooner if they
 * remember it from an earlier life. */
int ability_level(struct char_data *ch, int num)
{
  int i, level = spell_info[num].min_level[(int) GET_CLASS(ch)];

  if (!IS_NPC(ch))
    for (i = 0; i < NUM_REMEMBERED; i++)
      if (GET_REMEMBERED(ch, i).num == num)
        level = MIN(level, GET_REMEMBERED(ch, i).level);
  return level;
}

/* Whether ch's class gets this spell, and ch is high enough level for it. */
bool spell_in_reach(struct char_data *ch, int spellnum)
{
  return is_spell(spellnum) && GET_LEVEL(ch) >= ability_level(ch, spellnum);
}

/* What a guildmaster charges ch to learn a spell, in gold. */
int spell_learn_cost(struct char_data *ch, int spellnum)
{
  int level = ability_level(ch, spellnum);

  return level <= 1 ? 0 : level * SPELL_COST_PER_LEVEL;
}

/* A spell is either known or not, so any number above zero means known. Players
 * who practiced a spell part of the way before spells were learned once know it
 * for that reason. */
void learn_spell(struct char_data *ch, int spellnum)
{
  SET_SKILL(ch, spellnum, 100);
}

/* Whether ch has learned the spell through their class. */
bool class_knows_spell(struct char_data *ch, int spellnum)
{
  return spell_in_reach(ch, spellnum) && GET_SKILL(ch, spellnum) > 0;
}

/* Whether ch can cast the spell, through their class or their race. */
bool knows_spell(struct char_data *ch, int spellnum)
{
  return class_knows_spell(ch, spellnum) || race_knows_spell(ch, spellnum);
}

/* Monsters above level 30 have more hit points for their level (see
 * medit_autoroll_stats). A magic user or one of their kind has only spells to fight with, so
 * their mana goes further, by 5% a level up to level 40. */
static int high_mage_cost(struct char_data *ch, int cost)
{
  if (!IS_MAGE(ch) || GET_LEVEL(ch) <= 30)
    return cost;

  return cost * 100 / (100 + 5 * MIN(10, GET_LEVEL(ch) - 30));
}

/* What a spell costs ch, before what a psion thinks about it. */
static int base_manacost(struct char_data *ch, int spellnum)
{
  int cost;

  /* A racial spell never gets cheaper, unless ch's class knows it too. */
  if (!class_knows_spell(ch, spellnum) && race_knows_spell(ch, spellnum))
    return race_mana_cost(ch, SINFO.mana_max);

  /* What a shield absorbs follows from its mana, so it never gets cheaper. */
  if (spellnum == SPELL_FORCE_WALL)
    return race_mana_cost(ch, high_mage_cost(ch, shield_mana(spellnum, GET_LEVEL(ch))));
  if ((cost = mind_mana(spellnum, GET_LEVEL(ch))) > 0)
    return race_mana_cost(ch, high_mage_cost(ch, cost));
  if (is_shield_spell(spellnum))
    return race_mana_cost(ch, shield_mana(spellnum, GET_LEVEL(ch)));
  if ((cost = hybrid_spell_mana(spellnum, GET_LEVEL(ch))) > 0)
    return race_mana_cost(ch, cost);
  if ((cost = caster_spell_mana(spellnum, GET_LEVEL(ch))) > 0)
    return race_mana_cost(ch, spellnum == SPELL_FIRST_LIGHT ? cost : high_mage_cost(ch, cost));

  cost = race_mana_cost(ch, MAX(SINFO.mana_max - (SINFO.mana_change *
      (GET_LEVEL(ch) - ability_level(ch, spellnum))),
  SINFO.mana_min));

  /* Mirror images do a shield's work, and don't get cheaper either. */
  return spellnum == SPELL_MIRROR_IMAGE ? cost : confluence_mana(ch, spellnum, high_mage_cost(ch, cost));
}

int mag_manacost(struct char_data *ch, int spellnum)
{
  return thought_mana(ch, spellnum, base_manacost(ch, spellnum));
}

static char *obfuscate_spell(const char *unobfuscated) {
  static char obfuscated[200];
  int maxlen = 200;

  int j, ofs = 0;

  *obfuscated = '\0';

  while (unobfuscated[ofs]) {
    for (j = 0; *(syls[j].org); j++) {
      if (!strncmp(syls[j].org, unobfuscated + ofs, strlen(syls[j].org))) {
        if (strlen(syls[j].news) < maxlen) {
          strncat(obfuscated, syls[j].news, maxlen);
          maxlen -= strlen(syls[j].news);
        } else {
          log("No room in obfuscated version of '%s' (currently obfuscated to '%s') to add syllable '%s'.",
              unobfuscated, obfuscated, syls[j].news);
        }
        ofs += strlen(syls[j].org);
        break;
      }
    }
    /* i.e., we didn't find a match in syls[] */
    if (!*syls[j].org) {
      log("No entry in syllable table for substring of '%s' starting at '%s'.", unobfuscated, unobfuscated + ofs);
      ofs++;
    }
  }
  return obfuscated;
}

static void say_spell(struct char_data *ch, int spellnum, struct char_data *tch,
    struct obj_data *tobj) {
  const char *format, *spell = skill_name(spellnum);
  char act_buf_original[256], act_buf_obfuscated[256], *obfuscated = obfuscate_spell(spell);


  struct char_data *i;

  if (tch != NULL && IN_ROOM(tch) == IN_ROOM(ch)) {
    if (tch == ch)
      format = "$n closes $s eyes and utters the words, '%s'.";
    else
      format = "$n stares at $N and utters the words, '%s'.";
  } else if (tobj != NULL
      && ((IN_ROOM(tobj) == IN_ROOM(ch)) || (tobj->carried_by == ch)))
    format = "$n stares at $p and utters the words, '%s'.";
  else
    format = "$n utters the words, '%s'.";

  snprintf(act_buf_original, sizeof(act_buf_original), format, spell);
  snprintf(act_buf_obfuscated, sizeof(act_buf_obfuscated), format, obfuscated);

  for (i = world[IN_ROOM(ch)].people; i; i = i->next_in_room) {
    if (i == ch || i == tch || !i->desc || !AWAKE(i))
      continue;
    if (GET_CLASS(ch) == GET_CLASS(i))
      perform_act(act_buf_original, ch, tobj, tch, i);
    else
      perform_act(act_buf_obfuscated, ch, tobj, tch, i);
  }

  if (tch != NULL && tch != ch && IN_ROOM(tch) == IN_ROOM(ch)) {
    snprintf(act_buf_original, sizeof(act_buf_original), "$n stares at you and utters the words, '%s'.",
    GET_CLASS(ch) == GET_CLASS(tch) ? spell : obfuscated);
    act(act_buf_original, FALSE, ch, NULL, tch, TO_VICT);
  }
}

/* This function should be used anytime you are not 100% sure that you have
 * a valid spell/skill number.  A typical for() loop would not need to use
 * this because you can guarantee > 0 and <= TOP_SPELL_DEFINE. */
const char *skill_name(int num) {
  if (num > 0 && num <= TOP_SPELL_DEFINE)
    return (spell_info[num].name);
  else if (num == -1)
    return ("UNUSED");
  else
    return ("UNDEFINED");
}

int find_skill_num(char *name) {
  int skindex, ok;
  char *temp, *temp2;
  /* first and tempbuf only ever hold a spell_info[].name.  first2 holds a
   * token taken from name, and the callers that matter pass typed input --
   * do_cast hands over the text between the quotes -- so it has to be able to
   * hold what one input line can carry. */
  char first[256], first2[MAX_INPUT_LENGTH], tempbuf[256];

  for (skindex = 1; skindex <= TOP_SPELL_DEFINE; skindex++) {
    if (is_abbrev(name, spell_info[skindex].name))
      return (skindex);

    ok = TRUE;
    strlcpy(tempbuf, spell_info[skindex].name, sizeof(tempbuf)); /* strlcpy: OK */
    temp = any_one_arg(tempbuf, first);
    temp2 = any_one_arg(name, first2);
    while (*first && *first2 && ok) {
      if (!is_abbrev(first2, first))
        ok = FALSE;
      temp = any_one_arg(temp, first);
      temp2 = any_one_arg(temp2, first2);
    }

    if (ok && !*first2)
      return (skindex);
  }

  return (-1);
}

static int apply_magic(struct char_data *caster, struct char_data *cvict,
    struct obj_data *ovict, int spellnum, int level, int casttype) {
  int savetype, dealt;

  if (spellnum < 1 || spellnum > TOP_SPELL_DEFINE)
    return (0);

  if (!cast_wtrigger(caster, cvict, ovict, spellnum))
    return 0;
  if (!cast_otrigger(caster, ovict, spellnum))
    return 0;
  if (!cast_mtrigger(caster, cvict, spellnum))
    return 0;

  if (ROOM_FLAGGED(IN_ROOM(caster), ROOM_NOMAGIC)) {
    send_to_char(caster, "Your magic fizzles out and dies.\r\n");
    act("$n's magic fizzles out and dies.", FALSE, caster, 0, 0, TO_ROOM);
    return (0);
  }
  if (ROOM_FLAGGED(IN_ROOM(caster), ROOM_PEACEFUL) && (SINFO.violent || IS_SET(SINFO.routines, MAG_DAMAGE))) {
    send_to_char(caster, "A flash of white light fills the room, dispelling your violent magic!\r\n");
    act("White light from no particular source suddenly fills the room, then vanishes.", FALSE, caster, 0, 0, TO_ROOM);
    return (0);
  }
  if (cvict && MOB_FLAGGED(cvict, MOB_NOKILL)) {
    send_to_char(caster, "This mob is protected.\r\n");
    return (0);
  }
  savetype = spell_save_type(spellnum);

  if (IS_SET(SINFO.routines, MAG_DAMAGE)) {
    dealt = mag_damage(level, caster, cvict, spellnum, savetype);
    if (dealt == -1)
      return (-1); /* Successful and target died, don't cast again. */
    /* A spell attack that did not hurt its target has no other effect either. */
    if (dealt == 0 && IS_SET(SINFO.routines, MAG_ATTACK))
      return (1);
  }

  if (IS_SET(SINFO.routines, MAG_MULTI))
    if (mag_multi(level, caster, cvict, spellnum, savetype) == -1)
      return (-1);

  if (IS_SET(SINFO.routines, MAG_AFFECTS))
    mag_affects(level, caster, cvict, spellnum, savetype);

  if (IS_SET(SINFO.routines, MAG_UNAFFECTS))
    mag_unaffects(level, caster, cvict, spellnum, savetype);

  if (IS_SET(SINFO.routines, MAG_POINTS))
    mag_points(level, caster, cvict, spellnum, savetype);

  if (IS_SET(SINFO.routines, MAG_ALTER_OBJS))
    mag_alter_objs(level, caster, ovict, spellnum, savetype);

  if (IS_SET(SINFO.routines, MAG_GROUPS))
    mag_groups(level, caster, spellnum, savetype);

  if (IS_SET(SINFO.routines, MAG_MASSES))
    mag_masses(level, caster, spellnum, savetype);

  if (IS_SET(SINFO.routines, MAG_AREAS))
    mag_areas(level, caster, spellnum, savetype);

  if (IS_SET(SINFO.routines, MAG_SUMMONS))
    mag_summons(level, caster, ovict, spellnum, savetype);

  if (IS_SET(SINFO.routines, MAG_CREATIONS))
    mag_creations(level, caster, spellnum);

  if (IS_SET(SINFO.routines, MAG_ROOMS))
    mag_rooms(level, caster, spellnum);

  if (IS_SET(SINFO.routines, MAG_MANUAL))
    switch (spellnum) {
    case SPELL_CHARM:
      MANUAL_SPELL(spell_charm)
      ;
      break;
    case SPELL_CREATE_WATER:
      MANUAL_SPELL(spell_create_water)
      ;
      break;
    case SPELL_DETECT_POISON:
      MANUAL_SPELL(spell_detect_poison)
      ;
      break;
    case SPELL_ENCHANT_WEAPON:
      MANUAL_SPELL(spell_enchant_weapon)
      ;
      break;
    case SPELL_IDENTIFY:
      MANUAL_SPELL(spell_identify)
      ;
      break;
    case SPELL_LOCATE_OBJECT:
      MANUAL_SPELL(spell_locate_object)
      ;
      break;
    case SPELL_SUMMON:
      MANUAL_SPELL(spell_summon)
      ;
      break;
    case SPELL_WORD_OF_RECALL:
      MANUAL_SPELL(spell_recall)
      ;
      break;
    case SPELL_TELEPORT:
      MANUAL_SPELL(spell_teleport)
      ;
      break;
    case SPELL_FIRST_LIGHT:
      first_light(caster, cvict, level);
      break;
    default:
      hybrid_spell(caster, spellnum, level);
      break;
    }

  return (1);
}

/* A cast trigger can kill the last guard before the spell hits the captive.
 * Resolve pending rescues and former-pet status after all spell effects. */
int call_magic(struct char_data *caster, struct char_data *cvict,
    struct obj_data *ovict, int spellnum, int level, int casttype)
{
  int result;

  begin_rescue_action();
  result = apply_magic(caster, cvict, ovict, spellnum, level, casttype);
  end_rescue_action();
  return result;
}

/* mag_objectmagic: This is the entry-point for all magic items.  This should
 * only be called by the 'quaff', 'use', 'recite', etc. routines.
 * For reference, object values 0-3:
 * staff  - [0]	level	[1] max charges	[2] num charges	[3] spell num
 * wand   - [0]	level	[1] max charges	[2] num charges	[3] spell num
 * scroll - [0]	level	[1] spell num	[2] spell num	[3] spell num
 * potion - [0] level	[1] spell num	[2] spell num	[3] spell num
 * Staves and wands will default to level 14 if the level is not specified; the
 * DikuMUD format did not specify staff and wand levels in the world files */
void mag_objectmagic(struct char_data *ch, struct obj_data *obj, char *argument) {
  char arg[MAX_INPUT_LENGTH];
  int i, k;
  struct char_data *tch = NULL, *next_tch;
  struct obj_data *tobj = NULL;

  one_argument(argument, arg);

  k = generic_find(arg, FIND_CHAR_ROOM | FIND_OBJ_INV | FIND_OBJ_ROOM |
  FIND_OBJ_EQUIP, ch, &tch, &tobj);

  /* Activation messages and the consume trigger run before call_magic(). */
  begin_rescue_action();
  switch (GET_OBJ_TYPE(obj)) {
  case ITEM_STAFF:
    act("You tap $p three times on the ground.", FALSE, ch, obj, 0, TO_CHAR);
    if (obj->action_description)
      act(obj->action_description, FALSE, ch, obj, 0, TO_ROOM);
    else
      act("$n taps $p three times on the ground.", FALSE, ch, obj, 0, TO_ROOM);

    if (GET_OBJ_VAL(obj, 2) <= 0) {
      send_to_char(ch, "It seems powerless.\r\n");
      act("Nothing seems to happen.", FALSE, ch, obj, 0, TO_ROOM);
    } else {
      GET_OBJ_VAL(obj, 2)--;
      WAIT_STATE(ch, PULSE_VIOLENCE);
      /* Level to cast spell at. */
      k = GET_OBJ_VAL(obj, 0) ? GET_OBJ_VAL(obj, 0) : DEFAULT_STAFF_LVL;

      /* An area or mass spell reaches the whole room by itself, so it is cast
       * once. Any other spell is cast on everyone here in turn. */
      if (HAS_SPELL_ROUTINE(GET_OBJ_VAL(obj, 3), MAG_MASSES | MAG_AREAS)) {
        call_magic(ch, NULL, NULL, GET_OBJ_VAL(obj, 3), k, CAST_STAFF);
      } else if (HAS_SPELL_ROUTINE(GET_OBJ_VAL(obj, 3), MAG_MULTI)) {
        /* A multitarget spell is also cast once, at whoever ch is fighting. */
        call_magic(ch, FIGHTING(ch), NULL, GET_OBJ_VAL(obj, 3), k, CAST_STAFF);
      } else {
        for (tch = world[IN_ROOM(ch)].people; tch; tch = next_tch) {
          next_tch = tch->next_in_room;
          if (ch != tch)
            call_magic(ch, tch, NULL, GET_OBJ_VAL(obj, 3), k, CAST_STAFF);
        }
      }
    }
    break;
  case ITEM_WAND:
    if (k == FIND_CHAR_ROOM) {
      if (tch == ch) {
        act("You point $p at yourself.", FALSE, ch, obj, 0, TO_CHAR);
        act("$n points $p at $mself.", FALSE, ch, obj, 0, TO_ROOM);
      } else {
        act("You point $p at $N.", FALSE, ch, obj, tch, TO_CHAR);
        if (obj->action_description)
          act(obj->action_description, FALSE, ch, obj, tch, TO_ROOM);
        else
          act("$n points $p at $N.", TRUE, ch, obj, tch, TO_ROOM);
      }
    } else if (tobj != NULL) {
      act("You point $p at $P.", FALSE, ch, obj, tobj, TO_CHAR);
      if (obj->action_description)
        act(obj->action_description, FALSE, ch, obj, tobj, TO_ROOM);
      else
        act("$n points $p at $P.", TRUE, ch, obj, tobj, TO_ROOM);
    } else if (IS_SET(spell_info[GET_OBJ_VAL(obj, 3)].routines,
        MAG_AREAS | MAG_MASSES)) {
      /* Wands with area spells don't need to be pointed. */
      act("You point $p outward.", FALSE, ch, obj, NULL, TO_CHAR);
      act("$n points $p outward.", TRUE, ch, obj, NULL, TO_ROOM);
    } else {
      act("At what should $p be pointed?", FALSE, ch, obj, NULL, TO_CHAR);
      break;
    }

    if (GET_OBJ_VAL(obj, 2) <= 0) {
      send_to_char(ch, "It seems powerless.\r\n");
      act("Nothing seems to happen.", FALSE, ch, obj, 0, TO_ROOM);
      break;
    }
    GET_OBJ_VAL(obj, 2)--;
    WAIT_STATE(ch, PULSE_VIOLENCE);
    if (GET_OBJ_VAL(obj, 0))
      call_magic(ch, tch, tobj, GET_OBJ_VAL(obj, 3), GET_OBJ_VAL(obj, 0),
          CAST_WAND);
    else
      call_magic(ch, tch, tobj, GET_OBJ_VAL(obj, 3),
      DEFAULT_WAND_LVL, CAST_WAND);
    break;
  case ITEM_SCROLL:
    if (*arg) {
      if (!k) {
        act("There is nothing to here to affect with $p.", FALSE, ch, obj, NULL,
            TO_CHAR);
        break;
      }
    } else
      tch = ch;

    act("You recite $p which dissolves.", TRUE, ch, obj, 0, TO_CHAR);
    if (obj->action_description)
      act(obj->action_description, FALSE, ch, obj, tch, TO_ROOM);
    else
      act("$n recites $p.", FALSE, ch, obj, NULL, TO_ROOM);

    WAIT_STATE(ch, PULSE_VIOLENCE);
    for (i = 1; i <= 3; i++) {
      struct char_data *victim = tch;

      /* Without a target, a scroll is read on its reader. A multitarget spell
       * goes to whoever the reader is fighting instead. */
      if (!*arg && is_spell(GET_OBJ_VAL(obj, i)) &&
          HAS_SPELL_ROUTINE(GET_OBJ_VAL(obj, i), MAG_MULTI))
        victim = FIGHTING(ch);
      if (call_magic(ch, victim, tobj, GET_OBJ_VAL(obj, i), GET_OBJ_VAL(obj, 0),
          CAST_SCROLL) <= 0)
        break;
    }

    if (obj != NULL)
      extract_obj(obj);
    break;
  case ITEM_POTION:
    tch = ch;

    if (!consume_otrigger(obj, ch, OCMD_QUAFF)) /* check trigger */
      break;

    act("You quaff $p.", FALSE, ch, obj, NULL, TO_CHAR);
    if (obj->action_description)
      act(obj->action_description, FALSE, ch, obj, NULL, TO_ROOM);
    else
      act("$n quaffs $p.", TRUE, ch, obj, NULL, TO_ROOM);

    WAIT_STATE(ch, PULSE_VIOLENCE);
    for (i = 1; i <= 3; i++)
      if (call_magic(ch, ch, NULL, GET_OBJ_VAL(obj, i), GET_OBJ_VAL(obj, 0),
          CAST_POTION) <= 0)
        break;

    if (obj != NULL)
      extract_obj(obj);
    break;
  default:
    log("SYSERR: Unknown object_type %d in mag_objectmagic.",
        GET_OBJ_TYPE(obj));
    break;
  }
  end_rescue_action();
}

/* cast_spell is used generically to cast any spoken spell, assuming we already
 * have the target char/obj and spell number.  It checks all restrictions,
 * prints the words, etc. Entry point for NPC casts.  Recommended entry point
 * for spells cast by NPCs via specprocs. */
int cast_spell(struct char_data *ch, struct char_data *tch,
    struct obj_data *tobj, int spellnum) {
  int result;

  if (spellnum < 0 || spellnum > TOP_SPELL_DEFINE) {
    log("SYSERR: cast_spell trying to call spellnum %d/%d.", spellnum,
    TOP_SPELL_DEFINE);
    return (0);
  }

  if (GET_POS(ch) < SINFO.min_position) {
    switch (GET_POS(ch)) {
      case POS_SLEEPING:
        send_to_char(ch, "You dream about great magical powers.\r\n");
        break;
      case POS_RESTING:
        send_to_char(ch, "You cannot concentrate while resting.\r\n");
        break;
      case POS_SITTING:
        send_to_char(ch, "You can't do this sitting!\r\n");
        break;
      case POS_FIGHTING:
        send_to_char(ch, "Impossible!  You can't concentrate enough!\r\n");
        break;
      default:
        send_to_char(ch, "You can't do much of anything like this!\r\n");
        break;
    }
    return (0);
  }
  if (censure_stops(ch))
    return (0);
  if (out_of_mana(ch)) {
    act("$n reaches for a spell, but has no mana left to cast it.", TRUE, ch, 0, 0, TO_ROOM);
    return (0);
  }
  if (AFF_FLAGGED(ch, AFF_CHARM) && (ch->master == tch)) {
    send_to_char(ch, "You are afraid you might hurt your master!\r\n");
    return (0);
  }
  if ((tch != ch) && IS_SET(SINFO.targets, TAR_SELF_ONLY)) {
    send_to_char(ch, "You can only cast this spell upon yourself!\r\n");
    return (0);
  }
  if ((tch == ch) && IS_SET(SINFO.targets, TAR_NOT_SELF)) {
    send_to_char(ch, "You cannot cast this spell upon yourself!\r\n");
    return (0);
  }
  if (IS_SET(SINFO.routines, MAG_GROUPS) && !GROUP(ch)) {
    send_to_char(ch, "You can't cast this spell if you're not in a group!\r\n");
    return (0);
  }
  send_to_char(ch, "%s", CONFIG_OK);
  /* The target can react to the spoken words through an act trigger. */
  begin_rescue_action();
  say_spell(ch, spellnum, tch, tobj);
  result = call_magic(ch, tch, tobj, spellnum, GET_LEVEL(ch), CAST_SPELL);
  end_rescue_action();
  return result;
}

/* Whether ch can cast a spell. Tells ch if not. */
static bool check_spell_known(struct char_data *ch, int spellnum)
{
  if (knows_spell(ch, spellnum))
    return TRUE;
  if (!spell_in_reach(ch, spellnum))
    send_to_char(ch, "You do not know that spell!\r\n");
  else
    send_to_char(ch, "You have not learned that spell yet.\r\n");
  return FALSE;
}

/* Cast a spell on a target that has been found, if ch knows it and has the mana.
 * Takes the mana and a round of ch's time. Returns whether the spell went off. */
bool cast_known_spell(struct char_data *ch, struct char_data *tch,
    struct obj_data *tobj, int spellnum)
{
  int mana, cast, rounds;
  bool counts;

  if (!check_spell_known(ch, spellnum))
    return FALSE;

  mana = caster_spell_is_free(ch, spellnum) ? 0 : mag_manacost(ch, spellnum);
  if (mana > 0 && !can_afford(ch, mana)) {
    send_to_char(ch, "You haven't the energy to cast that spell!\r\n");
    return FALSE;
  }

  /* A spell that cannot work costs nothing. */
  if ((tch && power_word_fails(ch, tch, spellnum, GET_LEVEL(ch))) || hybrid_spell_fails(ch, tch, spellnum))
    return FALSE;

  /* cast spell returns 1 on success; subtract mana & set waitstate */
  ch->char_specials.casting_divine = is_divine_spell(spellnum);
  counts = begin_caster_spell(ch, spellnum);
  begin_psion_spell(ch, spellnum);
  cast = cast_spell(ch, tch, tobj, spellnum);
  ch->char_specials.casting_divine = FALSE;
  end_psion_spell(ch, spellnum, cast != 0);
  if (!cast) {
    end_caster_spell(ch, FALSE, FALSE);
    return FALSE;
  }

  if ((rounds = cast_rounds(ch, spellnum)) > 0)
    WAIT_STATE(ch, rounds * PULSE_VIOLENCE);
  if (mana > 0)
    pay_for_power(ch, mana);
  end_caster_spell(ch, TRUE, counts);
  return TRUE;
}

/* do_cast is the entry point for PC-casted spells.  It parses the arguments,
 * determines the spell number and finds a target, and leaves the rest to
 * cast_known_spell(). A spell the caster knows always works: mana is the only
 * limit. */
ACMD(do_cast) {
  struct char_data *tch = NULL;
  struct obj_data *tobj = NULL;
  char *s, *t;
  int number, spellnum, i, target = 0;

  if (IS_NPC(ch))
    return;

  /* get: blank, spell name, target name */
  s = strtok(argument, "'");

  if (s == NULL) {
    send_to_char(ch, "Cast what where?\r\n");
    return;
  }
  s = strtok(NULL, "'");
  if (s == NULL) {
    send_to_char(ch,
        "Spell names must be enclosed in the Holy Magic Symbols: '\r\n");
    return;
  }
  t = strtok(NULL, "\0");

  skip_spaces(&s);

  /* spellnum = search_block(s, spells, 0); */
  spellnum = find_skill_num(s);

  if ((spellnum < 1) || (spellnum > MAX_SPELLS) || !*s) {
    send_to_char(ch, "Cast what?!?\r\n");
    return;
  }
  if (!check_spell_known(ch, spellnum))
    return;
  /* Find the target */
  if (t != NULL) {
    char arg[MAX_INPUT_LENGTH];

    strlcpy(arg, t, sizeof(arg));
    one_argument(arg, t);
    skip_spaces(&t);

    /* Copy target to global cast_arg2, for use in spells like locate object */
    strcpy(cast_arg2, t);
  }
  if (IS_SET(SINFO.targets, TAR_IGNORE)) {
    target = TRUE;
  } else if (t != NULL && *t) {
    number = get_number(&t);
    if (!target && (IS_SET(SINFO.targets, TAR_CHAR_ROOM))) {
      if ((tch = get_char_vis(ch, t, &number, FIND_CHAR_ROOM)) != NULL)
        target = TRUE;
    }
    if (!target && IS_SET(SINFO.targets, TAR_CHAR_WORLD))
      if ((tch = get_char_vis(ch, t, &number, FIND_CHAR_WORLD)) != NULL)
        target = TRUE;

    if (!target && IS_SET(SINFO.targets, TAR_OBJ_INV))
      if ((tobj = get_obj_in_list_vis(ch, t, &number, ch->carrying)) != NULL)
        target = TRUE;

    if (!target && IS_SET(SINFO.targets, TAR_OBJ_EQUIP)) {
      for (i = 0; !target && i < NUM_WEARS; i++)
        if (GET_EQ(ch, i) && isname(t, GET_EQ(ch, i)->name)) {
          tobj = GET_EQ(ch, i);
          target = TRUE;
        }
    }
    if (!target && IS_SET(SINFO.targets, TAR_OBJ_ROOM))
      if ((tobj = get_obj_in_list_vis(ch, t, &number,
          world[IN_ROOM(ch)].contents)) != NULL)
        target = TRUE;

    if (!target && IS_SET(SINFO.targets, TAR_OBJ_WORLD))
      if ((tobj = get_obj_vis(ch, t, &number)) != NULL)
        target = TRUE;

  } else { /* if target string is empty */
    if (!target && IS_SET(SINFO.targets, TAR_FIGHT_SELF))
      if (FIGHTING(ch) != NULL) {
        tch = ch;
        target = TRUE;
      }
    if (!target && IS_SET(SINFO.targets, TAR_FIGHT_VICT))
      if (FIGHTING(ch) != NULL) {
        tch = FIGHTING(ch);
        target = TRUE;
      }
    /* if no target specified, and the spell isn't violent, default to self */
    if (!target && IS_SET(SINFO.targets, TAR_CHAR_ROOM) && !SINFO.violent) {
      tch = ch;
      target = TRUE;
    }
    if (!target) {
      send_to_char(ch, "Upon %s should the spell be cast?\r\n",
          IS_SET(SINFO.targets, TAR_OBJ_ROOM | TAR_OBJ_INV | TAR_OBJ_WORLD | TAR_OBJ_EQUIP) ?
              "what" : "who");
      return;
    }
  }

  if (target && (tch == ch) && SINFO.violent) {
    send_to_char(ch, "You shouldn't cast that on yourself -- could be bad for your health!\r\n");
    return;
  }
  if (!target) {
    send_to_char(ch, "Cannot find the target of your spell!\r\n");
    return;
  }
  cast_known_spell(ch, tch, tobj, spellnum);
}

/* Learn every spell in a scroll that ch's class and level allow, and use the
 * scroll up. Books are scrolls too. */
ACMD(do_study)
{
  char arg[MAX_INPUT_LENGTH];
  struct obj_data *scroll;
  int i, spellnum, learned = 0, known = 0, too_hard = 0;

  if (IS_NPC(ch))
    return;

  one_argument(argument, arg);

  if (!*arg) {
    send_to_char(ch, "What do you want to study?\r\n");
    return;
  }

  scroll = GET_EQ(ch, WEAR_HOLD);
  if ((!scroll || !isname(arg, scroll->name)) &&
      !(scroll = get_obj_in_list_vis(ch, arg, NULL, ch->carrying))) {
    send_to_char(ch, "You don't seem to have %s %s.\r\n", AN(arg), arg);
    return;
  }
  if (GET_OBJ_TYPE(scroll) != ITEM_SCROLL) {
    send_to_char(ch, "You can only study scrolls and books of magic.\r\n");
    return;
  }

  for (i = 1; i <= 3; i++) {
    spellnum = GET_OBJ_VAL(scroll, i);

    if (!is_spell(spellnum) || ability_level(ch, spellnum) >= LVL_IMMORT)
      continue;
    if (GET_SKILL(ch, spellnum) > 0)
      known++;
    else if (!spell_in_reach(ch, spellnum)) {
      send_to_char(ch, "You need to be level %d to learn '%s'.\r\n",
        ability_level(ch, spellnum), skill_name(spellnum));
      too_hard++;
    } else {
      learn_spell(ch, spellnum);
      send_to_char(ch, "You learn the spell '%s'!\r\n", skill_name(spellnum));
      learned++;
    }
  }

  if (!learned) {
    if (known)
      act("$p has nothing new to teach you.", FALSE, ch, scroll, NULL, TO_CHAR);
    else if (!too_hard)
      act("There is nothing in $p that you can learn.", FALSE, ch, scroll, NULL, TO_CHAR);
    return;
  }

  act("The writing in $p fades away, and it crumbles to dust.", FALSE, ch, scroll, NULL, TO_CHAR);
  act("$n studies $p until it crumbles to dust.", TRUE, ch, scroll, NULL, TO_ROOM);
  WAIT_STATE(ch, PULSE_VIOLENCE);
  extract_obj(scroll);
  save_char(ch);
}

/* Write a spell ch knows on a scroll, for its mana and some gold. */
ACMD(do_scribe)
{
  char name[MAX_INPUT_LENGTH], buf[MAX_STRING_LENGTH];
  struct obj_data *scroll;
  int spellnum, level, mana, gold;
  size_t len;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_SCRIBE_SCROLL)) {
    send_to_char(ch, "You don't know how to write a scroll.\r\n");
    return;
  }
  if (FIGHTING(ch)) {
    send_to_char(ch, "You can't write in the middle of a fight!\r\n");
    return;
  }

  /* Take the name with quotes, as cast does, or without. */
  while (*argument == ' ' || *argument == '\'')
    argument++;
  strlcpy(name, argument, sizeof(name));
  for (len = strlen(name); len > 0 && (name[len - 1] == ' ' || name[len - 1] == '\''); )
    name[--len] = '\0';

  if (!*name) {
    send_to_char(ch, "Which spell do you want to write down?\r\n");
    return;
  }

  spellnum = find_skill_num(name);
  if (!class_knows_spell(ch, spellnum)) {
    if (race_knows_spell(ch, spellnum))
      send_to_char(ch, "That spell is part of your heritage, and you can't put it in writing.\r\n");
    else
      send_to_char(ch, "You don't know that spell.\r\n");
    return;
  }

  level = ability_level(ch, spellnum);
  mana = mag_manacost(ch, spellnum);
  gold = level * SCRIBE_COST_PER_LEVEL;

  if (GET_LEVEL(ch) < LVL_IMMORT && GET_MANA(ch) < mana) {
    send_to_char(ch, "You need %d mana to write that down.\r\n", mana);
    return;
  }
  if (GET_GOLD(ch) < gold) {
    send_to_char(ch, "You need %d gold coins for the ink and parchment.\r\n", gold);
    return;
  }
  if (IS_CARRYING_N(ch) >= CAN_CARRY_N(ch)) {
    send_to_char(ch, "Your hands are full.\r\n");
    return;
  }

  /* 101% is a complete failure */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_SCRIBE_SCROLL)) {
    WAIT_STATE(ch, PULSE_VIOLENCE * 2);
    decrease_gold(ch, gold / 2);
    send_to_char(ch, "The ink runs, and the scroll is ruined.  You lose %d gold coins.\r\n", gold / 2);
    act("$n ruins a scroll.", TRUE, ch, 0, 0, TO_ROOM);
    return;
  }

  if (!(scroll = read_object(SCRIBED_SCROLL_VNUM, VIRTUAL))) {
    log("SYSERR: do_scribe() has no object %d to write on.", SCRIBED_SCROLL_VNUM);
    send_to_char(ch, "You can't find any parchment.\r\n");
    return;
  }

  snprintf(buf, sizeof(buf), "scroll %s", skill_name(spellnum));
  scroll->name = strdup(buf);
  snprintf(buf, sizeof(buf), "a scroll of %s", skill_name(spellnum));
  scroll->short_description = strdup(buf);
  /* The spell is as strong as if the writer cast it. */
  GET_OBJ_VAL(scroll, 0) = GET_LEVEL(ch);
  GET_OBJ_VAL(scroll, 1) = spellnum;
  GET_OBJ_COST(scroll) = gold;

  WAIT_STATE(ch, PULSE_VIOLENCE * 2);
  decrease_gold(ch, gold);
  if (GET_LEVEL(ch) < LVL_IMMORT)
    GET_MANA(ch) -= mana;
  obj_to_char(scroll, ch);
  act("You write $p.", FALSE, ch, scroll, 0, TO_CHAR);
  act("$n writes $p.", TRUE, ch, scroll, 0, TO_ROOM);
  save_char(ch);
}

void spell_level(int spell, int chclass, int level) {
  int bad = 0;

  if (spell < 0 || spell > TOP_SPELL_DEFINE) {
    log("SYSERR: attempting assign to illegal spellnum %d/%d", spell,
        TOP_SPELL_DEFINE);
    return;
  }

  if (chclass < 0 || chclass >= NUM_CLASSES) {
    log("SYSERR: assigning '%s' to illegal class %d/%d.", skill_name(spell),
        chclass, NUM_CLASSES - 1);
    bad = 1;
  }

  if (level < 1 || level > LVL_IMPL) {
    log("SYSERR: assigning '%s' to illegal level %d/%d.", skill_name(spell),
        level, LVL_IMPL);
    bad = 1;
  }

  if (!bad)
    spell_info[spell].min_level[chclass] = level;
}

/* Assign the spells on boot up */
static void spello(int spl, const char *name, int max_mana, int min_mana,
    int mana_change, int minpos, int targets, int violent, int routines,
    const char *wearoff) {
  int i;

  for (i = 0; i < NUM_CLASSES; i++)
    spell_info[spl].min_level[i] = LVL_IMMORT;
  spell_info[spl].mana_max = max_mana;
  spell_info[spl].mana_min = min_mana;
  spell_info[spl].mana_change = mana_change;
  spell_info[spl].min_position = minpos;
  spell_info[spl].targets = targets;
  spell_info[spl].violent = violent;
  spell_info[spl].routines = routines;
  spell_info[spl].name = name;
  spell_info[spl].wear_off_msg = wearoff;
}

void unused_spell(int spl) {
  int i;

  for (i = 0; i < NUM_CLASSES; i++)
    spell_info[spl].min_level[i] = LVL_IMPL + 1;
  spell_info[spl].mana_max = 0;
  spell_info[spl].mana_min = 0;
  spell_info[spl].mana_change = 0;
  spell_info[spl].min_position = 0;
  spell_info[spl].targets = 0;
  spell_info[spl].violent = 0;
  spell_info[spl].routines = 0;
  spell_info[spl].name = unused_spellname;
}

#define skillo(skill, name) spello(skill, name, 0, 0, 0, 0, 0, 0, 0, NULL);
/* Arguments for spello calls:
 * spellnum, maxmana, minmana, manachng, minpos, targets, violent?, routines.
 * spellnum:  Number of the spell.  Usually the symbolic name as defined in
 *  spells.h (such as SPELL_HEAL).
 * spellname: The name of the spell.
 * maxmana :  The maximum mana this spell will take (i.e., the mana it
 *  will take when the player first gets the spell).
 * minmana :  The minimum mana this spell will take, no matter how high
 *  level the caster is.
 * manachng:  The change in mana for the spell from level to level.  This
 *  number should be positive, but represents the reduction in mana cost as
 *  the caster's level increases.
 * minpos  :  Minimum position the caster must be in for the spell to work
 *  (usually fighting or standing). targets :  A "list" of the valid targets
 *  for the spell, joined with bitwise OR ('|').
 * violent :  TRUE or FALSE, depending on if this is considered a violent
 *  spell and should not be cast in PEACEFUL rooms or on yourself.  Should be
 *  set on any spell that inflicts damage, is considered aggressive (i.e.
 *  charm, curse), or is otherwise nasty.
 * routines:  A list of magic routines which are associated with this spell
 *  if the spell uses spell templates.  Also joined with bitwise OR ('|').
 * See the documentation for a more detailed description of these fields. You
 * only need a spello() call to define a new spell; to decide who gets to use
 * a spell or skill, look in class.c.  -JE */
void mag_assign_spells(void) {
  int i;

  /* Do not change the loop below. */
  for (i = 0; i <= TOP_SPELL_DEFINE; i++)
    unused_spell(i);
  /* Do not change the loop above. */

  spello(SPELL_ANIMATE_DEAD, "animate dead", 35, 10, 3, POS_STANDING,
  TAR_OBJ_ROOM, FALSE, MAG_SUMMONS, NULL);

  spello(SPELL_ARMOR, "armor", 30, 15, 3, POS_FIGHTING,
  TAR_CHAR_ROOM, FALSE, MAG_AFFECTS, "You feel less protected.");

  spello(SPELL_BLESS, "bless", 35, 5, 3, POS_STANDING,
  TAR_CHAR_ROOM | TAR_OBJ_INV, FALSE, MAG_AFFECTS | MAG_ALTER_OBJS,
      "You feel less righteous.");

  spello(SPELL_BLINDNESS, "blindness", 35, 25, 1, POS_STANDING,
  TAR_CHAR_ROOM | TAR_NOT_SELF, FALSE, MAG_AFFECTS,
      "You feel a cloak of blindness dissolve.");

  spello(SPELL_BURNING_HANDS, "burning hands", 30, 10, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_CALL_LIGHTNING, "call lightning", 40, 25, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_CHARM, "charm person", 75, 50, 2, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_NOT_SELF, TRUE, MAG_MANUAL,
      "You feel more self-confident.");

  spello(SPELL_CHILL_TOUCH, "chill touch", 30, 10, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_DAMAGE | MAG_AFFECTS,
      "You feel your strength return.");

  spello(SPELL_CLONE, "clone", 80, 65, 5, POS_STANDING,
  TAR_IGNORE, FALSE, MAG_SUMMONS, NULL);

  spello(SPELL_COLOR_SPRAY, "color spray", 40, 25, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_MULTI, NULL);

  spello(SPELL_CONTROL_WEATHER, "control weather", 75, 25, 5, POS_STANDING,
  TAR_IGNORE, FALSE, MAG_MANUAL, NULL);

  spello(SPELL_CREATE_FOOD, "create food", 30, 5, 4, POS_STANDING,
  TAR_IGNORE, FALSE, MAG_CREATIONS, NULL);

  spello(SPELL_CREATE_WATER, "create water", 30, 5, 4, POS_STANDING,
  TAR_OBJ_INV | TAR_OBJ_EQUIP, FALSE, MAG_MANUAL, NULL);

  spello(SPELL_CURE_BLIND, "cure blind", 30, 5, 2, POS_STANDING,
  TAR_CHAR_ROOM, FALSE, MAG_UNAFFECTS, NULL);

  spello(SPELL_CURE_CRITIC, "cure critic", 30, 10, 2, POS_FIGHTING,
  TAR_CHAR_ROOM, FALSE, MAG_POINTS, NULL);

  spello(SPELL_CURE_LIGHT, "cure light", 30, 10, 2, POS_FIGHTING,
  TAR_CHAR_ROOM, FALSE, MAG_POINTS, NULL);

  spello(SPELL_CURSE, "curse", 80, 50, 2, POS_STANDING,
  TAR_CHAR_ROOM | TAR_OBJ_INV, TRUE, MAG_AFFECTS | MAG_ALTER_OBJS,
      "You feel more optimistic.");

  spello(SPELL_DARKNESS, "darkness", 30, 5, 4, POS_STANDING,
  TAR_IGNORE, FALSE, MAG_ROOMS, NULL);

  spello(SPELL_DETECT_ALIGN, "detect alignment", 20, 10, 2, POS_STANDING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS, "You feel less aware.");

  spello(SPELL_DETECT_INVIS, "detect invisibility", 20, 10, 2, POS_STANDING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS,
      "Your eyes stop tingling.");

  spello(SPELL_DETECT_MAGIC, "detect magic", 20, 10, 2, POS_STANDING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS,
      "The detect magic wears off.");

  spello(SPELL_DETECT_POISON, "detect poison", 15, 5, 1, POS_STANDING,
  TAR_CHAR_ROOM | TAR_OBJ_INV | TAR_OBJ_ROOM, FALSE, MAG_MANUAL,
      "The detect poison wears off.");

  spello(SPELL_SMITE, "smite", 40, 25, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_EARTHQUAKE, "earthquake", 50, 35, 3, POS_FIGHTING,
  TAR_IGNORE, TRUE, MAG_AREAS, NULL);

  spello(SPELL_ENCHANT_WEAPON, "enchant weapon", 150, 100, 10, POS_STANDING,
  TAR_OBJ_INV, FALSE, MAG_MANUAL, NULL);

  spello(SPELL_ENERGY_DRAIN, "energy drain", 40, 25, 1, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_DAMAGE | MAG_MANUAL, NULL);

  spello(SPELL_GROUP_ARMOR, "group armor", 50, 30, 2, POS_STANDING,
  TAR_IGNORE, FALSE, MAG_GROUPS, NULL);

  spello(SPELL_GROUP_RECALL, "group recall", 50, 30, 2, POS_STANDING,
  TAR_IGNORE, FALSE, MAG_GROUPS, NULL);

  spello(SPELL_FIREBALL, "fireball", 60, 45, 2, POS_FIGHTING,
  TAR_IGNORE, TRUE, MAG_AREAS, NULL);

  spello(SPELL_FLY, "fly", 40, 20, 2, POS_FIGHTING,
  TAR_CHAR_ROOM, FALSE, MAG_AFFECTS, "You drift slowly to the ground.");

  spello(SPELL_GROUP_HEAL, "group heal", 80, 60, 5, POS_STANDING,
  TAR_IGNORE, FALSE, MAG_GROUPS, NULL);

  spello(SPELL_HARM, "harm", 75, 45, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_HEAL, "heal", 60, 40, 3, POS_FIGHTING,
  TAR_CHAR_ROOM, FALSE, MAG_POINTS | MAG_UNAFFECTS, NULL);

  spello(SPELL_INFRAVISION, "infravision", 25, 10, 1, POS_STANDING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS,
      "Your night vision seems to fade.");

  spello(SPELL_INVISIBLE, "invisibility", 35, 25, 1, POS_STANDING,
  TAR_CHAR_ROOM | TAR_OBJ_INV | TAR_OBJ_ROOM, FALSE,
      MAG_AFFECTS | MAG_ALTER_OBJS, "You feel yourself exposed.");

  spello(SPELL_LIGHTNING_BOLT, "lightning bolt", 30, 15, 1, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_LOCATE_OBJECT, "locate object", 25, 20, 1, POS_STANDING,
  TAR_OBJ_WORLD, FALSE, MAG_MANUAL, NULL);

  spello(SPELL_MAGIC_MISSILE, "magic missile", 25, 10, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_POISON, "poison", 50, 20, 3, POS_STANDING,
  TAR_CHAR_ROOM | TAR_NOT_SELF | TAR_OBJ_INV, TRUE,
  MAG_AFFECTS | MAG_ALTER_OBJS, "You feel less sick.");

  spello(SPELL_PROT_FROM_EVIL, "protection from evil", 40, 10, 3, POS_STANDING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS,
      "You feel less protected.");

  spello(SPELL_REMOVE_CURSE, "remove curse", 45, 25, 5, POS_STANDING,
  TAR_CHAR_ROOM | TAR_OBJ_INV | TAR_OBJ_EQUIP, FALSE,
  MAG_UNAFFECTS | MAG_ALTER_OBJS, NULL);

  spello(SPELL_REMOVE_POISON, "remove poison", 40, 8, 4, POS_STANDING,
  TAR_CHAR_ROOM | TAR_OBJ_INV | TAR_OBJ_ROOM, FALSE,
      MAG_UNAFFECTS | MAG_ALTER_OBJS, NULL);

  spello(SPELL_SANCTUARY, "sanctuary", 110, 85, 5, POS_STANDING,
  TAR_CHAR_ROOM, FALSE, MAG_AFFECTS, "The white aura around your body fades.");

  spello(SPELL_SENSE_LIFE, "sense life", 20, 10, 2, POS_STANDING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS,
      "You feel less aware of your surroundings.");

  spello(SPELL_SHOCKING_GRASP, "shocking grasp", 30, 15, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_SLEEP, "sleep", 40, 25, 5, POS_STANDING,
  TAR_CHAR_ROOM, TRUE, MAG_AFFECTS, "You feel less tired.");

  spello(SPELL_STRENGTH, "strength", 35, 30, 1, POS_STANDING,
  TAR_CHAR_ROOM, FALSE, MAG_AFFECTS, "You feel weaker.");

  spello(SPELL_SUMMON, "summon", 75, 50, 3, POS_STANDING,
  TAR_CHAR_WORLD | TAR_NOT_SELF, FALSE, MAG_MANUAL, NULL);

  spello(SPELL_TELEPORT, "teleport", 75, 50, 3, POS_STANDING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_MANUAL, NULL);

  spello(SPELL_WATERWALK, "waterwalk", 40, 20, 2, POS_STANDING,
  TAR_CHAR_ROOM, FALSE, MAG_AFFECTS, "Your feet seem less buoyant.");

  spello(SPELL_WORD_OF_RECALL, "word of recall", 20, 10, 2, POS_FIGHTING,
  TAR_CHAR_ROOM, FALSE, MAG_MANUAL, NULL);

  spello(SPELL_IDENTIFY, "identify", 50, 25, 5, POS_STANDING,
  TAR_CHAR_ROOM | TAR_OBJ_INV | TAR_OBJ_ROOM, FALSE, MAG_MANUAL, NULL);

  spello(SPELL_SCORCHING_RAY, "scorching ray", 35, 20, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_MULTI, NULL);

  spello(SPELL_ICE_STORM, "ice storm", 65, 50, 3, POS_FIGHTING,
  TAR_IGNORE, TRUE, MAG_AREAS, NULL);

  spello(SPELL_FLAME_STRIKE, "flame strike", 65, 50, 3, POS_FIGHTING,
  TAR_IGNORE, TRUE, MAG_AREAS, NULL);

  spello(SPELL_CHAIN_LIGHTNING, "chain lightning", 70, 55, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_MULTI, NULL);

  spello(SPELL_FAERIE_FIRE, "faerie fire", 20, 20, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT | TAR_NOT_SELF, TRUE, MAG_AFFECTS,
      "The pale light around you fades.");

  /* shield_mana() has what these cost. */
  spello(SPELL_LESSER_MANA_SHIELD, "lesser mana shield", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS, "Your mana shield fades away.");

  spello(SPELL_MANA_SHIELD, "mana shield", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS, "Your mana shield fades away.");

  spello(SPELL_GREATER_MANA_SHIELD, "greater mana shield", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS, "Your mana shield fades away.");

  spello(SPELL_FIRE_SHIELD, "fire shield", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS, "The flames around you die down.");

  spello(SPELL_ICE_SHIELD, "ice shield", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS, "The ice around you melts away.");

  spello(SPELL_STORM_SHIELD, "storm shield", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS, "The storm around you blows over.");

  spello(SPELL_SPIRIT_GUARDIANS, "spirit guardians", 60, 45, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS, "Your spirit guardians return to where they came from.");

  spello(SPELL_GREATER_SANCTUARY, "greater sanctuary", 130, 110, 5, POS_STANDING,
  TAR_CHAR_ROOM, FALSE, MAG_AFFECTS, "The bright white aura around your body fades.");

  spello(SPELL_LESSER_REGENERATION, "lesser regeneration", 40, 25, 2, POS_FIGHTING,
  TAR_CHAR_ROOM, FALSE, MAG_AFFECTS, NULL);

  spello(SPELL_GREATER_REGENERATION, "greater regeneration", 75, 50, 5, POS_FIGHTING,
  TAR_CHAR_ROOM, FALSE, MAG_AFFECTS, NULL);

  spello(SPELL_PROT_FROM_ELEMENTS, "protection from elements", 50, 35, 3, POS_STANDING,
  TAR_CHAR_ROOM, FALSE, MAG_AFFECTS, "You feel less protected from the elements.");

  spello(SPELL_MIRROR_IMAGE, "mirror image", 45, 30, 1, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS, "Your mirror images fade away.");

  spello(SPELL_SLOW, "slow", 40, 25, 1, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT | TAR_NOT_SELF, TRUE, MAG_AFFECTS, NULL);

  spello(SPELL_HASTE, "haste", 90, 70, 2, POS_FIGHTING,
  TAR_CHAR_ROOM, FALSE, MAG_AFFECTS, "You slow down to your usual speed.");

  spello(SPELL_DISINTEGRATE, "disintegrate", 90, 75, 2, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_HOLY_WORD, "holy word", 90, 75, 3, POS_FIGHTING,
  TAR_IGNORE, TRUE, MAG_AREAS, NULL);

  spello(SPELL_MAGIC_ARMOR, "magic armor", 45, 30, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS, "Your magic armor fades away.");

  spello(SPELL_ARCANE_ARMOR, "arcane armor", 75, 50, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_AFFECTS, "Your arcane armor fades away.");

  spello(SPELL_POWER_WORD_PAIN, "power word pain", 60, 45, 2, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_AFFECTS, NULL);

  spello(SPELL_POWER_WORD_STUN, "power word stun", 90, 75, 3, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_AFFECTS, NULL);

  spello(SPELL_POWER_WORD_KILL, "power word kill", 120, 100, 10, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT, TRUE, MAG_DAMAGE, NULL);

  /* hybrid_spell_mana() has what the imbue, rune and strike spells cost, but
   * shield_mana() what the rune of warding does. */
  spello(SPELL_IMBUE_FIRE, "imbue fire", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_MANUAL, NULL);

  spello(SPELL_IMBUE_ICE, "imbue ice", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_MANUAL, NULL);

  spello(SPELL_IMBUE_LIGHTNING, "imbue lightning", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_MANUAL, NULL);

  spello(SPELL_RUNE_WARDING, "rune of warding", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_MANUAL, "Your rune of warding fades.");

  spello(SPELL_RUNE_SPITE, "rune of spite", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_MANUAL, "Your rune of spite fades.");

  spello(SPELL_RUNE_HAVEN, "rune of haven", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_MANUAL, "Your rune of haven fades.");

  spello(SPELL_RUNE_SEALING, "rune of sealing", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_MANUAL, "Your rune of sealing fades.");

  spello(SPELL_HOLY_STRIKE, "holy strike", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_SELF_ONLY, FALSE, MAG_MANUAL, NULL);

  spello(SPELL_UNRAVEL, "unravel", 50, 35, 1, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT | TAR_NOT_SELF, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_MANABURN, "manaburn", 45, 30, 1, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT | TAR_NOT_SELF, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_DARKFIRE, "darkfire", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT | TAR_NOT_SELF, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_SUNLANCE, "sunlance", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT | TAR_NOT_SELF, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_MIND_THRUST, "mind thrust", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM | TAR_FIGHT_VICT | TAR_NOT_SELF, TRUE, MAG_DAMAGE, NULL);

  spello(SPELL_FORCE_WALL, "force wall", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM, FALSE, MAG_AFFECTS, "The air in front of you is only air again.");

  spello(SPELL_FIRST_LIGHT, "first light", 0, 0, 0, POS_FIGHTING,
  TAR_CHAR_ROOM, FALSE, MAG_MANUAL, NULL);

  /* NON-castable spells should appear below here. */

  /* you might want to name this one something more fitting to your theme -Welcor*/
  spello(SPELL_LESSER_ANTIDOTE, "lesser antidote", 0, 0, 0, POS_SITTING,
  TAR_CHAR_ROOM, FALSE, MAG_UNAFFECTS, NULL);

  spello(SPELL_FIRE_BREATH, "fire breath", 0, 0, 0, POS_FIGHTING,
  TAR_IGNORE, TRUE, 0, NULL);
  spello(SPELL_POISON_BREATH, "poison breath", 0, 0, 0, POS_FIGHTING,
  TAR_IGNORE, TRUE, 0, NULL);
  spello(SPELL_FROST_BREATH, "frost breath", 0, 0, 0, POS_FIGHTING,
  TAR_IGNORE, TRUE, 0, NULL);
  spello(SPELL_LIGHTNING_BREATH, "lightning breath", 0, 0, 0, POS_FIGHTING,
  TAR_IGNORE, TRUE, 0, NULL);

  spello(SPELL_DG_AFFECT, "Script-inflicted", 0, 0, 0, POS_SITTING,
  TAR_IGNORE, TRUE, 0, NULL);

  /* Declaration of skills - this actually doesn't do anything except set it up
   * so that immortals can use these skills by default.  The min level to use
   * the skill for other classes is set up in class.c. */
  skillo(SKILL_BACKSTAB, "backstab");
  skillo(SKILL_BASH, "bash");
  skillo(SKILL_HIDE, "hide");
  skillo(SKILL_KICK, "kick");
  skillo(SKILL_PICK_LOCK, "pick lock");
  skillo(SKILL_RESCUE, "rescue");
  skillo(SKILL_SNEAK, "sneak");
  skillo(SKILL_STEAL, "steal");
  skillo(SKILL_TRACK, "track");
  skillo(SKILL_WHIRLWIND, "whirlwind");
  skillo(SKILL_BANDAGE, "bandage");
  skillo(SKILL_MEDITATION, "meditation");
  skillo(SKILL_SECOND_ATTACK, "second attack");
  skillo(SKILL_THIRD_ATTACK, "third attack");
  skillo(SKILL_FOURTH_ATTACK, "fourth attack");
  skillo(SKILL_SLASHING, "slashing mastery");
  skillo(SKILL_PIERCING, "piercing mastery");
  skillo(SKILL_BLUDGEONING, "bludgeoning mastery");
  skillo(SKILL_CIRCLE, "circle");
  skillo(SKILL_SECOND_BACKSTAB, "second backstab");
  skillo(SKILL_EVADE, "evade");
  skillo(SKILL_SHIELD_BLOCK, "shield block");
  skillo(SKILL_PARRY, "parry");
  skillo(SKILL_DISARM, "disarm");
  skillo(SKILL_TREAT_POISON, "treat poison");
  skillo(SKILL_POISON_BLADE, "poison blade");
  skillo(SKILL_SCOUT, "scout");
  skillo(SKILL_SHARPEN_BLADE, "sharpen blade");
  skillo(SKILL_ARCANE_LORE, "arcane lore");
  skillo(SKILL_SCRIBE_SCROLL, "scribe scroll");
  skillo(SKILL_DODGE, "dodge");
  skillo(SKILL_ENHANCED_DAMAGE, "enhanced damage");
  skillo(SKILL_TAUNT, "taunt");
  skillo(SKILL_FEINT, "feint");
  skillo(SKILL_CLEAVE, "cleave");
  skillo(SKILL_COUNTER_ATTACK, "counter attack");
  skillo(SKILL_SECOND_WIND, "second wind");
  skillo(SKILL_EXECUTE, "execute");
  skillo(SKILL_DIRTY_TRICK, "dirty trick");
  skillo(SKILL_CRIPPLING_STRIKE, "crippling strike");
  skillo(SKILL_VANISH, "vanish");
  skillo(SKILL_TWO_WEAPON, "two-weapon fighting");
  skillo(SKILL_ARCANE_FOCUS, "arcane focus");
  skillo(SKILL_TURN_UNDEAD, "turn undead");
  skillo(SKILL_DISCHARGE, "discharge");
  skillo(SKILL_SHATTER, "shatter");

  /* Powers of the remort classes, which nobody practices. */
  skillo(SKILL_HARROW, "harrow");
  skillo(SKILL_HALLOW, "hallow");
  skillo(SKILL_FINAL_REST, "final rest");
  skillo(SKILL_VERDICT, "verdict");
  skillo(SKILL_DAYLIGHT, "daylight");
  skillo(SKILL_DAYBREAK, "daybreak");
  skillo(SKILL_DEBT, "debt");
  skillo(SKILL_DARK_PALM, "dark palm");
  skillo(SKILL_LIGHT_PALM, "light palm");
}


/**************************************************************************
*  File: magic.c                                           Part of tbaMUD *
*  Usage: Low-level functions for magic; spell template code.             *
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
#include "comm.h"
#include "spells.h"
#include "handler.h"
#include "db.h"
#include "interpreter.h"
#include "constants.h"
#include "dg_scripts.h"
#include "class.h"
#include "fight.h"
#include "mud_event.h"
#include "quest.h"
#include "d20.h"
#include "feats.h"
#include "race.h"
#include "shop.h"
#include "mail.h"
#include "spec_procs.h"


/* local file scope function prototypes */
static int mag_materials(struct char_data *ch, IDXTYPE item0, IDXTYPE item1, IDXTYPE item2, int extract, int verbose);
static void perform_mag_groups(int level, struct char_data *ch, struct char_data *tch, int spellnum, int savetype);
static int divided_damage(int level, struct char_data *ch, struct char_data *victim,
    int spellnum, int savetype, int divisor);


/* Which saving throw resists a spell. The SRD names one for each spell; these
 * are the stock spells that allow one. */
int spell_save_type(int spellnum)
{
  switch (spellnum) {
  case SPELL_BURNING_HANDS:
  case SPELL_CALL_LIGHTNING:
  case SPELL_CHAIN_LIGHTNING:
  case SPELL_EARTHQUAKE:
  case SPELL_FIREBALL:
  case SPELL_LIGHTNING_BOLT:
    return SAVE_REF;
  case SPELL_BLINDNESS:
  case SPELL_CHILL_TOUCH:
  case SPELL_ENERGY_DRAIN:
  case SPELL_POISON:
  case SPELL_SHOCKING_GRASP:
    return SAVE_FORT;
  default:
    return SAVE_WILL;
  }
}

/* affect_update: called from comm.c (causes spells to wear off) */
void affect_update(void)
{
  struct affected_type *af, *next;
  struct char_data *i;

  for (i = character_list; i; i = i->next)
    for (af = i->affected; af; af = next) {
      next = af->next;
      if (af->duration >= 1)
	af->duration--;
      else if (af->duration == -1)	/* No action */
	;
      else {
	if ((af->spell > 0 && af->spell <= MAX_SPELLS) || af->spell == SPELL_POTION_POISON)
	  if (!af->next || (af->next->spell != af->spell) ||
	      (af->next->duration > 0))
	    if (spell_info[af->spell].wear_off_msg)
	      send_to_char(i, "%s\r\n", spell_info[af->spell].wear_off_msg);
	affect_remove(i, af);
      }
    }
}

/* Checks for up to 3 vnums (spell reagents) in the player's inventory. If
 * multiple vnums are passed in, the function ANDs the items together as
 * requirements (ie. if one or more are missing, the spell will not fail).
 * @param ch The caster of the spell.
 * @param item0 The first required item of the spell, NOTHING if not required.
 * @param item1 The second required item of the spell, NOTHING if not required.
 * @param item2 The third required item of the spell, NOTHING if not required.
 * @param extract TRUE if mag_materials should consume (destroy) the items in
 * the players inventory, FALSE if not. Items will only be removed on a
 * successful cast.
 * @param verbose TRUE to provide some generic failure or success messages,
 * FALSE to send no in game messages from this function.
 * @retval int TRUE if ch has all materials to cast the spell, FALSE if not.
 */
static int mag_materials(struct char_data *ch, IDXTYPE item0,
    IDXTYPE item1, IDXTYPE item2, int extract, int verbose)
{
  /* Begin Local variable definitions. */
  /*------------------------------------------------------------------------*/
  /* Used for object searches. */
  struct obj_data *tobj = NULL;
  /* Points to found reagents. */
  struct obj_data *obj0 = NULL, *obj1 = NULL, *obj2 = NULL;
  /*------------------------------------------------------------------------*/
  /* End Local variable definitions. */

  /* Begin success checks. Checks must pass to signal a success. */
  /*------------------------------------------------------------------------*/
  /* Check for the objects in the players inventory. */
  for (tobj = ch->carrying; tobj; tobj = tobj->next_content)
  {
    if ((item0 != NOTHING) && (GET_OBJ_VNUM(tobj) == item0))
    {
      obj0 = tobj;
      item0 = NOTHING;
    }
    else if ((item1 != NOTHING) && (GET_OBJ_VNUM(tobj) == item1))
    {
      obj1 = tobj;
      item1 = NOTHING;
    }
    else if ((item2 != NOTHING) && (GET_OBJ_VNUM(tobj) == item2))
    {
      obj2 = tobj;
      item2 = NOTHING;
    }
  }

  /* If we needed items, but didn't find all of them, then the spell is a
   * failure. */
  if ((item0 != NOTHING) || (item1 != NOTHING) || (item2 != NOTHING))
  {
    /* Generic spell failure messages. */
    if (verbose)
    {
      switch (rand_number(0, 2))
      {
      case 0:
        send_to_char(ch, "A wart sprouts on your nose.\r\n");
        break;
      case 1:
        send_to_char(ch, "Your hair falls out in clumps.\r\n");
        break;
      case 2:
        send_to_char(ch, "A huge corn develops on your big toe.\r\n");
        break;
      }
    }
    /* Return fales, the material check has failed. */
    return (FALSE);
  }
  /*------------------------------------------------------------------------*/
  /* End success checks. */

  /* From here on, ch has all required materials in their inventory and the
   * material check will return a success. */

  /* Begin Material Processing. */
  /*------------------------------------------------------------------------*/
  /* Extract (destroy) the materials, if so called for. */
  if (extract)
  {
    if (obj0 != NULL)
      extract_obj(obj0);
    if (obj1 != NULL)
      extract_obj(obj1);
    if (obj2 != NULL)
      extract_obj(obj2);
    /* Generic success messages that signals extracted objects. */
    if (verbose)
    {
      send_to_char(ch, "A puff of smoke rises from your pack.\r\n");
      act("A puff of smoke rises from $n's pack.", TRUE, ch, NULL, NULL, TO_ROOM);
    }
  }

  /* Don't extract the objects, but signal materials successfully found. */
  if(!extract && verbose)
  {
    send_to_char(ch, "Your pack rumbles.\r\n");
    act("Something rumbles in $n's pack.", TRUE, ch, NULL, NULL, TO_ROOM);
  }
  /*------------------------------------------------------------------------*/
  /* End Material Processing. */

  /* Signal to calling function that the materials were successfully found
   * and processed. */
  return (TRUE);
}


/* The metamagic on a spell: a player's own while it is being cast, and never a
 * monster's. */
int spell_meta(struct char_data *ch)
{
  return IS_NPC(ch) ? META_NONE : casting_meta;
}

/* What is left of dam for victim after a saving throw. A save halves it or
 * stops it altogether, and a rogue may do better than that. */
int save_for_damage(struct char_data *victim, int dam, int save, int dc, int spellnum, bool half)
{
  bool evades = (save == SAVE_REF && half && AWAKE(victim));

  if (saving_throw_vs(victim, save, dc, spellnum)) {
    if (!half || (evades && has_feat(victim, FEAT_EVASION)))
      return 0;
    return dam / 2;
  }

  return (evades && has_feat(victim, FEAT_IMPROVED_EVASION)) ? dam / 2 : dam;
}

/* Negative levels: each takes 1 from attacks and saving throws until it wears
 * off. The 5 hit points it is also worth are ordinary damage. */
static void negative_levels(struct char_data *victim, int count, int duration)
{
  static const int where[] = { APPLY_HITROLL, APPLY_SAVE_FORT, APPLY_SAVE_REF, APPLY_SAVE_WILL };
  struct affected_type af;
  size_t i;

  for (i = 0; i < sizeof(where) / sizeof(*where); i++) {
    new_affect(&af);
    af.spell = SPELL_ENERGY_DRAIN;
    af.location = where[i];
    af.modifier = -count;
    af.duration = duration;
    affect_join(victim, &af, FALSE, FALSE, TRUE, FALSE);
  }
  send_to_char(victim, "You feel your life drain away.\r\n");
}

/* Every spell that does damage comes through here.  This calculates the amount
 * of damage, adds in any modifiers, determines what the saves are, tests for
 * save and calls damage(). -1 = dead, otherwise the amount of damage done.
 *
 * The dice are the SRD's, by the caster's SRD level. Which spells allow a save
 * is the SRD's too: savetype is only used by those that do. */
int mag_damage(int level, struct char_data *ch, struct char_data *victim,
		     int spellnum, int savetype)
{
  return divided_damage(level, ch, victim, spellnum, savetype, 1);
}

/* mag_damage(), for a victim who only takes one part in divisor of it. */
static int divided_damage(int level, struct char_data *ch, struct char_data *victim,
    int spellnum, int savetype, int divisor)
{
  int dam = 0, e = effective_level(level), meta, num, i;
  bool save = TRUE;

  if (victim == NULL || ch == NULL)
    return (0);
  meta = spell_meta(ch);

  switch (spellnum) {
    /* Mostly mages */
  case SPELL_MAGIC_MISSILE:
    /* Another missile every second level. They never miss. The SRD starts with
     * one, but its wizards do not fight their first dozen monsters alone. */
    num = MIN(5, 1 + (e + 1) / 2);
    dam = meta_apply_dice(meta, num, 4, num);
    save = FALSE;
    break;
  case SPELL_CHILL_TOUCH:	/* chill touch also has an affect */
    dam = meta_apply_dice(meta, MIN(5, 1 + (e + 1) / 2), 6, 0);
    save = FALSE;
    break;
  case SPELL_BURNING_HANDS:
    dam = meta_apply_dice(meta, MIN(5, e + 2), 4, 0);
    break;
  case SPELL_SHOCKING_GRASP:
    dam = meta_apply_dice(meta, MIN(5, e + 1), 6, 0);
    save = FALSE;
    break;
  case SPELL_LIGHTNING_BOLT:
  case SPELL_FIREBALL:
    dam = meta_apply_dice(meta, MIN(10, e), 6, 0);
    break;
  case SPELL_CHAIN_LIGHTNING:
    dam = meta_apply_dice(meta, MIN(15, e), 6, 0);
    break;

    /* Mostly clerics */
  case SPELL_DISPEL_EVIL:
    dam = meta_apply_dice(meta, MAX(1, MIN(5, e / 2)), 8, 0);
    if (IS_EVIL(ch)) {
      victim = ch;
      dam = GET_HIT(ch) - 1;
    } else if (IS_GOOD(victim)) {
      act("The gods protect $N.", FALSE, ch, 0, victim, TO_CHAR);
      return (0);
    }
    break;
  case SPELL_DISPEL_GOOD:
    dam = meta_apply_dice(meta, MAX(1, MIN(5, e / 2)), 8, 0);
    if (IS_GOOD(ch)) {
      victim = ch;
      dam = GET_HIT(ch) - 1;
    } else if (IS_EVIL(victim)) {
      act("The gods protect $N.", FALSE, ch, 0, victim, TO_CHAR);
      return (0);
    }
    break;

  case SPELL_SEARING_LIGHT:
    /* A ranged touch, so armor is no help against it. */
    if (ranged_touch(ch, victim))
      dam = meta_apply_dice(meta, MAX(1, MIN(5, e / 2)), 8, 0);
    save = FALSE;
    break;

  case SPELL_CALL_LIGHTNING:
    /* The SRD's bolts come one a round, and more with level. Here they come
     * at once, and are stronger under a stormy sky. */
    for (i = 0; i < 1 + e / 4; i++)
      dam += meta_apply_dice(meta, 3,
          (OUTSIDE(ch) && weather_info.sky >= SKY_RAINING) ? 10 : 6, 0);
    break;

  case SPELL_HARM:
    dam = MIN(70, 4 * e);
    dam = save_for_damage(victim, dam, savetype, spell_save_dc(ch, level), spellnum, TRUE);
    /* Harm alone never kills. */
    dam = MAX(0, MIN(dam, GET_HIT(victim) - 1));
    save = FALSE;
    break;

  case SPELL_ENERGY_DRAIN:
    /* The undead have no life to lose. */
    num = is_race(victim, RACE_VAMPIRE) ? 0 : meta_apply_dice(meta, 1, 4, 0);
    if (num)
      negative_levels(victim, num, 12);
    dam = 5 * num;
    save = FALSE;
    break;

    /* Area spells */
  case SPELL_EARTHQUAKE:
    dam = meta_apply_dice(meta, MIN(8, e), 6, 0);
    break;

  } /* switch(spellnum) */

  if (save)
    dam = save_for_damage(victim, dam, savetype, spell_save_dc(ch, level), spellnum, TRUE);

  /* and finally, inflict the damage */
  return (damage(ch, victim, dam / divisor, spellnum));
}

/* Is tch someone that a spell filling the room from ch would strike? */
bool area_target(struct char_data *ch, struct char_data *tch)
{
  if (tch == ch || DEAD(tch))
    return FALSE;
  if (!IS_NPC(tch) && GET_LEVEL(tch) >= LVL_IMMORT)
    return FALSE;
  /* If no pk on this mud, other players are safe. */
  if ((CONFIG_PK_SETTING == CONFIG_PK_OFF) && !IS_NPC(ch) && !IS_NPC(tch))
    return FALSE;
  /* So are pets, and the rest of the group. */
  if (!IS_NPC(ch) && IS_NPC(tch) && AFF_FLAGGED(tch, AFF_CHARM))
    return FALSE;
  if (!IS_NPC(tch) && GROUP(tch) && GROUP(ch) == GROUP(tch))
    return FALSE;

  return TRUE;
}

/* Spells that a player sets off in the whole room, with no one to aim at. */
bool fills_room(int spellnum)
{
  return spellnum == SPELL_FIREBALL || spellnum == SPELL_CHAIN_LIGHTNING;
}

/* Is tch fighting ch, or anyone in ch's group? */
static bool fights_side_of(struct char_data *tch, struct char_data *ch)
{
  struct char_data *foe = FIGHTING(tch);

  return foe && (foe == ch || (GROUP(ch) && GROUP(foe) == GROUP(ch)));
}

/* Mobs that players need: shopkeepers, guildmasters and the like. */
static bool is_service_mob(struct char_data *mob)
{
  SPECIAL(*func) = GET_MOB_SPEC(mob);

  return func && (func == shop_keeper || func == guild || func == questmaster ||
      func == postmaster || func == receptionist || func == cryogenicist);
}

/* Does a spell that fills the room strike tch? It strikes every mob that can
 * be attacked, whether or not it was fighting, but no player, ever. Mobs that
 * offer a service and those that ch cannot see are left out of it, unless they
 * have joined the fight. */
static bool fill_target(struct char_data *ch, struct char_data *tch)
{
  if (!IS_NPC(tch) || !area_target(ch, tch) || MOB_FLAGGED(tch, MOB_NOKILL))
    return FALSE;
  return FIGHTING(ch) == tch || fights_side_of(tch, ch) ||
      (CAN_SEE(ch, tch) && !is_service_mob(tch));
}

/* The flames of burning hands catch everyone else who is fighting the caster or
 * the caster's group. Called lightning finds two of them, for half as much. */
void splash_damage(int level, struct char_data *ch, struct char_data *victim, int spellnum, int savetype)
{
  struct char_data *tch, *next;
  bool bolts = (spellnum == SPELL_CALL_LIGHTNING);
  int left = 2;

  if (IS_NPC(ch) || (!bolts && spellnum != SPELL_BURNING_HANDS))
    return;

  for (tch = world[IN_ROOM(ch)].people; tch; tch = next) {
    next = tch->next_in_room;
    if (tch == victim || !area_target(ch, tch) || !fights_side_of(tch, ch))
      continue;
    if (bolts && (MOB_FLAGGED(tch, MOB_NOKILL) || left-- <= 0))
      continue;
    divided_damage(level, ch, tch, spellnum, savetype, bolts ? 2 : 1);
    if (DEAD(ch))
      return;
  }
}

/* Spells and powers that no one would put on a friend. */
static bool is_harmful(int spellnum)
{
  return spell_info[spellnum].violent || spellnum == SPELL_BLINDNESS || spellnum == SPELL_POISON;
}

/* Try to end the spells and powers on victim: whatever harms ch, their group or
 * their pets, and whatever helps anyone else. TRUE if anything ended. Nobody
 * remembers who cast a spell, so it resists as if victim had. */
bool dispel_affects(struct char_data *ch, struct char_data *victim, int level, int bonus)
{
  struct affected_type *af;
  bool friendly, found = FALSE;
  int spells[MAX_AFFECT], count = 0, i;

  if (!victim)
    return FALSE;
  friendly = (victim == ch || victim->master == ch ||
              (GROUP(ch) && GROUP(victim) == GROUP(ch)));

  for (af = victim->affected; af && count < MAX_AFFECT; af = af->next) {
    if (af->spell < 1 || af->spell > MAX_SPELLS || is_harmful(af->spell) != friendly)
      continue;
    for (i = 0; i < count && spells[i] != af->spell; i++);
    if (i == count)
      spells[count++] = af->spell;
  }

  for (i = 0; i < count; i++) {
    if (roll_d20() + MIN(10, effective_level(level)) + bonus < 11 + effective_level(GET_LEVEL(victim)))
      continue;
    found = TRUE;
    if (spell_info[spells[i]].wear_off_msg)
      send_to_char(victim, "%s\r\n", spell_info[spells[i]].wear_off_msg);
    if (victim != ch)
      send_to_char(ch, "You end the %s on %s.\r\n", skill_name(spells[i]), PERS(victim, ch));
    affect_from_char(victim, spells[i]);
  }
  if (!found)
    send_to_char(ch, "%s", CONFIG_NOEFFECT);

  return found;
}

/* Every spell that does an affect comes through here.  This determines the
 * effect, whether it is added or replacement, whether it is legal or not, etc.
 * affect_join(vict, aff, add_dur, avg_dur, add_mod, avg_mod) */
#define MAX_SPELL_AFFECTS 5	/* change if more needed */

void mag_affects(int level, struct char_data *ch, struct char_data *victim,
		      int spellnum, int savetype)
{
  struct affected_type af[MAX_SPELL_AFFECTS];
  bool accum_affect = FALSE, accum_duration = FALSE;
  const char *to_vict = NULL, *to_room = NULL;
  int i, j, e = effective_level(level);


  if (victim == NULL || ch == NULL)
    return;

  for (i = 0; i < MAX_SPELL_AFFECTS; i++) {
    new_affect(&(af[i]));
    af[i].spell = spellnum;
  }

  switch (spellnum) {

  case SPELL_CHILL_TOUCH:
    af[0].location = APPLY_STR;
    if (saving_throw_vs(victim, savetype, spell_save_dc(ch, level), spellnum))
      af[0].duration = 1;
    else
      af[0].duration = 4;
    af[0].modifier = -1;
    accum_duration = TRUE;
    to_vict = "You feel your strength wither!";
    break;

  case SPELL_ARMOR:
    af[0].location = APPLY_AC;
    /* The SRD's shield of faith. */
    af[0].modifier = MIN(5, 2 + e / 6);
    af[0].duration = 24;
    accum_duration = TRUE;
    to_vict = "You feel someone protecting you.";
    break;

  case SPELL_BARKSKIN:
    /* The SRD's enhancement to natural armor. */
    af[0].location = APPLY_AC_NATURAL;
    af[0].modifier = MAX(2, MIN(5, 2 + (e - 3) / 3));
    af[0].duration = 24;
    accum_duration = TRUE;
    to_vict = "Your skin turns as tough as bark.";
    to_room = "$n's skin turns as tough as bark.";
    break;

  case SPELL_BLESS:
    af[0].location = APPLY_HITROLL;
    af[0].modifier = 1;
    af[0].duration = 6;

    af[1].location = APPLY_SAVE_WILL;
    af[1].modifier = 1;
    af[1].duration = 6;

    accum_duration = TRUE;
    to_vict = "You feel righteous.";
    break;

  case SPELL_BLINDNESS:
    if (MOB_FLAGGED(victim, MOB_NOBLIND) || (!IS_NPC(victim) && GET_LEVEL(victim) >= LVL_IMMORT) || saving_throw_vs(victim, savetype, spell_save_dc(ch, level), spellnum)) {
      send_to_char(ch, "You fail.\r\n");
      return;
    }

    af[0].location = APPLY_HITROLL;
    af[0].modifier = -4;
    af[0].duration = 2;
    SET_BIT_AR(af[0].bitvector, AFF_BLIND);

    af[1].location = APPLY_AC;
    af[1].modifier = -4;
    af[1].duration = 2;
    SET_BIT_AR(af[1].bitvector, AFF_BLIND);

    to_room = "$n seems to be blinded!";
    to_vict = "You have been blinded!";
    break;

  case SPELL_COLOR_SPRAY:
    /* The weaker the mind, the longer it is dazzled. */
    if (MOB_FLAGGED(victim, MOB_NOBLIND) ||
        saving_throw_vs(victim, savetype, spell_save_dc(ch, level), spellnum)) {
      act("$N looks away in time.", FALSE, ch, 0, victim, TO_CHAR);
      return;
    }
    if (effective_level(GET_LEVEL(victim)) <= 4) {
      af[0].location = APPLY_HITROLL;
      af[0].modifier = -4;
      af[0].duration = 1;
      SET_BIT_AR(af[0].bitvector, AFF_BLIND);
      af[1].location = APPLY_AC;
      af[1].modifier = -4;
      af[1].duration = 1;
      SET_BIT_AR(af[1].bitvector, AFF_BLIND);
    }
    stun_char(victim, effective_level(GET_LEVEL(victim)) <= 2 ? dice(2, 4) :
        effective_level(GET_LEVEL(victim)) <= 4 ? dice(1, 4) : 1);
    accum_duration = TRUE;
    to_vict = "A burst of colors sends you reeling!";
    to_room = "$n reels, dazzled by a burst of colors.";
    break;

  case SPELL_CURSE:
    if (saving_throw_vs(victim, savetype, spell_save_dc(ch, level), spellnum)) {
      send_to_char(ch, "%s", CONFIG_NOEFFECT);
      return;
    }

    af[0].location = APPLY_HITROLL;
    af[0].duration = 1 + (GET_LEVEL(ch) / 2);
    af[0].modifier = -4;
    SET_BIT_AR(af[0].bitvector, AFF_CURSE);

    for (i = SAVE_FORT; i <= SAVE_WILL; i++) {
      af[1 + i].location = APPLY_SAVE_FORT + i;
      af[1 + i].duration = 1 + (GET_LEVEL(ch) / 2);
      af[1 + i].modifier = -4;
      SET_BIT_AR(af[1 + i].bitvector, AFF_CURSE);
    }

    accum_duration = TRUE;
    to_room = "$n briefly glows red!";
    to_vict = "You feel very uncomfortable.";
    break;

  case SPELL_DETECT_ALIGN:
    af[0].duration = 12 + level;
    SET_BIT_AR(af[0].bitvector, AFF_DETECT_ALIGN);
    accum_duration = TRUE;
    to_vict = "Your eyes tingle.";
    break;

  case SPELL_DETECT_INVIS:
    af[0].duration = 12 + level;
    SET_BIT_AR(af[0].bitvector, AFF_DETECT_INVIS);
    accum_duration = TRUE;
    to_vict = "Your eyes tingle.";
    break;

  case SPELL_DETECT_MAGIC:
    af[0].duration = 12 + level;
    SET_BIT_AR(af[0].bitvector, AFF_DETECT_MAGIC);
    accum_duration = TRUE;
    to_vict = "Your eyes tingle.";
    break;

  case SPELL_FLY:
    af[0].duration = 24;
    SET_BIT_AR(af[0].bitvector, AFF_FLYING);
    accum_duration = TRUE;
    to_vict = "You float above the ground.";
    break;

  case SPELL_INFRAVISION:
    af[0].duration = 12 + level;
    SET_BIT_AR(af[0].bitvector, AFF_INFRAVISION);
    accum_duration = TRUE;
    to_vict = "Your eyes glow red.";
    to_room = "$n's eyes glow red.";
    break;

  case SPELL_INVISIBLE:
    if (!victim)
      victim = ch;

    af[0].duration = 12 + (GET_LEVEL(ch) / 4);
    af[0].modifier = 4;
    af[0].location = APPLY_AC;
    SET_BIT_AR(af[0].bitvector, AFF_INVISIBLE);
    accum_duration = TRUE;
    to_vict = "You vanish.";
    to_room = "$n slowly fades out of existence.";
    break;

  case SPELL_POISON:
    if (immune_to_poison(victim) || saving_throw_vs(victim, savetype, spell_save_dc(ch, level), spellnum)) {
      send_to_char(ch, "%s", CONFIG_NOEFFECT);
      return;
    }

    af[0].location = APPLY_STR;
    af[0].duration = GET_LEVEL(ch);
    af[0].modifier = -2;
    SET_BIT_AR(af[0].bitvector, AFF_POISON);
    to_vict = "You feel very sick.";
    to_room = "$n gets violently ill!";
    break;

  case SPELL_PROT_FROM_EVIL:
    af[0].duration = 24;
    af[0].location = APPLY_AC;
    af[0].modifier = 2;
    SET_BIT_AR(af[0].bitvector, AFF_PROTECT_EVIL);
    for (i = SAVE_FORT; i <= SAVE_WILL; i++) {
      af[1 + i].duration = 24;
      af[1 + i].location = APPLY_SAVE_FORT + i;
      af[1 + i].modifier = 2;
      SET_BIT_AR(af[1 + i].bitvector, AFF_PROTECT_EVIL);
    }
    accum_duration = TRUE;
    to_vict = "You feel invulnerable!";
    break;

  case SPELL_RENEWAL:
    /* It is hit_gain() that looks for this. A second casting starts the time
     * again instead of adding to it. */
    affect_from_char(victim, spellnum);
    af[0].duration = 8;
    affect_to_char(victim, af);
    to_vict = "A gentle warmth settles on you. Your wounds will close faster while you rest.";
    to_room = "A gentle warmth settles on $n.";
    accum_duration = TRUE;
    break;

  case SPELL_SANCTUARY:
    af[0].duration = 4;
    SET_BIT_AR(af[0].bitvector, AFF_SANCTUARY);

    accum_duration = TRUE;
    to_vict = "A white aura momentarily surrounds you.";
    to_room = "$n is surrounded by a white aura.";
    break;

  case SPELL_SLEEP:
    if ((CONFIG_PK_SETTING == CONFIG_PK_OFF) && !IS_NPC(ch) && !IS_NPC(victim))
      return;
    if (MOB_FLAGGED(victim, MOB_NOSLEEP) || race_resists_sleep(victim)) {
      act("$N does not even yawn.", FALSE, ch, 0, victim, TO_CHAR);
      return;
    }
    if (saving_throw_vs(victim, savetype, spell_save_dc(ch, level), spellnum))
      return;

    af[0].duration = 4 + (GET_LEVEL(ch) / 4);
    SET_BIT_AR(af[0].bitvector, AFF_SLEEP);

    if (GET_POS(victim) > POS_SLEEPING) {
      send_to_char(victim, "You feel very sleepy...  Zzzz......\r\n");
      act("$n goes to sleep.", TRUE, victim, 0, 0, TO_ROOM);
      GET_POS(victim) = POS_SLEEPING;
    }
    break;

  case SPELL_STRENGTH:
    af[0].location = APPLY_STR;
    af[0].duration = (GET_LEVEL(ch) / 2) + 4;
    af[0].modifier = 4;
    accum_duration = TRUE;
    to_vict = "You feel stronger!";
    break;

  case SPELL_SENSE_LIFE:
    to_vict = "Your feel your awareness improve.";
    af[0].duration = GET_LEVEL(ch);
    SET_BIT_AR(af[0].bitvector, AFF_SENSE_LIFE);
    accum_duration = TRUE;
    break;

  case SPELL_WATERWALK:
    af[0].duration = 24;
    SET_BIT_AR(af[0].bitvector, AFF_WATERWALK);
    accum_duration = TRUE;
    to_vict = "You feel webbing between your toes.";
    break;
  }

  if (spell_meta(ch) == META_EXTEND)
    for (i = 0; i < MAX_SPELL_AFFECTS; i++)
      af[i].duration *= 2;

  /* If this is a mob that has this affect set in its mob file, do not perform
   * the affect.  This prevents people from un-sancting mobs by sancting them
   * and waiting for it to fade, for example. */
  if (IS_NPC(victim) && !affected_by_spell(victim, spellnum)) {
    for (i = 0; i < MAX_SPELL_AFFECTS; i++) {
      for (j=1; j<NUM_AFF_FLAGS; j++) {
        if (IS_SET_AR(af[i].bitvector, j) && AFF_FLAGGED(victim, j)) {
          send_to_char(ch, "%s", CONFIG_NOEFFECT);
          return;
        }
      }
    }
  }

  /* If the victim is already affected by this spell, and the spell does not
   * have an accumulative effect, then fail the spell. */
  if (affected_by_spell(victim,spellnum) && !(accum_duration||accum_affect)) {
    send_to_char(ch, "%s", CONFIG_NOEFFECT);
    return;
  }

  for (i = 0; i < MAX_SPELL_AFFECTS; i++)
    if (af[i].bitvector[0] || af[i].bitvector[1] ||
        af[i].bitvector[2] || af[i].bitvector[3] ||
        (af[i].location != APPLY_NONE))
      affect_join(victim, af+i, accum_duration, FALSE, accum_affect, FALSE);

  if (to_vict != NULL)
    act(to_vict, FALSE, victim, 0, ch, TO_CHAR);
  if (to_room != NULL)
    act(to_room, TRUE, victim, 0, ch, TO_ROOM);
}

/* This function is used to provide services to mag_groups.  This function is
 * the one you should change to add new group spells. */
static void perform_mag_groups(int level, struct char_data *ch,
			struct char_data *tch, int spellnum, int savetype)
{
  switch (spellnum) {
    case SPELL_GROUP_HEAL:
    mag_points(level, ch, tch, SPELL_HEAL, savetype);
    break;
  case SPELL_GROUP_ARMOR:
    mag_affects(level, ch, tch, SPELL_ARMOR, savetype);
    break;
  case SPELL_GROUP_RECALL:
    spell_recall(level, ch, tch, NULL);
    break;
  }
}

/* Every spell that affects the group should run through here perform_mag_groups
 * contains the switch statement to send us to the right magic. Group spells
 * affect everyone grouped with the caster who is in the room, caster last. To
 * add new group spells, you shouldn't have to change anything in mag_groups.
 * Just add a new case to perform_mag_groups. */
void mag_groups(int level, struct char_data *ch, int spellnum, int savetype)
{
  struct iterator_data iterator;
  struct char_data *tch;

  if (ch == NULL)
    return;

  if (!GROUP(ch))
    return;
    
  for (tch = merge_iterator(&iterator, GROUP(ch)->members); tch; tch = next_in_list(&iterator)) {
    if (IN_ROOM(tch) != IN_ROOM(ch))
      continue;
    if (tch == ch)
      continue;
    perform_mag_groups(level, ch, tch, spellnum, savetype);
  }
  remove_iterator(&iterator);
  perform_mag_groups(level, ch, ch, spellnum, savetype);
}


/* Mass spells affect every creature in the room except the caster. No spells
 * of this class currently implemented. */
void mag_masses(int level, struct char_data *ch, int spellnum, int savetype)
{
  struct char_data *tch, *tch_next;

  for (tch = world[IN_ROOM(ch)].people; tch; tch = tch_next) {
    tch_next = tch->next_in_room;
    if (tch == ch)
      continue;

    switch (spellnum) {
    }
  }
}

/* Every spell that affects an area (room) runs through here.  These are
 * generally offensive spells.  This calls mag_damage to do the actual damage.
 * All spells listed here must also have a case in mag_damage() in order for
 * them to work. Area spells have limited targets within the room. */
void mag_areas(int level, struct char_data *ch, int spellnum, int savetype)
{
  struct char_data *tch, *next_tch;
  const char *to_char = NULL, *to_room = NULL;

  if (ch == NULL)
    return;

  /* to add spells just add the message here plus an entry in mag_damage for
   * the damaging part of the spell.   */
  switch (spellnum) {
  case SPELL_EARTHQUAKE:
    to_char = "You gesture and the earth begins to shake all around you!";
    to_room ="$n gracefully gestures and the earth begins to shake violently!";
    break;
  case SPELL_FIREBALL:
    to_char = "You hurl a ball of fire, and it bursts across the room!";
    to_room = "$n hurls a ball of fire, and it bursts across the room!";
    break;
  case SPELL_CHAIN_LIGHTNING:
    to_char = "Lightning leaps from your hand, and from one victim to the next!";
    to_room = "Lightning leaps from $n's hand, and from one victim to the next!";
    break;
  case SPELL_COLOR_SPRAY:
    to_char = "Colors burst from your open hand!";
    to_room = "Colors burst from $n's open hand!";
    break;
  }

  begin_rescue_action();
  if (to_char != NULL)
    act(to_char, FALSE, ch, 0, 0, TO_CHAR);
  if (to_room != NULL)
    act(to_room, FALSE, ch, 0, 0, TO_ROOM);


  for (tch = world[IN_ROOM(ch)].people; tch; tch = next_tch) {
    next_tch = tch->next_in_room;

    if (!(fills_room(spellnum) ? fill_target(ch, tch) : area_target(ch, tch)))
      continue;
    if ((spellnum == SPELL_EARTHQUAKE) && AFF_FLAGGED(tch, AFF_FLYING))
      continue;
    if (spellnum == SPELL_COLOR_SPRAY) {
      if (IS_NPC(ch) && FIGHTING(ch) != tch && FIGHTING(tch) != ch)
        continue;
      if (!FIGHTING(tch) && AWAKE(tch) && pk_allowed(ch, tch))
        set_fighting(tch, ch);
      mag_affects(level, ch, tch, spellnum, savetype);
      continue;
    }
    /* Doesn't matter if they die here so we don't check. -gg 6/24/98 */
    mag_damage(level, ch, tch, spellnum, savetype);
    if (DEAD(ch))
      break;
  }
  end_rescue_action();
}

/*----------------------------------------------------------------------------*/
/* Begin Magic Summoning - Generic Routines and Local Globals */
/*----------------------------------------------------------------------------*/

/* Every spell which summons/gates/conjours a mob comes through here. */
/* These use act(), don't put the \r\n. */
static const char *mag_summon_msgs[] = {
  "\r\n",
  "$n makes a strange magical gesture; you feel a strong breeze!",
  "$n animates a corpse!",
  "$N appears from a cloud of thick blue smoke!",
  "$N appears from a cloud of thick green smoke!",
  "$N appears from a cloud of thick red smoke!",
  "$N disappears in a thick black cloud!"
  "As $n makes a strange magical gesture, you feel a strong breeze.",
  "As $n makes a strange magical gesture, you feel a searing heat.",
  "As $n makes a strange magical gesture, you feel a sudden chill.",
  "As $n makes a strange magical gesture, you feel the dust swirl.",
  "$n magically divides!",
  "$n animates a corpse!"
};

/* Keep the \r\n because these use send_to_char. */
static const char *mag_summon_fail_msgs[] = {
  "\r\n",
  "There are no such creatures.\r\n",
  "Uh oh...\r\n",
  "Oh dear.\r\n",
  "Gosh durnit!\r\n",
  "The elements resist!\r\n",
  "You failed.\r\n",
  "There is no corpse!\r\n"
};

/* Defines for Mag_Summons */
#define MOB_CLONE            10   /**< vnum for the clone mob. */
#define OBJ_CLONE            161  /**< vnum for clone material. */
#define MOB_ZOMBIE           11   /**< vnum for the zombie mob. */

void mag_summons(int level, struct char_data *ch, struct obj_data *obj,
		      int spellnum, int savetype)
{
  struct char_data *mob = NULL;
  struct obj_data *tobj, *next_obj;
  int pfail = 0, msg = 0, fmsg = 0, num = 1, handle_corpse = FALSE, i;
  mob_vnum mob_num;

  if (ch == NULL)
    return;

  switch (spellnum) {
  case SPELL_CLONE:
    msg = 10;
    fmsg = rand_number(2, 6);	/* Random fail message. */
    mob_num = MOB_CLONE;
    /*
     * We have designated the clone spell as the example for how to use the
     * mag_materials function.
     * In stock tbaMUD it checks to see if the character has item with
     * vnum 161 which is a set of sacrificial entrails. If we have the entrails
     * the spell will succeed,  and if not, the spell will fail 102% of the time
     * (prevents random success... see below).
     * The object is extracted and the generic cast messages are displayed.
     */
    if( !mag_materials(ch, OBJ_CLONE, NOTHING, NOTHING, TRUE, TRUE) )
      pfail = 102; /* No materials, spell fails. */
    else
      pfail = 0;	/* We have the entrails, spell is successfully cast. */
    break;

  case SPELL_ANIMATE_DEAD:
    if (obj == NULL || !IS_CORPSE(obj)) {
      act(mag_summon_fail_msgs[7], FALSE, ch, 0, 0, TO_CHAR);
      return;
    }
    handle_corpse = TRUE;
    msg = 11;
    fmsg = rand_number(2, 6);	/* Random fail message. */
    mob_num = MOB_ZOMBIE;
    pfail = 10;	/* 10% failure, should vary in the future. */
    break;

  default:
    return;
  }

  if (AFF_FLAGGED(ch, AFF_CHARM)) {
    send_to_char(ch, "You are too giddy to have any followers!\r\n");
    return;
  }
  if (rand_number(0, 101) < pfail) {
    send_to_char(ch, "%s", mag_summon_fail_msgs[fmsg]);
    return;
  }
  for (i = 0; i < num; i++) {
    if (!(mob = read_mobile(mob_num, VIRTUAL))) {
      send_to_char(ch, "You don't quite remember how to make that creature.\r\n");
      return;
    }
    char_to_room(mob, IN_ROOM(ch));
    IS_CARRYING_W(mob) = 0;
    IS_CARRYING_N(mob) = 0;
    SET_BIT_AR(AFF_FLAGS(mob), AFF_CHARM);
    if (spellnum == SPELL_CLONE) {
      /* Don't mess up the prototype; use new string copies. */
      mob->player.name = strdup(GET_NAME(ch));
      mob->player.short_descr = strdup(GET_NAME(ch));
    }
    act(mag_summon_msgs[msg], FALSE, ch, 0, mob, TO_ROOM);
    load_mtrigger(mob);
    add_follower(mob, ch);
    
    if (GROUP(ch) && GROUP_LEADER(GROUP(ch)) == ch)
      join_group(mob, GROUP(ch));    
  }
  if (handle_corpse) {
    for (tobj = obj->contains; tobj; tobj = next_obj) {
      next_obj = tobj->next_content;
      obj_from_obj(tobj);
      obj_to_char(tobj, mob);
    }
    extract_obj(obj);
  }
}

/* Clean up the defines used for mag_summons. */
#undef MOB_CLONE
#undef OBJ_CLONE
#undef MOB_ZOMBIE

/*----------------------------------------------------------------------------*/
/* End Magic Summoning - Generic Routines and Local Globals */
/*----------------------------------------------------------------------------*/


void mag_points(int level, struct char_data *ch, struct char_data *victim,
		     int spellnum, int savetype)
{
  int healing = 0, move = 0, old_position, e = effective_level(level);
  int meta = ch ? spell_meta(ch) : META_NONE;

  if (victim == NULL)
    return;

  switch (spellnum) {
  case SPELL_CURE_LIGHT:
    healing = meta_apply_dice(meta, 1, 8, MIN(5, e));
    send_to_char(victim, "You feel better.\r\n");
    break;
  case SPELL_CURE_CRITIC:
    healing = meta_apply_dice(meta, 4, 8, MIN(20, e));
    send_to_char(victim, "You feel a lot better!\r\n");
    break;
  case SPELL_HEAL:
    healing = 15 * e;
    send_to_char(victim, "A warm feeling floods your body.\r\n");
    break;
  case SPELL_RESTORE_MANA:
    GET_MANA(victim) = MAX(GET_MANA(victim), MIN(GET_MAX_MANA(victim), GET_MANA(victim) + RESTORED_MANA(level)));
    send_to_char(victim, "Your mind clears, and magic flows back into you.\r\n");
    return;
  }
  old_position = GET_POS(victim);
  GET_HIT(victim) = MAX(GET_HIT(victim), MIN(GET_MAX_HIT(victim), GET_HIT(victim) + healing));
  GET_MOVE(victim) = MIN(GET_MAX_MOVE(victim), GET_MOVE(victim) + move);
  update_pos(victim);
  /* Any healing at all stops the bleeding. */
  if (healing > 0) {
    stabilize(victim);
    check_rescue_on_recovery(ch, victim, old_position);
  }
}

void mag_unaffects(int level, struct char_data *ch, struct char_data *victim,
		        int spellnum, int type)
{
  int spell = 0, msg_not_affected = TRUE;
  const char *to_vict = NULL, *to_room = NULL;

  if (victim == NULL)
    return;

  switch (spellnum) {
  case SPELL_HEAL:
    /* Heal also restores health, so don't give the "no effect" message if the
     * target isn't afflicted by the 'blindness' spell. */
    msg_not_affected = FALSE;
    /* fall-through */
  case SPELL_CURE_BLIND:
    spell = SPELL_BLINDNESS;
    to_vict = "Your vision returns!";
    to_room = "There's a momentary gleam in $n's eyes.";
    break;
  case SPELL_REMOVE_POISON:
    if (affected_by_spell(victim, SPELL_POTION_POISON)) {
      affect_from_char(victim, SPELL_POTION_POISON);
      send_to_char(victim, "Your stomach settles.\r\n");
      msg_not_affected = FALSE;
    }
    spell = SPELL_POISON;
    to_vict = "A warm feeling runs through your body!";
    to_room = "$n looks better.";
    break;
  case SPELL_REMOVE_CURSE:
    spell = SPELL_CURSE;
    to_vict = "You don't feel so unlucky.";
    break;
  default:
    log("SYSERR: unknown spellnum %d passed to mag_unaffects.", spellnum);
    return;
  }

  if (!affected_by_spell(victim, spell)) {
    if (msg_not_affected)
      send_to_char(ch, "%s", CONFIG_NOEFFECT);
    return;
  }

  affect_from_char(victim, spell);
  if (to_vict != NULL)
    act(to_vict, FALSE, victim, 0, ch, TO_CHAR);
  if (to_room != NULL)
    act(to_room, TRUE, victim, 0, ch, TO_ROOM);
}

void mag_alter_objs(int level, struct char_data *ch, struct obj_data *obj,
		         int spellnum, int savetype)
{
  const char *to_char = NULL, *to_room = NULL;

  if (obj == NULL)
    return;

  switch (spellnum) {
    case SPELL_BLESS:
      if (!OBJ_FLAGGED(obj, ITEM_BLESS) &&
	  (GET_OBJ_WEIGHT(obj) <= 5 * GET_LEVEL(ch))) {
	SET_BIT_AR(GET_OBJ_EXTRA(obj), ITEM_BLESS);
	to_char = "$p glows briefly.";
      }
      break;
    case SPELL_CURSE:
      if (!OBJ_FLAGGED(obj, ITEM_NODROP)) {
	SET_BIT_AR(GET_OBJ_EXTRA(obj), ITEM_NODROP);
	if (GET_OBJ_TYPE(obj) == ITEM_WEAPON)
	  GET_OBJ_VAL(obj, 2)--;
	to_char = "$p briefly glows red.";
      }
      break;
    case SPELL_INVISIBLE:
      if (!OBJ_FLAGGED(obj, ITEM_NOINVIS) && !OBJ_FLAGGED(obj, ITEM_INVISIBLE)) {
        SET_BIT_AR(GET_OBJ_EXTRA(obj), ITEM_INVISIBLE);
        to_char = "$p vanishes.";
      }
      break;
    case SPELL_POISON:
      if (((GET_OBJ_TYPE(obj) == ITEM_DRINKCON) ||
         (GET_OBJ_TYPE(obj) == ITEM_FOUNTAIN) ||
         (GET_OBJ_TYPE(obj) == ITEM_FOOD)) && !GET_OBJ_VAL(obj, 3)) {
      GET_OBJ_VAL(obj, 3) = 1;
      to_char = "$p steams briefly.";
      }
      break;
    case SPELL_REMOVE_CURSE:
      if (OBJ_FLAGGED(obj, ITEM_NODROP)) {
        REMOVE_BIT_AR(GET_OBJ_EXTRA(obj), ITEM_NODROP);
        if (GET_OBJ_TYPE(obj) == ITEM_WEAPON)
          GET_OBJ_VAL(obj, 2)++;
        to_char = "$p briefly glows blue.";
      }
      break;
    case SPELL_REMOVE_POISON:
      if (((GET_OBJ_TYPE(obj) == ITEM_DRINKCON) ||
         (GET_OBJ_TYPE(obj) == ITEM_FOUNTAIN) ||
         (GET_OBJ_TYPE(obj) == ITEM_FOOD)) && GET_OBJ_VAL(obj, 3)) {
        GET_OBJ_VAL(obj, 3) = 0;
        to_char = "$p steams briefly.";
      }
      break;
  }

  if (to_char == NULL)
    send_to_char(ch, "%s", CONFIG_NOEFFECT);
  else
    act(to_char, TRUE, ch, obj, 0, TO_CHAR);

  if (to_room != NULL)
    act(to_room, TRUE, ch, obj, 0, TO_ROOM);
  else if (to_char != NULL)
    act(to_char, TRUE, ch, obj, 0, TO_ROOM);
}

void mag_creations(int level, struct char_data *ch, int spellnum)
{
  struct obj_data *tobj;
  obj_vnum z;

  if (ch == NULL)
    return;
  /* level = MAX(MIN(level, LVL_IMPL), 1); - Hm, not used. */

  switch (spellnum) {
  case SPELL_CREATE_FOOD:
    z = 10;
    break;
  default:
    send_to_char(ch, "Spell unimplemented, it would seem.\r\n");
    return;
  }

  if (!(tobj = read_object(z, VIRTUAL))) {
    send_to_char(ch, "I seem to have goofed.\r\n");
    log("SYSERR: spell_creations, spell %d, obj %d: obj not found",
	    spellnum, z);
    return;
  }
  obj_to_char(tobj, ch);
  act("$n creates $p.", FALSE, ch, tobj, 0, TO_ROOM);
  act("You create $p.", FALSE, ch, tobj, 0, TO_CHAR);
  load_otrigger(tobj);
}

void mag_rooms(int level, struct char_data *ch, int spellnum)
{
  room_rnum rnum;
  int duration = 0;
  bool failure = FALSE;
  event_id IdNum = eNULL;
  const char *msg = NULL;
  const char *room = NULL;
  
  rnum = IN_ROOM(ch);
  
  if (ROOM_FLAGGED(rnum, ROOM_NOMAGIC))
    failure = TRUE;
  
  switch (spellnum) {
    case SPELL_DARKNESS:
      IdNum = eSPL_DARKNESS;
      if (ROOM_FLAGGED(rnum, ROOM_DARK))
        failure = TRUE;
        
      duration = 5;
      SET_BIT_AR(ROOM_FLAGS(rnum), ROOM_DARK);
        
      msg = "You cast a shroud of darkness upon the area.";
      room = "$n casts a shroud of darkness upon this area.";
    break;
  
  }
  
  if (failure || IdNum == eNULL) {
    send_to_char(ch, "You failed!\r\n");
    return;
  }
  
  send_to_char(ch, "%s\r\n", msg);
  act(room, FALSE, ch, 0, 0, TO_ROOM);
  
  NEW_EVENT(eSPL_DARKNESS, &world[rnum], NULL, duration * SECS_PER_MUD_HOUR * PASSES_PER_SEC);
}

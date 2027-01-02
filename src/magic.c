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
#include "race.h"
#include "hybrid.h"
#include "caster.h"
#include "balance.h"
#include "fight.h"
#include "mud_event.h"
#include "quest.h"
#include "shop.h"


/* local file scope function prototypes */
static int mag_materials(struct char_data *ch, IDXTYPE item0, IDXTYPE item1, IDXTYPE item2, int extract, int verbose);
static void perform_mag_groups(int level, struct char_data *ch, struct char_data *tch, int spellnum, int savetype);


/* The saving throw that resists a spell, as in 3.5 where the spell allows one
 * there. */
int spell_save_type(int spellnum)
{
  switch (spellnum) {
  case SPELL_ENERGY_DRAIN:
  case SPELL_ICE_STORM:
  case SPELL_MAGIC_MISSILE:
  case SPELL_POWER_WORD_PAIN:
  case SPELL_POWER_WORD_STUN:
  case SPELL_POWER_WORD_KILL:
  case SPELL_SCORCHING_RAY:
  case SPELL_SHOCKING_GRASP:
  case SPELL_DARKFIRE:
  case SPELL_SUNLANCE:
    return SAVING_NONE;
  case SPELL_BURNING_HANDS:
  case SPELL_CALL_LIGHTNING:
  case SPELL_CHAIN_LIGHTNING:
  case SPELL_EARTHQUAKE:
  case SPELL_FIREBALL:
  case SPELL_FLAME_STRIKE:
  case SPELL_LIGHTNING_BOLT:
  case SPELL_FIRE_BREATH:
  case SPELL_LIGHTNING_BREATH:
    return SAVING_REFLEX;
  case SPELL_BLINDNESS:
  case SPELL_CHILL_TOUCH:
  case SPELL_DISINTEGRATE:
  case SPELL_POISON:
  case SPELL_FROST_BREATH:
  case SPELL_POISON_BREATH:
    return SAVING_FORT;
  default:
    return SAVING_WILL;
  }
}

/* What ch adds to the d20 for a saving throw. A monster has no class to be good
 * or poor at a save, so half its level counts for all three. */
int save_bonus(struct char_data *ch, int type)
{
  int bonus = GET_SAVE(ch, type) + race_save_bonus(ch, type) + aura_save_bonus(ch);

  if (IS_NPC(ch))
    bonus += GET_LEVEL(ch) / 2;
  else
    bonus += base_save_bonus(GET_CLASS(ch), type, GET_LEVEL(ch));

  switch (type) {
  case SAVING_FORT:
    return bonus + ABILITY_MOD(GET_CON(ch));
  case SAVING_REFLEX:
    return bonus + ABILITY_MOD(GET_DEX(ch)) + foresight_bonus(ch);
  default:
    return bonus + ABILITY_MOD(GET_WIS(ch));
  }
}

/* The number a saving throw has to reach against a spell ch casts at the given
 * level. Magic users, spellblades and runeguards cast with Intelligence, clerics and
 * paladins with Wisdom, and theurges with the one that goes with the spell. Anyone
 * else, such as a monster or a warrior with a wand, uses the better one. */
int spell_save_dc(struct char_data *ch, int level)
{
  int ability = MAX(GET_INT(ch), GET_WIS(ch));

  if (IS_MAGIC_USER(ch) || IS_SPELLBLADE(ch) || IS_RUNEGUARD(ch) || IS_WARLOCK(ch) || IS_PSION(ch))
    ability = GET_INT(ch);
  else if (IS_CLERIC(ch) || IS_PALADIN(ch) || IS_GRAVEWARDEN(ch) || IS_INQUISITOR(ch) ||
      IS_DAWNCALLER(ch) || IS_MONK(ch))
    ability = GET_WIS(ch);
  else if (IS_THEURGE(ch))
    ability = ch->char_specials.casting_divine ? GET_WIS(ch) : GET_INT(ch);

  return 10 + level / 2 + ABILITY_MOD(ability);
}

/* A natural 1 always fails and a natural 20 always succeeds. Anything else has
 * to reach the difficulty. */
bool save_roll_succeeds(int roll, int bonus, int dc)
{
  if (roll == 1)
    return FALSE;
  if (roll == 20)
    return TRUE;

  return roll + bonus >= dc;
}

/* Roll victim's saving throw against the given difficulty, with extra added to
 * the roll. ch is whoever caused it. TRUE means victim resists. */
bool saving_throw(struct char_data *ch, struct char_data *victim, int type, int dc, int extra)
{
  static const char *save_names[NUM_OF_SAVING_THROWS] = { "Fortitude", "Reflex", "Will" };
  int roll = rand_number(1, 20);
  int bonus = save_bonus(victim, type) + extra;
  bool immortal = !IS_NPC(victim) && GET_LEVEL(victim) >= LVL_IMMORT;
  bool saved = immortal || save_roll_succeeds(roll, bonus, dc);

  /* Show both sides the roll if debugging is on, as hit() does. */
  if (CONFIG_DEBUG_MODE >= NRM) {
    const char *result = immortal ? "immortals always save" : saved ? "saved" : "failed";

    if (ch != victim)
      send_to_char(ch, "\t2[%s rolls a %s save: %d%+d = %d against %d: %s]\tn\r\n",
        GET_NAME(victim), save_names[type], roll, bonus, roll + bonus, dc, result);
    send_to_char(victim, "\t3[You roll a %s save: %d%+d = %d against %d: %s]\tn\r\n",
      save_names[type], roll, bonus, roll + bonus, dc, result);
  }

  return saved;
}

/* Roll victim's saving throw against a spell ch cast at the given level. There is none
 * against a psion's third thought. */
bool mag_savingthrow(struct char_data *ch, struct char_data *victim, int type, int level)
{
  if (ch->char_specials.sure_thought && ch != victim && (IS_NPC(victim) || GET_LEVEL(victim) < LVL_IMMORT))
    return FALSE;
  return saving_throw(ch, victim, type, spell_save_dc(ch, level), 0);
}

/* What each strength of poison does. */
static const struct {
  int dice_num;		/* Damage each round ... */
  int dice_size;
  int rounds;		/* ... for this many rounds */
  int str, dex, hitroll;	/* What the scores lose ... */
  int hours;		/* ... for this many game hours, and part of one more */
  const char *to_vict, *to_room;
} poisons[] = {
  { 0, 0, 0, 0, 0, 0, 0, NULL, NULL },
  { 1, 4, 5, 2, 0, 2, 2, "You feel sick.", "$n looks a little sick." },
  { 1, 6, 6, 2, 0, 3, 4, "You feel very sick.", "$n gets violently ill!" },
  { 2, 6, 7, 4, 6, 4, 8, "You feel horribly sick, and your limbs grow heavy.",
    "$n gets violently ill, and sways on $s feet!" },
  { 2, 8, 8, 6, 8, 5, 12, "Deadly venom burns through your veins!",
    "$n turns grey as deadly venom burns through $s veins!" },
};

/* Poison takes no score below this. */
#define POISON_LOWEST_SCORE 3
/* The save against poison of unknown origin, such as a script's or a meal's. */
#define POISON_DEFAULT_DC 14

/* The strength of poison from someone of the given level. */
int poison_strength(int level)
{
  if (level < 10)
    return POISON_WEAK;
  if (level < 18)
    return POISON_MODERATE;
  if (level < 25)
    return POISON_STRONG;
  return POISON_DEADLY;
}

/* Poison is a set of affects, so that it is saved with a player. The one with
 * the flag has the strength as its modifier, and a second without a location
 * has the difficulty of the save, made negative once it has been treated. */
static struct affected_type *poison_dc_affect(struct char_data *ch)
{
  struct affected_type *af;

  for (af = ch->affected; af; af = af->next)
    if (af->spell == SPELL_POISON && af->location == APPLY_NONE &&
        !IS_SET_AR(af->bitvector, AFF_POISON))
      return af;
  return NULL;
}

int poison_dc(struct char_data *ch)
{
  struct affected_type *af = poison_dc_affect(ch);

  return af ? abs(af->modifier) : POISON_DEFAULT_DC;
}

bool poison_was_treated(struct char_data *ch)
{
  struct affected_type *af = poison_dc_affect(ch);

  return af && af->modifier < 0;
}

void mark_poison_treated(struct char_data *ch)
{
  struct affected_type *af = poison_dc_affect(ch);

  if (af)
    af->modifier = -abs(af->modifier);
}

/* Whatever put poison in ch, take it out. */
bool cure_poison(struct char_data *ch)
{
  struct affected_type *af, *next;
  bool cured = FALSE;

  for (af = ch->affected; af; af = next) {
    next = af->next;
    if (af->spell == SPELL_POISON || IS_SET_AR(af->bitvector, AFF_POISON)) {
      affect_remove(ch, af);
      cured = TRUE;
    }
  }
  ch->char_specials.poison_rounds = 0;
  return cured;
}

static void add_poison_affect(struct char_data *ch, int location, int modifier, int hours, bool flag)
{
  struct affected_type af;

  new_affect(&af);
  af.spell = SPELL_POISON;
  af.duration = hours;
  af.location = location;
  af.modifier = modifier;
  if (flag)
    SET_BIT_AR(af.bitvector, AFF_POISON);
  affect_to_char(ch, &af);
}

/* How much of a penalty a score can take. */
static int poison_penalty(int score, int penalty)
{
  return MAX(0, MIN(penalty, score - POISON_LOWEST_SCORE));
}

/* Replace any poison in ch. dc is as poison_dc_affect() has it. */
static void set_poison(struct char_data *ch, int strength, int dc, int hours)
{
  int str, dex;

  cure_poison(ch);
  str = poison_penalty(GET_STR(ch), poisons[strength].str);
  dex = poison_penalty(GET_DEX(ch), poisons[strength].dex);

  add_poison_affect(ch, APPLY_NONE, dc, hours, FALSE);
  add_poison_affect(ch, APPLY_HITROLL, -poisons[strength].hitroll, hours, FALSE);
  if (str)
    add_poison_affect(ch, APPLY_STR, -str, hours, FALSE);
  if (dex)
    add_poison_affect(ch, APPLY_DEX, -dex, hours, FALSE);
  add_poison_affect(ch, APPLY_NONE, strength, hours, TRUE);
}

/* Lower the strength of the poison in ch, but not below weak. What it still has
 * to do is no more than the weaker poison would. Returns whether it changed. */
bool weaken_poison(struct char_data *ch, int levels)
{
  struct affected_type *af = poison_dc_affect(ch);
  int strength = poison_level(ch), rounds = ch->char_specials.poison_rounds;
  int hours;

  if (!af || strength <= POISON_WEAK)
    return FALSE;

  strength = MAX(POISON_WEAK, strength - levels);
  hours = MIN(af->duration, poisons[strength].hours);
  set_poison(ch, strength, af->modifier, hours);
  ch->char_specials.poison_rounds = MIN(rounds, poisons[strength].rounds);
  return TRUE;
}

/* Who to thank for harm that ch does to victim over some rounds: a script id, or 0
 * for no one. The stand-in that casts for a script is gone right after. */
static long lasting_harm_id(struct char_data *ch, struct char_data *victim)
{
  return ch == victim || (IS_NPC(ch) && GET_MOB_VNUM(ch) == DG_CASTER_PROXY) ? 0 : char_script_id(ch);
}

/* Someone of the given level tries to poison victim, who can resist with a
 * Fortitude save against dc. ch is who did it, and gets the credit if it kills.
 * That is victim for poison that is nobody's doing. */
int poison_char(struct char_data *ch, struct char_data *victim, int level, int dc)
{
  int strength = poison_strength(level), current = poison_level(victim);

  if (race_is_immune(victim, DAMAGE_POISON))
    return POISON_NO_EFFECT;
  /* Poisons do not add up. The same one can be given again once the first has
   * done its damage. */
  if (strength < current || (strength == current && victim->char_specials.poison_rounds))
    return POISON_NO_EFFECT;
  if (saving_throw(ch, victim, SAVING_FORT, dc, 0))
    return POISON_RESISTED;

  set_poison(victim, strength, dc, poisons[strength].hours);
  victim->char_specials.poison_rounds = poisons[strength].rounds;
  victim->char_specials.poisoned_by = lasting_harm_id(ch, victim);

  act(poisons[strength].to_vict, FALSE, victim, 0, 0, TO_CHAR);
  act(poisons[strength].to_room, TRUE, victim, 0, 0, TO_ROOM);
  return POISON_TOOK_HOLD;
}

/* Food and drink hold weak poison, whoever poisoned them. */
void poison_from_food(struct char_data *ch)
{
  if (poison_char(ch, ch, 1, POISON_DEFAULT_DC) == POISON_RESISTED)
    send_to_char(ch, "Your stomach turns, but you keep the poison from taking hold.\r\n");
}

/* The damage poison does to ch this round. */
int roll_poison_damage(struct char_data *ch)
{
  int strength = poison_level(ch);

  return dice(poisons[strength].dice_num, poisons[strength].dice_size);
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
	if ((af->spell > 0) && (af->spell <= MAX_SPELLS))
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


/* How much armor class faerie fire takes away: 2 when drow learn it at level 2,
 * and 5 at the last mortal level, whatever that is. */
int faerie_fire_penalty(int level)
{
  return MAX(2, MIN(5, 2 + (level - 2) * 3 / (LVL_IMMORT - 3)));
}

/* How much armor class the armor spell adds. It is faerie fire in reverse, so the
 * two cancel out when their casters are the same level. */
int armor_spell_bonus(int level)
{
  return faerie_fire_penalty(level);
}

/* How much armor class each of the armor spells adds. */
static int armor_bonus(int spellnum, int level)
{
  switch (spellnum) {
  case SPELL_MAGIC_ARMOR:
    return 5;
  case SPELL_ARCANE_ARMOR:
    return 10;
  default:
    return armor_spell_bonus(level);
  }
}

/* The armor spell on ch, or NULL. Only one can be on someone at a time. */
struct affected_type *armor_affect(struct char_data *ch)
{
  struct affected_type *af;

  for (af = ch->affected; af; af = af->next)
    if ((af->spell == SPELL_ARMOR || af->spell == SPELL_MAGIC_ARMOR ||
         af->spell == SPELL_ARCANE_ARMOR) && af->location == APPLY_AC)
      return af;
  return NULL;
}

/* Whether the spirits that guard ch hit harder, and stay beside a sanctuary. */
#define GREATER_GUARDIANS_LEVEL  41

bool greater_guardians(struct char_data *ch)
{
  return GET_LEVEL(ch) >= GREATER_GUARDIANS_LEVEL;
}

/* How many missiles a magic missile cast at the given level fires: two, and one
 * more at levels 6, 11, 16 and 21. */
int magic_missile_count(int level)
{
  return MAX(2, MIN(6, 2 + (level - 1) / 5));
}

/* Roll ch's attack with a spell that has MAG_ATTACK. It uses the same attack
 * bonus and armor class as a weapon. TRUE means the spell hits. */
bool spell_attack_hits(struct char_data *ch, struct char_data *victim, int spellnum)
{
  int roll = rand_number(1, 20);
  int bonus = attack_bonus(ch);
  int armor_class = compute_armor_class(victim);
  bool hits = !AWAKE(victim) || attack_roll_hits(roll, bonus, armor_class);

  /* Show both sides the roll if debugging is on, as hit() does. */
  if (CONFIG_DEBUG_MODE >= NRM) {
    const char *result = !AWAKE(victim) ? "automatic hit" : hits ? "hit" : "miss";

    if (ch != victim)
      send_to_char(ch, "\t2[Your %s attack on %s: %d%+d = %d against armor class %d: %s]\tn\r\n",
        skill_name(spellnum), GET_NAME(victim), roll, bonus, roll + bonus, armor_class, result);
    send_to_char(victim, "\t3[%s%s %s attack on you: %d%+d = %d against your armor class %d: %s]\tn\r\n",
      ch == victim ? "Your" : GET_NAME(ch), ch == victim ? "" : "'s",
      skill_name(spellnum), roll, bonus, roll + bonus, armor_class, result);
  }

  return hits;
}

/* What a spell hurts with: one of the DAMAGE_ types. */
int spell_damage_type(int spellnum)
{
  switch (spellnum) {
  case SPELL_BURNING_HANDS:
  case SPELL_FIREBALL:
  case SPELL_SCORCHING_RAY:
  case SPELL_FLAME_STRIKE:
  case SPELL_FIRE_BREATH:
  case SPELL_FIRE_SHIELD:
  case SPELL_DARKFIRE: /* Or death: see darkfire_damage_type(). */
    return DAMAGE_FIRE;
  case SPELL_CHILL_TOUCH:
  case SPELL_ICE_STORM:
  case SPELL_FROST_BREATH:
  case SPELL_ICE_SHIELD:
    return DAMAGE_COLD;
  case SPELL_SHOCKING_GRASP:
  case SPELL_LIGHTNING_BOLT:
  case SPELL_CALL_LIGHTNING:
  case SPELL_CHAIN_LIGHTNING:
  case SPELL_LIGHTNING_BREATH:
  case SPELL_STORM_SHIELD:
    return DAMAGE_LIGHTNING;
  case SPELL_POISON:
  case SPELL_POISON_BREATH:
    return DAMAGE_POISON;
  case SPELL_ENERGY_DRAIN:
  case SPELL_HARM:
  case SPELL_POWER_WORD_KILL:
  case SKILL_HARROW:
  case SKILL_DARK_PALM:
    return DAMAGE_DEATH;
  case SPELL_SPIRIT_GUARDIANS:
  case SPELL_HOLY_WORD:
  case SKILL_TURN_UNDEAD:
  case SKILL_HALLOW:
  case SKILL_FINAL_REST:
  case SKILL_DAYLIGHT:
  case SPELL_SUNLANCE:
  case SKILL_DAYBREAK:
  case SKILL_LIGHT_PALM:
    return DAMAGE_HOLY;
  }
  return DAMAGE_NONE;
}

/* How many percent more damage a spell of ch's does, from items. The power over one
 * kind of damage adds to the power over all spells, up to a limit for both. Breath
 * weapons and skills are not spells. */
#define MAX_SPELL_POWER  40

int spell_power(struct char_data *ch, int spellnum)
{
  int power;

  if (spellnum < 1 || spellnum > MAX_SPELLS)
    return 0;

  power = apply_bonus(ch, APPLY_SPELL_POWER);
  switch (spell_damage_type(spellnum)) {
  case DAMAGE_FIRE:      power += apply_bonus(ch, APPLY_FIRE_POWER); break;
  case DAMAGE_COLD:      power += apply_bonus(ch, APPLY_COLD_POWER); break;
  case DAMAGE_LIGHTNING: power += apply_bonus(ch, APPLY_LIGHTNING_POWER); break;
  }
  return MIN(power, MAX_SPELL_POWER);
}

/* What a healing spell of ch's gives back, with the healing power from items. */
int add_healing_power(struct char_data *ch, int healing)
{
  return healing + healing * apply_bonus(ch, APPLY_HEALING_POWER) / 100;
}

/* The dice a damage spell rolls. */
struct spell_dice {
  int rolls;  /* How many times the dice are rolled: once per magic missile. */
  int num;    /* The dice of one roll. */
  int size;
  int bonus;  /* Added to each roll. */
};

static struct spell_dice one_roll(int num, int size, int bonus)
{
  struct spell_dice roll = { 1, num, size, bonus };

  return roll;
}

/* Roll a spell's damage, and describe the roll in buf for debug mode. */
static int roll_spell_damage(const struct spell_dice *roll, char *buf, size_t size)
{
  int i, one, total = 0;
  size_t len;

  len = snprintf(buf, size, "%dd%d", roll->num, roll->size);
  if (roll->bonus && len < size)
    len += snprintf(buf + len, size - len, "%+d", roll->bonus);
  if (roll->rolls > 1 && len < size)
    len += snprintf(buf + len, size - len, " for each of %d missiles", roll->rolls);

  for (i = 0; i < roll->rolls; i++) {
    one = dice(roll->num, roll->size) + roll->bonus;
    total += one;
    if (roll->rolls > 1 && len < size)
      len += snprintf(buf + len, size - len, "%s%d", i ? " + " : ": ", one);
  }
  if (len < size)
    snprintf(buf + len, size - len, " = %d", total);

  return total;
}

/* Magic users, theurges and the two remort casters learn almost no stronger damage spell after level 30, so
 * above it their damage spells grow by this many tenths of a percent for each level. */
#define MAGE_GROWTH_LEVEL  30
#define MAGE_GROWTH_RATE   35

int grow_mage_damage(int level, int dam)
{
  return dam + dam * MAX(0, level - MAGE_GROWTH_LEVEL) * MAGE_GROWTH_RATE / 1000;
}

/* Add a high level magic user's bonus to a spell's damage, and to the
 * description of the roll in buf. */
static int add_mage_growth(int level, struct char_data *ch, int dam, char *buf, size_t size)
{
  int grown;
  size_t len = strlen(buf);

  if (!IS_MAGE(ch) || level <= MAGE_GROWTH_LEVEL)
    return dam;

  grown = grow_mage_damage(level, dam);
  if (len < size)
    snprintf(buf + len, size - len, ", raised to %d by level %d", grown, level);

  return grown;
}

/* Add what confluence gives a theurge's spell to its damage, and to the description of
 * the roll in buf. */
static int add_confluence(struct char_data *ch, int spellnum, int dam, char *buf, size_t size)
{
  int raised = confluence_damage(ch, spellnum, dam);
  size_t len = strlen(buf);

  if (raised != dam && len < size)
    snprintf(buf + len, size - len, ", raised to %d by confluence", raised);
  return raised;
}

/* Add the spell power of ch's items to a spell's damage, and to the description of
 * the roll in buf. */
static int add_spell_power(struct char_data *ch, int spellnum, int dam, char *buf, size_t size)
{
  int power = spell_power(ch, spellnum);
  size_t len = strlen(buf);

  if (!power)
    return dam;

  dam += dam * power / 100;
  if (len < size)
    snprintf(buf + len, size - len, ", raised by %d%% to %d", power, dam);

  return dam;
}

/* Take off the part of a spell's damage that a monster shrugs off, and add it to
 * the description of the roll in buf. */
static int reduce_spell_damage(struct char_data *victim, int dam, char *buf, size_t size)
{
  size_t len = strlen(buf);

  if (!IS_NPC(victim) || victim->mob_specials.spell_reduction <= 0)
    return dam;

  dam -= dam * victim->mob_specials.spell_reduction / 100;
  if (len < size)
    snprintf(buf + len, size - len, ", reduced by %d%% to %d",
      victim->mob_specials.spell_reduction, dam);

  return dam;
}

/* Show both sides a spell's damage if debugging is on, as hit() does for a
 * weapon. hit is the number of this hit out of hits, for a multitarget spell. */
static void show_spell_damage(struct char_data *ch, struct char_data *victim, int spellnum,
			      const char *rolled, const char *save_result, int hit, int hits)
{
  const char *attack = HAS_SPELL_ROUTINE(spellnum, MAG_ATTACK) ? "Attack hit" : "No attack roll";
  const char *type = damage_types[spellnum == SPELL_DARKFIRE ? darkfire_damage_type(victim) :
    spell_damage_type(spellnum)];
  char count[64] = "";

  if (hits > 1)
    snprintf(count, sizeof(count), " (hit %d of %d)", hit, hits);

  if (ch != victim)
    send_to_char(ch, "\t2[Your %s hits %s%s: %s. %s, %s, damage type %s]\tn\r\n",
      skill_name(spellnum), GET_NAME(victim), count, rolled, attack, save_result, type);
  send_to_char(victim, "\t3[%s%s %s hits you%s: %s. %s, %s, damage type %s]\tn\r\n",
    ch == victim ? "Your" : GET_NAME(ch), ch == victim ? "" : "'s",
    skill_name(spellnum), count, rolled, attack, save_result, type);
}

/* The most hit points someone can have left for power word kill to work. */
int power_word_kill_limit(int level)
{
  return 3 * level;
}

/* Tell ch if a power word can do nothing to victim right now. */
bool power_word_fails(struct char_data *ch, struct char_data *victim, int spellnum, int level)
{
  if (spellnum == SPELL_POWER_WORD_KILL && GET_HIT(victim) > power_word_kill_limit(level)) {
    act("$N is still too strong for that word.", FALSE, ch, 0, victim, TO_CHAR);
    return TRUE;
  }
  if (spellnum == SPELL_POWER_WORD_STUN && victim->char_specials.stun_ward) {
    act("$N is still braced against that word.", FALSE, ch, 0, victim, TO_CHAR);
    return TRUE;
  }
  return FALSE;
}

/* Do the damage of one hit of a spell: hit number hit out of hits. */
static int spell_damage_hit(int level, struct char_data *ch, struct char_data *victim,
			    int spellnum, int savetype, int hit, int hits)
{
  int dam = 0, dealt, hit_before, raised;
  bool saved = FALSE;
  struct spell_dice roll = { 0, 0, 0, 0 };
  char rolled[256] = "", save_result[64] = "no save";

  if (victim == NULL || ch == NULL)
    return (0);

  switch (spellnum) {
    /* Mostly mages */
  case SPELL_MAGIC_MISSILE:
    roll = one_roll(1, 4, 1);
    roll.rolls = magic_missile_count(level);
    break;
  case SPELL_CHILL_TOUCH:	/* chill touch also has an affect */
    if (IS_MAGIC_USER(ch))
      roll = one_roll(1, 8, 1);
    else
      roll = one_roll(1, 6, 1);
    break;
  case SPELL_BURNING_HANDS:
    if (IS_MAGIC_USER(ch))
      roll = one_roll(3, 8, 3);
    else
      roll = one_roll(3, 6, 3);
    break;
  case SPELL_SHOCKING_GRASP:
    if (IS_MAGIC_USER(ch))
      roll = one_roll(5, 6, 5);
    else
      roll = one_roll(3, 6, 3);
    break;
  case SPELL_LIGHTNING_BOLT:
    if (IS_MAGIC_USER(ch))
      roll = one_roll(7, 8, 7);
    else
      roll = one_roll(7, 6, 7);
    break;
    /* Mostly clerics */
  case SPELL_SMITE:
    /* It spares whoever serves the same side. A potion hurts anyone who drinks it. */
    if (ch != victim && ((IS_GOOD(ch) && IS_GOOD(victim)) || (IS_EVIL(ch) && IS_EVIL(victim)))) {
      act("You and $N serve the same side, and nothing happens.", FALSE, ch, 0, victim, TO_CHAR);
      return (0);
    }
    roll = one_roll(6, 8, 6);
    break;

  case SPELL_POWER_WORD_KILL:
    if (power_word_fails(ch, victim, spellnum, level))
      return (0);
    /* damage() makes this enough, whatever protects the victim. */
    return damage(ch, victim, MAX(1, GET_HIT(victim)), spellnum);

  case SPELL_CALL_LIGHTNING:
    roll = one_roll(7, 8, 7);
    break;

  case SPELL_HARM:
    roll = one_roll(8, 8, 8);
    break;

  case SPELL_ENERGY_DRAIN:
    roll = one_roll(5, 6, 0);
    break;

  case SPELL_DISINTEGRATE:
    roll = one_roll(20, 6, 0);
    break;

  case SPELL_UNRAVEL:
    /* It also ends a sanctuary, below. */
    roll = one_roll(IS_NPC(victim) && MOB_FLAGGED(victim, MOB_UNDEAD) ? 15 : 10, 8, 0);
    break;

  case SPELL_MANABURN:
    if (hybrid_spell_fails(ch, victim, spellnum) || (ch != victim && !may_hinder(ch, victim)))
      return (0);
    /* The mana burns whether victim resists or not. */
    dam = burn_mana(ch, victim, level);
    snprintf(rolled, sizeof(rolled), "%d mana burned", dam);
    break;

    /* The remort casters */
  case SPELL_DARKFIRE:
    roll = one_roll(2 + level * 10 / 35, 6, level / 2);
    break;
  case SPELL_SUNLANCE:
    roll = one_roll(2 + level / 4, 6, level / 2);
    break;
  case SPELL_MIND_THRUST:
    roll = one_roll(2 + level * 10 / 32, 6, level / 2);
    break;

    /* Multitarget spells: the damage of one hit */
  case SPELL_SCORCHING_RAY:
    roll = one_roll(2, 6, 1);
    break;
  case SPELL_COLOR_SPRAY:
    roll = one_roll(4, 6, 0);
    break;
  case SPELL_CHAIN_LIGHTNING:
    roll = one_roll(2, 10, 0);
    break;

    /* Area spells */
  case SPELL_FIREBALL:
    roll = one_roll(MAX(1, MIN(level, 10)), 6, 0);
    break;
  case SPELL_EARTHQUAKE:
    roll = one_roll(2, 8, level);
    break;
  case SPELL_ICE_STORM:
    roll = one_roll(8, 6, 0);
    break;
  case SPELL_FLAME_STRIKE:
    roll = one_roll(8, 8, 0);
    break;
  case SPELL_HOLY_WORD:
    roll = one_roll(10, 8, 0);
    break;

  } /* switch(spellnum) */


  /* A miss does nothing. */
  if (HAS_SPELL_ROUTINE(spellnum, MAG_ATTACK) && !spell_attack_hits(ch, victim, spellnum))
    return damage(ch, victim, 0, spellnum);

  if (roll.rolls > 0)
    dam = roll_spell_damage(&roll, rolled, sizeof(rolled));
  if (dam > 0) {
    dam = add_mage_growth(level, ch, dam, rolled, sizeof(rolled));
    dam = add_confluence(ch, spellnum, dam, rolled, sizeof(rolled));
    dam = add_spell_power(ch, spellnum, dam, rolled, sizeof(rolled));
    dam = reduce_spell_damage(victim, dam, rolled, sizeof(rolled));
    raised = thought_damage(ch, spellnum, caster_spell_damage(ch, victim, spellnum, dam));
    if (raised != dam && strlen(rolled) < sizeof(rolled))
      snprintf(rolled + strlen(rolled), sizeof(rolled) - strlen(rolled), ", raised to %d", raised);
    dam = raised;
  }

  /* divide damage by two if victim makes his saving throw */
  if (savetype != SAVING_NONE) {
    if ((saved = mag_savingthrow(ch, victim, savetype, level))) {
      dam /= 2;
      snprintf(save_result, sizeof(save_result), "save halves it to %d", dam);
    } else
      strlcpy(save_result, "save failed", sizeof(save_result));
  }

  if (CONFIG_DEBUG_MODE >= NRM && *rolled)
    show_spell_damage(ch, victim, spellnum, rolled, save_result, hit, hits);

  /* and finally, inflict the damage */
  hit_before = GET_HIT(victim);
  dealt = damage_with_count(ch, victim, dam, spellnum, MAX(1, roll.rolls));

  /* A killing blow answers -1. */
  caster_spell_effects(ch, victim, spellnum, MIN(dealt < 0 ? dam : dealt, MAX(0, hit_before)));

  if (spellnum == SPELL_UNRAVEL && !saved && dealt > 0 && !DEAD(victim))
    end_sanctuary(ch, victim);

  /* Energy drain gives the caster half of what it took, which is never more than
   * the hit points the victim had left. A killing blow answers -1. */
  if (spellnum == SPELL_ENERGY_DRAIN && ch != victim && !DEAD(ch) && GET_POS(ch) > POS_DEAD) {
    int healed = MIN(dealt < 0 ? dam : dealt, MAX(0, hit_before)) / 2;

    if (healed > 0 && GET_HIT(ch) < GET_MAX_HIT(ch)) {
      GET_HIT(ch) = MIN(GET_MAX_HIT(ch), GET_HIT(ch) + healed);
      update_pos(ch);
      send_to_char(ch, "The stolen life flows into you.\r\n");
    }
  }

  return (dealt);
}

/* Every spell that does damage comes through here.  This calculates the amount
 * of damage, adds in any modifiers, determines what the saves are, tests for
 * save and calls damage(). -1 = dead, otherwise the amount of damage done. */
int mag_damage(int level, struct char_data *ch, struct char_data *victim,
		     int spellnum, int savetype)
{
  return spell_damage_hit(level, ch, victim, spellnum, savetype, 1, 1);
}


#define REGENERATION_ROUNDS 10

/* What a regeneration spell heals each round. */
int regeneration_points(int spellnum, int level)
{
  return spellnum == SPELL_GREATER_REGENERATION ? level / 3 : 3 + level / 10;
}

/* Let victim heal for some rounds. A stronger spell takes the place of a weaker
 * one, and the same one starts over. */
static void start_regeneration(struct char_data *ch, struct char_data *victim, int points)
{
  points = race_healing(victim, points);
  if (victim->char_specials.regen_rounds && victim->char_specials.regen_points > points) {
    send_to_char(ch, "A stronger spell is already at work there.\r\n");
    return;
  }
  victim->char_specials.regen_points = points;
  victim->char_specials.regen_rounds = REGENERATION_ROUNDS;
  send_to_char(victim, "Your wounds begin to close by themselves.\r\n");
  act("$n's wounds begin to close by themselves.", TRUE, victim, 0, 0, TO_ROOM);
}

/* The spells that give temporary hit points. Only one can be on someone at a
 * time. */
static const struct {
  int spellnum;
  int base_mana;  /* What it costs, besides one mana for each level. */
  int base_points; /* Its hit points: this and the level, ... */
  int percent;    /* ... times this percentage. */
  const char *to_char, *to_room;
} shields[] = {
  { SPELL_LESSER_MANA_SHIELD,  10, 10, 100,
    "A shimmering shield surrounds you.", "A shimmering shield surrounds $n." },
  { SPELL_MANA_SHIELD,         20, 20, 150,
    "A shimmering shield surrounds you.", "A shimmering shield surrounds $n." },
  { SPELL_GREATER_MANA_SHIELD, 50, 50, 200,
    "A shimmering shield surrounds you.", "A shimmering shield surrounds $n." },
  { SPELL_FIRE_SHIELD,         10, 10, 75,
    "Flames leap up around you.", "Flames leap up around $n." },
  { SPELL_ICE_SHIELD,          20, 10, 75,
    "Jagged ice forms around you.", "Jagged ice forms around $n." },
  { SPELL_STORM_SHIELD,        25, 10, 75,
    "A crackling storm whirls up around you.", "A crackling storm whirls up around $n." },
  /* warding_percent() has the percentage of this one. */
  { SPELL_RUNE_WARDING,        10, 10, 0,
    "You carve a rune of warding, and it hums.", "The rune on $n's shield hums." },
  /* On anyone but the psion this is half as strong. */
  { SPELL_FORCE_WALL,          10,  5, 500,
    "The air in front of you goes hard.", "The air in front of $n goes hard." }
};
#define NUM_SHIELDS  ((int) (sizeof(shields) / sizeof(shields[0])))
#define SHIELD_HOURS 8

static int find_shield(int spellnum)
{
  int i;

  for (i = 0; i < NUM_SHIELDS; i++)
    if (shields[i].spellnum == spellnum)
      return i;
  return -1;
}

bool is_shield_spell(int spellnum)
{
  return find_shield(spellnum) >= 0;
}

/* A shield that also hurts whoever lands a blow. That goes on until the spell
 * ends, even with no hit points left. */
bool is_elemental_shield(int spellnum)
{
  return spellnum == SPELL_FIRE_SHIELD || spellnum == SPELL_ICE_SHIELD ||
    spellnum == SPELL_STORM_SHIELD;
}

/* The mana a shield costs someone of the given level. */
int shield_mana(int spellnum, int level)
{
  int i = find_shield(spellnum);

  return i < 0 ? 0 : shields[i].base_mana + level;
}

/* The temporary hit points a shield starts with. */
int shield_strength(int spellnum, int level)
{
  int i = find_shield(spellnum);

  return i < 0 ? 0 : (shields[i].base_points + level) *
    (spellnum == SPELL_RUNE_WARDING ? warding_percent(level) : shields[i].percent) / 100;
}

/* The shield on ch, or NULL. Its modifier is the temporary hit points left, or
 * how many mirror images are: those take the place of a shield. */
struct affected_type *shield_affect(struct char_data *ch)
{
  struct affected_type *af;

  for (af = ch->affected; af; af = af->next)
    if (is_shield_spell(af->spell) || af->spell == SPELL_MIRROR_IMAGE)
      return af;
  return NULL;
}

/* A rune of warding does nothing while there is no shield to hold it. */
static bool rune_is_down(struct char_data *ch, struct affected_type *af)
{
  return af->spell == SPELL_RUNE_WARDING && !GET_EQ(ch, WEAR_SHIELD);
}

int shield_points(struct char_data *ch)
{
  struct affected_type *af = shield_affect(ch);

  return af && af->spell != SPELL_MIRROR_IMAGE && !rune_is_down(ch, af) ? af->modifier : 0;
}

/* How many copies of the caster mirror image makes. */
int mirror_image_count(int level)
{
  return level >= 42 ? 4 : level >= 30 ? 3 : 2;
}

/* How many copies of ch are left. */
int mirror_images(struct char_data *ch)
{
  struct affected_type *af = shield_affect(ch);

  return af && af->spell == SPELL_MIRROR_IMAGE ? af->modifier : 0;
}

/* Whether a blow that was about to land on ch strikes a copy instead. The copy is
 * then gone. */
bool image_takes_blow(struct char_data *ch)
{
  int images = mirror_images(ch);
  struct affected_type *af;

  if (!images || rand_number(1, images + 1) > images)
    return FALSE;

  af = shield_affect(ch);
  if (--af->modifier <= 0)
    affect_remove(ch, af);
  return TRUE;
}

/* Let ch's shield take what it can of dam. Returns the damage it lets through.
 * A mana shield with nothing left is gone. */
int shield_absorb(struct char_data *ch, int dam)
{
  struct affected_type *af = shield_affect(ch);
  int absorbed;

  if (!af || dam <= 0 || af->spell == SPELL_MIRROR_IMAGE || rune_is_down(ch, af))
    return dam;

  absorbed = MIN(dam, af->modifier);
  af->modifier -= absorbed;
  if (af->modifier <= 0 && !is_elemental_shield(af->spell))
    affect_remove(ch, af);
  return dam - absorbed;
}

/* Put a shield or mirror images on ch, in place of any others. Runes count as a
 * shield, but go together with each other. */
static void replace_shield(struct char_data *ch, int spellnum, int modifier)
{
  struct affected_type af, *old;

  while ((old = shield_affect(ch)))
    affect_remove(ch, old);
  if (!is_rune(spellnum))
    remove_runes(ch);

  new_affect(&af);
  af.spell = spellnum;
  af.duration = race_spell_hours(ch, SHIELD_HOURS);
  af.modifier = modifier;
  affect_to_char(ch, &af);
}

static void raise_shield(struct char_data *ch, int spellnum, int level, int percent)
{
  int i = find_shield(spellnum), points = shield_strength(spellnum, level) * percent / 100;

  replace_shield(ch, spellnum, points);
  send_to_char(ch, "%s Your shield will absorb %d damage.\r\n", shields[i].to_char, points);
  act(shields[i].to_room, TRUE, ch, 0, 0, TO_ROOM);
}

/* A monster attacks whoever cast an unfriendly spell on it. */
void provoke(struct char_data *ch, struct char_data *victim)
{
  if (IS_NPC(victim) && !FIGHTING(victim) && AWAKE(victim) &&
      !AFF_FLAGGED(victim, AFF_CHARM) && IN_ROOM(ch) == IN_ROOM(victim))
    set_fighting(victim, ch);
}

/* Whether ch may cast a spell on victim that does harm in another way than by
 * damage at once, which has its own checks. Tells ch if not. */
bool may_hinder(struct char_data *ch, struct char_data *victim)
{
  if (!pk_allowed(ch, victim)) {
    send_to_char(ch, "Player killing is not permitted.\r\n");
    return FALSE;
  }
  if (shopkeeper_is_protected(victim) || MOB_FLAGGED(victim, MOB_NOKILL)) {
    send_to_char(ch, "This mob is protected.\r\n");
    return FALSE;
  }
  return TRUE;
}

/* Power word pain hurts for this many rounds. */
#define PAIN_WORD_ROUNDS 5
/* Power word stun takes this many rounds away, and after that cannot work on the
 * same victim for this many more. */
#define STUN_WORD_ROUNDS 2
#define STUN_WARD_ROUNDS 10

/* The damage power word pain does each round. */
static int pain_word_damage(int level, struct char_data *ch, struct char_data *victim)
{
  struct spell_dice roll = one_roll(2, 6, level / 10);
  char rolled[256] = "";
  int dam = roll_spell_damage(&roll, rolled, sizeof(rolled));

  dam = add_spell_power(ch, SPELL_POWER_WORD_PAIN, dam, rolled, sizeof(rolled));
  dam = reduce_spell_damage(victim, dam, rolled, sizeof(rolled));
  if (CONFIG_DEBUG_MODE >= NRM)
    show_spell_damage(ch, victim, SPELL_POWER_WORD_PAIN, rolled, "no save", 1, 1);
  return MAX(1, MIN(dam, 100));
}

/* The affects that keep their bearer from harm. They do not last as long on everyone.
 * Shields and mirror images are not among them: replace_shield() has those. */
static bool is_protective_affect(int spellnum)
{
  switch (spellnum) {
  case SPELL_ARMOR:
  case SPELL_MAGIC_ARMOR:
  case SPELL_ARCANE_ARMOR:
  case SPELL_PROT_FROM_EVIL:
  case SPELL_PROT_FROM_ELEMENTS:
  case SPELL_SANCTUARY:
  case SPELL_GREATER_SANCTUARY:
  case SPELL_SPIRIT_GUARDIANS:
    return TRUE;
  }
  return FALSE;
}

/* How long the slow spell keeps someone from making extra attacks. */
#define SLOW_SPELL_ROUNDS 5

/* Every spell that does an affect comes through here.  This determines the
 * effect, whether it is added or replacement, whether it is legal or not, etc.
 * affect_join(vict, aff, add_dur, avg_dur, add_mod, avg_mod) */
#define MAX_SPELL_AFFECTS 5	/* change if more needed */

void mag_affects(int level, struct char_data *ch, struct char_data *victim,
		      int spellnum, int savetype)
{
  struct affected_type af[MAX_SPELL_AFFECTS];
  struct affected_type *old;
  bool accum_affect = FALSE, accum_duration = FALSE;
  bool marker = FALSE; /* It changes no flag or score, but counts by itself. */
  const char *to_vict = NULL, *to_room = NULL;
  int i, j;


  if (victim == NULL || ch == NULL)
    return;

  for (i = 0; i < MAX_SPELL_AFFECTS; i++) {
    new_affect(&(af[i]));
    af[i].spell = spellnum;
  }

  switch (spellnum) {

  case SPELL_CHILL_TOUCH:
    af[0].location = APPLY_STR;
    if (mag_savingthrow(ch, victim, savetype, level))
      af[0].duration = 1;
    else
      af[0].duration = 4;
    af[0].modifier = -1;
    accum_duration = TRUE;
    to_vict = "You feel your strength wither!";
    break;

  case SPELL_MAGIC_ARMOR:
  case SPELL_ARCANE_ARMOR:
    /* A scroll can be pointed at someone else. */
    if (victim != ch) {
      send_to_char(ch, "That spell can only protect the one who casts it.\r\n");
      return;
    }
    /* Fall through. */
  case SPELL_ARMOR:
    af[0].location = APPLY_AC;
    af[0].modifier = 10 * armor_bonus(spellnum, level);
    af[0].duration = 24;
    accum_duration = TRUE;

    /* Casting it again adds time. The better bonus stays, and the two never add
     * up. Another armor spell takes its place, unless that one is weaker. */
    if ((old = armor_affect(victim))) {
      if (old->spell == spellnum)
        af[0].modifier = MAX(af[0].modifier, old->modifier);
      else if (old->modifier > af[0].modifier) {
        send_to_char(ch, "%s already protected by a stronger armor spell.\r\n",
          victim == ch ? "You are" : "Your target is");
        return;
      } else
        affect_from_char(victim, old->spell);
    }
    if (spellnum == SPELL_ARMOR)
      to_vict = "You feel someone protecting you.";
    else if (spellnum == SPELL_MAGIC_ARMOR) {
      to_vict = "Plates of pale light settle around you.";
      to_room = "Plates of pale light settle around $n.";
    } else {
      to_vict = "Glowing runes lock together around you like plate armor.";
      to_room = "Glowing runes lock together around $n like plate armor.";
    }
    break;

  case SPELL_BLESS:
    af[0].location = APPLY_HITROLL;
    af[0].modifier = 2;
    af[0].duration = 6;

    af[1].location = APPLY_SAVING_FORT;
    af[1].modifier = 1;
    af[1].duration = 6;

    af[2].location = APPLY_SAVING_REFLEX;
    af[2].modifier = 1;
    af[2].duration = 6;

    af[3].location = APPLY_SAVING_WILL;
    af[3].modifier = 1;
    af[3].duration = 6;

    accum_duration = TRUE;
    to_vict = "You feel righteous.";
    break;

  case SPELL_BLINDNESS:
    if (MOB_FLAGGED(victim, MOB_NOBLIND) || GET_LEVEL(victim) >= LVL_IMMORT || mag_savingthrow(ch, victim, savetype, level)) {
      send_to_char(ch, "You fail.\r\n");
      return;
    }

    af[0].location = APPLY_HITROLL;
    af[0].modifier = -4;
    af[0].duration = 2;
    SET_BIT_AR(af[0].bitvector, AFF_BLIND);

    af[1].location = APPLY_AC;
    af[1].modifier = -40;
    af[1].duration = 2;
    SET_BIT_AR(af[1].bitvector, AFF_BLIND);

    to_room = "$n seems to be blinded!";
    to_vict = "You have been blinded!";
    break;

  case SPELL_CURSE:
    if (mag_savingthrow(ch, victim, savetype, level)) {
      send_to_char(ch, "%s", CONFIG_NOEFFECT);
      return;
    }

    af[0].location = APPLY_HITROLL;
    af[0].duration = 1 + (GET_LEVEL(ch) / 2);
    af[0].modifier = -1;
    SET_BIT_AR(af[0].bitvector, AFF_CURSE);

    af[1].location = APPLY_DAMROLL;
    af[1].duration = 1 + (GET_LEVEL(ch) / 2);
    af[1].modifier = -1;
    SET_BIT_AR(af[1].bitvector, AFF_CURSE);

    accum_duration = TRUE;
    accum_affect = TRUE;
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

  case SPELL_FAERIE_FIRE:
    if (!pk_allowed(ch, victim)) {
      send_to_char(ch, "Player killing is not permitted.\r\n");
      return;
    }
    if (shopkeeper_is_protected(victim)) {
      send_to_char(ch, "This mob is protected.\r\n");
      return;
    }

    af[0].location = APPLY_AC;
    af[0].modifier = -10 * faerie_fire_penalty(level);
    af[0].duration = 2;
    SET_BIT_AR(af[0].bitvector, AFF_OUTLINED);

    /* Casting it again starts the time over. The deeper penalty stays, and the
     * two never add up. */
    for (old = victim->affected; old; old = old->next)
      if (old->spell == SPELL_FAERIE_FIRE)
        af[0].modifier = MIN(af[0].modifier, old->modifier);
    affect_from_char(victim, SPELL_FAERIE_FIRE);

    /* Invisibility from gear, or that a monster was born with, comes back when
     * the light fades. INVIS_OK() ignores it until then. */
    affect_from_char(victim, SPELL_INVISIBLE);
    REMOVE_BIT_AR(AFF_FLAGS(victim), AFF_HIDE);

    affect_to_char(victim, &af[0]);
    act("Pale light springs up around $N and outlines $M.", FALSE, ch, 0, victim, TO_CHAR);
    act("Pale light springs up around you. Everyone can see you now!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
    act("Pale light springs up around $N and outlines $M.", FALSE, ch, 0, victim, TO_NOTVICT);

    provoke(ch, victim);
    return;

  case SPELL_SLOW:
    if (!may_hinder(ch, victim))
      return;
    provoke(ch, victim);
    if (cant_be_slowed(victim)) {
      act("Nothing can slow $N down.", FALSE, ch, 0, victim, TO_CHAR);
      act("$n's spell finds nothing in you to hold on to.", FALSE, ch, 0, victim, TO_VICT);
      return;
    }
    if (mag_savingthrow(ch, victim, savetype, level)) {
      act("$N shrugs off your spell.", FALSE, ch, 0, victim, TO_CHAR);
      act("$n's spell drags at you, but you shrug it off.", FALSE, ch, 0, victim, TO_VICT);
      return;
    }
    victim->char_specials.slowed = MAX(victim->char_specials.slowed, SLOW_SPELL_ROUNDS);
    act("$N slows down as if wading through mud!", FALSE, ch, 0, victim, TO_CHAR);
    act("You slow down as if wading through mud!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
    act("$N slows down as if wading through mud!", FALSE, ch, 0, victim, TO_NOTVICT);
    return;

  case SPELL_POWER_WORD_PAIN:
    if (!may_hinder(ch, victim))
      return;
    provoke(ch, victim);
    victim->char_specials.pain_damage = pain_word_damage(level, ch, victim);
    victim->char_specials.pain_rounds = PAIN_WORD_ROUNDS;
    victim->char_specials.pained_by = lasting_harm_id(ch, victim);
    act("You speak a word of power, and $N writhes in pain!", FALSE, ch, 0, victim, TO_CHAR);
    act("$n speaks a word of power, and pain fills your body!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
    act("$n speaks a word of power, and $N writhes in pain!", FALSE, ch, 0, victim, TO_NOTVICT);
    return;

  case SPELL_POWER_WORD_STUN:
    if (!may_hinder(ch, victim) || power_word_fails(ch, victim, spellnum, level))
      return;
    provoke(ch, victim);
    victim->char_specials.stunned = STUN_WORD_ROUNDS;
    victim->char_specials.stun_ward = STUN_WORD_ROUNDS + STUN_WARD_ROUNDS;
    act("You speak a word of power, and $N stands stunned!", FALSE, ch, 0, victim, TO_CHAR);
    act("$n speaks a word of power, and you stand stunned!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
    act("$n speaks a word of power, and $N stands stunned!", FALSE, ch, 0, victim, TO_NOTVICT);
    return;

  case SPELL_HASTE:
    marker = TRUE;
    af[0].duration = 2;
    accum_duration = TRUE;
    to_vict = "The world around you seems to slow down.";
    to_room = "$n starts to move with a blur.";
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

    if (AFF_FLAGGED(victim, AFF_OUTLINED)) {
      act("The pale light around $N shines on.", FALSE, ch, 0, victim, TO_CHAR | TO_SLEEP);
      return;
    }

    af[0].duration = 12 + (GET_LEVEL(ch) / 4);
    af[0].modifier = 40;
    af[0].location = APPLY_AC;
    SET_BIT_AR(af[0].bitvector, AFF_INVISIBLE);
    accum_duration = TRUE;
    to_vict = "You vanish.";
    to_room = "$n slowly fades out of existence.";
    break;

  case SPELL_POISON:
    if (!pk_allowed(ch, victim)) {
      send_to_char(ch, "Player killing is not permitted.\r\n");
      return;
    }
    switch (poison_char(ch, victim, level, spell_save_dc(ch, level))) {
    case POISON_NO_EFFECT:
    case POISON_RESISTED:
      send_to_char(ch, "%s", CONFIG_NOEFFECT);
      break;
    }
    /* A monster knows who did this, whether or not it worked. */
    if (!IS_NPC(ch))
      provoke(ch, victim);
    return;

  case SPELL_PROT_FROM_EVIL:
    af[0].duration = 24;
    SET_BIT_AR(af[0].bitvector, AFF_PROTECT_EVIL);
    accum_duration = TRUE;
    to_vict = "You feel invulnerable!";
    break;

  case SPELL_LESSER_REGENERATION:
  case SPELL_GREATER_REGENERATION:
    start_regeneration(ch, victim, add_healing_power(ch, regeneration_points(spellnum, level)));
    return;

  case SPELL_PROT_FROM_ELEMENTS:
    marker = TRUE;
    af[0].duration = 24;
    accum_duration = TRUE;
    to_vict = "Fire, cold and lightning seem to keep their distance from you.";
    break;

  case SPELL_SPIRIT_GUARDIANS:
    if (victim != ch) {
      send_to_char(ch, "The spirits will only guard the one who calls them.\r\n");
      return;
    }
    /* Nobody below level 41 has guardians and a sanctuary at once. One from an
     * item stays. */
    if (!greater_guardians(victim)) {
      affect_from_char(victim, SPELL_SANCTUARY);
      affect_from_char(victim, SPELL_GREATER_SANCTUARY);
      if (AFF_FLAGGED(victim, AFF_SANCTUARY)) {
        send_to_char(ch, "The spirits cannot reach you through your sanctuary.\r\n");
        return;
      }
    }
    marker = TRUE;
    af[0].duration = 4;
    accum_duration = TRUE;
    to_vict = "Spirits rise up and circle around you.";
    to_room = "Spirits rise up and circle around $n.";
    break;

  case SPELL_SANCTUARY:
  case SPELL_GREATER_SANCTUARY:
    if (spellnum == SPELL_SANCTUARY && affected_by_spell(victim, SPELL_GREATER_SANCTUARY)) {
      send_to_char(ch, "A greater sanctuary is already there.\r\n");
      return;
    }
    if (spellnum == SPELL_GREATER_SANCTUARY)
      affect_from_char(victim, SPELL_SANCTUARY);
    if (affected_by_spell(victim, SPELL_SPIRIT_GUARDIANS) && !greater_guardians(victim)) {
      affect_from_char(victim, SPELL_SPIRIT_GUARDIANS);
      send_to_char(victim, "Your spirit guardians make way for the sanctuary.\r\n");
    }
    af[0].duration = 4;
    SET_BIT_AR(af[0].bitvector, AFF_SANCTUARY);

    accum_duration = TRUE;
    if (spellnum == SPELL_GREATER_SANCTUARY) {
      to_vict = "A bright white aura momentarily surrounds you.";
      to_room = "$n is surrounded by a bright white aura.";
    } else {
      to_vict = "A white aura momentarily surrounds you.";
      to_room = "$n is surrounded by a white aura.";
    }
    break;

  case SPELL_SLEEP:
    if ((CONFIG_PK_SETTING == CONFIG_PK_OFF) && !IS_NPC(ch) && !IS_NPC(victim))
      return;
    if (MOB_FLAGGED(victim, MOB_NOSLEEP))
      return;
    if (race_resists_sleep(victim)) {
      act("$N cannot be put to sleep by magic.", FALSE, ch, 0, victim, TO_CHAR);
      if (ch != victim)
        act("$n tries to put you to sleep, but such magic has no hold on you.", FALSE, ch, 0, victim, TO_VICT);
      return;
    }
    if (mag_savingthrow(ch, victim, savetype, level))
      return;

    af[0].duration = 4 + (GET_LEVEL(ch) / 4);
    SET_BIT_AR(af[0].bitvector, AFF_SLEEP);

    if (GET_POS(victim) > POS_SLEEPING) {
      send_to_char(victim, "You feel very sleepy...  Zzzz......\r\n");
      act("$n goes to sleep.", TRUE, victim, 0, 0, TO_ROOM);
      GET_POS(victim) = POS_SLEEPING;
    }
    break;

  case SPELL_LESSER_MANA_SHIELD:
  case SPELL_MANA_SHIELD:
  case SPELL_GREATER_MANA_SHIELD:
  case SPELL_FIRE_SHIELD:
  case SPELL_ICE_SHIELD:
  case SPELL_STORM_SHIELD:
  case SPELL_RUNE_WARDING:
    /* A scroll can be pointed at someone else. */
    if (victim != ch)
      send_to_char(ch, "That spell can only protect the one who casts it.\r\n");
    else
      raise_shield(ch, spellnum, level, 100);
    return;

  case SPELL_FORCE_WALL:
    /* A friend's own shield may be the better one. */
    if (victim != ch && (shield_points(victim) >= shield_strength(spellnum, level) / 2 || mirror_images(victim))) {
      act("$N is better protected as $E is.", FALSE, ch, 0, victim, TO_CHAR);
      return;
    }
    raise_shield(victim, spellnum, level, victim == ch ? 100 : 50);
    if (victim != ch)
      act("You put a wall between $N and the world.", FALSE, ch, 0, victim, TO_CHAR);
    return;

  case SPELL_MIRROR_IMAGE:
    if (victim != ch) {
      send_to_char(ch, "That spell can only protect the one who casts it.\r\n");
      return;
    }
    replace_shield(ch, spellnum, mirror_image_count(level));
    send_to_char(ch, "%d copies of you step out of the air.\r\n", mirror_images(ch));
    act("Copies of $n step out of the air!", TRUE, ch, 0, 0, TO_ROOM);
    return;

  case SPELL_STRENGTH:
    if (GET_STR(victim) >= MAX_SCORE && !affected_by_spell(victim, SPELL_STRENGTH))
      return;

    af[0].location = APPLY_STR;
    af[0].duration = (GET_LEVEL(ch) / 2) + 4;
    af[0].modifier = 1 + (level > 18);

    /* Casting it again starts the time over. A weaker cast takes nothing away
     * from a stronger one, and the two never add up. */
    for (old = victim->affected; old; old = old->next)
      if (old->spell == SPELL_STRENGTH) {
        af[0].duration = MAX(af[0].duration, old->duration);
        af[0].modifier = MAX(af[0].modifier, MIN(old->modifier, 2));
      }
    affect_from_char(victim, SPELL_STRENGTH);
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

  if (is_protective_affect(spellnum))
    for (i = 0; i < MAX_SPELL_AFFECTS; i++)
      af[i].duration = race_spell_hours(victim, af[i].duration);

  for (i = 0; i < MAX_SPELL_AFFECTS; i++)
    if (af[i].bitvector[0] || af[i].bitvector[1] ||
        af[i].bitvector[2] || af[i].bitvector[3] ||
        (af[i].location != APPLY_NONE) || (marker && i == 0))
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

/* Whether an area spell or skill, or the extra hits of a multitarget spell,
 * used by ch leaves tch alone. A player's, or a player's pet's, hits every
 * monster except pets and the ones nobody may attack. A monster's hits only
 * players. */
bool spared_by_area_attack(struct char_data *ch, struct char_data *tch, int attacknum)
{
  if (tch == ch)
    return TRUE;
  if (attacknum == SPELL_EARTHQUAKE && AFF_FLAGGED(tch, AFF_FLYING))
    return TRUE;

  if (IS_NPC(ch) && !is_player_pet(ch))
    return IS_NPC(tch) || GET_LEVEL(tch) >= LVL_IMMORT;

  return !IS_NPC(tch) || AFF_FLAGGED(tch, AFF_CHARM) || MOB_FLAGGED(tch, MOB_NOKILL) ||
         shopkeeper_is_protected(tch);
}

/* How many levels below the caster someone has to be for a holy word to daze. */
#define HOLY_WORD_LEVELS 5

/* Every spell that affects an area (room) runs through here.  These are
 * generally offensive spells.  This calls mag_damage to do the actual damage.
 * All spells listed here must also have a case in mag_damage() in order for
 * them to work. */
void mag_areas(int level, struct char_data *ch, int spellnum, int savetype)
{
  struct char_data *tch, *next_tch;
  const char *to_char = NULL, *to_room = NULL;
  room_rnum room;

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
    to_char = "You hurl a ball of fire that fills the room with flames!";
    to_room = "$n hurls a ball of fire that fills the room with flames!";
    break;
  case SPELL_ICE_STORM:
    to_char = "You raise your arms and great hailstones hammer down all around you!";
    to_room = "$n raises $s arms and great hailstones hammer down all around!";
    break;
  case SPELL_FLAME_STRIKE:
    to_char = "You call upon the heavens and columns of holy fire roar down!";
    to_room = "$n calls upon the heavens and columns of holy fire roar down!";
    break;
  case SPELL_HOLY_WORD:
    to_char = "You speak a holy word, and the air itself rings with it!";
    to_room = "$n speaks a holy word, and the air itself rings with it!";
    break;
  }

  begin_rescue_action();
  if (to_char != NULL)
    act(to_char, FALSE, ch, 0, 0, TO_CHAR);
  if (to_room != NULL)
    act(to_room, FALSE, ch, 0, 0, TO_ROOM);

  room = IN_ROOM(ch);
  for (tch = world[room].people; tch; tch = next_tch) {
    /* A script set off by the last victim can move the next one, whose
     * neighbours are then in another room. */
    if (IN_ROOM(tch) != room)
      break;
    next_tch = tch->next_in_room;

    if (spared_by_area_attack(ch, tch, spellnum))
      continue;
    /* Doesn't matter if they die here so we don't check. -gg 6/24/98 */
    mag_damage(level, ch, tch, spellnum, savetype);

    /* A holy word dazes the weaker ones, if they are still there. */
    if (spellnum == SPELL_HOLY_WORD && !DEAD(tch) && IN_ROOM(tch) == room && FIGHTING(tch) &&
        GET_LEVEL(tch) + HOLY_WORD_LEVELS <= level) {
      act("$N reels from the holy word!", FALSE, ch, 0, tch, TO_CHAR);
      act("You reel from the holy word!", FALSE, ch, 0, tch, TO_VICT | TO_SLEEP);
      act("$N reels from the holy word!", FALSE, ch, 0, tch, TO_NOTVICT);
      tch->char_specials.dazed = TRUE;
    }
  }
  end_rescue_action();
}

/* The most hits any multitarget spell has. */
#define MAX_SPELL_HITS 5

/* How many hits a multitarget spell has. No more than MAX_SPELL_HITS. */
static int spell_hit_count(int spellnum)
{
  switch (spellnum) {
  case SPELL_SCORCHING_RAY:
  case SPELL_COLOR_SPRAY:
    return 3;
  case SPELL_CHAIN_LIGHTNING:
    return 5;
  }
  return 1;
}

/* Whether two characters are the same, or in one group. A charmed follower
 * counts as its master. */
static bool on_same_side(struct char_data *one, struct char_data *two)
{
  if (AFF_FLAGGED(one, AFF_CHARM) && one->master)
    one = one->master;
  if (AFF_FLAGGED(two, AFF_CHARM) && two->master)
    two = two->master;
  return one == two || (GROUP(one) && GROUP(one) == GROUP(two));
}

/* Multitarget spells have a fixed number of hits, each with its own save. The
 * first goes to victim and the next ones to others in the room who are fighting
 * the caster's side. Hits left over start again at victim. Without a victim, as
 * from a staff, only those fighting the caster's side are hit.
 *
 * To add one, give it a count in spell_hit_count and the damage of one hit in
 * mag_damage. Returns -1 if victim died, otherwise 0. */
int mag_multi(int level, struct char_data *ch, struct char_data *victim,
	      int spellnum, int savetype)
{
  struct char_data *targets[MAX_SPELL_HITS], *tch;
  int hits = spell_hit_count(spellnum), hit, count = 0, next = 0, tries;
  bool victim_died = FALSE;
  room_rnum room;

  if (ch == NULL)
    return (0);

  room = IN_ROOM(ch);
  if (victim)
    targets[count++] = victim;
  for (tch = world[room].people; tch && count < hits; tch = tch->next_in_room)
    if (tch != victim && FIGHTING(tch) && on_same_side(FIGHTING(tch), ch) &&
        !on_same_side(tch, ch) && !spared_by_area_attack(ch, tch, spellnum))
      targets[count++] = tch;

  if (count == 0) {
    send_to_char(ch, "Nobody here is fighting you.\r\n");
    return (0);
  }

  /* A shopkeeper complains and hits back. Once is enough. */
  if (victim && shopkeeper_is_protected(victim))
    hits = 1;

  begin_rescue_action();
  for (hit = 1; hit <= hits; hit++) {
    /* An earlier hit, or a script it set off, can kill or move anyone here. */
    if (DEAD(ch) || IN_ROOM(ch) != room)
      break;
    for (tries = 0; tries < count; tries++, next = (next + 1) % count)
      if (!DEAD(targets[next]) && IN_ROOM(targets[next]) == room)
        break;
    if (tries == count)
      break;

    tch = targets[next];
    next = (next + 1) % count;
    if (spell_damage_hit(level, ch, tch, spellnum, savetype, hit, hits) == -1 && tch == victim)
      victim_died = TRUE;
  }
  end_rescue_action();

  return (victim_died ? -1 : 0);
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
  int healing = 0, move = 0, old_position;

  if (victim == NULL)
    return;

  switch (spellnum) {
  case SPELL_CURE_LIGHT:
    healing = dice(1, 8) + 1 + (level / 4);
    send_to_char(victim, "You feel better.\r\n");
    break;
  case SPELL_CURE_CRITIC:
    healing = dice(3, 8) + 3 + (level / 4);
    send_to_char(victim, "You feel a lot better!\r\n");
    break;
  case SPELL_HEAL:
    healing = 100 + dice(3, 8);
    send_to_char(victim, "A warm feeling floods your body.\r\n");
    break;
  }
  if (ch)
    healing = add_healing_power(ch, healing);
  healing = race_healing(victim, healing);
  old_position = GET_POS(victim);
  GET_HIT(victim) = MIN(GET_MAX_HIT(victim), GET_HIT(victim) + healing);
  GET_MOVE(victim) = MIN(GET_MAX_MOVE(victim), GET_MOVE(victim) + move);
  update_pos(victim);
  if (healing > 0)
    check_rescue_on_recovery(ch, victim, old_position);
}

/* A lesser antidote cures weak and moderate poison. Anything stronger only gets
 * weaker, and then this returns TRUE. */
static bool weaken_poison_for_antidote(struct char_data *ch)
{
  if (poison_level(ch) < POISON_STRONG || !weaken_poison(ch, 2))
    return FALSE;

  act("A warm feeling spreads through your body, and the poison loses some of its grip.",
      FALSE, ch, 0, 0, TO_CHAR);
  act("$n looks a little better.", TRUE, ch, 0, 0, TO_ROOM);
  return TRUE;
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
  case SPELL_LESSER_ANTIDOTE:
    if (spellnum == SPELL_LESSER_ANTIDOTE && weaken_poison_for_antidote(victim))
      return;
    if (!cure_poison(victim)) {
      send_to_char(ch, "%s", CONFIG_NOEFFECT);
      return;
    }
    act("A warm feeling runs through your body!", FALSE, victim, 0, ch, TO_CHAR);
    act("$n looks better.", TRUE, victim, 0, ch, TO_ROOM);
    return;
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

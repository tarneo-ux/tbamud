/**************************************************************************
*  File: potion.c                                          Part of tbaMUD *
*  Usage: Potion poisoning, from too many healing and mana potions.       *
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
#include "handler.h"
#include "db.h"
#include "d20.h"
#include "spells.h"
#include "gather.h"
#include "potion.h"

/* Does a spell give back hit points or mana? */
bool spell_restores(int spellnum)
{
  if (spellnum < 1 || spellnum > TOP_SPELL_DEFINE)
    return FALSE;

  return HAS_SPELL_ROUTINE(spellnum, MAG_POINTS) || spellnum == SPELL_GROUP_HEAL;
}

/* Is this a potion that counts towards the limit? */
bool potion_restores(struct obj_data *potion)
{
  int i;

  for (i = 1; i <= 3; i++)
    if (spell_restores(GET_OBJ_VAL(potion, i)))
      return TRUE;

  return FALSE;
}

/* Potions do not say which tier they are, and most were never brewed. So go by
 * how much one restores, on the scale of those that alchemists make. */
int potion_tier(struct obj_data *potion)
{
  static const int most[NUM_TIERS - 1] = { 40, 70, 95, 140 };
  int i, tier, amount = 0, level = GET_OBJ_VAL(potion, 0), e = effective_level(level);

  for (i = 1; i <= 3; i++)
    switch (GET_OBJ_VAL(potion, i)) {
    case SPELL_CURE_LIGHT:
      amount += 4 + MIN(5, e);
      break;
    case SPELL_CURE_CRITIC:
      amount += 18 + MIN(20, e);
      break;
    case SPELL_HEAL:
    case SPELL_GROUP_HEAL:
      amount += 15 * e;
      break;
    case SPELL_RESTORE_MANA:
      amount += RESTORED_MANA(level);
      break;
    }

  if (!amount)                  /* A psionic power */
    return level_tier(level);

  for (tier = 1; tier < NUM_TIERS && amount > most[tier - 1]; tier++);

  return tier;
}

/* Only a character's own constitution counts, not what equipment adds. */
int safe_potions(struct char_data *ch)
{
  return SAFE_POTIONS + (ch->real_abils.con >= STRONG_STOMACH ? 1 : 0);
}

/* How many potions ch has had in the last game hour. */
int recent_potions(struct char_data *ch)
{
  time_t now = time(0);
  int i, count = 0;

  for (i = 0; i < POTION_MEMORY; i++)
    if (GET_POTION_TIME(ch, i) && now - GET_POTION_TIME(ch, i) < SECS_PER_MUD_HOUR)
      count++;

  return count;
}

/* The oldest is forgotten to make room. */
static void remember_potion(struct char_data *ch)
{
  int i, oldest = 0;

  for (i = 1; i < POTION_MEMORY; i++)
    if (GET_POTION_TIME(ch, i) < GET_POTION_TIME(ch, oldest))
      oldest = i;

  GET_POTION_TIME(ch, oldest) = time(0);
}

bool potion_sick(struct char_data *ch)
{
  return affected_by_spell(ch, SPELL_POTION_POISON) ? TRUE : FALSE;
}

/* This is not the poison of spiders and daggers, so nobody is immune to it. */
static void poison_with_potions(struct char_data *ch)
{
  struct affected_type af;
  int loss = MIN(MAX(1, GET_MAX_HIT(ch) / 10), GET_HIT(ch) - 1);

  new_affect(&af);
  af.spell = SPELL_POTION_POISON;
  af.duration = POTION_POISON_HOURS;
  af.modifier = -2;
  af.location = APPLY_STR;
  affect_to_char(ch, &af);
  af.location = APPLY_HITROLL;
  affect_to_char(ch, &af);

  if (loss > 0)
    GET_HIT(ch) -= loss;

  send_to_char(ch, "\tRYour stomach heaves, and the potion comes back up. You have potion poisoning!\tn\r\n");
  act("$n doubles over and is violently sick.", TRUE, ch, 0, 0, TO_ROOM);
}

/* Someone with potion poisoning gets nothing from another healing or mana
 * potion, so keep them from wasting one. If it does something else as well,
 * they can still drink it for that. */
bool refuses_potion(struct char_data *ch, struct obj_data *potion)
{
  int i;

  if (!potion_sick(ch) || !potion_restores(potion))
    return FALSE;

  for (i = 1; i <= 3; i++)
    if (GET_OBJ_VAL(potion, i) > 0 && !spell_restores(GET_OBJ_VAL(potion, i)))
      return FALSE;

  send_to_char(ch, "You are too sick from potions for that to do you any good. "
      "An antidote would help.\r\n");
  return TRUE;
}

/* Count a potion that ch drinks. FALSE if it is one too many and is lost. */
bool keeps_potion_down(struct char_data *ch, struct obj_data *potion)
{
  int count, safe;

  if (IS_NPC(ch) || !potion_restores(potion) || potion_sick(ch))
    return TRUE;

  remember_potion(ch);
  count = recent_potions(ch);
  safe = safe_potions(ch);

  if (count > safe && !saving_throw(ch, SAVE_FORT,
      12 + 3 * potion_tier(potion) + 5 * (count - safe - 1))) {
    poison_with_potions(ch);
    return FALSE;
  }

  if (count >= safe)
    send_to_char(ch, "\tyYour stomach churns. Another potion so soon could make you ill.\tn\r\n");

  return TRUE;
}

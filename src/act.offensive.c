/**************************************************************************
*  File: act.offensive.c                                   Part of tbaMUD *
*  Usage: Player-level commands of an offensive nature.                   *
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
#include "interpreter.h"
#include "handler.h"
#include "db.h"
#include "spells.h"
#include "act.h"
#include "fight.h"
#include "mud_event.h"
#include "quest.h"
#include "race.h"
#include "hybrid.h"
#include "hunter.h"
#include "constants.h"
#include "shop.h"

ACMD(do_assist)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *helpee, *opponent;

  if (FIGHTING(ch)) {
    send_to_char(ch, "You're already fighting!  How can you assist someone else?\r\n");
    return;
  }
  one_argument(argument, arg);

  if (!*arg)
    send_to_char(ch, "Whom do you wish to assist?\r\n");
  else if (!(helpee = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM)))
    send_to_char(ch, "%s", CONFIG_NOPERSON);
  else if (helpee == ch)
    send_to_char(ch, "You can't help yourself any more than this!\r\n");
  else {
    /*
     * Hit the same enemy the person you're helping is.
     */
    if (FIGHTING(helpee))
      opponent = FIGHTING(helpee);
    else
      for (opponent = world[IN_ROOM(ch)].people;
	   opponent && (FIGHTING(opponent) != helpee);
	   opponent = opponent->next_in_room);

    if (!opponent)
      act("But nobody is fighting $M!", FALSE, ch, 0, helpee, TO_CHAR);
    else if (!CAN_SEE(ch, opponent))
      act("You can't see who is fighting $M!", FALSE, ch, 0, helpee, TO_CHAR);
         /* prevent accidental pkill */
    else if (!pk_allowed(ch, opponent))
      send_to_char(ch, "You cannot kill other players.\r\n");
    else {
      send_to_char(ch, "You join the fight!\r\n");
      act("$N assists you!", 0, helpee, 0, ch, TO_CHAR);
      act("$n assists $N.", FALSE, ch, 0, helpee, TO_NOTVICT);
      hit(ch, opponent, TYPE_UNDEFINED);
    }
  }
}

ACMD(do_hit)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict;

 one_argument(argument, arg);

  if (!*arg)
    send_to_char(ch, "Hit who?\r\n");
  else if (!(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM)))
    send_to_char(ch, "That player is not here.\r\n");
  else if (vict == ch) {
    send_to_char(ch, "You hit yourself...OUCH!.\r\n");
    act("$n hits $mself, and says OUCH!", FALSE, ch, 0, vict, TO_ROOM);
  } else if (AFF_FLAGGED(ch, AFF_CHARM) && (ch->master == vict))
    act("$N is just such a good friend, you simply can't hit $M.", FALSE, ch, 0, vict, TO_CHAR);
  else {
    if (!pk_allowed(ch, vict)) {
        send_to_char(ch, "Player killing is not allowed.\r\n");
        return;
    }

    if ((GET_POS(ch) == POS_STANDING) && (vict != FIGHTING(ch))) { 
      if (GET_DEX(ch) > GET_DEX(vict) || (GET_DEX(ch) == GET_DEX(vict) && rand_number(1, 2) == 1))  /* if faster */
        hit(ch, vict, TYPE_UNDEFINED);  /* first */
      else hit(vict, ch, TYPE_UNDEFINED);  /* or the victim is first */
        WAIT_STATE(ch, PULSE_VIOLENCE + 2); 
    } else 
      send_to_char(ch, "You're fighting the best you can!\r\n"); 
  } 
}

ACMD(do_kill)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict;

  if (GET_LEVEL(ch) < LVL_GRGOD || IS_NPC(ch) || !PRF_FLAGGED(ch, PRF_NOHASSLE)) {
    do_hit(ch, argument, cmd, subcmd);
    return;
  }
  one_argument(argument, arg);

  if (!*arg) {
    send_to_char(ch, "Kill who?\r\n");
  } else {
    if (!(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM)))
      send_to_char(ch, "That player is not here.\r\n");
    else if (ch == vict)
      send_to_char(ch, "Your mother would be so sad.. :(\r\n");
    else {
      act("You chop $M to pieces!  Ah!  The blood!", FALSE, ch, 0, vict, TO_CHAR);
      act("$N chops you to pieces!", FALSE, vict, 0, ch, TO_CHAR);
      act("$n brutally slays $N!", FALSE, ch, 0, vict, TO_NOTVICT);
      raw_kill(vict, ch);
    }
  }
}

/* Whether ch wields something that can stab a back. */
bool wields_backstabber(struct char_data *ch)
{
  struct obj_data *weapon = GET_EQ(ch, WEAR_WIELD);

  return weapon && GET_OBJ_VAL(weapon, 3) == TYPE_PIERCE - TYPE_HIT;
}

ACMD(do_backstab)
{
  char buf[MAX_INPUT_LENGTH];
  struct char_data *vict;
  int percent, prob;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_BACKSTAB)) {
    send_to_char(ch, "You have no idea how to do that.\r\n");
    return;
  }

  one_argument(argument, buf);

  if (!(vict = get_char_vis(ch, buf, NULL, FIND_CHAR_ROOM))) {
    send_to_char(ch, "Backstab who?\r\n");
    return;
  }
  if (vict == ch) {
    send_to_char(ch, "How can you sneak up on yourself?\r\n");
    return;
  }
  if (!GET_EQ(ch, WEAR_WIELD)) {
    send_to_char(ch, "You need to wield a weapon to make it a success.\r\n");
    return;
  }
  if (!wields_backstabber(ch)) {
    send_to_char(ch, "Only piercing weapons can be used for backstabbing.\r\n");
    return;
  }
  if (FIGHTING(vict)) {
    send_to_char(ch, "You can't backstab a fighting person -- they're too alert!\r\n");
    return;
  }

  if (MOB_FLAGGED(vict, MOB_AWARE) && AWAKE(vict)) {
    act("You notice $N lunging at you!", FALSE, vict, 0, ch, TO_CHAR);
    act("$e notices you lunging at $m!", FALSE, vict, 0, ch, TO_VICT);
    act("$n notices $N lunging at $m!", FALSE, vict, 0, ch, TO_NOTVICT);
    hit(vict, ch, TYPE_UNDEFINED);
    return;
  }

  percent = rand_number(1, 101);	/* 101% is a complete failure */
  prob = GET_SKILL(ch, SKILL_BACKSTAB);

  if (AWAKE(vict) && (percent > prob))
    damage(ch, vict, 0, SKILL_BACKSTAB);
  else
    hit(ch, vict, SKILL_BACKSTAB);

  /* The second stab comes by itself, unless the first one, or a script it set
   * off, ended the fight. */
  if (!DEAD(ch) && !DEAD(vict) && IN_ROOM(ch) == IN_ROOM(vict) && FIGHTING(ch) == vict &&
      GET_POS(ch) >= POS_FIGHTING && wields_backstabber(ch) &&
      rand_number(1, 101) <= GET_SKILL(ch, SKILL_SECOND_BACKSTAB)) {
    act("You twist around $N and stab again!", FALSE, ch, 0, vict, TO_CHAR);
    act("$n twists around you and stabs again!", FALSE, ch, 0, vict, TO_VICT | TO_SLEEP);
    act("$n twists around $N and stabs again!", FALSE, ch, 0, vict, TO_NOTVICT);
    hit(ch, vict, SKILL_SECOND_BACKSTAB);
  }

  WAIT_STATE(ch, 2 * PULSE_VIOLENCE);
}

/* A backstab during a fight, on whoever ch fights or on someone else fighting. */
ACMD(do_circle)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_CIRCLE)) {
    send_to_char(ch, "You have no idea how to do that.\r\n");
    return;
  }

  one_argument(argument, arg);

  if (!*arg && FIGHTING(ch) && IN_ROOM(ch) == IN_ROOM(FIGHTING(ch)))
    vict = FIGHTING(ch);
  else if (!(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM))) {
    send_to_char(ch, "Circle who?\r\n");
    return;
  }
  if (vict == ch) {
    send_to_char(ch, "You turn in a circle, but your back stays behind you.\r\n");
    return;
  }
  if (!wields_backstabber(ch)) {
    send_to_char(ch, "You need to wield a piercing weapon to circle someone.\r\n");
    return;
  }
  if (!FIGHTING(vict) && FIGHTING(ch) != vict) {
    send_to_char(ch, "You can only circle someone during a fight.  Try a backstab.\r\n");
    return;
  }

  /* 101% is a complete failure */
  if (AWAKE(vict) && rand_number(1, 101) > GET_SKILL(ch, SKILL_CIRCLE))
    damage(ch, vict, 0, SKILL_CIRCLE);
  else
    hit(ch, vict, SKILL_CIRCLE);

  WAIT_STATE(ch, 3 * PULSE_VIOLENCE);
}

ACMD(do_order)
{
  char name[MAX_INPUT_LENGTH], message[MAX_INPUT_LENGTH];
  bool found = FALSE;
  struct char_data *vict;
  struct follow_type *k;

  half_chop(argument, name, message);

  if (!*name || !*message)
    send_to_char(ch, "Order who to do what?\r\n");
  else if (!(vict = get_char_vis(ch, name, NULL, FIND_CHAR_ROOM)) && !is_abbrev(name, "followers"))
    send_to_char(ch, "That person isn't here.\r\n");
  else if (ch == vict)
    send_to_char(ch, "You obviously suffer from skitzofrenia.\r\n");
  else {
    if (AFF_FLAGGED(ch, AFF_CHARM)) {
      send_to_char(ch, "Your superior would not aprove of you giving orders.\r\n");
      return;
    }
    if (vict) {
      char buf[MAX_STRING_LENGTH];

      snprintf(buf, sizeof(buf), "$N orders you to '%s'", message);
      act(buf, FALSE, vict, 0, ch, TO_CHAR);
      act("$n gives $N an order.", FALSE, ch, 0, vict, TO_ROOM);

      if ((vict->master != ch) || !AFF_FLAGGED(vict, AFF_CHARM))
        act("$n has an indifferent look.", FALSE, vict, 0, 0, TO_ROOM);
      else {
        send_to_char(ch, "%s", CONFIG_OK);
        command_interpreter(vict, message);
      }
    } else {			/* This is order "followers" */
      char buf[MAX_STRING_LENGTH];

      snprintf(buf, sizeof(buf), "$n issues the order '%s'.", message);
      act(buf, FALSE, ch, 0, 0, TO_ROOM);

      for (k = ch->followers; k; k = k->next) {
        if (IN_ROOM(ch) == IN_ROOM(k->follower))
          if (AFF_FLAGGED(k->follower, AFF_CHARM)) {
            found = TRUE;
            command_interpreter(k->follower, message);
          }
      }
      if (found)
        send_to_char(ch, "%s", CONFIG_OK);
      else
        send_to_char(ch, "Nobody here is a loyal subject of yours!\r\n");
    }
  }
}

ACMD(do_flee)
{
  int i, attempt, loss;
  struct char_data *was_fighting;

  if (GET_POS(ch) < POS_FIGHTING) {
    send_to_char(ch, "You are in pretty bad shape, unable to flee!\r\n");
    return;
  }

  for (i = 0; i < 6; i++) {
    attempt = rand_number(0, DIR_COUNT - 1); /* Select a random direction */
    if (CAN_GO(ch, attempt) &&
	!ROOM_FLAGGED(EXIT(ch, attempt)->to_room, ROOM_DEATH)) {
      act("$n panics, and attempts to flee!", TRUE, ch, 0, 0, TO_ROOM);
      was_fighting = FIGHTING(ch);
      if (do_simple_move(ch, attempt, TRUE)) {
	send_to_char(ch, "You flee head over heels.\r\n");
        if (was_fighting && !IS_NPC(ch)) {
	  loss = GET_MAX_HIT(was_fighting) - GET_HIT(was_fighting);
	  loss *= GET_LEVEL(was_fighting);
	  gain_exp(ch, -loss);
        }
      if (FIGHTING(ch)) 
        stop_fighting(ch); 
      if (was_fighting && ch == FIGHTING(was_fighting))
        stop_fighting(was_fighting); 
      } else {
	act("$n tries to flee, but can't!", TRUE, ch, 0, 0, TO_ROOM);
      }
      return;
    }
  }
  send_to_char(ch, "PANIC!  You couldn't escape!\r\n");
}

ACMD(do_bash)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict;
  int percent, prob;

  one_argument(argument, arg);

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_BASH)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (ROOM_FLAGGED(IN_ROOM(ch), ROOM_PEACEFUL)) {
    send_to_char(ch, "This room just has such a peaceful, easy feeling...\r\n");
    return;
  }
  if (!GET_EQ(ch, WEAR_WIELD)) {
    send_to_char(ch, "You need to wield a weapon to make it a success.\r\n");
    return;
  }
  if (!(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM))) {
    if (FIGHTING(ch) && IN_ROOM(ch) == IN_ROOM(FIGHTING(ch))) {
      vict = FIGHTING(ch);
    } else {
      send_to_char(ch, "Bash who?\r\n");
      return;
    }
  }
  if (vict == ch) {
    send_to_char(ch, "Aren't we funny today...\r\n");
    return;
  }
  if (MOB_FLAGGED(vict, MOB_NOKILL)) {
    send_to_char(ch, "This mob is protected.\r\n");
    return;
  }

  percent = rand_number(1, 101);	/* 101% is a complete failure */
  prob = race_bash_chance(vict, GET_SKILL(ch, SKILL_BASH));

  if (MOB_FLAGGED(vict, MOB_NOBASH) || has_power(vict, POWER_EMPTY_STEP))
    percent = 101;

  if (percent > prob) {
    damage(ch, vict, 0, SKILL_BASH);
    GET_POS(ch) = POS_SITTING;
  } else {
    /*
     * If we bash a player and they wimp out, they will move to the previous
     * room before we set them sitting.  If we try to set the victim sitting
     * first to make sure they don't flee, then we can't bash them!  So now
     * we only set them sitting if they didn't flee. -gg 9/21/98
     */
    if (damage(ch, vict, 1, SKILL_BASH) > 0) {	/* -1 = dead, 0 = miss */
      WAIT_STATE(vict, PULSE_VIOLENCE);
      if (IN_ROOM(ch) == IN_ROOM(vict) && GET_POS(vict) > POS_STUNNED)
        GET_POS(vict) = POS_SITTING;
      answer_blow(vict, ch);
    }
  }
  WAIT_STATE(ch, PULSE_VIOLENCE * 2);
}

ACMD(do_rescue)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict, *tmp_ch;
  int percent, prob;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_RESCUE)) {
    send_to_char(ch, "You have no idea how to do that.\r\n");
    return;
  }

  one_argument(argument, arg);

  if (!(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM))) {
    send_to_char(ch, "Whom do you want to rescue?\r\n");
    return;
  }
  if (vict == ch) {
    send_to_char(ch, "What about fleeing instead?\r\n");
    return;
  }
  if (FIGHTING(ch) == vict) {
    send_to_char(ch, "How can you rescue someone you are trying to kill?\r\n");
    return;
  }
  for (tmp_ch = world[IN_ROOM(ch)].people; tmp_ch &&
       (FIGHTING(tmp_ch) != vict); tmp_ch = tmp_ch->next_in_room);

  if ((FIGHTING(vict) != NULL) && (FIGHTING(ch) == FIGHTING(vict)) && (tmp_ch == NULL)) {
     tmp_ch = FIGHTING(vict);
     if (FIGHTING(tmp_ch) == ch) {
     send_to_char(ch, "You have already rescued %s from %s.\r\n", GET_NAME(vict), GET_NAME(FIGHTING(ch)));
     return;
  }
  }

  if (!tmp_ch) {
    act("But nobody is fighting $M!", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  percent = rand_number(1, 101);	/* 101% is a complete failure */
  prob = GET_SKILL(ch, SKILL_RESCUE);

  if (percent > prob) {
    send_to_char(ch, "You fail the rescue!\r\n");
    return;
  }
  send_to_char(ch, "Banzai!  To the rescue...\r\n");
  act("You are rescued by $N, you are confused!", FALSE, vict, 0, ch, TO_CHAR);
  act("$n heroically rescues $N!", FALSE, ch, 0, vict, TO_NOTVICT);

  /* Engage the rescuer first so the opponent stays in the same fight. */
  if (FIGHTING(ch))
    stop_fighting(ch);
  set_fighting(ch, tmp_ch);

  if (FIGHTING(vict) == tmp_ch)
    stop_fighting(vict);
  if (FIGHTING(tmp_ch))
    stop_fighting(tmp_ch);
  set_fighting(tmp_ch, ch);

  WAIT_STATE(vict, 2 * PULSE_VIOLENCE);
}

/* One attack on every monster in the room. Whom it spares is the same as for an
 * area spell. */
ACMD(do_whirlwind)
{
  struct char_data *tch, *next_tch;
  room_rnum room = IN_ROOM(ch);

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_WHIRLWIND)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }

  if (ROOM_FLAGGED(room, ROOM_PEACEFUL)) {
    send_to_char(ch, "This room just has such a peaceful, easy feeling...\r\n");
    return;
  }

  for (tch = world[room].people; tch; tch = tch->next_in_room)
    if (!spared_by_area_attack(ch, tch, SKILL_WHIRLWIND))
      break;
  if (!tch) {
    send_to_char(ch, "There is nothing here to strike.\r\n");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE * 3);

  /* 101% is a complete failure */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_WHIRLWIND)) {
    send_to_char(ch, "You spin in a wide circle, but lose your footing and strike nothing.\r\n");
    act("$n spins in a wide circle, but loses $s footing.", FALSE, ch, 0, 0, TO_ROOM);
    return;
  }

  send_to_char(ch, "You spin in a wide circle, striking at everything around you!\r\n");
  act("$n spins in a wide circle, striking at everything around $m!", FALSE, ch, 0, 0, TO_ROOM);

  begin_rescue_action();
  for (tch = world[room].people; tch; tch = next_tch) {
    /* A script set off by the last hit can move or kill anyone here. */
    if (DEAD(ch) || IN_ROOM(ch) != room || GET_POS(ch) < POS_FIGHTING || IN_ROOM(tch) != room)
      break;
    next_tch = tch->next_in_room;

    if (!DEAD(tch) && !spared_by_area_attack(ch, tch, SKILL_WHIRLWIND))
      hit(ch, tch, TYPE_UNDEFINED);
  }
  end_rescue_action();
}

/* Do the damage of ch's breath weapon to one enemy. */
static void breathe_on(struct char_data *ch, struct char_data *vict, int breath)
{
  int num = breath_dice(GET_LEVEL(ch));
  int size = breath == SPELL_LIGHTNING_BREATH ? 8 : 6;
  int dc = 10 + GET_LEVEL(ch) / 2 + ABILITY_MOD(GET_CON(ch));
  int rolled = dice(num, size), dam = rolled;

  if (saving_throw(ch, vict, spell_save_type(breath), dc, 0))
    dam /= 2;

  if (CONFIG_DEBUG_MODE >= NRM)
    send_to_char(ch, "\t2[Your %s hits %s: %dd%d = %d, %s %d, damage type %s]\tn\r\n",
      skill_name(breath), GET_NAME(vict), num, size, rolled,
      dam < rolled ? "save halves it to" : "save failed for",
      dam, damage_types[spell_damage_type(breath)]);

  damage(ch, vict, dam, breath);
}

/* An aasimar's daylight: holy light that burns whatever a fireball would hit, and the
 * undead half as much again. */
ACMD(do_daylight)
{
  struct char_data *tch, *next_tch;
  room_rnum room = IN_ROOM(ch);
  int wait, dam;

  if (!race_has_daylight(ch)) {
    send_to_char(ch, "You have no light of your own to give.\r\n");
    return;
  }
  if (ROOM_FLAGGED(room, ROOM_PEACEFUL)) {
    send_to_char(ch, "This room just has such a peaceful, easy feeling...\r\n");
    return;
  }
  if ((wait = breath_wait(ch)) > 0) {
    send_to_char(ch, "Your daylight will be ready in %d second%s.\r\n", wait, wait == 1 ? "" : "s");
    return;
  }
  for (tch = world[room].people; tch; tch = tch->next_in_room)
    if (!spared_by_area_attack(ch, tch, SKILL_DAYLIGHT))
      break;
  if (!tch) {
    send_to_char(ch, "There is nobody here to burn.\r\n");
    return;
  }

  GET_LAST_BREATH(ch) = time(0);
  WAIT_STATE(ch, PULSE_VIOLENCE);
  send_to_char(ch, "You stop holding back the light in you, and it is day!\r\n");
  act("Light breaks out of $n, as bright as day!", FALSE, ch, 0, 0, TO_ROOM);

  begin_rescue_action();
  for (tch = world[room].people; tch; tch = next_tch) {
    /* A script set off by the last victim can move or kill anyone here. */
    if (DEAD(ch) || IN_ROOM(ch) != room || IN_ROOM(tch) != room)
      break;
    next_tch = tch->next_in_room;
    if (DEAD(tch) || spared_by_area_attack(ch, tch, SKILL_DAYLIGHT))
      continue;
    dam = dice(breath_dice(GET_LEVEL(ch)), 6);
    damage(ch, tch, IS_UNDEAD(tch) ? dam * 3 / 2 : dam, SKILL_DAYLIGHT);
  }
  end_rescue_action();
}

/* A dragonborn's breath weapon. Blue breathes a bolt at one enemy, and the
 * others fill the room. It hits whatever a fireball would. */
ACMD(do_breath)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *tch, *next_tch, *vict = NULL;
  room_rnum room = IN_ROOM(ch);
  int breath = race_breath(ch), wait;

  if (!breath) {
    send_to_char(ch, "You take a deep breath. Nothing else happens.\r\n");
    return;
  }

  if (ROOM_FLAGGED(room, ROOM_PEACEFUL)) {
    send_to_char(ch, "This room just has such a peaceful, easy feeling...\r\n");
    return;
  }

  if ((wait = breath_wait(ch)) > 0) {
    send_to_char(ch, "Your breath weapon will be ready in %d second%s.\r\n", wait, wait == 1 ? "" : "s");
    return;
  }

  if (breath == SPELL_LIGHTNING_BREATH) {
    one_argument(argument, arg);
    if (*arg)
      vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM);
    else if (FIGHTING(ch) && IN_ROOM(FIGHTING(ch)) == room)
      vict = FIGHTING(ch);
    if (!vict) {
      send_to_char(ch, "Breathe on whom?\r\n");
      return;
    }
    if (spared_by_area_attack(ch, vict, breath)) {
      send_to_char(ch, "You can't use your breath weapon on %s.\r\n", vict == ch ? "yourself" : HMHR(vict));
      return;
    }
  } else {
    for (tch = world[room].people; tch; tch = tch->next_in_room)
      if (!spared_by_area_attack(ch, tch, breath))
        break;
    if (!tch) {
      send_to_char(ch, "There is nothing here to breathe on.\r\n");
      return;
    }
  }

  GET_LAST_BREATH(ch) = time(0);
  WAIT_STATE(ch, PULSE_VIOLENCE);

  if (vict) {
    breathe_on(ch, vict, breath);
    return;
  }

  switch (breath) {
  case SPELL_FIRE_BREATH:
    send_to_char(ch, "You throw back your head and breathe out a roaring wave of fire!\r\n");
    act("$n throws back $s head and breathes out a roaring wave of fire!", FALSE, ch, 0, 0, TO_ROOM);
    break;
  case SPELL_FROST_BREATH:
    send_to_char(ch, "You throw back your head and breathe out a howling blast of frost!\r\n");
    act("$n throws back $s head and breathes out a howling blast of frost!", FALSE, ch, 0, 0, TO_ROOM);
    break;
  case SPELL_POISON_BREATH:
    send_to_char(ch, "You throw back your head and breathe out a choking green cloud!\r\n");
    act("$n throws back $s head and breathes out a choking green cloud!", FALSE, ch, 0, 0, TO_ROOM);
    break;
  }

  begin_rescue_action();
  for (tch = world[room].people; tch; tch = next_tch) {
    /* A script set off by the last victim can move or kill anyone here. */
    if (DEAD(ch) || IN_ROOM(ch) != room || IN_ROOM(tch) != room)
      break;
    next_tch = tch->next_in_room;

    if (!DEAD(tch) && !spared_by_area_attack(ch, tch, breath))
      breathe_on(ch, tch, breath);
  }
  end_rescue_action();
}

/* Only in a fight with the monster, so this never starts one. */
ACMD(do_disarm)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict;
  struct obj_data *weapon;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_DISARM)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }

  one_argument(argument, arg);

  if (!*arg && FIGHTING(ch) && IN_ROOM(ch) == IN_ROOM(FIGHTING(ch)))
    vict = FIGHTING(ch);
  else if (!(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM))) {
    send_to_char(ch, "Disarm who?\r\n");
    return;
  }
  if (vict == ch) {
    send_to_char(ch, "Try the remove command instead.\r\n");
    return;
  }
  if (!IS_NPC(vict)) {
    send_to_char(ch, "You can only disarm monsters.\r\n");
    return;
  }
  if (FIGHTING(ch) != vict && FIGHTING(vict) != ch) {
    send_to_char(ch, "You aren't fighting them!\r\n");
    return;
  }
  weapon = GET_EQ(vict, WEAR_WIELD);
  if (!weapon || GET_OBJ_TYPE(weapon) != ITEM_WEAPON) {
    act("$N isn't holding a weapon.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }

  /* 101% is a complete failure */
  if (rand_number(1, 101) <= GET_SKILL(ch, SKILL_DISARM) && disarm(vict)) {
    act("You knock $p out of $N's hands!", FALSE, ch, weapon, vict, TO_CHAR);
    act("$n knocks $p out of your hands!", FALSE, ch, weapon, vict, TO_VICT);
    act("$n knocks $p out of $N's hands!", FALSE, ch, weapon, vict, TO_NOTVICT);
  } else {
    act("You try to disarm $N, but $E holds on to $p.", FALSE, ch, weapon, vict, TO_CHAR);
    act("$n tries to disarm you, but you hold on to $p.", FALSE, ch, weapon, vict, TO_VICT);
    act("$n tries to disarm $N, who holds on to $p.", FALSE, ch, weapon, vict, TO_NOTVICT);
  }
  WAIT_STATE(ch, PULSE_VIOLENCE * 2);
}

ACMD(do_kick)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict;
  int percent, prob;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_KICK)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }

  one_argument(argument, arg);

  if (!(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM))) {
    if (FIGHTING(ch) && IN_ROOM(ch) == IN_ROOM(FIGHTING(ch))) {
      vict = FIGHTING(ch);
    } else {
      send_to_char(ch, "Kick who?\r\n");
      return;
    }
  }
  if (vict == ch) {
    send_to_char(ch, "Aren't we funny today...\r\n");
    return;
  }
  /* Every point of armor class makes a kick 2% less likely to land, but a kick
   * ignores 80% of armor. 101% is a complete failure */
  percent = ((compute_armor_class(vict) - 10) * 2) / 5 + rand_number(1, 101);
  prob = GET_SKILL(ch, SKILL_KICK);

  if (percent > prob) {
    damage(ch, vict, 0, SKILL_KICK);
  } else if (damage(ch, vict, GET_LEVEL(ch) / 2, SKILL_KICK) > 0)
    answer_blow(vict, ch);

  WAIT_STATE(ch, PULSE_VIOLENCE * 3);
}

/* Seconds before a bandage can heal the same person again. */
#define BANDAGE_DELAY 60

/* Heals wounds outside a fight. Someone dying is brought back to 0 hit points
 * first, and that much works at any time. */
ACMD(do_bandage)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data * vict;
  int percent, prob, old_position;
  bool dying, too_soon;
  time_t now = time(0);

  if (!GET_SKILL(ch, SKILL_BANDAGE))
  {
    send_to_char(ch, "You are unskilled in the art of bandaging.\r\n");
    return;
  }

  if (GET_POS(ch) != POS_STANDING) {
    send_to_char(ch, "You are not in a proper position for that!\r\n");
    return;
  }

  one_argument(argument, arg);

  if (!(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM))) {
    send_to_char(ch, "Who do you want to bandage?\r\n");
    return;
  }

  if (DEAD(vict)) {
    act("$N is beyond your help.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }

  dying = GET_HIT(vict) < 0;
  too_soon = vict->char_specials.bandaged && now < vict->char_specials.bandaged + BANDAGE_DELAY;

  if (!dying) {
    if (GET_HIT(vict) >= GET_MAX_HIT(vict)) {
      if (vict == ch)
        send_to_char(ch, "You have no wounds to bandage.\r\n");
      else
        act("$N has no wounds to bandage.", FALSE, ch, 0, vict, TO_CHAR);
      return;
    }
    if (FIGHTING(vict)) {
      act("You can't bandage $N in the middle of a fight!", FALSE, ch, 0, vict, TO_CHAR);
      return;
    }
    if (IS_YIELDED(vict)) {
      if (vict == ch)
        send_to_char(ch, "No bandage closes a wound of yours.  Only a kill does.\r\n");
      else
        act("No bandage closes $N's wounds.", FALSE, ch, 0, vict, TO_CHAR);
      return;
    }
    if (too_soon) {
      if (vict == ch)
        send_to_char(ch, "Your wounds were bandaged only a moment ago.\r\n");
      else
        act("$N was bandaged only a moment ago.", FALSE, ch, 0, vict, TO_CHAR);
      return;
    }
  }

  WAIT_STATE(ch, PULSE_VIOLENCE * 2);

  percent = rand_number(1, 101);        /* 101% is a complete failure */
  prob = GET_SKILL(ch, SKILL_BANDAGE);

  if (percent > prob) {
    act("Your attempt to bandage fails.", FALSE, ch, 0, 0, TO_CHAR);
    if (vict == ch)
      act("$n tries to bandage $mself, but fails miserably.", TRUE, ch, 0, 0, TO_ROOM);
    else
      act("$n tries to bandage $N, but fails miserably.", TRUE, ch,
        0, vict, TO_NOTVICT);
    if (dying)
      damage(vict, vict, 2, TYPE_SUFFERING);
    return;
  }

  if (vict == ch) {
    send_to_char(ch, "You bandage your wounds, and feel a bit better.\r\n");
    act("$n bandages $s wounds, and looks a bit better now.", TRUE, ch, 0, 0, TO_ROOM);
  } else {
    act("You successfully bandage $N.", FALSE, ch, 0, vict, TO_CHAR);
    act("$n bandages $N, who looks a bit better now.", TRUE, ch, 0,
      vict, TO_NOTVICT);
    act("Someone bandages you, and you feel a bit better now.",
           FALSE, ch, 0, vict, TO_VICT);
  }
  old_position = GET_POS(vict);
  if (dying)
    GET_HIT(vict) = 0;
  /* It keeps someone who gave in to the darklight from dying, and no more. */
  if (!too_soon && !IS_YIELDED(vict)) {
    GET_HIT(vict) = MIN(GET_MAX_HIT(vict), GET_HIT(vict) + dice(1, 8) + GET_LEVEL(ch));
    vict->char_specials.bandaged = now;
  }
  update_pos(vict);
  check_rescue_on_recovery(ch, vict, old_position);
}

/* How many hits a coat of poison on a weapon lasts for. */
#define POISON_HITS 5

/* The slashing or piercing weapon ch names, or wields if there is no name. If
 * there is none, tell ch what is wrong with trying to do this to it. */
static struct obj_data *find_blade(struct char_data *ch, char *argument, const char *verb)
{
  char arg[MAX_INPUT_LENGTH];
  struct obj_data *weapon;

  one_argument(argument, arg);

  if (!*arg)
    weapon = GET_EQ(ch, WEAR_WIELD);
  else if (!(weapon = get_obj_in_equip_vis(ch, arg, NULL, ch->equipment)))
    weapon = get_obj_in_list_vis(ch, arg, NULL, ch->carrying);

  if (!weapon) {
    if (*arg)
      send_to_char(ch, "You don't have that.\r\n");
    else
      send_to_char(ch, "Which weapon do you want to %s?\r\n", verb);
    return NULL;
  }
  if (GET_OBJ_TYPE(weapon) != ITEM_WEAPON || weapon_mastery(weapon) == SKILL_BLUDGEONING) {
    send_to_char(ch, "You can only %s a slashing or piercing weapon.\r\n", verb);
    return NULL;
  }
  return weapon;
}

ACMD(do_poison)
{
  struct obj_data *weapon;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_POISON_BLADE)) {
    send_to_char(ch, "You know nothing about poisoning a blade.\r\n");
    return;
  }
  if (FIGHTING(ch)) {
    send_to_char(ch, "You can't do that in the middle of a fight!\r\n");
    return;
  }

  if (!(weapon = find_blade(ch, argument, "poison")))
    return;

  WAIT_STATE(ch, PULSE_VIOLENCE * 2);

  /* 101% is a complete failure */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_POISON_BLADE)) {
    act("You try to coat $p with poison, but it runs off.", FALSE, ch, weapon, 0, TO_CHAR);
    return;
  }

  weapon->poison_hits = POISON_HITS;
  weapon->poison_level = GET_LEVEL(ch);
  act("You coat $p with poison.", FALSE, ch, weapon, 0, TO_CHAR);
  act("$n coats $p with poison.", TRUE, ch, weapon, 0, TO_ROOM);
}

/* How many hits a sharp edge lasts for. */
#define SHARP_HITS 50

ACMD(do_sharpen)
{
  struct obj_data *weapon;
  int bonus = GET_LEVEL(ch) >= 25 ? 3 : GET_LEVEL(ch) >= 15 ? 2 : 1;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_SHARPEN_BLADE)) {
    send_to_char(ch, "You would only ruin the blade.\r\n");
    return;
  }
  if (FIGHTING(ch)) {
    send_to_char(ch, "You can't do that in the middle of a fight!\r\n");
    return;
  }
  if (!(weapon = find_blade(ch, argument, "sharpen")))
    return;
  if (weapon->sharp_hits && (weapon->sharp_bonus > bonus ||
      (weapon->sharp_bonus == bonus && weapon->sharp_hits == SHARP_HITS))) {
    act("$p is already as sharp as you can make it.", FALSE, ch, weapon, 0, TO_CHAR);
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE * 2);

  /* 101% is a complete failure */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_SHARPEN_BLADE)) {
    act("You work on $p, but it gets no sharper.", FALSE, ch, weapon, 0, TO_CHAR);
    return;
  }

  weapon->sharp_hits = SHARP_HITS;
  weapon->sharp_bonus = bonus;
  act("You put a keen edge on $p.", FALSE, ch, weapon, 0, TO_CHAR);
  act("$n sharpens $p.", TRUE, ch, weapon, 0, TO_ROOM);
}

ACMD(do_treat)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict;
  bool weaker;
  int dc;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_TREAT_POISON)) {
    send_to_char(ch, "You have no idea how to treat poison.\r\n");
    return;
  }
  if (FIGHTING(ch)) {
    send_to_char(ch, "You can't treat poison in the middle of a fight!\r\n");
    return;
  }

  one_argument(argument, arg);

  if (!*arg)
    vict = ch;
  else if (!(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM))) {
    send_to_char(ch, "Who do you want to treat?\r\n");
    return;
  }

  if (DEAD(vict)) {
    act("$N is beyond your help.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (FIGHTING(vict)) {
    act("You can't treat $N in the middle of a fight!", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (!poison_level(vict)) {
    if (vict == ch)
      send_to_char(ch, "You are not poisoned.\r\n");
    else
      act("$N is not poisoned.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (poison_was_treated(vict)) {
    if (vict == ch)
      send_to_char(ch, "Your poison has been treated already.  Only a spell or an antidote can do more.\r\n");
    else
      act("$N has been treated already.  Only a spell or an antidote can do more.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE * 2);

  /* 101% is a complete failure */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_TREAT_POISON)) {
    send_to_char(ch, "You fail to draw out any of the poison.\r\n");
    if (vict == ch)
      act("$n tries to treat $s poison, but fails.", TRUE, ch, 0, 0, TO_ROOM);
    else {
      act("$n tries to treat your poison, but fails.", FALSE, ch, 0, vict, TO_VICT);
      act("$n tries to treat $N's poison, but fails.", TRUE, ch, 0, vict, TO_NOTVICT);
    }
    return;
  }

  if (vict == ch) {
    send_to_char(ch, "You draw some of the poison out of your blood.\r\n");
    act("$n treats $s own poison.", TRUE, ch, 0, 0, TO_ROOM);
  } else {
    act("You draw some of the poison out of $N's blood.", FALSE, ch, 0, vict, TO_CHAR);
    act("$n draws some of the poison out of your blood.", FALSE, ch, 0, vict, TO_VICT | TO_SLEEP);
    act("$n treats $N's poison.", TRUE, ch, 0, vict, TO_NOTVICT);
  }

  /* The save is against the poison as it was given, with the healer's help. */
  dc = poison_dc(vict);
  if (saving_throw(ch, vict, SAVING_FORT, dc, GET_LEVEL(ch) / 10)) {
    cure_poison(vict);
    if (vict != ch)
      act("$N shakes off the rest of the poison.", FALSE, ch, 0, vict, TO_CHAR);
    act("You shake off the rest of the poison.", FALSE, vict, 0, 0, TO_CHAR);
    return;
  }

  weaker = weaken_poison(vict, 2);
  mark_poison_treated(vict);
  if (vict != ch)
    act(weaker ? "The poison in $N is weaker, but not gone." : "The poison in $N is not gone.",
        FALSE, ch, 0, vict, TO_CHAR);
  act(weaker ? "The poison in you is weaker, but not gone." : "The poison in you is not gone.",
      FALSE, vict, 0, 0, TO_CHAR);
}

/* Whom ch is fighting here: the one named in the argument, or else the one ch
 * attacks. Tells ch if there is nobody, and returns NULL. */
struct char_data *find_opponent(struct char_data *ch, char *argument, const char *what)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict;

  one_argument(argument, arg);
  if (!*arg && FIGHTING(ch) && IN_ROOM(ch) == IN_ROOM(FIGHTING(ch)))
    return FIGHTING(ch);
  if (!(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM)) || vict == ch) {
    send_to_char(ch, "%s who?\r\n", what);
    return NULL;
  }
  if (FIGHTING(ch) != vict && FIGHTING(vict) != ch) {
    send_to_char(ch, "You aren't fighting them!\r\n");
    return NULL;
  }
  return vict;
}

/* Trick an opponent into lowering their guard. */
ACMD(do_feint)
{
  struct char_data *vict;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_FEINT)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (!(vict = find_opponent(ch, argument, "Feint at")))
    return;

  /* 101% is a complete failure */
  if (rand_number(1, 101) <= GET_SKILL(ch, SKILL_FEINT)) {
    act("You feint, and $N falls for it and drops $S guard!", FALSE, ch, 0, vict, TO_CHAR);
    act("$n feints, and you fall for it and drop your guard!", FALSE, ch, 0, vict, TO_VICT);
    act("$n feints, and $N falls for it and drops $S guard!", FALSE, ch, 0, vict, TO_NOTVICT);
    vict->char_specials.feinted = FEINT_ROUNDS;
  } else {
    act("You feint, but $N doesn't fall for it.", FALSE, ch, 0, vict, TO_CHAR);
    act("$n feints, but you don't fall for it.", FALSE, ch, 0, vict, TO_VICT);
    act("$n feints, but $N doesn't fall for it.", FALSE, ch, 0, vict, TO_NOTVICT);
  }
  WAIT_STATE(ch, PULSE_VIOLENCE);
}

/* Throw sand in an opponent's eyes. */
ACMD(do_trick)
{
  struct char_data *vict;
  int dc = 10 + GET_LEVEL(ch) / 2 + ABILITY_MOD(GET_DEX(ch));

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_DIRTY_TRICK)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (!(vict = find_opponent(ch, argument, "Trick")))
    return;
  if (AFF_FLAGGED(vict, AFF_BLIND)) {
    act("$N can't see anything already.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);
  /* 101% is a complete failure */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_DIRTY_TRICK)) {
    act("You throw sand at $N, but miss $S eyes.", FALSE, ch, 0, vict, TO_CHAR);
    act("$n throws sand at you, but misses your eyes.", FALSE, ch, 0, vict, TO_VICT);
    act("$n throws sand at $N, but misses $S eyes.", FALSE, ch, 0, vict, TO_NOTVICT);
  } else if (MOB_FLAGGED(vict, MOB_NOBLIND) || saving_throw(ch, vict, SAVING_REFLEX, dc, 0)) {
    act("You throw sand at $N, but $E shields $S eyes.", FALSE, ch, 0, vict, TO_CHAR);
    act("$n throws sand at you, but you shield your eyes.", FALSE, ch, 0, vict, TO_VICT);
    act("$n throws sand at $N, who shields $S eyes.", FALSE, ch, 0, vict, TO_NOTVICT);
  } else {
    act("You throw sand in $N's eyes!", FALSE, ch, 0, vict, TO_CHAR);
    act("$n throws sand in your eyes!  You can hardly see!", FALSE, ch, 0, vict, TO_VICT);
    act("$n throws sand in $N's eyes!", FALSE, ch, 0, vict, TO_NOTVICT);
    vict->char_specials.blinded = TRICK_ROUNDS;
  }
}

/* Hold up a holy symbol against one of the undead, which flees or is hurt. */
ACMD(do_turn)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict;
  room_rnum room = IN_ROOM(ch);
  int i;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_TURN_UNDEAD)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  one_argument(argument, arg);
  if (!*arg && FIGHTING(ch) && IN_ROOM(FIGHTING(ch)) == room)
    vict = FIGHTING(ch);
  else if (!(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM)) || vict == ch) {
    send_to_char(ch, "Turn who?\r\n");
    return;
  }
  if (!IS_NPC(vict) || !MOB_FLAGGED(vict, MOB_UNDEAD)) {
    act("$N is not one of the undead.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (ROOM_FLAGGED(room, ROOM_PEACEFUL)) {
    send_to_char(ch, "This room just has such a peaceful, easy feeling...\r\n");
    return;
  }
  if (MOB_FLAGGED(vict, MOB_NOKILL) || shopkeeper_is_protected(vict)) {
    send_to_char(ch, "This mob is protected.\r\n");
    return;
  }
  if (is_player_pet(vict)) {
    act("$N already does what someone tells $M.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE * 3);
  act("You raise your hand and command $N to leave!", FALSE, ch, 0, vict, TO_CHAR);
  act("$n raises $s hand and commands $N to leave!", FALSE, ch, 0, vict, TO_NOTVICT);
  /* 101% is a complete failure */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_TURN_UNDEAD)) {
    act("Nothing happens.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }

  if (GET_POS(vict) >= POS_FIGHTING &&
      !saving_throw(ch, vict, SAVING_WILL, spell_save_dc(ch, GET_LEVEL(ch)), 0)) {
    /* It picks a direction at random, and may run into a wall. */
    for (i = 0; i < 4 && !DEAD(vict) && IN_ROOM(vict) == room; i++)
      do_flee(vict, NULL, 0, 0);
    if (DEAD(vict) || IN_ROOM(vict) != room)
      return;
    act("$N has nowhere to go!", FALSE, ch, 0, vict, TO_CHAR);
  }
  damage(ch, vict, dice(2, 8) + GET_LEVEL(ch), SKILL_TURN_UNDEAD);
}

/* Finish off an opponent who has less than a fifth of their hit points left. */
ACMD(do_execute)
{
  struct char_data *vict;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_EXECUTE)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (!(vict = find_opponent(ch, argument, "Execute")))
    return;
  if (GET_HIT(vict) * 5 >= GET_MAX_HIT(vict)) {
    act("$N is not weak enough for that yet.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE * 3);
  /* 101% is a complete failure */
  if (AWAKE(vict) && rand_number(1, 101) > GET_SKILL(ch, SKILL_EXECUTE))
    damage(ch, vict, 0, SKILL_EXECUTE);
  else
    hit(ch, vict, SKILL_EXECUTE);
}

/* Seconds between two uses of second wind. */
#define SECOND_WIND_WAIT (10 * 60)

/* Seconds between two times ch vanishes. */
#define VANISH_WAIT (3 * 60)

/* The seconds left of a wait that began at last, or 0. */
static int wait_left(time_t last, int wait)
{
  time_t ready = last + wait, now = time(0);

  return last && ready > now ? (int) (ready - now) : 0;
}

/* The seconds until ch can use second wind again. */
int second_wind_wait(struct char_data *ch)
{
  return wait_left(GET_LAST_SECOND_WIND(ch), SECOND_WIND_WAIT);
}

/* The seconds until ch can vanish again. */
int vanish_wait(struct char_data *ch)
{
  return wait_left(GET_LAST_VANISH(ch), VANISH_WAIT);
}

/* Recover a quarter of ch's hit points in the middle of a fight. */
ACMD(do_second_wind)
{
  int wait, healed;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_SECOND_WIND)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (!FIGHTING(ch)) {
    send_to_char(ch, "You only get a second wind in a fight.\r\n");
    return;
  }
  if ((wait = second_wind_wait(ch)) > 0) {
    send_to_char(ch, "Your second wind will be ready in %d second%s.\r\n", wait, wait == 1 ? "" : "s");
    return;
  }
  healed = MIN(GET_MAX_HIT(ch) / 4, GET_MAX_HIT(ch) - GET_HIT(ch));
  if (healed <= 0) {
    send_to_char(ch, "You are not hurt.\r\n");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);
  /* 101% is a complete failure, but leaves another try. */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_SECOND_WIND)) {
    send_to_char(ch, "You gasp for air, but don't get your second wind yet.\r\n");
    return;
  }
  GET_LAST_SECOND_WIND(ch) = time(0);
  GET_HIT(ch) += healed;
  send_to_char(ch, "You get your second wind, and recover %d hit points!\r\n", healed);
  act("$n gets $s second wind!", TRUE, ch, 0, 0, TO_ROOM);
}

/* Slip out of a fight and hide in the same room. */
ACMD(do_vanish)
{
  struct char_data *tch;
  int wait;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_VANISH)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (!FIGHTING(ch)) {
    send_to_char(ch, "You can only vanish from a fight.  Try to hide.\r\n");
    return;
  }
  if (AFF_FLAGGED(ch, AFF_OUTLINED)) {
    send_to_char(ch, "You can't vanish while pale light outlines you.\r\n");
    return;
  }
  if (is_marked(ch)) {
    send_to_char(ch, "You can't vanish with that mark on you.\r\n");
    return;
  }
  if ((wait = vanish_wait(ch)) > 0) {
    send_to_char(ch, "You can vanish again in %d second%s.\r\n", wait, wait == 1 ? "" : "s");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);
  /* 101% is a complete failure, but leaves another try. */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_VANISH)) {
    send_to_char(ch, "You look for a way out of the fight, but find none.\r\n");
    return;
  }

  send_to_char(ch, "You slip out of the fight and into hiding.\r\n");
  act("$n suddenly vanishes from the fight!", TRUE, ch, 0, 0, TO_ROOM);
  GET_LAST_VANISH(ch) = time(0);
  stop_fighting(ch);
  for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
    if (FIGHTING(tch) == ch)
      stop_fighting(tch);
  SET_BIT_AR(AFF_FLAGS(ch), AFF_HIDE);
}

/* Whether ch can taunt vict away from whoever it is fighting. */
static bool can_be_taunted(struct char_data *ch, struct char_data *vict)
{
  return IS_NPC(vict) && FIGHTING(vict) && FIGHTING(vict) != ch && !AFF_FLAGGED(vict, AFF_CHARM) &&
    IN_ROOM(FIGHTING(vict)) == IN_ROOM(vict) && !MOB_FLAGGED(vict, MOB_NOKILL) &&
    (!IS_NPC(FIGHTING(vict)) || is_player_pet(FIGHTING(vict)));
}

/* Make vict attack ch. It stays as dazed, stunned or slow as it was. */
void draw_attack(struct char_data *vict, struct char_data *ch)
{
  bool dazed = vict->char_specials.dazed;
  ubyte stunned = vict->char_specials.stunned, slowed = vict->char_specials.slowed;

  stop_fighting(vict);
  set_fighting(vict, ch);
  vict->char_specials.dazed = dazed;
  vict->char_specials.stunned = stunned;
  vict->char_specials.slowed = slowed;
}

/* Make a monster attack ch instead of a friend. Taunt is also a social, which is
 * what everyone else gets, and a warrior with no such monster to taunt. */
ACMD(do_taunt)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict = NULL;
  int i;

  one_argument(argument, arg);
  if (!IS_NPC(ch) && GET_SKILL(ch, SKILL_TAUNT) && GET_POS(ch) >= POS_FIGHTING) {
    if (*arg)
      vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM);
    else
      for (vict = world[IN_ROOM(ch)].people; vict; vict = vict->next_in_room)
        if (can_be_taunted(ch, vict) && CAN_SEE(ch, vict))
          break;
  }
  if (!vict || !can_be_taunted(ch, vict)) {
    for (i = 0; *complete_cmd_info[i].command != '\n'; i++)
      if (complete_cmd_info[i].command_pointer == do_action && !strcmp(complete_cmd_info[i].command, "taunt")) {
        do_action(ch, argument, i, 0);
        return;
      }
    send_to_char(ch, "There is nobody to taunt.\r\n");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE * 2);
  /* 101% is a complete failure */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_TAUNT)) {
    act("You taunt $N, but $E ignores you.", FALSE, ch, 0, vict, TO_CHAR);
    act("$n taunts $N, who ignores $m.", FALSE, ch, 0, vict, TO_NOTVICT);
    return;
  }
  act("You taunt $N, who turns on you!", FALSE, ch, 0, vict, TO_CHAR);
  act("$n taunts $N, who turns on $m!", FALSE, ch, 0, vict, TO_NOTVICT);

  draw_attack(vict, ch);
  if (!FIGHTING(ch))
    set_fighting(ch, vict);
}

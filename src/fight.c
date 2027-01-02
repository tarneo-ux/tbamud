/**************************************************************************
*  File: fight.c                                           Part of tbaMUD *
*  Usage: Combat system.                                                  *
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
#include "interpreter.h"
#include "db.h"
#include "spells.h"
#include "screen.h"
#include "constants.h"
#include "dg_scripts.h"
#include "act.h"
#include "class.h"
#include "race.h"
#include "hybrid.h"
#include "darklight.h"
#include "hunter.h"
#include "caster.h"
#include "balance.h"
#include "fight.h"
#include "shop.h"
#include "quest.h"


/* locally defined global variables, used externally */
/* head of l-list of fighting chars */
struct char_data *combat_list = NULL;
/* Weapon attack texts */
struct attack_hit_type attack_hit_text[] =
{
  {"hit", "hits"},    /* 0 */
  {"sting", "stings"},
  {"whip", "whips"},
  {"slash", "slashes"},
  {"bite", "bites"},
  {"bludgeon", "bludgeons"},  /* 5 */
  {"crush", "crushes"},
  {"pound", "pounds"},
  {"claw", "claws"},
  {"maul", "mauls"},
  {"thrash", "thrashes"}, /* 10 */
  {"pierce", "pierces"},
  {"blast", "blasts"},
  {"punch", "punches"},
  {"stab", "stabs"}
};

/* local file scope function prototypes */
static struct obj_data *wielded_weapon(struct char_data *ch);

/* Who is attacking with the weapon in their other hand right now, if anyone. */
static struct char_data *off_hand_attacker = NULL;

/* local (file scope only) variables */
static struct char_data *next_combat_list = NULL;
/* Set by hit() for the one damage() call that deals a critical hit. */
static bool landing_critical = FALSE;

/* The skill, if any, that the victim of the damage about to be done has met the
 * blow with. */
static int defense_used = 0;

/* A dodge that only halves a blow. SKILL_DODGE itself is one that avoids it. */
#define PARTIAL_DODGE (MAX_SKILLS + 1)
#define MIRROR_IMAGE_STRUCK (MAX_SKILLS + 2)
#define SHROUDED (MAX_SKILLS + 3)
#define TURNED_ASIDE (MAX_SKILLS + 4)
#define WENT_THROUGH (MAX_SKILLS + 5)

/* The hit points at which update_pos() finds someone dead. */
#define KILLED_AT (-11)

/* Whoever put the poison in the victim that is about to be hurt by it. The
 * victim damages itself, so that poison starts no fight, but the kill is theirs. */
static struct char_data *poisoner = NULL;

/* What the next damage message shows for #N: how many missiles struck. */
static int message_count = 1;

/* local file scope utility functions */
static void perform_group_gain(struct char_data *ch, int base, struct char_data *victim);
static void dam_message(int dam, struct char_data *ch, struct char_data *victim, int w_type);
static void make_corpse(struct char_data *ch);
static void change_alignment(struct char_data *ch, struct char_data *victim);
static void group_gain(struct char_data *ch, struct char_data *victim);
static void solo_gain(struct char_data *ch, struct char_data *victim);
/** @todo refactor this function name */
static char *replace_string(const char *str, const char *weapon_singular, const char *weapon_plural);


#define IS_WEAPON(type) (((type) >= TYPE_HIT) && ((type) < TYPE_BLEEDING))
/* The Fight related routines */
void appear(struct char_data *ch)
{
  if (affected_by_spell(ch, SPELL_INVISIBLE))
    affect_from_char(ch, SPELL_INVISIBLE);

  REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_INVISIBLE);
  REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_HIDE);

  if (GET_LEVEL(ch) < LVL_IMMORT)
    act("$n slowly fades into existence.", FALSE, ch, 0, 0, TO_ROOM);
  else
    act("You feel a strange presence as $n appears, seemingly from nowhere.",
	FALSE, ch, 0, 0, TO_ROOM);
}

/* The number an attack roll has to reach to hit ch. 10 is unarmored, and
 * higher is better. */
int compute_armor_class(struct char_data *ch)
{
  int armorclass = GET_AC(ch) / 10 + race_armor_bonus(ch);

  if (AWAKE(ch))
    armorclass += dex_app[GET_DEX(ch)].defensive;

  if (ch->char_specials.feinted)
    armorclass -= FEINT_PENALTY;
  if (ch->char_specials.blinded)
    armorclass -= TRICK_PENALTY;

  return (MAX(0, armorclass));
}

void update_pos(struct char_data *victim)
{
  if (GET_HIT(victim) > 0) {
    if (GET_POS(victim) <= POS_STUNNED)
      GET_POS(victim) = POS_STANDING;
    clear_pet_combat_if_idle(victim);
  } else {
    if (GET_HIT(victim) <= -11)
      GET_POS(victim) = POS_DEAD;
    else if (GET_HIT(victim) <= -6)
      GET_POS(victim) = POS_MORTALLYW;
    else if (GET_HIT(victim) <= -3)
      GET_POS(victim) = POS_INCAP;
    else
      GET_POS(victim) = POS_STUNNED;
    if (is_player_pet(victim))
      victim->mob_specials.fought_as_player_pet = TRUE;
  }
  /* Healing during a lethal hit's messages lets a later hit cause a new death. */
  if (GET_POS(victim) > POS_DEAD)
    victim->char_specials.lethal_hit_pending = FALSE;
}

void check_killer(struct char_data *ch, struct char_data *vict)
{
  if (PLR_FLAGGED(vict, PLR_KILLER) || PLR_FLAGGED(vict, PLR_THIEF)) {
    return;
  }

  if (PLR_FLAGGED(ch, PLR_KILLER) || IS_NPC(ch) || IS_NPC(vict) || ch == vict){
      return;
  }

  SET_BIT_AR(PLR_FLAGS(ch), PLR_KILLER);
  send_to_char(ch, "If you want to be a PLAYER KILLER, so be it...\r\n");
  mudlog(BRF, MAX(LVL_IMMORT, MAX(GET_INVIS_LEV(ch), GET_INVIS_LEV(vict))), 
    TRUE, "PC Killer bit set on %s for initiating attack on %s at %s.",
    GET_NAME(ch), GET_NAME(vict), world[IN_ROOM(vict)].name);
}

bool pk_allowed(struct char_data *ch, struct char_data *victim)
{
  /* NPCs are never restricted */
  if (IS_NPC(ch) || IS_NPC(victim))
    return true;

  /* Bleeding, poison and the like are damage from the victim's own hand. */
  if (ch == victim)
    return true;

  if (CONFIG_PK_SETTING == CONFIG_PK_OFF)
    return false;

  if (CONFIG_PK_SETTING == CONFIG_PK_LIMITED)
    check_killer(ch, victim);

  return true;
}


/* What each extra attack in a round takes off its attack roll, on top of the one
 * before. */
#define EXTRA_ATTACK_PENALTY 5
/* What the weapon in the other hand takes off its attack roll. */
#define OFF_HAND_PENALTY 10
/* What circle multiplies damage by, at every level. */
#define CIRCLE_MULTIPLIER 2
#define EXECUTE_MULTIPLIER 5
/* The level from which monsters attack twice a round. */
#define MOB_SECOND_ATTACK_LEVEL 15
/* How many rounds a disarmed monster fights without its weapon. */
#define DISARM_ROUNDS 3
/* How long a slashing critical hit bleeds. */
#define BLEEDING_ROUNDS 3

/* start one char fighting another (yes, it is horrible, I know... )  */
void set_fighting(struct char_data *ch, struct char_data *vict)
{
  if (ch == vict)
    return;

  if (FIGHTING(ch)) {
    core_dump();
    return;
  }


  if (!pk_allowed(ch, vict)) {
    send_to_char(ch, "Player killing is not permitted.\r\n");
    return;
  }

  ch->next_fighting = combat_list;
  combat_list = ch;

  if (AFF_FLAGGED(ch, AFF_SLEEP))
    affect_from_char(ch, SPELL_SLEEP);

  if (IS_MEDITATING(ch))
    send_to_char(ch, "Your meditation is broken!\r\n");

  FIGHTING(ch) = vict;
  GET_POS(ch) = POS_FIGHTING;
  if (is_player_pet(ch))
    ch->mob_specials.fought_as_player_pet = TRUE;
  if (is_player_pet(vict))
    vict->mob_specials.fought_as_player_pet = TRUE;
}

/* Remove a character's outgoing combat link and update both endpoints. */
void stop_fighting(struct char_data *ch)
{
  struct char_data *temp;
  struct char_data *opponent = FIGHTING(ch);

  if (ch == next_combat_list)
    next_combat_list = ch->next_fighting;

  REMOVE_FROM_LIST(ch, combat_list, next_fighting);
  ch->next_fighting = NULL;
  FIGHTING(ch) = NULL;
  ch->char_specials.dazed = FALSE;
  ch->char_specials.stunned = 0;
  ch->char_specials.slowed = 0;
  ch->char_specials.first_blow = FALSE;
  GET_POS(ch) = POS_STANDING;
  update_pos(ch);
  clear_pet_combat_if_idle(opponent);
}

static void make_corpse(struct char_data *ch)
{
  char buf2[MAX_NAME_LENGTH + 64];
  struct obj_data *corpse, *o;
  struct obj_data *money;
  int i, x, y;

  corpse = create_obj();

  corpse->item_number = NOTHING;
  IN_ROOM(corpse) = NOWHERE;
  corpse->name = strdup("corpse");

  snprintf(buf2, sizeof(buf2), "The corpse of %s is lying here.", GET_NAME(ch));
  corpse->description = strdup(buf2);

  snprintf(buf2, sizeof(buf2), "the corpse of %s", GET_NAME(ch));
  corpse->short_description = strdup(buf2);

  GET_OBJ_TYPE(corpse) = ITEM_CONTAINER;
  for(x = y = 0; x < EF_ARRAY_MAX || y < TW_ARRAY_MAX; x++, y++) {
    if (x < EF_ARRAY_MAX)
      GET_OBJ_EXTRA_AR(corpse, x) = 0;
    if (y < TW_ARRAY_MAX)
      corpse->obj_flags.wear_flags[y] = 0;
  }
  SET_BIT_AR(GET_OBJ_WEAR(corpse), ITEM_WEAR_TAKE);
  SET_BIT_AR(GET_OBJ_EXTRA(corpse), ITEM_NODONATE);
  GET_OBJ_VAL(corpse, 0) = 0;	/* You can't store stuff in a corpse */
  GET_OBJ_VAL(corpse, 3) = 1;	/* corpse identifier */
  GET_OBJ_WEIGHT(corpse) = GET_WEIGHT(ch);
  GET_OBJ_RENT(corpse) = 100000;
  if (IS_NPC(ch))
    GET_OBJ_TIMER(corpse) = CONFIG_MAX_NPC_CORPSE_TIME;
  else
    GET_OBJ_TIMER(corpse) = CONFIG_MAX_PC_CORPSE_TIME;

  /* transfer character's inventory to the corpse */
  corpse->contains = ch->carrying;
  for (o = corpse->contains; o != NULL; o = o->next_content) {
    o->in_obj = corpse;
    GET_OBJ_WEIGHT(corpse) += GET_OBJ_WEIGHT(o);
  }
  object_list_new_owner(corpse, NULL);

  /* transfer character's equipment to the corpse */
  for (i = 0; i < NUM_WEARS; i++)
    if (GET_EQ(ch, i)) {
      remove_otrigger(GET_EQ(ch, i), ch);
      obj_to_obj(unequip_char(ch, i), corpse);
    }

  /* transfer gold */
  if (GET_GOLD(ch) > 0) {
    /* following 'if' clause added to fix gold duplication loophole. The above
     * line apparently refers to the old "partially log in, kill the game
     * character, then finish login sequence" duping bug. The duplication has
     * been fixed (knock on wood) but the test below shall live on, for a
     * while. -gg 3/3/2002 */
    if (IS_NPC(ch) || ch->desc) {
      money = create_money(GET_GOLD(ch));
      obj_to_obj(money, corpse);
    }
    GET_GOLD(ch) = 0;
  }
  ch->carrying = NULL;
  IS_CARRYING_N(ch) = 0;
  IS_CARRYING_W(ch) = 0;

  obj_to_room(corpse, IN_ROOM(ch));
}

/* When ch kills victim */
static void change_alignment(struct char_data *ch, struct char_data *victim)
{
  /* new alignment change algorithm: if you kill a monster with alignment A,
   * you move 1/16th of the way to having alignment -A.  Simple and fast. */
  GET_ALIGNMENT(ch) += (-GET_ALIGNMENT(victim) - GET_ALIGNMENT(ch)) / 16;
}

void death_cry(struct char_data *ch)
{
  int door;

  act("Your blood freezes as you hear $n's death cry.", FALSE, ch, 0, 0, TO_ROOM);

  for (door = 0; door < DIR_COUNT; door++)
    if (CAN_GO(ch, door))
      send_to_room(world[IN_ROOM(ch)].dir_option[door]->to_room, "Your blood freezes as you hear someone's death cry.\r\n");
}

/* A healed character can take another hit in the same combat message. Death
 * scripts, on the other hand, run standing while extraction is inevitable. */
static bool death_already_started(const struct char_data *victim)
{
  return DEAD(victim) || victim->char_specials.death_in_progress ||
         (victim->char_specials.lethal_hit_pending && GET_POS(victim) == POS_DEAD);
}

static struct kill_witnesses *witnesses_to_death(struct char_data *victim, struct char_data *killer)
{
  if (!IS_NPC(victim) || killer == victim)
    return NULL;
  return note_kill_witnesses(killer, IN_ROOM(victim));
}

static void finish_kill(struct char_data *ch, struct char_data *killer,
                        struct kill_witnesses *witnesses, bool apply_death_penalty)
{
  /* Removing affects below can strip a pet's charm before quest checks. */
  const bool victim_was_player_pet = is_player_pet_kill(ch);

  ch->char_specials.death_in_progress = TRUE;
  ch->char_specials.bleeding = 0;
  ch->char_specials.poison_rounds = 0;
  ch->char_specials.pain_rounds = 0;
  ch->char_specials.regen_rounds = 0;
  end_darklight(ch);
  if (apply_death_penalty) {
    int exp_before = GET_EXP(ch);

    gain_exp(ch, -(GET_EXP(ch) / 2));
    remember_death(ch, exp_before - GET_EXP(ch));
    if (!IS_NPC(ch)) {
      REMOVE_BIT_AR(PLR_FLAGS(ch), PLR_KILLER);
      REMOVE_BIT_AR(PLR_FLAGS(ch), PLR_THIEF);
    }
  }

  begin_pet_combat_action();
  if (FIGHTING(ch))
    stop_fighting(ch);

  while (ch->affected)
    affect_remove(ch, ch->affected);

  /* To make ordinary commands work in scripts.  welcor*/
  GET_POS(ch) = POS_STANDING;

  if (killer) {
    if (death_mtrigger(ch, killer))
      death_cry(ch);
  } else
    death_cry(ch);

  credit_kill_mob_stage(witnesses, ch);

  /* Alert Group if Applicable */
  if (GROUP(ch))
    send_to_group(ch, GROUP(ch), "%s has died.\r\n", GET_NAME(ch));

  update_pos(ch);

  make_corpse(ch);
  if (victim_was_player_pet)
    ch->mob_specials.died_as_player_pet = TRUE;
  extract_char(ch);
  ch->char_specials.death_in_progress = FALSE;

  /* A death script may move the victim or anyone on the killer's side. */
  credit_kill_witnesses(witnesses, ch);
  end_pet_combat_action();
}

void raw_kill(struct char_data *ch, struct char_data *killer)
{
  if (!death_already_started(ch))
    finish_kill(ch, killer, witnesses_to_death(ch, killer), FALSE);
}

void die(struct char_data *ch, struct char_data *killer)
{
  if (!death_already_started(ch))
    finish_kill(ch, killer, witnesses_to_death(ch, killer), TRUE);
}

static void perform_group_gain(struct char_data *ch, int base,
			     struct char_data *victim)
{
  int cap, share, award;

  cap = MAX(0, CONFIG_MAX_EXP_GAIN);
  share = MIN(cap, MAX(1, base));
  award = MIN(cap, calculate_exp_gain(ch, share));

  if (award > 1)
    send_to_char(ch, "You receive your share of experience -- %d points.\r\n", award);
  else if (award == 1)
    send_to_char(ch, "You receive your share of experience -- one measly little point!\r\n");

  /* gain_exp applies the bonus and cap for player characters. */
  gain_exp(ch, IS_NPC(ch) ? award : share);
  change_alignment(ch, victim);
}

static void group_gain(struct char_data *ch, struct char_data *victim)
{
  int tot_members = 0, base, tot_gain;
  struct char_data *k;
  
  while ((k = (struct char_data *) simple_list(GROUP(ch)->members)) != NULL)
    if (IN_ROOM(ch) == IN_ROOM(k))
      tot_members++;

  /* round up to the nearest tot_members */
  tot_gain = (GET_EXP(victim) / 3) + tot_members - 1;

  /* prevent illegal xp creation when killing players */
  if (!IS_NPC(victim))
    tot_gain = MIN(CONFIG_MAX_EXP_LOSS * 2 / 3, tot_gain);

  if (tot_members >= 1)
    base = MAX(1, tot_gain / tot_members);
  else
    base = 0;

  while ((k = (struct char_data *) simple_list(GROUP(ch)->members)) != NULL)
    if (IN_ROOM(k) == IN_ROOM(ch))
      perform_group_gain(k, base, victim);
}

static void solo_gain(struct char_data *ch, struct char_data *victim)
{
  int exp, award;

  exp = MIN(CONFIG_MAX_EXP_GAIN, GET_EXP(victim) / 3);

  /* Calculate level-difference bonus */
  if (IS_NPC(ch))
    exp += MAX(0, (exp * MIN(4, (GET_LEVEL(victim) - GET_LEVEL(ch)))) / 8);
  else
    exp += MAX(0, (exp * MIN(8, (GET_LEVEL(victim) - GET_LEVEL(ch)))) / 8);

  exp = MAX(exp, 1);

  award = calculate_exp_gain(ch, exp);

  if (award > 1)
    send_to_char(ch, "You receive %d experience points.\r\n", award);
  else if (award == 1)
    send_to_char(ch, "You receive one lousy experience point.\r\n");

  gain_exp(ch, IS_NPC(ch) ? award : exp);
  change_alignment(ch, victim);
}

static char *replace_string(const char *str, const char *weapon_singular, const char *weapon_plural)
{
  static char buf[256];
  char *cp = buf;

  for (; *str; str++) {
    if (*str == '#') {
      switch (*(++str)) {
      case 'W':
	for (; *weapon_plural; *(cp++) = *(weapon_plural++));
	break;
      case 'w':
	for (; *weapon_singular; *(cp++) = *(weapon_singular++));
	break;
      default:
	*(cp++) = '#';
	break;
      }
    } else
      *(cp++) = *str;

    *cp = 0;
  }				/* For */

  return (buf);
}

/* message for doing damage with a weapon */
static void dam_message(int dam, struct char_data *ch, struct char_data *victim,
		      int w_type)
{
  char *buf;
  int msgnum;

  static struct dam_weapon_type {
    const char *to_room;
    const char *to_char;
    const char *to_victim;
  } dam_weapons[] = {

    /* use #w for singular (i.e. "slash") and #W for plural (i.e. "slashes") */

    {
      "$n tries to #w $N, but misses.",	/* 0: 0     */
      "You try to #w $N, but miss.",
      "$n tries to #w you, but misses."
    },

    {
      "$n tickles $N as $e #W $M.",	/* 1: 1..2  */
      "You tickle $N as you #w $M.",
      "$n tickles you as $e #W you."
    },

    {
      "$n barely #W $N.",		/* 2: 3..4  */
      "You barely #w $N.",
      "$n barely #W you."
    },

    {
      "$n #W $N.",			/* 3: 5..6  */
      "You #w $N.",
      "$n #W you."
    },

    {
      "$n #W $N hard.",			/* 4: 7..10  */
      "You #w $N hard.",
      "$n #W you hard."
    },

    {
      "$n #W $N very hard.",		/* 5: 11..14  */
      "You #w $N very hard.",
      "$n #W you very hard."
    },

    {
      "$n #W $N extremely hard.",	/* 6: 15..19  */
      "You #w $N extremely hard.",
      "$n #W you extremely hard."
    },

    {
      "$n massacres $N to small fragments with $s #w.",	/* 7: 19..23 */
      "You massacre $N to small fragments with your #w.",
      "$n massacres you to small fragments with $s #w."
    },

    {
      "$n OBLITERATES $N with $s deadly #w!!",	/* 8: > 23   */
      "You OBLITERATE $N with your deadly #w!!",
      "$n OBLITERATES you with $s deadly #w!!"
    }
  };

  w_type -= TYPE_HIT;		/* Change to base of table with text */

  if (dam == 0)		msgnum = 0;
  else if (dam <= 2)    msgnum = 1;
  else if (dam <= 4)    msgnum = 2;
  else if (dam <= 6)    msgnum = 3;
  else if (dam <= 10)   msgnum = 4;
  else if (dam <= 14)   msgnum = 5;
  else if (dam <= 19)   msgnum = 6;
  else if (dam <= 23)   msgnum = 7;
  else			msgnum = 8;

  /* damage message to onlookers */
  buf = replace_string(dam_weapons[msgnum].to_room,
	  attack_hit_text[w_type].singular, attack_hit_text[w_type].plural);
  act(buf, FALSE, ch, NULL, victim, TO_NOTVICT);

  /* damage message to damager */
  if (GET_LEVEL(ch) >= LVL_IMMORT)
	send_to_char(ch, "(%d) ", dam);
  buf = replace_string(dam_weapons[msgnum].to_char,
	  attack_hit_text[w_type].singular, attack_hit_text[w_type].plural);
  act(buf, FALSE, ch, NULL, victim, TO_CHAR);
  send_to_char(ch, CCNRM(ch, C_CMP));

  /* damage message to damagee */
  if (GET_LEVEL(victim) >= LVL_IMMORT)
    send_to_char(victim, "\tR(%d)", dam);
  buf = replace_string(dam_weapons[msgnum].to_victim,
	  attack_hit_text[w_type].singular, attack_hit_text[w_type].plural);
  act(buf, FALSE, ch, NULL, victim, TO_VICT | TO_SLEEP);
  send_to_char(victim, CCNRM(victim, C_CMP));
}

/* Put count, in words, where a combat message says #N. */
static const char *message_with_count(const char *msg, int count, char *buf, size_t size)
{
  static const char *words[] = { "zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten" };
  const char *mark = msg ? strstr(msg, "#N") : NULL;
  char number[16];

  if (!mark)
    return msg;

  if (count >= 0 && count <= 10)
    strlcpy(number, words[count], sizeof(number));
  else
    snprintf(number, sizeof(number), "%d", count);
  if (mark == msg)
    *number = UPPER(*number);

  snprintf(buf, size, "%.*s%s%s", (int)(mark - msg), msg, number, mark + 2);
  return buf;
}

/*  message for doing damage with a spell or skill. Also used for weapon
 *  damage on miss and death blows. */
int skill_message(int dam, struct char_data *ch, struct char_data *vict,
		      int attacktype)
{
  int i, j, nr;
  /* The messages can set off triggers that do damage of their own. */
  int count = message_count;
  char text[MAX_STRING_LENGTH];
  struct message_type *msg;

  struct obj_data *weap = GET_EQ(ch, ch == off_hand_attacker ? WEAR_HOLD : WEAR_WIELD);

  /* @todo restructure the messages library to a pointer based system as
   * opposed to the current cyclic location system. */
  for (i = 0; i < MAX_MESSAGES; i++) {
    if (fight_messages[i].a_type == attacktype) {
      nr = dice(1, fight_messages[i].number_of_attacks);
      for (j = 1, msg = fight_messages[i].msg; (j < nr) && msg; j++)
        msg = msg->next;

      if (!IS_NPC(vict) && (GET_LEVEL(vict) >= LVL_IMPL)) {
        act(message_with_count(msg->god_msg.attacker_msg, count, text, sizeof(text)), FALSE, ch, weap, vict, TO_CHAR);
        act(message_with_count(msg->god_msg.victim_msg, count, text, sizeof(text)), FALSE, ch, weap, vict, TO_VICT);
        act(message_with_count(msg->god_msg.room_msg, count, text, sizeof(text)), FALSE, ch, weap, vict, TO_NOTVICT);
      } else if (dam != 0) {
        /*
         * Don't send redundant color codes for TYPE_SUFFERING & other types
         * of damage without attacker_msg.
         */
        if (GET_POS(vict) == POS_DEAD) {
          if (msg->die_msg.attacker_msg) {
            send_to_char(ch, CCYEL(ch, C_CMP));
            act(message_with_count(msg->die_msg.attacker_msg, count, text, sizeof(text)), FALSE, ch, weap, vict, TO_CHAR);
            send_to_char(ch, CCNRM(ch, C_CMP));
          }

          send_to_char(vict, CCRED(vict, C_CMP));
          act(message_with_count(msg->die_msg.victim_msg, count, text, sizeof(text)), FALSE, ch, weap, vict, TO_VICT | TO_SLEEP);
          send_to_char(vict, CCNRM(vict, C_CMP));

          act(message_with_count(msg->die_msg.room_msg, count, text, sizeof(text)), FALSE, ch, weap, vict, TO_NOTVICT);
        } else {
          if (msg->hit_msg.attacker_msg) {
            send_to_char(ch, CCYEL(ch, C_CMP));
            act(message_with_count(msg->hit_msg.attacker_msg, count, text, sizeof(text)), FALSE, ch, weap, vict, TO_CHAR);
            send_to_char(ch, CCNRM(ch, C_CMP));
          }

          send_to_char(vict, CCRED(vict, C_CMP));
          act(message_with_count(msg->hit_msg.victim_msg, count, text, sizeof(text)), FALSE, ch, weap, vict, TO_VICT | TO_SLEEP);
          send_to_char(vict, CCNRM(vict, C_CMP));

          act(message_with_count(msg->hit_msg.room_msg, count, text, sizeof(text)), FALSE, ch, weap, vict, TO_NOTVICT);
        }
      } else if (ch != vict) {	/* Dam == 0 */
        if (msg->miss_msg.attacker_msg) {
          send_to_char(ch, CCYEL(ch, C_CMP));
          act(message_with_count(msg->miss_msg.attacker_msg, count, text, sizeof(text)), FALSE, ch, weap, vict, TO_CHAR);
          send_to_char(ch, CCNRM(ch, C_CMP));
        }

        send_to_char(vict, CCRED(vict, C_CMP));
        act(message_with_count(msg->miss_msg.victim_msg, count, text, sizeof(text)), FALSE, ch, weap, vict, TO_VICT | TO_SLEEP);
        send_to_char(vict, CCNRM(vict, C_CMP));

        act(message_with_count(msg->miss_msg.room_msg, count, text, sizeof(text)), FALSE, ch, weap, vict, TO_NOTVICT);
      }
      return (1);
    }
  }
  return (0);
}

/* Whether a defense leaves half of a blow's damage. The others stop it all. */
static bool defense_halves(int defense)
{
  return defense == SKILL_PARRY || defense == PARTIAL_DODGE;
}

/* Tell everyone how victim met a blow. */
static void defense_message(struct char_data *ch, struct char_data *victim, int defense)
{
  struct obj_data *shield = GET_EQ(victim, WEAR_SHIELD);

  switch (defense) {
  case SKILL_EVADE:
    act("$N slips away from your blow!", FALSE, ch, 0, victim, TO_CHAR);
    act("You slip away from $n's blow!", FALSE, ch, 0, victim, TO_VICT);
    act("$N slips away from $n's blow!", FALSE, ch, 0, victim, TO_NOTVICT);
    break;
  case SKILL_DODGE:
    act("$N dodges your blow!", FALSE, ch, 0, victim, TO_CHAR);
    act("You dodge $n's blow!", FALSE, ch, 0, victim, TO_VICT);
    act("$N dodges $n's blow!", FALSE, ch, 0, victim, TO_NOTVICT);
    break;
  case PARTIAL_DODGE:
    act("$N almost dodges, and takes only half of your blow!", FALSE, ch, 0, victim, TO_CHAR);
    act("You almost dodge, and take only half of $n's blow!", FALSE, ch, 0, victim, TO_VICT);
    act("$N almost dodges, and takes only half of $n's blow!", FALSE, ch, 0, victim, TO_NOTVICT);
    break;
  case SKILL_SHIELD_BLOCK:
    act("$N blocks your blow with $p!", FALSE, ch, shield, victim, TO_CHAR);
    act("You block $n's blow with $p!", FALSE, ch, shield, victim, TO_VICT);
    act("$N blocks $n's blow with $p!", FALSE, ch, shield, victim, TO_NOTVICT);
    break;
  case SKILL_PARRY:
    act("$N parries, and turns aside half of your blow!", FALSE, ch, 0, victim, TO_CHAR);
    act("You parry, and turn aside half of $n's blow!", FALSE, ch, 0, victim, TO_VICT);
    act("$N parries, and turns aside half of $n's blow!", FALSE, ch, 0, victim, TO_NOTVICT);
    break;
  case SHROUDED:
    act("You strike at a shadow, and $N is not in it!", FALSE, ch, 0, victim, TO_CHAR);
    act("$n strikes at a shadow, and you are not in it!", FALSE, ch, 0, victim, TO_VICT);
    act("$n strikes at a shadow, and $N is not in it!", FALSE, ch, 0, victim, TO_NOTVICT);
    break;
  case TURNED_ASIDE:
    act("$N moves one hand, and your blow goes past $M!", FALSE, ch, 0, victim, TO_CHAR);
    act("You move one hand, and $n's blow goes past you!", FALSE, ch, 0, victim, TO_VICT);
    act("$N moves one hand, and $n's blow goes past $M!", FALSE, ch, 0, victim, TO_NOTVICT);
    break;
  case WENT_THROUGH:
    act("Your blow goes between $N's ribs, and out the other side!", FALSE, ch, 0, victim, TO_CHAR);
    act("$n's blow goes between your ribs, and out the other side!", FALSE, ch, 0, victim, TO_VICT);
    act("$n's blow goes between $N's ribs, and out the other side!", FALSE, ch, 0, victim, TO_NOTVICT);
    break;
  case MIRROR_IMAGE_STRUCK:
    act("You strike a mirror image of $N, which bursts!", FALSE, ch, 0, victim, TO_CHAR);
    act("$n strikes one of your mirror images, which bursts!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
    act("$n strikes a mirror image of $N, which bursts!", FALSE, ch, 0, victim, TO_NOTVICT);
    if (!mirror_images(victim))
      send_to_char(victim, "That was the last of your mirror images.\r\n");
    break;
  }
}

/* What ch's attack hurts with. A monster's own type counts only for the blows it
 * lands without a weapon, not for its kicks and bashes. */
int attack_damage_type(struct char_data *ch, int attacktype)
{
  if (IS_WEAPON(attacktype))
    return IS_NPC(ch) && !wielded_weapon(ch) ? ch->mob_specials.damage_type : DAMAGE_NONE;
  return spell_damage_type(attacktype);
}

/* Whether ch takes half damage of the given type, by race or by a spell. The two
 * do not add up. */
bool resists_damage(struct char_data *ch, int damage_type)
{
  if (race_resists(ch, damage_type))
    return TRUE;
  return (damage_type == DAMAGE_FIRE || damage_type == DAMAGE_COLD || damage_type == DAMAGE_LIGHTNING) &&
    affected_by_spell(ch, SPELL_PROT_FROM_ELEMENTS);
}

/* What someone's sanctuary blocks, in percent. The two kinds do not add up. A
 * monster or an item can only give the weaker one. */
static int sanctuary_percent(struct char_data *ch)
{
  if (affected_by_spell(ch, SPELL_GREATER_SANCTUARY))
    return 50;
  return AFF_FLAGGED(ch, AFF_SANCTUARY) ? 30 : 0;
}

/* The same for everything but a weakness. Items do not add to the half that a race or
 * a spell gives. */
static int plain_resistance(struct char_data *ch, int damage_type)
{
  if (resists_damage(ch, damage_type))
    return 50;

  switch (damage_type) {
  case DAMAGE_FIRE:      return apply_bonus(ch, APPLY_RESIST_FIRE);
  case DAMAGE_COLD:      return apply_bonus(ch, APPLY_RESIST_COLD);
  case DAMAGE_LIGHTNING: return apply_bonus(ch, APPLY_RESIST_LIGHTNING);
  case DAMAGE_POISON:    return apply_bonus(ch, APPLY_RESIST_POISON);
  }
  return 0;
}

/* The percentage of a type of damage that ch resists. It is below 0 for someone who
 * takes more. */
int damage_resistance(struct char_data *ch, int damage_type)
{
  if (race_is_immune(ch, damage_type))
    return 100;
  return plain_resistance(ch, damage_type) - (race_is_weak_to(ch, damage_type) ? RACE_WEAKNESS : 0);
}

/* The damage left for someone who may resist its type, down to 1 at the least,
 * or 0 for someone who is immune. Fire leaves its mark on a half-troll here. Healing scripts pass a negative number, which stays. */
int resisted_damage(struct char_data *victim, int dam, int damage_type)
{
  int percent = damage_resistance(victim, damage_type);

  if (dam > 0 && percent >= 100)
    return 0;
  if (dam > 0 && damage_type == DAMAGE_FIRE)
    race_feels_fire(victim);
  return dam >= 2 ? MAX(1, dam * (100 - percent) / 100) : dam;
}

/* The damage left after a monster's tough hide has stopped its part of a weapon
 * or a fighting skill, and toughness from items has taken off its points, down to
 * 1 at the least. Turning undead is no blow, and neither is the magic that comes out
 * of a weapon or a rune. */
static int reduce_weapon_damage(struct char_data *victim, int dam, int attacktype)
{
  bool skill = attacktype > MAX_SPELLS && attacktype <= MAX_SKILLS && attacktype != SKILL_TURN_UNDEAD &&
    attacktype != SKILL_DISCHARGE && attacktype != SKILL_SHATTER && attacktype != SKILL_HARROW &&
    attacktype != SKILL_HALLOW && attacktype != SKILL_FINAL_REST && attacktype != SKILL_DAYLIGHT &&
    attacktype != SKILL_DAYBREAK && attacktype != SKILL_DEBT && attacktype != SKILL_DARK_PALM &&
    attacktype != SKILL_LIGHT_PALM;

  if (dam < 2 || !(IS_WEAPON(attacktype) || skill))
    return dam;

  if (IS_NPC(victim))
    dam -= dam * victim->mob_specials.weapon_reduction / 100;
  return MAX(1, dam - apply_bonus(victim, APPLY_TOUGHNESS));
}

static int apply_damage(struct char_data *ch, struct char_data *victim, int dam, int attacktype, int count)
{
  long local_gold = 0, happy_gold = 0;
  char local_buf[256];
  struct char_data *tmp_char;
  struct char_data *looter;
  struct obj_data *corpse_obj;
  struct kill_witnesses *witnesses = NULL;
  bool last_rune, attacker_was_pet, victim_was_pet, lethal_hit, critical = landing_critical;
  int defense = defense_used;
  int damage_type = attack_damage_type(ch, attacktype);
  int last_stand; /* The hit points that someone holds on with, or 0. */
  int wound, shield; /* What gets through a shield, and what the shield had. */
  /* Who to thank or blame: ch, unless poison is doing the damage. */
  struct char_data *killer = poisoner ? poisoner : ch;

  if (attacktype == SPELL_DARKFIRE)
    damage_type = darkfire_damage_type(victim);

  /* The damage below can set off triggers that do damage of their own. */
  landing_critical = FALSE;
  defense_used = 0;
  poisoner = NULL;

  /* A combat or death message can trigger another hit on the same victim. */
  if (death_already_started(victim))
    return (-1);

  if (GET_POS(victim) <= POS_DEAD) {
    log("SYSERR: Attempt to damage corpse '%s' in room #%d by '%s'.",
        GET_NAME(victim), GET_ROOM_VNUM(IN_ROOM(victim)), GET_NAME(ch));
    die(victim, ch);
    return (-1);			/* -je, 7/7/92 */
  }

  /* Check for PK if this is not a PK MUD */
  if (!pk_allowed(ch, victim)) {
    send_to_char(ch, "Player killing is not permitted.\r\n");
    return (0);
  }

  /* peaceful rooms */
  if (ch->nr != real_mobile(DG_CASTER_PROXY) &&
      ch != victim && ROOM_FLAGGED(IN_ROOM(ch), ROOM_PEACEFUL)) {
    send_to_char(ch, "This room just has such a peaceful, easy feeling...\r\n");
    return (0);
  }

  /* shopkeeper and MOB_NOKILL protection */
  if (!ok_damage_shopkeeper(ch, victim) || MOB_FLAGGED(victim, MOB_NOKILL)) {
    send_to_char(ch, "This mob is protected.\r\n");
    return (0);
  }

  /* You can't damage an immortal! */
  if (!IS_NPC(victim) && ((GET_LEVEL(victim) >= LVL_IMMORT) && PRF_FLAGGED(victim, PRF_NOHASSLE)))
    dam = 0;
  /* Or a monk at the still point. */
  if (ch != victim && is_untouchable(victim))
    dam = 0;

  attacker_was_pet = ch != victim && is_player_pet(ch);
  victim_was_pet = ch != victim && is_player_pet(victim);
  dam = damage_mtrigger(ch, victim, dam, attacktype);
  if (dam == -1) {
  	return (0);
  }
  if (DEAD(victim))
    return (-1);

  /* A damage trigger may break charm before either side starts fighting.
   * A downed target may never acquire a combat link at all. */
  if (attacker_was_pet)
    ch->mob_specials.fought_as_player_pet = TRUE;
  if (victim_was_pet)
    victim->mob_specials.fought_as_player_pet = TRUE;

  if (victim != ch) {
    /* Start the attacker fighting the victim */
    if (GET_POS(ch) > POS_STUNNED && (FIGHTING(ch) == NULL))
      set_fighting(ch, victim);

    /* Start the victim fighting the attacker */
    if (GET_POS(victim) > POS_STUNNED && (FIGHTING(victim) == NULL)) {
      set_fighting(victim, ch);
      if (MOB_FLAGGED(victim, MOB_MEMORY) && !IS_NPC(ch))
	remember(victim, ch);
    }
  }

  /* If you attack a pet, it hates your guts */
  if (victim->master == ch)
    stop_follower(victim);

  /* If the attacker is invisible, he becomes visible */
  if (AFF_FLAGGED(ch, AFF_INVISIBLE) || AFF_FLAGGED(ch, AFF_HIDE))
    appear(ch);

  /* A sanctuary blocks part of the damage, down to 1 at the least. What a debt collects
   * has been through all of this already. */
  if (dam >= 2 && attacktype != SKILL_DEBT)
    dam = MAX(1, dam * (100 - sanctuary_percent(victim)) / 100);
  /* A rune of haven and a gravewarden's sanctum add nothing to one, or to each other. */
  if (dam >= 2 && attacktype != SKILL_DEBT && !sanctuary_percent(victim)) {
    if (in_sanctum(victim))
      dam = MAX(1, dam * (100 - SANCTUM_PERCENT) / 100);
    else if (in_haven(victim))
      dam = MAX(1, dam * (100 - HAVEN_PERCENT) / 100);
  }

  dam = resisted_damage(victim, dam, damage_type);
  dam = reduce_weapon_damage(victim, dam, attacktype);

  /* Spells and skills stop at 100, or higher for a spell with power from items.
   * Weapon hits do not, so that the limit never cuts a critical hit short, and
   * neither does an execution, a verdict or a debt. */
  if (!IS_WEAPON(attacktype) && attacktype != SKILL_EXECUTE && attacktype != SKILL_VERDICT &&
      attacktype != SKILL_DEBT)
    dam = MIN(dam, spell_damage_limit(ch, attacktype, 100 + spell_power(ch, attacktype)));
  dam = MAX(dam, 0);
  if (ch != victim && attacktype != SKILL_DEBT) {
    dam = darklight_damage(ch, victim, dam);
    dam = aegis_share(victim, dam);
  }
  shield = shield_points(victim);
  if ((attacktype == SPELL_POWER_WORD_KILL || attacktype == SKILL_FINAL_REST) && dam > 0) {
    /* No shield or sanctuary keeps these out. */
    dam = MAX(1, GET_HIT(victim) - KILLED_AT);
    wound = dam;
  } else
    wound = shield_absorb(victim, dam);
  last_stand = race_last_stand(victim, wound);
  last_rune = !last_stand && last_rune_holds(victim, wound);
  if (last_stand || last_rune)
    GET_HIT(victim) = MAX(1, last_stand);
  else
    GET_HIT(victim) -= wound;
  add_to_debt(victim, wound, attacktype);
  update_pos(victim);

  /* The hit has landed. XP and combat messages may run scripts that move
   * the victim, the killer or their group before death processing finishes. */
  lethal_hit = GET_POS(victim) == POS_DEAD;
  if (lethal_hit) {
    victim->char_specials.lethal_hit_pending = TRUE;
    witnesses = witnesses_to_death(victim, killer);
  }

  /* Gain exp for the hit */
  if (killer != victim)
    gain_exp(killer, GET_LEVEL(victim) * wound);

  if (ch != victim && (IS_WEAPON(attacktype) || attacktype == SKILL_EXECUTE || attacktype == SKILL_VERDICT))
    draw_blood(ch, wound);

  if (critical && dam > 0) {
    act("\tYYou land a critical hit!\tn", FALSE, ch, 0, victim, TO_CHAR);
    act("\tR$n lands a critical hit on you!\tn", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
    act("$n lands a critical hit on $N!", FALSE, ch, 0, victim, TO_NOTVICT);
  }

  /* skill_message sends a message from the messages file in lib/misc.
   * dam_message just sends a generic "You hit $n extremely hard.".
   * skill_message is preferable to dam_message because it is more
   * descriptive.
   *
   * If we are _not_ attacking with a weapon (i.e. a spell), always use
   * skill_message. If we are attacking with a weapon: If this is a miss or a
   * death blow, send a skill_message if one exists; if not, default to a
   * dam_message. Otherwise, always send a dam_message. */
  message_count = count;
  if (defense)
    defense_message(ch, victim, defense);
  /* Any other defense stopped the blow, and its message has said so. */
  if (!defense || defense_halves(defense)) {
    if (!IS_WEAPON(attacktype))
      skill_message(dam, ch, victim, attacktype);
    else if (GET_POS(victim) == POS_DEAD || dam == 0) {
      if (!skill_message(dam, ch, victim, attacktype))
        dam_message(dam, ch, victim, attacktype);
    } else
      dam_message(dam, ch, victim, attacktype);
  }

  if (wound < dam) {
    if (dam < shield)
      send_to_char(victim, "Your shield absorbs %d damage, and can take %d more.\r\n", dam, shield - dam);
    else if (shield_affect(victim))
      send_to_char(victim, "Your shield absorbs %d damage, and can take no more.\r\n", dam - wound);
    else {
      send_to_char(victim, "Your shield absorbs %d damage and shatters!\r\n", dam - wound);
      act("The shield around $n shatters!", TRUE, victim, 0, 0, TO_ROOM);
    }
  }

  if (last_stand > 1 && !DEAD(victim)) {
    send_to_char(victim, "%sYou die.  Then you remember that you have done that before, and get on with it.%s\r\n",
      CCYEL(victim, C_SPR), CCNRM(victim, C_SPR));
    act("$n falls dead, and does not stop fighting!", TRUE, victim, 0, 0, TO_ROOM);
  } else if (last_stand && !DEAD(victim)) {
    send_to_char(victim, "%sThat should have felled you, but you refuse to go down!%s\r\n",
      CCYEL(victim, C_SPR), CCNRM(victim, C_SPR));
    act("$n should have fallen, but refuses to go down!", TRUE, victim, 0, 0, TO_ROOM);
  }

  if (last_rune && !DEAD(victim)) {
    send_to_char(victim, "%sThe rune over your heart flares, and holds you up!%s\r\n",
      CCYEL(victim, C_SPR), CCNRM(victim, C_SPR));
    act("A rune flares over $n's heart, and holds $m up!", TRUE, victim, 0, 0, TO_ROOM);
  }

  /* Use send_to_char -- act() doesn't send message if you are DEAD. */
  switch (GET_POS(victim)) {
  case POS_MORTALLYW:
    act("$n is mortally wounded, and will die soon, if not aided.", TRUE, victim, 0, 0, TO_ROOM);
    send_to_char(victim, "You are mortally wounded, and will die soon, if not aided.\r\n");
    break;
  case POS_INCAP:
    act("$n is incapacitated and will slowly die, if not aided.", TRUE, victim, 0, 0, TO_ROOM);
    send_to_char(victim, "You are incapacitated and will slowly die, if not aided.\r\n");
    break;
  case POS_STUNNED:
    act("$n is stunned, but will probably regain consciousness again.", TRUE, victim, 0, 0, TO_ROOM);
    send_to_char(victim, "You're stunned, but will probably regain consciousness again.\r\n");
    break;
  case POS_DEAD:
    act("$n is dead!  R.I.P.", FALSE, victim, 0, 0, TO_ROOM);
    send_to_char(victim, "You are dead!  Sorry...\r\n");
    break;

  default:			/* >= POSITION SLEEPING */
    if (wound > (GET_MAX_HIT(victim) / 4))
      send_to_char(victim, "That really did HURT!\r\n");

    if (GET_HIT(victim) < (GET_MAX_HIT(victim) / 4)) {
      send_to_char(victim, "%sYou wish that your wounds would stop BLEEDING so much!%s\r\n",
		CCRED(victim, C_SPR), CCNRM(victim, C_SPR));
      if (ch != victim && MOB_FLAGGED(victim, MOB_WIMPY))
	do_flee(victim, NULL, 0, 0);
    }
    if (!IS_NPC(victim) && GET_WIMP_LEV(victim) && (victim != ch) &&
	GET_HIT(victim) < GET_WIMP_LEV(victim) && GET_HIT(victim) > 0) {
      send_to_char(victim, "You wimp out, and attempt to flee!\r\n");
      do_flee(victim, NULL, 0, 0);
    }
    break;
  }

  /* Help out poor linkless people who are attacked */
  if (!IS_NPC(victim) && !(victim->desc) && GET_POS(victim) > POS_STUNNED) {
    do_flee(victim, NULL, 0, 0);
    if (!FIGHTING(victim)) {
      act("$n is rescued by divine forces.", FALSE, victim, 0, 0, TO_ROOM);
      GET_WAS_IN(victim) = IN_ROOM(victim);
      char_from_room(victim);
      char_to_room(victim, 0);
    }
  }

  /* A message script may have purged the victim or completed a nested kill. */
  if (lethal_hit)
    victim->char_specials.lethal_hit_pending = FALSE;
  if (DEAD(victim)) {
    free_kill_witnesses(witnesses);
    return (-1);
  }

  if (GET_POS(victim) <= POS_STUNNED && FIGHTING(victim) != NULL)
    stop_fighting(victim);

  /* Uh oh.  Victim died. */
  if (GET_POS(victim) == POS_DEAD) {
    if (!lethal_hit)
      witnesses = witnesses_to_death(victim, killer);
    victim->char_specials.death_in_progress = TRUE;
    if (killer != victim && IN_ROOM(killer) != IN_ROOM(victim))
      act("You sense that your poison has killed $N.", FALSE, killer, 0, victim, TO_CHAR);
    if (killer != victim && (IS_NPC(victim) || victim->desc)) {
      if (GROUP(killer))
	group_gain(killer, victim);
      else
        solo_gain(killer, victim);
    }

    if (!IS_NPC(victim)) {
      /* killer is whatever did the killing, and a mob has no invis level to
       * read: asking for one logs a SYSERR on every such death. */
      mudlog(BRF, MAX(LVL_IMMORT, MAX(IS_NPC(killer) ? 0 : GET_INVIS_LEV(killer), GET_INVIS_LEV(victim))), 
        TRUE, "%s killed by %s at %s", GET_NAME(victim), GET_NAME(killer), world[IN_ROOM(victim)].name);
      if (MOB_FLAGGED(killer, MOB_MEMORY))
	forget(killer, victim);
    }
    if (killer != victim)
      darklight_kill(killer, victim);
    /* Cant determine GET_GOLD on corpse, so do now and store */
    if (IS_NPC(victim)) {
      if ((IS_HAPPYHOUR) && (IS_HAPPYGOLD))
      {
        happy_gold = (long)(GET_GOLD(victim) * (((float)(HAPPY_GOLD))/(float)100));
        happy_gold = MAX(0, happy_gold);
        increase_gold(victim, happy_gold);
      }
      local_gold = GET_GOLD(victim);
      sprintf(local_buf,"%ld", (long)local_gold);
    }

    looter = killer != victim && IN_ROOM(killer) == IN_ROOM(victim) ? killer : NULL;
    finish_kill(victim, killer, witnesses, TRUE);
    /* There is no taking anything from a corpse in another room. */
    if (!looter)
      return (-1);
    ch = looter;
    if (GROUP(ch) && (local_gold > 0) && PRF_FLAGGED(ch, PRF_AUTOSPLIT) ) {
      generic_find("last.corpse", FIND_OBJ_ROOM, ch, &tmp_char, &corpse_obj);
      if (corpse_obj) {
        do_get(ch, "all.coin last.corpse", 0, 0);
        do_split(ch, local_buf, 0, 0);
      }
      /* need to remove the gold from the corpse */
    } else if (!IS_NPC(ch) && (ch != victim) && PRF_FLAGGED(ch, PRF_AUTOGOLD)) {
      do_get(ch, "all.coin last.corpse", 0, 0);
    }
    if (!IS_NPC(ch) && (ch != victim) && PRF_FLAGGED(ch, PRF_AUTOLOOT)) {
      /* last.corpse, not corpse: obj_to_room() appends, so a plain name
       * finds the oldest corpse in the room, not the one just made. */
      do_get(ch, "all last.corpse", 0, 0);
    }
    if (IS_NPC(victim) && !IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTOSAC)) {
      do_sac(ch, "last.corpse", 0, 0);
    }
    return (-1);
  }
  /* A message script may instead have healed the victim. */
  free_kill_witnesses(witnesses);
  if (attacker_was_pet)
    clear_pet_combat_if_idle(ch);
  if (victim_was_pet)
    clear_pet_combat_if_idle(victim);
  return (dam);
}

/* Return -1 for a kill, otherwise the damage dealt. A hit can trigger
 * movement or another death before its quest checks have finished. */
int damage(struct char_data *ch, struct char_data *victim, int dam, int attacktype)
{
  return damage_with_count(ch, victim, dam, attacktype, 1);
}

/* The same, for damage that is count missiles at once. A combat message can show
 * the count with #N. */
int damage_with_count(struct char_data *ch, struct char_data *victim, int dam, int attacktype, int count)
{
  int result;

  begin_pet_combat_action();
  result = apply_damage(ch, victim, dam, attacktype, count);
  end_pet_combat_action();
  return result;
}

/* What ch adds to the d20 when attacking. A monster has no class to give it a
 * base attack bonus: its hitroll is the whole of it. */
int attack_bonus(struct char_data *ch)
{
  int bonus = GET_HITROLL(ch) + str_app[GET_STR(ch)].tohit + race_attack_bonus(ch);

  if (!IS_NPC(ch))
    bonus += base_attack_bonus(GET_CLASS(ch), GET_LEVEL(ch));
  if (ch->char_specials.blinded)
    bonus -= TRICK_PENALTY;
  bonus += foresight_bonus(ch) - dazzle_penalty(ch);

  return bonus;
}

/* A natural 1 always misses and a natural 20 always hits. Anything else has to
 * reach the armor class. */
bool attack_roll_hits(int roll, int bonus, int armor_class)
{
  if (roll == 1)
    return FALSE;
  if (roll == 20)
    return TRUE;

  return roll + bonus >= armor_class;
}

/* The weapon ch fights with, or NULL for bare hands. During the attack from two-
 * weapon fighting it is the one in the other hand. */
static struct obj_data *wielded_weapon(struct char_data *ch)
{
  struct obj_data *wielded = GET_EQ(ch, ch == off_hand_attacker ? WEAR_HOLD : WEAR_WIELD);

  return (wielded && GET_OBJ_TYPE(wielded) == ITEM_WEAPON) ? wielded : NULL;
}

/* What a monster's level adds to every hit, to bring its average up to 0.8 times
 * its level, or to 16 from level 20 up. One that hits harder anyway gets nothing.
 * Spells on it don't count, or this would undo a curse. Charmed monsters fight
 * for a player, and get nothing either. */
int level_damage(struct char_data *ch)
{
  struct affected_type *af;
  int num, size, missing;

  if (!IS_NPC(ch) || AFF_FLAGGED(ch, AFF_CHARM))
    return 0;
  /* Losing its weapon has to cost a monster something. */
  if (ch->char_specials.disarmed)
    return ch->char_specials.armed_level_damage;

  /* In tenths, for the 0.8 and the halves in the average of the dice. */
  damage_dice(ch, &num, &size);
  missing = MIN(8 * GET_LEVEL(ch), 160) - 5 * num * (size + 1) -
    10 * (str_app[ch->real_abils.str].todam + GET_DAMROLL(ch));
  for (af = ch->affected; af; af = af->next)
    if (af->location == APPLY_DAMROLL)
      missing += 10 * af->modifier;

  return missing > 0 ? (missing + 5) / 10 : 0;
}

/* What Strength, damroll and a monster's level add to every hit. A monk strikes with
 * Dexterity, if that is better. */
int damage_bonus(struct char_data *ch)
{
  return str_app[IS_MONK(ch) ? MAX(GET_STR(ch), GET_DEX(ch)) : GET_STR(ch)].todam + GET_DAMROLL(ch) + level_damage(ch);
}

/* The dice ch rolls for a hit: the weapon's, or bare hands. A monster's own dice
 * can beat its weapon's, so a disarmed one gets a player's bare hands instead. */
void damage_dice(struct char_data *ch, int *num, int *size)
{
  struct obj_data *weapon = wielded_weapon(ch);

  if (weapon) {
    *num = GET_OBJ_VAL(weapon, 1);
    *size = GET_OBJ_VAL(weapon, 2);
  } else if (IS_NPC(ch) && !ch->char_specials.disarmed) {
    *num = ch->mob_specials.damnodice;
    *size = ch->mob_specials.damsizedice;
  } else if (IS_MONK(ch)) {
    open_hand_dice(GET_LEVEL(ch), num, size);
  } else {
    *num = 1;
    *size = 3;
  }
}

/* A weapon's type of critical hit. Objects saved before weapons had one can
 * hold any number in this value. */
const struct crit_type *weapon_crit_type(struct obj_data *weapon)
{
  int type = weapon ? GET_OBJ_VAL(weapon, 0) : CRIT_20_X2;

  return &crit_types[(type < 0 || type >= NUM_CRIT_TYPES) ? CRIT_20_X2 : type];
}

const struct crit_type *char_crit_type(struct char_data *ch)
{
  return weapon_crit_type(wielded_weapon(ch));
}

/* The mastery skill that goes with a weapon's type of damage. */
int weapon_mastery(struct obj_data *weapon)
{
  switch (GET_OBJ_VAL(weapon, 3) + TYPE_HIT) {
  case TYPE_SLASH:
  case TYPE_WHIP:
  case TYPE_CLAW:
    return SKILL_SLASHING;
  case TYPE_PIERCE:
  case TYPE_STAB:
  case TYPE_STING:
  case TYPE_BITE:
    return SKILL_PIERCING;
  default:
    return SKILL_BLUDGEONING;
  }
}

/* What a mastery skill adds to a hit. */
int mastery_damage(int level)
{
  return 1 + level / 10;
}

/* Whether a skill that works by itself does so this time. */
/* Whether a weapon can go in the other hand for two-weapon fighting. */
bool is_light_weapon(struct obj_data *obj)
{
  return GET_OBJ_TYPE(obj) == ITEM_WEAPON && CAN_WEAR(obj, ITEM_WEAR_WIELD) &&
    GET_OBJ_WEIGHT(obj) <= LIGHT_WEAPON_WEIGHT;
}

/* What the skill enhanced damage adds to every hit with a weapon. */
int enhanced_damage(int level)
{
  return level >= 35 ? 2 : 1;
}

static bool skill_works(struct char_data *ch, int skill)
{
  return !IS_NPC(ch) && rand_number(1, 101) <= GET_SKILL(ch, skill);
}

/* Whether weapon is the bane of what victim is. */
#define BANE_HIT_BONUS  2

static bool is_bane_of(struct obj_data *weapon, struct char_data *victim)
{
  return weapon && OBJ_FLAGGED(weapon, ITEM_UNDEAD_BANE) && IS_NPC(victim) && MOB_FLAGGED(victim, MOB_UNDEAD);
}

/* What a flaming, frost or shock weapon adds to a hit on victim, less what victim
 * resists. */
static int elemental_weapon_damage(struct char_data *ch, struct char_data *victim, struct obj_data *weapon)
{
  static const struct {
    int flag, damage_type;
    const char *to_char, *to_vict;  /* For the hardest hits. */
  } elements[] = {
    { ITEM_FLAMING, DAMAGE_FIRE,
      "Flames leap from $p to $N!", "Flames leap from $p to you!" },
    { ITEM_FROST, DAMAGE_COLD,
      "The cold of $p bites into $N!", "The cold of $p bites into you!" },
    { ITEM_SHOCK, DAMAGE_LIGHTNING,
      "Lightning jumps from $p to $N!", "Lightning jumps from $p to you!" }
  };
  int i, roll, dam = 0;

  for (i = 0; i < (int) (sizeof(elements) / sizeof(elements[0])); i++) {
    if (!OBJ_FLAGGED(weapon, elements[i].flag))
      continue;
    roll = dice(1, 6);
    dam += resisted_damage(victim, roll, elements[i].damage_type);
    if (roll == 6) {
      act(elements[i].to_char, FALSE, ch, weapon, victim, TO_CHAR);
      act(elements[i].to_vict, FALSE, ch, weapon, victim, TO_VICT | TO_SLEEP);
    }
  }
  return dam;
}

/* What a critical hit does besides damage, for someone who has mastered the
 * weapon. Piercing instead makes critical hits likelier. */
static void mastery_critical(struct char_data *ch, struct char_data *victim, int mastery)
{
  if (mastery == SKILL_SLASHING) {
    act("You open a bleeding wound on $N!", FALSE, ch, 0, victim, TO_CHAR);
    act("$n opens a bleeding wound on you!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
    act("$n opens a bleeding wound on $N!", FALSE, ch, 0, victim, TO_NOTVICT);
    victim->char_specials.bleeding = BLEEDING_ROUNDS;
    victim->char_specials.bled_by = GET_IDNUM(ch);
  } else if (mastery == SKILL_BLUDGEONING && FIGHTING(victim)) {
    act("Your blow leaves $N dazed!", FALSE, ch, 0, victim, TO_CHAR);
    act("$n's blow leaves you dazed!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
    act("$n's blow leaves $N dazed!", FALSE, ch, 0, victim, TO_NOTVICT);
    victim->char_specials.dazed = TRUE;
  }
}

/* One hit with a poisoned weapon uses up some of the poison on it. */
static void poison_with_weapon(struct char_data *ch, struct char_data *victim, struct obj_data *weapon)
{
  int level = weapon->poison_level;

  if (--weapon->poison_hits == 0)
    act("The last of the poison is gone from $p.", FALSE, ch, weapon, 0, TO_CHAR);
  if (poison_char(ch, victim, level, spell_save_dc(ch, level)) == POISON_TOOK_HOLD)
    act("Your poison takes hold of $N!", FALSE, ch, 0, victim, TO_CHAR);
}

/* What a stab in the back or an execution multiplies damage by, or 0 for any other attack. */
static int stab_multiplier(struct char_data *ch, int type)
{
  switch (type) {
  case SKILL_BACKSTAB:
    return backstab_mult(GET_LEVEL(ch));
  case SKILL_SECOND_BACKSTAB:
    return GET_LEVEL(ch) >= 25 ? 3 : 2;
  case SKILL_CIRCLE:
    return CIRCLE_MULTIPLIER;
  case SKILL_EXECUTE:
  case SKILL_VERDICT:
    return EXECUTE_MULTIPLIER;
  default:
    return 0;
  }
}

/* One chance to meet a blow, of skill / divisor percent and the defense bonus. */
static bool defense_works(struct char_data *ch, struct char_data *victim, int skill, int divisor)
{
  int chance = GET_SKILL(victim, skill) / divisor, roll;

  if (!chance)
    return FALSE;

  chance += apply_bonus(victim, APPLY_DEFENSE);
  roll = rand_number(1, 100);
  if (CONFIG_DEBUG_MODE >= NRM) {
    send_to_char(ch, "\t2[%s rolls %d for %s, and needs %d or less: %s]\tn\r\n",
      GET_NAME(victim), roll, skill_name(skill), chance, roll <= chance ? "works" : "fails");
    send_to_char(victim, "\t3[You roll %d for %s, and need %d or less: %s]\tn\r\n",
      roll, skill_name(skill), chance, roll <= chance ? "works" : "fails");
  }
  return roll <= chance;
}

/* One roll to dodge a blow: SKILL_DODGE avoids it, PARTIAL_DODGE halves it, and
 * 0 is a failure. */
static int dodge(struct char_data *ch, struct char_data *victim)
{
  int avoid = GET_SKILL(victim, SKILL_DODGE) / 5, halve = GET_SKILL(victim, SKILL_DODGE) / 2;
  int roll, result;

  if (!halve)
    return 0;

  avoid += apply_bonus(victim, APPLY_DEFENSE);
  halve += apply_bonus(victim, APPLY_DEFENSE);
  roll = rand_number(1, 100);
  result = roll <= avoid ? SKILL_DODGE : roll <= halve ? PARTIAL_DODGE : 0;
  if (CONFIG_DEBUG_MODE >= NRM) {
    const char *text = result == SKILL_DODGE ? "avoids it" : result ? "halves it" : "fails";

    send_to_char(ch, "\t2[%s rolls %d for dodge, and needs %d or less to avoid, %d to halve: %s]\tn\r\n",
      GET_NAME(victim), roll, avoid, halve, text);
    send_to_char(victim, "\t3[You roll %d for dodge, and need %d or less to avoid, %d to halve: %s]\tn\r\n",
      roll, avoid, halve, text);
  }
  return result;
}

/* The defense victim meets a blow with, or 0. Only one can work on a blow. It
 * takes a player on their feet. */
static int meet_blow(struct char_data *ch, struct char_data *victim)
{
  int dodged;

  if (IS_NPC(victim) || GET_POS(victim) < POS_FIGHTING)
    return 0;

  if ((dodged = dodge(ch, victim)))
    return dodged;
  if (defense_works(ch, victim, SKILL_EVADE, 5))
    return SKILL_EVADE;
  if (GET_EQ(victim, WEAR_SHIELD) && defense_works(ch, victim, SKILL_SHIELD_BLOCK, 5))
    return SKILL_SHIELD_BLOCK;
  if (wielded_weapon(victim) && defense_works(ch, victim, SKILL_PARRY, 4))
    return SKILL_PARRY;
  return 0;
}

/* Whether a blow can still be answered. */
static bool can_answer(struct char_data *victim, struct char_data *attacker)
{
  return attacker != victim && !DEAD(victim) && !DEAD(attacker) &&
    IN_ROOM(victim) == IN_ROOM(attacker);
}

/* Attacker has landed a blow on victim. An elemental shield, spirit guardians and
 * runes hurt the attacker for it. This may kill the attacker. */
void answer_blow(struct char_data *victim, struct char_data *attacker)
{
  struct affected_type *shield;
  int level = GET_LEVEL(victim), spellnum;

  if (!can_answer(victim, attacker))
    return;

  shield = shield_affect(victim);
  if (shield && is_elemental_shield(shield->spell)) {
    /* Damage can set off scripts, which may end the spell. */
    spellnum = shield->spell;
    if (damage(victim, attacker, dice(1, 6) + level / 5, spellnum) > 0 && can_answer(victim, attacker)) {
      if (spellnum == SPELL_ICE_SHIELD && !cant_be_slowed(attacker) && rand_number(1, 100) <= 12) {
        act("The cold slows $N down!", FALSE, victim, 0, attacker, TO_CHAR);
        act("The cold slows you down!", FALSE, victim, 0, attacker, TO_VICT | TO_SLEEP);
        act("The cold slows $N down!", FALSE, victim, 0, attacker, TO_NOTVICT);
        attacker->char_specials.slowed = SLOWED_ROUNDS;
      } else if (spellnum == SPELL_STORM_SHIELD && FIGHTING(attacker) && !attacker->char_specials.dazed &&
          rand_number(1, 100) <= 15 &&
          !saving_throw(victim, attacker, SAVING_FORT, spell_save_dc(victim, level), -4)) {
        act("The shock leaves $N dazed!", FALSE, victim, 0, attacker, TO_CHAR);
        act("The shock leaves you dazed!", FALSE, victim, 0, attacker, TO_VICT | TO_SLEEP);
        act("The shock leaves $N dazed!", FALSE, victim, 0, attacker, TO_NOTVICT);
        attacker->char_specials.dazed = TRUE;
      }
    }
  }

  /* Lesser guardians hold back while something worn gives a sanctuary. */
  if (can_answer(victim, attacker) && affected_by_spell(victim, SPELL_SPIRIT_GUARDIANS) &&
      (greater_guardians(victim) || !AFF_FLAGGED(victim, AFF_SANCTUARY)))
    damage(victim, attacker, dice(1, 8) + level / (greater_guardians(victim) ? 5 : 10), SPELL_SPIRIT_GUARDIANS);

  if (can_answer(victim, attacker))
    answer_with_runes(victim, attacker);
}

static void attack(struct char_data *ch, struct char_data *victim, int type, int penalty);

/* A stab in the back that landed may make victim hit less hard for a while.
 * Circle does it half as often. */
static void crippling_strike(struct char_data *ch, struct char_data *victim, int type)
{
  if (IS_NPC(ch) ||
      rand_number(1, 101) > GET_SKILL(ch, SKILL_CRIPPLING_STRIKE) / (type == SKILL_CIRCLE ? 2 : 1))
    return;

  act("Your stab cripples $N!", FALSE, ch, 0, victim, TO_CHAR);
  act("$n's stab cripples you!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
  act("$n's stab cripples $N!", FALSE, ch, 0, victim, TO_NOTVICT);
  victim->char_specials.crippled = CRIPPLED_ROUNDS;
}

/* A blow that attacker aimed at victim, landed or not, may bring one back. It
 * is no attack of its own, so nobody can counter it. */
static void counter_attack(struct char_data *victim, struct char_data *attacker)
{
  int num, size;

  if (IS_NPC(victim) || !can_answer(victim, attacker) || GET_POS(victim) < POS_FIGHTING ||
      victim->char_specials.dazed || victim->char_specials.stunned ||
      !defense_works(attacker, victim, SKILL_COUNTER_ATTACK, 8))
    return;

  damage_dice(victim, &num, &size);
  if (damage(victim, attacker, dice(num, size) + GET_LEVEL(victim) / 10, SKILL_COUNTER_ATTACK) > 0)
    answer_blow(attacker, victim);
}

/* Ch has just killed victim, and may strike the next monster that is fighting
 * ch. That attack cannot lead to another. */
static void cleave(struct char_data *ch, struct char_data *victim)
{
  static bool cleaving = FALSE;
  struct char_data *next;

  if (cleaving || !IS_NPC(victim) || DEAD(ch) || GET_POS(ch) < POS_FIGHTING || IN_ROOM(ch) == NOWHERE)
    return;
  for (next = world[IN_ROOM(ch)].people; next; next = next->next_in_room)
    if (next != victim && IS_NPC(next) && !DEAD(next) && FIGHTING(next) == ch)
      break;
  if (!next || !skill_works(ch, SKILL_CLEAVE))
    return;

  if (FIGHTING(ch) && DEAD(FIGHTING(ch)))
    stop_fighting(ch);
  act("Your swing carries on into $N!", FALSE, ch, 0, next, TO_CHAR);
  act("$n's swing carries on into you!", FALSE, ch, 0, next, TO_VICT);
  act("$n's swing carries on into $N!", FALSE, ch, 0, next, TO_NOTVICT);
  cleaving = TRUE;
  attack(ch, next, TYPE_UNDEFINED, 0);
  cleaving = FALSE;
}

/* One attack. The penalty comes off the attack roll. Only a round's extra
 * attacks have one, and those do not set off fight and hit percentage triggers,
 * which run once a round. */
static void attack(struct char_data *ch, struct char_data *victim, int type, int penalty)
{
  struct obj_data *wielded = wielded_weapon(ch);
  const struct crit_type *crit;
  int w_type, victim_ac, bonus, dam, diceroll, confirm = 0;
  int i, num, size, times = 1, mastery = 0, mastery_bonus = 0, sharp_bonus = 0, enhanced = 0;
  int ability_bonus = 0, elements = 0;
  int stab_mult = stab_multiplier(ch, type), defense = 0;
  bool debug = CONFIG_DEBUG_MODE >= NRM;

  /* Check that the attacker and victim exist */
  if (!ch || !victim) return;

  /* Someone whose last attack was answered with a killing blow. */
  if (DEAD(ch)) return;

  /* check if the character has a fight trigger */
  if (!penalty)
    fight_mtrigger(ch);

  /* Do some sanity checking, in case someone flees, etc. */
  if (IN_ROOM(ch) != IN_ROOM(victim)) {
    if (FIGHTING(ch) && FIGHTING(ch) == victim)
      stop_fighting(ch);
    return;
  }

  /* Find the weapon type (for display purposes only) */
  if (wielded)
    w_type = GET_OBJ_VAL(wielded, 3) + TYPE_HIT;
  else {
    if (IS_NPC(ch) && ch->mob_specials.attack_type != 0 && !ch->char_specials.disarmed)
      w_type = ch->mob_specials.attack_type + TYPE_HIT;
    else
      w_type = TYPE_HIT;
  }
  if (stab_mult)
    w_type = type == SKILL_SECOND_BACKSTAB ? SKILL_BACKSTAB : type;

  /* The attack roll is a d20 plus this, and has to reach the armor class. */
  bonus = attack_bonus(ch) - penalty - eclipse_penalty(ch, victim) - noon_penalty(ch, victim);
  if (is_bane_of(wielded, victim))
    bonus += BANE_HIT_BONUS;
  victim_ac = compute_armor_class(victim);

  /* roll the die and take your chances... */
  diceroll = rand_number(1, 20);

  /* Someone asleep is always hit. */
  dam = !AWAKE(victim) || is_untouchable(ch) || attack_roll_hits(diceroll, bonus, victim_ac);

  /* A high enough roll threatens a critical hit, and is one if a second attack
   * roll hits too. A backstab or circle already multiplies its damage. */
  crit = weapon_crit_type(wielded);
  if (dam && wielded && skill_works(ch, weapon_mastery(wielded))) {
    mastery = weapon_mastery(wielded);
    mastery_bonus = mastery_damage(GET_LEVEL(ch));
  }
  if (dam && wielded && skill_works(ch, SKILL_ENHANCED_DAMAGE))
    enhanced = enhanced_damage(GET_LEVEL(ch));
  if (dam && !stab_mult &&
      diceroll >= crit->threat - (mastery == SKILL_PIERCING ? 1 : 0) -
        (wielded && OBJ_FLAGGED(wielded, ITEM_KEEN) ? 1 : 0)) {
    confirm = rand_number(1, 20);
    if (!AWAKE(victim) || attack_roll_hits(confirm, bonus, victim_ac))
      times = crit->multiplier;
  }

  /* Show both sides the roll if debugging is on, for judging the numbers. */
  if (debug) {
    const char *result = !AWAKE(victim) || is_untouchable(ch) ? "automatic hit" : dam ? "hit" : "miss";

    send_to_char(ch, "\t2[You roll %d%+d = %d against armor class %d: %s]\tn\r\n",
      diceroll, bonus, diceroll + bonus, victim_ac, result);
    send_to_char(victim, "\t3[%s rolls %d%+d = %d against your armor class %d: %s]\tn\r\n",
      GET_NAME(ch), diceroll, bonus, diceroll + bonus, victim_ac, result);

    if (confirm) {
      result = times > 1 ? "critical hit" : "normal hit";
      send_to_char(ch, "\t2[To confirm a critical, you roll %d%+d = %d: %s]\tn\r\n",
        confirm, bonus, confirm + bonus, result);
      send_to_char(victim, "\t3[To confirm a critical, %s rolls %d%+d = %d: %s]\tn\r\n",
        GET_NAME(ch), confirm, bonus, confirm + bonus, result);
    }
  }

  /* There is no defense against a stab in the back. */
  if (dam && !stab_mult)
    defense = meet_blow(ch, victim);
  if (dam && !stab_mult && !defense && shroud_hides(victim))
    defense = SHROUDED;
  if (dam && !stab_mult && !defense && stillness_turns_blow(victim))
    defense = TURNED_ASIDE;
  if (dam && !stab_mult && !defense && race_lets_blow_through(victim))
    defense = WENT_THROUGH;
  if (dam && (!defense || defense_halves(defense)) && image_takes_blow(victim))
    defense = MIRROR_IMAGE_STRUCK;
  if (defense && !defense_halves(defense))
    dam = 0;

  if (!dam) {
    /* the attacker missed the victim, or was stopped */
    defense_used = defense;
    damage(ch, victim, 0, w_type);
  } else {
    if (times > 1 && rand_number(1, 100) <= apply_bonus(victim, APPLY_CRIT_GUARD)) {
      times = 1;
      act("$N's equipment turns your critical hit into a normal one!", FALSE, ch, 0, victim, TO_CHAR);
      act("Your equipment turns $n's critical hit into a normal one!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
    }

    /* okay, we know the guy has been hit.  now calculate damage: the dice,
     * plus Strength and damroll. A critical hit rolls and adds it all again. */
    damage_dice(ch, &num, &size);
    for (dam = 0, i = 0; i < times; i++)
      dam += dice(num, size) + damage_bonus(ch);

    /* Include a damage multiplier if victim isn't ready to fight:
     * Sitting or resting 1.5 x normal
     * Sleeping, stunned or incapacitated 2 x normal
     * Mortally wounded 3 x normal */
    if (GET_POS(victim) == POS_SITTING || GET_POS(victim) == POS_RESTING)
      dam += dam / 2;
    else if (GET_POS(victim) == POS_MORTALLYW)
      dam *= 3;
    else if (GET_POS(victim) < POS_RESTING)
      dam *= 2;

    /* at least 1 hp damage min per hit */
    dam = MAX(1, dam);

    if (stab_mult)
      dam *= stab_mult;

    /* Mastery and a sharp edge add once, however much the rest is multiplied. */
    dam += mastery_bonus + enhanced;
    if (wielded && wielded->sharp_hits) {
      sharp_bonus = wielded->sharp_bonus;
      dam += sharp_bonus;
    }
    /* So do the abilities of the weapon. */
    if (wielded)
      ability_bonus = elemental_weapon_damage(ch, victim, wielded);
    if (is_bane_of(wielded, victim))
      ability_bonus += dice(2, 6);
    ability_bonus += hybrid_blow_damage(ch, victim, &elements) + hunter_blow_damage(ch, victim);
    dam += ability_bonus;
    dam += blood_price_damage(ch, dam);
    if (defense_halves(defense))
      dam = MAX(1, dam / 2);
    if (ch->char_specials.crippled)
      dam = MAX(1, dam * 3 / 4);

    if (debug) {
      send_to_char(ch, "\t2[Damage %dd%d%+d, times %d, mastery %+d, edge %+d, enhanced %+d, ability %+d%s: %d]\tn\r\n",
        num, size, damage_bonus(ch), stab_mult ? stab_mult : times,
        mastery_bonus, sharp_bonus, enhanced, ability_bonus, defense_halves(defense) ? ", halved" : "", dam);
      send_to_char(victim, "\t3[Damage %dd%d%+d, times %d, mastery %+d, edge %+d, enhanced %+d, ability %+d%s: %d]\tn\r\n",
        num, size, damage_bonus(ch), stab_mult ? stab_mult : times,
        mastery_bonus, sharp_bonus, enhanced, ability_bonus, defense_halves(defense) ? ", halved" : "", dam);
    }

    landing_critical = times > 1;
    defense_used = defense;
    dam = damage(ch, victim, dam, w_type);
    if (times > 1 && dam > 0 && !DEAD(victim) && IN_ROOM(ch) == IN_ROOM(victim))
      mastery_critical(ch, victim, mastery);
    if (stab_mult && type != SKILL_EXECUTE && type != SKILL_VERDICT && dam > 0 && !DEAD(victim) && IN_ROOM(ch) == IN_ROOM(victim))
      crippling_strike(ch, victim, type);
    if (sharp_bonus && dam > 0 && wielded_weapon(ch) == wielded &&
        wielded->sharp_hits && --wielded->sharp_hits == 0)
      act("The edge you put on $p is worn down.", FALSE, ch, wielded, 0, TO_CHAR);
    if (dam > 0 && !DEAD(victim) && IN_ROOM(ch) == IN_ROOM(victim) &&
        wielded && wielded_weapon(ch) == wielded && wielded->poison_hits)
      poison_with_weapon(ch, victim, wielded);
    hybrid_blow_effects(ch, victim, dam > 0 ? elements : 0);
  }

  /* check if the victim has a hitprcnt trigger */
  if (!penalty)
    hitprcnt_mtrigger(victim);

  if (dam > 0)
    answer_blow(victim, ch);
  if (!stab_mult)
    counter_attack(victim, ch);
  if (dam < 0 && DEAD(victim))
    cleave(ch, victim);
}

void hit(struct char_data *ch, struct char_data *victim, int type)
{
  attack(ch, victim, type, 0);
}

/* Whether ch can go on attacking victim this round. The last attack, or a script
 * it set off, may have ended the fight. */
static bool still_fighting(struct char_data *ch, struct char_data *victim)
{
  return !DEAD(ch) && !DEAD(victim) && FIGHTING(ch) == victim &&
    IN_ROOM(ch) == IN_ROOM(victim) && GET_POS(ch) >= POS_FIGHTING;
}

/* The rest of ch's attacks this round, on the same victim, each harder to land
 * than the one before. */
static void extra_attacks(struct char_data *ch, struct char_data *victim)
{
  static const int skills[] = { SKILL_SECOND_ATTACK, SKILL_THIRD_ATTACK, SKILL_FOURTH_ATTACK };
  int i;

  for (i = 0; i < 3; i++) {
    if (!still_fighting(ch, victim))
      return;

    if (IS_NPC(ch) ? (i == 0 && GET_LEVEL(ch) >= MOB_SECOND_ATTACK_LEVEL) : skill_works(ch, skills[i]))
      attack(ch, victim, TYPE_UNDEFINED, (i + 1) * EXTRA_ATTACK_PENALTY);
  }

  if (still_fighting(ch, victim) && ch->char_specials.stillness)
    attack(ch, victim, TYPE_UNDEFINED, EXTRA_ATTACK_PENALTY);

  if (still_fighting(ch, victim) && affected_by_spell(ch, SPELL_HASTE))
    attack(ch, victim, TYPE_UNDEFINED, EXTRA_ATTACK_PENALTY);

  if (still_fighting(ch, victim) && wielded_weapon(ch) && GET_EQ(ch, WEAR_HOLD) &&
      is_light_weapon(GET_EQ(ch, WEAR_HOLD)) && skill_works(ch, SKILL_TWO_WEAPON)) {
    off_hand_attacker = ch;
    attack(ch, victim, TYPE_UNDEFINED, OFF_HAND_PENALTY);
    off_hand_attacker = NULL;
  }
}

/* Knock a monster's weapon out of its hands. It goes to the monster's inventory,
 * so that nobody can run off with it. */
bool disarm(struct char_data *victim)
{
  struct obj_data *weapon = wielded_weapon(victim);

  if (!IS_NPC(victim) || !weapon)
    return FALSE;

  victim->char_specials.armed_level_damage = level_damage(victim);
  obj_to_char(unequip_char(victim, WEAR_WIELD), victim);
  victim->char_specials.lost_weapon = weapon;
  /* It is counted down before each round, and the weapon comes back at 0. */
  victim->char_specials.disarmed = DISARM_ROUNDS + 1;
  return TRUE;
}

/* Bring every disarmed monster a round closer to getting its weapon back. */
static void pick_up_weapons(void)
{
  struct char_data *ch;
  struct obj_data *weapon;

  for (ch = character_list; ch; ch = ch->next) {
    if (!ch->char_specials.disarmed || DEAD(ch) || IN_ROOM(ch) == NOWHERE)
      continue;
    if (--ch->char_specials.disarmed > 0)
      continue;
    if (GET_POS(ch) <= POS_SLEEPING) {
      ch->char_specials.disarmed = 1;	/* Try again next round. */
      continue;
    }

    for (weapon = ch->carrying; weapon; weapon = weapon->next_content)
      if (weapon == ch->char_specials.lost_weapon)
        break;
    ch->char_specials.lost_weapon = NULL;
    if (!weapon || GET_EQ(ch, WEAR_WIELD))
      continue;

    act("$n snatches up $p again!", TRUE, ch, weapon, 0, TO_ROOM);
    obj_from_char(weapon);
    equip_char(ch, weapon, WEAR_WIELD);
  }
}

/* Take a round of blood from everyone with a bleeding wound. */
static void bleed(void)
{
  struct char_data *victim, *next, *ch;

  for (victim = character_list; victim; victim = next) {
    next = victim->next;
    if (!victim->char_specials.bleeding || DEAD(victim) || IN_ROOM(victim) == NOWHERE)
      continue;
    victim->char_specials.bleeding--;

    /* The player who made the wound gets the credit while still in this fight.
     * Damage from anyone else would drag them back into one. */
    for (ch = world[IN_ROOM(victim)].people; ch; ch = ch->next_in_room)
      if (!IS_NPC(ch) && GET_IDNUM(ch) == victim->char_specials.bled_by && FIGHTING(ch))
        break;
    damage(ch ? ch : victim, victim, dice(1, 6), TYPE_BLEEDING);
  }
}

/* Whoever has the given script id, for lasting harm they did to ch. It is ch if
 * they are gone or it was nobody's doing. */
static struct char_data *harmer_of(struct char_data *ch, long id)
{
  struct char_data *who;

  if (!id)
    return ch;
  who = find_char(id);
  return who && !DEAD(who) && IN_ROOM(who) != NOWHERE ? who : ch;
}

/* Take a round of poison from everyone who still has damage to come. */
static void poison_everyone(void)
{
  struct char_data *victim, *next;

  for (victim = character_list; victim; victim = next) {
    next = victim->next;
    if (!victim->char_specials.poison_rounds || DEAD(victim) || IN_ROOM(victim) == NOWHERE)
      continue;
    /* Something other than a cure may have taken the poison away. */
    if (!affected_by_spell(victim, SPELL_POISON)) {
      victim->char_specials.poison_rounds = 0;
      continue;
    }
    victim->char_specials.poison_rounds--;
    poisoner = harmer_of(victim, victim->char_specials.poisoned_by);
    damage(victim, victim, roll_poison_damage(victim), SPELL_POISON);
  }
}

/* Take a round of pain from everyone a power word still hurts. */
static void pain_everyone(void)
{
  struct char_data *victim, *next;

  for (victim = character_list; victim; victim = next) {
    next = victim->next;
    if (!victim->char_specials.pain_rounds || DEAD(victim) || IN_ROOM(victim) == NOWHERE)
      continue;
    victim->char_specials.pain_rounds--;
    poisoner = harmer_of(victim, victim->char_specials.pained_by);
    damage(victim, victim, victim->char_specials.pain_damage, SPELL_POWER_WORD_PAIN);
  }
}

/* Heal everyone with a regeneration spell for a round. */
static void regenerate(void)
{
  struct char_data *ch;
  int healed;

  for (ch = character_list; ch; ch = ch->next) {
    if (!ch->char_specials.regen_rounds || DEAD(ch) || IN_ROOM(ch) == NOWHERE)
      continue;
    healed = MIN(ch->char_specials.regen_points, GET_MAX_HIT(ch) - GET_HIT(ch));
    if (healed > 0) {
      GET_HIT(ch) += healed;
      update_pos(ch);
      send_to_char(ch, "Your wounds close, and you regain %d hit point%s.\r\n", healed, healed == 1 ? "" : "s");
    }
    if (--ch->char_specials.regen_rounds == 0)
      send_to_char(ch, "Your wounds stop closing by themselves.\r\n");
  }
}

/* Give those with arcane focus some mana back for each round of a fight. */
static void focus_mana(void)
{
  struct char_data *ch;

  for (ch = combat_list; ch; ch = ch->next_fighting)
    if (GET_MANA(ch) < GET_MAX_MANA(ch) && skill_works(ch, SKILL_ARCANE_FOCUS))
      GET_MANA(ch) = MIN(GET_MAX_MANA(ch), GET_MANA(ch) + GET_LEVEL(ch) / 5);
}

/* Bring everyone hampered by a feint, a dirty trick or a crippling strike a round
 * closer to getting over it, and count down what hybrids wait for. */
static void end_tricks(void)
{
  struct char_data *ch;

  for (ch = character_list; ch; ch = ch->next) {
    if (DEAD(ch) || IN_ROOM(ch) == NOWHERE)
      continue;
    end_hybrid_rounds(ch);
    end_darklight_rounds(ch);
    if (ch->char_specials.feinted && --ch->char_specials.feinted == 0) {
      send_to_char(ch, "You raise your guard again.\r\n");
      act("$n raises $s guard again.", TRUE, ch, 0, 0, TO_ROOM);
    }
    if (ch->char_specials.stun_ward)
      ch->char_specials.stun_ward--;
    if (ch->char_specials.blinded && --ch->char_specials.blinded == 0) {
      send_to_char(ch, "You blink the sand out of your eyes.\r\n");
      act("$n blinks the sand out of $s eyes.", TRUE, ch, 0, 0, TO_ROOM);
    }
    if (ch->char_specials.crippled && --ch->char_specials.crippled == 0) {
      send_to_char(ch, "Your strength returns.\r\n");
      act("$n shakes off the pain of the stab.", TRUE, ch, 0, 0, TO_ROOM);
    }
  }
}

/* control the fights going on.  Called every 2 seconds from comm.c. */
void perform_violence(void)
{
  struct char_data *ch, *tch, *victim;
  bool slowed;

  bleed();
  poison_everyone();
  pain_everyone();
  burn_on_hallowed_ground();
  relentless_strikes();
  shine_at_noon();
  regenerate();
  focus_mana();
  pick_up_weapons();

  for (ch = combat_list; ch; ch = next_combat_list) {
    next_combat_list = ch->next_fighting;

    if (FIGHTING(ch) == NULL || IN_ROOM(ch) != IN_ROOM(FIGHTING(ch))) {
      stop_fighting(ch);
      continue;
    }

    if (IS_NPC(ch)) {
      if (GET_MOB_WAIT(ch) > 0) {
        GET_MOB_WAIT(ch) -= PULSE_VIOLENCE;
        continue;
      }
      GET_MOB_WAIT(ch) = 0;
      if (GET_POS(ch) < POS_FIGHTING) {
        GET_POS(ch) = POS_FIGHTING;
        act("$n scrambles to $s feet!", TRUE, ch, 0, 0, TO_ROOM);
      }
    }

    if (GET_POS(ch) < POS_FIGHTING) {
      send_to_char(ch, "You can't fight while sitting!!\r\n");
      continue;
    }

 if (GROUP(ch) && GROUP(ch)->members && GROUP(ch)->members->iSize) {
      struct iterator_data Iterator;

      tch = (struct char_data *) merge_iterator(&Iterator, GROUP(ch)->members);
    for (; tch ; tch = next_in_list(&Iterator)) {
        if (tch == ch)
          continue;
        if (!IS_NPC(tch) && !PRF_FLAGGED(tch, PRF_AUTOASSIST))
          continue;
        if (IN_ROOM(ch) != IN_ROOM(tch))
          continue;
        if (FIGHTING(tch))
          continue;
        if (GET_POS(tch) != POS_STANDING)
          continue;
        if (!CAN_SEE(tch, ch))
          continue;
      
        do_assist(tch, GET_NAME(ch), 0, 0);				  
      }
    }

    if (ch->char_specials.stunned) {
      ch->char_specials.stunned--;
      send_to_char(ch, "You are stunned, and can't attack!\r\n");
      act("$n is stunned, and can't attack!", TRUE, ch, 0, 0, TO_ROOM);
      continue;
    }

    if (ch->char_specials.dazed) {
      ch->char_specials.dazed = FALSE;
      send_to_char(ch, "You are too dazed to attack!\r\n");
      act("$n is too dazed to attack!", TRUE, ch, 0, 0, TO_ROOM);
      continue;
    }

    if (poison_level(ch) == POISON_DEADLY && rand_number(1, 4) == 1) {
      send_to_char(ch, "The poison doubles you over, and you can't attack!\r\n");
      act("$n doubles over from the poison, and can't attack!", TRUE, ch, 0, 0, TO_ROOM);
      continue;
    }

    victim = FIGHTING(ch);
    slowed = ch->char_specials.slowed > 0;
    if (slowed)
      ch->char_specials.slowed--;
    hit(ch, victim, TYPE_UNDEFINED);
    if (!slowed)
      extra_attacks(ch, victim);
    if (MOB_FLAGGED(ch, MOB_SPEC) && GET_MOB_SPEC(ch) && !MOB_FLAGGED(ch, MOB_NOTDEADYET)) {
      char actbuf[MAX_INPUT_LENGTH] = "";
      (GET_MOB_SPEC(ch)) (ch, ch, 0, actbuf);
    }
  }

  end_tricks();
  collect_debts();
}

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
#include "fight.h"
#include "d20.h"
#include "feats.h"
#include "classfeat.h"
#include "race.h"
#include "warlock.h"
#include "moblevel.h"
#include "shop.h"
#include "quest.h"
#include "gather.h"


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

/* local (file scope only) variables */
static struct char_data *next_combat_list = NULL;

/* The attack whose damage() call is running, so that the messages can show its
 * dice. A trigger or a free attack can start another one inside it. */
static struct shown_attack {
  struct char_data *ch, *victim;
  const struct attack_roll *roll;
  char damage_dice[128];    /* "1d8+3" */
  int rolled;               /* what the dice came to */
  int defense;              /* SKILL_PARRY or SKILL_EVADE if victim used it, or 0 */
} *shown_attack = NULL;

/* local file scope utility functions */
static void perform_group_gain(struct char_data *ch, int base, struct char_data *victim);
static void dam_message(int dam, struct char_data *ch, struct char_data *victim, int w_type);
static void make_corpse(struct char_data *ch);
static void respawn(struct char_data *ch);
static void change_alignment(struct char_data *ch, struct char_data *victim);
static void group_gain(struct char_data *ch, struct char_data *victim);
static void solo_gain(struct char_data *ch, struct char_data *victim);
/** @todo refactor this function name */
static char *replace_string(const char *str, const char *weapon_singular, const char *weapon_plural);


#define IS_WEAPON(type) (((type) >= TYPE_HIT) && ((type) < TYPE_SUFFERING))
/* The Fight related routines */
void appear(struct char_data *ch)
{
  if (affected_by_spell(ch, SPELL_INVISIBLE))
    affect_from_char(ch, SPELL_INVISIBLE);
  if (affected_by_spell(ch, GIFT_UNSEEN))
    affect_from_char(ch, GIFT_UNSEEN);

  REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_INVISIBLE);
  REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_HIDE);

  if (IS_NPC(ch) || GET_LEVEL(ch) < LVL_IMMORT)
    act("$n slowly fades into existence.", FALSE, ch, 0, 0, TO_ROOM);
  else
    act("You feel a strange presence as $n appears, seemingly from nowhere.",
	FALSE, ch, 0, 0, TO_ROOM);
}

/* Someone asleep or worse has no Dexterity bonus, and neither has someone who
 * is stunned or was caught before their fight has begun. */
static bool is_flat_footed(struct char_data *ch)
{
  if (!AWAKE(ch) || ch->char_specials.stunned > 0)
    return TRUE;

  return !FIGHTING(ch) && !has_feat(ch, FEAT_UNCANNY_DODGE);
}

/* The armor class ch is defending with right now. */
int compute_armor_class(struct char_data *ch)
{
  int ac = armor_class(ch, is_flat_footed(ch) ? AC_FLAT_FOOTED : AC_NORMAL);

  if (AFF_FLAGGED(ch, AFF_BLIND) && has_feat(ch, FEAT_BLIND_FIGHT))
    ac += 4;

  return ac;
}

/* The same, for something that only has to touch ch: armor, a shield and a
 * thick hide are no help. */
int compute_touch_ac(struct char_data *ch)
{
  return compute_armor_class(ch) - ac_part(ch, AC_PART_ARMOR) -
         ac_part(ch, AC_PART_SHIELD) - ac_part(ch, AC_PART_NATURAL);
}

/* Make a touch attack. Natural 20s and 1s decide it like any other. */
bool touch_attack(struct char_data *ch, struct char_data *victim, int bonus)
{
  if (!AWAKE(victim))
    return TRUE;

  return attack_hits(roll_d20(), bonus, compute_touch_ac(victim));
}

/* A touch attack with something thrown leans on Dexterity, not Strength. */
bool ranged_touch(struct char_data *ch, struct char_data *victim)
{
  return touch_attack(ch, victim, char_base_attack(ch) + ability_mod(GET_DEX(ch)) +
      size_modifier(GET_SIZE(ch)) + GET_HITROLL(ch));
}

/* A hostile act that does no damage still starts a fight. */
void engage(struct char_data *ch, struct char_data *victim)
{
  if (ch == victim || DEAD(ch) || DEAD(victim) || IN_ROOM(ch) != IN_ROOM(victim) ||
      !pk_allowed(ch, victim))
    return;
  if (AFF_FLAGGED(ch, AFF_INVISIBLE) || AFF_FLAGGED(ch, AFF_HIDE))
    appear(ch);
  if (!FIGHTING(ch) && GET_POS(ch) > POS_STUNNED)
    set_fighting(ch, victim);
  if (!FIGHTING(victim) && GET_POS(victim) > POS_SLEEPING) {
    set_fighting(victim, ch);
    if (MOB_FLAGGED(victim, MOB_MEMORY) && !IS_NPC(ch))
      remember(victim, ch);
  }
}

/* ch can do nothing for a number of rounds. */
void stun_char(struct char_data *ch, int rounds)
{
  if (DEAD(ch) || rounds < 1)
    return;

  ch->char_specials.stunned = MAX(ch->char_specials.stunned, rounds);
  if (!IS_NPC(ch))
    WAIT_STATE(ch, MAX(GET_WAIT_STATE(ch), rounds * PULSE_VIOLENCE));
}

void update_pos(struct char_data *victim)
{
  if (GET_HIT(victim) > 0) {
    if (GET_POS(victim) <= POS_STUNNED)
      GET_POS(victim) = POS_STANDING;
    clear_pet_combat_if_idle(victim);
  } else {
    /* Below 0 is dying until something stops the bleeding. stabilize() does,
     * and a new wound starts it again. */
    if (GET_HIT(victim) <= DEATH_HP)
      GET_POS(victim) = POS_DEAD;
    else if (GET_HIT(victim) == 0)
      GET_POS(victim) = POS_STUNNED;
    else if (GET_POS(victim) != POS_INCAP)
      GET_POS(victim) = POS_MORTALLYW;
    if (!IS_NPC(victim))
      PSI_FOCUS(victim) = FALSE;
    if (is_player_pet(victim))
      victim->mob_specials.fought_as_player_pet = TRUE;
  }
  /* Healing during a lethal hit's messages lets a later hit cause a new death. */
  if (GET_POS(victim) > POS_DEAD)
    victim->char_specials.lethal_hit_pending = FALSE;
}

/* Stop someone dying from bleeding any further. */
void stabilize(struct char_data *ch)
{
  if (GET_POS(ch) != POS_MORTALLYW)
    return;

  GET_POS(ch) = POS_INCAP;
  send_to_char(ch, "Your bleeding stops. You are unconscious, but no longer dying.\r\n");
  act("$n stops bleeding, and lies still.", TRUE, ch, 0, 0, TO_ROOM);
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
  /* NPCs are never restricted, and nor are wounds or poison that a player
   * takes damage from by themselves. */
  if (IS_NPC(ch) || IS_NPC(victim) || ch == victim)
    return true;

  if (CONFIG_PK_SETTING == CONFIG_PK_OFF)
    return false;

  if (CONFIG_PK_SETTING == CONFIG_PK_LIMITED)
    check_killer(ch, victim);

  return true;
}


/* The combat list runs from the highest initiative to the lowest, which is the
 * order perform_violence() lets people act in. */
static void join_combat_list(struct char_data *ch)
{
  struct char_data **link;

  if (!ch->char_specials.initiative_rolled) {
    ch->char_specials.initiative = roll_initiative(ch);
    ch->char_specials.initiative_rolled = TRUE;
  }

  for (link = &combat_list; *link; link = &(*link)->next_fighting)
    if ((*link)->char_specials.initiative < ch->char_specials.initiative)
      break;

  ch->next_fighting = *link;
  *link = ch;
}

/* TRUE if ch acts before vict in the fight that is about to start. Someone who
 * cannot act, or is busy with another fight, is never first. */
bool wins_initiative(struct char_data *ch, struct char_data *vict)
{
  int mine, theirs;

  if (!AWAKE(vict) || FIGHTING(vict))
    return TRUE;

  mine = ch->char_specials.initiative = roll_initiative(ch);
  theirs = vict->char_specials.initiative = roll_initiative(vict);
  ch->char_specials.initiative_rolled = vict->char_specials.initiative_rolled = TRUE;

  if (mine == theirs)
    return ability_mod(GET_DEX(ch)) >= ability_mod(GET_DEX(vict));

  return mine > theirs;
}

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

  join_combat_list(ch);

  if (AFF_FLAGGED(ch, AFF_SLEEP))
    affect_from_char(ch, SPELL_SLEEP);

  /* Someone attacked in a trance is on their feet now, but stays open until
   * the first blow lands. Anyone who got up earlier left the trance then. */
  if (!IS_MEDITATING(ch))
    ch->char_specials.meditating = FALSE;

  FIGHTING(ch) = vict;
  GET_POS(ch) = POS_FIGHTING;
  if (is_player_pet(ch))
    ch->mob_specials.fought_as_player_pet = TRUE;
  if (is_player_pet(vict))
    vict->mob_specials.fought_as_player_pet = TRUE;
}

/* Is ch fighting, or is anyone here fighting ch? */
bool in_a_fight(struct char_data *ch)
{
  struct char_data *tch;

  if (FIGHTING(ch))
    return TRUE;
  if (IN_ROOM(ch) == NOWHERE)
    return FALSE;
  for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
    if (FIGHTING(tch) == ch && !DEAD(tch))
      return TRUE;

  return FALSE;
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
  ch->char_specials.initiative_rolled = FALSE;
  ch->char_specials.action_used = FALSE;
  ch->char_specials.reactions_used = 0;
  ch->char_specials.quickened = FALSE;
  ch->char_specials.cleaved = FALSE;
  ch->char_specials.stunned = 0;
  if (GET_POS(ch) > POS_STUNNED)
    GET_POS(ch) = POS_STANDING;
  update_pos(ch);
  clear_pet_combat_if_idle(opponent);
  if (!in_a_fight(ch))
    ch->char_specials.witchfire_thrown = FALSE;
  if (opponent && !in_a_fight(opponent))
    opponent->char_specials.witchfire_thrown = FALSE;
}

/* Everyone attacking ch stops. */
static void stop_attackers(struct char_data *ch)
{
  struct char_data *k, *next;

  for (k = combat_list; k; k = next) {
    next = k->next_fighting;
    if (FIGHTING(k) == ch)
      stop_fighting(k);
  }
}

/* A player is down. Monsters turn to whoever is still fighting them rather
 * than finish someone who is no threat, which gives friends the rounds the
 * SRD's dying rules are there for. */
static void leave_the_fallen(struct char_data *victim)
{
  struct char_data *k, *next, *foe;

  for (k = combat_list; k; k = next) {
    next = k->next_fighting;
    if (FIGHTING(k) != victim || !IS_NPC(k))
      continue;
    for (foe = world[IN_ROOM(k)].people; foe; foe = foe->next_in_room)
      if (FIGHTING(foe) == k)
        break;
    /* Turning around keeps k's place in the round. */
    if (foe)
      FIGHTING(k) = foe;
    else
      stop_fighting(k);
  }
}

/* What a corpse can be harvested for. People give nothing. */
static void set_harvest(struct obj_data *corpse, struct char_data *ch)
{
  int amount = MAX(1, MIN(3, GET_SIZE(ch) - SIZE_MEDIUM + 1));

  if (!MOB_FLAGGED(ch, MOB_GIVES_HIDE) && !MOB_FLAGGED(ch, MOB_GIVES_BONE))
    return;

  corpse->harvest.tier = level_tier(GET_LEVEL(ch));
  corpse->harvest.hide = MOB_FLAGGED(ch, MOB_GIVES_HIDE) ? amount : 0;
  corpse->harvest.bone = MOB_FLAGGED(ch, MOB_GIVES_BONE) ? amount : 0;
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
  set_harvest(corpse, ch);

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
  /* A paladin does not fall for hunting wolves: only for killing the good. */
  if (IS_PALADIN(ch) && !IS_GOOD(victim) && -GET_ALIGNMENT(victim) < GET_ALIGNMENT(ch))
    return;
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

/* Death costs a player nothing but the walk back: no corpse, and no experience
 * or equipment lost. */
static void respawn(struct char_data *ch)
{
  room_rnum temple = GET_LEVEL(ch) >= LVL_IMMORT ? r_immort_start_room : r_mortal_start_room;

  stop_attackers(ch);
  char_from_furniture(ch);
  char_from_room(ch);
  char_to_room(ch, temple);

  GET_HIT(ch) = MAX(1, GET_MAX_HIT(ch) / 2);
  GET_POS(ch) = POS_STANDING;
  update_pos(ch);
  GET_WAIT_STATE(ch) = 0;

  send_to_char(ch, "\r\nThe world goes dark. Then you smell incense, and open your eyes.\r\n\r\n");
  act("$n appears, looking pale and shaken.", TRUE, ch, 0, 0, TO_ROOM);
  if (ch->desc)
    look_at_room(ch, 0);

  save_char(ch);
  Crash_crashsave(ch);
}

static void finish_kill(struct char_data *ch, struct char_data *killer,
                        struct kill_witnesses *witnesses)
{
  /* Removing affects below can strip a pet's charm before quest checks. */
  const bool victim_was_player_pet = is_player_pet_kill(ch);

  ch->char_specials.death_in_progress = TRUE;
  if (!IS_NPC(ch)) {
    REMOVE_BIT_AR(PLR_FLAGS(ch), PLR_KILLER);
    REMOVE_BIT_AR(PLR_FLAGS(ch), PLR_THIEF);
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

  if (IS_NPC(ch)) {
    update_pos(ch);
    make_corpse(ch);
    if (victim_was_player_pet)
      ch->mob_specials.died_as_player_pet = TRUE;
    extract_char(ch);
  } else if (!DEAD(ch))
    respawn(ch);
  ch->char_specials.death_in_progress = FALSE;

  /* A death script may move the victim or anyone on the killer's side. */
  credit_kill_witnesses(witnesses, ch);
  end_pet_combat_action();
}

void die(struct char_data *ch, struct char_data *killer)
{
  if (!death_already_started(ch))
    finish_kill(ch, killer, witnesses_to_death(ch, killer));
}

/* What a kill is worth, before it is shared. A player is worth what a monster
 * of the same level is. */
static int kill_exp(struct char_data *victim)
{
  return IS_NPC(victim) ? GET_EXP(victim) : mob_level(GET_LEVEL(victim))->exp;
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
  tot_gain = kill_exp(victim) + tot_members - 1;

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

  exp = MAX(1, MIN(CONFIG_MAX_EXP_GAIN, kill_exp(victim)));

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

/* Does viewer see the dice of the attack ch is making on victim? */
static bool sees_roll(struct char_data *viewer, struct char_data *ch, struct char_data *victim)
{
  return shown_attack && shown_attack->ch == ch && shown_attack->victim == victim &&
         !IS_NPC(viewer) && !PRF_FLAGGED(viewer, PRF_NOROLLS);
}

/* You slash at the orc: d20 (17) + 5 = 22 vs AC 14, hit! 1d8+3 = 9 damage. */
static void show_roll(struct char_data *viewer, struct char_data *ch,
                      struct char_data *victim, int dam, int attacktype)
{
  const struct attack_roll *roll = shown_attack->roll;
  const char *verb = "swing", *verbs = "swings";
  char buf[MAX_STRING_LENGTH];
  size_t len;

  if (attacktype == SKILL_BACKSTAB) {
    verb = "stab";
    verbs = "stabs";
  } else if (attacktype > TYPE_HIT) {
    verb = attack_hit_text[attacktype - TYPE_HIT].singular;
    verbs = attack_hit_text[attacktype - TYPE_HIT].plural;
  }

  if (viewer == ch)
    len = snprintf(buf, sizeof(buf), "You %s at $N: ", verb);
  else
    len = snprintf(buf, sizeof(buf), "$n %s at you: ", verbs);

  if (!roll->die)
    len += snprintf(buf + len, sizeof(buf) - len, "helpless, critical hit!");
  else {
    len += snprintf(buf + len, sizeof(buf) - len, "d20 (%d) %c %d = %d vs AC %d, ",
        roll->die, roll->bonus < 0 ? '-' : '+', abs(roll->bonus),
        roll->die + roll->bonus, roll->ac);
    if (!roll->hit)
      len += snprintf(buf + len, sizeof(buf) - len, "miss.");
    else if (shown_attack->defense == SKILL_EVADE)
      len += snprintf(buf + len, sizeof(buf) - len, "evaded!");
    else if (!roll->confirm && roll->critical)
      len += snprintf(buf + len, sizeof(buf) - len, "critical hit!");
    else if (!roll->confirm)
      len += snprintf(buf + len, sizeof(buf) - len, "hit!");
    else
      len += snprintf(buf + len, sizeof(buf) - len, "threat (%d) %c %d = %d, %s!",
          roll->confirm, roll->bonus < 0 ? '-' : '+', abs(roll->bonus),
          roll->confirm + roll->bonus, roll->critical ? "critical hit" : "hit");
  }

  if (roll->hit && shown_attack->defense != SKILL_EVADE) {
    len += snprintf(buf + len, sizeof(buf) - len, " %s = %d", shown_attack->damage_dice,
        shown_attack->rolled);
    if (shown_attack->defense == SKILL_PARRY)
      len += snprintf(buf + len, sizeof(buf) - len, ", parried");
    if (dam != shown_attack->rolled)
      len += snprintf(buf + len, sizeof(buf) - len, ", %s to %d",
          dam < shown_attack->rolled ? "reduced" : "raised", dam);
    snprintf(buf + len, sizeof(buf) - len, " damage.");
  }

  if (viewer == ch)
    act(buf, FALSE, ch, NULL, victim, TO_CHAR);
  else
    act(buf, FALSE, ch, NULL, victim, TO_VICT | TO_SLEEP);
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

  /* damage message to damager, unless the dice have said it already */
  if (!sees_roll(ch, ch, victim)) {
    if (GET_LEVEL(ch) >= LVL_IMMORT)
      send_to_char(ch, "(%d) ", dam);
    buf = replace_string(dam_weapons[msgnum].to_char,
        attack_hit_text[w_type].singular, attack_hit_text[w_type].plural);
    act(buf, FALSE, ch, NULL, victim, TO_CHAR);
    send_to_char(ch, CCNRM(ch, C_CMP));
  }

  /* damage message to damagee */
  if (sees_roll(victim, ch, victim))
    return;
  if (GET_LEVEL(victim) >= LVL_IMMORT)
    send_to_char(victim, "\tR(%d)", dam);
  buf = replace_string(dam_weapons[msgnum].to_victim,
	  attack_hit_text[w_type].singular, attack_hit_text[w_type].plural);
  act(buf, FALSE, ch, NULL, victim, TO_VICT | TO_SLEEP);
  send_to_char(victim, CCNRM(victim, C_CMP));
}

/*  message for doing damage with a spell or skill. Also used for weapon
 *  damage on miss and death blows. */
int skill_message(int dam, struct char_data *ch, struct char_data *vict,
		      int attacktype)
{
  int i, j, nr;
  struct message_type *msg;

  struct obj_data *weap = GET_EQ(ch, WEAR_WIELD);

  /* @todo restructure the messages library to a pointer based system as
   * opposed to the current cyclic location system. */
  for (i = 0; i < MAX_MESSAGES; i++) {
    if (fight_messages[i].a_type == attacktype) {
      nr = dice(1, fight_messages[i].number_of_attacks);
      for (j = 1, msg = fight_messages[i].msg; (j < nr) && msg; j++)
        msg = msg->next;

      if (!IS_NPC(vict) && (GET_LEVEL(vict) >= LVL_IMPL)) {
        act(msg->god_msg.attacker_msg, FALSE, ch, weap, vict, TO_CHAR);
        act(msg->god_msg.victim_msg, FALSE, ch, weap, vict, TO_VICT);
        act(msg->god_msg.room_msg, FALSE, ch, weap, vict, TO_NOTVICT);
      } else if (dam != 0) {
        /*
         * Don't send redundant color codes for TYPE_SUFFERING & other types
         * of damage without attacker_msg.
         */
        if (GET_POS(vict) == POS_DEAD) {
          if (msg->die_msg.attacker_msg) {
            send_to_char(ch, CCYEL(ch, C_CMP));
            act(msg->die_msg.attacker_msg, FALSE, ch, weap, vict, TO_CHAR);
            send_to_char(ch, CCNRM(ch, C_CMP));
          }

          send_to_char(vict, CCRED(vict, C_CMP));
          act(msg->die_msg.victim_msg, FALSE, ch, weap, vict, TO_VICT | TO_SLEEP);
          send_to_char(vict, CCNRM(vict, C_CMP));

          act(msg->die_msg.room_msg, FALSE, ch, weap, vict, TO_NOTVICT);
        } else {
          if (msg->hit_msg.attacker_msg) {
            send_to_char(ch, CCYEL(ch, C_CMP));
            act(msg->hit_msg.attacker_msg, FALSE, ch, weap, vict, TO_CHAR);
            send_to_char(ch, CCNRM(ch, C_CMP));
          }

          send_to_char(vict, CCRED(vict, C_CMP));
          act(msg->hit_msg.victim_msg, FALSE, ch, weap, vict, TO_VICT | TO_SLEEP);
          send_to_char(vict, CCNRM(vict, C_CMP));

          act(msg->hit_msg.room_msg, FALSE, ch, weap, vict, TO_NOTVICT);
        }
      } else if (ch != vict) {	/* Dam == 0 */
        if (msg->miss_msg.attacker_msg && !sees_roll(ch, ch, vict)) {
          send_to_char(ch, CCYEL(ch, C_CMP));
          act(msg->miss_msg.attacker_msg, FALSE, ch, weap, vict, TO_CHAR);
          send_to_char(ch, CCNRM(ch, C_CMP));
        }

        if (!sees_roll(vict, ch, vict)) {
          send_to_char(vict, CCRED(vict, C_CMP));
          act(msg->miss_msg.victim_msg, FALSE, ch, weap, vict, TO_VICT | TO_SLEEP);
          send_to_char(vict, CCNRM(vict, C_CMP));
        }

        act(msg->miss_msg.room_msg, FALSE, ch, weap, vict, TO_NOTVICT);
      }
      return (1);
    }
  }
  return (0);
}

static int apply_damage(struct char_data *ch, struct char_data *victim, int dam, int attacktype)
{
  long local_gold = 0, happy_gold = 0;
  char local_buf[256];
  struct char_data *tmp_char;
  struct obj_data *corpse_obj;
  struct kill_witnesses *witnesses = NULL;
  bool attacker_was_pet, victim_was_pet, lethal_hit;
  int old_pos;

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

  /* Some races shrug off fire and the like, and others dread it. */
  dam = race_energy_damage(victim, dam, attacktype);
  if (dam > 0 && race_regeneration(victim) && stops_regeneration(attacktype)) {
    if (!victim->char_specials.burned)
      send_to_char(victim, "It sears you, and your wounds stop closing!\r\n");
    victim->char_specials.burned = BURNED_ROUNDS;
  }

  /* A trance leaves a monk open. */
  if (dam > 0 && ch != victim && victim->char_specials.meditating &&
      (IS_MEDITATING(victim) || FIGHTING(victim))) {
    dam *= 2;
    victim->char_specials.meditating = FALSE;
    send_to_char(victim, "The blow finds you defenseless, and your trance is broken!\r\n");
    act("$n's trance is broken!", TRUE, victim, 0, 0, TO_ROOM);
  }

  /* Cut damage in half if victim has sanct, to a minimum 1 */
  if (AFF_FLAGGED(victim, AFF_SANCTUARY) && dam >= 2)
    dam /= 2;

  /* Rolling with the blow that would put a rogue down. */
  if (IS_WEAPON(attacktype) && attacktype != TYPE_SUFFERING && dam >= GET_HIT(victim) &&
      GET_POS(victim) >= POS_FIGHTING && has_feat(victim, FEAT_DEFENSIVE_ROLL) &&
      saving_throw(victim, SAVE_REF, dam)) {
    send_to_char(victim, "You roll with the blow!\r\n");
    dam /= 2;
  }

  /* A fresh wound starts someone who had stabilized bleeding again. */
  dam = MAX(dam, 0);
  old_pos = GET_POS(victim);
  if (dam > 0 && GET_POS(victim) == POS_INCAP)
    GET_POS(victim) = POS_MORTALLYW;
  GET_HIT(victim) = MAX(GET_HIT(victim) - dam, -10000);
  update_pos(victim);

  /* The hit has landed. XP and combat messages may run scripts that move
   * the victim, the killer or their group before death processing finishes. */
  lethal_hit = GET_POS(victim) == POS_DEAD;
  if (lethal_hit) {
    victim->char_specials.lethal_hit_pending = TRUE;
    witnesses = witnesses_to_death(victim, ch);
  }

  /* The dice come first, so that they lead into a killing blow. */
  if (sees_roll(ch, ch, victim))
    show_roll(ch, ch, victim, dam, attacktype);
  if (sees_roll(victim, ch, victim))
    show_roll(victim, ch, victim, dam, attacktype);

  /* skill_message sends a message from the messages file in lib/misc.
   * dam_message just sends a generic "You hit $n extremely hard.".
   * skill_message is preferable to dam_message because it is more
   * descriptive.
   *
   * If we are _not_ attacking with a weapon (i.e. a spell), always use
   * skill_message. If we are attacking with a weapon: If this is a miss or a
   * death blow, send a skill_message if one exists; if not, default to a
   * dam_message. Otherwise, always send a dam_message. */
  if (!IS_WEAPON(attacktype))
    skill_message(dam, ch, victim, attacktype);
  else {
    if (GET_POS(victim) == POS_DEAD || dam == 0) {
      if (!skill_message(dam, ch, victim, attacktype))
	dam_message(dam, ch, victim, attacktype);
    } else {
      dam_message(dam, ch, victim, attacktype);
    }
  }

  /* Use send_to_char -- act() doesn't send message if you are DEAD. */
  switch (GET_POS(victim)) {
  case POS_MORTALLYW:
    if (old_pos == POS_MORTALLYW) {
      send_to_char(victim, "You are bleeding to death! You have %d hit points, and die at %d.\r\n",
          GET_HIT(victim), DEATH_HP);
      break;
    }
    act("$n falls to the ground, dying.", TRUE, victim, 0, 0, TO_ROOM);
    send_to_char(victim, "You fall to the ground, dying. You will bleed to death unless someone helps.\r\n");
    break;
  case POS_INCAP:
    break;
  case POS_STUNNED:
    act("$n collapses, barely conscious.", TRUE, victim, 0, 0, TO_ROOM);
    send_to_char(victim, "You collapse, barely conscious. You can do nothing until you recover.\r\n");
    break;
  case POS_DEAD:
    act("$n is dead!  R.I.P.", FALSE, victim, 0, 0, TO_ROOM);
    send_to_char(victim, "You are dead!  Sorry...\r\n");
    break;

  default:			/* >= POSITION SLEEPING */
    if (dam > (GET_MAX_HIT(victim) / 4))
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
  if (GET_POS(victim) <= POS_STUNNED && GET_POS(victim) > POS_DEAD && !IS_NPC(victim))
    leave_the_fallen(victim);

  /* Uh oh.  Victim died. */
  if (GET_POS(victim) == POS_DEAD) {
    if (!lethal_hit)
      witnesses = witnesses_to_death(victim, ch);
    victim->char_specials.death_in_progress = TRUE;
    if (ch != victim && (IS_NPC(victim) || victim->desc)) {
      if (GROUP(ch))
	group_gain(ch, victim);
      else
        solo_gain(ch, victim);
    }

    if (!IS_NPC(victim)) {
      /* ch is whatever did the killing, and a mob has no invis level to
       * read: asking for one logs a SYSERR on every such death. */
      mudlog(BRF, MAX(LVL_IMMORT, MAX(IS_NPC(ch) ? 0 : GET_INVIS_LEV(ch), GET_INVIS_LEV(victim))), 
        TRUE, "%s killed by %s at %s", GET_NAME(victim),
        ch == victim ? "wounds or poison" : GET_NAME(ch), world[IN_ROOM(victim)].name);
      if (MOB_FLAGGED(ch, MOB_MEMORY))
	forget(ch, victim);
    }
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

    finish_kill(victim, ch, witnesses);
    /* A player leaves no corpse to loot. */
    if (!IS_NPC(victim))
      return (-1);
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
  int result;

  begin_pet_combat_action();
  result = apply_damage(ch, victim, dam, attacktype);
  end_pet_combat_action();
  return result;
}

/* Roll weapon or natural damage once. A monster's own dice already stand for
 * whatever it was built to fight with, so a weapon it picks up only counts if
 * it is the better of the two. */
static int roll_damage(struct char_data *ch, struct obj_data *weapon, int bonus,
                       int times, char *dice_text, size_t size)
{
  int num = 1, sides = 3, total = 0, i;

  if (weapon) {
    num = GET_OBJ_VAL(weapon, 1);
    sides = GET_OBJ_VAL(weapon, 2);
  }
  if (!weapon && !IS_NPC(ch))
    unarmed_dice(ch, &num, &sides);
  if (IS_NPC(ch) && (!weapon ||
      ch->mob_specials.damnodice * (ch->mob_specials.damsizedice + 1) >= num * (sides + 1))) {
    num = ch->mob_specials.damnodice;
    sides = ch->mob_specials.damsizedice;
  }

  /* A critical hit rolls everything again, bonuses and all. */
  for (i = 0; i < times; i++)
    total += dice(num, sides) + bonus;

  if (times > 1)
    snprintf(dice_text, size, "%d x (%dd%d%+d)", times, num, sides, bonus);
  else
    snprintf(dice_text, size, "%dd%d%+d", num, sides, bonus);

  return MAX(1, total);
}

/* Can ch put a blade where it hurts? The victim must be looking the other way
 * or unable to defend themselves. */
static bool can_sneak_attack(struct char_data *ch, struct char_data *victim)
{
  if (!has_feat(ch, FEAT_SNEAK_ATTACK) || has_feat(victim, FEAT_IMPROVED_UNCANNY_DODGE))
    return FALSE;
  if (!CAN_SEE(ch, victim))
    return FALSE;

  /* Someone knocked off their feet is as open as someone taken by surprise. */
  return FIGHTING(victim) != ch || GET_POS(victim) < POS_FIGHTING ||
         victim->char_specials.stunned > 0;
}

/* Extra dice on a hit. They are not multiplied by a critical. */
static int extra_dice(int num, const char *what, char *text, size_t size)
{
  size_t len = strlen(text);

  snprintf(text + len, size - len, ", %s %dd6", what, num);
  return dice(num, 6);
}

/* A blow is about to land on victim. Can they get out of its way, or turn part
 * of it aside with a weapon? Returns the skill that did it, or 0. */
static int defend(struct char_data *ch, struct char_data *victim)
{
  if (IS_NPC(victim) || GET_POS(victim) < POS_FIGHTING || is_flat_footed(victim) ||
      (!CAN_SEE(victim, ch) && !has_feat(victim, FEAT_BLIND_FIGHT)))
    return 0;

  if (rand_number(1, 100) <= defense_chance(victim, SKILL_EVADE))
    return SKILL_EVADE;
  if (GET_EQ(victim, WEAR_WIELD) && GET_OBJ_TYPE(GET_EQ(victim, WEAR_WIELD)) == ITEM_WEAPON &&
      rand_number(1, 100) <= defense_chance(victim, SKILL_PARRY))
    return SKILL_PARRY;

  return 0;
}

/* Tell those who do not see the dice, which say it too. */
static void show_defense(struct char_data *ch, struct char_data *victim, int defense)
{
  bool evaded = (defense == SKILL_EVADE);

  if (!sees_roll(ch, ch, victim))
    act(evaded ? "$N slips out of the way of your blow." : "$N parries, and takes the edge off your blow.",
        FALSE, ch, 0, victim, TO_CHAR);
  if (!sees_roll(victim, ch, victim))
    act(evaded ? "You slip out of the way of $n's blow." : "You parry, and take the edge off $n's blow.",
        FALSE, ch, 0, victim, TO_VICT);
  act(evaded ? "$N slips out of the way of $n's blow." : "$N parries $n's blow.",
      FALSE, ch, 0, victim, TO_NOTVICT);
}

static void cripple(struct char_data *victim)
{
  struct affected_type af;

  new_affect(&af);
  af.spell = SKILL_BACKSTAB;
  af.location = APPLY_STR;
  af.modifier = -2;
  af.duration = 4;
  affect_join(victim, &af, FALSE, FALSE, TRUE, FALSE);
  send_to_char(victim, "You feel your strength bleed away.\r\n");
}

static void make_attack(struct char_data *ch, struct char_data *victim, int type, int penalty,
                        bool off_hand);

/* The enemy ch was fighting has just dropped. Is there another in reach? */
static void cleave(struct char_data *ch, int penalty)
{
  struct char_data *foe;

  if (!has_feat(ch, FEAT_CLEAVE) || DEAD(ch) || GET_POS(ch) < POS_FIGHTING ||
      (ch->char_specials.cleaved && !has_feat(ch, FEAT_GREAT_CLEAVE)))
    return;

  for (foe = world[IN_ROOM(ch)].people; foe; foe = foe->next_in_room)
    if (FIGHTING(foe) == ch && !DEAD(foe) && GET_POS(foe) > POS_DEAD && CAN_SEE(ch, foe))
      break;
  if (!foe)
    return;

  ch->char_specials.cleaved = TRUE;
  act("You cleave through into $N!", FALSE, ch, 0, foe, TO_CHAR);
  act("$n cleaves through into $N!", TRUE, ch, 0, foe, TO_NOTVICT);
  make_attack(ch, foe, TYPE_UNDEFINED, penalty, FALSE);
}

/* Someone has just hit victim. Rogues in the same group may have been waiting
 * for that. */
static void take_advantage(struct char_data *ch, struct char_data *victim)
{
  struct char_data *rogue, *next;

  if (!GROUP(ch))
    return;

  for (rogue = world[IN_ROOM(victim)].people; rogue; rogue = next) {
    next = rogue->next_in_room;
    if (rogue == ch || FIGHTING(rogue) != victim || GROUP(rogue) != GROUP(ch) ||
        GET_POS(rogue) != POS_FIGHTING || !has_feat(rogue, FEAT_OPPORTUNIST) ||
        rogue->char_specials.reactions_used >= attacks_of_opportunity(rogue))
      continue;
    rogue->char_specials.reactions_used++;
    act("You take advantage of the opening!", FALSE, rogue, 0, victim, TO_CHAR);
    make_attack(rogue, victim, TYPE_UNDEFINED, 0, FALSE);
    if (DEAD(victim) || IN_ROOM(rogue) != IN_ROOM(victim))
      return;
  }
}

/* One attack, start to finish. A penalty is for the later attacks in a round,
 * or for fighting with two weapons. */
static void make_attack(struct char_data *ch, struct char_data *victim, int type, int penalty,
                        bool off_hand)
{
  struct obj_data *weapon = GET_EQ(ch, off_hand ? WEAR_HOLD : WEAR_WIELD);
  struct attack_roll roll;
  struct shown_attack shown, *outer = shown_attack;
  int w_type = TYPE_HIT, crit, bonus, ac, dam = 0, result, strike, dam_bonus, blood = 0;
  bool sneak = FALSE;

  if (weapon && GET_OBJ_TYPE(weapon) != ITEM_WEAPON)
    weapon = NULL;

  if (weapon) {
    w_type = GET_OBJ_VAL(weapon, 3) + TYPE_HIT;
  } else if (IS_NPC(ch) && ch->mob_specials.attack_type != 0)
    w_type = ch->mob_specials.attack_type + TYPE_HIT;

  crit = weapon_crit_type(ch, weapon);
  bonus = attack_bonus(ch) - penalty;
  if (AFF_FLAGGED(ch, AFF_BLIND) && has_feat(ch, FEAT_BLIND_FIGHT))
    bonus += 4;
  sneak = (type == SKILL_BACKSTAB || can_sneak_attack(ch, victim));
  strike = take_strike(ch, victim, off_hand);
  if (strike == STRIKE_SMITE) {
    act("You smite $N!", FALSE, ch, 0, victim, TO_CHAR);
    act("$n smites you with a blaze of light!", FALSE, ch, 0, victim, TO_VICT);
    act("$n smites $N with a blaze of light!", FALSE, ch, 0, victim, TO_NOTVICT);
    bonus += MAX(0, ability_mod(GET_CHA(ch)));
  }

  if (!AWAKE(victim)) {
    /* The SRD's coup de grace: it cannot miss, and it is always a critical. */
    memset(&roll, 0, sizeof(roll));
    roll.hit = roll.critical = TRUE;
  } else {
    /* On the ground is easier to hit. */
    if (GET_POS(victim) < POS_FIGHTING)
      bonus += 4;
    ac = compute_armor_class(victim);
    if (spend_focus(ch, FOCUS_IMPACT)) {
      send_to_char(ch, "You spend your focus, and strike as if armor were air.\r\n");
      ac = compute_touch_ac(victim);
    }
    roll_attack(&roll, bonus, ac, crit);
    /* A knife in the back finds something vital. */
    if (type == SKILL_BACKSTAB && roll.hit)
      roll.critical = TRUE;
  }

  shown.ch = ch;
  shown.victim = victim;
  shown.roll = &roll;
  shown.rolled = 0;
  shown.defense = roll.hit ? defend(ch, victim) : 0;
  *shown.damage_dice = '\0';

  if (roll.hit && shown.defense != SKILL_EVADE) {
    dam_bonus = (off_hand ? off_hand_damage_bonus(ch) : damage_bonus(ch)) +
        favored_enemy_damage(ch, victim) +
        (strike == STRIKE_SMITE ? effective_level(GET_LEVEL(ch)) : 0);
    dam = roll_damage(ch, weapon, dam_bonus,
        roll.critical ? crit_multiplier(crit) : 1, shown.damage_dice, sizeof(shown.damage_dice));

    if (sneak && has_feat(ch, FEAT_SNEAK_ATTACK))
      dam += extra_dice(sneak_attack_dice(ch), "sneak attack", shown.damage_dice,
          sizeof(shown.damage_dice));
    else if (type == SKILL_CIRCLE && !has_feat(victim, FEAT_IMPROVED_UNCANNY_DODGE))
      dam += extra_dice((sneak_attack_dice(ch) + 1) / 2, "circle", shown.damage_dice,
          sizeof(shown.damage_dice));
    if (holy_strike_dice(ch, victim))
      dam += extra_dice(holy_strike_dice(ch, victim), "holy strike", shown.damage_dice,
          sizeof(shown.damage_dice));
    if (has_feat(ch, FEAT_PSIONIC_WEAPON) && spend_focus(ch, FOCUS_WEAPON))
      dam += extra_dice(has_feat(ch, FEAT_GREATER_PSIONIC_WEAPON) ? 4 : 2, "psionic weapon",
          shown.damage_dice, sizeof(shown.damage_dice));
    dam = MAX(1, dam - damage_reduction(victim));
    shown.rolled = dam;
    if (shown.defense == SKILL_PARRY)
      dam = MAX(1, dam / 2);
    if (has_vitals(victim))
      blood = race_blood_drain(ch);
  }

  shown_attack = &shown;
  if (shown.defense)
    show_defense(ch, victim, shown.defense);
  result = damage(ch, victim, dam, type == SKILL_BACKSTAB ? SKILL_BACKSTAB : w_type);
  shown_attack = outer;

  if (DEAD(ch))
    return;
  if (blood && result != 0 && GET_HIT(ch) < GET_MAX_HIT(ch)) {
    GET_HIT(ch) = MIN(GET_MAX_HIT(ch), GET_HIT(ch) + blood);
    send_to_char(ch, "Blood warms you, and mends you a little.\r\n");
  }
  if (result < 0) {
    cleave(ch, penalty);
    return;
  }
  if (result > 0 && !DEAD(victim) && IN_ROOM(ch) == IN_ROOM(victim)) {
    if (sneak && has_feat(ch, FEAT_CRIPPLING_STRIKE))
      cripple(victim);
    if (strike != STRIKE_NONE)
      land_strike(ch, victim, strike);
    if (DEAD(ch) || DEAD(victim) || IN_ROOM(ch) != IN_ROOM(victim))
      return;
    if (GET_POS(victim) > POS_DEAD)
      take_advantage(ch, victim);
  }
}

/* Can ch go on attacking victim? Any attack can kill either one, send a player
 * back to the temple, or run a script that moves them. */
static bool still_fighting(struct char_data *ch, struct char_data *victim)
{
  return FIGHTING(ch) == victim && IN_ROOM(ch) == IN_ROOM(victim) &&
         !DEAD(ch) && !DEAD(victim) && GET_POS(ch) >= POS_FIGHTING &&
         GET_POS(victim) > POS_DEAD;
}

/* A number of attacks by ch on victim. */
static void attack_sequence(struct char_data *ch, struct char_data *victim, int type,
                            const struct round_attack *attacks, int count)
{
  int i;

  /* Check that the attacker and victim exist */
  if (!ch || !victim) return;

  /* check if the character has a fight trigger */
  fight_mtrigger(ch);

  /* Do some sanity checking, in case someone flees, etc. */
  if (IN_ROOM(ch) != IN_ROOM(victim)) {
    if (FIGHTING(ch) && FIGHTING(ch) == victim)
      stop_fighting(ch);
    return;
  }

  for (i = 0; i < count; i++) {
    if (i > 0 && !still_fighting(ch, victim))
      break;
    make_attack(ch, victim, type, attacks[i].penalty, attacks[i].off_hand);
  }

  /* check if the victim has a hitprcnt trigger */
  hitprcnt_mtrigger(victim);
}

/* A single attack, outside the rounds: the blow that starts a fight, or one a
 * skill or a script gives. */
void hit(struct char_data *ch, struct char_data *victim, int type)
{
  static const struct round_attack one = { 0, FALSE };

  attack_sequence(ch, victim, type, &one, 1);
}

/* A rogue gets behind someone who is watching them. It is not the opening that
 * a distracted enemy gives, so each stab has only half the sneak attack dice. */
void circle_stab(struct char_data *ch, struct char_data *victim)
{
  static const struct round_attack stabs[] = { { 0, FALSE }, { 2, FALSE } };

  attack_sequence(ch, victim, SKILL_CIRCLE, stabs, has_feat(ch, FEAT_SECOND_CIRCLE) ? 2 : 1);
}

/* ch lets their guard down. Everyone fighting them in the room gets a free
 * attack, once a round. Returns the damage taken, or -1 if ch is no longer
 * there or no longer able to go on. */
int provoke_attacks(struct char_data *ch)
{
  struct char_data *foe, *next;
  room_rnum room = IN_ROOM(ch);
  int before = GET_HIT(ch);

  for (foe = world[room].people; foe; foe = next) {
    next = foe->next_in_room;
    if (FIGHTING(foe) != ch || GET_POS(foe) != POS_FIGHTING ||
        foe->char_specials.reactions_used >= attacks_of_opportunity(foe) ||
        foe->char_specials.stunned > 0 || !CAN_SEE(foe, ch) || (IS_NPC(foe) && GET_MOB_WAIT(foe) > 0))
      continue;

    foe->char_specials.reactions_used++;
    act("$N seizes the opening!", FALSE, ch, 0, foe, TO_CHAR);
    act("You seize the opening!", FALSE, foe, 0, ch, TO_CHAR);
    make_attack(foe, ch, TYPE_UNDEFINED, has_feat(ch, FEAT_MOBILITY) ? 4 : 0, FALSE);

    if (DEAD(ch) || IN_ROOM(ch) != room || GET_POS(ch) <= POS_STUNNED)
      return (-1);
    /* The attack can run a script that moves anyone, next included. */
    if (next && IN_ROOM(next) != room)
      break;
  }

  return MAX(0, before - GET_HIT(ch));
}

/* A spell or special attack takes the place of this round's attacks. */
void use_action(struct char_data *ch)
{
  if (FIGHTING(ch))
    ch->char_specials.action_used = TRUE;
}

static bool is_attacked(struct char_data *ch)
{
  struct char_data *foe;

  for (foe = combat_list; foe; foe = foe->next_fighting)
    if (FIGHTING(foe) == ch)
      return TRUE;

  return FALSE;
}

/* Everyone dying gets worse or better by one round. Someone still under attack
 * is left to the attacker, who would otherwise be robbed of the kill. */
static void bleed(void)
{
  struct char_data *ch, *next;

  for (ch = character_list; ch; ch = next) {
    next = ch->next;
    if (GET_POS(ch) != POS_MORTALLYW || DEAD(ch) || IN_ROOM(ch) == NOWHERE || is_attacked(ch))
      continue;
    if (roll_stabilize() || has_feat(ch, FEAT_DIEHARD) ||
        rand_number(1, 200) <= skill_chance(ch, SKILL_AUTOHYPNOSIS))
      stabilize(ch);
    else
      damage(ch, ch, 1, TYPE_SUFFERING);
  }
}

/* Half-trolls heal as they go, in a fight or out of one. It does nothing for
 * someone who is already down. */
static void regenerate(void)
{
  struct char_data *ch;

  for (ch = character_list; ch; ch = ch->next) {
    if (IS_NPC(ch) || DEAD(ch))
      continue;
    if (ch->char_specials.burned > 0)
      ch->char_specials.burned--;
    else if (GET_HIT(ch) > 0 && GET_HIT(ch) < GET_MAX_HIT(ch))
      GET_HIT(ch) = MIN(GET_MAX_HIT(ch), GET_HIT(ch) + race_regeneration(ch));
  }
}

/* control the fights going on.  Called every PULSE_VIOLENCE from comm.c. */
void perform_violence(void)
{
  struct char_data *ch, *tch;

  bleed();
  regenerate();

  for (ch = combat_list; ch; ch = next_combat_list) {
    next_combat_list = ch->next_fighting;
    ch->char_specials.reactions_used = 0;
    ch->char_specials.quickened = FALSE;
    ch->char_specials.cleaved = FALSE;

    if (FIGHTING(ch) == NULL || IN_ROOM(ch) != IN_ROOM(FIGHTING(ch))) {
      stop_fighting(ch);
      continue;
    }

    if (ch->char_specials.stunned > 0) {
      if (--ch->char_specials.stunned == 0) {
        send_to_char(ch, "You can act again.\r\n");
        act("$n recovers.", TRUE, ch, 0, 0, TO_ROOM);
      }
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

    if (ch->char_specials.action_used)
      ch->char_specials.action_used = FALSE;
    else {
      struct round_attack attacks[MAX_ROUND_ATTACKS];
      int count = round_attacks(ch, attacks);

      attack_sequence(ch, FIGHTING(ch), TYPE_UNDEFINED, attacks, count);
    }
    if (MOB_FLAGGED(ch, MOB_SPEC) && GET_MOB_SPEC(ch) && !MOB_FLAGGED(ch, MOB_NOTDEADYET)) {
      char actbuf[MAX_INPUT_LENGTH] = "";
      (GET_MOB_SPEC(ch)) (ch, ch, 0, actbuf);
    }
  }
}

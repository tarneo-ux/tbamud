/**
* @file caster.c
* The abilities of the two remort classes that live by their spells: the warlock, who
* bargains with the darklight, and the dawncaller, who brings the morning.
*
* hybrid.c has the list of their powers and the time between two uses of the
* strongest. spell_parser.c calls the functions here around a spell, magic.c where it
* does damage, and fight.c where a wound lands, a round ends or someone dies.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "db.h"
#include "handler.h"
#include "interpreter.h"
#include "spells.h"
#include "fight.h"
#include "act.h"
#include "constants.h"
#include "dg_scripts.h"
#include "quest.h"
#include "race.h"
#include "hybrid.h"
#include "darklight.h"
#include "caster.h"
#include "balance.h"

#define HIT_POINT_MANA          2   /* What a bargain pays for one hit point. */
#define DEEP_DARKFIRE_PERCENT   15
#define HUNGER_PERCENT          15
#define CHAINS_CHANCE           33
#define RUIN_CHANCE             20
#define DEBT_MANA               20
#define DEBT_ROUNDS             5
#define DEBT_WAIT               10
#define DEBT_SHARE              4   /* One part in this many. */

/* The states of char_specials.last_bargain. */
#define BARGAIN_STRUCK          1   /* The next spell that harms is the one. */
#define BARGAIN_CASTING         2

#define SPELLS_TO_DAYBREAK      5
#define DAYBREAK_PERCENT        10
#define NOON_MANA               30
#define NOON_ROUNDS             3
#define NOON_PENALTY            2
#define NOON_PERCENT            5
#define MORNING_MANA            50
#define MORNING_SECONDS         (2 * 60)

#define MAX_TARGETS             50

/* The members of ch's group who are in the same room, ch included. Returns how many. */
static int group_here(struct char_data *ch, struct char_data **found)
{
  struct char_data *tch;
  int count = 0;

  for (tch = world[IN_ROOM(ch)].people; tch && count < MAX_TARGETS; tch = tch->next_in_room)
    if (!DEAD(tch) && (tch == ch || (GROUP(ch) && GROUP(tch) == GROUP(ch))))
      found[count++] = tch;
  return count;
}

/* Everyone in the room who fights ch or ch's group. Returns how many. */
static int enemies_here(struct char_data *ch, struct char_data **found)
{
  struct char_data *tch;
  int count = 0;

  for (tch = world[IN_ROOM(ch)].people; tch && count < MAX_TARGETS; tch = tch->next_in_room)
    if (fights_group_of(tch, ch))
      found[count++] = tch;
  return count;
}

static bool in_battle(struct char_data *ch)
{
  struct char_data *enemies[MAX_TARGETS];

  return VALID_ROOM_RNUM(IN_ROOM(ch)) && (FIGHTING(ch) || enemies_here(ch, enemies));
}

/* ------------------------------------------------------------------------
 * Casting
 * ------------------------------------------------------------------------ */

/* The mana for a spell of these two that grows with the level, or 0 for any other. */
int caster_spell_mana(int spellnum, int level)
{
  switch (spellnum) {
  case SPELL_DARKFIRE:
    return 4 + level / 3;
  case SPELL_SUNLANCE:
    return 5 + level / 2;
  case SPELL_FIRST_LIGHT:
    return 8 + level * 3 / 5;
  }
  return 0;
}

/* Whether a spell that ch casts now brings the dawn closer. Only those of a battle do,
 * or a few cheap ones beforehand would pay for a dear one. */
static bool counts_for_daybreak(struct char_data *ch, int spellnum)
{
  return has_power(ch, POWER_DAYBREAK) && (spell_info[spellnum].violent || in_battle(ch));
}

/* Whether a spell does damage, so that a last bargain can double it. */
static bool does_damage(int spellnum)
{
  return spell_info[spellnum].violent && (HAS_SPELL_ROUTINE(spellnum, MAG_DAMAGE) ||
    HAS_SPELL_ROUTINE(spellnum, MAG_MULTI) || HAS_SPELL_ROUTINE(spellnum, MAG_AREAS));
}

/* Whether the next spell costs nothing: the last before daybreak, and the one of a
 * last bargain. */
bool caster_spell_is_free(struct char_data *ch, int spellnum)
{
  if (ch->char_specials.last_bargain && does_damage(spellnum))
    return TRUE;
  return ch->char_specials.dawn == SPELLS_TO_DAYBREAK - 1 && counts_for_daybreak(ch, spellnum);
}

/* The hit points that a bargain takes for the mana that ch does not have. */
static int price_in_blood(struct char_data *ch, int mana)
{
  int missing = mana - MAX(0, GET_MANA(ch));

  return missing > 0 ? (missing + HIT_POINT_MANA - 1) / HIT_POINT_MANA : 0;
}

/* Whether ch can pay for a spell, in mana or, with a bargain, in blood. */
bool can_afford(struct char_data *ch, int mana)
{
  return GET_LEVEL(ch) >= LVL_IMMORT || GET_MANA(ch) >= mana ||
    (has_power(ch, POWER_BARGAIN) && GET_HIT(ch) > price_in_blood(ch, mana));
}

/* Pay for a spell that has been cast. The blood for it never kills. */
void pay_for_power(struct char_data *ch, int mana)
{
  int blood = has_power(ch, POWER_BARGAIN) && GET_LEVEL(ch) < LVL_IMMORT && !DEAD(ch) ?
    MIN(price_in_blood(ch, mana), GET_HIT(ch) - 1) : 0;

  GET_MANA(ch) = MAX(0, MIN(GET_MAX_MANA(ch), GET_MANA(ch) - mana));
  if (blood > 0) {
    GET_HIT(ch) -= blood;
    send_to_char(ch, "The darklight takes %d hit point%s for what you could not pay.\r\n", blood,
      blood == 1 ? "" : "s");
  }
}

/* Ch is about to cast a spell. Returns whether it will bring the dawn closer, which
 * is no longer certain once its target is dead. */
bool begin_caster_spell(struct char_data *ch, int spellnum)
{
  if (ch->char_specials.last_bargain && does_damage(spellnum))
    ch->char_specials.last_bargain = BARGAIN_CASTING;
  return counts_for_daybreak(ch, spellnum);
}

/* The sun comes up, for the group and against its enemies. */
static void daybreak(struct char_data *ch)
{
  struct char_data *found[MAX_TARGETS];
  room_rnum room = IN_ROOM(ch);
  int i, count, dam;

  send_to_char(ch, "\tYDay breaks.\tn\r\n");
  act("\tYDay breaks around $n.\tn", FALSE, ch, 0, 0, TO_ROOM);
  count = group_here(ch, found);
  for (i = 0; i < count; i++)
    restore_health(found[i], DAYBREAK_PERCENT, "The first sun of the day falls on you.");

  count = enemies_here(ch, found);
  begin_rescue_action();
  for (i = 0; i < count; i++) {
    /* A script or a death can change who is still here. */
    if (DEAD(ch) || IN_ROOM(ch) != room)
      break;
    if (DEAD(found[i]) || IN_ROOM(found[i]) != room)
      continue;
    dam = grow_mage_damage(GET_LEVEL(ch), dice(2 + GET_LEVEL(ch) / 5, 6));
    damage(ch, found[i], IS_UNDEAD(found[i]) ? dam * 3 / 2 : dam, SKILL_DAYBREAK);
  }
  end_rescue_action();
}

/* The spell is over and paid for, if it went off. Counts is what begin_caster_spell()
 * returned. */
void end_caster_spell(struct char_data *ch, bool cast, bool counts)
{
  if (ch->char_specials.last_bargain == BARGAIN_CASTING) {
    ch->char_specials.last_bargain = cast ? 0 : BARGAIN_STRUCK;
    if (cast && !DEAD(ch) && GET_HIT(ch) > GET_MAX_HIT(ch) / 2) {
      GET_HIT(ch) = MAX(1, GET_MAX_HIT(ch) / 2);
      send_to_char(ch, "The darklight takes its half of you.\r\n");
      act("$n staggers, as if something had taken a bite out of $m.", TRUE, ch, 0, 0, TO_ROOM);
    }
  }

  if (!cast || !counts || DEAD(ch) || !VALID_ROOM_RNUM(IN_ROOM(ch)))
    return;
  if (++ch->char_specials.dawn >= SPELLS_TO_DAYBREAK) {
    ch->char_specials.dawn = 0;
    daybreak(ch);
  } else if (ch->char_specials.dawn == SPELLS_TO_DAYBREAK - 1)
    send_to_char(ch, "The sky is turning gray.  Your next spell will bring the dawn.\r\n");
}

/* ------------------------------------------------------------------------
 * What the spells do
 * ------------------------------------------------------------------------ */

/* The damage of a spell of ch's, with what only these two classes add. This also sets
 * how far above the usual limit it can go, which spell_damage_limit() answers. */
int caster_spell_damage(struct char_data *ch, struct char_data *victim, int spellnum, int dam)
{
  int percent = 100;

  if (spellnum == SPELL_SUNLANCE && IS_UNDEAD(victim))
    percent = 150;
  /* A last bargain and a pact of ruin don't double twice. */
  if (ch->char_specials.last_bargain == BARGAIN_CASTING)
    percent = 200;
  else if (spellnum == SPELL_DARKFIRE && has_power(ch, POWER_PACT) && GET_PACT(ch) == PACT_RUIN &&
      rand_number(1, 100) <= RUIN_CHANCE) {
    percent = 200;
    send_to_char(ch, "Ruin answers you, and the fire burns black!\r\n");
  }
  ch->char_specials.spell_percent = percent;
  return dam * percent / 100;
}

/* The most damage that an attack of ch's can do, when limit is that of a spell. */
int spell_damage_limit(struct char_data *ch, int attacktype, int limit)
{
  if (attacktype > 0 && attacktype <= MAX_SPELLS && ch->char_specials.spell_percent)
    return limit * ch->char_specials.spell_percent / 100;
  return limit;
}

/* A spell of ch's has done its damage, and cost victim this many hit points. */
void caster_spell_effects(struct char_data *ch, struct char_data *victim, int spellnum, int taken)
{
  int percent = 0, healed;

  ch->char_specials.spell_percent = 0;
  if (spellnum != SPELL_DARKFIRE || IS_NPC(ch) || ch == victim || taken <= 0)
    return;

  if (!DEAD(ch) && GET_POS(ch) > POS_DEAD) {
    if (has_power(ch, POWER_DEEP_DARKFIRE))
      percent += DEEP_DARKFIRE_PERCENT;
    if (has_power(ch, POWER_PACT) && GET_PACT(ch) == PACT_HUNGER)
      percent += HUNGER_PERCENT;
    healed = MIN(taken * percent / 100, GET_MAX_HIT(ch) - GET_HIT(ch));
    if (healed > 0) {
      GET_HIT(ch) += healed;
      update_pos(ch);
      send_to_char(ch, "The fire brings you back %d hit point%s.\r\n", healed, healed == 1 ? "" : "s");
    }
  }

  if (has_power(ch, POWER_PACT) && GET_PACT(ch) == PACT_CHAINS && !DEAD(victim) &&
      GET_POS(victim) > POS_DEAD && IN_ROOM(victim) == IN_ROOM(ch) && !victim->char_specials.slowed &&
      !cant_be_slowed(victim) && rand_number(1, 100) <= CHAINS_CHANCE) {
    victim->char_specials.slowed = SLOWED_ROUNDS;
    act("Chains of dark fire drag at $N!", FALSE, ch, 0, victim, TO_CHAR);
    act("Chains of dark fire drag at you!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
    act("Chains of dark fire drag at $N!", FALSE, ch, 0, victim, TO_NOTVICT);
  }
}

/* Darkfire burns as fire or as death, whichever victim resists less. */
int darkfire_damage_type(struct char_data *victim)
{
  return damage_resistance(victim, DAMAGE_DEATH) < damage_resistance(victim, DAMAGE_FIRE) ?
    DAMAGE_DEATH : DAMAGE_FIRE;
}

static void heal(struct char_data *ch, struct char_data *victim, int healing)
{
  int old_position = GET_POS(victim);

  healing = race_healing(victim, add_healing_power(ch, healing));
  healing = MIN(healing, GET_MAX_HIT(victim) - GET_HIT(victim));
  if (healing <= 0)
    return;
  GET_HIT(victim) += healing;
  update_pos(victim);
  send_to_char(victim, "Early light falls on you, and %d hit point%s return%s.\r\n", healing,
    healing == 1 ? "" : "s", healing == 1 ? "s" : "");
  check_rescue_on_recovery(ch, victim, old_position);
}

/* Heal one friend, and everyone else in the group for a quarter as much. */
void first_light(struct char_data *ch, struct char_data *victim, int level)
{
  struct char_data *found[MAX_TARGETS];
  int i, count, healing = dice(2, 8) + 2 * level;

  if (!victim)
    return;
  act("$n lifts a hand, and there is light in it that was not there before.", TRUE, ch, 0, 0, TO_ROOM);
  count = group_here(ch, found);
  heal(ch, victim, healing);
  for (i = 0; i < count; i++)
    if (found[i] != victim)
      heal(ch, found[i], healing / 4);
}

/* ------------------------------------------------------------------------
 * The warlock
 * ------------------------------------------------------------------------ */

static const struct {
  const char *name, *text;
} pacts[NUM_PACTS] = {
  { "none", "" },
  { "hunger", "Darkfire gives you back 15% of its damage in hit points." },
  { "chains", "Darkfire has a 33% chance to slow its target for 2 rounds." },
  { "ruin", "Darkfire has a 20% chance to do double damage." }
};

/* pact, or pact <name>, or pact <name> forever */
ACMD(do_pact)
{
  char name[MAX_INPUT_LENGTH], word[MAX_INPUT_LENGTH];
  int i;

  if (!has_power(ch, POWER_PACT)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (GET_PACT(ch) > PACT_NONE && GET_PACT(ch) < NUM_PACTS) {
    send_to_char(ch, "You are sworn to %s, until you remort.\r\n%s\r\n", pacts[(int) GET_PACT(ch)].name,
      pacts[(int) GET_PACT(ch)].text);
    return;
  }

  two_arguments(argument, name, word);
  for (i = PACT_NONE + 1; i < NUM_PACTS; i++)
    if (*name && is_abbrev(name, pacts[i].name))
      break;
  if (i == NUM_PACTS) {
    send_to_char(ch, "The darklight offers you one of three pacts:\r\n\r\n");
    for (i = PACT_NONE + 1; i < NUM_PACTS; i++)
      send_to_char(ch, "  %-8s %s\r\n", pacts[i].name, pacts[i].text);
    send_to_char(ch, "\r\nType 'pact <name> forever' to swear it.  It lasts until you remort.\r\n");
    return;
  }
  if (str_cmp(word, "forever")) {
    send_to_char(ch, "%s\r\nThis can't be undone until you remort.  Type 'pact %s forever' to swear it.\r\n",
      pacts[i].text, pacts[i].name);
    return;
  }
  GET_PACT(ch) = i;
  send_to_char(ch, "You swear the pact of %s.  Something a long way off writes down your name.\r\n",
    pacts[i].name);
  act("$n whispers a few words, and the shadows lean in to listen.", TRUE, ch, 0, 0, TO_ROOM);
  save_char(ch);
}

/* Lay a debt on an enemy: for some rounds it runs up a part of the damage it takes, and
 * then has to take that much again. Takes no time. */
ACMD(do_debt)
{
  struct char_data *vict;

  if (!has_power(ch, POWER_DEBT)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (room_is_peaceful(ch))
    return;
  if (ch->char_specials.debt_wait) {
    send_to_char(ch, "You can lay a debt again in %d round%s.\r\n", ch->char_specials.debt_wait,
      ch->char_specials.debt_wait == 1 ? "" : "s");
    return;
  }
  if (!(vict = pick_victim(ch, argument, "Lay a debt on")))
    return;
  if (vict->char_specials.debt_rounds) {
    act("$N is in debt already.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (!can_afford(ch, DEBT_MANA)) {
    send_to_char(ch, "You haven't the energy for that!\r\n");
    return;
  }

  if (GET_LEVEL(ch) < LVL_IMMORT)
    pay_for_power(ch, DEBT_MANA);
  ch->char_specials.debt_wait = DEBT_WAIT;
  vict->char_specials.debt_rounds = DEBT_ROUNDS;
  vict->char_specials.debt_stored = 0;
  vict->char_specials.debt_to = char_script_id(ch);
  act("You open an account in $N's name.  Every wound goes on it.", FALSE, ch, 0, vict, TO_CHAR);
  act("$n opens an account in your name.  Every wound goes on it.", FALSE, ch, 0, vict, TO_VICT | TO_SLEEP);
  act("$n opens an account in $N's name.  Every wound goes on it.", FALSE, ch, 0, vict, TO_NOTVICT);
  provoke(ch, vict);
  if (!FIGHTING(ch) && GET_POS(ch) > POS_STUNNED)
    set_fighting(ch, vict);
}

/* Victim has lost this many hit points to an attack. */
void add_to_debt(struct char_data *victim, int wound, int attacktype)
{
  if (victim->char_specials.debt_rounds && wound > 0 && attacktype != SKILL_DEBT)
    victim->char_specials.debt_stored += wound;
}

/* A round has gone by for everyone in debt. Those who are out of time pay. */
void collect_debts(void)
{
  struct char_data *ch, *next, *warlock;
  int due;

  for (ch = character_list; ch; ch = next) {
    next = ch->next;
    if (!ch->char_specials.debt_rounds || --ch->char_specials.debt_rounds)
      continue;
    due = ch->char_specials.debt_stored / DEBT_SHARE;
    ch->char_specials.debt_stored = 0;
    warlock = find_char(ch->char_specials.debt_to);
    if (due < 1 || DEAD(ch) || !warlock || DEAD(warlock) || IN_ROOM(ch) == NOWHERE ||
        IN_ROOM(warlock) != IN_ROOM(ch) || GET_POS(warlock) <= POS_STUNNED)
      continue;
    damage(warlock, ch, due, SKILL_DEBT);
  }
}

/* Get ready for one free spell of twice the strength, at the price of half a life. */
ACMD(do_lastbargain)
{
  if (IS_NPC(ch) || !timed_power_ready(ch, TIMED_LAST_BARGAIN))
    return;

  GET_LAST_POWER(ch, TIMED_LAST_BARGAIN) = time(0);
  ch->char_specials.last_bargain = BARGAIN_STRUCK;
  send_to_char(ch, "You offer the only thing you have left, and it is accepted.\r\n"
    "Your next spell that harms costs no mana and does double damage.  Then you drop to\r\n"
    "half of your hit points.\r\n");
  act("$n smiles at someone who is not there, and shakes a hand that is not there.", TRUE, ch, 0, 0, TO_ROOM);
}

/* ------------------------------------------------------------------------
 * The dawncaller
 * ------------------------------------------------------------------------ */

/* Whether ch has made it noon in the room ch is in. */
static bool holds_noon(struct char_data *ch)
{
  return ch->char_specials.noon_rounds && !DEAD(ch) && VALID_ROOM_RNUM(IN_ROOM(ch)) &&
    GET_ROOM_VNUM(IN_ROOM(ch)) == ch->char_specials.noon_room;
}

/* What a high noon takes off ch's attack roll against victim: it blinds everyone who
 * fights the group of the one who made it. */
int noon_penalty(struct char_data *ch, struct char_data *victim)
{
  struct char_data *found[MAX_TARGETS];
  int i, count;

  if (IN_ROOM(ch) != IN_ROOM(victim) || !VALID_ROOM_RNUM(IN_ROOM(victim)))
    return 0;
  if (holds_noon(victim))
    return NOON_PENALTY;
  if (!GROUP(victim))
    return 0;
  count = group_here(victim, found);
  for (i = 0; i < count; i++)
    if (holds_noon(found[i]))
      return NOON_PENALTY;
  return 0;
}

ACMD(do_noon)
{
  if (IS_NPC(ch) || !timed_power_ready(ch, TIMED_HIGH_NOON) || room_is_peaceful(ch))
    return;
  if (!can_afford(ch, NOON_MANA)) {
    send_to_char(ch, "You haven't the energy for that!\r\n");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);
  if (GET_LEVEL(ch) < LVL_IMMORT)
    pay_for_power(ch, NOON_MANA);
  GET_LAST_POWER(ch, TIMED_HIGH_NOON) = time(0);
  ch->char_specials.noon_rounds = NOON_ROUNDS;
  ch->char_specials.noon_room = GET_ROOM_VNUM(IN_ROOM(ch));
  send_to_char(ch, "You point straight up, and it is noon.  Nothing here has a shadow.\r\n");
  act("$n points straight up, and it is noon.  Nothing here has a shadow.", FALSE, ch, 0, 0, TO_ROOM);
}

/* One round of every high noon, for the group of the one who made it. */
void shine_at_noon(void)
{
  struct char_data *ch, *found[MAX_TARGETS];
  int i, count;

  for (ch = character_list; ch; ch = ch->next) {
    if (IS_NPC(ch) || !holds_noon(ch))
      continue;
    count = group_here(ch, found);
    for (i = 0; i < count; i++)
      restore_health(found[i], NOON_PERCENT, "The sun is warm on your wounds.");
  }
}

/* Who died lately, where, and what it cost them. The dead leave the game for a moment,
 * so this can't be kept with the character. */
#define MAX_DEATHS  50

static struct death_record {
  long idnum;
  time_t when;
  room_vnum room;
  int lost_exp;
  long called_by;  /* The dawncaller who offers a way back, or 0. */
} deaths[MAX_DEATHS];

/* A player is dying, and this takes the given experience away from them. */
void remember_death(struct char_data *ch, int lost_exp)
{
  int i, slot = 0;

  if (IS_NPC(ch) || !VALID_ROOM_RNUM(IN_ROOM(ch)))
    return;
  for (i = 0; i < MAX_DEATHS; i++) {
    if (deaths[i].idnum == GET_IDNUM(ch)) {
      slot = i;
      break;
    }
    if (deaths[i].when < deaths[slot].when)
      slot = i;
  }
  deaths[slot].idnum = GET_IDNUM(ch);
  deaths[slot].when = time(0);
  deaths[slot].room = GET_ROOM_VNUM(IN_ROOM(ch));
  deaths[slot].lost_exp = MAX(0, lost_exp);
  deaths[slot].called_by = 0;
}

/* The death of ch that can still be undone, or NULL. */
static struct death_record *recent_death(struct char_data *ch)
{
  int i;

  for (i = 0; i < MAX_DEATHS; i++)
    if (deaths[i].when && deaths[i].idnum == GET_IDNUM(ch) && time(0) - deaths[i].when <= MORNING_SECONDS)
      return &deaths[i];
  return NULL;
}

/* A player in the game, by id number or else by name. */
static struct char_data *find_player(long idnum, const char *name)
{
  struct char_data *tch;

  for (tch = character_list; tch; tch = tch->next)
    if (!IS_NPC(tch) && !DEAD(tch) && IN_ROOM(tch) != NOWHERE &&
        (name ? !str_cmp(name, GET_NAME(tch)) : GET_IDNUM(tch) == idnum))
      return tch;
  return NULL;
}

/* Ch has died, and takes up the offer to come back to where that happened. */
static void come_back(struct char_data *ch, struct death_record *death)
{
  struct char_data *caller = find_player(death->called_by, NULL);
  int exp = death->lost_exp;

  if (!caller || GET_ROOM_VNUM(IN_ROOM(caller)) != death->room || !has_power(caller, POWER_MORNING) ||
      timed_power_wait(caller, TIMED_MORNING) > 0 || !can_afford(caller, MORNING_MANA)) {
    send_to_char(ch, "You listen for the voice that called you, but it is gone.\r\n");
    death->called_by = 0;
    return;
  }
  if (FIGHTING(ch) || GET_POS(ch) < POS_STANDING) {
    send_to_char(ch, "You must be on your feet and out of any fight for that.\r\n");
    return;
  }

  GET_LAST_POWER(caller, TIMED_MORNING) = time(0);
  if (GET_LEVEL(caller) < LVL_IMMORT)
    pay_for_power(caller, MORNING_MANA);
  death->when = 0;
  act("$n turns toward a light that no one else can see, and walks into it.", TRUE, ch, 0, 0, TO_ROOM);
  char_from_room(ch);
  char_to_room(ch, IN_ROOM(caller));
  send_to_char(ch, "You turn toward the light, and it is morning.\r\n\r\n");
  act("The sun comes up where $n fell, and $n with it.", FALSE, ch, 0, 0, TO_ROOM);
  if (exp > 0 && GET_LEVEL(ch) < LVL_IMMORT) {
    send_to_char(ch, "The %d experience points that you lost come back to you.\r\n", exp);
    GET_EXP(ch) += exp;
  }
  GET_HIT(ch) = MAX(GET_HIT(ch), GET_MAX_HIT(ch) / 2);
  update_pos(ch);
  save_char(ch);
  look_at_room(ch, 0);
  entry_memory_mtrigger(ch);
  greet_mtrigger(ch, -1);
  greet_memory_mtrigger(ch);
}

/* morning <friend> calls someone back from death, and morning alone takes up the
 * call. */
ACMD(do_morning)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict;
  struct death_record *death;

  if (IS_NPC(ch))
    return;
  one_argument(argument, arg);
  if (!*arg && (death = recent_death(ch)) && death->called_by) {
    come_back(ch, death);
    return;
  }
  if (!timed_power_ready(ch, TIMED_MORNING))
    return;
  if (!*arg) {
    send_to_char(ch, "Call whom back from death?\r\n");
    return;
  }
  if (!(vict = find_player(0, arg)) || GET_INVIS_LEV(vict) > GET_LEVEL(ch)) {
    send_to_char(ch, "You call, and nobody hears.  They have to be back in the game first.\r\n");
    return;
  }
  if (vict == ch) {
    send_to_char(ch, "You can only do that for someone else.\r\n");
    return;
  }
  if (!(death = recent_death(vict))) {
    act("$N has not died in the last two minutes.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (GET_ROOM_VNUM(IN_ROOM(ch)) != death->room) {
    act("You have to call $N from the place where $E died.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (!can_afford(ch, MORNING_MANA)) {
    send_to_char(ch, "You haven't the energy for that!\r\n");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);
  death->called_by = GET_IDNUM(ch);
  act("You call $N back, and hold the light for $M.", FALSE, ch, 0, vict, TO_CHAR);
  act("$n speaks a name to the place where its owner died.", FALSE, ch, 0, vict, TO_NOTVICT);
  send_to_char(vict, "\tY%s calls you back to where you died, and is holding a light for you.\tn\r\n"
    "Type 'morning' to go there.  You will get back the experience you lost.\r\n", GET_NAME(ch));
}

/* ------------------------------------------------------------------------
 * Both of them
 * ------------------------------------------------------------------------ */

/* A round has gone by for ch. */
void end_caster_rounds(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;

  if (s->debt_wait)
    s->debt_wait--;
  if (s->noon_rounds && --s->noon_rounds == 0) {
    send_to_char(ch, "The sun moves on.\r\n");
    if (VALID_ROOM_RNUM(IN_ROOM(ch)) && GET_ROOM_VNUM(IN_ROOM(ch)) == s->noon_room)
      act("The sun moves on.", FALSE, ch, 0, 0, TO_ROOM);
  }
}

/* End whatever of this still goes on, for someone who dies or remorts. */
void end_caster(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;

  s->debt_wait = s->debt_rounds = s->last_bargain = s->spell_percent = 0;
  s->debt_stored = 0;
  s->dawn = s->noon_rounds = 0;
}

/* The lines that SCORE adds. */
void show_caster_score(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;
  int left = SPELLS_TO_DAYBREAK - s->dawn;

  if (has_power(ch, POWER_PACT)) {
    if (GET_PACT(ch) > PACT_NONE && GET_PACT(ch) < NUM_PACTS)
      score_line(ch, "Pact", "Of %s", pacts[(int) GET_PACT(ch)].name);
    else
      score_line(ch, "Pact", "Not sworn yet.  Type 'pact' to see what is on offer");
  }
  if (s->last_bargain)
    score_line(ch, "Last bargain", "Comes with your next spell that harms");
  if (has_power(ch, POWER_DAYBREAK))
    score_line(ch, "Daybreak", "%d more spell%s", left, left == 1 ? "" : "s");
  if (s->noon_rounds)
    score_line(ch, "High noon", "%d more round%s%s", s->noon_rounds, s->noon_rounds == 1 ? "" : "s",
      holds_noon(ch) ? "" : ", but not here");
  if (s->debt_rounds)
    score_line(ch, "In debt", "%d hit points, due in %d round%s", s->debt_stored / DEBT_SHARE, s->debt_rounds,
      s->debt_rounds == 1 ? "" : "s");
}

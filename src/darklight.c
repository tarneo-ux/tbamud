/**
* @file darklight.c
* What the choice between giving in to the darklight and rising beyond it does in
* a fight, and the abilities that only the remort classes have.
*
* remort.c has the choice itself, race.c the races, and hybrid.c the list of powers
* and the time between two uses of the strongest. fight.c calls the functions here
* where a blow lands, a monster dies or a round ends.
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
#include "quest.h"
#include "shop.h"
#include "race.h"
#include "hybrid.h"
#include "darklight.h"
#include "hunter.h"
#include "caster.h"
#include "balance.h"

/* What a kill gives someone who yielded, in percent of their most. */
#define FEED_PERCENT          20

/* What someone who ascended deals more, and takes less, below half health. */
#define DEFIANCE_PERCENT      20
/* How many levels above them the undead still attack. */
#define HUNTED_LEVELS         5

/* A monk and a psion have half of both, and pay less of the price of their own path: the
 * undead attack them only up to their own level. */
#define BALANCE_PERCENT       10

#define BLOOD_PRICE_PERCENT   5   /* Of the most health, paid at once. */
#define BLOOD_PRICE_ROUNDS    3
#define BLOOD_PRICE_DAMAGE    25
#define HARROW_MANA           15
#define HARROW_ROUNDS         3
#define GLUT_ROUNDS           5
#define GLUT_MAX_PERCENT      120

#define HALLOW_ROUNDS         10
#define VIGIL_ROUNDS          5
#define VIGIL_PERCENT         25
#define FINAL_REST_LEVELS     10

/* The most enemies that one use of a power reaches. */
#define MAX_ENEMIES           50

/* ------------------------------------------------------------------------
 * The two paths
 * ------------------------------------------------------------------------ */

/* What mob makes of someone's answer to the darklight: 1 if it attacks them on
 * sight, -1 if it never attacks them first, and 0 if it does not care. */
int undead_attitude(struct char_data *mob, struct char_data *vict)
{
  if (!IS_UNDEAD(mob))
    return 0;
  if (IS_YIELDED(vict))
    return -1;
  if (IS_ASCENDED(vict) && GET_LEVEL(mob) <= GET_LEVEL(vict) + (IS_BALANCED(vict) ? 0 : HUNTED_LEVELS) &&
      !MOB_FLAGGED(mob, MOB_NOKILL) && !shopkeeper_is_protected(mob) && !is_player_pet(mob))
    return 1;
  return 0;
}

/* What defiance gives ch right now, in percent of the damage they deal and take. */
static int defiance_percent(struct char_data *ch)
{
  if (GET_HIT(ch) >= GET_MAX_HIT(ch) / 2)
    return 0;
  return IS_BALANCED(ch) ? BALANCE_PERCENT : IS_ASCENDED(ch) ? DEFIANCE_PERCENT : 0;
}

/* What a kill gives ch, in percent of their most health and mana. */
static int feed_percent(struct char_data *ch)
{
  return IS_BALANCED(ch) ? BALANCE_PERCENT : IS_YIELDED(ch) ? FEED_PERCENT : 0;
}

/* What is left of the health or mana that ch would recover by resting. That is the
 * price for what a kill gives someone who yielded. */
int yielded_gain(struct char_data *ch, int gain)
{
  if (!IS_YIELDED(ch))
    return gain;
  return IS_BALANCED(ch) ? gain * 9 / 10 : gain / 2;
}

/* The damage that ch does to victim, with what defiance and a vigil change. Down to
 * 1 at the least. */
int darklight_damage(struct char_data *ch, struct char_data *victim, int dam)
{
  if (dam < 2)
    return dam;
  dam += dam * defiance_percent(ch) / 100;
  dam -= dam * defiance_percent(victim) / 100;
  if (victim->char_specials.vigil_rounds)
    dam -= dam * VIGIL_PERCENT / 100;
  return MAX(1, dam);
}

/* Give ch back a percentage of their most health, and say so. */
void restore_health(struct char_data *ch, int percent, const char *text)
{
  int healed = MIN(MAX(1, GET_MAX_HIT(ch) * percent / 100), GET_MAX_HIT(ch) - GET_HIT(ch));

  if (healed <= 0)
    return;
  GET_HIT(ch) += healed;
  update_pos(ch);
  send_to_char(ch, "%s %d hit point%s return%s.\r\n", text, healed, healed == 1 ? "" : "s",
    healed == 1 ? "s" : "");
}

/* ------------------------------------------------------------------------
 * The reaver
 * ------------------------------------------------------------------------ */

/* The damage that a blood price adds to a blow. */
int blood_price_damage(struct char_data *ch, int dam)
{
  return ch->char_specials.blood_price ? dam * BLOOD_PRICE_DAMAGE / 100 : 0;
}

/* What part of the damage of ch's blows heals them, in percent. What siphon gives
 * and what a vampire's nature gives do not add up. Neither do the reasons for a
 * stronger siphon. */
int blood_percent(struct char_data *ch)
{
  int siphon = 0;

  if (has_power(ch, POWER_SIPHON)) {
    siphon = has_power(ch, POWER_STRONGEST_SIPHON) ? 15 : has_power(ch, POWER_STRONG_SIPHON) ? 12 : 10;
    if (ch->char_specials.glut_rounds)
      siphon *= 3;
    else if (ch->char_specials.blood_price || GET_HIT(ch) < GET_MAX_HIT(ch) / 2)
      siphon *= 2;
  }
  return MAX(siphon, race_blood_percent(ch));
}

/* Ch has landed a blow that cost someone wound hit points. */
void draw_blood(struct char_data *ch, int wound)
{
  int percent, most;

  if (IS_NPC(ch) || DEAD(ch) || wound <= 0 || !(percent = blood_percent(ch)))
    return;

  most = ch->char_specials.glut_rounds ? GET_MAX_HIT(ch) * GLUT_MAX_PERCENT / 100 : GET_MAX_HIT(ch);
  if (GET_HIT(ch) < most) {
    GET_HIT(ch) = MIN(most, GET_HIT(ch) + MAX(1, (wound * percent + 50) / 100));
    update_pos(ch);
  }
  if (has_power(ch, POWER_SIPHON) && GET_MANA(ch) < GET_MAX_MANA(ch))
    GET_MANA(ch)++;
}

/* Pay for harder blows with some health. This takes no time. */
ACMD(do_bloodprice)
{
  int price;

  if (!has_power(ch, POWER_BLOOD_PRICE)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (ch->char_specials.blood_price) {
    send_to_char(ch, "You have paid that price already.\r\n");
    return;
  }
  price = MAX(1, GET_MAX_HIT(ch) * BLOOD_PRICE_PERCENT / 100);
  if (GET_HIT(ch) <= price) {
    send_to_char(ch, "You have too little blood left to pay with.\r\n");
    return;
  }

  GET_HIT(ch) -= price;
  ch->char_specials.blood_price = BLOOD_PRICE_ROUNDS;
  send_to_char(ch, "You give %d hit points to the darklight, and your weapon thirsts.\r\n", price);
  act("$n opens a wound on $s own arm, and $s weapon darkens.", TRUE, ch, 0, 0, TO_ROOM);
}

/* The one ch names, or fights, for an attack that can start a fight. Tells ch if
 * there is nobody, or if it can't be them. */
struct char_data *pick_victim(struct char_data *ch, char *argument, const char *what)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict;

  one_argument(argument, arg);
  if (*arg)
    vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM);
  else
    vict = FIGHTING(ch) && IN_ROOM(ch) == IN_ROOM(FIGHTING(ch)) ? FIGHTING(ch) : NULL;

  if (!vict) {
    send_to_char(ch, "%s who?\r\n", what);
    return NULL;
  }
  if (vict == ch) {
    send_to_char(ch, "You would gain nothing by that.\r\n");
    return NULL;
  }
  if (AFF_FLAGGED(ch, AFF_CHARM) && ch->master == vict) {
    act("$N is just such a good friend, you simply can't hurt $M.", FALSE, ch, 0, vict, TO_CHAR);
    return NULL;
  }
  return may_hinder(ch, vict) ? vict : NULL;
}

/* Tells ch if the room allows no fighting. */
bool room_is_peaceful(struct char_data *ch)
{
  if (!ROOM_FLAGGED(IN_ROOM(ch), ROOM_PEACEFUL))
    return FALSE;
  send_to_char(ch, "This room just has such a peaceful, easy feeling...\r\n");
  return TRUE;
}

/* Tear the life out of one enemy, and keep part of it. This never misses. */
ACMD(do_harrow)
{
  struct char_data *vict;
  int before, done, healed;

  if (!has_power(ch, POWER_HARROW)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (room_is_peaceful(ch))
    return;
  if (ch->char_specials.harrow_wait) {
    send_to_char(ch, "You can harrow someone again in %d round%s.\r\n", ch->char_specials.harrow_wait,
      ch->char_specials.harrow_wait == 1 ? "" : "s");
    return;
  }
  if (!(vict = pick_victim(ch, argument, "Harrow")))
    return;
  if (GET_LEVEL(ch) < LVL_IMMORT && GET_MANA(ch) < HARROW_MANA) {
    send_to_char(ch, "You haven't the energy to harrow anyone!\r\n");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);
  ch->char_specials.harrow_wait = HARROW_ROUNDS;
  if (GET_LEVEL(ch) < LVL_IMMORT)
    GET_MANA(ch) -= HARROW_MANA;
  before = GET_HIT(vict);
  done = damage(ch, vict, dice(3, 8) + GET_LEVEL(ch), SKILL_HARROW);
  if (DEAD(ch))
    return;

  /* Only the health that was there to take. */
  done = done < 0 ? before : MAX(0, before - GET_HIT(vict));
  healed = has_power(ch, POWER_STRONGEST_SIPHON) ? done : done / 2;
  healed = MIN(healed, GET_MAX_HIT(ch) - GET_HIT(ch));
  if (healed > 0) {
    GET_HIT(ch) += healed;
    update_pos(ch);
    send_to_char(ch, "%d hit point%s of it %s yours.\r\n", healed, healed == 1 ? "" : "s",
      healed == 1 ? "is" : "are");
  }
}

ACMD(do_glut)
{
  if (IS_NPC(ch) || !timed_power_ready(ch, TIMED_GLUT))
    return;

  WAIT_STATE(ch, PULSE_VIOLENCE);
  GET_LAST_POWER(ch, TIMED_GLUT) = time(0);
  ch->char_specials.glut_rounds = GLUT_ROUNDS;
  send_to_char(ch, "You stop holding back the hunger.  Every blow will feed you threefold.\r\n");
  act("$n's eyes go black, and $e smiles.", TRUE, ch, 0, 0, TO_ROOM);
}

/* ------------------------------------------------------------------------
 * The gravewarden
 * ------------------------------------------------------------------------ */

/* Whether ch stands on ground that ch hallowed. */
static bool holds_ground(struct char_data *ch)
{
  return ch->char_specials.hallow_rounds && !DEAD(ch) && VALID_ROOM_RNUM(IN_ROOM(ch)) &&
    GET_ROOM_VNUM(IN_ROOM(ch)) == ch->char_specials.hallow_room;
}

/* The gravewarden whose hallowed ground serves ch in the given room: ch, or someone
 * of their group. With a power, only one who has that. */
static struct char_data *hallowed_by(struct char_data *ch, room_rnum room, int power)
{
  struct iterator_data iterator;
  struct char_data *tch, *found = NULL;

  if (IN_ROOM(ch) == room && holds_ground(ch) && has_power(ch, power))
    return ch;
  if (!GROUP(ch) || !GROUP(ch)->members || !GROUP(ch)->members->iSize)
    return NULL;

  for (tch = (struct char_data *) merge_iterator(&iterator, GROUP(ch)->members); tch && !found;
      tch = next_in_list(&iterator))
    if (IN_ROOM(tch) == room && holds_ground(tch) && has_power(tch, power))
      found = tch;
  remove_iterator(&iterator);
  return found;
}

/* Whether hallowed ground shelters ch. */
bool in_sanctum(struct char_data *ch)
{
  return hallowed_by(ch, IN_ROOM(ch), POWER_SANCTUM) != NULL;
}

ACMD(do_hallow)
{
  int mana = 5 + GET_LEVEL(ch) / 5;

  if (!has_power(ch, POWER_HALLOW)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (room_is_peaceful(ch))
    return;
  if (holds_ground(ch)) {
    send_to_char(ch, "You stand on hallowed ground already, for %d more round%s.\r\n",
      ch->char_specials.hallow_rounds, ch->char_specials.hallow_rounds == 1 ? "" : "s");
    return;
  }
  if (GET_LEVEL(ch) < LVL_IMMORT && GET_MANA(ch) < mana) {
    send_to_char(ch, "You haven't the energy to hallow the ground!\r\n");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);
  if (GET_LEVEL(ch) < LVL_IMMORT)
    GET_MANA(ch) -= mana;
  ch->char_specials.hallow_rounds = HALLOW_ROUNDS;
  ch->char_specials.hallow_room = GET_ROOM_VNUM(IN_ROOM(ch));
  send_to_char(ch, "You speak the old words, and the ground beneath you turns holy.\r\n");
  act("$n speaks a few old words, and pale light spreads over the ground.", FALSE, ch, 0, 0, TO_ROOM);
}

/* One round of hallowed ground, for the enemies of the one who hallowed it. */
static void burn_enemies(struct char_data *ch)
{
  struct char_data *tch, *enemies[MAX_ENEMIES];
  room_rnum room = IN_ROOM(ch);
  int i, dam, count = 0;

  for (tch = world[room].people; tch && count < MAX_ENEMIES; tch = tch->next_in_room)
    if (fights_group_of(tch, ch))
      enemies[count++] = tch;

  for (i = 0; i < count; i++) {
    /* A script or a death can change who is still here. */
    if (DEAD(ch) || IN_ROOM(ch) != room)
      return;
    if (DEAD(enemies[i]) || IN_ROOM(enemies[i]) != room)
      continue;
    if (has_power(ch, POWER_FINAL_REST) && IS_UNDEAD(enemies[i]) &&
        GET_LEVEL(enemies[i]) <= GET_LEVEL(ch) - FINAL_REST_LEVELS) {
      damage(ch, enemies[i], 1, SKILL_FINAL_REST);
      continue;
    }
    dam = dice(1, 8) + GET_LEVEL(ch) / 4;
    if (IS_UNDEAD(enemies[i]))
      dam = dam * 3 / 2;
    damage(ch, enemies[i], dam, SKILL_HALLOW);
  }
}

void burn_on_hallowed_ground(void)
{
  struct char_data *ch, *next;

  for (ch = character_list; ch; ch = next) {
    next = ch->next;
    if (!IS_NPC(ch) && holds_ground(ch) && GET_POS(ch) > POS_STUNNED)
      burn_enemies(ch);
  }
}

/* Draw every enemy of the group to ch, and weather them. */
ACMD(do_vigil)
{
  struct char_data *tch;

  if (IS_NPC(ch) || !timed_power_ready(ch, TIMED_VIGIL))
    return;
  for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
    if (fights_group_of(tch, ch))
      break;
  if (!tch) {
    send_to_char(ch, "Nobody here is fighting you or your group.\r\n");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);
  GET_LAST_POWER(ch, TIMED_VIGIL) = time(0);
  ch->char_specials.vigil_rounds = VIGIL_ROUNDS;
  send_to_char(ch, "You plant your feet, and dare them all to get past you.\r\n");
  act("$n plants $s feet, and dares every enemy to get past $m.", FALSE, ch, 0, 0, TO_ROOM);

  begin_rescue_action();
  for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
    if (IS_NPC(tch) && fights_group_of(tch, ch) && FIGHTING(tch) != ch && !MOB_FLAGGED(tch, MOB_NOKILL)) {
      draw_attack(tch, ch);
      act("$N turns on you!", FALSE, ch, 0, tch, TO_CHAR);
      act("$N turns on $n!", FALSE, ch, 0, tch, TO_NOTVICT);
      if (!FIGHTING(ch) && GET_POS(ch) > POS_STUNNED)
        set_fighting(ch, tch);
    }
  end_rescue_action();
}

/* ------------------------------------------------------------------------
 * All of them
 * ------------------------------------------------------------------------ */

/* Killer has just killed victim, which is still in its room. */
void darklight_kill(struct char_data *killer, struct char_data *victim)
{
  struct iterator_data iterator;
  struct char_data *tch, *warden;
  int percent;

  if (!IS_NPC(victim) || is_player_pet_kill(victim))
    return;
  mark_dies(victim);
  if (DEAD(killer))
    return;

  if (feed_percent(killer) && GET_LEVEL(victim) > GET_LEVEL(killer) - WORTHLESS_KILL_LEVELS) {
    restore_health(killer, feed_percent(killer), IS_BALANCED(killer) ? "Something goes out of your victim, and some of it comes to you." :
      "You feed on the life that leaves your victim.");
    GET_MANA(killer) = MAX(GET_MANA(killer),
      MIN(GET_MAX_MANA(killer), GET_MANA(killer) + GET_MAX_MANA(killer) * feed_percent(killer) / 100));
  }

  if (!(warden = hallowed_by(killer, IN_ROOM(victim), POWER_LAST_RITES)) ||
      GET_LEVEL(victim) <= GET_LEVEL(warden) - WORTHLESS_KILL_LEVELS)
    return;
  percent = has_power(warden, POWER_STRONG_RITES) ? 20 : 15;
  if (!GROUP(warden) || !GROUP(warden)->members || !GROUP(warden)->members->iSize) {
    restore_health(warden, percent, "The last rites are spoken, and you take heart.");
    return;
  }
  for (tch = (struct char_data *) merge_iterator(&iterator, GROUP(warden)->members); tch;
      tch = next_in_list(&iterator))
    if (IN_ROOM(tch) == IN_ROOM(victim) && !DEAD(tch))
      restore_health(tch, percent, "The last rites are spoken, and you take heart.");
  remove_iterator(&iterator);
}

/* A round has gone by for ch. */
void end_darklight_rounds(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;

  if (s->harrow_wait)
    s->harrow_wait--;
  if (s->blood_price && --s->blood_price == 0)
    send_to_char(ch, "Your weapon has had its due.\r\n");
  if (s->glut_rounds && --s->glut_rounds == 0)
    send_to_char(ch, "The hunger lets go of you.\r\n");
  if (s->vigil_rounds && --s->vigil_rounds == 0)
    send_to_char(ch, "Your vigil ends.\r\n");
  if (s->hallow_rounds && --s->hallow_rounds == 0)
    send_to_char(ch, "The light in the ground you hallowed fades.\r\n");
  if (race_closes_wounds(ch))
    restore_health(ch, 1, "Your wounds grow shut.");
  end_hunter_rounds(ch);
  end_caster_rounds(ch);
  end_balance_rounds(ch);
}

/* End whatever of this still goes on, for someone who dies or remorts. */
void end_darklight(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;

  s->harrow_wait = s->blood_price = s->glut_rounds = s->vigil_rounds = s->hallow_rounds = 0;
  end_hunter(ch);
  end_caster(ch);
  end_balance(ch);
}

/* The lines that SCORE adds. */
void show_darklight_score(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;
  int percent = blood_percent(ch);

  if (percent)
    score_line(ch, "Blows", "Heal you for %d%% of their damage", percent);
  if (defiance_percent(ch))
    score_line(ch, "Defiance", "You deal %d%% more damage, and take %d%% less", defiance_percent(ch), defiance_percent(ch));
  if (s->blood_price)
    score_line(ch, "Blood price", "%d more round%s", s->blood_price, s->blood_price == 1 ? "" : "s");
  if (s->glut_rounds)
    score_line(ch, "Glutting", "%d more round%s", s->glut_rounds, s->glut_rounds == 1 ? "" : "s");
  if (s->hallow_rounds)
    score_line(ch, "Hallow", "%d more round%s%s", s->hallow_rounds, s->hallow_rounds == 1 ? "" : "s",
      holds_ground(ch) ? "" : ", but not here");
  if (s->vigil_rounds)
    score_line(ch, "Vigil", "%d more round%s", s->vigil_rounds, s->vigil_rounds == 1 ? "" : "s");
  show_hunter_score(ch);
  show_caster_score(ch);
  show_balance_score(ch);
}

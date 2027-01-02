/**
* @file hunter.c
* The abilities of the two classes that hunt one enemy at a time: the nightblade, who
* fights from the shadows, and the inquisitor, who marks an enemy for judgment.
*
* hybrid.c has the list of their powers and the time between two uses of the
* strongest. fight.c calls the functions here where a blow is struck or a round ends,
* and darklight.c where an enemy dies.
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
#include "hybrid.h"
#include "darklight.h"
#include "hunter.h"

#define SHADOWSTEP_ROUNDS       4
#define FAST_SHADOWSTEP_ROUNDS  3
#define SHROUD_MANA             15
#define SHROUD_ROUNDS           3
#define SHROUD_CHANCE           25
#define UMBRAL_DIE              6
#define ECLIPSE_MANA            30
#define ECLIPSE_ROUNDS          4
#define ECLIPSE_PENALTY         4

#define MARK_DIE                6
#define SOLACE_PERCENT          10
#define REVEAL_MANA             10
#define CENSURE_MANA            15
#define CENSURE_ROUNDS          2
#define CENSURE_WAIT            4
#define VERDICT_MANA            15
#define VERDICT_ROUNDS          3

/* Whether ch has the power behind a command. Tells ch if not. */
static bool knows_how(struct char_data *ch, int power)
{
  if (has_power(ch, power))
    return TRUE;
  send_to_char(ch, "You have no idea how.\r\n");
  return FALSE;
}

/* Whether ch has the mana for something. Tells ch if not. */
static bool has_mana(struct char_data *ch, int mana)
{
  if (GET_LEVEL(ch) >= LVL_IMMORT || GET_MANA(ch) >= mana)
    return TRUE;
  send_to_char(ch, "You haven't the energy for that!\r\n");
  return FALSE;
}

static void pay_mana(struct char_data *ch, int mana)
{
  if (GET_LEVEL(ch) < LVL_IMMORT)
    GET_MANA(ch) -= mana;
}

/* What shadowstep and mark cost. */
static int level_mana(struct char_data *ch)
{
  return 5 + GET_LEVEL(ch) / 5;
}

/* Whether ch has to wait the given rounds for something. Tells ch if so. */
static bool must_wait(struct char_data *ch, int rounds, const char *what)
{
  if (!rounds)
    return FALSE;
  send_to_char(ch, "You can %s again in %d round%s.\r\n", what, rounds, rounds == 1 ? "" : "s");
  return TRUE;
}

/* ------------------------------------------------------------------------
 * The nightblade
 * ------------------------------------------------------------------------ */

/* Whether an eclipse that ch made is still over the room ch is in. */
static bool holds_eclipse(struct char_data *ch)
{
  return ch->char_specials.eclipse_rounds && !DEAD(ch) && VALID_ROOM_RNUM(IN_ROOM(ch)) &&
    GET_ROOM_VNUM(IN_ROOM(ch)) == ch->char_specials.eclipse_room;
}

/* What an eclipse takes off ch's attack roll against victim: it blinds everyone who
 * fights the group of the one who made it. */
int eclipse_penalty(struct char_data *ch, struct char_data *victim)
{
  struct iterator_data iterator;
  struct char_data *tch;
  bool found;

  if (IN_ROOM(ch) != IN_ROOM(victim))
    return 0;
  found = holds_eclipse(victim);
  if (!found && GROUP(victim) && GROUP(victim)->members && GROUP(victim)->members->iSize) {
    for (tch = (struct char_data *) merge_iterator(&iterator, GROUP(victim)->members); tch && !found;
        tch = next_in_list(&iterator))
      found = IN_ROOM(tch) == IN_ROOM(victim) && holds_eclipse(tch);
    remove_iterator(&iterator);
  }
  return found ? ECLIPSE_PENALTY : 0;
}

/* Whether a shroud makes one blow at victim miss. */
bool shroud_hides(struct char_data *victim)
{
  return victim->char_specials.shroud_rounds && rand_number(1, 100) <= SHROUD_CHANCE;
}

/* Slip behind someone in the middle of a fight, and stab them in the back again. */
ACMD(do_shadowstep)
{
  struct char_data *vict;

  if (!knows_how(ch, POWER_SHADOWSTEP) || room_is_peaceful(ch))
    return;
  if (!holds_eclipse(ch) && must_wait(ch, ch->char_specials.shadowstep_wait, "shadowstep"))
    return;
  if (!(vict = pick_victim(ch, argument, "Shadowstep behind")))
    return;
  if (!FIGHTING(vict) && FIGHTING(ch) != vict) {
    send_to_char(ch, "You can only shadowstep in a fight.  Try a backstab.\r\n");
    return;
  }
  if (!wields_backstabber(ch)) {
    send_to_char(ch, "You need to wield a piercing weapon to shadowstep.\r\n");
    return;
  }
  if (!has_mana(ch, level_mana(ch)))
    return;

  WAIT_STATE(ch, PULSE_VIOLENCE);
  pay_mana(ch, level_mana(ch));
  ch->char_specials.shadowstep_wait =
    has_power(ch, POWER_FAST_SHADOWSTEP) ? FAST_SHADOWSTEP_ROUNDS : SHADOWSTEP_ROUNDS;
  act("You step into your own shadow, and out of $N's.", FALSE, ch, 0, vict, TO_CHAR);
  act("$n is gone, and something moves behind you!", FALSE, ch, 0, vict, TO_VICT | TO_SLEEP);
  act("$n steps into $s own shadow, and out of $N's!", FALSE, ch, 0, vict, TO_NOTVICT);
  hit(ch, vict, SKILL_SECOND_BACKSTAB);
}

ACMD(do_shroud)
{
  if (IS_NPC(ch) || !timed_power_ready(ch, TIMED_SHROUD) || !has_mana(ch, SHROUD_MANA))
    return;

  WAIT_STATE(ch, PULSE_VIOLENCE);
  pay_mana(ch, SHROUD_MANA);
  GET_LAST_POWER(ch, TIMED_SHROUD) = time(0);
  ch->char_specials.shroud_rounds = SHROUD_ROUNDS;
  send_to_char(ch, "You pull the shadows around you, and your outline comes apart.\r\n");
  act("Shadows close around $n, and it is hard to say where $e is.", TRUE, ch, 0, 0, TO_ROOM);
}

/* Put out the light for everyone who fights ch's group. */
ACMD(do_eclipse)
{
  if (IS_NPC(ch) || !timed_power_ready(ch, TIMED_ECLIPSE) || room_is_peaceful(ch) ||
      !has_mana(ch, ECLIPSE_MANA))
    return;

  WAIT_STATE(ch, PULSE_VIOLENCE);
  pay_mana(ch, ECLIPSE_MANA);
  GET_LAST_POWER(ch, TIMED_ECLIPSE) = time(0);
  ch->char_specials.eclipse_rounds = ECLIPSE_ROUNDS;
  ch->char_specials.eclipse_room = GET_ROOM_VNUM(IN_ROOM(ch));
  ch->char_specials.shadowstep_wait = 0;
  send_to_char(ch, "You close your hand, and the light goes out.  Every shadow here is yours.\r\n");
  act("$n closes $s hand, and the light goes out.", FALSE, ch, 0, 0, TO_ROOM);
}

/* ------------------------------------------------------------------------
 * The inquisitor
 * ------------------------------------------------------------------------ */

/* Whether ch has marked vict. */
static bool has_marked(struct char_data *ch, struct char_data *vict)
{
  return !IS_NPC(ch) && ch->char_specials.mark && vict->script_id == ch->char_specials.mark;
}

/* Whether someone in the room has marked vict, who can't hide from them. */
bool is_marked(struct char_data *vict)
{
  struct char_data *tch;

  if (!VALID_ROOM_RNUM(IN_ROOM(vict)))
    return FALSE;
  for (tch = world[IN_ROOM(vict)].people; tch; tch = tch->next_in_room)
    if (has_marked(tch, vict))
      return TRUE;
  return FALSE;
}

/* The one ch has marked, if they are in the room. Tells ch if not. */
static struct char_data *marked_by(struct char_data *ch)
{
  struct char_data *tch;

  for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
    if (has_marked(ch, tch) && !DEAD(tch))
      return tch;
  send_to_char(ch, "You have not marked anyone here.\r\n");
  return NULL;
}

/* Put ch's mark on vict, who stops hiding. */
static void set_mark(struct char_data *ch, struct char_data *vict)
{
  ch->char_specials.mark = char_script_id(vict);
  REMOVE_BIT_AR(AFF_FLAGS(vict), AFF_HIDE);
}

/* Mark one enemy. Outside of a fight, this starts one. */
ACMD(do_mark)
{
  struct char_data *vict;
  bool fighting;

  if (!knows_how(ch, POWER_MARK) || room_is_peaceful(ch))
    return;
  if (!(vict = pick_victim(ch, argument, "Mark")))
    return;
  if (has_marked(ch, vict)) {
    act("You have marked $N already.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (!has_mana(ch, level_mana(ch)))
    return;

  WAIT_STATE(ch, PULSE_VIOLENCE);
  pay_mana(ch, level_mana(ch));
  fighting = FIGHTING(ch) != NULL;
  set_mark(ch, vict);
  act("You speak $N's name, and a pale sign burns over $S heart.", FALSE, ch, 0, vict, TO_CHAR);
  act("$n speaks your name, and a pale sign burns over your heart!", FALSE, ch, 0, vict, TO_VICT | TO_SLEEP);
  act("$n speaks $N's name, and a pale sign burns over $S heart.", FALSE, ch, 0, vict, TO_NOTVICT);
  if (!fighting)
    hit(ch, vict, TYPE_UNDEFINED);
}

/* Whether a reveal by ch can undo what hides tch. */
static bool can_reveal(struct char_data *ch, struct char_data *tch)
{
  if (tch == ch || (GROUP(ch) && GROUP(tch) == GROUP(ch)))
    return FALSE;
  /* The gods keep to themselves. */
  if (!IS_NPC(tch) && (GET_LEVEL(tch) >= LVL_IMMORT || !pk_allowed(ch, tch)))
    return FALSE;
  return AFF_FLAGGED(tch, AFF_HIDE) || AFF_FLAGGED(tch, AFF_INVISIBLE);
}

/* Show everyone, everything and every way out that is hidden in the room. */
ACMD(do_reveal)
{
  struct char_data *tch;
  struct obj_data *obj;
  int door;
  bool found = FALSE;

  if (!knows_how(ch, POWER_REVEAL) || !has_mana(ch, REVEAL_MANA))
    return;

  WAIT_STATE(ch, PULSE_VIOLENCE);
  pay_mana(ch, REVEAL_MANA);
  send_to_char(ch, "You raise a hand, and light falls into every corner.\r\n");
  act("$n raises a hand, and light falls into every corner.", FALSE, ch, 0, 0, TO_ROOM);

  for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room) {
    if (!can_reveal(ch, tch))
      continue;
    affect_from_char(tch, SPELL_INVISIBLE);
    REMOVE_BIT_AR(AFF_FLAGS(tch), AFF_INVISIBLE);
    REMOVE_BIT_AR(AFF_FLAGS(tch), AFF_HIDE);
    act("$n stands there, for all to see!", FALSE, tch, 0, 0, TO_ROOM);
    send_to_char(tch, "The light finds you!\r\n");
    found = TRUE;
  }
  for (obj = world[IN_ROOM(ch)].contents; obj; obj = obj->next_content)
    if (OBJ_FLAGGED(obj, ITEM_INVISIBLE)) {
      REMOVE_BIT_AR(GET_OBJ_EXTRA(obj), ITEM_INVISIBLE);
      act("The light shows you $p.", FALSE, ch, obj, 0, TO_CHAR);
      act("The light shows you $p.", FALSE, ch, obj, 0, TO_ROOM);
      found = TRUE;
    }
  for (door = 0; door < DIR_COUNT; door++)
    if (EXIT(ch, door) && EXIT(ch, door)->to_room != NOWHERE && EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN)) {
      send_to_char(ch, "The light shows you a hidden way %s%s%s.\r\n", dirs[door],
        EXIT(ch, door)->keyword ? ": " : "", EXIT(ch, door)->keyword ? fname(EXIT(ch, door)->keyword) : "");
      found = TRUE;
    }
  if (!found)
    send_to_char(ch, "Nothing was hidden here.\r\n");
}

/* Whether a censure keeps ch from casting a spell now. Tells everyone if so. */
bool censure_stops(struct char_data *ch)
{
  if (!ch->char_specials.censured)
    return FALSE;
  send_to_char(ch, "You reach for the words of the spell, and they are not there!\r\n");
  act("$n tries to cast a spell, but no words come.", TRUE, ch, 0, 0, TO_ROOM);
  return TRUE;
}

/* Keep the one ch marked from casting. */
ACMD(do_censure)
{
  struct char_data *vict;

  if (!knows_how(ch, POWER_CENSURE) || room_is_peaceful(ch) ||
      must_wait(ch, ch->char_specials.censure_wait, "censure someone"))
    return;
  if (!(vict = marked_by(ch)) || !may_hinder(ch, vict) || !has_mana(ch, CENSURE_MANA))
    return;

  WAIT_STATE(ch, PULSE_VIOLENCE);
  pay_mana(ch, CENSURE_MANA);
  ch->char_specials.censure_wait = CENSURE_WAIT;
  provoke(ch, vict);
  if (saving_throw(ch, vict, SAVING_WILL, spell_save_dc(ch, GET_LEVEL(ch)), 0)) {
    act("You forbid $N to speak another spell, but $E pays no heed.", FALSE, ch, 0, vict, TO_CHAR);
    act("$n forbids you to speak another spell, but you pay no heed.", FALSE, ch, 0, vict, TO_VICT | TO_SLEEP);
    act("$n forbids $N to speak another spell, but $E pays no heed.", FALSE, ch, 0, vict, TO_NOTVICT);
    return;
  }
  vict->char_specials.censured = CENSURE_ROUNDS;
  act("You forbid $N to speak another spell, and the words die on $S lips!", FALSE, ch, 0, vict, TO_CHAR);
  act("$n forbids you to speak another spell, and the words die on your lips!", FALSE, ch, 0, vict, TO_VICT | TO_SLEEP);
  act("$n forbids $N to speak another spell, and the words die on $S lips!", FALSE, ch, 0, vict, TO_NOTVICT);
}

/* One heavy blow for the one ch marked, who has to be close to death. */
ACMD(do_verdict)
{
  struct char_data *vict;

  if (!knows_how(ch, POWER_VERDICT) || room_is_peaceful(ch) ||
      must_wait(ch, ch->char_specials.verdict_wait, "pass a verdict"))
    return;
  if (!(vict = marked_by(ch)) || !may_hinder(ch, vict))
    return;
  if (GET_HIT(vict) * 4 >= GET_MAX_HIT(vict)) {
    act("It is too soon to judge $N.  Wait until $E is below a quarter of $S health.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (!has_mana(ch, VERDICT_MANA))
    return;

  WAIT_STATE(ch, PULSE_VIOLENCE);
  pay_mana(ch, VERDICT_MANA);
  ch->char_specials.verdict_wait = VERDICT_ROUNDS;
  hit(ch, vict, SKILL_VERDICT);
}

/* Victim is dying, and is still in the room. Whoever marked it takes heart, and may
 * go straight on to the next enemy. */
void mark_dies(struct char_data *victim)
{
  struct char_data *ch, *next;

  for (ch = world[IN_ROOM(victim)].people; ch; ch = ch->next_in_room) {
    if (!has_marked(ch, victim))
      continue;
    ch->char_specials.mark = 0;
    if (DEAD(ch))
      continue;
    if (has_power(ch, POWER_SOLACE) && GET_LEVEL(victim) > GET_LEVEL(ch) - WORTHLESS_KILL_LEVELS)
      restore_health(ch, SOLACE_PERCENT, "Judgment is done, and there is solace in it.");
    if (!has_power(ch, POWER_RELENTLESS) || GET_POS(ch) < POS_FIGHTING)
      continue;
    for (next = world[IN_ROOM(ch)].people; next; next = next->next_in_room)
      if (next != victim && IS_NPC(next) && fights_group_of(next, ch) && !MOB_FLAGGED(next, MOB_NOKILL))
        break;
    if (!next)
      continue;
    set_mark(ch, next);
    ch->char_specials.relentless = TRUE;
    act("Your mark leaps to $N!", FALSE, ch, 0, next, TO_CHAR);
    act("The pale sign leaps to you!", FALSE, ch, 0, next, TO_VICT | TO_SLEEP);
    act("The pale sign leaps to $N!", FALSE, ch, 0, next, TO_NOTVICT);
  }
}

/* The free attacks of those whose mark has moved on. They wait for the next round, so
 * that one death is over before the next can begin. */
void relentless_strikes(void)
{
  struct char_data *ch, *next, *vict;

  for (ch = character_list; ch; ch = next) {
    next = ch->next;
    if (!ch->char_specials.relentless)
      continue;
    ch->char_specials.relentless = FALSE;
    if (DEAD(ch) || IN_ROOM(ch) == NOWHERE || GET_POS(ch) < POS_FIGHTING)
      continue;
    for (vict = world[IN_ROOM(ch)].people; vict; vict = vict->next_in_room)
      if (has_marked(ch, vict) && !DEAD(vict))
        break;
    if (!vict || !fights_group_of(vict, ch))
      continue;
    act("You turn on $N without a pause!", FALSE, ch, 0, vict, TO_CHAR);
    act("$n turns on you without a pause!", FALSE, ch, 0, vict, TO_VICT | TO_SLEEP);
    act("$n turns on $N without a pause!", FALSE, ch, 0, vict, TO_NOTVICT);
    hit(ch, vict, TYPE_UNDEFINED);
  }
}

/* ------------------------------------------------------------------------
 * Both of them
 * ------------------------------------------------------------------------ */

/* The extra damage of a blow that has landed. */
int hunter_blow_damage(struct char_data *ch, struct char_data *victim)
{
  int dam = 0;

  if (has_power(ch, POWER_UMBRAL_EDGE))
    dam += resisted_damage(victim, dice(1, UMBRAL_DIE), DAMAGE_DEATH);
  if (has_marked(ch, victim))
    dam += dice(has_power(ch, POWER_STRONG_MARK) ? 2 : 1, MARK_DIE) + GET_LEVEL(ch) / 10;
  return dam;
}

/* A round has gone by for ch. */
void end_hunter_rounds(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;

  if (s->shadowstep_wait)
    s->shadowstep_wait--;
  if (s->verdict_wait)
    s->verdict_wait--;
  if (s->censure_wait)
    s->censure_wait--;
  if (s->censured && --s->censured == 0)
    send_to_char(ch, "The words of your spells come back to you.\r\n");
  if (s->shroud_rounds && --s->shroud_rounds == 0)
    send_to_char(ch, "The shadows let go of you.\r\n");
  if (s->eclipse_rounds && --s->eclipse_rounds == 0) {
    send_to_char(ch, "The light comes back.\r\n");
    if (VALID_ROOM_RNUM(IN_ROOM(ch)) && GET_ROOM_VNUM(IN_ROOM(ch)) == s->eclipse_room)
      act("The light comes back.", FALSE, ch, 0, 0, TO_ROOM);
  }
}

/* End whatever of this still goes on, for someone who dies or remorts. */
void end_hunter(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;

  s->shadowstep_wait = s->shroud_rounds = s->eclipse_rounds = 0;
  s->verdict_wait = s->censure_wait = s->censured = 0;
  s->mark = 0;
  s->relentless = FALSE;
}

/* The lines that SCORE adds. */
void show_hunter_score(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;
  struct char_data *vict = s->mark ? find_char(s->mark) : NULL;

  if (vict && !DEAD(vict))
    score_line(ch, "Mark", "On %s", GET_NAME(vict));
  if (s->shroud_rounds)
    score_line(ch, "Shrouded", "%d more round%s", s->shroud_rounds, s->shroud_rounds == 1 ? "" : "s");
  if (s->eclipse_rounds)
    score_line(ch, "Eclipsing", "%d more round%s%s", s->eclipse_rounds, s->eclipse_rounds == 1 ? "" : "s",
      holds_eclipse(ch) ? "" : ", but not here");
  if (s->censured)
    score_line(ch, "Censured", "You can't cast spells for %d more round%s", s->censured,
      s->censured == 1 ? "" : "s");
}

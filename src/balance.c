/**
* @file balance.c
* The abilities of the two remort classes that stand between the two paths: the monk,
* who fights with bare hands, and the psion, who fights with thoughts. Both have a
* dark side and a light side, and using one after the other makes a third thing.
*
* darklight.c has what both get from their path, and hybrid.c the list of their powers
* and the time between two uses of the strongest. fight.c calls the functions here
* around a blow and at the end of a round, and spell_parser.c and magic.c around a
* spell.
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
#include "dg_scripts.h"
#include "race.h"
#include "hybrid.h"
#include "darklight.h"
#include "balance.h"

#define PALM_ROUNDS             2   /* One palm every this many rounds. */
#define DAZZLE_ROUNDS           2
#define DAZZLE_PENALTY          2
#define STILLNESS_ROUNDS        3
#define STILLNESS_CHANCE        25
#define STILL_POINT_ROUNDS      3

#define DARK_THOUGHT_DAMAGE     15  /* Percent */
#define LIGHT_THOUGHT_MANA      20
#define POWERS_TO_THIRD         2   /* On one side, before a change makes a third thought. */
#define CLEAR_MIND_ROUNDS       3
#define FORESIGHT_BONUS         2
#define PUPPET_MANA             30
#define PUPPET_ROUNDS           3
#define PUPPET_WAIT             10

/* ------------------------------------------------------------------------
 * The monk
 * ------------------------------------------------------------------------ */

/* The dice of a monk's bare hands. */
void open_hand_dice(int level, int *num, int *size)
{
  static const struct {
    int level, num, size;
  } hands[] = { { 40, 2, 8 }, { 33, 2, 7 }, { 25, 2, 6 }, { 18, 1, 10 }, { 10, 1, 8 }, { 0, 1, 6 } };
  int i = 0;

  while (hands[i].level > MAX(0, level))
    i++;
  *num = hands[i].num;
  *size = hands[i].size;
}

/* What a light palm takes off the attack rolls of the one it has struck. */
int dazzle_penalty(struct char_data *ch)
{
  return ch->char_specials.dazzled ? DAZZLE_PENALTY : 0;
}

/* Whether ch's stillness turns a blow aside that would have landed. */
bool stillness_turns_blow(struct char_data *ch)
{
  return ch->char_specials.stillness && GET_POS(ch) >= POS_FIGHTING &&
    rand_number(1, 100) <= STILLNESS_CHANCE;
}

/* Whether ch stands at the still point, where nothing touches them and they never miss. */
bool is_untouchable(struct char_data *ch)
{
  return ch->char_specials.still_point > 0;
}

/* Whether nothing can slow ch down. */
bool cant_be_slowed(struct char_data *ch)
{
  return race_is_unbound(ch) || has_power(ch, POWER_EMPTY_STEP);
}

/* A quiet heart lets go of one thing: poison, a curse or blindness. */
static void quiet_heart(struct char_data *ch)
{
  if (!has_power(ch, POWER_QUIET_HEART))
    return;
  if (cure_poison(ch))
    send_to_char(ch, "Your heart is quiet, and the poison in it is gone.\r\n");
  else if (affected_by_spell(ch, SPELL_CURSE)) {
    affect_from_char(ch, SPELL_CURSE);
    send_to_char(ch, "Your heart is quiet, and the curse finds nothing to hold on to.\r\n");
  } else if (affected_by_spell(ch, SPELL_BLINDNESS)) {
    affect_from_char(ch, SPELL_BLINDNESS);
    send_to_char(ch, "Your heart is quiet, and you can see again.\r\n");
  }
}

/* Ch has struck with one palm. After the other one, that makes a stillness. */
static void find_stillness(struct char_data *ch, int side)
{
  if (!has_power(ch, POWER_STILLNESS) || ch->char_specials.last_palm == SIDE_NONE ||
      ch->char_specials.last_palm == side) {
    ch->char_specials.last_palm = side;
    return;
  }
  /* The next one takes both palms again. */
  ch->char_specials.last_palm = SIDE_NONE;
  ch->char_specials.stillness = STILLNESS_ROUNDS;
  send_to_char(ch, "\tCBetween the dark and the light, you are still.\tn\r\n");
  act("$n is suddenly very still.", TRUE, ch, 0, 0, TO_ROOM);
  quiet_heart(ch);
}

/* palm dark [enemy], or palm light [enemy]. Neither ever misses. */
ACMD(do_palm)
{
  char word[MAX_INPUT_LENGTH], name[MAX_INPUT_LENGTH];
  struct char_data *vict;
  int side, mana = 8 + GET_LEVEL(ch) / 3, dam, before, healed;

  if (!has_power(ch, POWER_PALMS)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  two_arguments(argument, word, name);
  side = !*word ? SIDE_NONE : is_abbrev(word, "dark") ? SIDE_DARK : is_abbrev(word, "light") ? SIDE_LIGHT : SIDE_NONE;
  if (side == SIDE_NONE) {
    send_to_char(ch, "Strike with which palm, dark or light?\r\n");
    return;
  }
  if (room_is_peaceful(ch))
    return;
  if (ch->char_specials.palm_wait) {
    send_to_char(ch, "You can strike with a palm again in %d round%s.\r\n", ch->char_specials.palm_wait,
      ch->char_specials.palm_wait == 1 ? "" : "s");
    return;
  }
  if (!(vict = pick_victim(ch, name, "Strike")))
    return;
  if (GET_LEVEL(ch) < LVL_IMMORT && GET_MANA(ch) < mana) {
    send_to_char(ch, "You haven't the energy for that!\r\n");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);
  ch->char_specials.palm_wait = PALM_ROUNDS;
  if (GET_LEVEL(ch) < LVL_IMMORT)
    GET_MANA(ch) -= mana;
  find_stillness(ch, side);

  dam = MAX(1, dice(1 + GET_LEVEL(ch) / 12, 6) + damage_bonus(ch));
  if (side == SIDE_LIGHT) {
    vict->char_specials.dazzled = DAZZLE_ROUNDS;
    damage(ch, vict, IS_UNDEAD(vict) ? dam * 3 / 2 : dam, SKILL_LIGHT_PALM);
    return;
  }

  before = GET_HIT(vict);
  dam = damage(ch, vict, dam, SKILL_DARK_PALM);
  if (DEAD(ch))
    return;
  /* Half of the health that was there to take. */
  healed = (dam < 0 ? before : MAX(0, before - GET_HIT(vict))) / 2;
  healed = MIN(healed, GET_MAX_HIT(ch) - GET_HIT(ch));
  if (healed > 0) {
    GET_HIT(ch) += healed;
    update_pos(ch);
    send_to_char(ch, "%d hit point%s of it %s yours.\r\n", healed, healed == 1 ? "" : "s",
      healed == 1 ? "is" : "are");
  }
}

ACMD(do_stillpoint)
{
  if (IS_NPC(ch) || !timed_power_ready(ch, TIMED_STILL_POINT))
    return;

  WAIT_STATE(ch, PULSE_VIOLENCE);
  GET_LAST_POWER(ch, TIMED_STILL_POINT) = time(0);
  ch->char_specials.still_point = STILL_POINT_ROUNDS;
  send_to_char(ch, "\tCEverything stops, and you are the point it turns around.\tn\r\n");
  act("$n stands still, and the fight turns around $m.", FALSE, ch, 0, 0, TO_ROOM);
}

/* ------------------------------------------------------------------------
 * The psion
 * ------------------------------------------------------------------------ */

/* The mana for a mind thrust, or 0 for any other spell. */
int mind_mana(int spellnum, int level)
{
  return spellnum == SPELL_MIND_THRUST ? 5 + level / 3 : 0;
}

/* Whether what ch does next to an enemy is a third thought. */
static bool thinks_third_thought(struct char_data *ch)
{
  return ch->char_specials.third_thought || ch->char_specials.clear_mind;
}

/* The mana that a spell costs ch, given what it would cost anyone else. */
int thought_mana(struct char_data *ch, int spellnum, int mana)
{
  if (!has_power(ch, POWER_THOUGHTS))
    return mana;
  if (ch->char_specials.thought == SIDE_LIGHT ||
      (spell_info[spellnum].violent && thinks_third_thought(ch)))
    return mana - mana * LIGHT_THOUGHT_MANA / 100;
  return mana;
}

/* The damage of a spell of ch's, with what a dark thought adds. */
int thought_damage(struct char_data *ch, int spellnum, int dam)
{
  if (has_power(ch, POWER_THOUGHTS) && spell_info[spellnum].violent &&
      (ch->char_specials.thought == SIDE_DARK || ch->char_specials.sure_thought))
    return dam + dam * DARK_THOUGHT_DAMAGE / 100;
  return dam;
}

/* Ch turns their mind on an enemy. Against a third thought there is no saving throw,
 * which mag_savingthrow() sees to. */
static void begin_attack_of_mind(struct char_data *ch)
{
  ch->char_specials.sure_thought = has_power(ch, POWER_THIRD_THOUGHT) && thinks_third_thought(ch);
}

/* That is over, and it worked unless used is FALSE. A third thought takes some powers
 * on one side before there can be another. */
static void end_attack_of_mind(struct char_data *ch, bool used)
{
  bool sure = ch->char_specials.sure_thought;

  ch->char_specials.sure_thought = FALSE;
  if (!used || !has_power(ch, POWER_THIRD_THOUGHT) || ch->char_specials.clear_mind)
    return;
  if (sure) {
    ch->char_specials.third_thought = FALSE;
    ch->char_specials.same_side = 0;
  } else if (ch->char_specials.thought != SIDE_NONE && ch->char_specials.same_side < POWERS_TO_THIRD &&
      ++ch->char_specials.same_side == POWERS_TO_THIRD)
    send_to_char(ch, "You have thought this way for long enough.  Turn to the other side for a third thought.\r\n");
}

void begin_psion_spell(struct char_data *ch, int spellnum)
{
  if (IS_PSION(ch) && spell_info[spellnum].violent)
    begin_attack_of_mind(ch);
}

void end_psion_spell(struct char_data *ch, int spellnum, bool cast)
{
  if (IS_PSION(ch) && spell_info[spellnum].violent)
    end_attack_of_mind(ch, cast && !DEAD(ch));
}

/* thought dark, or thought light. This takes no time. */
ACMD(do_thought)
{
  static const char *sides[] = { "none", "dark", "light" };
  char word[MAX_INPUT_LENGTH];
  int side;

  if (!has_power(ch, POWER_THOUGHTS)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  one_argument(argument, word);
  side = !*word ? SIDE_NONE : is_abbrev(word, "dark") ? SIDE_DARK : is_abbrev(word, "light") ? SIDE_LIGHT : SIDE_NONE;
  if (side == SIDE_NONE) {
    send_to_char(ch, "Lean toward which thought, dark or light?\r\n");
    return;
  }
  if (side == ch->char_specials.thought) {
    send_to_char(ch, "Your thoughts are %s already.\r\n", sides[side]);
    return;
  }

  ch->char_specials.thought = side;
  if (side == SIDE_DARK)
    send_to_char(ch, "You let a dark thought in.  Your powers do 15%% more damage.\r\n");
  else
    send_to_char(ch, "You let a light thought in.  Your powers cost 20%% less mana.\r\n");
  if (has_power(ch, POWER_THIRD_THOUGHT) && ch->char_specials.same_side >= POWERS_TO_THIRD) {
    ch->char_specials.third_thought = TRUE;
    send_to_char(ch, "\tCBetween the two there is a third thought, and nobody can resist it.\tn\r\n");
  }
  ch->char_specials.same_side = 0;
}

/* What the foresight of a psion nearby adds to ch's attack rolls and Reflex saves. */
int foresight_bonus(struct char_data *ch)
{
  return power_nearby(ch, POWER_FORESIGHT) ? FORESIGHT_BONUS : 0;
}

/* Someone else for vict to attack: another monster that fights ch or ch's group. */
static struct char_data *pick_puppet_target(struct char_data *ch, struct char_data *vict)
{
  struct char_data *tch;

  for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
    if (tch != vict && IS_NPC(tch) && !DEAD(tch) && fights_group_of(tch, ch) && !MOB_FLAGGED(tch, MOB_NOKILL))
      return tch;
  return NULL;
}

/* Turn one monster against its own side. */
ACMD(do_puppet)
{
  struct char_data *vict, *other;
  bool resisted;

  if (!has_power(ch, POWER_PUPPET)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (room_is_peaceful(ch))
    return;
  if (ch->char_specials.puppet_wait) {
    send_to_char(ch, "You can pull at someone's strings again in %d round%s.\r\n", ch->char_specials.puppet_wait,
      ch->char_specials.puppet_wait == 1 ? "" : "s");
    return;
  }
  if (!(vict = pick_victim(ch, argument, "Make a puppet of")))
    return;
  if (!IS_NPC(vict) || MOB_FLAGGED(vict, MOB_NOCHARM) || is_player_pet(vict)) {
    act("There are no strings on $N to pull.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (GET_POS(vict) <= POS_SLEEPING) {
    act("$N is in no state to fight for you.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (vict->char_specials.puppet_rounds) {
    act("$N is a puppet already.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (!(other = pick_puppet_target(ch, vict))) {
    act("There is no other enemy here for $N to turn on.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }
  if (GET_LEVEL(ch) < LVL_IMMORT && GET_MANA(ch) < PUPPET_MANA) {
    send_to_char(ch, "You haven't the energy for that!\r\n");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);
  if (GET_LEVEL(ch) < LVL_IMMORT)
    GET_MANA(ch) -= PUPPET_MANA;
  ch->char_specials.puppet_wait = PUPPET_WAIT;
  begin_attack_of_mind(ch);
  resisted = mag_savingthrow(ch, vict, SAVING_WILL, GET_LEVEL(ch));
  end_attack_of_mind(ch, TRUE);
  if (resisted) {
    act("$N feels you pull, and pulls back.", FALSE, ch, 0, vict, TO_CHAR);
    act("$n stares at $N, who shakes $S head.", FALSE, ch, 0, vict, TO_NOTVICT);
    if (!FIGHTING(vict))
      set_fighting(vict, ch);
    return;
  }

  vict->char_specials.puppet_rounds = PUPPET_ROUNDS;
  vict->char_specials.puppet_of = char_script_id(ch);
  act("You find the strings, and $N turns on $S own side!", FALSE, ch, 0, vict, TO_CHAR);
  act("Your arms are not your own any more.", FALSE, ch, 0, vict, TO_VICT | TO_SLEEP);
  act("$N jerks upright, and turns on $S own side!", FALSE, ch, 0, vict, TO_NOTVICT);
  draw_attack(vict, other);
}

/* Ch stops being a puppet, and goes for whoever held the strings. */
static void cut_strings(struct char_data *ch)
{
  struct char_data *psion = find_char(ch->char_specials.puppet_of);

  ch->char_specials.puppet_rounds = 0;
  ch->char_specials.puppet_of = 0;
  if (DEAD(ch) || !VALID_ROOM_RNUM(IN_ROOM(ch)) || GET_POS(ch) <= POS_STUNNED)
    return;
  act("$n shudders, and is $mself again.", TRUE, ch, 0, 0, TO_ROOM);
  if (FIGHTING(ch) && IS_NPC(FIGHTING(ch)))
    stop_fighting(ch);
  if (!FIGHTING(ch) && psion && !DEAD(psion) && IN_ROOM(psion) == IN_ROOM(ch) && GET_POS(ch) > POS_SLEEPING &&
      !ROOM_FLAGGED(IN_ROOM(ch), ROOM_PEACEFUL))
    set_fighting(ch, psion);
}

ACMD(do_clearmind)
{
  if (IS_NPC(ch) || !timed_power_ready(ch, TIMED_CLEAR_MIND))
    return;

  GET_LAST_POWER(ch, TIMED_CLEAR_MIND) = time(0);
  ch->char_specials.clear_mind = CLEAR_MIND_ROUNDS;
  send_to_char(ch, "\tCThere is no dark and no light.  There is only what you think.\tn\r\n");
  act("$n's face goes perfectly calm.", TRUE, ch, 0, 0, TO_ROOM);
}

/* ------------------------------------------------------------------------
 * Both of them
 * ------------------------------------------------------------------------ */

/* A round has gone by for ch. */
void end_balance_rounds(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;

  if (s->palm_wait)
    s->palm_wait--;
  if (s->dazzled)
    s->dazzled--;
  if (s->puppet_wait)
    s->puppet_wait--;
  if (s->stillness && --s->stillness == 0)
    send_to_char(ch, "Your stillness passes.\r\n");
  if (s->still_point && --s->still_point == 0)
    send_to_char(ch, "Everything starts to move again, and so do you.\r\n");
  if (s->clear_mind && --s->clear_mind == 0)
    send_to_char(ch, "Your mind fills up again.\r\n");
  if (s->puppet_rounds && --s->puppet_rounds == 0)
    cut_strings(ch);
}

/* End whatever of this still goes on, for someone who dies or remorts. */
void end_balance(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;

  s->palm_wait = s->last_palm = s->stillness = s->still_point = s->dazzled = 0;
  s->thought = s->same_side = s->clear_mind = s->puppet_wait = s->puppet_rounds = 0;
  s->puppet_of = 0;
  s->third_thought = s->sure_thought = FALSE;
}

/* The lines that SCORE adds. */
void show_balance_score(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;
  int num, size;

  if (IS_MONK(ch)) {
    open_hand_dice(GET_LEVEL(ch), &num, &size);
    score_line(ch, "Open hand", "%dd%d", num, size);
  }
  if (has_power(ch, POWER_STILLNESS) && s->last_palm != SIDE_NONE)
    score_line(ch, "Stillness", "Comes with your next %s palm", s->last_palm == SIDE_DARK ? "light" : "dark");
  if (s->stillness)
    score_line(ch, "Still", "%d more round%s", s->stillness, s->stillness == 1 ? "" : "s");
  if (s->still_point)
    score_line(ch, "Still point", "%d more round%s", s->still_point, s->still_point == 1 ? "" : "s");
  if (has_power(ch, POWER_THOUGHTS))
    score_line(ch, "Thought", "%s%s", s->thought == SIDE_DARK ? "Dark, 15% more damage" :
      s->thought == SIDE_LIGHT ? "Light, 20% less mana" : "Neither dark nor light.  Type 'thought dark'",
      s->clear_mind || !has_power(ch, POWER_THIRD_THOUGHT) ? "" :
      s->third_thought ? ", and a third thought is ready" :
      s->same_side >= POWERS_TO_THIRD ? ".  Turn for a third thought" : "");
  if (s->clear_mind)
    score_line(ch, "Clear mind", "%d more round%s", s->clear_mind, s->clear_mind == 1 ? "" : "s");
}

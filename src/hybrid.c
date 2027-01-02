/**************************************************************************
*  File: hybrid.c                                          Part of tbaMUD *
*  Usage: The abilities that only the hybrid classes have.                *
*                                                                         *
*  All rights reserved.  See license for complete information.            *
*                                                                         *
*  Copyright (C) 1993, 94 by the Trustees of the Johns Hopkins University *
*  CircleMUD is based on DikuMUD, Copyright (C) 1990, 1991.               *
**************************************************************************/

/* What the hybrids share with other classes is where those have it. Here are the
 * spellblade's imbued weapon, the runeguard's runes, the paladin's holy powers and
 * the theurge's mix of two kinds of magic. fight.c, magic.c and spell_parser.c
 * call these where a blow lands or a spell is cast. */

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
#include "hybrid.h"
#include "race.h"
#include "balance.h"

/* The states of char_specials.twincast. */
#define TWINCAST_READY         1  /* The next spell takes no time. */
#define TWINCAST_WANTS_DIVINE  2  /* An arcane spell was cast ... */
#define TWINCAST_WANTS_ARCANE  3  /* ... or a divine one. */

/* Rounds that confluence lasts. The round in which the spell was cast ends first. */
#define CONFLUENCE_ROUNDS  (2 + 1)
#define CONFLUENCE_DAMAGE  35  /* Percent */

#define DISCHARGE_ROUNDS   3
#define AEGIS_ROUNDS       3
#define RADIANCE_DIE       4
#define ELEMENT_CHANCE     10  /* Percent, for ice to slow and lightning to daze. */
#define SEALING_CHANCE     12

/* ------------------------------------------------------------------------
 * Powers in general
 * ------------------------------------------------------------------------ */

static const struct {
  int chclass, level;
  const char *name;
  const char *gained;  /* What ch reads on reaching the level. */
} powers[NUM_CLASS_POWERS] = {
  { CLASS_SPELLBLADE, 20, "fourth imbued hit", "Your imbued weapon now holds a fourth hit." },
  { CLASS_SPELLBLADE, 40, "fifth imbued hit", "Your imbued weapon now holds a fifth hit." },
  { CLASS_SPELLBLADE, 46, "twin imbue", "You can now imbue your weapon with two elements at once.  See HELP IMBUE." },
  { CLASS_RUNEGUARD, 20, "stronger warding", "Your rune of warding grows stronger." },
  { CLASS_RUNEGUARD, 26, "two runes at once", "You can now carry two runes at once." },
  { CLASS_RUNEGUARD, 40, "strongest warding", "Your rune of warding grows stronger still." },
  { CLASS_RUNEGUARD, 45, "three runes at once", "You can now carry three runes at once." },
  { CLASS_RUNEGUARD, 48, "last rune", "You carve one last rune over your heart.  See HELP LAST-RUNE." },
  { CLASS_PALADIN, 3, "lay on hands", "You can now lay on hands.  See HELP LAY." },
  { CLASS_PALADIN, 17, "aura of resolve", "Your resolve now gives your group +2 to saving throws." },
  { CLASS_PALADIN, 35, "radiance", "Every blow you land now burns with holy light." },
  { CLASS_PALADIN, 40, "stronger aura", "Your resolve now gives your group +3 to saving throws." },
  { CLASS_PALADIN, 46, "aegis", "You can now be the aegis of a friend.  See HELP AEGIS." },
  { CLASS_THEURGE, 10, "confluence", "Your two kinds of magic begin to feed each other.  See HELP CONFLUENCE." },
  { CLASS_THEURGE, 45, "twincast", "You can now cast two spells in one round.  See HELP TWINCAST." },
  { CLASS_REAVER, 1, "siphon", "Your blows drink in the life they spill." },
  { CLASS_REAVER, 9, "blood price", "You can now pay for harder blows in blood.  See HELP BLOODPRICE." },
  { CLASS_REAVER, 16, "harrow", "You can now tear the life out of an enemy.  See HELP HARROW." },
  { CLASS_REAVER, 25, "stronger siphon", "Your siphon now heals you for 12% of the damage you do." },
  { CLASS_REAVER, 40, "strongest siphon", "Your siphon now heals you for 15% of the damage you do, and harrow for all of it." },
  { CLASS_REAVER, 45, "glut", "You can now gorge yourself on a fight.  See HELP GLUT." },
  { CLASS_GRAVEWARDEN, 1, "hallow", "You can make the ground holy.  See HELP HALLOW." },
  { CLASS_GRAVEWARDEN, 12, "last rites", "A kill on ground you have hallowed now heals your whole group." },
  { CLASS_GRAVEWARDEN, 25, "stand vigil", "You can now draw every enemy to yourself.  See HELP VIGIL." },
  { CLASS_GRAVEWARDEN, 35, "stronger last rites", "Your last rites now heal your group for 20%." },
  { CLASS_GRAVEWARDEN, 40, "sanctum", "Ground you have hallowed now shelters your group." },
  { CLASS_GRAVEWARDEN, 45, "final rest", "Ground you have hallowed now lays lesser undead to rest at once." },
  { CLASS_NIGHTBLADE, 5, "shadowstep", "You can now step through the shadows of a fight.  See HELP SHADOWSTEP." },
  { CLASS_NIGHTBLADE, 15, "shroud", "You can now wrap yourself in shadow.  See HELP SHROUD." },
  { CLASS_NIGHTBLADE, 25, "umbral edge", "Every blow you land now carries the cold of the grave." },
  { CLASS_NIGHTBLADE, 40, "faster shadowstep", "You can now shadowstep every 3 rounds." },
  { CLASS_NIGHTBLADE, 45, "eclipse", "You can now put out every light in a room.  See HELP ECLIPSE." },
  { CLASS_INQUISITOR, 1, "mark", "You can mark an enemy for judgment.  See HELP MARK." },
  { CLASS_INQUISITOR, 10, "reveal", "You can now lay bare whatever hides.  See HELP REVEAL." },
  { CLASS_INQUISITOR, 10, "solace", "The death of an enemy you have marked now heals you." },
  { CLASS_INQUISITOR, 22, "censure", "You can now forbid the one you marked to cast spells.  See HELP CENSURE." },
  { CLASS_INQUISITOR, 32, "verdict", "You can now pass judgment on the one you marked.  See HELP VERDICT." },
  { CLASS_INQUISITOR, 40, "stronger mark", "Your mark now burns twice as hot." },
  { CLASS_INQUISITOR, 45, "relentless", "When an enemy you marked dies, your mark now moves on to the next." },
  { CLASS_WARLOCK, 8, "bargain", "You can now pay for spells with your health.  See HELP BARGAIN." },
  { CLASS_WARLOCK, 20, "pact", "The darklight offers you a pact.  Type 'pact' to hear it." },
  { CLASS_WARLOCK, 30, "deeper darkfire", "Your darkfire now heals you for 15% of its damage." },
  { CLASS_WARLOCK, 35, "debt", "You can now lay a debt on an enemy.  See HELP DEBT." },
  { CLASS_WARLOCK, 47, "last bargain", "You have one last thing to offer the darklight.  See HELP LAST-BARGAIN." },
  { CLASS_DAWNCALLER, 20, "daybreak", "Every fifth spell you cast in a fight now brings the dawn.  See HELP DAYBREAK." },
  { CLASS_DAWNCALLER, 35, "high noon", "You can now put the sun right overhead.  See HELP NOON." },
  { CLASS_DAWNCALLER, 47, "morning comes", "You can now call a friend back from death.  See HELP MORNING." },
  { CLASS_MONK, 1, "open hand", "Your bare hands are weapons, and grow with you.  See HELP OPEN-HAND." },
  { CLASS_MONK, 5, "dark palm and light palm", "You can now strike with a dark palm and a light palm.  See HELP PALM." },
  { CLASS_MONK, 15, "stillness", "One palm after the other now makes you still.  See HELP STILLNESS." },
  { CLASS_MONK, 22, "empty step", "Nothing can slow you or bash you down any more." },
  { CLASS_MONK, 30, "quiet heart", "Your stillness now also ends a poison, a curse or a blindness." },
  { CLASS_MONK, 47, "still point", "You can now be the point that a fight turns around.  See HELP STILLPOINT." },
  { CLASS_PSION, 5, "dark thought and light thought", "You can now lean toward a dark or a light thought.  See HELP THOUGHT." },
  { CLASS_PSION, 20, "third thought", "Turning from one thought to the other now makes a third.  See HELP THIRD-THOUGHT." },
  { CLASS_PSION, 28, "foresight", "You now see blows coming, and tell your group: +2 to attack rolls and Reflex saves." },
  { CLASS_PSION, 36, "puppet", "You can now turn a monster against its own side.  See HELP PUPPET." },
  { CLASS_PSION, 47, "clear mind", "You can now clear your mind.  See HELP CLEARMIND." }
};

bool has_power(struct char_data *ch, int power)
{
  return !IS_NPC(ch) && GET_CLASS(ch) == powers[power].chclass && GET_LEVEL(ch) >= powers[power].level;
}

/* Tell ch about the powers that come with the given level. */
void announce_class_powers(struct char_data *ch, int level)
{
  int i;

  for (i = 0; i < NUM_CLASS_POWERS; i++)
    if (GET_CLASS(ch) == powers[i].chclass && level == powers[i].level)
      send_to_char(ch, "%s\r\n", powers[i].gained);
}

/* Add ch's powers to the list that a guildmaster shows. Returns the new length, or
 * size if it did not all fit. */
size_t list_class_powers(struct char_data *ch, char *buf, size_t len, size_t size)
{
  int i, ret;
  bool found = FALSE;

  for (i = 0; i < NUM_CLASS_POWERS && len < size; i++) {
    if (!has_power(ch, i))
      continue;
    ret = snprintf(buf + len, size - len, "%s%s\r\n",
      found ? "" : "\r\nYour class also gives you these powers, with nothing to learn:\r\n", powers[i].name);
    if (ret < 0 || len + ret >= size)
      return size;
    len += ret;
    found = TRUE;
  }
  return len;
}

static const struct {
  int power;
  int wait;  /* Seconds between two uses. */
  const char *name;
} timed_powers[NUM_TIMED_POWERS] = {
  { POWER_LAY_ON_HANDS, 5 * 60, "lay on hands" },
  { POWER_AEGIS, 5 * 60, "aegis" },
  { POWER_TWINCAST, 3 * 60, "twincast" },
  { POWER_LAST_RUNE, 30 * 60, "last rune" },
  { POWER_GLUT, 5 * 60, "glut" },
  { POWER_VIGIL, 3 * 60, "stand vigil" },
  { POWER_SHROUD, 2 * 60, "shroud" },
  { POWER_ECLIPSE, 5 * 60, "eclipse" },
  { POWER_LAST_BARGAIN, 30 * 60, "last bargain" },
  { POWER_HIGH_NOON, 5 * 60, "high noon" },
  { POWER_MORNING, 60 * 60, "morning comes" },
  { POWER_STILL_POINT, 10 * 60, "still point" },
  { POWER_CLEAR_MIND, 10 * 60, "clear mind" }
};

/* The seconds until ch can use a TIMED_ power again, or 0. */
int timed_power_wait(struct char_data *ch, int timed)
{
  time_t last = GET_LAST_POWER(ch, timed), ready = last + timed_powers[timed].wait, now = time(0);

  return last && ready > now ? (int) (ready - now) : 0;
}

/* Whether ch has a TIMED_ power and can use it now. Tells ch if not. */
bool timed_power_ready(struct char_data *ch, int timed)
{
  int wait;

  if (!has_power(ch, timed_powers[timed].power)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return FALSE;
  }
  if ((wait = timed_power_wait(ch, timed)) > 0) {
    send_to_char(ch, "You can use %s again in %d second%s.\r\n", timed_powers[timed].name,
      wait, wait == 1 ? "" : "s");
    return FALSE;
  }
  return TRUE;
}

/* The member of ch's group in the same room, or ch, who has a power. */
struct char_data *power_nearby(struct char_data *ch, int power)
{
  struct iterator_data iterator;
  struct char_data *tch, *found = NULL;

  if (has_power(ch, power))
    return ch;
  if (!GROUP(ch) || !GROUP(ch)->members || !GROUP(ch)->members->iSize)
    return NULL;

  for (tch = (struct char_data *) merge_iterator(&iterator, GROUP(ch)->members); tch && !found;
      tch = next_in_list(&iterator))
    if (IN_ROOM(tch) == IN_ROOM(ch) && !DEAD(tch) && has_power(tch, power))
      found = tch;
  remove_iterator(&iterator);
  return found;
}

/* A round has gone by for ch. */
void end_hybrid_rounds(struct char_data *ch)
{
  struct char_special_data *s = &ch->char_specials;

  if (s->discharge_wait)
    s->discharge_wait--;
  if (s->after_arcane)
    s->after_arcane--;
  if (s->after_divine)
    s->after_divine--;
  if (s->aegis_rounds && --s->aegis_rounds == 0)
    send_to_char(ch, "The aegis over you fades.\r\n");
}

static const char *element_names[] = { "fire", "ice", "lightning" };
#define NUM_ELEMENTS  3

/* The lines that SCORE adds for a hybrid. */
void show_hybrid_score(struct char_data *ch)
{
  char buf[MAX_INPUT_LENGTH] = "", name[32];
  int i;

  if (ch->char_specials.imbued_hits) {
    for (i = 0; i < NUM_ELEMENTS; i++)
      if (ch->char_specials.imbued & (1 << i))
        snprintf(buf + strlen(buf), sizeof(buf) - strlen(buf), "%s%s", *buf ? " and " : "", element_names[i]);
    score_line(ch, "Weapon", "Holds %d hit%s of %s", ch->char_specials.imbued_hits,
      ch->char_specials.imbued_hits == 1 ? "" : "s", buf);
  }
  if (ch->char_specials.holy_strike)
    score_line(ch, "Holy strike", "Comes with your next blow");
  if (ch->char_specials.twincast)
    score_line(ch, "Twin spells", "You are ready to cast two spells at once");

  for (i = 0; i < NUM_TIMED_POWERS; i++)
    if (has_power(ch, timed_powers[i].power)) {
      strlcpy(name, timed_powers[i].name, sizeof(name));
      score_ready(ch, CAP(name), timed_power_wait(ch, i));
    }
}

/* ------------------------------------------------------------------------
 * Casting
 * ------------------------------------------------------------------------ */

/* The mana for a spell of the hybrids that grows with the level, or 0 for any other
 * spell. The rune of warding costs what shield_mana() says, which is the same as
 * the other runes. */
int hybrid_spell_mana(int spellnum, int level)
{
  switch (spellnum) {
  case SPELL_IMBUE_FIRE:
  case SPELL_IMBUE_ICE:
  case SPELL_IMBUE_LIGHTNING:
  case SPELL_HOLY_STRIKE:
    return 5 + level / 2;
  case SPELL_RUNE_SPITE:
  case SPELL_RUNE_HAVEN:
  case SPELL_RUNE_SEALING:
    return 10 + level;
  }
  return 0;
}

static struct obj_data *weapon_of(struct char_data *ch)
{
  struct obj_data *weapon = GET_EQ(ch, WEAR_WIELD);

  return weapon && GET_OBJ_TYPE(weapon) == ITEM_WEAPON ? weapon : NULL;
}

/* Whether a spell can do nothing right now, so that it should not cost anything.
 * Tells ch why. */
bool hybrid_spell_fails(struct char_data *ch, struct char_data *victim, int spellnum)
{
  switch (spellnum) {
  case SPELL_IMBUE_FIRE:
  case SPELL_IMBUE_ICE:
  case SPELL_IMBUE_LIGHTNING:
    if (!weapon_of(ch)) {
      send_to_char(ch, "You need a weapon to imbue.\r\n");
      return TRUE;
    }
    if (GET_EQ(ch, WEAR_SHIELD)) {
      send_to_char(ch, "You can't imbue a weapon while you use a shield.\r\n");
      return TRUE;
    }
    return FALSE;

  case SPELL_RUNE_WARDING:
  case SPELL_RUNE_SPITE:
  case SPELL_RUNE_HAVEN:
  case SPELL_RUNE_SEALING:
    if (!GET_EQ(ch, WEAR_SHIELD)) {
      send_to_char(ch, "You need a shield to carve a rune into.\r\n");
      return TRUE;
    }
    return FALSE;

  case SPELL_HOLY_STRIKE:
    if (IS_EVIL(ch)) {
      send_to_char(ch, "Nothing holy answers someone as evil as you.\r\n");
      return TRUE;
    }
    if (ch->char_specials.holy_strike) {
      send_to_char(ch, "Your next blow is already a holy strike.\r\n");
      return TRUE;
    }
    return FALSE;

  case SPELL_MANABURN:
    if (victim && GET_MANA(victim) <= 0) {
      act("$N has no mana left to burn.", FALSE, ch, 0, victim, TO_CHAR);
      return TRUE;
    }
    return FALSE;
  }
  return FALSE;
}

/* The hits that an imbued weapon holds. */
int imbued_hits(int level)
{
  return level >= powers[POWER_FIVE_IMBUED_HITS].level ? 5 :
    level >= powers[POWER_FOUR_IMBUED_HITS].level ? 4 : 3;
}

static void imbue_weapon(struct char_data *ch, int element, int level)
{
  static const struct {
    const char *to_char, *to_room;
  } messages[NUM_ELEMENTS] = {
    { "Fire runs along $p and waits.", "Fire runs along $n's $o and waits." },
    { "Frost creeps along $p and waits.", "Frost creeps along $n's $o and waits." },
    { "Lightning coils around $p and waits.", "Lightning coils around $n's $o and waits." }
  };

  ch->char_specials.imbued = 1 << element;
  ch->char_specials.imbued_hits = imbued_hits(level);
  act(messages[element].to_char, FALSE, ch, GET_EQ(ch, WEAR_WIELD), 0, TO_CHAR);
  act(messages[element].to_room, TRUE, ch, GET_EQ(ch, WEAR_WIELD), 0, TO_ROOM);
}

/* ------------------------------------------------------------------------
 * The runeguard's runes. Each is an affect, which is saved with the player. The rune
 * of warding is also one of the shields in magic.c, which has its hit points.
 * ------------------------------------------------------------------------ */

bool is_rune(int spellnum)
{
  return spellnum >= SPELL_RUNE_WARDING && spellnum <= SPELL_RUNE_SEALING;
}

void remove_runes(struct char_data *ch)
{
  int spellnum;

  for (spellnum = SPELL_RUNE_WARDING; spellnum <= SPELL_RUNE_SEALING; spellnum++)
    affect_from_char(ch, spellnum);
}

/* The RUNE_BIT_ of each rune that works. None does without a shield. */
int active_runes(struct char_data *ch)
{
  struct affected_type *af;
  int runes = 0;

  if (IS_NPC(ch) || !GET_EQ(ch, WEAR_SHIELD))
    return 0;

  for (af = ch->affected; af; af = af->next)
    if (is_rune(af->spell))
      runes |= 1 << (af->spell - SPELL_RUNE_WARDING);
  return runes;
}

/* How many runes ch can carry at once. */
int rune_limit(struct char_data *ch)
{
  return has_power(ch, POWER_THREE_RUNES) ? 3 : has_power(ch, POWER_TWO_RUNES) ? 2 : 1;
}

/* What a rune of warding absorbs, as a percentage of its mana. */
int warding_percent(int level)
{
  return level >= powers[POWER_STRONGEST_WARDING].level ? 150 :
    level >= powers[POWER_STRONG_WARDING].level ? 125 : 100;
}

static void carve_rune(struct char_data *ch, int spellnum, int level)
{
  static const char *to_char[] = { NULL,
    "You carve a rune of spite, and its edges glint.",
    "You carve a rune of haven, and the air around you grows calm.",
    "You carve a rune of sealing, and cold settles into its lines." };
  struct affected_type af, *old, *last;
  int count;

  /* The same rune starts over. Above the limit, the oldest one makes room: new
   * affects go to the front of the list. */
  affect_from_char(ch, spellnum);
  for (count = 0, last = NULL, old = ch->affected; old; old = old->next)
    if (is_rune(old->spell)) {
      count++;
      last = old;
    }
  if (count >= rune_limit(ch) && last) {
    send_to_char(ch, "Your %s fades to make room.\r\n", skill_name(last->spell));
    affect_remove(ch, last);
  }

  act("$n carves a glowing rune into $p.", TRUE, ch, GET_EQ(ch, WEAR_SHIELD), 0, TO_ROOM);
  if (spellnum == SPELL_RUNE_WARDING) {
    mag_affects(level, ch, ch, spellnum, SAVING_NONE);
    return;
  }

  /* Any other shield makes way for a rune. */
  while ((old = shield_affect(ch)) && !is_rune(old->spell))
    affect_remove(ch, old);
  new_affect(&af);
  af.spell = spellnum;
  af.duration = 8;
  affect_to_char(ch, &af);
  send_to_char(ch, "%s\r\n", to_char[spellnum - SPELL_RUNE_WARDING]);
}

/* Attacker has landed a blow on victim, whose runes answer it. This may kill the
 * attacker. */
void answer_with_runes(struct char_data *victim, struct char_data *attacker)
{
  int runes = active_runes(victim);

  if ((runes & RUNE_BIT_SEALING) && !cant_be_slowed(attacker) && rand_number(1, 100) <= SEALING_CHANCE) {
    act("Your rune of sealing slows $N down!", FALSE, victim, 0, attacker, TO_CHAR);
    act("A cold rune on $n's shield slows you down!", FALSE, victim, 0, attacker, TO_VICT | TO_SLEEP);
    act("A cold rune on $n's shield slows $N down!", FALSE, victim, 0, attacker, TO_NOTVICT);
    attacker->char_specials.slowed = SLOWED_ROUNDS;
  }
  if (runes & RUNE_BIT_SPITE)
    damage(victim, attacker, dice(1, 4) + GET_LEVEL(victim) / 10, SPELL_RUNE_SPITE);
}

/* Whether a rune of haven protects ch: their own, or that of someone in their group
 * who is here. */
bool in_haven(struct char_data *ch)
{
  struct iterator_data iterator;
  struct char_data *tch;
  bool found = FALSE;

  if (active_runes(ch) & RUNE_BIT_HAVEN)
    return TRUE;
  if (!GROUP(ch) || !GROUP(ch)->members || !GROUP(ch)->members->iSize)
    return FALSE;

  for (tch = (struct char_data *) merge_iterator(&iterator, GROUP(ch)->members); tch && !found;
      tch = next_in_list(&iterator))
    if (IN_ROOM(tch) == IN_ROOM(ch) && !DEAD(tch) && (active_runes(tch) & RUNE_BIT_HAVEN))
      found = TRUE;
  remove_iterator(&iterator);
  return found;
}

/* Called before ch loses dam hit points. TRUE if the last rune keeps them up with 1
 * hit point, which uses it up for a while. */
bool last_rune_holds(struct char_data *ch, int dam)
{
  if (!has_power(ch, POWER_LAST_RUNE) || GET_HIT(ch) < 1 || GET_HIT(ch) - dam >= 1 ||
      timed_power_wait(ch, TIMED_LAST_RUNE) > 0)
    return FALSE;

  GET_LAST_POWER(ch, TIMED_LAST_RUNE) = time(0);
  return TRUE;
}

/* Whether ch has learned a spell of the hybrids, in this life or an earlier one. A
 * scroll is not enough. */
bool has_hybrid_spell(struct char_data *ch, int spellnum)
{
  return !IS_NPC(ch) && knows_spell(ch, spellnum);
}

/* Whether tch is an enemy that fights ch or ch's group. */
bool fights_group_of(struct char_data *tch, struct char_data *ch)
{
  struct char_data *target = FIGHTING(tch);

  if (tch == ch || DEAD(tch) || !target || (GROUP(ch) && GROUP(tch) == GROUP(ch)))
    return FALSE;
  return target == ch || (GROUP(ch) && GROUP(target) == GROUP(ch));
}

/* The most enemies that shatter reaches. */
#define MAX_SHATTERED  50

/* Break every rune at once, over every enemy that fights the group. */
ACMD(do_shatter)
{
  struct char_data *tch, *enemies[MAX_SHATTERED];
  room_rnum room = IN_ROOM(ch);
  int i, bit, count = 0, num = 0, runes = active_runes(ch);

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_SHATTER)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  for (bit = RUNE_BIT_WARDING; bit <= RUNE_BIT_SEALING; bit <<= 1)
    if (runes & bit)
      num++;
  if (!num) {
    send_to_char(ch, "You have no rune to shatter.\r\n");
    return;
  }
  for (tch = world[room].people; tch && count < MAX_SHATTERED; tch = tch->next_in_room)
    if (fights_group_of(tch, ch))
      enemies[count++] = tch;
  if (!count) {
    send_to_char(ch, "Nobody here is fighting you or your group.\r\n");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);
  /* 101% is a complete failure, but leaves the runes whole. */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_SHATTER)) {
    send_to_char(ch, "You strike your shield, but the runes hold together.\r\n");
    return;
  }

  remove_runes(ch);
  send_to_char(ch, "You strike your shield, and your runes burst!\r\n");
  act("$n strikes $s shield, and its runes burst!", FALSE, ch, 0, 0, TO_ROOM);

  begin_rescue_action();
  for (i = 0; i < count; i++) {
    /* A script or a death can change who is still here. */
    for (bit = 0; bit < num; bit++)
      if (!DEAD(ch) && IN_ROOM(ch) == room && !DEAD(enemies[i]) && IN_ROOM(enemies[i]) == room)
        damage(ch, enemies[i], dice(3, 6) + GET_LEVEL(ch) / 2, SKILL_SHATTER);
    if (!DEAD(ch) && IN_ROOM(ch) == room && !DEAD(enemies[i]) && IN_ROOM(enemies[i]) == room &&
        IS_NPC(enemies[i]) && FIGHTING(enemies[i]) && FIGHTING(enemies[i]) != ch &&
        !MOB_FLAGGED(enemies[i], MOB_NOKILL)) {
      draw_attack(enemies[i], ch);
      act("$N turns on you!", FALSE, ch, 0, enemies[i], TO_CHAR);
      act("$N turns on $n!", FALSE, ch, 0, enemies[i], TO_NOTVICT);
    }
  }
  end_rescue_action();
}

/* ------------------------------------------------------------------------
 * What a blow that lands adds, for a spellblade and a paladin
 * ------------------------------------------------------------------------ */

static const int element_damage[NUM_ELEMENTS] = { DAMAGE_FIRE, DAMAGE_COLD, DAMAGE_LIGHTNING };

/* What one hit of the elements in ch's weapon does to victim, who may resist. */
static int element_roll(struct char_data *ch, struct char_data *victim, int elements)
{
  int i, dam = 0;

  for (i = 0; i < NUM_ELEMENTS; i++)
    if (elements & (1 << i))
      dam += resisted_damage(victim, dice(1, i == 0 ? 8 : 6) + GET_LEVEL(ch) / 10, element_damage[i]);
  return dam;
}

/* The extra damage of a blow that has landed. The IMBUED_ elements it used go into
 * elements, for hybrid_blow_effects(). */
int hybrid_blow_damage(struct char_data *ch, struct char_data *victim, int *elements)
{
  bool undead = IS_NPC(victim) && MOB_FLAGGED(victim, MOB_UNDEAD);
  int dam = 0, strike;

  *elements = 0;
  if (!IS_NPC(ch) && ch->char_specials.imbued_hits && weapon_of(ch) && !GET_EQ(ch, WEAR_SHIELD)) {
    *elements = ch->char_specials.imbued;
    ch->char_specials.imbued_hits--;
    dam += element_roll(ch, victim, *elements);
  }

  if (!IS_NPC(ch) && !IS_EVIL(ch)) {
    if (ch->char_specials.holy_strike) {
      ch->char_specials.holy_strike = FALSE;
      strike = dice(1, 8) + GET_LEVEL(ch) / 4;
      dam += undead ? strike * 3 / 2 : strike;
      act("Holy light bursts from your blow at $N!", FALSE, ch, 0, victim, TO_CHAR);
      act("Holy light bursts from $n's blow at you!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
      act("Holy light bursts from $n's blow at $N!", FALSE, ch, 0, victim, TO_NOTVICT);
    }
    if (has_power(ch, POWER_RADIANCE))
      dam += dice(undead ? 2 : 1, RADIANCE_DIE);
  }
  return dam;
}

/* What the elements of a blow do besides damage, if victim is still up. */
void hybrid_blow_effects(struct char_data *ch, struct char_data *victim, int elements)
{
  if (!elements)
    return;

  if (!DEAD(victim) && IN_ROOM(ch) == IN_ROOM(victim)) {
    if ((elements & IMBUED_ICE) && !cant_be_slowed(victim) && rand_number(1, 100) <= ELEMENT_CHANCE) {
      act("The cold in your weapon slows $N down!", FALSE, ch, 0, victim, TO_CHAR);
      act("The cold in $n's weapon slows you down!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
      act("The cold in $n's weapon slows $N down!", FALSE, ch, 0, victim, TO_NOTVICT);
      victim->char_specials.slowed = SLOWED_ROUNDS;
    }
    if ((elements & IMBUED_LIGHTNING) && FIGHTING(victim) && !victim->char_specials.dazed &&
        rand_number(1, 100) <= ELEMENT_CHANCE &&
        !saving_throw(ch, victim, SAVING_FORT, spell_save_dc(ch, GET_LEVEL(ch)), 0)) {
      act("The lightning in your weapon leaves $N dazed!", FALSE, ch, 0, victim, TO_CHAR);
      act("The lightning in $n's weapon leaves you dazed!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
      act("The lightning in $n's weapon leaves $N dazed!", FALSE, ch, 0, victim, TO_NOTVICT);
      victim->char_specials.dazed = TRUE;
    }
  }

  if (!ch->char_specials.imbued_hits && ch->char_specials.imbued) {
    ch->char_specials.imbued = 0;
    send_to_char(ch, "The spell in your weapon is spent.\r\n");
  }
}

/* imbue <element> [second element], a shorter way to cast the imbue spells. */
ACMD(do_imbue)
{
  char arg[MAX_INPUT_LENGTH];
  int i, chosen[2], num = 0, first;

  if (!has_hybrid_spell(ch, SPELL_IMBUE_FIRE) && !has_hybrid_spell(ch, SPELL_IMBUE_ICE) &&
      !has_hybrid_spell(ch, SPELL_IMBUE_LIGHTNING)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }

  for (argument = one_argument(argument, arg); *arg && num < 2; argument = one_argument(argument, arg)) {
    for (i = 0; i < NUM_ELEMENTS; i++)
      if (is_abbrev(arg, element_names[i]))
        break;
    if (i == NUM_ELEMENTS) {
      num = 0;
      break;
    }
    chosen[num++] = i;
  }
  if (!num) {
    send_to_char(ch, "Imbue your weapon with fire, ice or lightning?\r\n");
    return;
  }
  if (num == 1 || chosen[0] == chosen[1]) {
    cast_known_spell(ch, ch, NULL, SPELL_IMBUE_FIRE + chosen[0]);
    return;
  }

  if (!has_power(ch, POWER_TWIN_IMBUE)) {
    send_to_char(ch, "You can't hold two elements at once yet.\r\n");
    return;
  }
  for (i = 0; i < 2; i++)
    if (!knows_spell(ch, SPELL_IMBUE_FIRE + chosen[i])) {
      send_to_char(ch, "You have not learned to imbue with %s yet.\r\n", element_names[chosen[i]]);
      return;
    }
  if (GET_LEVEL(ch) < LVL_IMMORT && GET_MANA(ch) < mag_manacost(ch, SPELL_IMBUE_FIRE + chosen[0]) +
      mag_manacost(ch, SPELL_IMBUE_FIRE + chosen[1])) {
    send_to_char(ch, "You haven't the energy for both elements!\r\n");
    return;
  }

  /* The second spell replaces the first, so put that one back beside it. */
  if (!cast_known_spell(ch, ch, NULL, SPELL_IMBUE_FIRE + chosen[0]))
    return;
  first = ch->char_specials.imbued;
  if (cast_known_spell(ch, ch, NULL, SPELL_IMBUE_FIRE + chosen[1]))
    ch->char_specials.imbued |= first;
}

/* Spend every imbued hit in one strike, for twice their damage. */
ACMD(do_discharge)
{
  struct char_data *vict;
  int i, dam = 0;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_DISCHARGE)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (!ch->char_specials.imbued_hits || !weapon_of(ch) || GET_EQ(ch, WEAR_SHIELD)) {
    send_to_char(ch, "There is no spell in your weapon to discharge.\r\n");
    return;
  }
  if (ch->char_specials.discharge_wait) {
    send_to_char(ch, "You can discharge your weapon again in %d round%s.\r\n",
      ch->char_specials.discharge_wait, ch->char_specials.discharge_wait == 1 ? "" : "s");
    return;
  }
  if (!(vict = find_opponent(ch, argument, "Discharge your weapon at")))
    return;

  WAIT_STATE(ch, PULSE_VIOLENCE);
  ch->char_specials.discharge_wait = DISCHARGE_ROUNDS;
  /* 101% is a complete failure, but leaves the spell in the weapon. */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_DISCHARGE)) {
    damage(ch, vict, 0, SKILL_DISCHARGE);
    return;
  }

  for (i = 0; i < ch->char_specials.imbued_hits; i++)
    dam += 2 * element_roll(ch, vict, ch->char_specials.imbued);
  ch->char_specials.imbued_hits = 0;
  ch->char_specials.imbued = 0;
  damage(ch, vict, dam, SKILL_DISCHARGE);
}

/* rune <name>, a shorter way to cast the rune spells. */
ACMD(do_rune)
{
  static const char *names[] = { "warding", "spite", "haven", "sealing" };
  char arg[MAX_INPUT_LENGTH];
  int i;

  if (IS_NPC(ch) || !IS_RUNEGUARD(ch)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  one_argument(argument, arg);
  for (i = 0; i < 4; i++)
    if (*arg && is_abbrev(arg, names[i])) {
      cast_known_spell(ch, ch, NULL, SPELL_RUNE_WARDING + i);
      return;
    }
  send_to_char(ch, "Carve a rune of warding, spite, haven or sealing?\r\n");
}

/* ------------------------------------------------------------------------
 * The paladin
 * ------------------------------------------------------------------------ */

/* strike [target]: make the next blow that lands a holy strike, and attack the
 * target if ch is not in a fight. */
ACMD(do_strike)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict = NULL;

  if (!has_hybrid_spell(ch, SPELL_HOLY_STRIKE)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  one_argument(argument, arg);
  if (*arg && !FIGHTING(ch)) {
    if (!(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM)) || vict == ch) {
      send_to_char(ch, "Strike who?\r\n");
      return;
    }
    if (AFF_FLAGGED(ch, AFF_CHARM) && ch->master == vict) {
      act("$N is just such a good friend, you simply can't hit $M.", FALSE, ch, 0, vict, TO_CHAR);
      return;
    }
  }
  /* One that is still waiting for its blow can start the fight. */
  if (!(vict && ch->char_specials.holy_strike) && !cast_known_spell(ch, ch, NULL, SPELL_HOLY_STRIKE))
    return;
  if (vict && !DEAD(ch) && !DEAD(vict) && IN_ROOM(ch) == IN_ROOM(vict) && GET_POS(ch) == POS_STANDING)
    hit(ch, vict, TYPE_UNDEFINED);
}

/* Whether ch may help vict with a paladin's power: a player, or the pet of one, who
 * is not fighting ch. Tells ch if not. */
static bool is_friend(struct char_data *ch, struct char_data *vict)
{
  if (FIGHTING(vict) == ch || FIGHTING(ch) == vict || (IS_NPC(vict) && !is_player_pet(vict))) {
    act("$N is no friend of yours.", FALSE, ch, 0, vict, TO_CHAR);
    return FALSE;
  }
  return TRUE;
}

/* The paladin's only healing: 10 plus three times the level. */
ACMD(do_lay)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict = ch;
  int healed, old_position;

  if (IS_NPC(ch) || !timed_power_ready(ch, TIMED_LAY_ON_HANDS))
    return;
  if (IS_EVIL(ch)) {
    send_to_char(ch, "Nothing holy answers someone as evil as you.\r\n");
    return;
  }
  one_argument(argument, arg);
  if (*arg && !(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM))) {
    send_to_char(ch, "Lay your hands on whom?\r\n");
    return;
  }
  if (vict != ch && !is_friend(ch, vict))
    return;
  healed = MIN(add_healing_power(ch, 10 + 3 * GET_LEVEL(ch)), GET_MAX_HIT(vict) - GET_HIT(vict));
  if (healed <= 0) {
    act(vict == ch ? "You are not hurt." : "$N is not hurt.", FALSE, ch, 0, vict, TO_CHAR);
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);
  GET_LAST_POWER(ch, TIMED_LAY_ON_HANDS) = time(0);
  if (vict == ch) {
    send_to_char(ch, "You lay your hands on your wounds, and %d hit points return.\r\n", healed);
    act("$n lays $s hands on $s wounds, and light closes them.", TRUE, ch, 0, 0, TO_ROOM);
  } else {
    act("You lay your hands on $N, and light closes $S wounds.", FALSE, ch, 0, vict, TO_CHAR);
    act("$n lays $s hands on you, and light closes your wounds.", FALSE, ch, 0, vict, TO_VICT | TO_SLEEP);
    act("$n lays $s hands on $N, and light closes $S wounds.", TRUE, ch, 0, vict, TO_NOTVICT);
  }
  old_position = GET_POS(vict);
  GET_HIT(vict) += healed;
  update_pos(vict);
  check_rescue_on_recovery(ch, vict, old_position);
}

/* Take half of a friend's damage for some rounds. */
ACMD(do_aegis)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict;

  if (IS_NPC(ch) || !timed_power_ready(ch, TIMED_AEGIS))
    return;
  one_argument(argument, arg);
  if (!*arg || !(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM))) {
    send_to_char(ch, "Be the aegis of whom?\r\n");
    return;
  }
  if (vict == ch) {
    send_to_char(ch, "You can only protect someone else that way.\r\n");
    return;
  }
  if (!is_friend(ch, vict))
    return;

  WAIT_STATE(ch, PULSE_VIOLENCE);
  GET_LAST_POWER(ch, TIMED_AEGIS) = time(0);
  /* The round it starts in ends first. */
  vict->char_specials.aegis_rounds = AEGIS_ROUNDS + 1;
  vict->char_specials.aegis_by = char_script_id(ch);
  act("You raise your aegis over $N, and will take half of what is meant for $M.", FALSE, ch, 0, vict, TO_CHAR);
  act("$n raises an aegis of light over you.", FALSE, ch, 0, vict, TO_VICT | TO_SLEEP);
  act("$n raises an aegis of light over $N.", TRUE, ch, 0, vict, TO_NOTVICT);
}

/* Victim is about to lose dam hit points. A paladin who is their aegis takes half,
 * but never dies of it. Returns what is left for victim. */
int aegis_share(struct char_data *victim, int dam)
{
  struct char_data *paladin;
  int share;

  if (!victim->char_specials.aegis_rounds || dam < 2)
    return dam;
  paladin = find_char(victim->char_specials.aegis_by);
  if (!paladin || paladin == victim || DEAD(paladin) || IN_ROOM(paladin) != IN_ROOM(victim) ||
      GET_POS(paladin) <= POS_STUNNED)
    return dam;

  share = MIN(dam / 2, GET_HIT(paladin) - 1);
  if (share <= 0)
    return dam;
  GET_HIT(paladin) -= share;
  update_pos(paladin);
  send_to_char(paladin, "Your aegis takes %d damage meant for %s.\r\n", share, GET_NAME(victim));
  return dam - share;
}

/* What a paladin nearby adds to ch's saving throws. */
int aura_save_bonus(struct char_data *ch)
{
  if (power_nearby(ch, POWER_STRONG_AURA))
    return 3;
  return power_nearby(ch, POWER_AURA) ? 2 : 0;
}

/* ------------------------------------------------------------------------
 * The theurge
 * ------------------------------------------------------------------------ */

/* Which of the spells a theurge learns come from the cleric. The rest are arcane. */
bool is_divine_spell(int spellnum)
{
  switch (spellnum) {
  case SPELL_CURE_LIGHT:
  case SPELL_BLESS:
  case SPELL_CURE_CRITIC:
  case SPELL_REMOVE_POISON:
  case SPELL_WORD_OF_RECALL:
  case SPELL_SMITE:
  case SPELL_SANCTUARY:
  case SPELL_HEAL:
  case SPELL_SPIRIT_GUARDIANS:
  case SPELL_POWER_WORD_PAIN:
    return TRUE;
  }
  return FALSE;
}

/* After an arcane spell, a divine one costs a third less. */
int confluence_mana(struct char_data *ch, int spellnum, int mana)
{
  if (has_power(ch, POWER_CONFLUENCE) && ch->char_specials.after_arcane && is_divine_spell(spellnum))
    return mana * 2 / 3;
  return mana;
}

/* After a divine spell, an arcane one does more damage. */
int confluence_damage(struct char_data *ch, int spellnum, int dam)
{
  if (has_power(ch, POWER_CONFLUENCE) && ch->char_specials.after_divine && !is_divine_spell(spellnum))
    return dam + dam * CONFLUENCE_DAMAGE / 100;
  return dam;
}

/* Ch has cast a spell. Returns how many rounds it takes: none for the first spell of a
 * twincast, and one for the other. A second spell of the same kind makes up for the
 * round that the first one saved. */
int cast_rounds(struct char_data *ch, int spellnum)
{
  bool divine = is_divine_spell(spellnum);
  int rounds = 1;

  if (!IS_THEURGE(ch))
    return 1;

  if (has_power(ch, POWER_CONFLUENCE)) {
    if (divine) {
      ch->char_specials.after_divine = CONFLUENCE_ROUNDS;
      ch->char_specials.after_arcane = 0;
    } else {
      ch->char_specials.after_arcane = CONFLUENCE_ROUNDS;
      /* The extra damage waits for a spell that does some. */
      if (spell_info[spellnum].violent)
        ch->char_specials.after_divine = 0;
    }
  }

  if (ch->char_specials.twincast == TWINCAST_READY) {
    ch->char_specials.twincast = divine ? TWINCAST_WANTS_ARCANE : TWINCAST_WANTS_DIVINE;
    send_to_char(ch, "Your other magic is ready in the same breath.\r\n");
    return 0;
  }
  if (ch->char_specials.twincast == (divine ? TWINCAST_WANTS_ARCANE : TWINCAST_WANTS_DIVINE)) {
    send_to_char(ch, "Two spells of the same kind strain you, and cost you a round.\r\n");
    rounds = 2;
  }
  ch->char_specials.twincast = 0;
  return rounds;
}

/* Cast the next two spells in one round, one of each kind. */
ACMD(do_twincast)
{
  if (IS_NPC(ch) || !timed_power_ready(ch, TIMED_TWINCAST))
    return;

  GET_LAST_POWER(ch, TIMED_TWINCAST) = time(0);
  ch->char_specials.twincast = TWINCAST_READY;
  send_to_char(ch, "You hold a prayer in one hand and a formula in the other.\r\n"
    "Your next arcane spell and your next divine spell will go off together.\r\n");
  act("$n raises both hands, and a different light gathers in each.", TRUE, ch, 0, 0, TO_ROOM);
}

/* Whether ch is a monster whose mana has been burned away, so that it can't cast. */
bool out_of_mana(struct char_data *ch)
{
  return IS_NPC(ch) && GET_MAX_MANA(ch) > 0 && GET_MANA(ch) <= 0;
}

/* Burn away some of victim's mana. Returns how much, which is also the damage. */
int burn_mana(struct char_data *ch, struct char_data *victim, int level)
{
  int burned = MAX(0, MIN(GET_MANA(victim), level * 3 / 2));

  GET_MANA(victim) -= burned;
  if (!burned)
    return 0;
  send_to_char(victim, "%d of your mana goes up in flames!\r\n", burned);
  if (GET_MANA(victim) <= 0) {
    act("The last of $N's magic burns away!", FALSE, ch, 0, victim, TO_CHAR);
    act("The last of $N's magic burns away!", FALSE, ch, 0, victim, TO_NOTVICT);
  }
  return burned;
}

/* Undo a sanctuary, also one that a monster was made with. That of an item stays. */
void end_sanctuary(struct char_data *ch, struct char_data *victim)
{
  int i;

  if (!AFF_FLAGGED(victim, AFF_SANCTUARY))
    return;
  if (IS_NPC(victim))
    REMOVE_BIT_AR(GET_INNATE_AFF(victim), AFF_SANCTUARY);
  affect_from_char(victim, SPELL_SANCTUARY);
  affect_from_char(victim, SPELL_GREATER_SANCTUARY);
  for (i = 0; i < NUM_WEARS; i++)
    if (GET_EQ(victim, i) && IS_SET_AR(GET_OBJ_AFFECT(GET_EQ(victim, i)), AFF_SANCTUARY))
      return;
  REMOVE_BIT_AR(AFF_FLAGS(victim), AFF_SANCTUARY);
  act("The sanctuary around $N comes apart!", FALSE, ch, 0, victim, TO_CHAR);
  act("The sanctuary around you comes apart!", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
  act("The sanctuary around $N comes apart!", FALSE, ch, 0, victim, TO_NOTVICT);
}

/* ------------------------------------------------------------------------
 * The spells above, once they are paid for. apply_magic() calls this.
 * ------------------------------------------------------------------------ */
void hybrid_spell(struct char_data *ch, int spellnum, int level)
{
  /* A scroll or a script gets here without the check in cast_known_spell(). */
  if (IS_NPC(ch) || hybrid_spell_fails(ch, NULL, spellnum))
    return;

  switch (spellnum) {
  case SPELL_IMBUE_FIRE:
  case SPELL_IMBUE_ICE:
  case SPELL_IMBUE_LIGHTNING:
    if (has_hybrid_spell(ch, spellnum))
      imbue_weapon(ch, spellnum - SPELL_IMBUE_FIRE, level);
    break;
  case SPELL_HOLY_STRIKE:
    if (has_hybrid_spell(ch, spellnum)) {
      ch->char_specials.holy_strike = TRUE;
      send_to_char(ch, "Holy light gathers for your next blow.\r\n");
      act("Holy light gathers around $n's hands.", TRUE, ch, 0, 0, TO_ROOM);
    }
    break;
  case SPELL_RUNE_WARDING:
  case SPELL_RUNE_SPITE:
  case SPELL_RUNE_HAVEN:
  case SPELL_RUNE_SEALING:
    carve_rune(ch, spellnum, level);
    break;
  }
}

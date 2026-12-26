/**************************************************************************
*  File: warlock.c                                         Part of tbaMUD *
*  Usage: The warlock: witchfire, and the gifts that go with it.          *
*                                                                         *
*  Neither costs anything: a warlock knows little, but never runs out.    *
*  The 3.5 SRD has no warlock, so the rules, names and numbers here were  *
*  written for this game.                                                 *
*                                                                         *
*  All rights reserved.  See license for complete information.            *
**************************************************************************/

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "interpreter.h"
#include "handler.h"
#include "db.h"
#include "modify.h"
#include "spells.h"
#include "fight.h"
#include "quest.h"
#include "d20.h"
#include "feats.h"
#include "psionics.h"
#include "warlock.h"

#define VICT       (TAR_CHAR_ROOM | TAR_FIGHT_VICT)
#define SELF_ONLY  (TAR_CHAR_ROOM | TAR_SELF_ONLY)

/* In the order of the GIFT_ defines.
 * number, name, level, routines, targets, violent, wearing off, what it does */
const struct gift_info gift_table[NUM_GIFTS] = {
  { GIFT_NIGHT_EYES, "night eyes", 1, MAG_AFFECTS, SELF_ONLY, FALSE,
    "The night closes in around you again.", "you see in the dark, and see the invisible" },
  { GIFT_DUSK_CLOAK, "dusk cloak", 1, MAG_AFFECTS, SELF_ONLY, FALSE,
    "The dusk around you lifts.", "+2 armor class, and 1 more every fifteenth level" },
  { GIFT_EVIL_EYE, "evil eye", 1, MAG_AFFECTS, VICT, TRUE,
    "Your luck turns at last.", "-2 attack and saving throws; Will negates" },
  { GIFT_WITHERING_FIRE, "withering fire", 1, MAG_DAMAGE, VICT, TRUE,
    "Strength returns to your limbs.",
    "witchfire that also takes 4 Strength; Fortitude keeps it" },

  { GIFT_LEAPING_FIRE, "leaping fire", 15, MAG_DAMAGE, VICT, TRUE, NULL,
    "witchfire that leaps to another enemy for half the damage" },
  { GIFT_UNSEEN, "unseen", 15, MAG_AFFECTS, SELF_ONLY, FALSE,
    "You feel eyes on you again.", "nobody sees you until you attack" },
  { GIFT_BEGUILE, "beguile", 15, MAG_MANUAL, TAR_CHAR_ROOM | TAR_NOT_SELF, TRUE, NULL,
    "makes a friend of someone no higher in level than you, one at a time; Will negates" },
  { GIFT_BORROWED_WINGS, "borrowed wings", 15, MAG_AFFECTS, SELF_ONLY, FALSE,
    "Your wings fold into nothing, and you drift down.", "you fly" },

  { GIFT_BLINDING_FIRE, "blinding fire", 28, MAG_DAMAGE, VICT, TRUE, NULL,
    "witchfire that also blinds; Fortitude keeps sight" },
  { GIFT_SPREADING_FIRE, "spreading fire", 28, MAG_AREAS, TAR_IGNORE, TRUE, NULL,
    "witchfire that burns every enemy near you, and needs no aim; Reflex halves" },
  { GIFT_UNRAVEL, "unravel", 28, MAG_MANUAL, TAR_CHAR_ROOM, FALSE, NULL,
    "ends spells and powers: harmful ones on you and yours, helpful ones on others" },
  { GIFT_SHADOW_STEP, "shadow step", 28, MAG_MANUAL, TAR_IGNORE, FALSE, NULL,
    "step out of a fight, and through closed doors: invoke 'shadow step' north" },

  { GIFT_DEVOURING_FIRE, "devouring fire", 40, MAG_DAMAGE, VICT, TRUE, NULL,
    "witchfire that heals you for a sixth of what it does" },
  { GIFT_WORD_OF_DREAD, "word of dread", 40, MAG_AREAS, TAR_IGNORE, TRUE,
    "The word fades from your mind.",
    "every enemy near you loses a round and 2 from attacks; Will negates, and it works once" },

  { GIFT_FIRST_FLAME, "first flame", 1, 0, SELF_ONLY, FALSE, NULL,
    "always at work: your first witchfire in a fight does double damage" },
  { GIFT_HUNGRY_FLAME, "hungry flame", 15, 0, SELF_ONLY, FALSE, NULL,
    "always at work: your witchfire rolls d8s instead of d6s" },
};

/* Where shadow step was told to go. */
static char step_target[MAX_INPUT_LENGTH];

const struct gift_info *get_gift(int num)
{
  return IS_GIFT(num) ? &gift_table[num - FIRST_GIFT] : NULL;
}

/* One gift to begin with, and another every fourth level. */
int gifts_earned(struct char_data *ch)
{
  if (!IS_WARLOCK(ch) || GET_LEVEL(ch) < 1)
    return 0;

  return 1 + MIN(GET_LEVEL(ch), LVL_IMMORT - 1) / 4;
}

int gifts_known(struct char_data *ch)
{
  int i, count = 0;

  if (IS_NPC(ch))
    return 0;
  for (i = FIRST_GIFT; i <= LAST_GIFT; i++)
    count += (GET_SKILL(ch, i) > 0);

  return count;
}

int gifts_unspent(struct char_data *ch)
{
  return MAX(0, gifts_earned(ch) - gifts_known(ch));
}

bool can_learn_gift(struct char_data *ch, int num)
{
  return IS_WARLOCK(ch) && IS_GIFT(num) && !GET_SKILL(ch, num) &&
         GET_LEVEL(ch) >= get_gift(num)->level;
}

/* Tell the spell system about witchfire and every gift, which is what lets
 * them be aimed, resisted and wear off. */
void assign_gifts(void)
{
  struct spell_info_type *info;
  int i, chclass;

  info = &spell_info[SKILL_WITCHFIRE];
  info->min_position = POS_FIGHTING;
  info->targets = VICT;
  info->violent = TRUE;
  info->routines = MAG_DAMAGE;

  for (i = 0; i < NUM_GIFTS; i++) {
    if (gift_table[i].num != FIRST_GIFT + i) {
      log("SYSERR: Gift table out of order at %s.", gift_table[i].name);
      exit(1);
    }
    info = &spell_info[gift_table[i].num];
    for (chclass = 0; chclass < NUM_CLASSES; chclass++)
      info->min_level[chclass] = LVL_IMMORT;
    info->min_level[CLASS_WARLOCK] = gift_table[i].level;
    info->mana_min = info->mana_max = info->mana_change = 0;
    info->min_position = POS_FIGHTING;
    info->targets = gift_table[i].targets;
    info->violent = gift_table[i].violent;
    info->routines = gift_table[i].routines;
    info->name = gift_table[i].name;
    info->wear_off_msg = gift_table[i].wear_off;
  }
}

static bool has_gift(struct char_data *ch, int num)
{
  return !IS_NPC(ch) && GET_SKILL(ch, num) > 0;
}

static int witchfire_sides(struct char_data *ch)
{
  return has_gift(ch, GIFT_HUNGRY_FLAME) ? 8 : 6;
}

/* Roll so many dice of witchfire. The first of a fight can do double, whether
 * or not it lands: see end_first_flame(). */
static int roll_witchfire(struct char_data *ch, int num)
{
  int dam = dice(num, witchfire_sides(ch)) + MAX(0, ability_mod(GET_CHA(ch)));

  if (has_gift(ch, GIFT_FIRST_FLAME) &&
      !(in_a_fight(ch) && ch->char_specials.witchfire_thrown)) {
    send_to_char(ch, "Your first flame burns brightest!\r\n");
    dam *= 2;
  }

  return dam;
}

/* Witchfire has been thrown. What is left of this fight gets no first flame;
 * stop_fighting() makes ready for the next. */
static void end_first_flame(struct char_data *ch)
{
  ch->char_specials.witchfire_thrown = in_a_fight(ch);
}

/* Throw witchfire at someone. It only has to touch. */
static int throw_witchfire(struct char_data *ch, struct char_data *victim, int dam)
{
  return damage(ch, victim, ranged_touch(ch, victim) ? MAX(1, dam) : 0, SKILL_WITCHFIRE);
}

/* Put a gift's effect on someone. */
static void gift_affect(struct char_data *victim, int num, int location, int modifier,
                        int duration, int bit)
{
  struct affected_type af;

  new_affect(&af);
  af.spell = num;
  af.location = location;
  af.modifier = modifier;
  af.duration = duration;
  if (bit)
    SET_BIT_AR(af.bitvector, bit);
  affect_to_char(victim, &af);
}

/* What the shaped fires do beside the damage, to someone still standing. */
static void fire_effect(int level, struct char_data *ch, struct char_data *victim, int num, int dealt)
{
  struct char_data *tch;
  int dc = spell_save_dc(ch, level);

  switch (num) {
  case GIFT_WITHERING_FIRE:
    if (DEAD(victim) || affected_by_spell(victim, num) ||
        saving_throw_vs(victim, SAVE_FORT, dc, num))
      return;
    gift_affect(victim, num, APPLY_STR, -4, 2, 0);
    act("$N sags as the fire eats at $S strength.", FALSE, ch, 0, victim, TO_CHAR);
    send_to_char(victim, "The fire eats at your strength!\r\n");
    break;

  case GIFT_BLINDING_FIRE:
    /* The affliction is the spell's, so what cures one cures the other. */
    if (DEAD(victim) || MOB_FLAGGED(victim, MOB_NOBLIND) || AFF_FLAGGED(victim, AFF_BLIND) ||
        (!IS_NPC(victim) && GET_LEVEL(victim) >= LVL_IMMORT) ||
        saving_throw_vs(victim, SAVE_FORT, dc, num))
      return;
    gift_affect(victim, SPELL_BLINDNESS, APPLY_HITROLL, -4, 1, AFF_BLIND);
    gift_affect(victim, SPELL_BLINDNESS, APPLY_AC, -4, 1, AFF_BLIND);
    act("$N claws at $S eyes!", FALSE, ch, 0, victim, TO_CHAR);
    act("$N claws at $S eyes!", FALSE, ch, 0, victim, TO_NOTVICT);
    send_to_char(victim, "The fire fills your eyes, and you can see nothing else!\r\n");
    break;

  case GIFT_LEAPING_FIRE:
    for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
      if (tch != victim && area_target(ch, tch) && FIGHTING(tch) && !DEAD(tch) &&
          (FIGHTING(tch) == ch || (GROUP(ch) && GROUP(FIGHTING(tch)) == GROUP(ch))))
        break;
    if (tch)
      throw_witchfire(ch, tch, dealt / 2);
    break;

  case GIFT_DEVOURING_FIRE:
    GET_HIT(ch) = MAX(GET_HIT(ch), MIN(GET_MAX_HIT(ch), GET_HIT(ch) + dealt / 6));
    send_to_char(ch, "The fire comes back to you, and you feel stronger.\r\n");
    break;
  }
}

/* Gifts that need no target, and reach every enemy. */
static void gift_area(int level, struct char_data *ch, int num)
{
  struct char_data *tch, *next;
  int dc = spell_save_dc(ch, level), dam = 0;

  if (num == GIFT_SPREADING_FIRE) {
    /* Spread this wide, the fire is thinner. */
    dam = roll_witchfire(ch, 1 + effective_level(level) / 4);
    send_to_char(ch, "You open both hands, and let the fire run.\r\n");
    act("Fire runs along the ground from $n's hands!", FALSE, ch, 0, 0, TO_ROOM);
  } else {
    send_to_char(ch, "You speak the word.\r\n");
    act("$n speaks a word you will try to forget.", FALSE, ch, 0, 0, TO_ROOM);
  }

  begin_rescue_action();
  for (tch = world[IN_ROOM(ch)].people; tch; tch = next) {
    next = tch->next_in_room;
    if (!area_target(ch, tch))
      continue;
    if (num == GIFT_SPREADING_FIRE)
      damage(ch, tch, save_for_damage(tch, dam, SAVE_REF, dc, num, TRUE), SKILL_WITCHFIRE);
    else {
      engage(ch, tch);
      /* Nobody is frightened by the same word twice. */
      if (affected_by_spell(tch, num) || saving_throw_vs(tch, SAVE_WILL, dc, num))
        act("$N stands firm.", FALSE, ch, 0, tch, TO_CHAR);
      else {
        gift_affect(tch, num, APPLY_HITROLL, -2, 2, 0);
        act("$N cowers.", FALSE, ch, 0, tch, TO_CHAR);
        send_to_char(tch, "You cower. For a moment there is nothing but the word.\r\n");
        stun_char(tch, 1);
      }
    }
    if (DEAD(ch))
      break;
  }
  end_rescue_action();
  if (num == GIFT_SPREADING_FIRE)
    end_first_flame(ch);
}

static bool has_charmed_follower(struct char_data *ch)
{
  struct follow_type *k;

  for (k = ch->followers; k; k = k->next)
    if (AFF_FLAGGED(k->follower, AFF_CHARM))
      return TRUE;

  return FALSE;
}

/* Witchfire or a gift takes effect. level is on the 50-level scale. */
void use_gift(int level, struct char_data *ch, struct char_data *victim, int num)
{
  int e = effective_level(level), hours = 24, i, dealt;

  if (!ch)
    return;
  if (IS_SET(spell_info[num].targets, TAR_SELF_ONLY))
    victim = ch;
  if (IS_SET(spell_info[num].routines, MAG_AREAS)) {
    gift_area(level, ch, num);
    return;
  }
  if (num == GIFT_SHADOW_STEP) {
    dimension_door(ch, step_target);
    return;
  }
  if (!victim || DEAD(victim))
    return;

  if (IS_SET(spell_info[num].routines, MAG_DAMAGE)) {
    dealt = throw_witchfire(ch, victim, roll_witchfire(ch, witchfire_dice(level)));
    if (dealt > 0 && !DEAD(ch) && IN_ROOM(ch) == IN_ROOM(victim))
      fire_effect(level, ch, victim, num, dealt);
    end_first_flame(ch);
    return;
  }

  switch (num) {
  case GIFT_NIGHT_EYES:
    affect_from_char(victim, num);
    gift_affect(victim, num, APPLY_NONE, 0, hours, AFF_INFRAVISION);
    gift_affect(victim, num, APPLY_NONE, 0, hours, AFF_DETECT_INVIS);
    send_to_char(victim, "The dark draws back from you.\r\n");
    act("$n's eyes turn black from edge to edge.", TRUE, victim, 0, 0, TO_ROOM);
    break;

  case GIFT_DUSK_CLOAK:
    affect_from_char(victim, num);
    gift_affect(victim, num, APPLY_AC, 2 + e / 6, hours, 0);
    send_to_char(victim, "You draw the dusk around you like a cloak.\r\n");
    act("The light dims around $n.", TRUE, victim, 0, 0, TO_ROOM);
    break;

  case GIFT_UNSEEN:
    affect_from_char(victim, num);
    gift_affect(victim, num, APPLY_AC, 4, hours, AFF_INVISIBLE);
    send_to_char(victim, "You turn aside from every eye.\r\n");
    act("You find that you are no longer looking at $n.", TRUE, victim, 0, 0, TO_ROOM);
    break;

  case GIFT_BORROWED_WINGS:
    affect_from_char(victim, num);
    gift_affect(victim, num, APPLY_NONE, 0, hours, AFF_FLYING);
    send_to_char(victim, "Wings of smoke open at your back.\r\n");
    act("Wings of smoke open at $n's back.", TRUE, victim, 0, 0, TO_ROOM);
    break;

  case GIFT_EVIL_EYE:
    if (!affected_by_spell(victim, num) &&
        !saving_throw_vs(victim, SAVE_WILL, spell_save_dc(ch, level), num)) {
      gift_affect(victim, num, APPLY_HITROLL, -2, 2, 0);
      for (i = SAVE_FORT; i <= SAVE_WILL; i++)
        gift_affect(victim, num, APPLY_SAVE_FORT + i, -2, 2, 0);
      act("You hold $N's eye until $E looks away. Nothing will go right for $M now.",
          FALSE, ch, 0, victim, TO_CHAR);
      act("$n looks at you, and you feel your luck turn.", FALSE, ch, 0, victim, TO_VICT);
      act("$n looks at $N, who shivers.", FALSE, ch, 0, victim, TO_NOTVICT);
    } else {
      act("$N looks straight back at you.", FALSE, ch, 0, victim, TO_CHAR);
      act("$n gives you a look, and you give it back.", FALSE, ch, 0, victim, TO_VICT);
    }
    engage(ch, victim);
    break;

  case GIFT_BEGUILE:
    if (has_charmed_follower(ch))
      send_to_char(ch, "You can only hold one mind at a time.\r\n");
    else
      spell_charm(level, ch, victim, NULL);
    break;

  case GIFT_UNRAVEL:
    /* Dispel magic counts no more than ten SRD levels. This counts them all, or
     * it could do nothing for a high-level warlock. */
    dispel_affects(ch, victim, level, MAX(0, effective_level(level) - 10));
    break;
  }
}

/* The parts that witchfire and gifts share. rest is what was typed after the
 * name. */
static void call_gift(struct char_data *ch, int num, char *rest)
{
  struct char_data *tch = NULL;
  struct obj_data *tobj = NULL;
  const struct spell_info_type *info = &spell_info[num];

  if (GET_POS(ch) < POS_FIGHTING) {
    send_to_char(ch, "You must be on your feet for that.\r\n");
    return;
  }
  skip_spaces(&rest);
  if (!find_magic_target(ch, num, rest, &tch, &tobj, num == SKILL_WITCHFIRE ? "throw that" : "invoke that"))
    return;
  if (tch && tch != ch && IS_SET(info->targets, TAR_SELF_ONLY)) {
    send_to_char(ch, "You can only do that to yourself.\r\n");
    return;
  }
  if (tch == ch && IS_SET(info->targets, TAR_NOT_SELF)) {
    send_to_char(ch, "You cannot do that to yourself.\r\n");
    return;
  }
  if (AFF_FLAGGED(ch, AFF_CHARM) && ch->master == tch && info->violent) {
    send_to_char(ch, "You are afraid you might hurt your master!\r\n");
    return;
  }

  if (casting_disrupted(ch, tch, has_feat(ch, FEAT_COMBAT_CASTING) ? 4 : 0, FALSE)) {
    WAIT_STATE(ch, PULSE_VIOLENCE);
    return;
  }
  use_action(ch);
  WAIT_STATE(ch, PULSE_VIOLENCE);

  strlcpy(step_target, rest, sizeof(step_target));
  call_magic(ch, tch, tobj, num, GET_LEVEL(ch), CAST_SPELL);
  *step_target = '\0';
}

/* witchfire [target] */
ACMD(do_witchfire)
{
  if (IS_NPC(ch))
    return;
  if (!has_feat(ch, FEAT_WITCHFIRE)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }

  call_gift(ch, SKILL_WITCHFIRE, argument);
}

/* If line starts with name, whole words only, what follows it. */
static char *after_name(char *line, const char *name)
{
  size_t len = strlen(name);

  if (strn_cmp(line, name, len) || (line[len] && !isspace(line[len])))
    return NULL;

  return line + len;
}

/* invoke '<gift>' [target]. The quotes can be left out around a whole name. */
ACMD(do_invoke)
{
  char name[MAX_INPUT_LENGTH], *rest = NULL, *end;
  int num;

  if (IS_NPC(ch))
    return;
  skip_spaces(&argument);
  if (!*argument) {
    send_to_char(ch, "Usage: invoke '<gift>' [target]. See 'gifts' for those you have.\r\n");
    return;
  }

  if (*argument == '\'' && (end = strchr(argument + 1, '\''))) {
    *end = '\0';
    strlcpy(name, argument + 1, sizeof(name));
    rest = end + 1;
  } else {
    if (*argument == '\'')
      argument++;
    for (num = FIRST_GIFT; num <= LAST_GIFT; num++)
      if ((rest = after_name(argument, get_gift(num)->name)))
        break;
    if (rest)
      strlcpy(name, get_gift(num)->name, sizeof(name));
    else
      rest = one_argument(argument, name);
  }

  for (num = FIRST_GIFT; num <= LAST_GIFT; num++)
    if (!str_cmp(name, get_gift(num)->name))
      break;
  if (num > LAST_GIFT)
    for (num = FIRST_GIFT; num <= LAST_GIFT; num++)
      if (*name && GET_SKILL(ch, num) && is_abbrev(name, get_gift(num)->name))
        break;

  if (num > LAST_GIFT)
    send_to_char(ch, "Invoke what?\r\n");
  else if (!GET_SKILL(ch, num))
    send_to_char(ch, "You do not have the gift of %s.\r\n", get_gift(num)->name);
  else if (!get_gift(num)->routines)
    send_to_char(ch, "The gift of %s is always at work.\r\n", get_gift(num)->name);
  else
    call_gift(ch, num, rest);
}

/* gifts, or gifts <name> */
ACMD(do_gifts)
{
  char buf[MAX_STRING_LENGTH];
  size_t len = 0;
  int i;

  if (IS_NPC(ch))
    return;
  skip_spaces(&argument);

  if (*argument) {
    for (i = 0; i < NUM_GIFTS; i++)
      if (is_abbrev(argument, gift_table[i].name))
        break;
    if (i == NUM_GIFTS)
      send_to_char(ch, "There is no such gift.\r\n");
    else
      send_to_char(ch, "%s, for warlocks of level %d.\r\n%s.\r\n", gift_table[i].name,
          gift_table[i].level, gift_table[i].summary);
    return;
  }

  if (IS_WARLOCK(ch))
    len += snprintf(buf + len, sizeof(buf) - len, "Your witchfire does %dd%d%+d damage.\r\n",
        witchfire_dice(GET_LEVEL(ch)), witchfire_sides(ch), MAX(0, ability_mod(GET_CHA(ch))));
  if (gifts_known(ch) == 0)
    len += snprintf(buf + len, sizeof(buf) - len, "You have no gifts.\r\n");
  else
    for (i = 0; i < NUM_GIFTS && len < sizeof(buf); i++)
      if (GET_SKILL(ch, gift_table[i].num))
        len += snprintf(buf + len, sizeof(buf) - len, "  %-18s %s\r\n", gift_table[i].name,
            gift_table[i].summary);
  if (gifts_unspent(ch) && len < sizeof(buf))
    snprintf(buf + len, sizeof(buf) - len,
        "You can learn %d more. See 'train gifts' at a guildmaster.\r\n", gifts_unspent(ch));

  page_string(ch->desc, buf, TRUE);
}

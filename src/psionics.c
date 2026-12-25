/**************************************************************************
*  File: psionics.c                                        Part of tbaMUD *
*  Usage: Psionic powers, and the power points that pay for them.         *
*                                                                         *
*  Powers are from the 3.5 SRD. They are found, targeted and resisted     *
*  through the spell system, which hands anything numbered as a power to  *
*  manifest_power() here.                                                 *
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
#include "constants.h"
#include "modify.h"
#include "spells.h"
#include "fight.h"
#include "act.h"
#include "quest.h"
#include "d20.h"
#include "feats.h"
#include "race.h"
#include "psionics.h"
#include "remort.h"

#define VICT   (TAR_CHAR_ROOM | TAR_FIGHT_VICT)
#define SELF_ONLY  (TAR_CHAR_ROOM | TAR_SELF_ONLY)

/* In the order of the POWER_ defines.
 * number, name, level, dice, sides, bonus per die, points for one step of
 * augmenting, dice that step adds, touch attack, saving throw, save for half,
 * routines, targets, violent, wearing off, what it does */
const struct power_info power_table[NUM_POWERS] = {
  { POWER_MIND_THRUST, "mind thrust", 1, 1, 10, 0, 1, 1, FALSE, SAVE_WILL, FALSE,
    MAG_DAMAGE, VICT, TRUE, NULL, "1d10 damage; Will negates. +1d10 a point" },
  { POWER_ENERGY_RAY, "energy ray", 1, 1, 6, 1, 1, 1, TRUE, -1, FALSE,
    MAG_DAMAGE, VICT, TRUE, NULL, "1d6+1 damage with a ranged touch. +1d6+1 a point" },
  { POWER_CRYSTAL_SHARD, "crystal shard", 1, 1, 6, 0, 1, 1, TRUE, -1, FALSE,
    MAG_DAMAGE, VICT, TRUE, NULL, "1d6 damage with a ranged touch. +1d6 a point" },
  { POWER_VIGOR, "vigor", 1, 0, 0, 0, 1, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "Your extra vigor drains away.",
    "5 temporary hit points. +5 a point" },
  { POWER_INERTIAL_ARMOR, "inertial armor", 1, 0, 0, 0, 2, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "The field of force around you fades.",
    "+4 armor bonus to AC. +1 for every 2 points" },
  { POWER_FORCE_SCREEN, "force screen", 1, 0, 0, 0, 4, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "Your invisible shield flickers out.",
    "+4 shield bonus to AC. +1 for every 4 points" },
  { POWER_DEFENSIVE_PRECOGNITION, "defensive precognition", 1, 0, 0, 0, 3, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "You no longer see danger coming.",
    "+1 AC and saving throws. +1 for every 3 points" },
  { POWER_OFFENSIVE_PRECOGNITION, "offensive precognition", 1, 0, 0, 0, 3, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "You no longer see openings before they come.",
    "+1 attack. +1 for every 3 points" },
  { POWER_OFFENSIVE_PRESCIENCE, "offensive prescience", 1, 0, 0, 0, 3, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "You no longer see where a blow will hurt most.",
    "+2 damage. +1 for every 3 points" },
  { POWER_DEMORALIZE, "demoralize", 1, 0, 0, 0, 2, 0, FALSE, SAVE_WILL, FALSE,
    MAG_AREAS, TAR_IGNORE, TRUE, "Your courage returns.",
    "everything near you: -2 attack and saves; Will negates. +1 DC for every 2 points" },
  { POWER_ENTANGLING_ECTOPLASM, "entangling ectoplasm", 1, 0, 0, 0, 0, 0, TRUE, -1, FALSE,
    MAG_AFFECTS, VICT, TRUE, "The goo holding you dries up and falls away.",
    "-2 attack and -4 Dexterity with a ranged touch" },
  { POWER_CHARM, "psionic charm", 1, 0, 0, 0, 0, 0, FALSE, SAVE_WILL, FALSE,
    MAG_MANUAL, TAR_CHAR_ROOM | TAR_NOT_SELF, TRUE, "You feel more self-confident.",
    "makes a friend of someone no higher in level than you; Will negates" },

  { POWER_EGO_WHIP, "ego whip", 2, 1, 4, 0, 4, 1, FALSE, SAVE_WILL, TRUE,
    MAG_AFFECTS, VICT, TRUE, "You feel like yourself again.",
    "1d4 Charisma and a lost round; Will halves, and saves the round. +1d4 for 4 points" },
  { POWER_ENERGY_MISSILE, "energy missile", 2, 3, 6, 1, 1, 1, FALSE, SAVE_REF, TRUE,
    MAG_DAMAGE, VICT, TRUE, NULL,
    "3d6+3 damage to the target and four more enemies; Reflex halves. +1d6+1 a point" },
  { POWER_ENERGY_PUSH, "energy push", 2, 2, 6, 1, 2, 1, FALSE, SAVE_REF, TRUE,
    MAG_DAMAGE, VICT, TRUE, NULL,
    "2d6+2 damage, and may knock the target down; Reflex halves. +1d6+1 for 2 points" },
  { POWER_BIOFEEDBACK, "biofeedback", 2, 0, 0, 0, 3, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "Your body stops turning blows aside.",
    "damage reduction 2. +1 for every 3 points" },
  { POWER_CONCUSSION_BLAST, "concussion blast", 2, 1, 6, 0, 2, 1, FALSE, -1, FALSE,
    MAG_DAMAGE, VICT, TRUE, NULL, "1d6 damage that cannot miss. +1d6 for 2 points" },
  { POWER_ANIMAL_AFFINITY, "animal affinity", 2, 0, 0, 0, 0, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, TAR_IGNORE, FALSE, "The animal strength in you fades.",
    "+4 to one ability: manifest 'animal affinity' str" },
  { POWER_SWARM_OF_CRYSTALS, "swarm of crystals", 2, 3, 4, 0, 1, 1, FALSE, -1, FALSE,
    MAG_AREAS, TAR_IGNORE, TRUE, NULL, "3d4 damage to everything near you. +1d4 a point" },
  { POWER_SUSTENANCE, "sustenance", 2, 0, 0, 0, 0, 0, FALSE, -1, FALSE,
    MAG_MANUAL, SELF_ONLY, FALSE, NULL, "you need no food or drink today" },

  { POWER_BODY_ADJUSTMENT, "body adjustment", 3, 1, 12, 0, 2, 1, FALSE, -1, FALSE,
    MAG_POINTS, SELF_ONLY, FALSE, NULL, "heals 1d12. +1d12 for 2 points" },
  { POWER_ENERGY_BOLT, "energy bolt", 3, 5, 6, 1, 1, 1, FALSE, SAVE_REF, TRUE,
    MAG_DAMAGE, VICT, TRUE, NULL, "5d6+5 damage; Reflex halves. +1d6+1 a point" },
  { POWER_ENERGY_BURST, "energy burst", 3, 5, 6, 1, 1, 1, FALSE, SAVE_REF, TRUE,
    MAG_AREAS, TAR_IGNORE, TRUE, NULL,
    "5d6+5 damage to everything near you; Reflex halves. +1d6+1 a point" },
  { POWER_DISPEL_PSIONICS, "dispel psionics", 3, 0, 0, 0, 1, 0, FALSE, -1, FALSE,
    MAG_MANUAL, TAR_CHAR_ROOM, FALSE, NULL,
    "ends spells and powers: harmful ones on you and yours, helpful ones on others" },
  { POWER_MENTAL_BARRIER, "mental barrier", 3, 0, 0, 0, 4, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "The barrier your mind was holding falls.",
    "+4 deflection bonus to AC. +1 for every 4 points" },
  { POWER_TOUCHSIGHT, "touchsight", 3, 0, 0, 0, 0, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "Your sense of what is around you shrinks back.",
    "you notice the hidden and the invisible, light or no light" },

  { POWER_ENERGY_BALL, "energy ball", 4, 7, 6, 1, 1, 1, FALSE, SAVE_REF, TRUE,
    MAG_AREAS, TAR_IGNORE, TRUE, NULL,
    "7d6+7 damage to everything near you; Reflex halves. +1d6+1 a point" },
  { POWER_MINDWIPE, "mindwipe", 4, 0, 0, 0, 3, 0, FALSE, SAVE_FORT, FALSE,
    MAG_AFFECTS, VICT, TRUE, "Your memories come back.",
    "2 negative levels; Fortitude negates. One more for every 3 points" },
  { POWER_FLY, "psionic fly", 4, 0, 0, 0, 0, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "You drift slowly to the ground.", "you fly" },
  { POWER_DIMENSION_DOOR, "dimension door", 4, 0, 0, 0, 0, 0, FALSE, -1, FALSE,
    MAG_MANUAL, TAR_IGNORE, FALSE, NULL,
    "step out of a fight, and through closed doors: manifest 'dimension door' north" },
  { POWER_AURA_SIGHT, "aura sight", 4, 0, 0, 0, 0, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "The auras around you fade from sight.",
    "you see good, evil and magic" },

  { POWER_ENERGY_CURRENT, "energy current", 5, 9, 6, 1, 1, 1, FALSE, SAVE_REF, TRUE,
    MAG_DAMAGE, VICT, TRUE, NULL,
    "9d6+9 damage, and half to another enemy; Reflex halves. +1d6+1 a point" },
  { POWER_PSYCHIC_CRUSH, "psychic crush", 5, 12, 6, 0, 2, 1, FALSE, SAVE_WILL, TRUE,
    MAG_DAMAGE, VICT, TRUE, NULL, "12d6 damage; Will leaves a quarter. +1d6 for 2 points" },
  { POWER_TELEPORT, "psionic teleport", 5, 0, 0, 0, 0, 0, FALSE, -1, FALSE,
    MAG_MANUAL, SELF_ONLY, FALSE, NULL, "takes you home to the temple" },
  { POWER_TRUE_SEEING, "true seeing", 5, 0, 0, 0, 0, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "The world looks ordinary again.",
    "you see everything: hidden, invisible, magical or in the dark" },

  { POWER_DISINTEGRATE, "disintegrate", 6, 22, 6, 0, 1, 2, TRUE, SAVE_FORT, FALSE,
    MAG_DAMAGE, VICT, TRUE, NULL,
    "22d6 damage with a ranged touch; Fortitude leaves 5d6. +2d6 a point" },
  { POWER_BREATH_OF_THE_DRAGON, "breath of the black dragon", 6, 11, 6, 0, 1, 1, FALSE, SAVE_REF, TRUE,
    MAG_AREAS, TAR_IGNORE, TRUE, NULL,
    "11d6 acid damage to everything near you; Reflex halves. +1d6 a point" },

  { POWER_ENERGY_WAVE, "energy wave", 7, 13, 4, 1, 1, 1, FALSE, SAVE_REF, TRUE,
    MAG_AREAS, TAR_IGNORE, TRUE, NULL,
    "13d4+13 damage to everything near you; Reflex halves. +1d4+1 a point" },
  { POWER_ULTRABLAST, "ultrablast", 7, 13, 6, 0, 1, 1, FALSE, SAVE_WILL, TRUE,
    MAG_AREAS, TAR_IGNORE, TRUE, NULL,
    "13d6 damage to everything near you; Will halves. +1d6 a point" },

  { POWER_IRON_BODY, "iron body", 8, 0, 0, 0, 0, 0, FALSE, -1, FALSE,
    MAG_AFFECTS, SELF_ONLY, FALSE, "Your skin turns from iron back to flesh.",
    "damage reduction 15, +6 Strength, -6 Dexterity" },
  { POWER_TRUE_METABOLISM, "true metabolism", 8, 0, 0, 0, 0, 0, FALSE, -1, FALSE,
    MAG_POINTS, SELF_ONLY, FALSE, NULL, "heals 10 hit points for every point you could spend" },

  { POWER_TORNADO_BLAST, "tornado blast", 9, 17, 6, 0, 1, 1, FALSE, SAVE_REF, TRUE,
    MAG_AREAS, TAR_IGNORE, TRUE, NULL,
    "17d6 damage to everything near you, who may be thrown down; Reflex halves. +1d6 a point" },
  { POWER_ASSIMILATE, "assimilate", 9, 20, 6, 0, 0, 0, TRUE, SAVE_FORT, TRUE,
    MAG_DAMAGE, VICT, TRUE, NULL,
    "20d6 damage with a touch, and you heal half of it; Fortitude halves" },
};

/* What do_manifest() has settled about the power being manifested. An object
 * or a script settles nothing, and gets the plain power. */
static struct
{
  int points;                    /* Spent on the power itself, augmenting included */
  int meta;                      /* META_xxx */
  int dc_bonus;
  char target[MAX_INPUT_LENGTH]; /* What was typed after the name */
} manifesting;

const struct power_info *get_power(int num)
{
  return IS_POWER(num) ? &power_table[num - FIRST_POWER] : NULL;
}

/* The SRD's price: 1, 3, 5 and so on up to 17. */
int power_cost(int level)
{
  return 2 * level - 1;
}

/* The first character level that can pay for a power of some level at all, on
 * the 50-level scale. */
int power_min_level(int level)
{
  return level <= 1 ? 1 : (power_cost(level) * 5 + 1) / 2;
}

/* The most points ch can put into a power: one for each SRD level, and a few
 * more for a psion who has learned to overchannel. */
int power_limit(struct char_data *ch, int num)
{
  int e = effective_level(magic_caster_level(ch, num));

  return e + (has_feat(ch, FEAT_OVERCHANNEL) ? (e - 9) / 3 : 0);
}

/* How many powers a psion may know, from the SRD's table. */
int powers_earned(struct char_data *ch)
{
  static const int known[] = { 0, 3, 5, 7, 9, 11, 13, 15, 17, 19, 21,
                               22, 24, 25, 27, 28, 30, 31, 33, 34, 36 };

  if (!IS_PSION(ch) || GET_LEVEL(ch) < 1)
    return 0;

  return known[MIN(20, effective_level(GET_LEVEL(ch)))];
}

int powers_known(struct char_data *ch)
{
  int i, count = 0;

  if (IS_NPC(ch))
    return 0;
  for (i = FIRST_POWER; i <= LAST_POWER; i++)
    count += (GET_SKILL(ch, i) > 0);

  return count;
}

int powers_unspent(struct char_data *ch)
{
  return MAX(0, powers_earned(ch) - powers_known(ch));
}

/* Power points gained with each level: more for a psion, and the wise and the
 * hardy gain more whatever their class. */
int psp_per_level(struct char_data *ch)
{
  return (GET_CLASS(ch) == CLASS_PSION ? 4 : 1) +
         MAX(0, ability_mod(ch->real_abils.wis) + ability_mod(ch->real_abils.con));
}

/* The SRD's 10 + power level + Intelligence, and one more for every 2 points
 * put into a power that does damage. Someone who has a power from a legacy uses
 * whatever ability their own magic does. An object knows only as much as it
 * must. */
int powers_save_dc(struct char_data *ch, const struct power_info *power, int points)
{
  int ability = (IS_PSION(ch) || manifesting.points > 0) ? casting_ability_mod(ch) : power->level / 2;

  return 10 + power->level + ability + manifesting.dc_bonus +
         MAX(0, points - power_cost(power->level)) / 2;
}

/* Tell the spell system about every power, which is what lets them be found by
 * name, aimed, put in objects and wear off. */
void assign_powers(void)
{
  const struct power_info *power;
  struct spell_info_type *info;
  int i, chclass;

  for (i = 0; i < NUM_POWERS; i++) {
    power = &power_table[i];
    if (power->num != FIRST_POWER + i) {
      log("SYSERR: Power table out of order at %s.", power->name);
      exit(1);
    }
    info = &spell_info[power->num];
    for (chclass = 0; chclass < NUM_CLASSES; chclass++)
      info->min_level[chclass] = LVL_IMMORT;
    info->min_level[CLASS_PSION] = power_min_level(power->level);
    info->mana_min = info->mana_max = info->mana_change = 0;
    info->min_position = POS_FIGHTING;
    info->targets = power->targets;
    info->violent = power->violent;
    info->routines = power->routines;
    info->name = power->name;
    info->wear_off_msg = power->wear_off;
  }
}

/* How many steps of augmenting the points spent have bought. */
static int augment_steps(const struct power_info *power, int points)
{
  if (!power->aug_cost)
    return 0;

  return MAX(0, points - power_cost(power->level)) / power->aug_cost;
}

static int roll_power(const struct power_info *power, int points)
{
  int num = power->dice + augment_steps(power, points) * power->aug_dice;

  return meta_apply_dice(manifesting.meta, num, power->sides, power->per_die * num);
}

/* Damage one creature. -1 if it died, otherwise the damage. */
static int power_damage(struct char_data *ch, struct char_data *victim,
                        const struct power_info *power, int points, int dam)
{
  int dc = powers_save_dc(ch, power, points), result;

  if (power->touch && !ranged_touch(ch, victim))
    return damage(ch, victim, 0, power->num);

  switch (power->num) {
  case POWER_DISINTEGRATE:
    if (saving_throw_vs(victim, SAVE_FORT, dc, power->num))
      dam = MIN(dam, meta_apply_dice(manifesting.meta, 5, 6, 0));
    break;
  case POWER_PSYCHIC_CRUSH:
    if (saving_throw_vs(victim, SAVE_WILL, dc, power->num))
      dam /= 4;
    break;
  default:
    if (power->save >= 0)
      dam = save_for_damage(victim, dam, power->save, dc, power->num, power->save_half);
    break;
  }

  result = damage(ch, victim, dam, power->num);

  if (result > 0 && power->num == POWER_ASSIMILATE && !DEAD(ch)) {
    GET_HIT(ch) = MIN(GET_MAX_HIT(ch), GET_HIT(ch) + result / 2);
    send_to_char(ch, "Strength floods into you from your victim.\r\n");
  }
  if (result > 0 && !DEAD(victim) && GET_POS(victim) == POS_FIGHTING &&
      (power->num == POWER_ENERGY_PUSH || power->num == POWER_TORNADO_BLAST) &&
      !MOB_FLAGGED(victim, MOB_NOBASH) &&
      roll_d20() + ability_mod(GET_STR(victim)) + race_stability(victim) < dc) {
    act("$N is thrown from $S feet!", FALSE, ch, 0, victim, TO_CHAR);
    act("You are thrown from your feet!", FALSE, ch, 0, victim, TO_VICT);
    act("$N is thrown from $S feet!", FALSE, ch, 0, victim, TO_NOTVICT);
    GET_POS(victim) = POS_SITTING;
    if (IS_NPC(victim))
      WAIT_STATE(victim, PULSE_VIOLENCE);
  }

  return result;
}

/* Put one power's effect on someone, in place of any they had already. */
static void power_affect(struct char_data *victim, int num, int location, int modifier,
                         int duration, int bit)
{
  struct affected_type af;

  if (manifesting.meta == META_EXTEND)
    duration *= 2;

  new_affect(&af);
  af.spell = num;
  af.location = location;
  af.modifier = MIN(modifier, 100);
  af.duration = duration;
  if (bit)
    SET_BIT_AR(af.bitvector, bit);
  affect_to_char(victim, &af);
}

/* Powers whose whole effect lasts a while. e is the manifester's SRD level. */
static void power_effect(int e, struct char_data *ch, struct char_data *victim,
                         const struct power_info *power, int points)
{
  static const int ability_applies[NUM_ABILITIES] = {
    APPLY_STR, APPLY_DEX, APPLY_CON, APPLY_INT, APPLY_WIS, APPLY_CHA
  };
  int steps = augment_steps(power, points), num = power->num, i;
  int dc = powers_save_dc(ch, power, points);
  /* A game hour is 75 seconds. */
  int minutes = 2 + e, hours = 12 + e;

  if (power->violent) {
    if (power->touch && !ranged_touch(ch, victim)) {
      act("You miss $N!", FALSE, ch, 0, victim, TO_CHAR);
      act("$n flings something at you, and misses!", FALSE, ch, 0, victim, TO_VICT);
      engage(ch, victim);
      return;
    }
    if (power->save >= 0 && !power->save_half && saving_throw_vs(victim, power->save, dc, num)) {
      act("$N shrugs it off.", FALSE, ch, 0, victim, TO_CHAR);
      act("$n reaches for your mind, and you shrug it off.", FALSE, ch, 0, victim, TO_VICT);
      engage(ch, victim);
      return;
    }
  }

  if (num != POWER_EGO_WHIP && num != POWER_MINDWIPE)
    affect_from_char(victim, num);

  switch (num) {
  case POWER_VIGOR:
    i = 5 * points;
    GET_HIT(victim) = MIN(GET_HIT(victim), GET_MAX_HIT(victim));
    power_affect(victim, num, APPLY_HIT, i, minutes, 0);
    GET_HIT(victim) += MIN(i, 100);
    send_to_char(victim, "Life surges through you.\r\n");
    break;

  case POWER_INERTIAL_ARMOR:
    power_affect(victim, num, APPLY_AC_ARMOR, 4 + steps, hours, 0);
    send_to_char(victim, "Your mind weaves a field of force around you.\r\n");
    break;

  case POWER_FORCE_SCREEN:
    power_affect(victim, num, APPLY_AC_SHIELD, 4 + steps, minutes, 0);
    send_to_char(victim, "An invisible shield of force takes shape before you.\r\n");
    break;

  case POWER_DEFENSIVE_PRECOGNITION:
    power_affect(victim, num, APPLY_AC, 1 + steps, minutes, 0);
    power_affect(victim, num, APPLY_SAVE_FORT, 1 + steps, minutes, 0);
    power_affect(victim, num, APPLY_SAVE_REF, 1 + steps, minutes, 0);
    power_affect(victim, num, APPLY_SAVE_WILL, 1 + steps, minutes, 0);
    send_to_char(victim, "You see danger a moment before it comes.\r\n");
    break;

  case POWER_OFFENSIVE_PRECOGNITION:
    power_affect(victim, num, APPLY_HITROLL, 1 + steps, minutes, 0);
    send_to_char(victim, "You see openings a moment before they come.\r\n");
    break;

  case POWER_OFFENSIVE_PRESCIENCE:
    power_affect(victim, num, APPLY_DAMROLL, 2 + steps, minutes, 0);
    send_to_char(victim, "You see just where a blow will hurt most.\r\n");
    break;

  case POWER_DEMORALIZE:
    power_affect(victim, num, APPLY_HITROLL, -2, 1, 0);
    power_affect(victim, num, APPLY_SAVE_FORT, -2, 1, 0);
    power_affect(victim, num, APPLY_SAVE_REF, -2, 1, 0);
    power_affect(victim, num, APPLY_SAVE_WILL, -2, 1, 0);
    act("Dread takes hold of $N.", FALSE, ch, 0, victim, TO_CHAR);
    act("Dread takes hold of you.", FALSE, ch, 0, victim, TO_VICT);
    break;

  case POWER_ENTANGLING_ECTOPLASM:
    power_affect(victim, num, APPLY_HITROLL, -2, 1, 0);
    power_affect(victim, num, APPLY_DEX, -4, 1, 0);
    act("You cover $N in clinging ectoplasm.", FALSE, ch, 0, victim, TO_CHAR);
    act("$n covers you in clinging ectoplasm!", FALSE, ch, 0, victim, TO_VICT);
    act("$n covers $N in clinging ectoplasm.", FALSE, ch, 0, victim, TO_NOTVICT);
    break;

  case POWER_EGO_WHIP:
    i = roll_power(power, points);
    if (saving_throw_vs(victim, SAVE_WILL, dc, num)) {
      i /= 2;
      act("$N flinches.", FALSE, ch, 0, victim, TO_CHAR);
    } else {
      act("$N reels, lost in self-doubt.", FALSE, ch, 0, victim, TO_CHAR);
      act("$N reels, lost in self-doubt.", FALSE, ch, 0, victim, TO_NOTVICT);
    }
    send_to_char(victim, "A lash of scorn tears at your sense of self!\r\n");
    if (i > 0)
      power_affect(victim, num, APPLY_CHA, -i, 4, 0);
    engage(ch, victim);
    if (i > 0)
      stun_char(victim, 1);
    return;

  case POWER_BIOFEEDBACK:
    power_affect(victim, num, APPLY_DR, 2 + steps, minutes, 0);
    send_to_char(victim, "You take charge of your body. Blows will trouble you less.\r\n");
    break;

  case POWER_ANIMAL_AFFINITY:
    for (i = 0; i < NUM_ABILITIES; i++)
      if (!strn_cmp(manifesting.target, ability_abbrevs[i], 3))
        break;
    if (i == NUM_ABILITIES)
      i = ABIL_STR;
    power_affect(victim, num, ability_applies[i], 4, minutes, 0);
    send_to_char(victim, "You take on something of the beasts. Your %s grows.\r\n",
        ability_names[i]);
    break;

  case POWER_MENTAL_BARRIER:
    power_affect(victim, num, APPLY_AC, 4 + steps, MAX(1, e / 5), 0);
    send_to_char(victim, "You throw up a wall of thought.\r\n");
    break;

  case POWER_TOUCHSIGHT:
    power_affect(victim, num, APPLY_NONE, 0, minutes, AFF_SENSE_LIFE);
    power_affect(victim, num, APPLY_NONE, 0, minutes, AFF_DETECT_INVIS);
    power_affect(victim, num, APPLY_NONE, 0, minutes, AFF_INFRAVISION);
    send_to_char(victim, "You feel the shape of everything around you.\r\n");
    break;

  case POWER_MINDWIPE:
    affect_from_char(victim, num);
    i = 2 + steps;
    if (manifesting.meta == META_EMPOWER)
      i = i * 3 / 2;
    power_affect(victim, num, APPLY_HITROLL, -i, 12, 0);
    power_affect(victim, num, APPLY_SAVE_FORT, -i, 12, 0);
    power_affect(victim, num, APPLY_SAVE_REF, -i, 12, 0);
    power_affect(victim, num, APPLY_SAVE_WILL, -i, 12, 0);
    act("You tear years out of $N's memory.", FALSE, ch, 0, victim, TO_CHAR);
    act("$n tears years out of your memory!", FALSE, ch, 0, victim, TO_VICT);
    act("$N looks about, bewildered.", FALSE, ch, 0, victim, TO_NOTVICT);
    engage(ch, victim);
    /* Each negative level is worth 5 hit points. */
    damage(ch, victim, 5 * i, num);
    return;

  case POWER_FLY:
    power_affect(victim, num, APPLY_NONE, 0, minutes, AFF_FLYING);
    send_to_char(victim, "Your thoughts lift you from the ground.\r\n");
    act("$n rises into the air.", TRUE, victim, 0, 0, TO_ROOM);
    break;

  case POWER_AURA_SIGHT:
    power_affect(victim, num, APPLY_NONE, 0, minutes, AFF_DETECT_ALIGN);
    power_affect(victim, num, APPLY_NONE, 0, minutes, AFF_DETECT_MAGIC);
    send_to_char(victim, "Everything around you takes on an aura.\r\n");
    break;

  case POWER_TRUE_SEEING:
    power_affect(victim, num, APPLY_NONE, 0, minutes, AFF_DETECT_INVIS);
    power_affect(victim, num, APPLY_NONE, 0, minutes, AFF_SENSE_LIFE);
    power_affect(victim, num, APPLY_NONE, 0, minutes, AFF_INFRAVISION);
    power_affect(victim, num, APPLY_NONE, 0, minutes, AFF_DETECT_ALIGN);
    power_affect(victim, num, APPLY_NONE, 0, minutes, AFF_DETECT_MAGIC);
    send_to_char(victim, "You see things as they are.\r\n");
    break;

  case POWER_IRON_BODY:
    power_affect(victim, num, APPLY_DR, 15, minutes, 0);
    power_affect(victim, num, APPLY_STR, 6, minutes, 0);
    power_affect(victim, num, APPLY_DEX, -6, minutes, 0);
    send_to_char(victim, "Your body turns to living iron.\r\n");
    act("$n's body turns to living iron.", TRUE, victim, 0, 0, TO_ROOM);
    break;
  }

  if (power->violent)
    engage(ch, victim);
}

/* Leave the room by a direction that was named, or by any. FALSE if ch has not
 * moved. */
bool dimension_door(struct char_data *ch, const char *where)
{
  struct char_data *foe, *next;
  char arg[MAX_INPUT_LENGTH], line[MAX_INPUT_LENGTH];
  int dir = -1, i;

  strlcpy(line, where, sizeof(line));
  one_argument(line, arg);
  if (*arg) {
    dir = search_block(arg, dirs, FALSE);
    if (dir < 0)
      dir = search_block(arg, autoexits, FALSE);
  } else {
    for (i = 0; i < 20 && dir < 0; i++) {
      dir = rand_number(0, DIR_COUNT - 1);
      if (!EXIT(ch, dir) || EXIT(ch, dir)->to_room == NOWHERE ||
          ROOM_FLAGGED(EXIT(ch, dir)->to_room, ROOM_DEATH))
        dir = -1;
    }
  }

  if (dir < 0 || dir >= DIR_COUNT || !EXIT(ch, dir) || EXIT(ch, dir)->to_room == NOWHERE) {
    send_to_char(ch, "There is nothing in that direction to step to.\r\n");
    return FALSE;
  }

  send_to_char(ch, "You fold the space before you, and step through.\r\n");
  act("The air folds around $n.", TRUE, ch, 0, 0, TO_ROOM);
  for (foe = world[IN_ROOM(ch)].people; foe; foe = next) {
    next = foe->next_in_room;
    if (FIGHTING(foe) == ch)
      stop_fighting(foe);
  }
  if (FIGHTING(ch))
    stop_fighting(ch);
  return do_simple_move(ch, dir, TRUE) != 0;
}

/* Heal ch, who may have been dying. */
static void power_heal(struct char_data *ch, int amount)
{
  int old_position = GET_POS(ch);

  GET_HIT(ch) = MAX(GET_HIT(ch), MIN(GET_MAX_HIT(ch), GET_HIT(ch) + amount));
  update_pos(ch);
  stabilize(ch);
  check_rescue_on_recovery(ch, ch, old_position);
  send_to_char(ch, "Your wounds close as you will them to.\r\n");
}

/* Everyone a power that needs no target reaches. */
static void power_area(int e, struct char_data *ch, const struct power_info *power, int points)
{
  struct char_data *tch, *next;

  send_to_char(ch, "You throw your mind wide open.\r\n");
  begin_rescue_action();
  for (tch = world[IN_ROOM(ch)].people; tch; tch = next) {
    next = tch->next_in_room;
    if (!area_target(ch, tch))
      continue;
    if (power->dice)
      power_damage(ch, tch, power, points, roll_power(power, points));
    else
      power_effect(e, ch, tch, power, points);
    if (DEAD(ch))
      break;
  }
  end_rescue_action();
}

/* Energy missile finds more enemies; energy current leaps to one. */
static void power_chain(struct char_data *ch, struct char_data *victim,
                        const struct power_info *power, int points, int count, int divide)
{
  struct char_data *tch, *next;

  for (tch = world[IN_ROOM(ch)].people; tch && count > 0; tch = next) {
    next = tch->next_in_room;
    if (tch == victim || !area_target(ch, tch) || !FIGHTING(tch))
      continue;
    if (FIGHTING(tch) != ch && !(GROUP(ch) && GROUP(FIGHTING(tch)) == GROUP(ch)))
      continue;
    count--;
    power_damage(ch, tch, power, points, roll_power(power, points) / divide);
    if (DEAD(ch))
      return;
  }
}

/* A power takes effect. level is on the 50-level scale. */
void manifest_power(int level, struct char_data *ch, struct char_data *victim, int num)
{
  const struct power_info *power = get_power(num);
  int e = effective_level(level), points = manifesting.points;

  if (!power || !ch)
    return;
  /* From an object, which spends as much as its level allows. */
  if (points < power_cost(power->level))
    points = MAX(e, power_cost(power->level));
  if (IS_SET(power->targets, TAR_SELF_ONLY) || num == POWER_ANIMAL_AFFINITY ||
      num == POWER_DIMENSION_DOOR)
    victim = ch;

  if (IS_SET(power->routines, MAG_AREAS)) {
    power_area(e, ch, power, points);
    return;
  }
  if (!victim || DEAD(victim))
    return;

  if (IS_SET(power->routines, MAG_DAMAGE)) {
    bool here = IN_ROOM(ch) == IN_ROOM(victim);

    power_damage(ch, victim, power, points, roll_power(power, points));
    if (DEAD(ch) || !here)
      return;
    if (num == POWER_ENERGY_MISSILE)
      power_chain(ch, victim, power, points, 4, 1);
    else if (num == POWER_ENERGY_CURRENT)
      power_chain(ch, victim, power, points, 1, 2);
    return;
  }
  if (IS_SET(power->routines, MAG_AFFECTS)) {
    power_effect(e, ch, victim, power, points);
    return;
  }

  switch (num) {
  case POWER_BODY_ADJUSTMENT:
    power_heal(victim, roll_power(power, points));
    break;
  case POWER_TRUE_METABOLISM:
    power_heal(victim, meta_apply_dice(manifesting.meta, 0, 0, 10 * e));
    break;
  case POWER_SUSTENANCE:
    if (!IS_NPC(victim)) {
      if (GET_COND(victim, HUNGER) >= 0)
        GET_COND(victim, HUNGER) = 24;
      if (GET_COND(victim, THIRST) >= 0)
        GET_COND(victim, THIRST) = 24;
    }
    send_to_char(victim, "Your body finds that it needs nothing.\r\n");
    break;
  case POWER_CHARM:
    spell_charm(level, ch, victim, NULL);
    break;
  case POWER_DISPEL_PSIONICS:
    dispel_affects(ch, victim, level, points - power_cost(power->level) +
        (skill_chance(ch, SKILL_PSICRAFT) >= 25 ? 2 : 0));
    break;
  case POWER_TELEPORT:
    spell_recall(level, ch, victim, NULL);
    break;
  case POWER_DIMENSION_DOOR:
    dimension_door(ch, manifesting.target);
    break;
  }
}

/* Use ch's own power points for a psionic item, if they have them. TRUE if the
 * item has nothing to pay for. */
bool power_device(struct char_data *ch, struct obj_data *obj, int num)
{
  const struct power_info *power = get_power(num);
  int cost;

  if (!power || IS_NPC(ch))
    return FALSE;

  cost = power_cost(power->level);
  if (skill_chance(ch, SKILL_USE_PSIONIC_DEVICE) >= rand_number(1, 101))
    cost = (cost + 1) / 2;
  if (GET_PSP(ch) < cost)
    return FALSE;

  GET_PSP(ch) -= cost;
  act("You feed $p with your own mind.", FALSE, ch, obj, 0, TO_CHAR);
  return TRUE;
}

/* Everyone sees that something is happening. Those who know psicraft see what. */
static void show_manifesting(struct char_data *ch, const struct power_info *power)
{
  struct char_data *i;
  char buf[MAX_STRING_LENGTH];

  for (i = world[IN_ROOM(ch)].people; i; i = i->next_in_room) {
    if (i == ch || !i->desc || !AWAKE(i))
      continue;
    if (IS_PSION(i) || skill_chance(i, SKILL_PSICRAFT) >= rand_number(1, 101)) {
      snprintf(buf, sizeof(buf), "$n's eyes gleam, and you recognize the %s power.", power->name);
      act(buf, TRUE, ch, 0, i, TO_VICT);
    } else
      act("$n's eyes gleam, and the air hums.", TRUE, ch, 0, i, TO_VICT);
  }
}

/* What a metapsionic feat adds to the price. */
static int meta_points(int meta)
{
  static const int points[NUM_META] = { 0, 2, 2, 4, 6, 6 };

  return points[meta];
}

/* Take "+5" or "+max" off the end of a line. -1 is as much as possible. */
static int take_augment(char *line)
{
  char *plus = strrchr(line, '+');
  int extra;

  if (!plus || (plus > line && !isspace(plus[-1])))
    return 0;
  if (!strn_cmp(plus + 1, "max", 3))
    extra = -1;
  else if (isdigit(plus[1]))
    extra = MIN(atoi(plus + 1), 1000);
  else
    return 0;

  *plus = '\0';
  return extra;
}

/* manifest 'power' [target] [+points] */
ACMD(do_manifest)
{
  struct char_data *tch = NULL;
  struct obj_data *tobj = NULL;
  const struct power_info *power;
  char name[MAX_INPUT_LENGTH], rest[MAX_INPUT_LENGTH], *start, *end;
  int num, extra, cost, total, limit, meta, times = 1;
  bool quick;

  if (IS_NPC(ch))
    return;

  skip_spaces(&argument);
  if (!*argument) {
    send_to_char(ch, "Usage: manifest '<power>' [target] [+<extra power points> | +max]\r\n");
    return;
  }

  /* The quotes can be left out around a single word. */
  strlcpy(rest, argument, sizeof(rest));
  if (*rest == '\'' && (end = strchr(rest + 1, '\''))) {
    *end = '\0';
    strlcpy(name, rest + 1, sizeof(name));
    start = end + 1;
  } else
    start = one_argument(*rest == '\'' ? rest + 1 : rest, name);
  memmove(rest, start, strlen(start) + 1);
  extra = take_augment(rest);

  for (num = FIRST_POWER; num <= LAST_POWER; num++)
    if (magic_known(ch, num) && !str_cmp(name, power_table[num - FIRST_POWER].name))
      break;
  if (num > LAST_POWER)
    for (num = FIRST_POWER; num <= LAST_POWER; num++)
      if (magic_known(ch, num) && *name && is_abbrev(name, power_table[num - FIRST_POWER].name))
        break;
  if (num > LAST_POWER) {
    num = find_skill_num(name);
    if (!*name || !IS_POWER(num))
      send_to_char(ch, "Manifest what?\r\n");
    else
      send_to_char(ch, "You do not know the power of %s.\r\n", skill_name(num));
    return;
  }
  power = get_power(num);

  if (GET_POS(ch) < POS_FIGHTING) {
    send_to_char(ch, "You must be on your feet to gather your thoughts.\r\n");
    return;
  }

  meta = GET_METAMAGIC(ch);
  if (!has_feat(ch, meta_feat(ch, meta, TRUE)))
    meta = META_NONE;
  if (meta != META_NONE && !PSI_FOCUS(ch)) {
    send_to_char(ch, "You must be psionically focused for that. See 'concentrate'.\r\n");
    return;
  }
  quick = (meta == META_QUICKEN);
  if (quick && FIGHTING(ch) && ch->char_specials.quickened) {
    send_to_char(ch, "You can only do one quickened thing in a round.\r\n");
    return;
  }

  /* No power can use more points than its manifester has levels. */
  limit = power_limit(ch, num);
  cost = power_cost(power->level);
  if (extra && !power->aug_cost) {
    send_to_char(ch, "More power points would not make that any stronger.\r\n");
    return;
  }
  if (extra < 0)
    extra = MAX(0, MIN(limit, GET_LEVEL(ch) < LVL_IMMORT ? GET_PSP(ch) : limit) -
        cost - meta_points(meta));
  total = cost + extra + meta_points(meta);
  if (total > limit) {
    send_to_char(ch, "You cannot put more than %d power point%s into anything yet; that is %d.\r\n",
        limit, limit == 1 ? "" : "s", total);
    return;
  }
  if (GET_PSP(ch) < total && GET_LEVEL(ch) < LVL_IMMORT) {
    send_to_char(ch, "You need %d power point%s for that, and have %d.\r\n",
        total, total == 1 ? "" : "s", GET_PSP(ch));
    return;
  }

  start = rest;
  skip_spaces(&start);
  if (!find_magic_target(ch, num, start, &tch, &tobj, "manifest that"))
    return;
  if (tch && tch != ch && IS_SET(power->targets, TAR_SELF_ONLY)) {
    send_to_char(ch, "You can only manifest that on yourself.\r\n");
    return;
  }
  if (tch == ch && IS_SET(power->targets, TAR_NOT_SELF)) {
    send_to_char(ch, "You cannot manifest that on yourself.\r\n");
    return;
  }
  if (AFF_FLAGGED(ch, AFF_CHARM) && ch->master == tch && power->violent) {
    send_to_char(ch, "You are afraid you might hurt your master!\r\n");
    return;
  }

  if (!quick && casting_disrupted(ch, tch, has_feat(ch, FEAT_COMBAT_MANIFESTATION) ? 4 : 0, TRUE)) {
    WAIT_STATE(ch, PULSE_VIOLENCE);
    GET_PSP(ch) = MAX(0, GET_PSP(ch) - total / 2);
    return;
  }

  if (GET_LEVEL(ch) < LVL_IMMORT)
    GET_PSP(ch) -= total;
  if (quick)
    ch->char_specials.quickened = TRUE;
  else {
    use_action(ch);
    WAIT_STATE(ch, PULSE_VIOLENCE);
  }

  manifesting.points = cost + extra;
  manifesting.meta = meta;
  manifesting.dc_bonus = 0;
  strlcpy(manifesting.target, start, sizeof(manifesting.target));
  if (meta != META_NONE)
    PSI_FOCUS(ch) = FALSE;
  else if (power->violent && spend_focus(ch, FOCUS_ENDOWMENT))
    manifesting.dc_bonus = has_feat(ch, FEAT_GREATER_ENDOWMENT) ? 2 : 1;
  if (meta == META_TWIN)
    times = 2;

  if (!power->violent && !IS_SET(power->routines, MAG_AREAS))
    send_to_char(ch, "%s", CONFIG_OK);
  begin_rescue_action();
  show_manifesting(ch, power);
  while (times-- > 0) {
    if (DEAD(ch) || (tch && (DEAD(tch) || IN_ROOM(tch) != IN_ROOM(ch))))
      break;
    if (call_magic(ch, tch, tobj, num, magic_caster_level(ch, num), CAST_SPELL) <= 0)
      break;
  }
  end_rescue_action();
  memset(&manifesting, 0, sizeof(manifesting));
}

/* Gather psionic focus. */
ACMD(do_concentrate)
{
  int bonus;

  if (IS_NPC(ch))
    return;
  if (PSI_FOCUS(ch)) {
    send_to_char(ch, "You are focused already.\r\n");
    return;
  }
  if (GET_PSP(ch) < 1) {
    send_to_char(ch, "You have no power points left to focus.\r\n");
    return;
  }
  if (FIGHTING(ch) && !has_feat(ch, FEAT_PSIONIC_MEDITATION)) {
    send_to_char(ch, "You cannot find the calm for that in the middle of a fight!\r\n");
    return;
  }

  if (!has_feat(ch, FEAT_PSIONIC_MEDITATION))
    WAIT_STATE(ch, PULSE_VIOLENCE);
  else if (FIGHTING(ch)) {
    use_action(ch);
    WAIT_STATE(ch, PULSE_VIOLENCE);
  }

  bonus = concentration_bonus(ch) + (has_feat(ch, FEAT_NARROW_MIND) ? 4 : 0);
  if (roll_d20() + bonus < FOCUS_DC) {
    send_to_char(ch, "Your thoughts will not hold still.\r\n");
    return;
  }

  PSI_FOCUS(ch) = TRUE;
  send_to_char(ch, "Your thoughts gather to a single point. You are psionically focused.\r\n");
}

static const struct { int use, feat; } focus_needs[] = {
  { FOCUS_WEAPON,    FEAT_PSIONIC_WEAPON },
  { FOCUS_IMPACT,    FEAT_DEEP_IMPACT },
  { FOCUS_ENDOWMENT, FEAT_PSIONIC_ENDOWMENT },
};

/* focus [weapon | impact | endowment | off] */
ACMD(do_focus)
{
  char arg[MAX_INPUT_LENGTH];
  size_t i;

  if (IS_NPC(ch))
    return;
  one_argument(argument, arg);

  if (!*arg) {
    send_to_char(ch, "You are %sfocused, and will spend your focus on %s.\r\n",
        PSI_FOCUS(ch) ? "" : "not ", focus_names[(int) GET_FOCUS_USE(ch)]);
    return;
  }
  if (is_abbrev(arg, "off") || is_abbrev(arg, "nothing") || is_abbrev(arg, "none")) {
    GET_FOCUS_USE(ch) = FOCUS_NOTHING;
    send_to_char(ch, "You will hold on to your focus.\r\n");
    return;
  }
  for (i = 0; i < sizeof(focus_needs) / sizeof(*focus_needs); i++)
    if (is_abbrev(arg, focus_names[focus_needs[i].use])) {
      if (!has_feat(ch, focus_needs[i].feat)) {
        send_to_char(ch, "You need the %s feat for that.\r\n", feat_table[focus_needs[i].feat].name);
        return;
      }
      GET_FOCUS_USE(ch) = focus_needs[i].use;
      send_to_char(ch, "You will spend your focus on %s.\r\n", focus_names[focus_needs[i].use]);
      return;
    }

  send_to_char(ch, "Usage: focus [weapon | impact | endowment | off]\r\n");
}

/* powers, or powers <name> */
ACMD(do_powers)
{
  const struct power_info *power;
  char buf[MAX_STRING_LENGTH];
  size_t len = 0;
  int i, num, limit = 0;

  if (IS_NPC(ch))
    return;
  skip_spaces(&argument);

  if (*argument) {
    num = find_skill_num(argument);
    if (!(power = get_power(num))) {
      send_to_char(ch, "There is no such power.\r\n");
      return;
    }
    send_to_char(ch, "%s: level %d, %d power point%s, for psions of level %d.\r\n%s.\r\n",
        power->name, power->level, power_cost(power->level), power->level > 1 ? "s" : "",
        power_min_level(power->level), power->summary);
    return;
  }

  for (num = FIRST_POWER; num <= LAST_POWER; num++)
    if (magic_known(ch, num))
      limit = MAX(limit, power_limit(ch, num));

  len += snprintf(buf + len, sizeof(buf) - len, "You have %d of %d power points", GET_PSP(ch), GET_MAX_PSP(ch));
  if (limit)
    len += snprintf(buf + len, sizeof(buf) - len, ", and can put %d into one power", limit);
  len += snprintf(buf + len, sizeof(buf) - len, ".%s\r\n", PSI_FOCUS(ch) ? " You are focused." : "");
  for (i = 0; i < NUM_POWERS && len < sizeof(buf); i++) {
    power = &power_table[i];
    if (magic_known(ch, power->num))
      len += snprintf(buf + len, sizeof(buf) - len, "%2d pp  %-26s %s\r\n",
          power_cost(power->level), power->name, power->summary);
  }
  if (!limit)
    len += snprintf(buf + len, sizeof(buf) - len, "You know no powers.\r\n");
  if (powers_unspent(ch) && len < sizeof(buf))
    snprintf(buf + len, sizeof(buf) - len,
        "You can learn %d more. See 'train powers' at a guildmaster.\r\n", powers_unspent(ch));

  page_string(ch->desc, buf, TRUE);
}

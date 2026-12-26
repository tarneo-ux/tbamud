/**************************************************************************
*  File: d20.c                                             Part of tbaMUD *
*  Usage: The 3.5 SRD arithmetic, in one place.                           *
*                                                                         *
*  All rights reserved.  See license for complete information.            *
**************************************************************************/

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "spells.h"
#include "d20.h"
#include "feats.h"
#include "race.h"

const char *ability_names[] = {
  "Strength", "Dexterity", "Constitution", "Intelligence", "Wisdom",
  "Charisma", "\n"
};

const char *ability_abbrevs[] = {
  "Str", "Dex", "Con", "Int", "Wis", "Cha", "\n"
};

const char *save_names[] = { "Fortitude", "Reflex", "Will", "\n" };

/* In the order of the SIZE_ defines in structs.h, which start at -4. */
const char *size_names[] = {
  "Fine", "Diminutive", "Tiny", "Small", "Medium", "Large", "Huge",
  "Gargantuan", "Colossal", "\n"
};

/* In the order of the CRIT_ defines. */
const char *crit_type_names[] = {
  "20/x2", "19-20/x2", "18-20/x2", "20/x3", "20/x4", "17-20/x2", "15-20/x2",
  "19-20/x3", "19-20/x4",
  "\n"
};

/* Division that rounds down for negative numbers too. */
static int floor_div(int num, int den)
{
  int q = num / den;

  return ((num % den) < 0) ? q - 1 : q;
}

/* (score - 10) / 2, rounded down: 8 is -1 and 7 is -2. */
int ability_mod(int score)
{
  return floor_div(score - 10, 2);
}

/* The SRD-equivalent level. The game has 50 mortal levels to the SRD's 20, so
 * a level counts for two fifths of one, and never for less than a whole first
 * level: a new character is a level 1 character by the book. */
int effective_level(int level)
{
  return MAX(1, level * 2 / 5);
}

int base_attack_bonus(int chclass, int level)
{
  int e = effective_level(level);

  switch (chclass) {
  case CLASS_WARRIOR:
  case CLASS_PALADIN:
  case CLASS_RANGER:
  case CLASS_MONK:
    return e;
  case CLASS_CLERIC:
  case CLASS_THIEF:
  case CLASS_WARLOCK:
    return e * 3 / 4;
  default:
    return e / 2;
  }
}

int base_save_bonus(int chclass, int save, int level)
{
  int e = effective_level(level);
  bool good = FALSE;

  switch (chclass) {
  case CLASS_WARRIOR:
  case CLASS_PALADIN:
    good = (save == SAVE_FORT);
    break;
  case CLASS_RANGER:
    good = (save == SAVE_FORT || save == SAVE_REF);
    break;
  case CLASS_MONK:
    good = TRUE;
    break;
  case CLASS_THIEF:
    good = (save == SAVE_REF);
    break;
  case CLASS_CLERIC:
    good = (save == SAVE_FORT || save == SAVE_WILL);
    break;
  case CLASS_MAGIC_USER:
  case CLASS_PSION:
  case CLASS_WARLOCK:
    good = (save == SAVE_WILL);
    break;
  }

  return good ? 2 + e / 2 : e / 3;
}

int hit_die(int chclass)
{
  switch (chclass) {
  case CLASS_WARRIOR:
  case CLASS_PALADIN:
  case CLASS_RANGER:
    return 10;
  case CLASS_MONK:
  case CLASS_CLERIC:
  case CLASS_PSION:
  case CLASS_WARLOCK:
    return 8;
  case CLASS_THIEF:
    return 6;
  default:
    return 4;
  }
}

/* Added to both attack rolls and armor class. */
int size_modifier(int size)
{
  static const int mods[] = { 8, 4, 2, 1, 0, -1, -2, -4, -8 };

  return mods[MAX(SIZE_FINE, MIN(SIZE_COLOSSAL, size)) - SIZE_FINE];
}

/* The SRD's maximum heavy load in pounds. Past 29, ten more points of
 * strength carry four times as much. */
int max_load(int strength)
{
  static const int load[] = {
      0,  10,  20,  30,  40,  50,  60,  70,  80,   90,
    100, 115, 130, 150, 175, 200, 230, 260, 300,  350,
    400, 460, 520, 600, 700, 800, 920, 1040, 1200, 1400
  };
  int factor = 1;

  for (strength = MAX(0, MIN(ABILITY_MAX, strength)); strength > 29; strength -= 10)
    factor *= 4;

  return load[strength] * factor;
}

/* Points to raise a score from 8, or -1 if it cannot be bought. */
int point_buy_cost(int score)
{
  static const int cost[] = { 0, 1, 2, 3, 4, 5, 6, 8, 10, 13, 16 };

  if (score < POINT_BUY_MIN || score > POINT_BUY_MAX)
    return -1;

  return cost[score - POINT_BUY_MIN];
}

/* The lowest natural roll that threatens a critical hit. */
int crit_threat(int crit_type)
{
  static const int threat[NUM_CRIT_TYPES] = { 20, 19, 18, 20, 20, 17, 15, 19, 19 };

  return (crit_type < 0 || crit_type >= NUM_CRIT_TYPES) ? 20 : threat[crit_type];
}

int crit_multiplier(int crit_type)
{
  static const int mult[NUM_CRIT_TYPES] = { 2, 2, 2, 3, 4, 2, 2, 3, 4 };

  return (crit_type < 0 || crit_type >= NUM_CRIT_TYPES) ? 2 : mult[crit_type];
}

const char *crit_type_name(int crit_type)
{
  return crit_type_names[(crit_type < 0 || crit_type >= NUM_CRIT_TYPES) ? CRIT_20_X2 : crit_type];
}

/* Attacks in a round. The SRD takes these from base attack bonus; here they
 * are Extra Attack feats that come with class levels. The levels are on the
 * 50-level scale, like effective_level(). */
int class_attacks(int chclass, int level)
{
  switch (chclass) {
  case CLASS_WARRIOR:
  case CLASS_PALADIN:
  case CLASS_RANGER:
    return 1 + (level >= 15) + (level >= 28) + (level >= 40);
  case CLASS_CLERIC:
  case CLASS_THIEF:
  case CLASS_MONK:
  case CLASS_WARLOCK:
    return 1 + (level >= 20) + (level >= 38);
  default:
    return 1 + (level >= 30);
  }
}

sbyte *ability_score(struct char_ability_data *abils, int which)
{
  switch (which) {
  case ABIL_STR: return &abils->str;
  case ABIL_DEX: return &abils->dex;
  case ABIL_CON: return &abils->con;
  case ABIL_INT: return &abils->intel;
  case ABIL_WIS: return &abils->wis;
  default:       return &abils->cha;
  }
}

int point_buy_spent(struct char_ability_data *abils)
{
  int i, spent = 0;

  for (i = 0; i < NUM_ABILITIES; i++)
    spent += MAX(0, point_buy_cost(*ability_score(abils, i)));

  return spent;
}

/* A 25-point spread that suits the class, for players who do not want to
 * choose and for characters made without the creation menu. */
void default_abilities(int chclass, struct char_ability_data *abils)
{
  /*                                    Str Dex Con Int Wis Cha */
  static const sbyte wizard[]       = {   8, 14, 14, 16, 11,  8 };
  static const sbyte cleric[]       = {  13,  8, 14,  8, 16, 12 };
  static const sbyte rogue[]        = {  12, 16, 14, 13,  8,  8 };
  static const sbyte psion[]        = {   8, 11, 14, 16, 14,  8 };
  static const sbyte fighter[]      = {  16, 13, 14, 10, 10,  8 };
  static const sbyte monk[]         = {  14, 14, 11,  8, 16,  8 };
  static const sbyte paladin[]      = {  16,  9, 13,  8, 11, 14 };
  static const sbyte ranger[]       = {  14, 15, 14,  8, 13,  8 };
  static const sbyte warlock[]      = {   8, 14, 14, 10,  9, 16 };
  const sbyte *spread;
  int i;

  switch (chclass) {
  case CLASS_MAGIC_USER: spread = wizard;  break;
  case CLASS_CLERIC:     spread = cleric;  break;
  case CLASS_THIEF:      spread = rogue;   break;
  case CLASS_PSION:      spread = psion;   break;
  case CLASS_MONK:       spread = monk;    break;
  case CLASS_PALADIN:    spread = paladin; break;
  case CLASS_RANGER:     spread = ranger;  break;
  case CLASS_WARLOCK:    spread = warlock; break;
  default:               spread = fighter; break;
  }

  for (i = 0; i < NUM_ABILITIES; i++)
    *ability_score(abils, i) = spread[i];
}

/* What everything worn and every spell on ch adds at one APPLY_ location.
 * Bonuses of one type do not stack in the SRD, so only the largest counts;
 * penalties always do. */
int typed_bonus(struct char_data *ch, int location)
{
  struct affected_type *af;
  int i, j, best = 0, penalty = 0;

  for (i = 0; i < NUM_WEARS; i++) {
    if (!GET_EQ(ch, i))
      continue;
    for (j = 0; j < MAX_OBJ_AFFECT; j++) {
      if (GET_EQ(ch, i)->affected[j].location != location)
        continue;
      if (GET_EQ(ch, i)->affected[j].modifier > 0)
        best = MAX(best, GET_EQ(ch, i)->affected[j].modifier);
      else
        penalty += GET_EQ(ch, i)->affected[j].modifier;
    }
  }

  for (af = ch->affected; af; af = af->next) {
    if (af->location != location)
      continue;
    if (af->modifier > 0)
      best = MAX(best, af->modifier);
    else
      penalty += af->modifier;
  }

  return best + penalty;
}

/* The armor bonus of what ch is wearing. Body armor is the SRD suit and counts
 * in full. The SRD has no separate helmets or greaves, but the stock world is
 * full of them, so the other pieces keep their old weights: head and legs a
 * fifth of their value, everything else a tenth. */
static int worn_armor(struct char_data *ch)
{
  struct obj_data *obj;
  int i, body = 0, tenths = 0;

  for (i = 0; i < NUM_WEARS; i++) {
    obj = GET_EQ(ch, i);
    if (!obj || GET_OBJ_TYPE(obj) != ITEM_ARMOR || i == WEAR_SHIELD)
      continue;
    if (i == WEAR_BODY)
      body = GET_OBJ_VAL(obj, 0);
    else if (i == WEAR_HEAD || i == WEAR_LEGS)
      tenths += 2 * GET_OBJ_VAL(obj, 0);
    else
      tenths += GET_OBJ_VAL(obj, 0);
  }

  return body + tenths / 10;
}

static int worn_shield(struct char_data *ch)
{
  struct obj_data *obj = GET_EQ(ch, WEAR_SHIELD);

  return (obj && GET_OBJ_TYPE(obj) == ITEM_ARMOR) ? GET_OBJ_VAL(obj, 0) : 0;
}

/* Two sources of the same type of bonus: the larger counts, and a penalty in
 * either is always felt. */
static int unstacked(int a, int b)
{
  return MAX(0, MAX(a, b)) + MIN(0, a) + MIN(0, b);
}

/* One of the typed parts of armor class: ch's own, or what is worn or cast on
 * top of it. */
int ac_part(struct char_data *ch, int part)
{
  int own = GET_AC_BASE(ch, part);

  switch (part) {
  case AC_PART_ARMOR:
    own = unstacked(own, worn_armor(ch));
    return unstacked(own, typed_bonus(ch, APPLY_AC_ARMOR));
  case AC_PART_SHIELD:
    own = unstacked(own, worn_shield(ch));
    return unstacked(own, typed_bonus(ch, APPLY_AC_SHIELD));
  case AC_PART_NATURAL:
    /* An enhancement to natural armor does stack with the hide it is on. */
    return own + race_natural_armor(ch) + typed_bonus(ch, APPLY_AC_NATURAL);
  default:
    return unstacked(own, typed_bonus(ch, APPLY_AC));
  }
}

/* What feats add to armor class. The SRD's dodge bonuses go with the Dexterity
 * bonus: they are lost to someone caught flat-footed, and stack. */
static int dodge_bonus(struct char_data *ch)
{
  if (IS_NPC(ch))
    return 0;

  return (has_feat(ch, FEAT_DODGE) && FIGHTING(ch) ? 1 : 0) +
         (has_feat(ch, FEAT_PSIONIC_DODGE) && PSI_FOCUS(ch) ? 1 : 0) +
         GET_EXPERTISE(ch);
}

/* TRUE if ch wears neither armor nor a shield. Clothes, which the stock world
 * gives an armor bonus of 1 at most, do not count. */
bool is_unarmored(struct char_data *ch)
{
  struct obj_data *body = GET_EQ(ch, WEAR_BODY);

  return !GET_EQ(ch, WEAR_SHIELD) &&
         (!body || GET_OBJ_TYPE(body) != ITEM_ARMOR || GET_OBJ_VAL(body, 0) <= 1);
}

/* A monk's Wisdom, and a point more for every five SRD levels. It counts even
 * against touches, and for someone caught off guard. */
static int monk_ac_bonus(struct char_data *ch)
{
  if (!has_feat(ch, FEAT_MONK_AC) || !is_unarmored(ch))
    return 0;

  return MAX(0, ability_mod(GET_WIS(ch))) + effective_level(GET_LEVEL(ch)) / 2;
}

int armor_class(struct char_data *ch, int which)
{
  int dex = ability_mod(GET_DEX(ch));
  int ac = 10 + size_modifier(GET_SIZE(ch)) + ac_part(ch, AC_PART_DEFLECTION) +
           monk_ac_bonus(ch);

  if (which != AC_TOUCH)
    ac += ac_part(ch, AC_PART_ARMOR) + ac_part(ch, AC_PART_SHIELD) +
          ac_part(ch, AC_PART_NATURAL);

  if (which == AC_FLAT_FOOTED)
    return ac + MIN(0, dex);

  return ac + dex + dodge_bonus(ch);
}

/* Give a monster a total armor class. Natural armor is whatever the other
 * parts leave over, which is how a stat block with only a total is read. */
void set_total_ac(struct char_data *ch, int total)
{
  GET_AC_BASE(ch, AC_PART_NATURAL) += total - armor_class(ch, AC_NORMAL);
}

/* A monster's comes from its file, a player's from class and level. */
int char_base_attack(struct char_data *ch)
{
  if (IS_NPC(ch))
    return GET_MOB_BAB(ch);

  return base_attack_bonus(GET_CLASS(ch), GET_LEVEL(ch));
}

/* The level ch casts spells at, on the 50-level scale, or 0. Paladins and
 * rangers start late, and cast at half their level. */
int caster_level(struct char_data *ch)
{
  int level = GET_LEVEL(ch);

  if (IS_NPC(ch) || level >= LVL_IMMORT)
    return level;

  switch (GET_CLASS(ch)) {
  case CLASS_MAGIC_USER:
  case CLASS_CLERIC:
    return level;
  case CLASS_PALADIN:
  case CLASS_RANGER:
    return level >= 10 ? level / 2 : 0;
  default:
    return 0;
  }
}

/* A paladin who is no longer good loses everything that made them one. */
bool paladin_fallen(struct char_data *ch)
{
  return IS_PALADIN(ch) && !IS_GOOD(ch) && GET_LEVEL(ch) < LVL_IMMORT;
}

/* The weapon ch is holding, or NULL for bare hands. */
static struct obj_data *wielded_weapon(struct char_data *ch)
{
  struct obj_data *weapon = GET_EQ(ch, WEAR_WIELD);

  return (weapon && GET_OBJ_TYPE(weapon) == ITEM_WEAPON) ? weapon : NULL;
}

/* Can ch put a weapon where it hurts instead of swinging it hard? NULL is a
 * bare hand, which is as light as anything. Monks need no feat for theirs. */
static bool finesses(struct char_data *ch, struct obj_data *weapon)
{
  if (!weapon && IS_MONK(ch))
    return TRUE;
  return !IS_NPC(ch) && has_feat(ch, FEAT_WEAPON_FINESSE) &&
         (!weapon || GET_OBJ_WEIGHT(weapon) <= LIGHT_WEAPON_MAX);
}

/* The ability modifier behind a blow with a weapon. */
static int weapon_ability(struct char_data *ch, struct obj_data *weapon)
{
  int str = ability_mod(GET_STR(ch));

  return finesses(ch, weapon) ? MAX(str, ability_mod(GET_DEX(ch))) : str;
}

/* Does ch's Dexterity count in place of Strength for the weapon in hand? */
bool fights_with_dexterity(struct char_data *ch)
{
  return weapon_ability(ch, wielded_weapon(ch)) > ability_mod(GET_STR(ch));
}

/* The bonuses to attack or damage on what ch wears and wields, without those
 * of spells. */
static int gear_bonus(struct char_data *ch, int location)
{
  int i, j, total = 0;

  for (i = 0; i < NUM_WEARS; i++)
    if (GET_EQ(ch, i))
      for (j = 0; j < MAX_OBJ_AFFECT; j++)
        if (GET_EQ(ch, i)->affected[j].location == location)
          total += GET_EQ(ch, i)->affected[j].modifier;

  return total;
}

/* A fighter gets half as much again out of good gear. */
static int gear_mastery_bonus(struct char_data *ch, int location)
{
  return has_feat(ch, FEAT_GEAR_MASTERY) ? MAX(0, gear_bonus(ch, location)) / 2 : 0;
}

/* What a fighter's masteries of weapons and armor are worth: 1, and another
 * every tenth level. */
static int mastery_rank(struct char_data *ch)
{
  return 1 + MIN(GET_LEVEL(ch), LVL_IMMORT - 1) / 10;
}

bool fights_bare_handed(struct char_data *ch)
{
  return !IS_NPC(ch) && !wielded_weapon(ch);
}

/* The dice of a blow without a weapon. A monk's grow with level, and are the
 * SRD's for a small monk or a medium one. */
void unarmed_dice(struct char_data *ch, int *num, int *sides)
{
  static const int medium[][2] = { { 1, 6 }, { 1, 8 }, { 1, 10 }, { 2, 6 }, { 2, 8 }, { 2, 10 } };
  static const int small[][2]  = { { 1, 4 }, { 1, 6 }, { 1, 8 }, { 1, 10 }, { 2, 6 }, { 2, 8 } };
  int step = effective_level(GET_LEVEL(ch)) / 4;

  *num = 1;
  *sides = has_feat(ch, FEAT_IMPROVED_UNARMED) ? 6 : 3;
  if (IS_MONK(ch)) {
    step = MIN(5, step);
    *num = (GET_SIZE(ch) < SIZE_MEDIUM) ? small[step][0] : medium[step][0];
    *sides = (GET_SIZE(ch) < SIZE_MEDIUM) ? small[step][1] : medium[step][1];
  }
}

/* The second weapon ch fights with, or NULL if there is none or ch does not
 * know how to use it. */
struct obj_data *off_hand_weapon(struct char_data *ch)
{
  struct obj_data *weapon = GET_EQ(ch, WEAR_HOLD);

  if (IS_NPC(ch) || !weapon || GET_OBJ_TYPE(weapon) != ITEM_WEAPON || !wielded_weapon(ch) ||
      !has_feat(ch, FEAT_TWO_WEAPON))
    return NULL;

  return weapon;
}

/* Every attack ch makes in a round, in order. Returns how many. A monk's extra
 * ones are at the full bonus; a second weapon follows the first. */
int round_attacks(struct char_data *ch, struct round_attack *attacks)
{
  struct obj_data *off_hand = off_hand_weapon(ch);
  int e = effective_level(GET_LEVEL(ch)), penalty = 0, flurry = 0, count = 0, i;

  if (has_feat(ch, FEAT_FLURRY) && fights_bare_handed(ch) && is_unarmored(ch)) {
    penalty = (e >= 9) ? 0 : (e >= 5) ? 1 : 2;
    flurry = 1 + (e >= 11);
  } else if (off_hand)
    penalty = (GET_OBJ_WEIGHT(off_hand) <= LIGHT_WEAPON_MAX) ? 2 : 4;

  for (i = 0; i < flurry; i++) {
    attacks[count].penalty = penalty;
    attacks[count++].off_hand = FALSE;
  }
  for (i = 0; i < attacks_per_round(ch); i++) {
    attacks[count].penalty = penalty + i * ITERATIVE_PENALTY;
    attacks[count++].off_hand = FALSE;
  }
  if (off_hand)
    for (i = 0; i < 1 + has_feat(ch, FEAT_IMPROVED_TWO_WEAPON) +
         has_feat(ch, FEAT_GREATER_TWO_WEAPON); i++) {
      attacks[count].penalty = penalty + i * ITERATIVE_PENALTY;
      attacks[count++].off_hand = TRUE;
    }

  return count;
}

int attack_bonus(struct char_data *ch)
{
  int bonus = 0;

  if (!IS_NPC(ch)) {
    /* A monk's hands are as good as weapons. */
    if (wielded_weapon(ch) || IS_MONK(ch))
      bonus = has_feat(ch, FEAT_WEAPON_FOCUS) + has_feat(ch, FEAT_GREATER_WEAPON_FOCUS);
    bonus += quarry_bonus(ch) + gear_mastery_bonus(ch, APPLY_HITROLL);
    bonus -= GET_POWER_ATTACK(ch) + GET_EXPERTISE(ch) + sun_penalty(ch);
  }

  return char_base_attack(ch) + weapon_ability(ch, wielded_weapon(ch)) + bonus +
         size_modifier(GET_SIZE(ch)) + GET_HITROLL(ch);
}

/* Added to the dice of every hit, and multiplied by a critical. */
int damage_bonus(struct char_data *ch)
{
  int bonus = weapon_ability(ch, wielded_weapon(ch)) + GET_DAMROLL(ch);

  if (!IS_NPC(ch)) {
    if (wielded_weapon(ch)) {
      bonus += 2 * (has_feat(ch, FEAT_WEAPON_SPEC) + has_feat(ch, FEAT_GREATER_WEAPON_SPEC));
      if (has_feat(ch, FEAT_WEAPON_MASTERY))
        bonus += mastery_rank(ch);
    } else if (has_feat(ch, FEAT_KI_STRIKE))
      bonus += MAX(0, ability_mod(GET_WIS(ch))) + effective_level(GET_LEVEL(ch)) * 3 / 4;
    bonus += quarry_bonus(ch) + gear_mastery_bonus(ch, APPLY_DAMROLL);
    bonus += GET_POWER_ATTACK(ch);
  }

  return bonus;
}

/* The other hand is weaker: only half a good Strength counts, or Dexterity for
 * those who fight with that. */
int off_hand_damage_bonus(struct char_data *ch)
{
  int ability = weapon_ability(ch, GET_EQ(ch, WEAR_HOLD));

  return damage_bonus(ch) - weapon_ability(ch, wielded_weapon(ch)) +
         (ability > 0 ? ability / 2 : ability);
}

/* The dice of a warlock's witchfire: one, and another every second SRD level.
 * Past the eighth they come twice as fast, to keep up with the extra attacks
 * and the greater powers of others. Gifts make up the rest. */
int witchfire_dice(int level)
{
  int e = effective_level(level);

  return 1 + (e + MAX(0, e - 8)) / 2;
}

/* The critical profile ch fights with. Improved Critical doubles the range of
 * rolls that threaten; a weapon that is keen already gains nothing. */
int weapon_crit_type(struct char_data *ch, struct obj_data *weapon)
{
  int crit = weapon ? GET_OBJ_VAL(weapon, 0) : CRIT_20_X2;

  if (!has_feat(ch, FEAT_IMPROVED_CRITICAL))
    return crit;

  switch (crit) {
  case CRIT_20_X2: return CRIT_19_X2;
  case CRIT_19_X2: return CRIT_17_X2;
  case CRIT_18_X2: return CRIT_15_X2;
  case CRIT_20_X3: return CRIT_19_X3;
  case CRIT_20_X4: return CRIT_19_X4;
  default:         return crit;
  }
}

/* Taken off every blow from a weapon, claw or fist. */
int damage_reduction(struct char_data *ch)
{
  int own = 0;

  if (has_feat(ch, FEAT_PERFECT_SELF))
    own = 10;
  else if (has_feat(ch, FEAT_PATRONS_WARD))
    own = MIN(GET_LEVEL(ch), LVL_IMMORT - 1) / 6;
  else if (has_feat(ch, FEAT_ARMOR_MASTERY) && GET_EQ(ch, WEAR_BODY) &&
           GET_OBJ_TYPE(GET_EQ(ch, WEAR_BODY)) == ITEM_ARMOR)
    own = mastery_rank(ch);

  /* The best counts, as in the SRD. */
  return MAX(own, typed_bonus(ch, APPLY_DR));
}

/* Monsters have no class of their own yet, and save as fighters. */
int char_base_save(struct char_data *ch, int save)
{
  return base_save_bonus(IS_NPC(ch) ? CLASS_WARRIOR : GET_CLASS(ch), save,
                         GET_LEVEL(ch));
}

/* What a class adds to a saving throw beside its level. */
static int class_save_bonus(struct char_data *ch, int spellnum)
{
  int bonus = 0;

  if (has_feat(ch, FEAT_DIVINE_GRACE) && !paladin_fallen(ch))
    bonus += MAX(0, ability_mod(GET_CHA(ch)));
  if (has_feat(ch, FEAT_STILL_MIND) && is_enchantment(spellnum))
    bonus += 2;

  return bonus;
}

/* A saving throw against a particular spell or power, or 0 for any other
 * danger. */
int save_bonus_vs(struct char_data *ch, int save, int spellnum)
{
  int ability, location, feat;

  switch (save) {
  case SAVE_FORT:
    ability = GET_CON(ch);
    location = APPLY_SAVE_FORT;
    feat = FEAT_GREAT_FORTITUDE;
    break;
  case SAVE_REF:
    ability = GET_DEX(ch);
    location = APPLY_SAVE_REF;
    feat = FEAT_LIGHTNING_REFLEXES;
    break;
  default:
    ability = GET_WIS(ch);
    location = APPLY_SAVE_WILL;
    feat = FEAT_IRON_WILL;
    break;
  }

  return char_base_save(ch, save) + class_save_bonus(ch, spellnum) + ability_mod(ability) + GET_SAVE(ch, save) +
         typed_bonus(ch, location) + 2 * has_feat(ch, feat) +
         race_save_bonus(ch, save, spellnum);
}

int save_bonus(struct char_data *ch, int save)
{
  return save_bonus_vs(ch, save, 0);
}

/* The modifier that makes ch's magic hard to resist. */
int casting_ability_mod(struct char_data *ch)
{
  if (IS_CLERIC(ch) || IS_PALADIN(ch) || IS_RANGER(ch) || IS_MONK(ch))
    return ability_mod(GET_WIS(ch));
  if (IS_WARLOCK(ch))
    return ability_mod(GET_CHA(ch));

  return ability_mod(GET_INT(ch));
}

/* Spells have no SRD spell level yet, so their DC is the SRD's general one for
 * special abilities: 10 + half the caster's level + the casting ability. */
int spell_save_dc(struct char_data *ch, int level)
{
  return 10 + effective_level(level) / 2 + casting_ability_mod(ch) +
         has_feat(ch, FEAT_SPELL_FOCUS) + has_feat(ch, FEAT_GREATER_SPELL_FOCUS);
}

/* Monsters have no class, and their damage already allows for one attack. */
int attacks_per_round(struct char_data *ch)
{
  return IS_NPC(ch) ? 1 : class_attacks(GET_CLASS(ch), GET_LEVEL(ch));
}

int roll_d20(void)
{
  return rand_number(1, 20);
}

/* A natural 20 always hits and a natural 1 always misses. */
bool attack_hits(int roll, int bonus, int ac)
{
  if (roll == 20)
    return TRUE;
  if (roll == 1)
    return FALSE;

  return (roll + bonus >= ac);
}

/* Make one attack roll, and the second roll if the first threatens a critical.
 * A threat is only a critical if the same attack would hit again. */
void roll_attack(struct attack_roll *roll, int bonus, int ac, int crit_type)
{
  roll->bonus = bonus;
  roll->ac = ac;
  roll->die = roll_d20();
  roll->confirm = 0;
  roll->critical = FALSE;
  roll->hit = attack_hits(roll->die, bonus, ac);

  if (roll->hit && roll->die >= crit_threat(crit_type)) {
    roll->confirm = roll_d20();
    roll->critical = attack_hits(roll->confirm, bonus, ac);
  }
}

static bool roll_save(int bonus, int dc)
{
  int roll = roll_d20();

  if (roll == 20)
    return TRUE;
  if (roll == 1)
    return FALSE;

  return (roll + bonus >= dc);
}

/* TRUE if ch makes the save. Naturals decide it here too. */
bool saving_throw_vs(struct char_data *ch, int save, int dc, int spellnum)
{
  int bonus = save_bonus_vs(ch, save, spellnum);

  if (roll_save(bonus, dc))
    return TRUE;

  /* A mind that slips out of a spell gets one more try. */
  return save == SAVE_WILL && has_feat(ch, FEAT_SLIPPERY_MIND) && roll_save(bonus, dc);
}

bool saving_throw(struct char_data *ch, int save, int dc)
{
  return saving_throw_vs(ch, save, dc, 0);
}

int roll_initiative(struct char_data *ch)
{
  return roll_d20() + ability_mod(GET_DEX(ch)) +
         (has_feat(ch, FEAT_IMPROVED_INITIATIVE) ? 4 : 0);
}

/* The SRD skill, with a rank for each level and three more. */
int concentration_bonus(struct char_data *ch)
{
  return effective_level(GET_LEVEL(ch)) + 3 + ability_mod(GET_CON(ch));
}

/* TRUE if ch keeps hold of a spell or power after taking damage in the middle
 * of it. The bonus is from a feat for one or the other. */
bool concentration_check(struct char_data *ch, int damage, int bonus)
{
  return roll_d20() + concentration_bonus(ch) + bonus >= 10 + damage;
}

/* First aid by someone with no training: an untrained Heal check, DC 15. */
bool heal_check(struct char_data *ch)
{
  return roll_d20() + ability_mod(GET_WIS(ch)) +
         (has_feat(ch, FEAT_SELF_SUFFICIENT) ? 2 : 0) >= 15;
}

/* The one in ten chance that someone dying stops bleeding by themselves. */
bool roll_stabilize(void)
{
  return rand_number(1, 100) <= 10;
}

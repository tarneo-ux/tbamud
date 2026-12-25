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
    return e;
  case CLASS_CLERIC:
  case CLASS_THIEF:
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
    good = (save == SAVE_FORT);
    break;
  case CLASS_THIEF:
    good = (save == SAVE_REF);
    break;
  case CLASS_CLERIC:
    good = (save == SAVE_FORT || save == SAVE_WILL);
    break;
  case CLASS_MAGIC_USER:
  case CLASS_PSION:
    good = (save == SAVE_WILL);
    break;
  }

  return good ? 2 + e / 2 : e / 3;
}

int hit_die(int chclass)
{
  switch (chclass) {
  case CLASS_WARRIOR:
    return 10;
  case CLASS_CLERIC:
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
    return 1 + (level >= 15) + (level >= 28) + (level >= 40);
  case CLASS_CLERIC:
  case CLASS_THIEF:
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
  const sbyte *spread;
  int i;

  switch (chclass) {
  case CLASS_MAGIC_USER: spread = wizard;  break;
  case CLASS_CLERIC:     spread = cleric;  break;
  case CLASS_THIEF:      spread = rogue;   break;
  case CLASS_PSION:      spread = psion;   break;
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
    return own + typed_bonus(ch, APPLY_AC_NATURAL);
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

int armor_class(struct char_data *ch, int which)
{
  int dex = ability_mod(GET_DEX(ch));
  int ac = 10 + size_modifier(GET_SIZE(ch)) + ac_part(ch, AC_PART_DEFLECTION);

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

/* The weapon ch is holding, or NULL for bare hands. */
static struct obj_data *wielded_weapon(struct char_data *ch)
{
  struct obj_data *weapon = GET_EQ(ch, WEAR_WIELD);

  return (weapon && GET_OBJ_TYPE(weapon) == ITEM_WEAPON) ? weapon : NULL;
}

/* The stock world does not say which weapons are light, so weight decides. The
 * SRD's rapier can be finessed too, and is the heaviest here. */
bool has_light_weapon(struct char_data *ch)
{
  struct obj_data *weapon = wielded_weapon(ch);

  return !weapon || GET_OBJ_WEIGHT(weapon) <= 5;
}

int attack_bonus(struct char_data *ch)
{
  int ability = ability_mod(GET_STR(ch)), bonus = 0;

  if (!IS_NPC(ch)) {
    if (has_feat(ch, FEAT_WEAPON_FINESSE) && has_light_weapon(ch))
      ability = MAX(ability, ability_mod(GET_DEX(ch)));
    if (wielded_weapon(ch))
      bonus = has_feat(ch, FEAT_WEAPON_FOCUS) + has_feat(ch, FEAT_GREATER_WEAPON_FOCUS);
    bonus -= GET_POWER_ATTACK(ch) + GET_EXPERTISE(ch);
  }

  return char_base_attack(ch) + ability + bonus +
         size_modifier(GET_SIZE(ch)) + GET_HITROLL(ch);
}

/* Added to the dice of every hit, and multiplied by a critical. */
int damage_bonus(struct char_data *ch)
{
  int bonus = ability_mod(GET_STR(ch)) + GET_DAMROLL(ch);

  if (!IS_NPC(ch)) {
    if (wielded_weapon(ch))
      bonus += 2 * (has_feat(ch, FEAT_WEAPON_SPEC) + has_feat(ch, FEAT_GREATER_WEAPON_SPEC));
    bonus += GET_POWER_ATTACK(ch);
  }

  return bonus;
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
  return MAX(0, typed_bonus(ch, APPLY_DR));
}

/* Monsters have no class of their own yet, and save as fighters. */
int char_base_save(struct char_data *ch, int save)
{
  return base_save_bonus(IS_NPC(ch) ? CLASS_WARRIOR : GET_CLASS(ch), save,
                         GET_LEVEL(ch));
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

  return char_base_save(ch, save) + ability_mod(ability) + GET_SAVE(ch, save) +
         typed_bonus(ch, location) + 2 * has_feat(ch, feat) +
         race_save_bonus(ch, save, spellnum);
}

int save_bonus(struct char_data *ch, int save)
{
  return save_bonus_vs(ch, save, 0);
}

/* Spells have no SRD spell level yet, so their DC is the SRD's general one for
 * special abilities: 10 + half the caster's level + the casting ability. */
int spell_save_dc(struct char_data *ch, int level)
{
  int ability = (!IS_NPC(ch) && IS_CLERIC(ch)) ? GET_WIS(ch) : GET_INT(ch);

  return 10 + effective_level(level) / 2 + ability_mod(ability) +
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

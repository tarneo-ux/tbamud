/**
* @file d20.h
* The 3.5 SRD arithmetic: ability modifiers, base attack bonus, armor class,
* saving throws and point buy.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*
* Every formula taken from the SRD lives in d20.c, so that combat, magic, the
* score sheet and the editors all report the same number, and so that each one
* can be unit tested without a running game.
*/
#ifndef _D20_H_
#define _D20_H_

/** Lowest and highest ability score the game will hold. Mortals and monsters
 * share the range: the SRD has no racial ceiling. */
#define ABILITY_MIN   3
#define ABILITY_MAX  50

/** Order in which abilities are listed, stored and bought. */
#define ABIL_STR  0
#define ABIL_DEX  1
#define ABIL_CON  2
#define ABIL_INT  3
#define ABIL_WIS  4
#define ABIL_CHA  5
#define NUM_ABILITIES 6

/** Point buy, used at character creation. */
#define POINT_BUY_TOTAL  25
#define POINT_BUY_MIN     8
#define POINT_BUY_MAX    18

/** Which armor class is being asked for. */
#define AC_NORMAL       0  /**< Everything counts */
#define AC_TOUCH        1  /**< No armor, shield or natural armor */
#define AC_FLAT_FOOTED  2  /**< No Dexterity bonus; a penalty still applies */

/** Critical hit profiles, kept in value 0 of a weapon. The SRD's weapons use
 * only the first five; the rest are those made keen. */
#define CRIT_20_X2      0  /**< Mace, unarmed strike and most others */
#define CRIT_19_X2      1  /**< Dagger, longsword, crossbow */
#define CRIT_18_X2      2  /**< Rapier, scimitar */
#define CRIT_20_X3      3  /**< Axe, spear, longbow, warhammer */
#define CRIT_20_X4      4  /**< Pick, scythe */
#define CRIT_17_X2      5
#define CRIT_15_X2      6
#define CRIT_19_X3      7  /**< An axe or a spear, made keen */
#define CRIT_19_X4      8  /**< A pick, made keen */
#define NUM_CRIT_TYPES  9

/** Each extra attack in a round is at this much less than the one before. */
#define ITERATIVE_PENALTY  5

/** The best armor bonus that still counts as light armor. */
#define LIGHT_ARMOR_MAX  4

/** The heaviest weapon that is light. The stock world does not say which are,
 * so weight decides. The SRD's rapier can be finessed too, and is the heaviest
 * here. */
#define LIGHT_WEAPON_MAX 5

/** The most attacks anyone can make in a round. */
#define MAX_ROUND_ATTACKS  8

/** Hit points at which a character is dead rather than dying. */
#define DEATH_HP  -10

/** The dice of one attack: the roll, what it needed, and the confirmation. */
struct attack_roll
{
  int bonus;     /**< Added to both rolls */
  int ac;        /**< The armor class to beat */
  int die;       /**< The attack roll, or 0 against someone helpless */
  int confirm;   /**< The roll to confirm a critical, or 0 if no threat */
  bool hit;
  bool critical; /**< Threatened and confirmed */
};

/** One of the attacks a character makes in a round. */
struct round_attack
{
  int penalty;    /**< Taken off its attack bonus */
  bool off_hand;  /**< Made with the weapon being held */
};

extern const char *crit_type_names[];
extern const char *ability_names[];
extern const char *ability_abbrevs[];
extern const char *save_names[];
extern const char *size_names[];

/* Pure rules: no character needed. */
int ability_mod(int score);
int effective_level(int level);
int base_attack_bonus(int chclass, int level);
int base_save_bonus(int chclass, int save, int level);
int hit_die(int chclass);
int size_modifier(int size);
int point_buy_cost(int score);
int crit_threat(int crit_type);
int crit_multiplier(int crit_type);
const char *crit_type_name(int crit_type);
int class_attacks(int chclass, int level);
int witchfire_dice(int level);

/* Ability scores as a group. */
sbyte *ability_score(struct char_ability_data *abils, int which);
int point_buy_spent(struct char_ability_data *abils);
void default_abilities(int chclass, struct char_ability_data *abils);

/* The numbers of one character. */
int typed_bonus(struct char_data *ch, int location);
int ac_part(struct char_data *ch, int part);
int armor_class(struct char_data *ch, int which);
void set_total_ac(struct char_data *ch, int total);
int char_base_attack(struct char_data *ch);
int caster_level(struct char_data *ch);
bool is_unarmored(struct char_data *ch);
bool fights_bare_handed(struct char_data *ch);
void unarmed_dice(struct char_data *ch, int *num, int *sides);
struct obj_data *off_hand_weapon(struct char_data *ch);
int round_attacks(struct char_data *ch, struct round_attack *attacks);
int off_hand_damage_bonus(struct char_data *ch);
bool paladin_fallen(struct char_data *ch);
int attack_bonus(struct char_data *ch);
int damage_bonus(struct char_data *ch);
bool fights_with_dexterity(struct char_data *ch);
int weapon_crit_type(struct char_data *ch, struct obj_data *weapon);
int char_base_save(struct char_data *ch, int save);
int save_bonus(struct char_data *ch, int save);
int save_bonus_vs(struct char_data *ch, int save, int spellnum);
int damage_reduction(struct char_data *ch);
int casting_ability_mod(struct char_data *ch);
int spell_save_dc(struct char_data *ch, int level);
int attacks_per_round(struct char_data *ch);

/* Dice. */
int roll_d20(void);
bool attack_hits(int roll, int bonus, int ac);
void roll_attack(struct attack_roll *roll, int bonus, int ac, int crit_type);
bool saving_throw(struct char_data *ch, int save, int dc);
bool saving_throw_vs(struct char_data *ch, int save, int dc, int spellnum);
int roll_initiative(struct char_data *ch);
int concentration_bonus(struct char_data *ch);
bool concentration_check(struct char_data *ch, int damage, int bonus);
bool heal_check(struct char_data *ch);
bool roll_stabilize(void);

#endif /* _D20_H_ */

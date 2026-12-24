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
int attack_bonus(struct char_data *ch);
int char_base_save(struct char_data *ch, int save);
int save_bonus(struct char_data *ch, int save);
int spell_save_dc(struct char_data *ch, int level);

/* Dice. */
int roll_d20(void);
bool attack_hits(int roll, int bonus, int ac);
bool saving_throw(struct char_data *ch, int save, int dc);

#endif /* _D20_H_ */

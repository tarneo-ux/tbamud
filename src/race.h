/**
* @file race.h
* Player races. Each race has kinds, and a player's kind is what is stored:
* it decides their ability scores, saves and traits.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _RACE_H_
#define _RACE_H_

/* The races, in menu order. */
#define RACE_FAMILY_HUMAN     0
#define RACE_FAMILY_ELF       1
#define RACE_FAMILY_DWARF     2
#define RACE_FAMILY_HALFLING  3
#define RACE_FAMILY_TIEFLING  4
#define RACE_FAMILY_DRAGONBORN 5
#define NUM_RACE_FAMILIES     6

/* The most spells any kind gets. */
#define MAX_RACE_SPELLS       3

/* Real seconds between two uses of a half-orc's last stand. */
#define LAST_STAND_WAIT       (15 * SECS_PER_REAL_MIN)
/* And between two times a revenant gets up again. */
#define REVENANT_WAIT         (30 * SECS_PER_REAL_MIN)

/* Real seconds between two uses of a dragonborn's breath weapon or an aasimar's
 * daylight. */
#define BREATH_WAIT           (2 * SECS_PER_REAL_MIN)

/* What the race and human score menus answer when the input names nothing. */
#define RACE_CHOICE_NONE      (-1)

/* Menus and names. */
void show_race_menu(struct descriptor_data *d);
void show_race_kind_menu(struct descriptor_data *d, int family);
void show_race(struct descriptor_data *d, int race);
void show_human_score_menu(struct descriptor_data *d);
int parse_race_family(const char *arg);
int parse_race_kind(int family, const char *arg);
int parse_race(const char *arg);
int parse_human_score(const char *arg);
const char *score_name(int apply);
int race_family(int race);
const char *race_name(int race);

/* Ability scores. */
bool needs_human_score(const struct char_data *ch);
int race_score_bonus(const struct char_data *ch, int apply);
void apply_race_scores(struct char_data *ch);
int base_score(const struct char_data *ch, int apply);

/* Traits. race_sees_in_dark() and race_exp_bonus() are declared in utils.h. */
int race_save_bonus(const struct char_data *ch, int type);
bool weakened_by_daylight(const struct char_data *ch);
int race_attack_bonus(const struct char_data *ch);
int race_armor_bonus(const struct char_data *ch);
int race_level_hit_points(const struct char_data *ch);
int race_level_practices(const struct char_data *ch, int level);
int race_skill_bonus(const struct char_data *ch, int skill);
int race_hit_gain(const struct char_data *ch, int gain);
int race_bash_chance(const struct char_data *vict, int chance);
int race_mana_cost(const struct char_data *ch, int mana);
int race_movement_loss(const struct char_data *ch, int sector);
int race_shop_price(const struct char_data *ch, int price);
int race_spell_level(const struct char_data *ch, int spellnum);
bool race_knows_spell(const struct char_data *ch, int spellnum);
int race_spell(const struct char_data *ch, int num);
void announce_race_spells(struct char_data *ch, int level);
bool race_resists(const struct char_data *ch, int damage_type);
bool race_resists_sleep(const struct char_data *ch);
bool race_is_unbound(const struct char_data *ch);
bool race_is_undying(const struct char_data *ch);
int race_blood_percent(const struct char_data *ch);
int race_spell_hours(const struct char_data *ch, int hours);
int race_last_stand(struct char_data *ch, int dam);
bool race_has_daylight(const struct char_data *ch);
int race_healing(const struct char_data *ch, int healing);
int race_breath(const struct char_data *ch);
int breath_dice(int level);
int breath_wait(const struct char_data *ch);

#endif /* _RACE_H_ */

/**
* @file race.h
* The player races, seven for anyone and four for those who remort.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _RACE_H_
#define _RACE_H_

/** One row of the race table. */
struct race_info
{
  const char *name;
  const char *abbrev;      /**< Two letters, for lists of players */
  char letter;             /**< Picks the race at creation */
  sbyte ability[6];        /**< Added to bought scores, in ABIL_ order */
  int size;                /**< SIZE_ category */
  bool darkvision;         /**< Sees in the dark */
  bool low_light;          /**< Sees outdoors at night */
  bool remort;             /**< Only for those who remort */
  const char *summary;     /**< One line for the creation menu */
};

/* Kinds of energy that a race can resist, or be hurt more by. */
#define ENERGY_NONE         0
#define ENERGY_ACID         1
#define ENERGY_COLD         2
#define ENERGY_ELECTRICITY  3
#define ENERGY_FIRE         4
#define ENERGY_LIGHT        5

/** Rounds that a half-troll's wounds stay open after fire or acid. */
#define BURNED_ROUNDS       3

extern const struct race_info race_table[NUM_RACES];

const char *race_name(struct char_data *ch);
const char *race_abbrev(struct char_data *ch);
bool is_race(const struct char_data *ch, int race);
bool is_remort_race(int race);
int parse_race(const char *arg);
size_t race_menu(char *buf, size_t size, bool remort);
void set_race(struct char_data *ch, int race);
void apply_race(struct char_data *ch, int race, int sign);

bool race_sees_in_dark(const struct char_data *ch);
bool race_resists_sleep(struct char_data *ch);
bool is_enchantment(int spellnum);
int race_save_bonus(struct char_data *ch, int save, int spellnum);
int race_skill_bonus(struct char_data *ch, int skill);
int race_stability(struct char_data *ch);
int sun_penalty(struct char_data *ch);
int race_natural_armor(struct char_data *ch);
int race_regeneration(struct char_data *ch);
int race_blood_drain(struct char_data *ch);
int energy_type(int attacktype);
int race_energy_damage(struct char_data *ch, int dam, int attacktype);
bool stops_regeneration(int attacktype);
bool immune_to_poison(struct char_data *ch);

#endif /* _RACE_H_ */

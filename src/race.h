/**
* @file race.h
* The seven player races of the 3.5 SRD.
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
  const char *summary;     /**< One line for the creation menu */
};

extern const struct race_info race_table[NUM_RACES];

const char *race_name(struct char_data *ch);
const char *race_abbrev(struct char_data *ch);
int parse_race(const char *arg);
size_t race_menu(char *buf, size_t size);
void set_race(struct char_data *ch, int race);
void apply_race(struct char_data *ch, int race, int sign);

bool race_sees_in_dark(const struct char_data *ch);
bool race_resists_sleep(struct char_data *ch);
bool is_enchantment(int spellnum);
int race_save_bonus(struct char_data *ch, int save, int spellnum);
int race_skill_bonus(struct char_data *ch, int skill);
int race_stability(struct char_data *ch);

#endif /* _RACE_H_ */

/**
* @file constants.h
* Declares the global constants defined in constants.c.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*
* All rights reserved.  See license for complete information.
* Copyright (C) 1993, 94 by the Trustees of the Johns Hopkins University
* CircleMUD is based on DikuMUD, Copyright (C) 1990, 1991.
*/
#ifndef _CONSTANTS_H_
#define _CONSTANTS_H_

extern const char *tbamud_version;
extern const char *dirs[];
extern const char *autoexits[];
extern const char *room_bits[];
extern const char *zone_bits[];
extern const char *exit_bits[];
extern const char *sector_types[];
extern const char *genders[];
extern const char *damage_types[];
extern const char *position_types[];
extern const char *player_bits[];
extern const char *action_bits[];
extern const char *preference_bits[];
extern const char *affected_bits[];
extern const char *connected_types[];
extern const char *wear_where[];
extern const char *equipment_types[];
extern const char *item_types[];
extern const char *wear_bits[];
extern const char *extra_bits[];
extern const char *apply_types[];
/** What a bonus from items is called, and its limits. */
struct bonus_info_type {
  const char *name;
  bool percent;     /**< Whether it is a percentage. */
  int limit;        /**< The most that counts for one character. */
  int item_limit;   /**< The most one item should have, for zcheck. */
  int first_level;  /**< The lowest level of an item that should have it. */
};
extern const struct bonus_info_type bonus_info[NUM_BONUS_APPLIES];
int apply_bonus(const struct char_data *ch, int apply);
/** The special abilities that items can have, as an extra flag. */
struct ability_info_type {
  int flag;          /**< ITEM_ flag. */
  bool weapon;       /**< Whether it only works on a weapon. */
  int first_level;   /**< The lowest level of an item that should have it. */
  const char *text;  /**< What it does, for identify and score. */
};
#define NUM_ABILITIES  6
extern const struct ability_info_type ability_info[NUM_ABILITIES];
bool item_has_ability(const struct obj_data *obj, int ability);
const char *apply_unit(int apply);
extern const char *container_bits[];
extern const char *drinks[];
extern const char *drinknames[];
extern const char *color_liquid[];
extern const char *fullness[];
extern const char *weekdays[];
extern const char *month_name[];
extern const struct crit_type crit_types[];
extern const struct str_app_type str_app[];
extern const struct dex_skill_type dex_app_skill[];
extern const struct dex_app_type dex_app[];
extern const struct con_app_type con_app[];
extern const struct int_app_type int_app[];
extern const struct wis_app_type wis_app[];
extern int rev_dir[];
extern int movement_loss[];
extern int drink_aff[][3];
extern const char *trig_types[];
extern const char *otrig_types[];
extern const char *wtrig_types[];
extern const char *history_types[];
extern const char *ibt_bits[];
extern size_t room_bits_count;
extern size_t action_bits_count;
extern size_t affected_bits_count;
extern size_t extra_bits_count;
extern size_t wear_bits_count;

#endif /* _CONSTANTS_H_ */

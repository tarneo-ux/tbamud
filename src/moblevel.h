/**
* @file moblevel.h
* What a monster of each level should look like in a fight.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _MOBLEVEL_H_
#define _MOBLEVEL_H_

/** Mortals stop at 50. Bosses go a little further. */
#define MAX_MOB_LEVEL  55

struct mob_level_data
{
  int attack;             /**< Whole attack bonus, Strength and all */
  int ac;                 /**< Armor class */
  int hp_dice, hp_size, hp_add;
  int dam_dice, dam_size, dam_add;
  int exp;                /**< Shared by the group that kills it */
};

const struct mob_level_data *mob_level(int level);

#endif /* _MOBLEVEL_H_ */

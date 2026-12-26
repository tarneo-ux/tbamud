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

/** Every monster comes into the game with this share of the hit points that its
 * dice give. It matches the two hit dice a level that players get, and leaves
 * the world files as they are. */
#define MOB_HIT_PERCENT  150

struct mob_level_data
{
  int attack;             /**< Whole attack bonus, Strength and all */
  int ac;                 /**< Armor class */
  int hp_dice, hp_size, hp_add;
  int dam_dice, dam_size, dam_add;
  int exp;                /**< Shared by the group that kills it */
};

const struct mob_level_data *mob_level(int level);
int mob_hit_points(int rolled);

#endif /* _MOBLEVEL_H_ */

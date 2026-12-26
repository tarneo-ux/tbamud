/**
* @file warlock.h
* The warlock: witchfire, and the gifts that go with it.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*
* The 3.5 SRD has no warlock. This one, with its rules, names and numbers, was
* written for this game.
*/
#ifndef _WARLOCK_H_
#define _WARLOCK_H_

/* Gifts are numbered with the spells, after the powers, for the same reasons
 * that powers are. The numbers are saved in player files. */
#define FIRST_GIFT              114

/* From level 1 */
#define GIFT_NIGHT_EYES         114
#define GIFT_DUSK_CLOAK         115
#define GIFT_EVIL_EYE           116
#define GIFT_WITHERING_FIRE     117
/* From level 15 */
#define GIFT_LEAPING_FIRE       118
#define GIFT_UNSEEN             119
#define GIFT_BEGUILE            120
#define GIFT_BORROWED_WINGS     121
/* From level 28 */
#define GIFT_BLINDING_FIRE      122
#define GIFT_SPREADING_FIRE     123
#define GIFT_UNRAVEL            124
#define GIFT_SHADOW_STEP        125
/* From level 40 */
#define GIFT_DEVOURING_FIRE     126
#define GIFT_WORD_OF_DREAD      127

/* Added later. The numbers are saved, so these come after the rest whatever
 * their level. Both are always at work, and cannot be invoked. */
#define GIFT_FIRST_FLAME        128  /* From level 1 */
#define GIFT_HUNGRY_FLAME       129  /* From level 15 */

#define LAST_GIFT               129
#define NUM_GIFTS  (LAST_GIFT - FIRST_GIFT + 1)

#define IS_GIFT(num)  ((num) >= FIRST_GIFT && (num) <= LAST_GIFT)

/** One row of the gift table. */
struct gift_info
{
  int num;               /**< GIFT_xxx, to check the order */
  const char *name;
  int level;             /**< Character level it can be learned at */
  int routines;          /**< MAG_xxx, or 0 for a gift that is always at work */
  int targets;           /**< TAR_xxx */
  bool violent;
  const char *wear_off;
  const char *summary;
};

extern const struct gift_info gift_table[NUM_GIFTS];

const struct gift_info *get_gift(int num);
int gifts_earned(struct char_data *ch);
int gifts_known(struct char_data *ch);
int gifts_unspent(struct char_data *ch);
bool can_learn_gift(struct char_data *ch, int num);

/* The spell system calls these for witchfire and anything that is a gift. */
void assign_gifts(void);
void use_gift(int level, struct char_data *ch, struct char_data *victim, int num);

ACMD(do_witchfire);
ACMD(do_invoke);
ACMD(do_gifts);

#endif /* _WARLOCK_H_ */

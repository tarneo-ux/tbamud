/**
* @file potion.h
* How many healing and mana potions a character can stomach.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _POTION_H_
#define _POTION_H_

/** This many healing or mana potions in a game hour are safe... */
#define SAFE_POTIONS         2

/** ...and one more for those whose own constitution is this high. */
#define STRONG_STOMACH      16

/** Game hours that potion poisoning lasts. */
#define POTION_POISON_HOURS  2

/** Potions stop counting for someone who stays away for longer than this. */
#define POTION_LOGOUT_SECS  (30 * SECS_PER_REAL_MIN)

bool spell_restores(int spellnum);
bool potion_restores(struct obj_data *potion);
int potion_tier(struct obj_data *potion);
int safe_potions(struct char_data *ch);
int recent_potions(struct char_data *ch);
bool potion_sick(struct char_data *ch);
bool refuses_potion(struct char_data *ch, struct obj_data *potion);
bool keeps_potion_down(struct char_data *ch, struct obj_data *potion);

#endif /* _POTION_H_ */

/**
* @file balance.h
* The abilities of the two remort classes that stand between the two paths: the monk
* and the psion.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _BALANCE_H_
#define _BALANCE_H_

/* The two sides of both classes: last_palm and thought in char_specials. */
#define SIDE_NONE   0
#define SIDE_DARK   1
#define SIDE_LIGHT  2

/* The monk, for fight.c */
void open_hand_dice(int level, int *num, int *size);
int dazzle_penalty(struct char_data *ch);
bool stillness_turns_blow(struct char_data *ch);
bool is_untouchable(struct char_data *ch);
bool cant_be_slowed(struct char_data *ch);

/* The psion, for magic.c, spell_parser.c and fight.c */
int mind_mana(int spellnum, int level);
int thought_mana(struct char_data *ch, int spellnum, int mana);
int thought_damage(struct char_data *ch, int spellnum, int dam);
void begin_psion_spell(struct char_data *ch, int spellnum);
void end_psion_spell(struct char_data *ch, int spellnum, bool cast);
int foresight_bonus(struct char_data *ch);

/* Both */
void end_balance_rounds(struct char_data *ch);
void end_balance(struct char_data *ch);
void show_balance_score(struct char_data *ch);

ACMD(do_palm);
ACMD(do_stillpoint);
ACMD(do_thought);
ACMD(do_puppet);
ACMD(do_clearmind);

#endif /* _BALANCE_H_ */

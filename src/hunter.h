/**
* @file hunter.h
* The abilities of the two classes that hunt one enemy at a time: the nightblade and
* the inquisitor.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _HUNTER_H_
#define _HUNTER_H_

/* The nightblade */
bool shroud_hides(struct char_data *victim);
int eclipse_penalty(struct char_data *ch, struct char_data *victim);

/* The inquisitor */
bool is_marked(struct char_data *vict);
bool censure_stops(struct char_data *ch);
void mark_dies(struct char_data *victim);
void relentless_strikes(void);

/* Both */
int hunter_blow_damage(struct char_data *ch, struct char_data *victim);
void end_hunter_rounds(struct char_data *ch);
void end_hunter(struct char_data *ch);
void show_hunter_score(struct char_data *ch);

ACMD(do_shadowstep);
ACMD(do_shroud);
ACMD(do_eclipse);
ACMD(do_mark);
ACMD(do_reveal);
ACMD(do_censure);
ACMD(do_verdict);

#endif /* _HUNTER_H_ */

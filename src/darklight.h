/**
* @file darklight.h
* What the choice between giving in to the darklight and rising beyond it does in
* a fight, and the abilities that only the remort classes have.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _DARKLIGHT_H_
#define _DARKLIGHT_H_

/* Nothing this many levels below someone is worth a feed, last rites or solace. */
#define WORTHLESS_KILL_LEVELS 6

/* What a gravewarden's sanctum takes off the damage, in percent. */
#define SANCTUM_PERCENT  20

/* The two paths */
int undead_attitude(struct char_data *mob, struct char_data *vict);
int yielded_gain(struct char_data *ch, int gain);
int darklight_damage(struct char_data *ch, struct char_data *victim, int dam);
void darklight_kill(struct char_data *killer, struct char_data *victim);

/* For the commands of the remort classes */
struct char_data *pick_victim(struct char_data *ch, char *argument, const char *what);
bool room_is_peaceful(struct char_data *ch);
void restore_health(struct char_data *ch, int percent, const char *text);

/* The reaver */
int blood_price_damage(struct char_data *ch, int dam);
int blood_percent(struct char_data *ch);
void draw_blood(struct char_data *ch, int wound);

/* The gravewarden */
bool in_sanctum(struct char_data *ch);
void burn_on_hallowed_ground(void);

/* All of them */
void end_darklight_rounds(struct char_data *ch);
void end_darklight(struct char_data *ch);
void show_darklight_score(struct char_data *ch);

ACMD(do_bloodprice);
ACMD(do_harrow);
ACMD(do_glut);
ACMD(do_hallow);
ACMD(do_vigil);

#endif /* _DARKLIGHT_H_ */

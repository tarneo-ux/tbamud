/**
* @file classfeat.h
* What monks, paladins and rangers do that other classes cannot.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _CLASSFEAT_H_
#define _CLASSFEAT_H_

/* Kinds of creature, in the order of creature_kind_names[] and of the favored
 * enemy feats. */
#define KIND_ANIMAL      0
#define KIND_BEAST       1
#define KIND_CONSTRUCT   2
#define KIND_DRAGON      3
#define KIND_ELEMENTAL   4
#define KIND_FEY         5
#define KIND_GIANT       6
#define KIND_GOBLINOID   7
#define KIND_HUMANOID    8   /**< Everyone else */
#define KIND_OUTSIDER    9
#define KIND_PLANT      10   /**< Oozes and slimes too */
#define KIND_UNDEAD     11
#define KIND_VERMIN     12
#define NUM_KINDS       13

/* What the next attack is to be, if it can be. */
#define STRIKE_NONE   0
#define STRIKE_SMITE  1
#define STRIKE_STUN   2
#define STRIKE_PALM   3

/* do_burst() */
#define SCMD_BREATHE  0
#define SCMD_DAYLIGHT 1

/* do_strike() */
#define SCMD_SMITE    STRIKE_SMITE
#define SCMD_STUN     STRIKE_STUN
#define SCMD_PALM     STRIKE_PALM

/** Game hours in which every limited ability comes back. A game hour is 75
 * seconds, so this is ten minutes. */
#define ABILITY_DAY   8

extern const char *creature_kind_names[];

int name_kind(const char *namelist);
int creature_kind(struct char_data *ch);
bool has_vitals(struct char_data *ch);
int favored_enemy_damage(struct char_data *ch, struct char_data *victim);

int ability_uses(struct char_data *ch, int ability);
int ability_uses_left(struct char_data *ch, int ability);
void spend_ability(struct char_data *ch, int ability);

void show_new_class_feats(struct char_data *ch);

int take_strike(struct char_data *ch, struct char_data *victim, bool off_hand);
void land_strike(struct char_data *ch, struct char_data *victim, int strike);

ACMD(do_strike);
ACMD(do_lay);
ACMD(do_turn);
ACMD(do_wholeness);
ACMD(do_meditate);
ACMD(do_step);
ACMD(do_burst);

#endif /* _CLASSFEAT_H_ */

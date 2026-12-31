/**
* @file fight.h
* Fighting and violence functions and variables.
* 
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*                                                                        
* All rights reserved.  See license for complete information.                                                                
* Copyright (C) 1993, 94 by the Trustees of the Johns Hopkins University 
* CircleMUD is based on DikuMUD, Copyright (C) 1990, 1991.
*
*/
#ifndef _FIGHT_H_
#define _FIGHT_H_

/* Structures and defines */
/* Attacktypes with grammar */
struct attack_hit_type {
   const char *singular;
   const char *plural;
};

/* Functions available in fight.c */
void appear(struct char_data *ch);
void check_killer(struct char_data *ch, struct char_data *vict);
int compute_armor_class(struct char_data *ch);
int attack_bonus(struct char_data *ch);
bool attack_roll_hits(int roll, int bonus, int armor_class);
int level_damage(struct char_data *ch);
int damage_bonus(struct char_data *ch);
void damage_dice(struct char_data *ch, int *num, int *size);
const struct crit_type *char_crit_type(struct char_data *ch);
const struct crit_type *weapon_crit_type(struct obj_data *weapon);
int damage(struct char_data *ch, struct char_data *victim, int dam, int attacktype);
int attack_damage_type(struct char_data *ch, int attacktype);
bool resists_damage(struct char_data *ch, int damage_type);
int damage_resistance(struct char_data *ch, int damage_type);
int resisted_damage(struct char_data *victim, int dam, int damage_type);
int damage_with_count(struct char_data *ch, struct char_data *victim, int dam, int attacktype, int count);
void death_cry(struct char_data *ch);
void die(struct char_data * ch, struct char_data * killer);
void hit(struct char_data *ch, struct char_data *victim, int type);
void perform_violence(void);
void answer_blow(struct char_data *victim, struct char_data *attacker);
bool disarm(struct char_data *victim);
int mastery_damage(int level);
int enhanced_damage(int level);
bool is_light_weapon(struct obj_data *obj);
int weapon_mastery(struct obj_data *weapon);
void raw_kill(struct char_data * ch, struct char_data * killer);
void  set_fighting(struct char_data *ch, struct char_data *victim);
int skill_message(int dam, struct char_data *ch, struct char_data *vict,
          int attacktype);
void  stop_fighting(struct char_data *ch);
bool pk_allowed(struct char_data *ch, struct char_data *victim);


/* Rounds without extra attacks after an ice shield slows someone. */
#define SLOWED_ROUNDS 2

/* How many rounds a feint lasts, and what it takes off the armor class. */
#define FEINT_ROUNDS 2
#define FEINT_PENALTY 4

/* How many rounds a dirty trick lasts, and what it takes off the attack rolls and
 * the armor class. */
#define TRICK_ROUNDS 2
#define TRICK_PENALTY 4

/* How many rounds a crippling strike lasts. */
#define CRIPPLED_ROUNDS 3

/* The heaviest weapon that counts as light enough for the other hand. */
#define LIGHT_WEAPON_WEIGHT 5

/* Global variables */
extern struct attack_hit_type attack_hit_text[];
extern struct char_data *combat_list;

#endif /* _FIGHT_H_*/

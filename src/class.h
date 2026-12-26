/**
* @file class.h
* Header file for class specific functions and variables.
* 
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*                                                                        
* All rights reserved.  See license for complete information.                                                                
* Copyright (C) 1993, 94 by the Trustees of the Johns Hopkins University 
* CircleMUD is based on DikuMUD, Copyright (C) 1990, 1991.               
*
*/
#ifndef _CLASS_H_
#define _CLASS_H_

/* Functions available through class.c */
void do_start(struct char_data *ch);
/* find_class_bitvector(): the bit a letter naming no class contributes.  No
 * real class uses it, so a bad letter matches nobody. */
#define CLASS_BIT_UNKNOWN ((bitvector_t)1 << 31)

/** How well a rogue parries and evades on first learning to, in percent. */
#define DEFENSE_START 40

/* What everyone starts with at level 1, before ability modifiers. */
#define START_HP        20
#define START_MANA     100

bitvector_t find_class_bitvector(const char *arg);
int invalid_class(struct char_data *ch, struct obj_data *obj);
int level_exp(int chclass, int level);
int parse_class(char arg);
int parse_class_name(const char *arg);
bool is_remort_class(int chclass);
int similar_class(int chclass);
int practices_per_level(struct char_data *ch);
int mana_per_level(struct char_data *ch);
void recalculate_growth(struct char_data *ch);
void show_unspent(struct char_data *ch);
void learn_defenses(struct char_data *ch);
const char *title_female(int chclass, int level);
const char *title_male(int chclass, int level);

/* Global variables */

extern const char *class_abbrevs[];
extern const char *pc_class_types[];
extern const char *class_menu;
extern const char *remort_class_menu;
extern int prac_params[][NUM_CLASSES];
extern struct guild_info_type guild_info[];

#endif /* _CLASS_H_*/

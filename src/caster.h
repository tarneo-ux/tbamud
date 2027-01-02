/**
* @file caster.h
* The abilities of the two remort classes that live by their spells: the warlock and
* the dawncaller.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _CASTER_H_
#define _CASTER_H_

/* The pact that a warlock has sworn: GET_PACT(). Player files store these numbers. */
#define PACT_NONE    0
#define PACT_HUNGER  1
#define PACT_CHAINS  2
#define PACT_RUIN    3
#define NUM_PACTS    4

/* Casting: spell_parser.c calls these before and after a spell */
int caster_spell_mana(int spellnum, int level);
bool caster_spell_is_free(struct char_data *ch, int spellnum);
bool can_afford(struct char_data *ch, int mana);
void pay_for_power(struct char_data *ch, int mana);
bool begin_caster_spell(struct char_data *ch, int spellnum);
void end_caster_spell(struct char_data *ch, bool cast, bool counts);

/* What the spells do: magic.c and fight.c call these */
int caster_spell_damage(struct char_data *ch, struct char_data *victim, int spellnum, int dam);
void caster_spell_effects(struct char_data *ch, struct char_data *victim, int spellnum, int taken);
int spell_damage_limit(struct char_data *ch, int attacktype, int limit);
int darkfire_damage_type(struct char_data *victim);
void first_light(struct char_data *ch, struct char_data *victim, int level);

/* The warlock */
void add_to_debt(struct char_data *victim, int wound, int attacktype);
void collect_debts(void);

/* The dawncaller */
int noon_penalty(struct char_data *ch, struct char_data *victim);
void shine_at_noon(void);
void remember_death(struct char_data *ch, int lost_exp);

/* Both */
void end_caster_rounds(struct char_data *ch);
void end_caster(struct char_data *ch);
void show_caster_score(struct char_data *ch);

ACMD(do_pact);
ACMD(do_debt);
ACMD(do_lastbargain);
ACMD(do_noon);
ACMD(do_morning);

#endif /* _CASTER_H_ */

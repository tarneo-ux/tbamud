/**
* @file hybrid.h
* The abilities that only the hybrid classes have: the spellblade, runeguard,
* paladin and theurge.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _HYBRID_H_
#define _HYBRID_H_

/* What a rune of haven takes off the damage, in percent. */
#define HAVEN_PERCENT  10

/* Powers that come with a class and a level, with nothing to learn. */
#define POWER_FOUR_IMBUED_HITS  0
#define POWER_FIVE_IMBUED_HITS  1
#define POWER_TWIN_IMBUE        2
#define POWER_STRONG_WARDING    3
#define POWER_TWO_RUNES         4
#define POWER_STRONGEST_WARDING 5
#define POWER_THREE_RUNES       6
#define POWER_LAST_RUNE         7
#define POWER_LAY_ON_HANDS      8
#define POWER_AURA              9
#define POWER_RADIANCE         10
#define POWER_STRONG_AURA      11
#define POWER_AEGIS            12
#define POWER_CONFLUENCE       13
#define POWER_TWINCAST         14
/* Those of the remort classes. darklight.c has what they do. */
#define POWER_SIPHON           15
#define POWER_BLOOD_PRICE      16
#define POWER_HARROW           17
#define POWER_STRONG_SIPHON    18
#define POWER_STRONGEST_SIPHON 19
#define POWER_GLUT             20
#define POWER_HALLOW           21
#define POWER_LAST_RITES       22
#define POWER_VIGIL            23
#define POWER_STRONG_RITES     24
#define POWER_SANCTUM          25
#define POWER_FINAL_REST       26
#define POWER_SHADOWSTEP       27
#define POWER_SHROUD           28
#define POWER_UMBRAL_EDGE      29
#define POWER_FAST_SHADOWSTEP  30
#define POWER_ECLIPSE          31
#define POWER_MARK             32
#define POWER_REVEAL           33
#define POWER_SOLACE           34
#define POWER_CENSURE          35
#define POWER_VERDICT          36
#define POWER_STRONG_MARK      37
#define POWER_RELENTLESS       38
#define POWER_BARGAIN          39
#define POWER_PACT             40
#define POWER_DEEP_DARKFIRE    41
#define POWER_DEBT             42
#define POWER_LAST_BARGAIN     43
#define POWER_DAYBREAK         44
#define POWER_HIGH_NOON        45
#define POWER_MORNING          46
#define POWER_OPEN_HAND        47
#define POWER_PALMS            48
#define POWER_STILLNESS        49
#define POWER_EMPTY_STEP       50
#define POWER_QUIET_HEART      51
#define POWER_STILL_POINT      52
#define POWER_THOUGHTS         53
#define POWER_THIRD_THOUGHT    54
#define POWER_FORESIGHT        55
#define POWER_PUPPET           56
#define POWER_CLEAR_MIND       57
#define NUM_CLASS_POWERS       58

/* The elements in a spellblade's weapon: char_specials.imbued. */
#define IMBUED_FIRE       (1 << 0)
#define IMBUED_ICE        (1 << 1)
#define IMBUED_LIGHTNING  (1 << 2)

/* The runes that are active on someone: active_runes(). */
#define RUNE_BIT_WARDING  (1 << 0)
#define RUNE_BIT_SPITE    (1 << 1)
#define RUNE_BIT_HAVEN    (1 << 2)
#define RUNE_BIT_SEALING  (1 << 3)

/* Powers in general */
bool has_power(struct char_data *ch, int power);
void announce_class_powers(struct char_data *ch, int level);
size_t list_class_powers(struct char_data *ch, char *buf, size_t len, size_t size);
void show_hybrid_score(struct char_data *ch);
void end_hybrid_rounds(struct char_data *ch);
int timed_power_wait(struct char_data *ch, int timed);
bool timed_power_ready(struct char_data *ch, int timed);
struct char_data *power_nearby(struct char_data *ch, int power);
bool fights_group_of(struct char_data *tch, struct char_data *ch);
bool has_hybrid_spell(struct char_data *ch, int spellnum);

/* Casting */
int hybrid_spell_mana(int spellnum, int level);
bool hybrid_spell_fails(struct char_data *ch, struct char_data *victim, int spellnum);
void hybrid_spell(struct char_data *ch, int spellnum, int level);

/* The spellblade and the paladin: what a blow that lands adds */
int hybrid_blow_damage(struct char_data *ch, struct char_data *victim, int *elements);
void hybrid_blow_effects(struct char_data *ch, struct char_data *victim, int elements);
int imbued_hits(int level);

/* The runeguard */
bool is_rune(int spellnum);
void remove_runes(struct char_data *ch);
int active_runes(struct char_data *ch);
int rune_limit(struct char_data *ch);
int warding_percent(int level);
void answer_with_runes(struct char_data *victim, struct char_data *attacker);
bool in_haven(struct char_data *ch);
bool last_rune_holds(struct char_data *ch, int dam);

/* The paladin */
int aura_save_bonus(struct char_data *ch);
int aegis_share(struct char_data *victim, int dam);

/* The theurge */
bool is_divine_spell(int spellnum);
int confluence_mana(struct char_data *ch, int spellnum, int mana);
int confluence_damage(struct char_data *ch, int spellnum, int dam);
int cast_rounds(struct char_data *ch, int spellnum);
int burn_mana(struct char_data *ch, struct char_data *victim, int level);
bool out_of_mana(struct char_data *ch);
void end_sanctuary(struct char_data *ch, struct char_data *victim);

ACMD(do_imbue);
ACMD(do_discharge);
ACMD(do_rune);
ACMD(do_shatter);
ACMD(do_strike);
ACMD(do_lay);
ACMD(do_aegis);
ACMD(do_twincast);

#endif /* _HYBRID_H_ */

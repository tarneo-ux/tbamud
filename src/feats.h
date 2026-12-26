/**
* @file feats.h
* Feats: what each one needs, who may choose it, and who has it.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _FEATS_H_
#define _FEATS_H_

/* The numbers are saved in player files. Never change one: add new feats at
 * the end, and raise NUM_FEATS. The table in feats.c is in the same order. */
#define FEAT_NONE                     0

/* Chosen by a player. Combat first. */
#define FEAT_POWER_ATTACK             1
#define FEAT_CLEAVE                   2
#define FEAT_GREAT_CLEAVE             3
#define FEAT_COMBAT_EXPERTISE         4
#define FEAT_DODGE                    5
#define FEAT_MOBILITY                 6
#define FEAT_SPRING_ATTACK            7
#define FEAT_COMBAT_REFLEXES          8
#define FEAT_IMPROVED_INITIATIVE      9
#define FEAT_WEAPON_FOCUS            10
#define FEAT_GREATER_WEAPON_FOCUS    11
#define FEAT_WEAPON_SPEC             12
#define FEAT_GREATER_WEAPON_SPEC     13
#define FEAT_IMPROVED_CRITICAL       14
#define FEAT_WEAPON_FINESSE          15
#define FEAT_IMPROVED_UNARMED        16
#define FEAT_IMPROVED_TRIP           17
#define FEAT_IMPROVED_DISARM         18
#define FEAT_IMPROVED_BASH           19
#define FEAT_IMPROVED_GRAPPLE        20
#define FEAT_BLIND_FIGHT             21
/* General */
#define FEAT_TOUGHNESS               22
#define FEAT_GREAT_FORTITUDE         23
#define FEAT_IRON_WILL               24
#define FEAT_LIGHTNING_REFLEXES      25
#define FEAT_ENDURANCE               26
#define FEAT_DIEHARD                 27
#define FEAT_ALERTNESS               28
#define FEAT_STEALTHY                29
#define FEAT_NIMBLE_FINGERS          30
#define FEAT_DEFT_HANDS              31
#define FEAT_SELF_SUFFICIENT         32
#define FEAT_RUN                     33
/* Magic */
#define FEAT_COMBAT_CASTING          34
#define FEAT_SPELL_FOCUS             35
#define FEAT_GREATER_SPELL_FOCUS     36
#define FEAT_EXTEND_SPELL            37
#define FEAT_EMPOWER_SPELL           38
#define FEAT_MAXIMIZE_SPELL          39
#define FEAT_QUICKEN_SPELL           40
/* Psionic */
#define FEAT_COMBAT_MANIFESTATION    41
#define FEAT_PSIONIC_MEDITATION      42
#define FEAT_NARROW_MIND             43
#define FEAT_PSIONIC_BODY            44
#define FEAT_PSIONIC_TALENT          45
#define FEAT_SPEED_OF_THOUGHT        46
#define FEAT_PSIONIC_WEAPON          47
#define FEAT_GREATER_PSIONIC_WEAPON  48
#define FEAT_DEEP_IMPACT             49
#define FEAT_PSIONIC_DODGE           50
#define FEAT_PSIONIC_ENDOWMENT       51
#define FEAT_GREATER_ENDOWMENT       52
#define FEAT_EXTEND_POWER            53
#define FEAT_EMPOWER_POWER           54
#define FEAT_MAXIMIZE_POWER          55
#define FEAT_QUICKEN_POWER           56
#define FEAT_TWIN_POWER              57
/* The rogue's special abilities */
#define FEAT_IMPROVED_EVASION        58
#define FEAT_CRIPPLING_STRIKE        59
#define FEAT_OPPORTUNIST             60
#define FEAT_SLIPPERY_MIND           61
#define FEAT_DEFENSIVE_ROLL          62

/* Class feats. These come with class levels, and are never stored. A class can
 * also be given one of the feats above that others must choose. */
#define FEAT_EXTRA_ATTACK            63
#define FEAT_SNEAK_ATTACK            64
#define FEAT_EVASION                 65
#define FEAT_UNCANNY_DODGE           66
#define FEAT_IMPROVED_UNCANNY_DODGE  67


/* Two weapons, chosen by a player */
#define FEAT_TWO_WEAPON              68
#define FEAT_IMPROVED_TWO_WEAPON     69
#define FEAT_GREATER_TWO_WEAPON      70
/* The ranger's favored enemies: one for each KIND_ in classfeat.h, in order */
#define FEAT_FAVORED_ENEMY           71
#define LAST_FAVORED_ENEMY           83

/* More class feats. The monk's: */
#define FEAT_FLURRY                  84
#define FEAT_STUNNING_FIST           85
#define FEAT_MONK_AC                 86
#define FEAT_STILL_MIND              87
#define FEAT_FAST_MOVEMENT           88
#define FEAT_WHOLENESS               89
#define FEAT_DIAMOND_BODY            90
#define FEAT_ABUNDANT_STEP           91
#define FEAT_DIAMOND_SOUL            92
#define FEAT_QUIVERING_PALM          93
#define FEAT_PERFECT_SELF            94
/* The paladin's */
#define FEAT_SMITE_EVIL              95
#define FEAT_DIVINE_GRACE            96
#define FEAT_LAY_ON_HANDS            97
#define FEAT_TURN_UNDEAD             98
/* The warlock's */
#define FEAT_WITCHFIRE               99
#define FEAT_PATRONS_WARD           100

/* What sets the remort classes above the others. The numbers are saved
 * in player files, so add new feats after the last. */
#define FEAT_KI_STRIKE              101
#define FEAT_HOLY_STRIKE            102
#define FEAT_QUARRY                 103
#define FEAT_OVERCHANNEL            104

/* Legacies, for those who have remorted. What they give is in remort.c. */
#define FEAT_ARCANE_LEGACY          105
#define FEAT_DIVINE_LEGACY          106
#define FEAT_WILD_LEGACY            107
#define FEAT_SHADOW_LEGACY          108
#define FEAT_WAYFARER_LEGACY        109
#define FEAT_LIVING_LEGACY          110
#define FEAT_WAR_LEGACY             111
#define FEAT_ENERGY_LEGACY          112
#define FEAT_OPEN_MIND_LEGACY       113

/* The monk's trance */
#define FEAT_MEDITATE               114

/* The fighter's way with gear, and the rogue's with a knife */
#define FEAT_WEAPON_MASTERY         115
#define FEAT_GEAR_MASTERY           116
#define FEAT_ARMOR_MASTERY          117
#define FEAT_CIRCLE                 118
#define FEAT_SECOND_CIRCLE          119

#define NUM_FEATS                   120

/* What a feat is for, which is how lists of them are divided. */
#define FEAT_TYPE_COMBAT    0
#define FEAT_TYPE_GENERAL   1
#define FEAT_TYPE_MAGIC     2
#define FEAT_TYPE_PSIONIC   3
#define FEAT_TYPE_ROGUE     4
#define FEAT_TYPE_RANGER    5
#define FEAT_TYPE_CLASS     6
#define FEAT_TYPE_LEGACY    7
#define NUM_FEAT_TYPES      8

/* What a metamagic or metapsionic feat does. The order of meta_names[]. */
#define META_NONE       0
#define META_EXTEND     1   /**< Lasts twice as long */
#define META_EMPOWER    2   /**< Half as much again */
#define META_MAXIMIZE   3   /**< Every die at its highest */
#define META_QUICKEN    4   /**< Takes no time */
#define META_TWIN       5   /**< Takes effect twice; powers only */
#define NUM_META        6

/* What psionic focus is being kept for. The order of focus_names[]. */
#define FOCUS_NOTHING    0
#define FOCUS_WEAPON     1   /**< Psionic Weapon: extra damage */
#define FOCUS_IMPACT     2   /**< Deep Impact: strike as a touch attack */
#define FOCUS_ENDOWMENT  3   /**< Psionic Endowment: harder to resist */
#define NUM_FOCUS_USES   4

/* Parry and evade: the best chance anyone can have, in percent. */
#define PARRY_MAX        50
#define EVADE_MAX        35

/** One row of the feat table. */
struct feat_info
{
  const char *name;
  int type;                 /**< FEAT_TYPE_xxx */
  bool repeats;             /**< Can be taken more than once */
  int bonus_for;            /**< Classes that may spend a bonus feat on it */
  int ability, score;       /**< An ability score it needs, if score is set */
  int bab;                  /**< Base attack bonus it needs */
  int chclass, class_level; /**< SRD level of a class it needs, or caster level */
  int needs[2];             /**< Other feats it needs */
  const char *summary;
};

extern const struct feat_info feat_table[NUM_FEATS];
extern const char *feat_type_names[];
extern const char *meta_names[];
extern const char *focus_names[];

int class_feat_rank(struct char_data *ch, int feat, int level);
int feat_rank(struct char_data *ch, int feat);
bool has_feat(struct char_data *ch, int feat);
int find_feat(const char *name);

int general_feats_earned(struct char_data *ch);
int bonus_feats_earned(struct char_data *ch);
int feats_chosen(struct char_data *ch);
int feats_unspent(struct char_data *ch);
bool can_choose_feat(struct char_data *ch, int feat, char *why, size_t size);
void feat_points(struct char_data *ch, int *hp, int *psp);
void learn_feat(struct char_data *ch, int feat);
void forget_feat(struct char_data *ch, int feat);
void feat_requirements(int feat, char *buf, size_t size);

int ability_raises_earned(struct char_data *ch);
int ability_raises_unspent(struct char_data *ch);

int favored_enemy_step(int level);
int sneak_attack_dice(struct char_data *ch);
int holy_strike_dice(struct char_data *ch, struct char_data *victim);
int quarry_bonus(struct char_data *ch);
int feat_skill_bonus(struct char_data *ch, int skill);
int skill_chance(struct char_data *ch, int skill);
int defense_chance(struct char_data *ch, int skill);
int attacks_of_opportunity(struct char_data *ch);
int meta_feat(struct char_data *ch, int meta, bool power);
int meta_apply_dice(int meta, int num, int size, int bonus);
bool spend_focus(struct char_data *ch, int use);

#endif /* _FEATS_H_ */

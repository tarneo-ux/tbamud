/**
* @file psionics.h
* Psionic powers, and the power points that pay for them.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _PSIONICS_H_
#define _PSIONICS_H_

/* Powers share the numbers of spells, so that they can be known, resisted, put
 * in objects and wear off like spells. The numbers are saved in player files. */
#define FIRST_POWER                      71

/* 1st level */
#define POWER_MIND_THRUST                71
#define POWER_ENERGY_RAY                 72
#define POWER_CRYSTAL_SHARD              73
#define POWER_VIGOR                      74
#define POWER_INERTIAL_ARMOR             75
#define POWER_FORCE_SCREEN               76
#define POWER_DEFENSIVE_PRECOGNITION     77
#define POWER_OFFENSIVE_PRECOGNITION     78
#define POWER_OFFENSIVE_PRESCIENCE       79
#define POWER_DEMORALIZE                 80
#define POWER_ENTANGLING_ECTOPLASM       81
#define POWER_CHARM                      82
/* 2nd level */
#define POWER_EGO_WHIP                   83
#define POWER_ENERGY_MISSILE             84
#define POWER_ENERGY_PUSH                85
#define POWER_BIOFEEDBACK                86
#define POWER_CONCUSSION_BLAST           87
#define POWER_ANIMAL_AFFINITY            88
#define POWER_SWARM_OF_CRYSTALS          89
#define POWER_SUSTENANCE                 90
/* 3rd level */
#define POWER_BODY_ADJUSTMENT            91
#define POWER_ENERGY_BOLT                92
#define POWER_ENERGY_BURST               93
#define POWER_DISPEL_PSIONICS            94
#define POWER_MENTAL_BARRIER             95
#define POWER_TOUCHSIGHT                 96
/* 4th level */
#define POWER_ENERGY_BALL                97
#define POWER_MINDWIPE                   98
#define POWER_FLY                        99
#define POWER_DIMENSION_DOOR            100
#define POWER_AURA_SIGHT                101
/* 5th level */
#define POWER_ENERGY_CURRENT            102
#define POWER_PSYCHIC_CRUSH             103
#define POWER_TELEPORT                  104
#define POWER_TRUE_SEEING               105
/* 6th level */
#define POWER_DISINTEGRATE              106
#define POWER_BREATH_OF_THE_DRAGON      107
/* 7th level */
#define POWER_ENERGY_WAVE               108
#define POWER_ULTRABLAST                109
/* 8th level */
#define POWER_IRON_BODY                 110
#define POWER_TRUE_METABOLISM           111
/* 9th level */
#define POWER_TORNADO_BLAST             112
#define POWER_ASSIMILATE                113

#define LAST_POWER                      113
#define NUM_POWERS  (LAST_POWER - FIRST_POWER + 1)

#define IS_POWER(num)  ((num) >= FIRST_POWER && (num) <= LAST_POWER)

/** The difficulty of gathering psionic focus. */
#define FOCUS_DC  20

/** One row of the power table. */
struct power_info
{
  int num;               /**< POWER_xxx, to check the order */
  const char *name;
  int level;             /**< SRD power level, 1 to 9 */
  int dice, sides;       /**< Damage, or 0 if it does none */
  int per_die;           /**< Added for each die */
  int aug_cost;          /**< Extra points that buy one step of augmenting, or 0 */
  int aug_dice;          /**< Dice a step adds */
  bool touch;            /**< Needs a touch attack */
  int save;              /**< SAVE_xxx, or -1 */
  bool save_half;        /**< A save halves the damage instead of negating it */
  int routines;          /**< MAG_xxx */
  int targets;           /**< TAR_xxx */
  bool violent;
  const char *wear_off;
  const char *summary;   /**< For the powers command */
};

extern const struct power_info power_table[NUM_POWERS];

/* Rules */
const struct power_info *get_power(int num);
int power_cost(int level);
int power_min_level(int level);
int power_limit(struct char_data *ch, int num);
int powers_earned(struct char_data *ch);
int powers_known(struct char_data *ch);
int powers_unspent(struct char_data *ch);
int psp_per_level(struct char_data *ch);
int powers_save_dc(struct char_data *ch, const struct power_info *power, int points);

/* The spell system calls these for anything that is a power. */
void assign_powers(void);
void manifest_power(int level, struct char_data *ch, struct char_data *victim, int num);

/* Stepping through space, which is not only for psions */
bool dimension_door(struct char_data *ch, const char *where);

/* Psionic items */
bool power_device(struct char_data *ch, struct obj_data *obj, int num);

ACMD(do_manifest);
ACMD(do_concentrate);
ACMD(do_powers);
ACMD(do_focus);

#endif /* _PSIONICS_H_ */

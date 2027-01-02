/**
* @file spells.h
* Constants and function prototypes for the spell system.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*
* All rights reserved.  See license for complete information.
* Copyright (C) 1993, 94 by the Trustees of the Johns Hopkins University
* CircleMUD is based on DikuMUD, Copyright (C) 1990, 1991.
*/
#ifndef _SPELLS_H_
#define _SPELLS_H_

#define DEFAULT_STAFF_LVL	12
#define DEFAULT_WAND_LVL	12

#define CAST_UNDEFINED	(-1)
#define CAST_SPELL	0
#define CAST_POTION	1
#define CAST_WAND	2
#define CAST_STAFF	3
#define CAST_SCROLL	4

#define MAG_DAMAGE	(1 << 0)
#define MAG_AFFECTS	(1 << 1)
#define MAG_UNAFFECTS	(1 << 2)
#define MAG_POINTS	(1 << 3)
#define MAG_ALTER_OBJS	(1 << 4)
#define MAG_GROUPS	(1 << 5)
#define MAG_MASSES	(1 << 6)
#define MAG_AREAS	(1 << 7)
#define MAG_SUMMONS	(1 << 8)
#define MAG_CREATIONS	(1 << 9)
#define MAG_MANUAL	(1 << 10)
#define MAG_ROOMS   (1 << 11)
#define MAG_MULTI	(1 << 12)
/* Added to MAG_DAMAGE, MAG_MULTI or MAG_AREAS: every hit needs an attack roll. */
#define MAG_ATTACK	(1 << 13)

#define TYPE_UNDEFINED               (-1)
#define SPELL_RESERVED_DBC            0  /* SKILL NUMBER ZERO -- RESERVED */

/* PLAYER SPELLS -- Numbered from 1 to MAX_SPELLS */
#define SPELL_ARMOR                   1 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_TELEPORT                2 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_BLESS                   3 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_BLINDNESS               4 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_BURNING_HANDS           5 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_CALL_LIGHTNING          6 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_CHARM                   7 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_CHILL_TOUCH             8 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_CLONE                   9 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_COLOR_SPRAY            10 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_CONTROL_WEATHER        11 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_CREATE_FOOD            12 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_CREATE_WATER           13 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_CURE_BLIND             14 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_CURE_CRITIC            15 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_CURE_LIGHT             16 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_CURSE                  17 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_DETECT_ALIGN           18 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_DETECT_INVIS           19 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_DETECT_MAGIC           20 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_DETECT_POISON          21 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_SMITE                  22 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_EARTHQUAKE             23 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_ENCHANT_WEAPON         24 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_ENERGY_DRAIN           25 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_FIREBALL               26 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_HARM                   27 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_HEAL                   28 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_INVISIBLE              29 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_LIGHTNING_BOLT         30 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_LOCATE_OBJECT          31 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_MAGIC_MISSILE          32 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_POISON                 33 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_PROT_FROM_EVIL         34 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_REMOVE_CURSE           35 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_SANCTUARY              36 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_SHOCKING_GRASP         37 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_SLEEP                  38 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_STRENGTH               39 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_SUMMON                 40 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_VENTRILOQUATE          41 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_WORD_OF_RECALL         42 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_REMOVE_POISON          43 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_SENSE_LIFE             44 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_ANIMATE_DEAD           45 /* Reserved Skill[] DO NOT CHANGE */
/* 46 was dispel good, before it became part of smite. */
#define OLD_SPELL_DISPEL_GOOD        46 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_GROUP_ARMOR            47 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_GROUP_HEAL             48 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_GROUP_RECALL           49 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_INFRAVISION            50 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_WATERWALK              51 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_IDENTIFY               52 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_FLY                    53 /* Reserved Skill[] DO NOT CHANGE */
#define SPELL_DARKNESS               54
#define SPELL_SCORCHING_RAY          55
#define SPELL_ICE_STORM              56
#define SPELL_FLAME_STRIKE           57
#define SPELL_CHAIN_LIGHTNING        58
#define SPELL_FAERIE_FIRE            59 /* Only drow learn it. */
#define SPELL_LESSER_MANA_SHIELD     60
#define SPELL_MANA_SHIELD            61
#define SPELL_GREATER_MANA_SHIELD    62
#define SPELL_FIRE_SHIELD            63
#define SPELL_ICE_SHIELD             64
#define SPELL_STORM_SHIELD           65
#define SPELL_SPIRIT_GUARDIANS       66
#define SPELL_GREATER_SANCTUARY      67
#define SPELL_LESSER_REGENERATION    68
#define SPELL_GREATER_REGENERATION   69
#define SPELL_PROT_FROM_ELEMENTS     70
#define SPELL_MIRROR_IMAGE           71
#define SPELL_SLOW                   72
#define SPELL_HASTE                  73
#define SPELL_DISINTEGRATE           74
#define SPELL_HOLY_WORD              75
#define SPELL_MAGIC_ARMOR            76
#define SPELL_ARCANE_ARMOR           77
#define SPELL_POWER_WORD_PAIN        78
#define SPELL_POWER_WORD_STUN        79
#define SPELL_POWER_WORD_KILL        80
/* Only hybrid classes learn these. The code counts on each group being in order. */
#define SPELL_IMBUE_FIRE             81
#define SPELL_IMBUE_ICE              82
#define SPELL_IMBUE_LIGHTNING        83
#define SPELL_RUNE_WARDING           84
#define SPELL_RUNE_SPITE             85
#define SPELL_RUNE_HAVEN             86
#define SPELL_RUNE_SEALING           87
#define SPELL_HOLY_STRIKE            88
#define SPELL_UNRAVEL                89
#define SPELL_MANABURN               90
#define SPELL_DARKFIRE               91
#define SPELL_SUNLANCE               92
#define SPELL_FIRST_LIGHT            93
#define SPELL_MIND_THRUST            94
#define SPELL_FORCE_WALL             95
/** Total Number of defined spells */
#define NUM_SPELLS                   95

/* Insert new spells here, up to MAX_SPELLS */
#define MAX_SPELLS		    130

/* PLAYER SKILLS - Numbered from MAX_SPELLS+1 to MAX_SKILLS */
#define SKILL_BACKSTAB              131 /* Reserved Skill[] DO NOT CHANGE */
#define SKILL_BASH                  132 /* Reserved Skill[] DO NOT CHANGE */
#define SKILL_HIDE                  133 /* Reserved Skill[] DO NOT CHANGE */
#define SKILL_KICK                  134 /* Reserved Skill[] DO NOT CHANGE */
#define SKILL_PICK_LOCK             135 /* Reserved Skill[] DO NOT CHANGE */
#define SKILL_WHIRLWIND             136 
#define SKILL_RESCUE                137 /* Reserved Skill[] DO NOT CHANGE */
#define SKILL_SNEAK                 138 /* Reserved Skill[] DO NOT CHANGE */
#define SKILL_STEAL                 139 /* Reserved Skill[] DO NOT CHANGE */
#define SKILL_TRACK                 140 /* Reserved Skill[] DO NOT CHANGE */
#define SKILL_BANDAGE               141 /* Reserved Skill[] DO NOT CHANGE */
#define SKILL_MEDITATION            142
#define SKILL_SECOND_ATTACK         143
#define SKILL_THIRD_ATTACK          144
#define SKILL_FOURTH_ATTACK         145
#define SKILL_SLASHING              146
#define SKILL_PIERCING              147
#define SKILL_BLUDGEONING           148
#define SKILL_CIRCLE                149
#define SKILL_SECOND_BACKSTAB       150
#define SKILL_EVADE                 151
#define SKILL_SHIELD_BLOCK          152
#define SKILL_PARRY                 153
#define SKILL_DISARM                154
#define SKILL_TREAT_POISON          155
#define SKILL_POISON_BLADE          156
#define SKILL_SCOUT                 157
#define SKILL_SHARPEN_BLADE         158
#define SKILL_ARCANE_LORE           159
#define SKILL_SCRIBE_SCROLL         160
#define SKILL_DODGE                 161
#define SKILL_ENHANCED_DAMAGE       162
#define SKILL_TAUNT                 163
#define SKILL_FEINT                 164
#define SKILL_CLEAVE                165
#define SKILL_COUNTER_ATTACK        166
#define SKILL_SECOND_WIND           167
#define SKILL_EXECUTE               168
#define SKILL_DIRTY_TRICK           169
#define SKILL_CRIPPLING_STRIKE      170
#define SKILL_VANISH                171
#define SKILL_TWO_WEAPON            172
#define SKILL_ARCANE_FOCUS          173
#define SKILL_TURN_UNDEAD           174
#define SKILL_DISCHARGE             175
#define SKILL_SHATTER               176
/* Nobody practices these: they are powers of the remort classes, and have a
 * number for the messages of their damage. */
#define SKILL_HARROW                177
#define SKILL_HALLOW                178
#define SKILL_FINAL_REST            179
#define SKILL_VERDICT               180
/* An aasimar's daylight, for the same reason. */
#define SKILL_DAYLIGHT              181
/* A dawncaller's daybreak, and the end of a warlock's debt. */
#define SKILL_DAYBREAK              182
#define SKILL_DEBT                  183
/* The two palms of a monk. */
#define SKILL_DARK_PALM             184
#define SKILL_LIGHT_PALM            185

/* New skills may be added here up to MAX_SKILLS (200) */

/* NON-PLAYER AND OBJECT SPELLS AND SKILLS: The practice levels for the spells
 * and skills below are _not_ recorded in the players file; therefore, the
 * intended use is for spells and skills associated with objects (such as
 * SPELL_IDENTIFY used with scrolls of identify) or non-players (such as NPC
 * only spells). */

#define SPELL_LESSER_ANTIDOTE        201 /* The potion's effect: no one can cast it. */

/* A dragonborn's breath weapon. These are damage types for messages and scripts:
 * no one can cast them. */
#define SPELL_FIRE_BREATH            202
#define SPELL_POISON_BREATH          203
#define SPELL_FROST_BREATH           204
#define SPELL_LIGHTNING_BREATH       206

/* To make an affect induced by dg_affect look correct on 'stat' we need to
 * define it with a 'spellname'. */
#define SPELL_DG_AFFECT              298

#define TOP_SPELL_DEFINE	     299
/* NEW NPC/OBJECT SPELLS can be inserted here up to 299 */

/* WEAPON ATTACK TYPES */
#define TYPE_HIT        300
#define TYPE_STING      301
#define TYPE_WHIP       302
#define TYPE_SLASH      303
#define TYPE_BITE       304
#define TYPE_BLUDGEON   305
#define TYPE_CRUSH      306
#define TYPE_POUND      307
#define TYPE_CLAW       308
#define TYPE_MAUL       309
#define TYPE_THRASH     310
#define TYPE_PIERCE     311
#define TYPE_BLAST		  312
#define TYPE_PUNCH		  313
#define TYPE_STAB		    314
/** The total number of attack types */
#define NUM_ATTACK_TYPES  15

/* new attack types can be added here - up to TYPE_BLEEDING */
#define TYPE_BLEEDING		     398
#define TYPE_SUFFERING		     399

/* Saving throws */
#define SAVING_NONE  (-1)	/* The spell cannot be resisted */
#define SAVING_FORT   0	/* Fortitude: toughness, from Constitution */
#define SAVING_REFLEX 1	/* Reflex: dodging, from Dexterity */
#define SAVING_WILL   2	/* Will: mental resistance, from Wisdom */

/***
 **Possible Targets:
 **  TAR_IGNORE    : IGNORE TARGET.
 **  TAR_CHAR_ROOM : PC/NPC in room.
 **  TAR_CHAR_WORLD: PC/NPC in world.
 **  TAR_FIGHT_SELF: If fighting, and no argument, select tar_char as self.
 **  TAR_FIGHT_VICT: If fighting, and no argument, select tar_char as victim (fighting).
 **  TAR_SELF_ONLY : If no argument, select self, if argument check that it IS self.
 **  TAR_NOT_SELF  : Target is anyone else besides self.
 **  TAR_OBJ_INV   : Object in inventory.
 **  TAR_OBJ_ROOM  : Object in room.
 **  TAR_OBJ_WORLD : Object in world.
 **  TAR_OBJ_EQUIP : Object held.
 ***/
#define TAR_IGNORE      (1 << 0)
#define TAR_CHAR_ROOM   (1 << 1)
#define TAR_CHAR_WORLD  (1 << 2)
#define TAR_FIGHT_SELF  (1 << 3)
#define TAR_FIGHT_VICT  (1 << 4)
#define TAR_SELF_ONLY   (1 << 5) /* Only a check, use with i.e. TAR_CHAR_ROOM */
#define TAR_NOT_SELF   	(1 << 6) /* Only a check, use with i.e. TAR_CHAR_ROOM */
#define TAR_OBJ_INV     (1 << 7)
#define TAR_OBJ_ROOM    (1 << 8)
#define TAR_OBJ_WORLD   (1 << 9)
#define TAR_OBJ_EQUIP	  (1 << 10)

struct spell_info_type {
   byte min_position;	/* Position for caster	 */
   int mana_min;	/* Min amount of mana used by a spell (highest lev) */
   int mana_max;	/* Max amount of mana used by a spell (lowest lev) */
   int mana_change;	/* Change in mana used by spell from lev to lev */

   int min_level[NUM_CLASSES];
   int routines;
   byte violent;
   int targets;         /* See below for use with TAR_XXX  */
   const char *name;	/* Input size not limited. Originates from string constants. */
   const char *wear_off_msg;	/* Input size not limited. Originates from string constants. */
};

/* Possible Targets:
   bit 0 : IGNORE TARGET
   bit 1 : PC/NPC in room
   bit 2 : PC/NPC in world
   bit 3 : Object held
   bit 4 : Object in inventory
   bit 5 : Object in room
   bit 6 : Object in world
   bit 7 : If fighting, and no argument, select tar_char as self
   bit 8 : If fighting, and no argument, select tar_char as victim (fighting)
   bit 9 : If no argument, select self, if argument check that it IS self. */
#define SPELL_TYPE_SPELL   0
#define SPELL_TYPE_POTION  1
#define SPELL_TYPE_WAND    2
#define SPELL_TYPE_STAFF   3
#define SPELL_TYPE_SCROLL  4

#define ASPELL(spellname) \
void	spellname(int level, struct char_data *ch, \
		  struct char_data *victim, struct obj_data *obj)

#define MANUAL_SPELL(spellname)	spellname(level, caster, cvict, ovict);

ASPELL(spell_create_water);
ASPELL(spell_recall);
ASPELL(spell_teleport);
ASPELL(spell_summon);
ASPELL(spell_locate_object);
ASPELL(spell_charm);
ASPELL(spell_information);
ASPELL(spell_identify);
ASPELL(spell_enchant_weapon);
ASPELL(spell_detect_poison);

/* basic magic calling functions */

int find_skill_num(char *name);

/* Learning spells */

bool is_spell(int num);

bool spell_in_reach(struct char_data *ch, int spellnum);
bool class_knows_spell(struct char_data *ch, int spellnum);
bool knows_spell(struct char_data *ch, int spellnum);
int regeneration_points(int spellnum, int level);
bool is_shield_spell(int spellnum);
int shield_mana(int spellnum, int level);
int shield_strength(int spellnum, int level);
struct affected_type *shield_affect(struct char_data *ch);
int shield_points(struct char_data *ch);
struct affected_type *armor_affect(struct char_data *ch);
bool greater_guardians(struct char_data *ch);
int shield_absorb(struct char_data *ch, int dam);
bool is_elemental_shield(int spellnum);
int mirror_image_count(int level);
int power_word_kill_limit(int level);
bool power_word_fails(struct char_data *ch, struct char_data *victim, int spellnum, int level);
int mirror_images(struct char_data *ch);
bool image_takes_blow(struct char_data *ch);
int mag_manacost(struct char_data *ch, int spellnum);
int faerie_fire_penalty(int level);
int armor_spell_bonus(int level);
int spell_damage_type(int spellnum);
int spell_power(struct char_data *ch, int spellnum);
int grow_mage_damage(int level, int dam);
int add_healing_power(struct char_data *ch, int healing);

int spell_learn_cost(struct char_data *ch, int spellnum);

void learn_spell(struct char_data *ch, int spellnum);

int mag_damage(int level, struct char_data *ch, struct char_data *victim,
  int spellnum, int savetype);

void mag_affects(int level, struct char_data *ch, struct char_data *victim,
  int spellnum, int savetype);

void mag_groups(int level, struct char_data *ch, int spellnum, int savetype);

void mag_masses(int level, struct char_data *ch, int spellnum, int savetype);

bool spared_by_area_attack(struct char_data *ch, struct char_data *tch, int attacknum);
void mag_areas(int level, struct char_data *ch, int spellnum, int savetype);

int mag_multi(int level, struct char_data *ch, struct char_data *victim,
  int spellnum, int savetype);

void mag_rooms(int level, struct char_data *ch, int spellnum);

void mag_summons(int level, struct char_data *ch, struct obj_data *obj,
 int spellnum, int savetype);

void mag_points(int level, struct char_data *ch, struct char_data *victim,
 int spellnum, int savetype);

void mag_unaffects(int level, struct char_data *ch, struct char_data *victim,
  int spellnum, int type);

void mag_alter_objs(int level, struct char_data *ch, struct obj_data *obj,
  int spellnum, int type);

void mag_creations(int level, struct char_data *ch, int spellnum);

int	call_magic(struct char_data *caster, struct char_data *cvict,
  struct obj_data *ovict, int spellnum, int level, int casttype);

void	mag_objectmagic(struct char_data *ch, struct obj_data *obj,
			char *argument);

int	cast_spell(struct char_data *ch, struct char_data *tch,
  struct obj_data *tobj, int spellnum);
int	ability_level(struct char_data *ch, int num);
bool	may_hinder(struct char_data *ch, struct char_data *victim);
void	provoke(struct char_data *ch, struct char_data *victim);
bool	cast_known_spell(struct char_data *ch, struct char_data *tch,
  struct obj_data *tobj, int spellnum);

/* other prototypes */
void spell_level(int spell, int chclass, int level);
void init_spell_levels(void);
const char *skill_name(int num);

/* From magic.c */
int save_bonus(struct char_data *ch, int type);
int magic_missile_count(int level);
bool spell_attack_hits(struct char_data *ch, struct char_data *victim, int spellnum);

int spell_save_type(int spellnum);
int spell_save_dc(struct char_data *ch, int level);
bool save_roll_succeeds(int roll, int bonus, int dc);
bool mag_savingthrow(struct char_data *ch, struct char_data *victim, int type, int level);
bool saving_throw(struct char_data *ch, struct char_data *victim, int type, int dc, int extra);

/* Poison, from magic.c. Its strength depends on the level of whoever poisons. */
#define POISON_NONE     0
#define POISON_WEAK     1
#define POISON_MODERATE 2
#define POISON_STRONG   3
#define POISON_DEADLY   4

/* What became of an attempt to poison someone. */
#define POISON_NO_EFFECT 0	/* A poison at least as strong is at work. */
#define POISON_RESISTED  1
#define POISON_TOOK_HOLD 2

int poison_strength(int level);
int poison_char(struct char_data *ch, struct char_data *victim, int level, int dc);
void poison_from_food(struct char_data *ch);
bool cure_poison(struct char_data *ch);
bool weaken_poison(struct char_data *ch, int levels);
int poison_dc(struct char_data *ch);
bool poison_was_treated(struct char_data *ch);
void mark_poison_treated(struct char_data *ch);
int roll_poison_damage(struct char_data *ch);
void affect_update(void);

/* from spell_parser.c */
ACMD(do_cast);
ACMD(do_study);
ACMD(do_scribe);
/* What do_scribe() writes on: a scroll with no spell of its own. */
#define SCRIBED_SCROLL_VNUM 72
#define SCRIBE_COST_PER_LEVEL 25
void unused_spell(int spl);
void mag_assign_spells(void);

/* Global variables */
extern struct spell_info_type spell_info[];
extern char cast_arg2[];
extern const char *unused_spellname;

#endif /* _SPELLS_H_ */

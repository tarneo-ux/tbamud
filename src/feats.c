/**************************************************************************
*  File: feats.c                                           Part of tbaMUD *
*  Usage: The feat table, and the rules for choosing feats.               *
*                                                                         *
*  Feats are from the 3.5 SRD. Where one speaks of levels, the numbers    *
*  below are SRD levels: see effective_level() in d20.c.                  *
*                                                                         *
*  All rights reserved.  See license for complete information.            *
**************************************************************************/

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "comm.h"
#include "spells.h"
#include "d20.h"
#include "feats.h"
#include "race.h"
#include "remort.h"

#define CB(chclass)  (1 << (chclass))
#define WIZ          CB(CLASS_MAGIC_USER)
#define CLE          CB(CLASS_CLERIC)
#define ROG          CB(CLASS_THIEF)
#define FTR          CB(CLASS_WARRIOR)
#define PSI          CB(CLASS_PSION)
#define RGR          CB(CLASS_RANGER)

/* class_needed for feats that ask for any caster, or for power points. */
#define NEEDS_NO_CLASS   (-1)
#define NEEDS_CASTER     (-2)
#define NEEDS_PSIONICS   (-3)

#define COMBAT   FEAT_TYPE_COMBAT
#define GENERAL  FEAT_TYPE_GENERAL
#define MAGIC    FEAT_TYPE_MAGIC
#define PSIONIC  FEAT_TYPE_PSIONIC
#define ROGUE    FEAT_TYPE_ROGUE
#define RANGERF  FEAT_TYPE_RANGER
#define CLASSF   FEAT_TYPE_CLASS
#define LEGACY   FEAT_TYPE_LEGACY

const char *feat_type_names[] = {
  "Combat", "General", "Magic", "Psionic", "Rogue special abilities",
  "Ranger favored enemies", "Class features", "Legacy", "\n"
};

const char *meta_names[] = {
  "none", "extend", "empower", "maximize", "quicken", "twin", "\n"
};

const char *focus_names[] = {
  "nothing", "weapon", "impact", "endowment", "\n"
};

/* In the order of the FEAT_ defines.
 * name, type, repeats, bonus feat for, ability and score, base attack bonus,
 * class and SRD level, other feats, what it does */
const struct feat_info feat_table[NUM_FEATS] = {
  { "none", GENERAL, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 }, "" },

  { "power attack", COMBAT, FALSE, FTR, ABIL_STR, 13, 1, NEEDS_NO_CLASS, 0, { 0, 0 },
    "trade attack bonus for damage with 'powerattack'" },
  { "cleave", COMBAT, FALSE, FTR, ABIL_STR, 13, 1, NEEDS_NO_CLASS, 0, { FEAT_POWER_ATTACK, 0 },
    "dropping an enemy gives you a free attack on another, once a round" },
  { "great cleave", COMBAT, FALSE, FTR, ABIL_STR, 13, 4, NEEDS_NO_CLASS, 0, { FEAT_CLEAVE, 0 },
    "cleave as often as you drop enemies" },
  { "combat expertise", COMBAT, FALSE, FTR, ABIL_INT, 13, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "trade attack bonus for armor class with 'expertise'" },
  { "dodge", COMBAT, FALSE, FTR, ABIL_DEX, 13, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+1 armor class against whoever you are fighting" },
  { "mobility", COMBAT, FALSE, FTR, ABIL_DEX, 13, 0, NEEDS_NO_CLASS, 0, { FEAT_DODGE, 0 },
    "+4 armor class against attacks of opportunity" },
  { "spring attack", COMBAT, FALSE, FTR, ABIL_DEX, 13, 4, NEEDS_NO_CLASS, 0, { FEAT_MOBILITY, 0 },
    "fleeing a fight provokes no attacks of opportunity" },
  { "combat reflexes", COMBAT, FALSE, FTR, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "more attacks of opportunity each round, by your Dexterity" },
  { "improved initiative", COMBAT, FALSE, FTR, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+4 initiative" },
  { "weapon focus", COMBAT, FALSE, FTR, 0, 0, 1, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+1 attack with weapons" },
  { "greater weapon focus", COMBAT, FALSE, FTR, 0, 0, 1, CLASS_WARRIOR, 8, { FEAT_WEAPON_FOCUS, 0 },
    "another +1 attack with weapons" },
  { "weapon specialization", COMBAT, FALSE, FTR, 0, 0, 1, CLASS_WARRIOR, 4, { FEAT_WEAPON_FOCUS, 0 },
    "+2 damage with weapons" },
  { "greater weapon specialization", COMBAT, FALSE, FTR, 0, 0, 1, CLASS_WARRIOR, 12,
    { FEAT_WEAPON_SPEC, FEAT_GREATER_WEAPON_FOCUS }, "another +2 damage with weapons" },
  { "improved critical", COMBAT, FALSE, FTR, 0, 0, 8, NEEDS_NO_CLASS, 0, { 0, 0 },
    "your weapon threatens a critical hit twice as often" },
  { "weapon finesse", COMBAT, FALSE, FTR, 0, 0, 1, NEEDS_NO_CLASS, 0, { 0, 0 },
    "attack and do damage with Dexterity instead of Strength, using a light weapon or none" },
  { "improved unarmed strike", COMBAT, FALSE, FTR, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "your bare hands do 1d6 damage, and more for a monk" },
  { "improved trip", COMBAT, FALSE, FTR, ABIL_INT, 13, 0, NEEDS_NO_CLASS, 0, { FEAT_COMBAT_EXPERTISE, 0 },
    "+4 to trip, and a free attack on whoever you trip" },
  { "improved disarm", COMBAT, FALSE, FTR, ABIL_INT, 13, 0, NEEDS_NO_CLASS, 0, { FEAT_COMBAT_EXPERTISE, 0 },
    "+4 to disarm" },
  { "improved bash", COMBAT, FALSE, FTR, ABIL_STR, 13, 0, NEEDS_NO_CLASS, 0, { FEAT_POWER_ATTACK, 0 },
    "+4 to bash" },
  { "improved grapple", COMBAT, FALSE, FTR, ABIL_DEX, 13, 0, NEEDS_NO_CLASS, 0, { FEAT_IMPROVED_UNARMED, 0 },
    "+4 to grapple" },
  { "blind-fight", COMBAT, FALSE, FTR, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "being blinded does not spoil your aim or your defense" },

  { "toughness", GENERAL, TRUE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+8 hit points each time you take it" },
  { "great fortitude", GENERAL, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+2 Fortitude saves" },
  { "iron will", GENERAL, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+2 Will saves" },
  { "lightning reflexes", GENERAL, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+2 Reflex saves" },
  { "endurance", GENERAL, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "recover movement half as fast again, and suffer half as much from poison" },
  { "diehard", GENERAL, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { FEAT_ENDURANCE, 0 },
    "never bleed to death: you are stable as soon as you fall" },
  { "alertness", GENERAL, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+10% to notice people sneaking, hiding or stealing" },
  { "stealthy", GENERAL, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+10% to sneak and hide" },
  { "nimble fingers", GENERAL, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+10% to pick locks and disarm" },
  { "deft hands", GENERAL, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+10% to steal" },
  { "self-sufficient", GENERAL, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+10% to bandage and track, and +2 to stop bleeding untrained" },
  { "run", GENERAL, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "every move costs one movement point less" },

  { "combat casting", MAGIC, FALSE, 0, 0, 0, 0, NEEDS_CASTER, 1, { 0, 0 },
    "+4 to keep hold of a spell when you are hit" },
  { "spell focus", MAGIC, FALSE, 0, 0, 0, 0, NEEDS_CASTER, 1, { 0, 0 },
    "your spells are harder to resist: +1 DC" },
  { "greater spell focus", MAGIC, FALSE, 0, 0, 0, 0, NEEDS_CASTER, 1, { FEAT_SPELL_FOCUS, 0 },
    "another +1 DC" },
  { "extend spell", MAGIC, FALSE, WIZ, 0, 0, 0, NEEDS_CASTER, 1, { 0, 0 },
    "'metamagic extend': spells last twice as long, for half as much mana again" },
  { "empower spell", MAGIC, FALSE, WIZ, 0, 0, 0, NEEDS_CASTER, 1, { 0, 0 },
    "'metamagic empower': half as much damage or healing again, for twice the mana" },
  { "maximize spell", MAGIC, FALSE, WIZ, 0, 0, 0, NEEDS_CASTER, 5, { 0, 0 },
    "'metamagic maximize': every die at its highest, for two and a half times the mana" },
  { "quicken spell", MAGIC, FALSE, WIZ, 0, 0, 0, NEEDS_CASTER, 7, { 0, 0 },
    "'metamagic quicken': cast without losing your attacks, for three times the mana" },

  { "combat manifestation", PSIONIC, FALSE, PSI, 0, 0, 0, NEEDS_PSIONICS, 0, { 0, 0 },
    "+4 to keep hold of a power when you are hit" },
  { "psionic meditation", PSIONIC, FALSE, PSI, ABIL_WIS, 13, 0, NEEDS_PSIONICS, 4, { 0, 0 },
    "gather your focus in a moment, even in a fight" },
  { "narrow mind", PSIONIC, FALSE, PSI, ABIL_WIS, 13, 0, NEEDS_PSIONICS, 0, { 0, 0 },
    "+4 to gather your focus" },
  { "psionic body", PSIONIC, FALSE, PSI, 0, 0, 0, NEEDS_PSIONICS, 0, { 0, 0 },
    "+2 hit points for each psionic feat you have" },
  { "psionic talent", PSIONIC, TRUE, PSI, 0, 0, 0, NEEDS_PSIONICS, 0, { 0, 0 },
    "+2 power points, and one more each time you take it again" },
  { "speed of thought", PSIONIC, FALSE, PSI, ABIL_WIS, 13, 0, NEEDS_PSIONICS, 0, { 0, 0 },
    "moving costs half as much while you are focused" },
  { "psionic weapon", PSIONIC, FALSE, PSI, ABIL_STR, 13, 0, NEEDS_PSIONICS, 0, { 0, 0 },
    "'focus weapon': spend your focus for +2d6 damage on a hit" },
  { "greater psionic weapon", PSIONIC, FALSE, PSI, ABIL_STR, 13, 5, NEEDS_PSIONICS, 0, { FEAT_PSIONIC_WEAPON, 0 },
    "the damage is +4d6 instead" },
  { "deep impact", PSIONIC, FALSE, PSI, ABIL_STR, 13, 5, NEEDS_PSIONICS, 0, { FEAT_PSIONIC_WEAPON, 0 },
    "'focus impact': spend your focus to strike past armor" },
  { "psionic dodge", PSIONIC, FALSE, PSI, ABIL_DEX, 13, 0, NEEDS_PSIONICS, 0, { FEAT_DODGE, 0 },
    "+1 armor class while you are focused" },
  { "psionic endowment", PSIONIC, FALSE, PSI, 0, 0, 0, CLASS_PSION, 1, { 0, 0 },
    "'focus endowment': spend your focus for +1 DC on a power" },
  { "greater psionic endowment", PSIONIC, FALSE, PSI, 0, 0, 0, CLASS_PSION, 1, { FEAT_PSIONIC_ENDOWMENT, 0 },
    "the DC is +2 instead" },
  { "extend power", PSIONIC, FALSE, PSI, 0, 0, 0, CLASS_PSION, 1, { 0, 0 },
    "'metapsionic extend': focus and 2 power points make a power last twice as long" },
  { "empower power", PSIONIC, FALSE, PSI, 0, 0, 0, CLASS_PSION, 1, { 0, 0 },
    "'metapsionic empower': focus and 2 power points add half as much again" },
  { "maximize power", PSIONIC, FALSE, PSI, 0, 0, 0, CLASS_PSION, 5, { 0, 0 },
    "'metapsionic maximize': focus and 4 power points make every die its highest" },
  { "quicken power", PSIONIC, FALSE, PSI, 0, 0, 0, CLASS_PSION, 7, { 0, 0 },
    "'metapsionic quicken': focus and 6 power points let you manifest and still attack" },
  { "twin power", PSIONIC, FALSE, PSI, 0, 0, 0, CLASS_PSION, 7, { 0, 0 },
    "'metapsionic twin': focus and 6 power points make a power take effect twice" },

  { "improved evasion", ROGUE, FALSE, ROG, 0, 0, 0, CLASS_THIEF, 10, { 0, 0 },
    "half damage even when you fail to jump clear" },
  { "crippling strike", ROGUE, FALSE, ROG, 0, 0, 0, CLASS_THIEF, 10, { 0, 0 },
    "sneak attacks also take 2 points of Strength" },
  { "opportunist", ROGUE, FALSE, ROG, 0, 0, 0, CLASS_THIEF, 10, { 0, 0 },
    "once a round, strike an enemy that someone else in your group has just hit" },
  { "slippery mind", ROGUE, FALSE, ROG, 0, 0, 0, CLASS_THIEF, 10, { 0, 0 },
    "a second chance at any failed Will save" },
  { "defensive roll", ROGUE, FALSE, ROG, 0, 0, 0, CLASS_THIEF, 10, { 0, 0 },
    "a Reflex save halves a blow that would drop you" },

  { "extra attack", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "one more attack each round" },
  { "sneak attack", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "extra damage to anyone not fighting you, off their feet, or defenseless" },
  { "evasion", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "no damage at all when you make a Reflex save for half" },
  { "uncanny dodge", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "you are never caught flat-footed" },
  { "improved uncanny dodge", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "sneak attacks do you no extra harm" },

  { "two-weapon fighting", COMBAT, FALSE, FTR, ABIL_DEX, 15, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "'hold' a second weapon to attack with it too; both strike a little wildly" },
  { "improved two-weapon fighting", COMBAT, FALSE, FTR, ABIL_DEX, 17, 6, NEEDS_NO_CLASS, 0,
    { FEAT_TWO_WEAPON, 0 }, "another attack each round with the weapon you hold" },
  { "greater two-weapon fighting", COMBAT, FALSE, FTR, ABIL_DEX, 19, 11, NEEDS_NO_CLASS, 0,
    { FEAT_IMPROVED_TWO_WEAPON, 0 }, "a third attack each round with the weapon you hold" },

  { "favored animals", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to ordinary animals each time you take it" },
  { "favored beasts", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to magical and monstrous beasts each time you take it" },
  { "favored constructs", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to golems and other made things each time you take it" },
  { "favored dragons", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to dragons each time you take it" },
  { "favored elementals", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to elementals each time you take it" },
  { "favored fey", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to the fey each time you take it" },
  { "favored giants", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to giants, ogres and trolls each time you take it" },
  { "favored goblinoids", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to goblins, orcs and their like each time you take it" },
  { "favored humanoids", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to humans, elves, dwarves and other folk each time you take it" },
  { "favored outsiders", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to demons, devils, angels and their like each time you take it" },
  { "favored plants", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to plants, fungi, slimes and oozes each time you take it" },
  { "favored undead", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to the undead each time you take it" },
  { "favored vermin", RANGERF, TRUE, RGR, 0, 0, 0, CLASS_RANGER, 1, { 0, 0 },
    "+2 damage to insects, spiders and worms each time you take it" },

  { "flurry of blows", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "more attacks each round, with bare hands and no armor" },
  { "stunning fist", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "'stun': your next blow with bare hands may stun; Fortitude negates" },
  { "unarmored grace", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "your Wisdom, and more with level, adds to armor class without armor" },
  { "still mind", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+2 to resist charms and sleep" },
  { "fast movement", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "moving costs you less" },
  { "wholeness of body", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "'wholeness': heal yourself, 2 hit points a level" },
  { "diamond body", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "poison does nothing to you" },
  { "abundant step", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "'step north': step out of a fight, and through closed doors" },
  { "diamond soul", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "spells and powers aimed at you may slide off" },
  { "quivering palm", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "'palm': your next blow with bare hands may kill outright; Fortitude negates" },
  { "perfect self", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "damage reduction 10" },
  { "smite evil", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "'smite': your next blow at someone evil hits harder, by Charisma and level" },
  { "divine grace", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "your Charisma adds to every saving throw" },
  { "lay on hands", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "'lay': heal by touch, by level and Charisma" },
  { "turn undead", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "'turn': drive the undead away, or destroy the weakest" },
  { "witchfire", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "'witchfire': a blast you can throw all day; stronger with level" },
  { "patron's ward", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "damage reduction 1, growing to 8 at level 50" },

  { "ki strike", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "your Wisdom, and up to 15 more with level, adds to the damage of your bare hands" },
  { "holy strike", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "1d6 more damage, growing to 7d6 at level 45; half the dice to anyone good" },
  { "quarry", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+1 attack and damage against everyone, growing to +7 at level 45" },
  { "overchannel", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "you can put more points into one power: 1 more, growing to 3 at level 50" },

  { "arcane legacy", LEGACY, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "spells: magic missile, armor at level 12, dispel magic at 26, lightning bolt at 30" },
  { "divine legacy", LEGACY, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "spells: cure light, bless at level 16, cure critic at 30, remove poison at 32" },
  { "wild legacy", LEGACY, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "spells: infravision, waterwalk at level 10, barkskin at 20, call lightning at 36" },
  { "shadow legacy", LEGACY, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "spells: detect invisibility, invisibility at level 12, sleep at 26, blindness at 30" },
  { "wayfarer's legacy", LEGACY, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "spells: create food, create water, word of recall at level 15, fly at 35" },
  { "living legacy", LEGACY, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "powers: vigor, biofeedback at level 16, body adjustment at 26" },
  { "war legacy", LEGACY, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "powers: offensive precognition, defensive precognition at level 10, demoralize at 20" },
  { "energy legacy", LEGACY, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "powers: energy ray, energy missile at level 16, energy bolt at 26" },
  { "open mind legacy", LEGACY, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "powers: entangling ectoplasm, sustenance at 16, touchsight at 26, dimension door at 36, psionic teleport at 46" },

  { "meditate", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "'meditate': heal twice as fast as in sleep, but blows do you double damage" },

  { "weapon mastery", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "+1 damage with weapons, and another every tenth level" },
  { "gear mastery", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "attack and damage bonuses on your gear count half again" },
  { "armor mastery", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "body armor takes 1 off every blow, and another every tenth level" },
  { "circle", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "'circle': stab whoever is fighting you in the back, for half your sneak attack" },
  { "second circle", CLASSF, FALSE, 0, 0, 0, 0, NEEDS_NO_CLASS, 0, { 0, 0 },
    "when you circle you stab twice, the second time at -2 to hit" },
};

/* The dice a rogue's sneak attack adds: the SRD's one at first level and
 * another every second SRD level, and one more every fifth. */
int sneak_attack_dice(struct char_data *ch)
{
  int e = effective_level(GET_LEVEL(ch));

  return IS_THIEF(ch) ? (e + 1) / 2 + e / 5 : 0;
}

/* The dice a paladin's blows add: one, and another every third SRD level, and
 * half as many against someone who is good. */
int holy_strike_dice(struct char_data *ch, struct char_data *victim)
{
  int dice;

  if (!has_feat(ch, FEAT_HOLY_STRIKE) || paladin_fallen(ch))
    return 0;

  dice = 1 + effective_level(GET_LEVEL(ch)) / 3;

  return IS_GOOD(victim) ? dice / 2 : dice;
}

/* What a ranger's eye for prey adds to every attack and every hit: one, and
 * another every third SRD level. */
int quarry_bonus(struct char_data *ch)
{
  return has_feat(ch, FEAT_QUARRY) ? 1 + effective_level(GET_LEVEL(ch)) / 3 : 0;
}

/* What a class gives at a level and what it is, on the 50-level scale: the
 * SRD's levels times two and a half. The warlock is not in the SRD. */
static const struct { int chclass, feat, level; } class_feats[] = {
  { CLASS_WARRIOR, FEAT_WEAPON_MASTERY,          1 },
  { CLASS_WARRIOR, FEAT_GEAR_MASTERY,            1 },
  { CLASS_WARRIOR, FEAT_ARMOR_MASTERY,           1 },

  { CLASS_THIEF,   FEAT_EVASION,                 5 },
  { CLASS_THIEF,   FEAT_CIRCLE,                  5 },
  { CLASS_THIEF,   FEAT_UNCANNY_DODGE,          10 },
  { CLASS_THIEF,   FEAT_IMPROVED_UNCANNY_DODGE, 20 },
  { CLASS_THIEF,   FEAT_SECOND_CIRCLE,          25 },

  { CLASS_MONK,    FEAT_IMPROVED_UNARMED,        1 },
  { CLASS_MONK,    FEAT_FLURRY,                  1 },
  { CLASS_MONK,    FEAT_STUNNING_FIST,           1 },
  { CLASS_MONK,    FEAT_MONK_AC,                 1 },
  { CLASS_MONK,    FEAT_COMBAT_REFLEXES,         5 },
  { CLASS_MONK,    FEAT_EVASION,                 5 },
  { CLASS_MONK,    FEAT_STILL_MIND,              8 },
  { CLASS_MONK,    FEAT_MEDITATE,                8 },
  { CLASS_MONK,    FEAT_FAST_MOVEMENT,           8 },
  { CLASS_MONK,    FEAT_KI_STRIKE,                1 },
  { CLASS_MONK,    FEAT_IMPROVED_TRIP,          15 },
  { CLASS_MONK,    FEAT_WHOLENESS,              18 },
  { CLASS_MONK,    FEAT_IMPROVED_EVASION,       23 },
  { CLASS_MONK,    FEAT_DIAMOND_BODY,           28 },
  { CLASS_MONK,    FEAT_ABUNDANT_STEP,          30 },
  { CLASS_MONK,    FEAT_DIAMOND_SOUL,           33 },
  { CLASS_MONK,    FEAT_QUIVERING_PALM,         38 },
  { CLASS_MONK,    FEAT_PERFECT_SELF,           50 },

  { CLASS_PALADIN, FEAT_SMITE_EVIL,              1 },
  { CLASS_PALADIN, FEAT_DIVINE_GRACE,            5 },
  { CLASS_PALADIN, FEAT_LAY_ON_HANDS,            5 },
  { CLASS_PALADIN, FEAT_TURN_UNDEAD,            10 },
  { CLASS_PALADIN, FEAT_HOLY_STRIKE,              1 },

  { CLASS_RANGER,  FEAT_TWO_WEAPON,              5 },
  { CLASS_RANGER,  FEAT_ENDURANCE,               8 },
  { CLASS_RANGER,  FEAT_QUARRY,                   1 },
  { CLASS_RANGER,  FEAT_IMPROVED_TWO_WEAPON,    15 },
  { CLASS_RANGER,  FEAT_EVASION,                23 },
  { CLASS_RANGER,  FEAT_GREATER_TWO_WEAPON,     28 },

  { CLASS_PSION,   FEAT_OVERCHANNEL,              1 },

  { CLASS_WARLOCK, FEAT_WITCHFIRE,               1 },
  { CLASS_WARLOCK, FEAT_PATRONS_WARD,           10 },
};

/* How often ch's class would give a feat at some level. */
int class_feat_rank(struct char_data *ch, int feat, int level)
{
  size_t i;

  switch (feat) {
  case FEAT_EXTRA_ATTACK:
    return class_attacks(GET_CLASS(ch), level) - 1;
  case FEAT_SNEAK_ATTACK:
    return sneak_attack_dice(ch);
  }

  for (i = 0; i < sizeof(class_feats) / sizeof(*class_feats); i++)
    if (class_feats[i].feat == feat && class_feats[i].chclass == GET_CLASS(ch))
      return level >= class_feats[i].level;

  return 0;
}

/* A ranger's training with two weapons is no use in heavy armor. Anyone who
 * chose those feats has them whatever they wear. */
static bool class_feat_works(struct char_data *ch, int feat)
{
  struct obj_data *armor = GET_EQ(ch, WEAR_BODY);

  if (feat != FEAT_TWO_WEAPON && feat != FEAT_IMPROVED_TWO_WEAPON &&
      feat != FEAT_GREATER_TWO_WEAPON)
    return TRUE;

  return !armor || GET_OBJ_TYPE(armor) != ITEM_ARMOR ||
         GET_OBJ_VAL(armor, 0) <= LIGHT_ARMOR_MAX;
}

/* How many times ch has a feat. Monsters have none: whatever a monster can do
 * is in its own numbers already. */
int feat_rank(struct char_data *ch, int feat)
{
  int rank;

  if (IS_NPC(ch) || feat <= FEAT_NONE || feat >= NUM_FEATS)
    return 0;
  rank = (feat_table[feat].type == CLASSF) ? 0 : GET_FEAT(ch, feat);
  if (!rank && class_feat_works(ch, feat))
    rank = class_feat_rank(ch, feat, GET_LEVEL(ch));

  return rank;
}

bool has_feat(struct char_data *ch, int feat)
{
  return feat_rank(ch, feat) > 0;
}

/* TRUE if every word of input starts the matching word of name. */
static bool matches_words(const char *input, const char *name)
{
  while (*input) {
    while (*input && *name && !isspace(*input) && LOWER(*input) == LOWER(*name)) {
      input++;
      name++;
    }
    if (*input && !isspace(*input))
      return FALSE;
    while (isspace(*input))
      input++;
    while (*name && !isspace(*name))
      name++;
    while (isspace(*name))
      name++;
    if (*input && !*name)
      return FALSE;
  }

  return TRUE;
}

/* A feat by name or abbreviation, or FEAT_NONE. A whole name wins, so that
 * "dodge" is not "uncanny dodge" and "run" is always itself. */
int find_feat(const char *name)
{
  int i;

  while (isspace(*name))
    name++;
  if (!*name)
    return FEAT_NONE;

  for (i = 1; i < NUM_FEATS; i++)
    if (!str_cmp(name, feat_table[i].name))
      return i;
  for (i = 1; i < NUM_FEATS; i++)
    if (matches_words(name, feat_table[i].name))
      return i;

  return FEAT_NONE;
}

/* One feat at first level and another every seventh, on the 50-level scale.
 * The SRD's human has one more. */
int general_feats_earned(struct char_data *ch)
{
  if (IS_NPC(ch) || GET_LEVEL(ch) < 1)
    return 0;

  return 1 + MIN(GET_LEVEL(ch), LVL_IMMORT - 1) / 7 + (GET_RACE(ch) == RACE_HUMAN);
}

/* How many times a ranger has come to know enemies better, 1 to 5: at the
 * SRD's levels 1, 5, 10, 15 and 20. No enemy can be known better than that. */
int favored_enemy_step(int level)
{
  return 1 + (level >= 13) + (level >= 25) + (level >= 38) + (level >= 50);
}

/* Feats a class gives that must come from its own list. */
int bonus_feats_earned(struct char_data *ch)
{
  int level = MIN(GET_LEVEL(ch), LVL_IMMORT - 1);

  if (IS_NPC(ch) || level < 1)
    return 0;

  switch (GET_CLASS(ch)) {
  case CLASS_WARRIOR:
    return 1 + level / 5;
  case CLASS_MAGIC_USER:
    return (level >= 13) + (level >= 25) + (level >= 38) + (level >= 50);
  case CLASS_PSION:
    return 1 + (level >= 13) + (level >= 25) + (level >= 38) + (level >= 50);
  case CLASS_THIEF:
    return (level >= 25) + (level >= 33) + (level >= 40) + (level >= 48);
  case CLASS_RANGER:
    /* A new enemy, and more about one of them. */
    return 2 * favored_enemy_step(level) - 1;
  default:
    return 0;
  }
}

static bool bonus_feat_for(struct char_data *ch, int feat)
{
  return IS_SET(feat_table[feat].bonus_for, CB(GET_CLASS(ch)));
}

int feats_chosen(struct char_data *ch)
{
  int i, total = 0;

  if (IS_NPC(ch))
    return 0;
  for (i = 1; i < NUM_FEATS; i++)
    total += GET_FEAT(ch, i);

  return total;
}

int feats_unspent(struct char_data *ch)
{
  return MAX(0, general_feats_earned(ch) + bonus_feats_earned(ch) + legacies_earned(ch) -
      feats_chosen(ch));
}

/* Would ch's choices still fit in what they have earned with one more feat?
 * General feats can go on anything but a rogue's special abilities and a
 * ranger's favored enemies, bonus feats only on the class's own list, and what
 * remorting gives only on legacies. Nobody has to say which is which. */
static bool feat_fits(struct char_data *ch, int feat)
{
  int general = general_feats_earned(ch), bonus = bonus_feats_earned(ch);
  int i, count, total = 0, general_only = 0, bonus_only = 0, legacies = 0;

  for (i = 1; i < NUM_FEATS; i++) {
    count = GET_FEAT(ch, i) + (i == feat);
    if (feat_table[i].type == LEGACY) {
      legacies += count;
      continue;
    }
    total += count;
    if (!bonus_feat_for(ch, i))
      general_only += count;
    else if (feat_table[i].type == ROGUE || feat_table[i].type == RANGERF)
      bonus_only += count;
  }

  /* The legacies that remorting did not pay for. */
  general -= MAX(0, legacies - legacies_earned(ch));

  return general >= 0 && total <= general + bonus && general_only <= general && bonus_only <= bonus;
}

/* The SRD level at which ch casts, for a feat that asks for one. A warlock
 * casts nothing, but can learn to keep hold of witchfire and to make it and
 * the gifts harder to resist. */
static int feat_caster_level(struct char_data *ch, int feat)
{
  int level = caster_level(ch);

  if (IS_WARLOCK(ch) && (feat == FEAT_COMBAT_CASTING || feat == FEAT_SPELL_FOCUS ||
      feat == FEAT_GREATER_SPELL_FOCUS))
    level = GET_LEVEL(ch);

  return level > 0 ? effective_level(level) : 0;
}

/* The prerequisites of a feat in words. */
void feat_requirements(int feat, char *buf, size_t size)
{
  const struct feat_info *info = &feat_table[feat];
  size_t len = 0;
  int i;

  *buf = '\0';
#define ADD(...) \
  do { \
    if (len < size) \
      len += snprintf(buf + len, size - len, "%s", len ? ", " : ""); \
    if (len < size) \
      len += snprintf(buf + len, size - len, __VA_ARGS__); \
  } while (0)

  if (info->type == LEGACY)
    ADD("to have remorted");
  if (info->score)
    ADD("%s %d", ability_names[info->ability], info->score);
  if (info->bab)
    ADD("base attack bonus +%d", info->bab);
  if (info->chclass == CLASS_WARRIOR)
    ADD("fighter level %d", (info->class_level * 5 + 1) / 2);
  else if (info->chclass == CLASS_THIEF)
    ADD("rogue level %d", (info->class_level * 5 + 1) / 2);
  else if (info->chclass == CLASS_PSION)
    ADD("psion level %d", info->class_level > 1 ? (info->class_level * 5 + 1) / 2 : 1);
  else if (info->chclass == CLASS_RANGER)
    ADD("ranger level %d", info->class_level > 1 ? (info->class_level * 5 + 1) / 2 : 1);
  else if (info->chclass == NEEDS_CASTER)
    ADD("caster level %d", info->class_level > 1 ? (info->class_level * 5 + 1) / 2 : 1);
  else if (info->chclass == NEEDS_PSIONICS && info->class_level > 1)
    ADD("level %d", (info->class_level * 5 + 1) / 2);
  for (i = 0; i < 2; i++)
    if (info->needs[i])
      ADD("%s", feat_table[info->needs[i]].name);
#undef ADD
}

static bool meets_requirements(struct char_data *ch, int feat)
{
  const struct feat_info *info = &feat_table[feat];
  int e = effective_level(GET_LEVEL(ch)), i;

  if (info->score && *ability_score(&ch->real_abils, info->ability) < info->score)
    return FALSE;
  if (info->bab && char_base_attack(ch) < info->bab)
    return FALSE;
  if (info->chclass >= 0 && GET_CLASS(ch) != info->chclass)
    return FALSE;
  if (info->type == LEGACY && GET_REMORTS(ch) < 1)
    return FALSE;
  if (info->chclass == NEEDS_CASTER)
    e = feat_caster_level(ch, feat);
  if (info->chclass != NEEDS_NO_CLASS && e < info->class_level)
    return FALSE;
  for (i = 0; i < 2; i++)
    if (info->needs[i] && !has_feat(ch, info->needs[i]))
      return FALSE;

  return TRUE;
}

/* Can ch choose this feat now? If not, and why is not NULL, it says why. */
bool can_choose_feat(struct char_data *ch, int feat, char *why, size_t size)
{
  char needs[MAX_INPUT_LENGTH];

  if (why)
    *why = '\0';
  if (IS_NPC(ch) || feat <= FEAT_NONE || feat >= NUM_FEATS)
    return FALSE;

  if (feat_table[feat].type == CLASSF) {
    if (why)
      snprintf(why, size, "That comes with a class. It cannot be chosen.");
    return FALSE;
  }
  if (has_feat(ch, feat) && (!feat_table[feat].repeats || GET_FEAT(ch, feat) >= 100)) {
    if (why)
      snprintf(why, size, "You have that feat already.");
    return FALSE;
  }
  if (!meets_requirements(ch, feat)) {
    feat_requirements(feat, needs, sizeof(needs));
    if (why)
      snprintf(why, size, "You do not meet its requirements: %s.", needs);
    return FALSE;
  }
  if (feat_table[feat].type == RANGERF && GET_FEAT(ch, feat) >= favored_enemy_step(GET_LEVEL(ch))) {
    if (why)
      snprintf(why, size, "You know them as well as you can at your level.");
    return FALSE;
  }
  if (feats_unspent(ch) < 1) {
    if (why)
      snprintf(why, size, "You have no feats left to choose.");
    return FALSE;
  }
  if (!feat_fits(ch, feat)) {
    if (why)
      snprintf(why, size, "%s", feat_table[feat].type == ROGUE ?
          "You have no special abilities left to choose." : feat_table[feat].type == RANGERF ?
          "You have no favored enemies left to choose." :
          "What you have left to choose cannot be spent on that.");
    return FALSE;
  }

  return TRUE;
}

/* Hit points from Psionic Body: two for each psionic feat, itself included. */
static int psionic_body_hp(struct char_data *ch)
{
  int i, count = 0;

  if (!has_feat(ch, FEAT_PSIONIC_BODY))
    return 0;
  for (i = 1; i < NUM_FEATS; i++)
    if (feat_table[i].type == PSIONIC)
      count += GET_FEAT(ch, i);

  return 2 * count;
}

/* Hit points and power points that come with every feat ch has chosen. */
void feat_points(struct char_data *ch, int *hp, int *psp)
{
  int talents = GET_FEAT(ch, FEAT_PSIONIC_TALENT);

  *hp = 8 * GET_FEAT(ch, FEAT_TOUGHNESS) + psionic_body_hp(ch);
  *psp = talents * (talents + 3) / 2;   /* 2, then 3 more, then 4 more... */
}

static void change_feat(struct char_data *ch, int feat, int times)
{
  int hp, psp, new_hp, new_psp;

  feat_points(ch, &hp, &psp);
  GET_FEAT(ch, feat) = times;
  feat_points(ch, &new_hp, &new_psp);

  GET_MAX_HIT(ch) += new_hp - hp;
  GET_HIT(ch) += new_hp - hp;
  GET_MAX_PSP(ch) += new_psp - psp;
  GET_PSP(ch) = MAX(0, GET_PSP(ch) + new_psp - psp);
}

/* Give ch a feat, and whatever comes with it once and for all. */
void learn_feat(struct char_data *ch, int feat)
{
  change_feat(ch, feat, GET_FEAT(ch, feat) + 1);
}

/* Take a feat away again, however many times ch has it. */
void forget_feat(struct char_data *ch, int feat)
{
  change_feat(ch, feat, 0);
}

/* An ability point every tenth level, on the 50-level scale. */
int ability_raises_earned(struct char_data *ch)
{
  return IS_NPC(ch) ? 0 : MIN(GET_LEVEL(ch), LVL_IMMORT - 1) / 10;
}

int ability_raises_unspent(struct char_data *ch)
{
  return IS_NPC(ch) ? 0 : MAX(0, ability_raises_earned(ch) - GET_ABILITY_RAISES(ch));
}

/* What ch's feats add to a skill, in percent. */
int feat_skill_bonus(struct char_data *ch, int skill)
{
  switch (skill) {
  case SKILL_SNEAK:
  case SKILL_HIDE:
    return has_feat(ch, FEAT_STEALTHY) ? 10 : 0;
  case SKILL_PICK_LOCK:
  case SKILL_DISARM:
    return has_feat(ch, FEAT_NIMBLE_FINGERS) ? 10 : 0;
  case SKILL_STEAL:
    return has_feat(ch, FEAT_DEFT_HANDS) ? 10 : 0;
  case SKILL_BANDAGE:
  case SKILL_TRACK:
    return has_feat(ch, FEAT_SELF_SUFFICIENT) ? 10 : 0;
  default:
    return 0;
  }
}

/* The ability each skill leans on. */
static int skill_ability(struct char_data *ch, int skill)
{
  switch (skill) {
  case SKILL_BASH:
  case SKILL_KICK:
  case SKILL_RESCUE:
  case SKILL_TRIP:
  case SKILL_GRAPPLE:
  case SKILL_WHIRLWIND:
    return GET_STR(ch);
  case SKILL_TRACK:
  case SKILL_BANDAGE:
  case SKILL_AUTOHYPNOSIS:
    return GET_WIS(ch);
  case SKILL_PSICRAFT:
    return GET_INT(ch);
  case SKILL_USE_PSIONIC_DEVICE:
    return GET_CHA(ch);
  case SKILL_HARVEST:   /* only a character's own scores, as in every craft */
    return MAX(ch->real_abils.dex, ch->real_abils.wis);
  case SKILL_CLEAR_MIND:
    return 10;   /* it is only as good as it is practiced */
  default:
    return GET_DEX(ch);
  }
}

/* The chance in a hundred that ch does something with a skill: how well it was
 * practiced, plus the ability behind it, race and feats. 0 if never learned. */
int skill_chance(struct char_data *ch, int skill)
{
  int learned = IS_NPC(ch) ? 0 : GET_SKILL(ch, skill);

  if (learned <= 0)
    return 0;

  return MAX(1, learned + 5 * ability_mod(skill_ability(ch, skill)) +
             race_skill_bonus(ch, skill) + feat_skill_bonus(ch, skill));
}

/* The chance in a hundred that ch parries or evades a blow that would have
 * landed: half the skill for a parry, and a fifth of it for getting away
 * unhurt, which level improves. 0 if never learned. */
int defense_chance(struct char_data *ch, int skill)
{
  int chance = skill_chance(ch, skill);

  if (chance <= 0)
    return 0;
  if (skill == SKILL_EVADE)
    return MIN(EVADE_MAX, chance / 5 + MIN(GET_LEVEL(ch), LVL_IMMORT - 1) / 4);

  return MIN(PARRY_MAX, chance / 2);
}

/* Attacks of opportunity ch may make in a round. */
int attacks_of_opportunity(struct char_data *ch)
{
  return has_feat(ch, FEAT_COMBAT_REFLEXES) ? MAX(1, 1 + ability_mod(GET_DEX(ch))) : 1;
}

/* The feat that lets ch do something to a spell, or to a power. */
int meta_feat(struct char_data *ch, int meta, bool power)
{
  static const int spells[NUM_META] = { FEAT_NONE, FEAT_EXTEND_SPELL, FEAT_EMPOWER_SPELL,
      FEAT_MAXIMIZE_SPELL, FEAT_QUICKEN_SPELL, FEAT_NONE };
  static const int powers[NUM_META] = { FEAT_NONE, FEAT_EXTEND_POWER, FEAT_EMPOWER_POWER,
      FEAT_MAXIMIZE_POWER, FEAT_QUICKEN_POWER, FEAT_TWIN_POWER };

  if (meta <= META_NONE || meta >= NUM_META)
    return FEAT_NONE;

  return power ? powers[meta] : spells[meta];
}

/* Roll for a spell or a power, as its metamagic would have it. */
int meta_apply_dice(int meta, int num, int size, int bonus)
{
  int total = (meta == META_MAXIMIZE) ? num * size : dice(num, size);

  total += bonus;

  return (meta == META_EMPOWER) ? total * 3 / 2 : total;
}

/* Use up ch's psionic focus, if they have it and are keeping it for this. */
bool spend_focus(struct char_data *ch, int use)
{
  if (IS_NPC(ch) || !PSI_FOCUS(ch) || GET_FOCUS_USE(ch) != use)
    return FALSE;

  PSI_FOCUS(ch) = FALSE;
  return TRUE;
}

/**
 * @file test_newclasses.c
 * Unit tests for the monk, paladin, ranger and warlock: the rules in
 * src/classfeat.c and src/warlock.c, and their parts of src/d20.c and
 * src/feats.c.
 */

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "spells.h"
#include "d20.h"
#include "feats.h"
#include "race.h"
#include "classfeat.h"
#include "warlock.h"

extern FILE *logfile;

static struct char_data ch, foe;
static struct player_special_data player;
static struct obj_data sword, dagger, mail;
static struct affected_type spent;
static char why[256];

static void set_abilities(int score)
{
  int i;

  for (i = 0; i < NUM_ABILITIES; i++)
    *ability_score(&ch.real_abils, i) = score;
  ch.aff_abils = ch.real_abils;
}

static void become(int chclass, int level)
{
  GET_CLASS(&ch) = chclass;
  GET_LEVEL(&ch) = level;
}

static void name_foe(const char *names)
{
  static char keep[128];

  strlcpy(keep, names, sizeof(keep));
  foe.player.name = keep;
}

void setUp(void)
{
  logfile = stderr;
  memset(&ch, 0, sizeof(ch));
  memset(&foe, 0, sizeof(foe));
  memset(&player, 0, sizeof(player));
  memset(&sword, 0, sizeof(sword));
  memset(&dagger, 0, sizeof(dagger));
  memset(&mail, 0, sizeof(mail));
  memset(&spent, 0, sizeof(spent));
  ch.player_specials = &player;
  GET_SIZE(&ch) = GET_SIZE(&foe) = SIZE_MEDIUM;
  GET_POS(&foe) = POS_FIGHTING;
  SET_BIT_AR(MOB_FLAGS(&foe), MOB_ISNPC);
  GET_LEVEL(&foe) = 1;
  set_abilities(10);
  GET_RACE(&ch) = RACE_DWARF;

  GET_OBJ_TYPE(&sword) = GET_OBJ_TYPE(&dagger) = ITEM_WEAPON;
  GET_OBJ_WEIGHT(&sword) = 8;
  GET_OBJ_WEIGHT(&dagger) = 1;
  GET_OBJ_TYPE(&mail) = ITEM_ARMOR;
  GET_OBJ_VAL(&mail, 0) = 5;
}

void tearDown(void) { logfile = NULL; }

/* ----- the class tables ----- */

static void test_base_numbers(void)
{
  TEST_ASSERT_EQUAL_INT(20, base_attack_bonus(CLASS_PALADIN, 50));
  TEST_ASSERT_EQUAL_INT(20, base_attack_bonus(CLASS_RANGER, 50));
  TEST_ASSERT_EQUAL_INT(20, base_attack_bonus(CLASS_MONK, 50));
  TEST_ASSERT_EQUAL_INT(15, base_attack_bonus(CLASS_WARLOCK, 50));

  TEST_ASSERT_EQUAL_INT(10, hit_die(CLASS_PALADIN));
  TEST_ASSERT_EQUAL_INT(10, hit_die(CLASS_RANGER));
  TEST_ASSERT_EQUAL_INT(8, hit_die(CLASS_MONK));
  TEST_ASSERT_EQUAL_INT(8, hit_die(CLASS_PSION));
  TEST_ASSERT_EQUAL_INT(8, hit_die(CLASS_WARLOCK));

  TEST_ASSERT_EQUAL_INT(12, base_save_bonus(CLASS_MONK, SAVE_REF, 50));
  TEST_ASSERT_EQUAL_INT(12, base_save_bonus(CLASS_MONK, SAVE_WILL, 50));
  TEST_ASSERT_EQUAL_INT(12, base_save_bonus(CLASS_RANGER, SAVE_REF, 50));
  TEST_ASSERT_EQUAL_INT(6, base_save_bonus(CLASS_RANGER, SAVE_WILL, 50));
  TEST_ASSERT_EQUAL_INT(6, base_save_bonus(CLASS_PALADIN, SAVE_REF, 50));
  TEST_ASSERT_EQUAL_INT(12, base_save_bonus(CLASS_WARLOCK, SAVE_WILL, 50));
  TEST_ASSERT_EQUAL_INT(6, base_save_bonus(CLASS_WARLOCK, SAVE_FORT, 50));
}

static void test_half_casters_start_late_and_cast_at_half_level(void)
{
  become(CLASS_CLERIC, 7);
  TEST_ASSERT_EQUAL_INT(7, caster_level(&ch));
  become(CLASS_PALADIN, 9);
  TEST_ASSERT_EQUAL_INT(0, caster_level(&ch));
  become(CLASS_PALADIN, 10);
  TEST_ASSERT_EQUAL_INT(5, caster_level(&ch));
  become(CLASS_RANGER, 50);
  TEST_ASSERT_EQUAL_INT(25, caster_level(&ch));
  become(CLASS_WARLOCK, 50);
  TEST_ASSERT_EQUAL_INT(0, caster_level(&ch));
}

/* ----- the monk ----- */

static void test_monk_fists_grow(void)
{
  int num, sides;

  become(CLASS_MONK, 1);
  unarmed_dice(&ch, &num, &sides);
  TEST_ASSERT_EQUAL_INT(106, num * 100 + sides);
  become(CLASS_MONK, 30);
  unarmed_dice(&ch, &num, &sides);
  TEST_ASSERT_EQUAL_INT(206, num * 100 + sides);
  become(CLASS_MONK, 50);
  unarmed_dice(&ch, &num, &sides);
  TEST_ASSERT_EQUAL_INT(210, num * 100 + sides);
  GET_SIZE(&ch) = SIZE_SMALL;
  unarmed_dice(&ch, &num, &sides);
  TEST_ASSERT_EQUAL_INT(208, num * 100 + sides);
  become(CLASS_WARRIOR, 50);
  unarmed_dice(&ch, &num, &sides);
  TEST_ASSERT_EQUAL_INT(103, num * 100 + sides);
}

static void test_flurry_needs_bare_hands_and_no_armor(void)
{
  struct round_attack attacks[MAX_ROUND_ATTACKS];

  become(CLASS_MONK, 1);
  TEST_ASSERT_EQUAL_INT(2, round_attacks(&ch, attacks));
  TEST_ASSERT_EQUAL_INT(2, attacks[0].penalty);
  TEST_ASSERT_EQUAL_INT(2, attacks[1].penalty);

  become(CLASS_MONK, 50);
  TEST_ASSERT_EQUAL_INT(5, round_attacks(&ch, attacks));
  TEST_ASSERT_EQUAL_INT(0, attacks[2].penalty);
  TEST_ASSERT_EQUAL_INT(10, attacks[4].penalty);

  GET_EQ(&ch, WEAR_BODY) = &mail;
  TEST_ASSERT_EQUAL_INT(3, round_attacks(&ch, attacks));
  GET_OBJ_VAL(&mail, 0) = 1;
  TEST_ASSERT_EQUAL_INT(5, round_attacks(&ch, attacks));
  GET_EQ(&ch, WEAR_WIELD) = &dagger;
  TEST_ASSERT_EQUAL_INT(3, round_attacks(&ch, attacks));
}

static void test_monk_wisdom_adds_to_every_armor_class(void)
{
  become(CLASS_MONK, 1);
  ch.aff_abils.wis = 16;
  TEST_ASSERT_EQUAL_INT(13, armor_class(&ch, AC_NORMAL));
  TEST_ASSERT_EQUAL_INT(13, armor_class(&ch, AC_TOUCH));
  TEST_ASSERT_EQUAL_INT(13, armor_class(&ch, AC_FLAT_FOOTED));
  become(CLASS_MONK, 50);
  TEST_ASSERT_EQUAL_INT(23, armor_class(&ch, AC_NORMAL));
  GET_EQ(&ch, WEAR_SHIELD) = &mail;
  TEST_ASSERT_EQUAL_INT(15, armor_class(&ch, AC_NORMAL));
}

static void test_monk_is_given_feats_others_choose(void)
{
  become(CLASS_MONK, 4);
  TEST_ASSERT_TRUE(has_feat(&ch, FEAT_IMPROVED_UNARMED));
  TEST_ASSERT_FALSE(has_feat(&ch, FEAT_EVASION));
  become(CLASS_MONK, 23);
  TEST_ASSERT_TRUE(has_feat(&ch, FEAT_EVASION));
  TEST_ASSERT_TRUE(has_feat(&ch, FEAT_IMPROVED_EVASION));
  TEST_ASSERT_TRUE(has_feat(&ch, FEAT_IMPROVED_TRIP));
  /* They cost none of the monk's own choices, and cannot be chosen again. */
  TEST_ASSERT_EQUAL_INT(0, feats_chosen(&ch));
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_IMPROVED_UNARMED, why, sizeof(why)));
  become(CLASS_WARRIOR, 23);
  TEST_ASSERT_FALSE(has_feat(&ch, FEAT_IMPROVED_EVASION));
}

static void test_still_mind_and_perfect_self(void)
{
  become(CLASS_MONK, 50);
  TEST_ASSERT_EQUAL_INT(2, save_bonus_vs(&ch, SAVE_WILL, SPELL_CHARM) -
      save_bonus_vs(&ch, SAVE_WILL, 0) - race_save_bonus(&ch, SAVE_WILL, SPELL_CHARM));
  TEST_ASSERT_EQUAL_INT(10, damage_reduction(&ch));
  become(CLASS_MONK, 49);
  TEST_ASSERT_EQUAL_INT(0, damage_reduction(&ch));
}

/* ----- the paladin ----- */

static void test_divine_grace_needs_a_good_paladin(void)
{
  int before;

  become(CLASS_PALADIN, 4);
  ch.aff_abils.cha = 16;
  GET_ALIGNMENT(&ch) = 500;
  before = save_bonus(&ch, SAVE_REF);
  become(CLASS_PALADIN, 5);
  TEST_ASSERT_EQUAL_INT(before + 3, save_bonus(&ch, SAVE_REF));
  TEST_ASSERT_FALSE(paladin_fallen(&ch));
  GET_ALIGNMENT(&ch) = 0;
  TEST_ASSERT_TRUE(paladin_fallen(&ch));
  TEST_ASSERT_EQUAL_INT(before, save_bonus(&ch, SAVE_REF));
  become(CLASS_CLERIC, 5);
  TEST_ASSERT_FALSE(paladin_fallen(&ch));
}

static void test_uses_come_back_one_at_a_time(void)
{
  become(CLASS_WARRIOR, 50);
  TEST_ASSERT_EQUAL_INT(0, ability_uses(&ch, SKILL_SMITE_EVIL));
  become(CLASS_PALADIN, 1);
  TEST_ASSERT_EQUAL_INT(1, ability_uses_left(&ch, SKILL_SMITE_EVIL));

  /* Four a day, so each takes two hours to come back. */
  become(CLASS_PALADIN, 38);
  TEST_ASSERT_EQUAL_INT(4, ability_uses_left(&ch, SKILL_SMITE_EVIL));
  spent.spell = SKILL_SMITE_EVIL;
  ch.affected = &spent;
  spent.duration = 2;
  TEST_ASSERT_EQUAL_INT(3, ability_uses_left(&ch, SKILL_SMITE_EVIL));
  spent.duration = 8;
  TEST_ASSERT_EQUAL_INT(0, ability_uses_left(&ch, SKILL_SMITE_EVIL));
  spent.duration = 7;
  TEST_ASSERT_EQUAL_INT(0, ability_uses_left(&ch, SKILL_SMITE_EVIL));
  spent.duration = 6;
  TEST_ASSERT_EQUAL_INT(1, ability_uses_left(&ch, SKILL_SMITE_EVIL));
  spent.duration = 0;
  TEST_ASSERT_EQUAL_INT(4, ability_uses_left(&ch, SKILL_SMITE_EVIL));
  TEST_ASSERT_EQUAL_INT(3, ability_uses_left(&ch, SKILL_TURN_UNDEAD));
}

static void test_a_smite_waits_for_someone_evil(void)
{
  become(CLASS_PALADIN, 1);
  GET_ALIGNMENT(&ch) = 500;
  spent.spell = SKILL_SMITE_EVIL;
  ch.affected = &spent;
  ch.char_specials.strike = STRIKE_SMITE;

  TEST_ASSERT_EQUAL_INT(STRIKE_NONE, take_strike(&ch, &foe, FALSE));
  TEST_ASSERT_EQUAL_INT(STRIKE_SMITE, ch.char_specials.strike);
  GET_ALIGNMENT(&foe) = -500;
  TEST_ASSERT_EQUAL_INT(STRIKE_NONE, take_strike(&ch, &foe, TRUE));
  TEST_ASSERT_EQUAL_INT(STRIKE_SMITE, take_strike(&ch, &foe, FALSE));
  TEST_ASSERT_EQUAL_INT(STRIKE_NONE, ch.char_specials.strike);
  TEST_ASSERT_EQUAL_INT(0, ability_uses_left(&ch, SKILL_SMITE_EVIL));
}

/* ----- the ranger ----- */

static void test_kinds_come_from_names(void)
{
  TEST_ASSERT_EQUAL_INT(KIND_HUMANOID, name_kind("cityguard guard"));
  TEST_ASSERT_EQUAL_INT(KIND_HUMANOID, name_kind(""));
  TEST_ASSERT_EQUAL_INT(KIND_HUMANOID, name_kind(NULL));
  TEST_ASSERT_EQUAL_INT(KIND_DRAGON, name_kind("Red Dragon"));
  TEST_ASSERT_EQUAL_INT(KIND_UNDEAD, name_kind("dragon zombie"));
  TEST_ASSERT_EQUAL_INT(KIND_VERMIN, name_kind("giant spider"));
  TEST_ASSERT_EQUAL_INT(KIND_GIANT, name_kind("hill giant"));
  TEST_ASSERT_EQUAL_INT(KIND_GOBLINOID, name_kind("orc shaman"));
  /* Whole words only. */
  TEST_ASSERT_EQUAL_INT(KIND_HUMANOID, name_kind("cathy battle torch"));
}

/* A builder can name any kind outright, and the feats are in the same order. */
static void test_every_kind_can_be_named_and_has_a_feat(void)
{
  int i;

  TEST_ASSERT_EQUAL_INT(NUM_KINDS, LAST_FAVORED_ENEMY - FEAT_FAVORED_ENEMY + 1);
  for (i = 0; i < NUM_KINDS; i++) {
    TEST_ASSERT_EQUAL_INT(i, name_kind(creature_kind_names[i]));
    TEST_ASSERT_EQUAL_INT(FEAT_TYPE_RANGER, feat_table[FEAT_FAVORED_ENEMY + i].type);
    TEST_ASSERT_EQUAL_INT(0, strn_cmp(feat_table[FEAT_FAVORED_ENEMY + i].name + strlen("favored "),
        creature_kind_names[i], strlen(creature_kind_names[i])));
  }
}

static void test_favored_enemies_are_the_rangers_bonus(void)
{
  int undead = FEAT_FAVORED_ENEMY + KIND_UNDEAD;

  become(CLASS_WARRIOR, 50);
  TEST_ASSERT_FALSE(can_choose_feat(&ch, undead, why, sizeof(why)));

  become(CLASS_RANGER, 1);
  TEST_ASSERT_EQUAL_INT(1, bonus_feats_earned(&ch));
  TEST_ASSERT_TRUE(can_choose_feat(&ch, undead, why, sizeof(why)));
  learn_feat(&ch, undead);
  TEST_ASSERT_FALSE(can_choose_feat(&ch, undead, why, sizeof(why)));
  /* The feat everyone gets cannot go on a second one. */
  TEST_ASSERT_EQUAL_INT(1, feats_unspent(&ch));
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_FAVORED_ENEMY, why, sizeof(why)));
  TEST_ASSERT_TRUE(can_choose_feat(&ch, FEAT_TOUGHNESS, why, sizeof(why)));

  become(CLASS_RANGER, 13);
  TEST_ASSERT_EQUAL_INT(3, bonus_feats_earned(&ch));
  TEST_ASSERT_TRUE(can_choose_feat(&ch, undead, why, sizeof(why)));
  learn_feat(&ch, undead);
  TEST_ASSERT_FALSE(can_choose_feat(&ch, undead, why, sizeof(why)));

  name_foe("skeleton warrior");
  TEST_ASSERT_EQUAL_INT(4, favored_enemy_damage(&ch, &foe));
  name_foe("orc");
  TEST_ASSERT_EQUAL_INT(0, favored_enemy_damage(&ch, &foe));
  become(CLASS_RANGER, 50);
  TEST_ASSERT_EQUAL_INT(9, bonus_feats_earned(&ch));
}

/* What sets the remort classes above the rest. */
static void test_remort_class_gifts(void)
{
  int armed;

  become(CLASS_MONK, 1);
  ch.aff_abils.wis = 16;
  GET_EQ(&ch, WEAR_WIELD) = &sword;
  armed = damage_bonus(&ch);
  GET_EQ(&ch, WEAR_WIELD) = NULL;
  TEST_ASSERT_EQUAL_INT(armed + 3, damage_bonus(&ch));
  become(CLASS_MONK, 50);
  TEST_ASSERT_EQUAL_INT(armed + 13, damage_bonus(&ch));

  become(CLASS_PALADIN, 1);
  GET_ALIGNMENT(&ch) = 1000;
  GET_ALIGNMENT(&foe) = -1000;
  TEST_ASSERT_EQUAL_INT(1, holy_strike_dice(&ch, &foe));
  become(CLASS_PALADIN, 45);
  TEST_ASSERT_EQUAL_INT(7, holy_strike_dice(&ch, &foe));
  GET_ALIGNMENT(&foe) = 0;
  TEST_ASSERT_EQUAL_INT(7, holy_strike_dice(&ch, &foe));
  GET_ALIGNMENT(&foe) = 1000;
  TEST_ASSERT_EQUAL_INT(3, holy_strike_dice(&ch, &foe));
  GET_ALIGNMENT(&ch) = -1000;
  TEST_ASSERT_EQUAL_INT(0, holy_strike_dice(&ch, &foe));

  become(CLASS_RANGER, 1);
  TEST_ASSERT_EQUAL_INT(1, quarry_bonus(&ch));
  become(CLASS_RANGER, 50);
  TEST_ASSERT_EQUAL_INT(7, quarry_bonus(&ch));
  become(CLASS_WARRIOR, 50);
  TEST_ASSERT_EQUAL_INT(0, quarry_bonus(&ch));
}

static void test_two_weapons(void)
{
  struct round_attack attacks[MAX_ROUND_ATTACKS];

  GET_EQ(&ch, WEAR_WIELD) = &sword;
  GET_EQ(&ch, WEAR_HOLD) = &dagger;
  become(CLASS_WARRIOR, 1);
  TEST_ASSERT_EQUAL_INT(1, round_attacks(&ch, attacks));
  TEST_ASSERT_EQUAL_INT(0, attacks[0].penalty);

  become(CLASS_RANGER, 5);
  TEST_ASSERT_EQUAL_INT(2, round_attacks(&ch, attacks));
  TEST_ASSERT_EQUAL_INT(2, attacks[0].penalty);
  TEST_ASSERT_FALSE(attacks[0].off_hand);
  TEST_ASSERT_EQUAL_INT(2, attacks[1].penalty);
  TEST_ASSERT_TRUE(attacks[1].off_hand);

  GET_OBJ_WEIGHT(&dagger) = 9;
  round_attacks(&ch, attacks);
  TEST_ASSERT_EQUAL_INT(4, attacks[0].penalty);

  become(CLASS_RANGER, 50);
  TEST_ASSERT_EQUAL_INT(7, round_attacks(&ch, attacks));
  TEST_ASSERT_TRUE(attacks[6].off_hand);

  /* The ranger's own training is no use in heavy armor. A feat is. */
  GET_EQ(&ch, WEAR_BODY) = &mail;
  TEST_ASSERT_EQUAL_INT(4, round_attacks(&ch, attacks));
  GET_FEAT(&ch, FEAT_TWO_WEAPON) = 1;
  TEST_ASSERT_EQUAL_INT(5, round_attacks(&ch, attacks));
}

static void test_off_hand_uses_half_of_strength(void)
{
  become(CLASS_WARRIOR, 5);
  ch.aff_abils.str = 17;
  TEST_ASSERT_EQUAL_INT(3, damage_bonus(&ch));
  TEST_ASSERT_EQUAL_INT(1, off_hand_damage_bonus(&ch));
  ch.aff_abils.str = 6;
  TEST_ASSERT_EQUAL_INT(-2, off_hand_damage_bonus(&ch));
}

/* ----- the warlock ----- */

static void test_the_gift_table_is_in_order(void)
{
  int i;

  for (i = 0; i < NUM_GIFTS; i++) {
    TEST_ASSERT_EQUAL_INT(FIRST_GIFT + i, gift_table[i].num);
    /* By level too, but for the two that were added later. */
    TEST_ASSERT_TRUE(!i || gift_table[i].num >= GIFT_FIRST_FLAME ||
        gift_table[i].level >= gift_table[i - 1].level);
  }
  TEST_ASSERT_TRUE(LAST_GIFT <= MAX_SPELLS);
}

static void test_gifts_earned_and_learned(void)
{
  become(CLASS_CLERIC, 50);
  TEST_ASSERT_EQUAL_INT(0, gifts_earned(&ch));
  become(CLASS_WARLOCK, 1);
  TEST_ASSERT_EQUAL_INT(1, gifts_unspent(&ch));
  TEST_ASSERT_TRUE(can_learn_gift(&ch, GIFT_DUSK_CLOAK));
  TEST_ASSERT_FALSE(can_learn_gift(&ch, GIFT_BEGUILE));
  SET_SKILL(&ch, GIFT_DUSK_CLOAK, 100);
  TEST_ASSERT_FALSE(can_learn_gift(&ch, GIFT_DUSK_CLOAK));
  TEST_ASSERT_EQUAL_INT(0, gifts_unspent(&ch));
  become(CLASS_WARLOCK, 50);
  TEST_ASSERT_EQUAL_INT(13, gifts_earned(&ch));
  TEST_ASSERT_TRUE(can_learn_gift(&ch, GIFT_HUNGRY_FLAME));
  TEST_ASSERT_TRUE(can_learn_gift(&ch, GIFT_WORD_OF_DREAD));
}

static void test_warlock_numbers(void)
{
  static const int dice[] = { 1, 3, 5, 9, 13, 17 };
  int i;

  for (i = 0; i < 6; i++)
    TEST_ASSERT_EQUAL_INT(dice[i], witchfire_dice(MAX(1, 10 * i)));

  become(CLASS_WARLOCK, 50);
  TEST_ASSERT_EQUAL_INT(8, damage_reduction(&ch));
  ch.aff_abils.cha = 20;
  TEST_ASSERT_EQUAL_INT(25, spell_save_dc(&ch, 50));
  /* Feats that help with witchfire, but not those that change spells. */
  TEST_ASSERT_TRUE(can_choose_feat(&ch, FEAT_COMBAT_CASTING, why, sizeof(why)));
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_EXTEND_SPELL, why, sizeof(why)));
}

/* ----- the fighter's gear and the finessed blade ----- */

static void test_fighters_master_weapons(void)
{
  int bare;

  become(CLASS_WARRIOR, 1);
  bare = damage_bonus(&ch);
  GET_EQ(&ch, WEAR_WIELD) = &sword;
  TEST_ASSERT_EQUAL_INT(bare + 1, damage_bonus(&ch));
  become(CLASS_WARRIOR, 20);
  TEST_ASSERT_EQUAL_INT(bare + 3, damage_bonus(&ch));
  become(CLASS_WARRIOR, 50);
  TEST_ASSERT_EQUAL_INT(bare + 6, damage_bonus(&ch));
  become(CLASS_WARRIOR, LVL_IMPL);
  TEST_ASSERT_EQUAL_INT(bare + 6, damage_bonus(&ch));
  become(CLASS_THIEF, 50);
  TEST_ASSERT_EQUAL_INT(bare, damage_bonus(&ch));
}

/* Only what is worn counts half again, not what a spell gives. */
static void test_fighters_master_gear(void)
{
  int attack, damage;

  become(CLASS_WARRIOR, 10);
  attack = attack_bonus(&ch);
  damage = damage_bonus(&ch);
  GET_HITROLL(&ch) = GET_DAMROLL(&ch) = 4;
  TEST_ASSERT_EQUAL_INT(attack + 4, attack_bonus(&ch));

  mail.affected[0].location = APPLY_HITROLL;
  mail.affected[0].modifier = 4;
  mail.affected[1].location = APPLY_DAMROLL;
  mail.affected[1].modifier = 4;
  GET_EQ(&ch, WEAR_BODY) = &mail;
  TEST_ASSERT_EQUAL_INT(attack + 6, attack_bonus(&ch));
  TEST_ASSERT_EQUAL_INT(damage + 6, damage_bonus(&ch));

  /* A curse is no worse for a fighter than for anyone. */
  mail.affected[0].modifier = -4;
  GET_HITROLL(&ch) = -4;
  TEST_ASSERT_EQUAL_INT(attack - 4, attack_bonus(&ch));
}

static void test_fighters_master_armor(void)
{
  become(CLASS_WARRIOR, 50);
  TEST_ASSERT_EQUAL_INT(0, damage_reduction(&ch));
  GET_EQ(&ch, WEAR_BODY) = &mail;
  TEST_ASSERT_EQUAL_INT(6, damage_reduction(&ch));
  become(CLASS_WARRIOR, 9);
  TEST_ASSERT_EQUAL_INT(1, damage_reduction(&ch));
  become(CLASS_PALADIN, 50);
  TEST_ASSERT_EQUAL_INT(0, damage_reduction(&ch));
}

static void test_finesse_puts_dexterity_behind_light_blows(void)
{
  become(CLASS_THIEF, 10);
  ch.aff_abils.str = 12;
  ch.aff_abils.dex = 18;
  GET_EQ(&ch, WEAR_WIELD) = &dagger;
  TEST_ASSERT_EQUAL_INT(1, damage_bonus(&ch));
  TEST_ASSERT_FALSE(fights_with_dexterity(&ch));

  GET_FEAT(&ch, FEAT_WEAPON_FINESSE) = 1;
  TEST_ASSERT_EQUAL_INT(4, damage_bonus(&ch));
  TEST_ASSERT_TRUE(fights_with_dexterity(&ch));
  /* Half of it for the other hand, if that holds something light too. */
  GET_EQ(&ch, WEAR_HOLD) = &dagger;
  TEST_ASSERT_EQUAL_INT(2, off_hand_damage_bonus(&ch));
  GET_EQ(&ch, WEAR_HOLD) = &sword;
  TEST_ASSERT_EQUAL_INT(0, off_hand_damage_bonus(&ch));

  GET_EQ(&ch, WEAR_WIELD) = &sword;
  TEST_ASSERT_EQUAL_INT(1, damage_bonus(&ch));

  /* The strong lose nothing by it. */
  ch.aff_abils.str = 20;
  GET_EQ(&ch, WEAR_WIELD) = &dagger;
  TEST_ASSERT_EQUAL_INT(5, damage_bonus(&ch));
}

static void test_ki_strike_grows_by_ten(void)
{
  int first;

  become(CLASS_MONK, 1);
  first = damage_bonus(&ch);
  become(CLASS_MONK, 20);
  TEST_ASSERT_EQUAL_INT(first + 4, damage_bonus(&ch));
  become(CLASS_MONK, 50);
  TEST_ASSERT_EQUAL_INT(first + 10, damage_bonus(&ch));
}

static void test_monks_fight_bare_handed_with_dexterity(void)
{
  int slow, hits;

  become(CLASS_MONK, 1);
  slow = damage_bonus(&ch);
  hits = attack_bonus(&ch);
  ch.aff_abils.dex = 18;
  TEST_ASSERT_EQUAL_INT(slow + 4, damage_bonus(&ch));
  TEST_ASSERT_EQUAL_INT(hits + 4, attack_bonus(&ch));
  TEST_ASSERT_TRUE(fights_with_dexterity(&ch));

  /* A strong monk still can use that, and a weapon needs strength. */
  ch.aff_abils.str = 20;
  TEST_ASSERT_EQUAL_INT(slow + 5, damage_bonus(&ch));
  ch.aff_abils.str = 10;
  GET_EQ(&ch, WEAR_WIELD) = &dagger;
  TEST_ASSERT_FALSE(fights_with_dexterity(&ch));

  GET_EQ(&ch, WEAR_WIELD) = NULL;
  become(CLASS_CLERIC, 1);
  TEST_ASSERT_FALSE(fights_with_dexterity(&ch));
}

static void test_monks_meditate_from_level_eight(void)
{
  become(CLASS_MONK, 7);
  GET_POS(&ch) = POS_STANDING;
  do_meditate(&ch, "", 0, 0);
  TEST_ASSERT_FALSE(IS_MEDITATING(&ch));

  become(CLASS_MONK, 8);
  FIGHTING(&ch) = &foe;
  do_meditate(&ch, "", 0, 0);
  TEST_ASSERT_FALSE(IS_MEDITATING(&ch));

  FIGHTING(&ch) = NULL;
  do_meditate(&ch, "", 0, 0);
  TEST_ASSERT_TRUE(IS_MEDITATING(&ch));

  become(CLASS_RANGER, 50);
  GET_POS(&ch) = POS_STANDING;
  do_meditate(&ch, "", 0, 0);
  TEST_ASSERT_FALSE(IS_MEDITATING(&ch));
}

int main(void)
{
  UNITY_BEGIN();
  RUN_TEST(test_base_numbers);
  RUN_TEST(test_half_casters_start_late_and_cast_at_half_level);
  RUN_TEST(test_monk_fists_grow);
  RUN_TEST(test_ki_strike_grows_by_ten);
  RUN_TEST(test_monks_fight_bare_handed_with_dexterity);
  RUN_TEST(test_flurry_needs_bare_hands_and_no_armor);
  RUN_TEST(test_monk_wisdom_adds_to_every_armor_class);
  RUN_TEST(test_monk_is_given_feats_others_choose);
  RUN_TEST(test_monks_meditate_from_level_eight);
  RUN_TEST(test_fighters_master_weapons);
  RUN_TEST(test_fighters_master_gear);
  RUN_TEST(test_fighters_master_armor);
  RUN_TEST(test_finesse_puts_dexterity_behind_light_blows);
  RUN_TEST(test_still_mind_and_perfect_self);
  RUN_TEST(test_divine_grace_needs_a_good_paladin);
  RUN_TEST(test_uses_come_back_one_at_a_time);
  RUN_TEST(test_a_smite_waits_for_someone_evil);
  RUN_TEST(test_kinds_come_from_names);
  RUN_TEST(test_every_kind_can_be_named_and_has_a_feat);
  RUN_TEST(test_favored_enemies_are_the_rangers_bonus);
  RUN_TEST(test_remort_class_gifts);
  RUN_TEST(test_two_weapons);
  RUN_TEST(test_off_hand_uses_half_of_strength);
  RUN_TEST(test_the_gift_table_is_in_order);
  RUN_TEST(test_gifts_earned_and_learned);
  RUN_TEST(test_warlock_numbers);
  return UNITY_END();
}

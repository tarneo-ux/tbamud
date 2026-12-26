/**
 * @file test_d20.c
 * Unit tests for the 3.5 SRD arithmetic in src/d20.c.
 */

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "spells.h"
#include "d20.h"
#include "moblevel.h"

extern FILE *logfile;

static struct char_data ch;
static struct player_special_data player;
static struct obj_data body, shield, helm, ring, cloak;

static void wear(struct obj_data *obj, int pos, int type, int value)
{
  GET_OBJ_TYPE(obj) = type;
  GET_OBJ_VAL(obj, 0) = value;
  GET_EQ(&ch, pos) = obj;
}

static void apply(struct obj_data *obj, int location, int modifier)
{
  obj->affected[0].location = location;
  obj->affected[0].modifier = modifier;
}

void setUp(void)
{
  logfile = stderr;
  memset(&ch, 0, sizeof(ch));
  memset(&player, 0, sizeof(player));
  ch.player_specials = &player;
  memset(&body, 0, sizeof(body));
  memset(&shield, 0, sizeof(shield));
  memset(&helm, 0, sizeof(helm));
  memset(&ring, 0, sizeof(ring));
  memset(&cloak, 0, sizeof(cloak));
  GET_CLASS(&ch) = CLASS_WARRIOR;
  GET_LEVEL(&ch) = 1;
  default_abilities(CLASS_WARRIOR, &ch.real_abils);
  ch.aff_abils = ch.real_abils;
}

void tearDown(void) { logfile = NULL; }

static void test_ability_modifiers_round_down(void)
{
  TEST_ASSERT_EQUAL_INT(-5, ability_mod(1));
  TEST_ASSERT_EQUAL_INT(-4, ability_mod(3));
  TEST_ASSERT_EQUAL_INT(-2, ability_mod(7));
  TEST_ASSERT_EQUAL_INT(-1, ability_mod(8));
  TEST_ASSERT_EQUAL_INT(-1, ability_mod(9));
  TEST_ASSERT_EQUAL_INT(0, ability_mod(10));
  TEST_ASSERT_EQUAL_INT(0, ability_mod(11));
  TEST_ASSERT_EQUAL_INT(4, ability_mod(18));
  TEST_ASSERT_EQUAL_INT(10, ability_mod(30));
}

static void test_fifty_levels_cover_the_srd_twenty(void)
{
  TEST_ASSERT_EQUAL_INT(1, effective_level(0));
  TEST_ASSERT_EQUAL_INT(1, effective_level(1));
  TEST_ASSERT_EQUAL_INT(1, effective_level(4));
  TEST_ASSERT_EQUAL_INT(2, effective_level(5));
  TEST_ASSERT_EQUAL_INT(10, effective_level(25));
  TEST_ASSERT_EQUAL_INT(20, effective_level(50));
}

static void test_base_attack_progressions(void)
{
  TEST_ASSERT_EQUAL_INT(1, base_attack_bonus(CLASS_WARRIOR, 1));
  TEST_ASSERT_EQUAL_INT(0, base_attack_bonus(CLASS_CLERIC, 1));
  TEST_ASSERT_EQUAL_INT(0, base_attack_bonus(CLASS_THIEF, 1));
  TEST_ASSERT_EQUAL_INT(0, base_attack_bonus(CLASS_MAGIC_USER, 1));
  TEST_ASSERT_EQUAL_INT(20, base_attack_bonus(CLASS_WARRIOR, 50));
  TEST_ASSERT_EQUAL_INT(15, base_attack_bonus(CLASS_CLERIC, 50));
  TEST_ASSERT_EQUAL_INT(15, base_attack_bonus(CLASS_THIEF, 50));
  TEST_ASSERT_EQUAL_INT(10, base_attack_bonus(CLASS_MAGIC_USER, 50));
}

static void test_base_save_progressions(void)
{
  TEST_ASSERT_EQUAL_INT(2, base_save_bonus(CLASS_WARRIOR, SAVE_FORT, 1));
  TEST_ASSERT_EQUAL_INT(0, base_save_bonus(CLASS_WARRIOR, SAVE_REF, 1));
  TEST_ASSERT_EQUAL_INT(0, base_save_bonus(CLASS_WARRIOR, SAVE_WILL, 1));
  TEST_ASSERT_EQUAL_INT(2, base_save_bonus(CLASS_THIEF, SAVE_REF, 1));
  TEST_ASSERT_EQUAL_INT(2, base_save_bonus(CLASS_CLERIC, SAVE_FORT, 1));
  TEST_ASSERT_EQUAL_INT(2, base_save_bonus(CLASS_CLERIC, SAVE_WILL, 1));
  TEST_ASSERT_EQUAL_INT(2, base_save_bonus(CLASS_MAGIC_USER, SAVE_WILL, 1));
  TEST_ASSERT_EQUAL_INT(12, base_save_bonus(CLASS_WARRIOR, SAVE_FORT, 50));
  TEST_ASSERT_EQUAL_INT(6, base_save_bonus(CLASS_WARRIOR, SAVE_WILL, 50));
}

static void test_point_buy_costs(void)
{
  static const int cost[] = { 0, 1, 2, 3, 4, 5, 6, 8, 10, 13, 16 };
  int score;

  for (score = 8; score <= 18; score++)
    TEST_ASSERT_EQUAL_INT(cost[score - 8], point_buy_cost(score));
  TEST_ASSERT_EQUAL_INT(-1, point_buy_cost(7));
  TEST_ASSERT_EQUAL_INT(-1, point_buy_cost(19));
}

static void test_suggested_spreads_cost_exactly_the_budget(void)
{
  struct char_ability_data abils;
  int chclass;

  for (chclass = 0; chclass < NUM_CLASSES; chclass++) {
    default_abilities(chclass, &abils);
    TEST_ASSERT_EQUAL_INT(POINT_BUY_TOTAL, point_buy_spent(&abils));
  }
}

static void test_carrying_capacity(void)
{
  TEST_ASSERT_EQUAL_INT(100, max_load(10));
  TEST_ASSERT_EQUAL_INT(300, max_load(18));
  TEST_ASSERT_EQUAL_INT(1400, max_load(29));
  TEST_ASSERT_EQUAL_INT(1600, max_load(30));
}

/* The milestone's check, worked by hand from the SRD: a level 1 fighter with
 * Str 16, Dex 13, Con 14, Int 10, Wis 10, Cha 8 in scale mail (+4) with a
 * heavy wooden shield (+2).
 *   AC     10 + 4 armor + 2 shield + 1 Dex = 17, touch 11, flat-footed 16
 *   Attack +1 base + 3 Str = +4
 *   Saves  Fort 2 + 2 Con = +4, Ref 0 + 1 Dex = +1, Will 0 + 0 Wis = +0 */
static void test_level_1_fighter_matches_the_srd(void)
{
  wear(&body, WEAR_BODY, ITEM_ARMOR, 4);
  wear(&shield, WEAR_SHIELD, ITEM_ARMOR, 2);

  TEST_ASSERT_EQUAL_INT(17, armor_class(&ch, AC_NORMAL));
  TEST_ASSERT_EQUAL_INT(11, armor_class(&ch, AC_TOUCH));
  TEST_ASSERT_EQUAL_INT(16, armor_class(&ch, AC_FLAT_FOOTED));
  TEST_ASSERT_EQUAL_INT(4, attack_bonus(&ch));
  TEST_ASSERT_EQUAL_INT(4, save_bonus(&ch, SAVE_FORT));
  TEST_ASSERT_EQUAL_INT(1, save_bonus(&ch, SAVE_REF));
  TEST_ASSERT_EQUAL_INT(0, save_bonus(&ch, SAVE_WILL));
  TEST_ASSERT_EQUAL_INT(10, hit_die(CLASS_WARRIOR));
}

static void test_flat_footed_keeps_a_dexterity_penalty(void)
{
  GET_DEX(&ch) = 6;
  TEST_ASSERT_EQUAL_INT(8, armor_class(&ch, AC_NORMAL));
  TEST_ASSERT_EQUAL_INT(8, armor_class(&ch, AC_FLAT_FOOTED));
}

static void test_size_counts_for_attack_and_armor_class(void)
{
  GET_SIZE(&ch) = SIZE_SMALL;
  TEST_ASSERT_EQUAL_INT(12, armor_class(&ch, AC_NORMAL));
  TEST_ASSERT_EQUAL_INT(5, attack_bonus(&ch));
  GET_SIZE(&ch) = SIZE_HUGE;
  TEST_ASSERT_EQUAL_INT(9, armor_class(&ch, AC_NORMAL));
  TEST_ASSERT_EQUAL_INT(2, attack_bonus(&ch));
}

static void test_same_type_takes_the_best_bonus_and_every_penalty(void)
{
  struct affected_type spell;

  memset(&spell, 0, sizeof(spell));
  spell.location = APPLY_AC;
  spell.modifier = 2;
  ch.affected = &spell;
  wear(&ring, WEAR_FINGER_R, ITEM_WORN, 0);
  apply(&ring, APPLY_AC, 1);
  TEST_ASSERT_EQUAL_INT(2, ac_part(&ch, AC_PART_DEFLECTION));

  wear(&cloak, WEAR_ABOUT, ITEM_WORN, 0);
  apply(&cloak, APPLY_AC, -1);
  TEST_ASSERT_EQUAL_INT(1, ac_part(&ch, AC_PART_DEFLECTION));
  /* Deflection helps against touch attacks. */
  TEST_ASSERT_EQUAL_INT(12, armor_class(&ch, AC_TOUCH));
}

static void test_armor_pieces_add_a_little_to_the_suit(void)
{
  wear(&body, WEAR_BODY, ITEM_ARMOR, 5);
  wear(&helm, WEAR_HEAD, ITEM_ARMOR, 5);
  TEST_ASSERT_EQUAL_INT(6, ac_part(&ch, AC_PART_ARMOR));
}

static void test_monster_total_leaves_the_rest_to_natural_armor(void)
{
  SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
  GET_AC_BASE(&ch, AC_PART_ARMOR) = 2;
  set_total_ac(&ch, 18);

  TEST_ASSERT_EQUAL_INT(18, armor_class(&ch, AC_NORMAL));
  TEST_ASSERT_EQUAL_INT(5, ac_part(&ch, AC_PART_NATURAL));

  GET_MOB_BAB(&ch) = 7;
  TEST_ASSERT_EQUAL_INT(10, attack_bonus(&ch));
}

static void test_attack_roll_naturals(void)
{
  TEST_ASSERT_TRUE(attack_hits(20, 0, 99));
  TEST_ASSERT_FALSE(attack_hits(1, 99, 10));
  TEST_ASSERT_TRUE(attack_hits(10, 4, 14));
  TEST_ASSERT_FALSE(attack_hits(9, 4, 14));
}

static void test_critical_types_match_the_srd_weapons(void)
{
  TEST_ASSERT_EQUAL_INT(20, crit_threat(CRIT_20_X2));
  TEST_ASSERT_EQUAL_INT(2, crit_multiplier(CRIT_20_X2));
  TEST_ASSERT_EQUAL_INT(19, crit_threat(CRIT_19_X2));
  TEST_ASSERT_EQUAL_INT(18, crit_threat(CRIT_18_X2));
  TEST_ASSERT_EQUAL_INT(20, crit_threat(CRIT_20_X3));
  TEST_ASSERT_EQUAL_INT(3, crit_multiplier(CRIT_20_X3));
  TEST_ASSERT_EQUAL_INT(4, crit_multiplier(CRIT_20_X4));
}

/* Files from stock tbaMUD have leftover numbers in the same place. */
static void test_unknown_critical_types_are_plain(void)
{
  TEST_ASSERT_EQUAL_INT(20, crit_threat(-10));
  TEST_ASSERT_EQUAL_INT(2, crit_multiplier(-10));
  TEST_ASSERT_EQUAL_INT(20, crit_threat(50));
  TEST_ASSERT_EQUAL_INT(2, crit_multiplier(50));
  TEST_ASSERT_EQUAL_STRING("20/x2", crit_type_name(NUM_CRIT_TYPES));
}

/* Only a hit that threatens rolls again, and only a second hit confirms. */
static void test_a_critical_needs_a_threat_and_a_confirmation(void)
{
  struct attack_roll roll;
  int i, criticals = 0, failed = 0;

  for (i = 0; i < 20000; i++) {
    roll_attack(&roll, 5, 16, CRIT_19_X2);
    TEST_ASSERT_EQUAL(attack_hits(roll.die, 5, 16), roll.hit);
    TEST_ASSERT_EQUAL(roll.die >= 19, roll.confirm > 0);
    TEST_ASSERT_EQUAL(roll.confirm > 0 && attack_hits(roll.confirm, 5, 16), roll.critical);
    criticals += roll.critical;
    failed += roll.confirm && !roll.critical;
  }
  /* A tenth of the rolls threaten, and half of those confirm. */
  TEST_ASSERT_INT_WITHIN(250, 1000, criticals);
  TEST_ASSERT_INT_WITHIN(250, 1000, failed);
}

static void test_a_threat_that_misses_is_no_critical(void)
{
  struct attack_roll roll;
  int i;

  for (i = 0; i < 2000; i++) {
    roll_attack(&roll, 0, 40, CRIT_18_X2);
    TEST_ASSERT_EQUAL(roll.die == 20, roll.hit);
    TEST_ASSERT_EQUAL(roll.die == 20, roll.confirm > 0);
  }
}

static void test_extra_attacks_come_at_their_levels(void)
{
  TEST_ASSERT_EQUAL_INT(1, class_attacks(CLASS_WARRIOR, 14));
  TEST_ASSERT_EQUAL_INT(2, class_attacks(CLASS_WARRIOR, 15));
  TEST_ASSERT_EQUAL_INT(3, class_attacks(CLASS_WARRIOR, 28));
  TEST_ASSERT_EQUAL_INT(4, class_attacks(CLASS_WARRIOR, 40));
  TEST_ASSERT_EQUAL_INT(1, class_attacks(CLASS_CLERIC, 19));
  TEST_ASSERT_EQUAL_INT(2, class_attacks(CLASS_CLERIC, 20));
  TEST_ASSERT_EQUAL_INT(3, class_attacks(CLASS_THIEF, 38));
  TEST_ASSERT_EQUAL_INT(1, class_attacks(CLASS_MAGIC_USER, 29));
  TEST_ASSERT_EQUAL_INT(2, class_attacks(CLASS_MAGIC_USER, 30));
}

static void test_monsters_attack_once(void)
{
  GET_LEVEL(&ch) = 40;
  TEST_ASSERT_EQUAL_INT(4, attacks_per_round(&ch));
  SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
  TEST_ASSERT_EQUAL_INT(1, attacks_per_round(&ch));
}

static void test_monster_table_grows_with_level(void)
{
  int level;

  for (level = 1; level <= MAX_MOB_LEVEL; level++) {
    const struct mob_level_data *row = mob_level(level), *last = mob_level(level - 1);

    TEST_ASSERT_EQUAL_INT(50 * level, row->exp);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(last->attack, row->attack);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(last->ac, row->ac);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(last->hp_dice * (last->hp_size + 1) + 2 * last->hp_add,
        row->hp_dice * (row->hp_size + 1) + 2 * row->hp_add);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(last->dam_dice * (last->dam_size + 1) + 2 * last->dam_add,
        row->dam_dice * (row->dam_size + 1) + 2 * row->dam_add);
  }
}

static void test_monster_table_covers_every_level(void)
{
  TEST_ASSERT_EQUAL_PTR(mob_level(1), mob_level(0));
  TEST_ASSERT_EQUAL_PTR(mob_level(1), mob_level(-5));
  TEST_ASSERT_EQUAL_PTR(mob_level(MAX_MOB_LEVEL), mob_level(MAX_MOB_LEVEL + 1));
}

static void test_monsters_have_half_again_the_hit_points_of_their_dice(void)
{
  TEST_ASSERT_EQUAL_INT(1, mob_hit_points(1));
  TEST_ASSERT_EQUAL_INT(150, mob_hit_points(100));
  /* More would not fit. */
  TEST_ASSERT_EQUAL_INT(32000, mob_hit_points(30000));
}

int main(void)
{
  circle_srandom(1);
  UNITY_BEGIN();
  RUN_TEST(test_ability_modifiers_round_down);
  RUN_TEST(test_fifty_levels_cover_the_srd_twenty);
  RUN_TEST(test_base_attack_progressions);
  RUN_TEST(test_base_save_progressions);
  RUN_TEST(test_point_buy_costs);
  RUN_TEST(test_suggested_spreads_cost_exactly_the_budget);
  RUN_TEST(test_carrying_capacity);
  RUN_TEST(test_level_1_fighter_matches_the_srd);
  RUN_TEST(test_flat_footed_keeps_a_dexterity_penalty);
  RUN_TEST(test_size_counts_for_attack_and_armor_class);
  RUN_TEST(test_same_type_takes_the_best_bonus_and_every_penalty);
  RUN_TEST(test_armor_pieces_add_a_little_to_the_suit);
  RUN_TEST(test_monster_total_leaves_the_rest_to_natural_armor);
  RUN_TEST(test_attack_roll_naturals);
  RUN_TEST(test_critical_types_match_the_srd_weapons);
  RUN_TEST(test_unknown_critical_types_are_plain);
  RUN_TEST(test_a_critical_needs_a_threat_and_a_confirmation);
  RUN_TEST(test_a_threat_that_misses_is_no_critical);
  RUN_TEST(test_extra_attacks_come_at_their_levels);
  RUN_TEST(test_monsters_attack_once);
  RUN_TEST(test_monster_table_grows_with_level);
  RUN_TEST(test_monster_table_covers_every_level);
  RUN_TEST(test_monsters_have_half_again_the_hit_points_of_their_dice);
  return UNITY_END();
}

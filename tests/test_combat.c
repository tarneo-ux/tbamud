/**
 * @file test_combat.c
 * Unit tests for the attack roll and damage in src/fight.c.
 */

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "class.h"
#include "fight.h"
#include "constants.h"

extern FILE *logfile;

static struct char_data ch;
static struct player_special_data specials;
static struct obj_data weapon;

void setUp(void)
{
    logfile = stderr;
    memset(&ch, 0, sizeof(ch));
    memset(&specials, 0, sizeof(specials));
    memset(&weapon, 0, sizeof(weapon));
    GET_OBJ_TYPE(&weapon) = ITEM_WEAPON;
    GET_OBJ_VAL(&weapon, 0) = CRIT_20_X3;
    GET_OBJ_VAL(&weapon, 1) = 2;
    GET_OBJ_VAL(&weapon, 2) = 6;
    ch.player_specials = &specials;
    ch.aff_abils.str = 11;
    ch.aff_abils.dex = 11;
    GET_POS(&ch) = POS_STANDING;
    GET_CLASS(&ch) = CLASS_WARRIOR;
    GET_LEVEL(&ch) = 1;
    GET_AC(&ch) = 100;
}

void tearDown(void) { logfile = NULL; }

void test_unarmored_is_ten(void)
{
    TEST_ASSERT_EQUAL_INT(10, compute_armor_class(&ch));
}

void test_ten_armor_points_are_one_armor_class(void)
{
    GET_AC(&ch) = 109;
    TEST_ASSERT_EQUAL_INT(10, compute_armor_class(&ch));
    GET_AC(&ch) = 110;
    TEST_ASSERT_EQUAL_INT(11, compute_armor_class(&ch));
}

void test_dexterity_raises_armor_class_while_awake(void)
{
    ch.aff_abils.dex = 18;
    TEST_ASSERT_EQUAL_INT(14, compute_armor_class(&ch));
    ch.aff_abils.dex = 3;
    TEST_ASSERT_EQUAL_INT(6, compute_armor_class(&ch));
    ch.aff_abils.dex = 18;
    GET_POS(&ch) = POS_SLEEPING;
    TEST_ASSERT_EQUAL_INT(10, compute_armor_class(&ch));
}

void test_player_attack_bonus(void)
{
    GET_LEVEL(&ch) = 30;
    ch.aff_abils.str = 17;
    GET_HITROLL(&ch) = 2;
    TEST_ASSERT_EQUAL_INT(21 + 1 + 2, attack_bonus(&ch));
}

/* Intelligence and Wisdom used to count. */
void test_mental_abilities_do_not_help_attacks(void)
{
    ch.aff_abils.intel = 18;
    ch.aff_abils.wis = 18;
    TEST_ASSERT_EQUAL_INT(1, attack_bonus(&ch));
}

void test_monster_attack_bonus_is_its_hitroll(void)
{
    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
    GET_LEVEL(&ch) = 30;
    GET_HITROLL(&ch) = 10;
    TEST_ASSERT_EQUAL_INT(10, attack_bonus(&ch));
}

void test_attack_hits_on_reaching_armor_class(void)
{
    TEST_ASSERT_FALSE(attack_roll_hits(9, 5, 15));
    TEST_ASSERT_TRUE(attack_roll_hits(10, 5, 15));
    TEST_ASSERT_TRUE(attack_roll_hits(11, 5, 15));
}

void test_natural_one_misses_and_twenty_hits(void)
{
    TEST_ASSERT_FALSE(attack_roll_hits(1, 100, 10));
    TEST_ASSERT_TRUE(attack_roll_hits(20, 0, 100));
}

/* The 3.5 modifier, with 18/xx carrying on from 18. */
void test_strength_damage(void)
{
    ch.aff_abils.str = 9;
    TEST_ASSERT_EQUAL_INT(-1, damage_bonus(&ch));
    ch.aff_abils.str = 11;
    TEST_ASSERT_EQUAL_INT(0, damage_bonus(&ch));
    ch.aff_abils.str = 14;
    TEST_ASSERT_EQUAL_INT(2, damage_bonus(&ch));
    ch.aff_abils.str = 18;
    TEST_ASSERT_EQUAL_INT(4, damage_bonus(&ch));
    ch.aff_abils.str_add = 100;
    TEST_ASSERT_EQUAL_INT(7, damage_bonus(&ch));
    ch.aff_abils.str = 25;
    TEST_ASSERT_EQUAL_INT(7, damage_bonus(&ch));
}

void test_damroll_adds_to_damage(void)
{
    ch.aff_abils.str = 16;
    GET_DAMROLL(&ch) = 2;
    TEST_ASSERT_EQUAL_INT(5, damage_bonus(&ch));
}

void test_damage_dice(void)
{
    int num, size;

    damage_dice(&ch, &num, &size);
    TEST_ASSERT_EQUAL_INT(1, num);
    TEST_ASSERT_EQUAL_INT(3, size);
    GET_EQ(&ch, WEAR_WIELD) = &weapon;
    damage_dice(&ch, &num, &size);
    TEST_ASSERT_EQUAL_INT(2, num);
    TEST_ASSERT_EQUAL_INT(6, size);
}

void test_critical_type_comes_from_the_weapon(void)
{
    TEST_ASSERT_EQUAL_STRING("20/x2", char_crit_type(&ch)->name);
    GET_EQ(&ch, WEAR_WIELD) = &weapon;
    TEST_ASSERT_EQUAL_INT(20, char_crit_type(&ch)->threat);
    TEST_ASSERT_EQUAL_INT(3, char_crit_type(&ch)->multiplier);
}

/* Objects saved by the stock game can hold anything in value 0. */
void test_unknown_critical_type_is_the_plain_one(void)
{
    GET_OBJ_VAL(&weapon, 0) = 50;
    TEST_ASSERT_EQUAL_STRING("20/x2", weapon_crit_type(&weapon)->name);
    GET_OBJ_VAL(&weapon, 0) = -3;
    TEST_ASSERT_EQUAL_STRING("20/x2", weapon_crit_type(&weapon)->name);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_unarmored_is_ten);
    RUN_TEST(test_ten_armor_points_are_one_armor_class);
    RUN_TEST(test_dexterity_raises_armor_class_while_awake);
    RUN_TEST(test_player_attack_bonus);
    RUN_TEST(test_mental_abilities_do_not_help_attacks);
    RUN_TEST(test_monster_attack_bonus_is_its_hitroll);
    RUN_TEST(test_attack_hits_on_reaching_armor_class);
    RUN_TEST(test_natural_one_misses_and_twenty_hits);
    RUN_TEST(test_strength_damage);
    RUN_TEST(test_damroll_adds_to_damage);
    RUN_TEST(test_damage_dice);
    RUN_TEST(test_critical_type_comes_from_the_weapon);
    RUN_TEST(test_unknown_critical_type_is_the_plain_one);
    return UNITY_END();
}

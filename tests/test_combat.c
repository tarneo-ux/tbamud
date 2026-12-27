/**
 * @file test_combat.c
 * Unit tests for the attack roll in src/fight.c: compute_armor_class(),
 * attack_bonus() and attack_roll_hits().
 */

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "class.h"
#include "fight.h"

extern FILE *logfile;

static struct char_data ch;
static struct player_special_data specials;

void setUp(void)
{
    logfile = stderr;
    memset(&ch, 0, sizeof(ch));
    memset(&specials, 0, sizeof(specials));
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
    return UNITY_END();
}

/**
 * @file test_combat.c
 * Unit tests for the attack roll and damage in src/fight.c and the saving
 * throws in src/magic.c.
 */

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "class.h"
#include "fight.h"
#include "constants.h"
#include "spells.h"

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

/* A monster's level brings its average hit up to 0.8 times the level, or 16. */
void test_level_damage(void)
{
    static const int expected[][2] = { { 1, 0 }, { 5, 1 }, { 10, 5 }, { 20, 13 }, { 34, 13 } };
    struct affected_type curse;
    int i;

    ch.real_abils.str = ch.aff_abils.str = 11;
    GET_LEVEL(&ch) = 20;
    TEST_ASSERT_EQUAL_INT(0, level_damage(&ch));

    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
    ch.mob_specials.damnodice = 1;
    ch.mob_specials.damsizedice = 5;
    for (i = 0; i < 5; i++) {
        GET_LEVEL(&ch) = expected[i][0];
        TEST_ASSERT_EQUAL_INT(expected[i][1], level_damage(&ch));
        TEST_ASSERT_EQUAL_INT(expected[i][1], damage_bonus(&ch));
    }

    /* What a monster has already counts, but a curse or weakness still hurts. */
    GET_DAMROLL(&ch) = 3;
    TEST_ASSERT_EQUAL_INT(10, level_damage(&ch));
    memset(&curse, 0, sizeof(curse));
    curse.location = APPLY_DAMROLL;
    curse.modifier = -1;
    ch.affected = &curse;
    GET_DAMROLL(&ch) = 2;
    ch.aff_abils.str = 9;
    TEST_ASSERT_EQUAL_INT(10, level_damage(&ch));
    TEST_ASSERT_EQUAL_INT(11, damage_bonus(&ch));
    ch.affected = NULL;

    GET_DAMROLL(&ch) = 30;
    TEST_ASSERT_EQUAL_INT(0, level_damage(&ch));

    GET_DAMROLL(&ch) = 0;
    SET_BIT_AR(AFF_FLAGS(&ch), AFF_CHARM);
    TEST_ASSERT_EQUAL_INT(0, level_damage(&ch));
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

void test_player_save_bonus(void)
{
    GET_LEVEL(&ch) = 10;
    ch.aff_abils.con = 14;
    ch.aff_abils.dex = 9;
    ch.aff_abils.wis = 11;
    GET_SAVE(&ch, SAVING_WILL) = 2;
    TEST_ASSERT_EQUAL_INT(7 + 2, save_bonus(&ch, SAVING_FORT));
    TEST_ASSERT_EQUAL_INT(4 - 1, save_bonus(&ch, SAVING_REFLEX));
    TEST_ASSERT_EQUAL_INT(4 + 2, save_bonus(&ch, SAVING_WILL));
}

void test_monster_saves_are_half_its_level(void)
{
    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
    GET_LEVEL(&ch) = 30;
    ch.aff_abils.con = ch.aff_abils.wis = 11;
    TEST_ASSERT_EQUAL_INT(15, save_bonus(&ch, SAVING_FORT));
    TEST_ASSERT_EQUAL_INT(15, save_bonus(&ch, SAVING_REFLEX));
    TEST_ASSERT_EQUAL_INT(15, save_bonus(&ch, SAVING_WILL));
}

void test_spell_difficulty_uses_the_casting_ability(void)
{
    ch.aff_abils.intel = 16;
    ch.aff_abils.wis = 12;
    GET_CLASS(&ch) = CLASS_MAGIC_USER;
    TEST_ASSERT_EQUAL_INT(10 + 5 + 3, spell_save_dc(&ch, 10));
    GET_CLASS(&ch) = CLASS_CLERIC;
    TEST_ASSERT_EQUAL_INT(10 + 5 + 1, spell_save_dc(&ch, 10));
    GET_CLASS(&ch) = CLASS_WARRIOR;
    TEST_ASSERT_EQUAL_INT(10 + 5 + 3, spell_save_dc(&ch, 10));
}

void test_save_succeeds_on_reaching_the_difficulty(void)
{
    TEST_ASSERT_FALSE(save_roll_succeeds(9, 5, 15));
    TEST_ASSERT_TRUE(save_roll_succeeds(10, 5, 15));
    TEST_ASSERT_FALSE(save_roll_succeeds(1, 100, 10));
    TEST_ASSERT_TRUE(save_roll_succeeds(20, 0, 100));
}

/* World and player files keep the five stock saves, where lower is better. */
void test_file_applies_convert_to_the_three_saves(void)
{
    int loc;

    TEST_ASSERT_EQUAL_INT(APPLY_SAVING_FORT, APPLY_FROM_FILE(20));
    TEST_ASSERT_EQUAL_INT(APPLY_SAVING_WILL, APPLY_FROM_FILE(21));
    TEST_ASSERT_EQUAL_INT(APPLY_SAVING_FORT, APPLY_FROM_FILE(22));
    TEST_ASSERT_EQUAL_INT(APPLY_SAVING_REFLEX, APPLY_FROM_FILE(23));
    TEST_ASSERT_EQUAL_INT(APPLY_SAVING_WILL, APPLY_FROM_FILE(24));
    for (loc = 0; loc < NUM_APPLIES; loc++)
        TEST_ASSERT_EQUAL_INT(loc, APPLY_FROM_FILE(APPLY_TO_FILE(loc)));
    TEST_ASSERT_EQUAL_INT(2, FILE_APPLY_MODIFIER(24, -2));
    TEST_ASSERT_EQUAL_INT(2, FILE_APPLY_MODIFIER(APPLY_DAMROLL, 2));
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
    RUN_TEST(test_level_damage);
    RUN_TEST(test_damage_dice);
    RUN_TEST(test_critical_type_comes_from_the_weapon);
    RUN_TEST(test_unknown_critical_type_is_the_plain_one);
    RUN_TEST(test_player_save_bonus);
    RUN_TEST(test_monster_saves_are_half_its_level);
    RUN_TEST(test_spell_difficulty_uses_the_casting_ability);
    RUN_TEST(test_save_succeeds_on_reaching_the_difficulty);
    RUN_TEST(test_file_applies_convert_to_the_three_saves);
    return UNITY_END();
}

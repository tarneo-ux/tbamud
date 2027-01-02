/**
 * @file test_class.c
 * Unit tests for pure functions in src/class.c:
 *   parse_class, base_save_bonus, base_attack_bonus, backstab_mult, level_exp
 */

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "class.h"
#include "spells.h"

extern FILE *logfile;

void setUp(void)    { logfile = stderr; }
void tearDown(void) { logfile = NULL; }

/* =========================================================
 * parse_class
 * ========================================================= */

void test_parse_class_magic_user_lowercase(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_MAGIC_USER, parse_class('m'));
}

void test_parse_class_cleric_lowercase(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_CLERIC, parse_class('c'));
}

void test_parse_class_warrior_lowercase(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_WARRIOR, parse_class('w'));
}

void test_parse_class_thief_lowercase(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_THIEF, parse_class('t'));
}

void test_parse_class_uppercase(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_MAGIC_USER, parse_class('M'));
    TEST_ASSERT_EQUAL_INT(CLASS_CLERIC,     parse_class('C'));
    TEST_ASSERT_EQUAL_INT(CLASS_WARRIOR,    parse_class('W'));
    TEST_ASSERT_EQUAL_INT(CLASS_THIEF,      parse_class('T'));
}

void test_parse_class_invalid(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_UNDEFINED, parse_class('x'));
    TEST_ASSERT_EQUAL_INT(CLASS_UNDEFINED, parse_class('?'));
    TEST_ASSERT_EQUAL_INT(CLASS_UNDEFINED, parse_class(' '));
}

/* =========================================================
 * base_attack_bonus
 * ========================================================= */

void test_base_attack_bonus_at_level_1(void)
{
    TEST_ASSERT_EQUAL_INT(1, base_attack_bonus(CLASS_WARRIOR, 1));
    TEST_ASSERT_EQUAL_INT(0, base_attack_bonus(CLASS_CLERIC, 1));
    TEST_ASSERT_EQUAL_INT(0, base_attack_bonus(CLASS_THIEF, 1));
    TEST_ASSERT_EQUAL_INT(0, base_attack_bonus(CLASS_MAGIC_USER, 1));
}

void test_base_attack_bonus_at_level_30(void)
{
    TEST_ASSERT_EQUAL_INT(21, base_attack_bonus(CLASS_WARRIOR, 30));
    TEST_ASSERT_EQUAL_INT(18, base_attack_bonus(CLASS_CLERIC, 30));
    TEST_ASSERT_EQUAL_INT(18, base_attack_bonus(CLASS_THIEF, 30));
    TEST_ASSERT_EQUAL_INT(15, base_attack_bonus(CLASS_MAGIC_USER, 30));
}

/* The planned 50 mortal levels need no new table. */
void test_base_attack_bonus_extends_to_level_50(void)
{
    TEST_ASSERT_EQUAL_INT(34, base_attack_bonus(CLASS_WARRIOR, 50));
    TEST_ASSERT_EQUAL_INT(30, base_attack_bonus(CLASS_CLERIC, 50));
    TEST_ASSERT_EQUAL_INT(30, base_attack_bonus(CLASS_THIEF, 50));
    TEST_ASSERT_EQUAL_INT(25, base_attack_bonus(CLASS_MAGIC_USER, 50));
}

void test_base_attack_bonus_never_falls(void)
{
    int class_num, level;

    for (class_num = 0; class_num < NUM_CLASSES; class_num++)
        for (level = 1; level <= 50; level++)
            TEST_ASSERT_TRUE(base_attack_bonus(class_num, level) >=
                             base_attack_bonus(class_num, level - 1));
}

/* =========================================================
 * base_save_bonus
 * ========================================================= */

static void check_saves(int class_num, int level, int fort, int reflex, int will)
{
    TEST_ASSERT_EQUAL_INT(fort, base_save_bonus(class_num, SAVING_FORT, level));
    TEST_ASSERT_EQUAL_INT(reflex, base_save_bonus(class_num, SAVING_REFLEX, level));
    TEST_ASSERT_EQUAL_INT(will, base_save_bonus(class_num, SAVING_WILL, level));
}

void test_base_save_bonus_good_saves_by_class(void)
{
    check_saves(CLASS_WARRIOR, 1, 2, 0, 0);
    check_saves(CLASS_THIEF, 1, 0, 2, 0);
    check_saves(CLASS_CLERIC, 1, 2, 0, 2);
    check_saves(CLASS_MAGIC_USER, 1, 0, 0, 2);
}

void test_base_save_bonus_at_level_30(void)
{
    check_saves(CLASS_WARRIOR, 30, 17, 12, 12);
    check_saves(CLASS_CLERIC, 30, 17, 12, 17);
}

/* The planned 50 mortal levels need no new table. */
void test_base_save_bonus_extends_to_level_50(void)
{
    check_saves(CLASS_WARRIOR, 50, 27, 20, 20);
    check_saves(CLASS_MAGIC_USER, 50, 20, 20, 27);
}

/* =========================================================
 * backstab_mult
 * ========================================================= */

void test_backstab_mult_level_1(void)
{
    TEST_ASSERT_EQUAL_INT(2, backstab_mult(1));
}

void test_backstab_mult_level_7(void)
{
    TEST_ASSERT_EQUAL_INT(2, backstab_mult(7));
}

void test_backstab_mult_level_8(void)
{
    TEST_ASSERT_EQUAL_INT(3, backstab_mult(8));
}

void test_backstab_mult_level_13(void)
{
    TEST_ASSERT_EQUAL_INT(3, backstab_mult(13));
}

void test_backstab_mult_level_14(void)
{
    TEST_ASSERT_EQUAL_INT(4, backstab_mult(14));
}

void test_backstab_mult_level_20(void)
{
    TEST_ASSERT_EQUAL_INT(4, backstab_mult(20));
}

void test_backstab_mult_level_21(void)
{
    TEST_ASSERT_EQUAL_INT(5, backstab_mult(21));
}

void test_backstab_mult_immortal(void)
{
    TEST_ASSERT_EQUAL_INT(20, backstab_mult(LVL_IMMORT));
}

/* =========================================================
 * level_exp
 * ========================================================= */

void test_level_exp_magic_user_level_0(void)
{
    TEST_ASSERT_EQUAL_INT(0, level_exp(CLASS_MAGIC_USER, 0));
}

void test_level_exp_magic_user_level_1(void)
{
    TEST_ASSERT_EQUAL_INT(1, level_exp(CLASS_MAGIC_USER, 1));
}

void test_level_exp_magic_user_level_2(void)
{
    TEST_ASSERT_EQUAL_INT(2500, level_exp(CLASS_MAGIC_USER, 2));
}

void test_level_exp_cleric_level_1(void)
{
    TEST_ASSERT_EQUAL_INT(1, level_exp(CLASS_CLERIC, 1));
}

void test_level_exp_thief_level_1(void)
{
    TEST_ASSERT_EQUAL_INT(1, level_exp(CLASS_THIEF, 1));
}

void test_level_exp_warrior_level_1(void)
{
    TEST_ASSERT_EQUAL_INT(1, level_exp(CLASS_WARRIOR, 1));
}

void test_level_exp_invalid_level_returns_zero(void)
{
    /* Level > LVL_IMPL or level < 0 → logs error and returns 0 */
    TEST_ASSERT_EQUAL_INT(0, level_exp(CLASS_MAGIC_USER, -1));
    TEST_ASSERT_EQUAL_INT(0, level_exp(CLASS_MAGIC_USER, LVL_IMPL + 1));
}

void test_level_exp_immortal_level(void)
{
    TEST_ASSERT_GREATER_THAN_INT(level_exp(CLASS_MAGIC_USER, LVL_IMMORT),
                                 level_exp(CLASS_MAGIC_USER, LVL_IMMORT + 1));
}

/* From level 8 every class pays the same for the next level. */
void test_level_exp_from_level_8(void)
{
    int class_num, level;

    for (class_num = 0; class_num < NUM_CLASSES; class_num++) {
        for (level = 8; level < LVL_IMMORT; level++)
            TEST_ASSERT_EQUAL_INT((level < 20 ? 1150 : level < 30 ? 800 : 1100) * level * level,
                                  level_exp(class_num, level + 1) - level_exp(class_num, level));
        for (level = 0; level < LVL_IMPL; level++)
            TEST_ASSERT_LESS_THAN_INT(level_exp(class_num, level + 1), level_exp(class_num, level));
    }
    TEST_ASSERT_EQUAL_INT(7672500, level_exp(CLASS_WARRIOR, 30));
    TEST_ASSERT_EQUAL_INT(42729500, level_exp(CLASS_WARRIOR, 50));
}

/* =========================================================
 * The hybrid classes
 * ========================================================= */

void test_parse_class_hybrids(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_SPELLBLADE, parse_class('s'));
    TEST_ASSERT_EQUAL_INT(CLASS_RUNEGUARD, parse_class('r'));
    TEST_ASSERT_EQUAL_INT(CLASS_PALADIN, parse_class('p'));
    TEST_ASSERT_EQUAL_INT(CLASS_THEURGE, parse_class('h'));
}

/* Items made before there were hybrids name only the four first classes, so each
 * hybrid can use what either of its parents can, and its own flag keeps it out. */
void test_hybrids_have_their_own_item_flags(void)
{
    struct char_data ch;
    struct player_special_data player;
    struct obj_data obj;

    memset(&ch, 0, sizeof(ch));
    memset(&player, 0, sizeof(player));
    memset(&obj, 0, sizeof(obj));
    ch.player_specials = &player;
    GET_CLASS(&ch) = CLASS_SPELLBLADE;
    TEST_ASSERT_FALSE(invalid_class(&ch, &obj));
    SET_BIT_AR(GET_OBJ_EXTRA(&obj), ITEM_ANTI_SPELLBLADE);
    TEST_ASSERT_TRUE(invalid_class(&ch, &obj));
    GET_CLASS(&ch) = CLASS_PALADIN;
    TEST_ASSERT_FALSE(invalid_class(&ch, &obj));

    /* What keeps a parent out keeps the hybrid out too. */
    SET_BIT_AR(GET_OBJ_EXTRA(&obj), ITEM_ANTI_WARRIOR);
    TEST_ASSERT_TRUE(invalid_class(&ch, &obj));
    GET_CLASS(&ch) = CLASS_REAVER;
    TEST_ASSERT_TRUE(invalid_class(&ch, &obj));
    GET_CLASS(&ch) = CLASS_THEURGE;
    TEST_ASSERT_FALSE(invalid_class(&ch, &obj));
    SET_BIT_AR(GET_OBJ_EXTRA(&obj), ITEM_ANTI_MAGIC_USER);
    TEST_ASSERT_TRUE(invalid_class(&ch, &obj));
}

/* The nightblade and the inquisitor use what a thief can, apart from shields. Their
 * flags are on both sides of the first 32. */
void test_hunters_use_a_thiefs_items(void)
{
    static const int classes[] = { CLASS_NIGHTBLADE, CLASS_INQUISITOR };
    static const int flags[] = { ITEM_ANTI_NIGHTBLADE, ITEM_ANTI_INQUISITOR };
    struct char_data ch;
    struct player_special_data player;
    struct obj_data obj;
    int i;

    memset(&ch, 0, sizeof(ch));
    memset(&player, 0, sizeof(player));
    ch.player_specials = &player;
    TEST_ASSERT_EQUAL_INT(CLASS_NIGHTBLADE, parse_class('n'));
    TEST_ASSERT_EQUAL_INT(CLASS_INQUISITOR, parse_class('i'));
    for (i = 0; i < 2; i++) {
        memset(&obj, 0, sizeof(obj));
        GET_CLASS(&ch) = classes[i];
        TEST_ASSERT_TRUE(is_remort_class(classes[i]));
        SET_BIT_AR(GET_OBJ_EXTRA(&obj), ITEM_ANTI_WARRIOR);
        TEST_ASSERT_FALSE(invalid_class(&ch, &obj));
        SET_BIT_AR(GET_OBJ_EXTRA(&obj), flags[1 - i]);
        TEST_ASSERT_FALSE(invalid_class(&ch, &obj));
        SET_BIT_AR(GET_OBJ_EXTRA(&obj), ITEM_ANTI_THIEF);
        TEST_ASSERT_TRUE(invalid_class(&ch, &obj));
        memset(&obj, 0, sizeof(obj));
        SET_BIT_AR(GET_OBJ_EXTRA(&obj), flags[i]);
        TEST_ASSERT_TRUE(invalid_class(&ch, &obj));
        memset(&obj, 0, sizeof(obj));
        SET_BIT_AR(GET_OBJ_WEAR(&obj), ITEM_WEAR_SHIELD);
        TEST_ASSERT_TRUE(invalid_class(&ch, &obj));
    }
}

/* The warlock and the dawncaller have the items, saves and attacks of a magic user. */
void test_remort_casters_are_like_magic_users(void)
{
    static const int classes[] = { CLASS_WARLOCK, CLASS_DAWNCALLER };
    static const int flags[] = { ITEM_ANTI_WARLOCK, ITEM_ANTI_DAWNCALLER };
    struct char_data ch;
    struct player_special_data player;
    struct obj_data obj;
    int i;

    memset(&ch, 0, sizeof(ch));
    memset(&player, 0, sizeof(player));
    ch.player_specials = &player;
    TEST_ASSERT_EQUAL_INT(CLASS_WARLOCK, parse_class('l'));
    TEST_ASSERT_EQUAL_INT(CLASS_DAWNCALLER, parse_class('d'));
    for (i = 0; i < 2; i++) {
        memset(&obj, 0, sizeof(obj));
        GET_CLASS(&ch) = classes[i];
        TEST_ASSERT_TRUE(is_remort_class(classes[i]));
        TEST_ASSERT_TRUE(IS_MAGE(&ch));
        TEST_ASSERT_EQUAL_INT(level_exp(CLASS_MAGIC_USER, 40), level_exp(classes[i], 40));
        TEST_ASSERT_EQUAL_INT(25, base_attack_bonus(classes[i], 50));
        TEST_ASSERT_EQUAL_INT(27, base_save_bonus(classes[i], SAVING_WILL, 50));
        TEST_ASSERT_EQUAL_INT(20, base_save_bonus(classes[i], SAVING_FORT, 50));
        SET_BIT_AR(GET_OBJ_EXTRA(&obj), ITEM_ANTI_WARRIOR);
        SET_BIT_AR(GET_OBJ_EXTRA(&obj), flags[1 - i]);
        TEST_ASSERT_FALSE(invalid_class(&ch, &obj));
        SET_BIT_AR(GET_OBJ_EXTRA(&obj), ITEM_ANTI_MAGIC_USER);
        TEST_ASSERT_TRUE(invalid_class(&ch, &obj));
        memset(&obj, 0, sizeof(obj));
        SET_BIT_AR(GET_OBJ_EXTRA(&obj), flags[i]);
        TEST_ASSERT_TRUE(invalid_class(&ch, &obj));
    }
}

/* A monk is armored like a thief, but never holds a weapon. A psion is a magic user. */
void test_the_monk_and_the_psion(void)
{
    struct char_data ch;
    struct player_special_data player;
    struct obj_data obj;

    memset(&ch, 0, sizeof(ch));
    memset(&player, 0, sizeof(player));
    memset(&obj, 0, sizeof(obj));
    ch.player_specials = &player;
    TEST_ASSERT_EQUAL_INT(CLASS_MONK, parse_class('k'));
    TEST_ASSERT_EQUAL_INT(CLASS_PSION, parse_class('o'));
    TEST_ASSERT_TRUE(is_remort_class(CLASS_MONK));
    TEST_ASSERT_TRUE(is_remort_class(CLASS_PSION));
    TEST_ASSERT_EQUAL_INT(base_attack_bonus(CLASS_WARRIOR, 50), base_attack_bonus(CLASS_MONK, 50));
    TEST_ASSERT_EQUAL_INT(25, base_attack_bonus(CLASS_PSION, 50));
    TEST_ASSERT_EQUAL_INT(27, base_save_bonus(CLASS_MONK, SAVING_REFLEX, 50));
    TEST_ASSERT_EQUAL_INT(27, base_save_bonus(CLASS_PSION, SAVING_WILL, 50));
    TEST_ASSERT_EQUAL_INT(level_exp(CLASS_WARRIOR, 40), level_exp(CLASS_MONK, 40));
    TEST_ASSERT_EQUAL_INT(level_exp(CLASS_MAGIC_USER, 40), level_exp(CLASS_PSION, 40));

    SET_BIT_AR(GET_OBJ_EXTRA(&obj), ITEM_ANTI_WARRIOR);
    GET_CLASS(&ch) = CLASS_MONK;
    TEST_ASSERT_FALSE(invalid_class(&ch, &obj));
    SET_BIT_AR(GET_OBJ_EXTRA(&obj), ITEM_ANTI_MAGIC_USER);
    TEST_ASSERT_FALSE(invalid_class(&ch, &obj));
    GET_CLASS(&ch) = CLASS_PSION;
    TEST_ASSERT_TRUE(invalid_class(&ch, &obj));

    memset(&obj, 0, sizeof(obj));
    GET_OBJ_TYPE(&obj) = ITEM_WEAPON;
    SET_BIT_AR(GET_OBJ_WEAR(&obj), ITEM_WEAR_WIELD);
    TEST_ASSERT_FALSE(invalid_class(&ch, &obj));
    GET_CLASS(&ch) = CLASS_MONK;
    TEST_ASSERT_TRUE(invalid_class(&ch, &obj));
    memset(&obj, 0, sizeof(obj));
    SET_BIT_AR(GET_OBJ_EXTRA(&obj), ITEM_ANTI_MONK);
    TEST_ASSERT_TRUE(invalid_class(&ch, &obj));
    GET_CLASS(&ch) = CLASS_PSION;
    TEST_ASSERT_FALSE(invalid_class(&ch, &obj));
    SET_BIT_AR(GET_OBJ_EXTRA(&obj), ITEM_ANTI_PSION);
    TEST_ASSERT_TRUE(invalid_class(&ch, &obj));
}

/* =========================================================
 * main
 * ========================================================= */

int main(void)
{
    UNITY_BEGIN();

    /* parse_class */
    RUN_TEST(test_parse_class_magic_user_lowercase);
    RUN_TEST(test_parse_class_cleric_lowercase);
    RUN_TEST(test_parse_class_warrior_lowercase);
    RUN_TEST(test_parse_class_thief_lowercase);
    RUN_TEST(test_parse_class_uppercase);
    RUN_TEST(test_parse_class_invalid);

    /* base_attack_bonus */
    RUN_TEST(test_base_attack_bonus_at_level_1);
    RUN_TEST(test_base_attack_bonus_at_level_30);
    RUN_TEST(test_base_attack_bonus_extends_to_level_50);
    RUN_TEST(test_base_attack_bonus_never_falls);

    /* base_save_bonus */
    RUN_TEST(test_base_save_bonus_good_saves_by_class);
    RUN_TEST(test_base_save_bonus_at_level_30);
    RUN_TEST(test_base_save_bonus_extends_to_level_50);

    /* backstab_mult */
    RUN_TEST(test_backstab_mult_level_1);
    RUN_TEST(test_backstab_mult_level_7);
    RUN_TEST(test_backstab_mult_level_8);
    RUN_TEST(test_backstab_mult_level_13);
    RUN_TEST(test_backstab_mult_level_14);
    RUN_TEST(test_backstab_mult_level_20);
    RUN_TEST(test_backstab_mult_level_21);
    RUN_TEST(test_backstab_mult_immortal);

    /* level_exp */
    RUN_TEST(test_level_exp_magic_user_level_0);
    RUN_TEST(test_level_exp_magic_user_level_1);
    RUN_TEST(test_level_exp_magic_user_level_2);
    RUN_TEST(test_level_exp_cleric_level_1);
    RUN_TEST(test_level_exp_thief_level_1);
    RUN_TEST(test_level_exp_warrior_level_1);
    RUN_TEST(test_level_exp_invalid_level_returns_zero);
    RUN_TEST(test_level_exp_immortal_level);
    RUN_TEST(test_level_exp_from_level_8);

    RUN_TEST(test_parse_class_hybrids);
    RUN_TEST(test_hybrids_have_their_own_item_flags);
    RUN_TEST(test_hunters_use_a_thiefs_items);
    RUN_TEST(test_remort_casters_are_like_magic_users);
    RUN_TEST(test_the_monk_and_the_psion);
    return UNITY_END();
}

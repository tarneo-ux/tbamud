/**
 * @file test_class.c
 * Unit tests for pure functions in src/class.c:
 *   parse_class, parse_class_name, similar_class, level_exp, titles
 */

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "spells.h"
#include "class.h"

extern FILE *logfile;

void setUp(void)    { logfile = stderr; }
void tearDown(void) { logfile = NULL; }

/* =========================================================
 * parse_class
 * ========================================================= */

void test_parse_class_wizard(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_MAGIC_USER, parse_class('w'));
}

void test_parse_class_cleric(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_CLERIC, parse_class('c'));
}

void test_parse_class_fighter(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_WARRIOR, parse_class('f'));
}

void test_parse_class_rogue(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_THIEF, parse_class('r'));
    TEST_ASSERT_EQUAL_INT(CLASS_THIEF, parse_class('t'));
}

void test_parse_class_psion(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_PSION, parse_class('p'));
    TEST_ASSERT_EQUAL_INT(CLASS_PSION, parse_class('P'));
}

void test_parse_class_newer_classes(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_MONK,    parse_class('m'));
    TEST_ASSERT_EQUAL_INT(CLASS_PALADIN, parse_class('a'));
    TEST_ASSERT_EQUAL_INT(CLASS_RANGER,  parse_class('n'));
    TEST_ASSERT_EQUAL_INT(CLASS_WARLOCK, parse_class('L'));
}

void test_parse_class_name_takes_letters_and_whole_names(void)
{
    int i;

    for (i = 0; i < NUM_CLASSES; i++)
        TEST_ASSERT_EQUAL_INT(i, parse_class_name(pc_class_types[i]));
    TEST_ASSERT_EQUAL_INT(CLASS_MONK,       parse_class_name("m"));
    TEST_ASSERT_EQUAL_INT(CLASS_MONK,       parse_class_name(" MONK "));
    TEST_ASSERT_EQUAL_INT(CLASS_PALADIN,    parse_class_name("pal"));
    TEST_ASSERT_EQUAL_INT(CLASS_RANGER,     parse_class_name("ra"));
    TEST_ASSERT_EQUAL_INT(CLASS_WARLOCK,    parse_class_name("warlock"));
    TEST_ASSERT_EQUAL_INT(CLASS_WARRIOR,    parse_class_name("warrior"));
    TEST_ASSERT_EQUAL_INT(CLASS_MAGIC_USER, parse_class_name("mage"));
    TEST_ASSERT_EQUAL_INT(CLASS_THIEF,      parse_class_name("thief"));
    TEST_ASSERT_EQUAL_INT(CLASS_UNDEFINED,  parse_class_name("bard"));
    TEST_ASSERT_EQUAL_INT(CLASS_UNDEFINED,  parse_class_name("monks"));
    TEST_ASSERT_EQUAL_INT(CLASS_UNDEFINED,  parse_class_name(""));
}

/* Player files keep the class as a number. */
void test_class_numbers_have_not_moved(void)
{
    TEST_ASSERT_EQUAL_STRING("Wizard",  pc_class_types[0]);
    TEST_ASSERT_EQUAL_STRING("Cleric",  pc_class_types[1]);
    TEST_ASSERT_EQUAL_STRING("Rogue",   pc_class_types[2]);
    TEST_ASSERT_EQUAL_STRING("Fighter", pc_class_types[3]);
    TEST_ASSERT_EQUAL_STRING("Psion",   pc_class_types[4]);
    TEST_ASSERT_EQUAL_STRING("Monk",    pc_class_types[5]);
    TEST_ASSERT_EQUAL_STRING("Paladin", pc_class_types[6]);
    TEST_ASSERT_EQUAL_STRING("Ranger",  pc_class_types[7]);
    TEST_ASSERT_EQUAL_STRING("Warlock", pc_class_types[8]);
}

void test_every_class_has_a_title_at_every_level(void)
{
    int chclass, level;

    for (chclass = 0; chclass < NUM_CLASSES; chclass++) {
        TEST_ASSERT_TRUE(similar_class(chclass) <= CLASS_WARRIOR);
        for (level = 1; level <= LVL_IMPL; level++) {
            TEST_ASSERT_NOT_NULL(title_male(chclass, level));
            TEST_ASSERT_NOT_NULL(title_female(chclass, level));
            TEST_ASSERT_NOT_EQUAL(0, strcmp("the Classless", title_male(chclass, level)));
        }
    }
}

void test_parse_class_uppercase(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_MAGIC_USER, parse_class('W'));
    TEST_ASSERT_EQUAL_INT(CLASS_CLERIC,     parse_class('C'));
    TEST_ASSERT_EQUAL_INT(CLASS_WARRIOR,    parse_class('F'));
    TEST_ASSERT_EQUAL_INT(CLASS_THIEF,      parse_class('R'));
}

void test_parse_class_invalid(void)
{
    TEST_ASSERT_EQUAL_INT(CLASS_UNDEFINED, parse_class('x'));
    TEST_ASSERT_EQUAL_INT(CLASS_UNDEFINED, parse_class('?'));
    TEST_ASSERT_EQUAL_INT(CLASS_UNDEFINED, parse_class(' '));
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
    TEST_ASSERT_EQUAL_INT(500, level_exp(CLASS_MAGIC_USER, 2));
}

void test_level_exp_costs_500_times_the_level_for_every_class(void)
{
    int chclass, level;

    for (chclass = 0; chclass < NUM_CLASSES; chclass++)
        for (level = 2; level < LVL_IMMORT; level++)
            TEST_ASSERT_EQUAL_INT(500 * level,
                level_exp(chclass, level + 1) - level_exp(chclass, level));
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
    TEST_ASSERT_EQUAL_INT(637500, level_exp(CLASS_MAGIC_USER, LVL_IMMORT));
}

/* =========================================================
 * main
 * ========================================================= */

/* Rogues learn to parry and evade at their levels, and those who were past
 * them before the skills existed catch up without losing any practice. */
static void test_rogues_learn_defenses_at_their_levels(void)
{
    static struct char_data ch;
    static struct player_special_data player;

    memset(&ch, 0, sizeof(ch));
    memset(&player, 0, sizeof(player));
    ch.player_specials = &player;
    spell_info[SKILL_PARRY].min_level[CLASS_THIEF] = 12;
    spell_info[SKILL_EVADE].min_level[CLASS_THIEF] = 15;

    GET_CLASS(&ch) = CLASS_THIEF;
    GET_LEVEL(&ch) = 11;
    learn_defenses(&ch);
    TEST_ASSERT_EQUAL_INT(0, GET_SKILL(&ch, SKILL_PARRY));
    GET_LEVEL(&ch) = 12;
    learn_defenses(&ch);
    TEST_ASSERT_EQUAL_INT(DEFENSE_START, GET_SKILL(&ch, SKILL_PARRY));
    TEST_ASSERT_EQUAL_INT(0, GET_SKILL(&ch, SKILL_EVADE));

    GET_SKILL(&ch, SKILL_PARRY) = 85;
    GET_LEVEL(&ch) = 40;
    learn_defenses(&ch);
    TEST_ASSERT_EQUAL_INT(85, GET_SKILL(&ch, SKILL_PARRY));
    TEST_ASSERT_EQUAL_INT(DEFENSE_START, GET_SKILL(&ch, SKILL_EVADE));

    memset(&player, 0, sizeof(player));
    GET_CLASS(&ch) = CLASS_WARRIOR;
    learn_defenses(&ch);
    TEST_ASSERT_EQUAL_INT(0, GET_SKILL(&ch, SKILL_PARRY));
}

int main(void)
{
    UNITY_BEGIN();

    /* parse_class */
    RUN_TEST(test_parse_class_wizard);
    RUN_TEST(test_parse_class_cleric);
    RUN_TEST(test_parse_class_fighter);
    RUN_TEST(test_parse_class_rogue);
    RUN_TEST(test_parse_class_psion);
    RUN_TEST(test_parse_class_newer_classes);
    RUN_TEST(test_parse_class_name_takes_letters_and_whole_names);
    RUN_TEST(test_class_numbers_have_not_moved);
    RUN_TEST(test_every_class_has_a_title_at_every_level);
    RUN_TEST(test_parse_class_uppercase);
    RUN_TEST(test_parse_class_invalid);
    RUN_TEST(test_rogues_learn_defenses_at_their_levels);

    /* level_exp */
    RUN_TEST(test_level_exp_magic_user_level_0);
    RUN_TEST(test_level_exp_magic_user_level_1);
    RUN_TEST(test_level_exp_magic_user_level_2);
    RUN_TEST(test_level_exp_costs_500_times_the_level_for_every_class);
    RUN_TEST(test_level_exp_cleric_level_1);
    RUN_TEST(test_level_exp_thief_level_1);
    RUN_TEST(test_level_exp_warrior_level_1);
    RUN_TEST(test_level_exp_invalid_level_returns_zero);
    RUN_TEST(test_level_exp_immortal_level);

    return UNITY_END();
}

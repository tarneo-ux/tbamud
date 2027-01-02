/**
 * @file test_race.c
 * Unit tests for src/race.c, and for the race hooks in handler.c, fight.c,
 * magic.c, limits.c, class.c and utils.c.
 */

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "class.h"
#include "constants.h"
#include "db.h"
#include "fight.h"
#include "handler.h"
#include "race.h"
#include "spells.h"

/* The names of spells for debug mode, from spell_parser.c. */
struct spell_info_type spell_info[TOP_SPELL_DEFINE + 1];

extern FILE *logfile;

static struct char_data ch;
static struct player_special_data specials;
static struct room_data rooms[1];

void setUp(void)
{
    logfile = stderr;
    memset(&ch, 0, sizeof(ch));
    memset(&specials, 0, sizeof(specials));
    memset(rooms, 0, sizeof(rooms));
    world = rooms;
    top_of_world = 0;
    rooms[0].sector_type = SECT_FIELD;
    weather_info.sunlight = SUN_DARK;
    ch.player_specials = &specials;
    ch.real_abils.str = ch.real_abils.dex = ch.real_abils.con = 14;
    ch.real_abils.intel = ch.real_abils.wis = ch.real_abils.cha = 14;
    GET_POS(&ch) = POS_STANDING;
    GET_CLASS(&ch) = CLASS_WARRIOR;
    GET_LEVEL(&ch) = 1;
    GET_AC(&ch) = 100;
    GET_HIT(&ch) = GET_MAX_HIT(&ch) = 20;
}

void tearDown(void)
{
    world = NULL;
    logfile = NULL;
}

static void become(int race)
{
    GET_RACE(&ch) = race;
    affect_total(&ch);
}

static void check_scores(int race, int str, int dex, int con, int intel, int wis)
{
    become(race);
    TEST_ASSERT_EQUAL_INT_MESSAGE(str, GET_STR(&ch), race_name(race));
    TEST_ASSERT_EQUAL_INT_MESSAGE(dex, GET_DEX(&ch), race_name(race));
    TEST_ASSERT_EQUAL_INT_MESSAGE(con, GET_CON(&ch), race_name(race));
    TEST_ASSERT_EQUAL_INT_MESSAGE(intel, GET_INT(&ch), race_name(race));
    TEST_ASSERT_EQUAL_INT_MESSAGE(wis, GET_WIS(&ch), race_name(race));
    TEST_ASSERT_EQUAL_INT_MESSAGE(14, GET_CHA(&ch), race_name(race));
}

void test_each_kind_changes_its_scores(void)
{
    check_scores(RACE_HUMAN, 14, 14, 14, 14, 14);
    check_scores(RACE_HALF_ELF, 14, 14, 14, 14, 14);
    check_scores(RACE_HALF_ORC, 16, 14, 14, 14, 12);
    check_scores(RACE_HILL_DWARF, 14, 12, 16, 14, 14);
    check_scores(RACE_MOUNTAIN_DWARF, 16, 12, 14, 14, 14);
    check_scores(RACE_LIGHTFOOT_HALFLING, 12, 16, 14, 14, 14);
    check_scores(RACE_DEEP_HALFLING, 12, 14, 16, 14, 14);
    check_scores(RACE_HIGH_ELF, 14, 14, 12, 16, 14);
    check_scores(RACE_WOOD_ELF, 14, 16, 12, 14, 14);
    check_scores(RACE_DROW, 14, 14, 12, 14, 16);
    check_scores(RACE_INFERNAL_TIEFLING, 14, 14, 14, 16, 12);
    check_scores(RACE_ABYSSAL_TIEFLING, 14, 14, 16, 14, 12);
    check_scores(RACE_GRAVE_TIEFLING, 12, 14, 14, 14, 16);
    check_scores(RACE_RED_DRAGONBORN, 16, 12, 14, 14, 14);
    check_scores(RACE_BLUE_DRAGONBORN, 16, 12, 14, 14, 14);
    check_scores(RACE_WHITE_DRAGONBORN, 16, 12, 14, 14, 14);
    check_scores(RACE_GREEN_DRAGONBORN, 16, 12, 14, 14, 14);
    check_scores(RACE_VAMPIRE, 16, 16, 14, 14, 14);
    check_scores(RACE_UNBOUND, 14, 16, 14, 14, 16);
    check_scores(RACE_REVENANT, 16, 14, 16, 14, 14);
    check_scores(RACE_AASIMAR, 14, 14, 14, 16, 16);
    check_scores(RACE_DRAGONSOULED, 14, 14, 16, 14, 14);
    check_scores(RACE_HALF_TROLL, 16, 14, 16, 14, 14);
    check_scores(RACE_IRONWROUGHT, 16, 14, 16, 14, 14);
    check_scores(RACE_BONEWROUGHT, 14, 16, 16, 14, 14);
    check_scores(RACE_GLASSWROUGHT, 14, 14, 14, 16, 16);
}

void test_human_raises_the_score_they_choose(void)
{
    become(RACE_HUMAN);
    TEST_ASSERT_TRUE(needs_human_score(&ch));
    GET_HUMAN_SCORE(&ch) = APPLY_CON;
    affect_total(&ch);
    TEST_ASSERT_FALSE(needs_human_score(&ch));
    TEST_ASSERT_EQUAL_INT(16, GET_CON(&ch));
    TEST_ASSERT_EQUAL_INT(14, GET_STR(&ch));
}

void test_racial_part_is_not_stored_or_added_twice(void)
{
    become(RACE_HILL_DWARF);
    affect_total(&ch);
    affect_total(&ch);
    TEST_ASSERT_EQUAL_INT(16, GET_CON(&ch));
    TEST_ASSERT_EQUAL_INT(14, ch.real_abils.con);
}

void test_scores_stop_at_25_without_gear(void)
{
    ch.real_abils.con = 24;
    ch.real_abils.wis = 19;
    become(RACE_HILL_DWARF);
    TEST_ASSERT_EQUAL_INT(25, GET_CON(&ch));
    TEST_ASSERT_EQUAL_INT(19, GET_WIS(&ch));
}

void test_gear_takes_scores_up_to_40(void)
{
    struct obj_data belt;

    memset(&belt, 0, sizeof(belt));
    belt.affected[0].location = APPLY_STR;
    belt.affected[0].modifier = 10;
    GET_EQ(&ch, WEAR_WAIST) = &belt;

    /* The gear goes on top of the 25, and nothing the 25 cut off comes back. */
    ch.real_abils.str = 25;
    become(RACE_HALF_ORC);
    TEST_ASSERT_EQUAL_INT(35, GET_STR(&ch));
    belt.affected[0].modifier = 30;
    affect_total(&ch);
    TEST_ASSERT_EQUAL_INT(40, GET_STR(&ch));
    belt.affected[0].modifier = -30;
    affect_total(&ch);
    TEST_ASSERT_EQUAL_INT(0, GET_STR(&ch));
    GET_EQ(&ch, WEAR_WAIST) = NULL;
    affect_total(&ch);
    TEST_ASSERT_EQUAL_INT(25, GET_STR(&ch));
}

void test_old_strength_percentages(void)
{
    TEST_ASSERT_EQUAL_INT(18, convert_exceptional_strength(18, 0));
    TEST_ASSERT_EQUAL_INT(19, convert_exceptional_strength(18, 1));
    TEST_ASSERT_EQUAL_INT(19, convert_exceptional_strength(18, 50));
    TEST_ASSERT_EQUAL_INT(20, convert_exceptional_strength(18, 75));
    TEST_ASSERT_EQUAL_INT(21, convert_exceptional_strength(18, 90));
    TEST_ASSERT_EQUAL_INT(22, convert_exceptional_strength(18, 99));
    TEST_ASSERT_EQUAL_INT(23, convert_exceptional_strength(18, 100));
    TEST_ASSERT_EQUAL_INT(17, convert_exceptional_strength(17, 100));
    TEST_ASSERT_EQUAL_INT(25, convert_exceptional_strength(25, 100));
}

/* A cleric rolls 5 to 10 hit points. Constitution 18 adds 3 and the race 1. */
void test_gear_changes_nothing_at_a_new_level(void)
{
    struct obj_data belt;
    int i, gained, practices;

    memset(&belt, 0, sizeof(belt));
    belt.affected[0].location = APPLY_CON;
    belt.affected[1].location = APPLY_WIS;
    GET_EQ(&ch, WEAR_WAIST) = &belt;
    ch.real_abils.con = 16;		/* 18 for a Hill Dwarf, so 3 hit points */
    ch.real_abils.wis = 14;		/* 3 practices */
    GET_CLASS(&ch) = CLASS_CLERIC;

    for (i = 0; i < 200; i++) {
        belt.affected[0].modifier = belt.affected[1].modifier = i % 2 ? 20 : -10;
        become(RACE_HILL_DWARF);
        TEST_ASSERT_EQUAL_INT(i % 2 ? 38 : 8, GET_CON(&ch));
        GET_LEVEL(&ch) = 2;
        gained = GET_MAX_HIT(&ch);
        practices = GET_PRACTICES(&ch);
        advance_level(&ch);
        TEST_ASSERT_TRUE(GET_MAX_HIT(&ch) - gained >= 9);
        TEST_ASSERT_TRUE(GET_MAX_HIT(&ch) - gained <= 14);
        TEST_ASSERT_EQUAL_INT(3, GET_PRACTICES(&ch) - practices);
    }
    GET_EQ(&ch, WEAR_WAIST) = NULL;
}

static int mana_gained(int class_num, int intel, int wis)
{
    int before = GET_MAX_MANA(&ch);

    GET_CLASS(&ch) = class_num;
    GET_LEVEL(&ch) = 20;		/* where the roll always gives 10 */
    ch.real_abils.intel = intel;
    ch.real_abils.wis = wis;
    /* What gear makes of them is not to matter. */
    ch.aff_abils.intel = ch.aff_abils.wis = 40;
    advance_level(&ch);
    return GET_MAX_MANA(&ch) - before;
}

void test_casting_score_adds_mana_each_level(void)
{
    GET_RACE(&ch) = RACE_HALF_ELF;
    TEST_ASSERT_EQUAL_INT(10, mana_gained(CLASS_MAGIC_USER, 10, 25));
    TEST_ASSERT_EQUAL_INT(13, mana_gained(CLASS_MAGIC_USER, 18, 10));
    TEST_ASSERT_EQUAL_INT(16, mana_gained(CLASS_MAGIC_USER, 25, 10));
    TEST_ASSERT_EQUAL_INT(10, mana_gained(CLASS_CLERIC, 25, 10));
    TEST_ASSERT_EQUAL_INT(13, mana_gained(CLASS_CLERIC, 10, 18));
    TEST_ASSERT_EQUAL_INT(0, mana_gained(CLASS_WARRIOR, 25, 25));
}

void test_a_stat_point_every_four_levels(void)
{
    GET_LEVEL(&ch) = 3;
    TEST_ASSERT_EQUAL_INT(0, stat_points_left(&ch));
    GET_LEVEL(&ch) = 4;
    TEST_ASSERT_EQUAL_INT(1, stat_points_left(&ch));
    GET_STAT_POINTS_USED(&ch) = 1;
    TEST_ASSERT_EQUAL_INT(0, stat_points_left(&ch));
    GET_LEVEL(&ch) = 50;
    TEST_ASSERT_EQUAL_INT(11, stat_points_left(&ch));
    /* Losing levels never leaves anyone in debt. */
    GET_STAT_POINTS_USED(&ch) = 12;
    GET_LEVEL(&ch) = 20;
    TEST_ASSERT_EQUAL_INT(0, stat_points_left(&ch));
}

void test_penalty_stops_at_three(void)
{
    ch.real_abils.dex = 4;
    become(RACE_HILL_DWARF);
    TEST_ASSERT_EQUAL_INT(3, GET_DEX(&ch));
}

void test_monsters_have_no_race(void)
{
    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
    become(RACE_HALF_ORC);
    TEST_ASSERT_EQUAL_INT(14, GET_STR(&ch));
    TEST_ASSERT_EQUAL_INT(0, race_exp_bonus(&ch));
    TEST_ASSERT_FALSE(race_sees_in_dark(&ch, 0));
    TEST_ASSERT_FALSE(race_last_stand(&ch, 100));
}

static void check_saves(int race, int fort, int reflex, int will)
{
    int base[3], type;

    become(RACE_NONE);
    for (type = 0; type < 3; type++)
        base[type] = save_bonus(&ch, type);
    /* Without the scores, so that only the race's own bonus is left. */
    GET_RACE(&ch) = race;
    TEST_ASSERT_EQUAL_INT_MESSAGE(fort, save_bonus(&ch, SAVING_FORT) - base[SAVING_FORT], race_name(race));
    TEST_ASSERT_EQUAL_INT_MESSAGE(reflex, save_bonus(&ch, SAVING_REFLEX) - base[SAVING_REFLEX], race_name(race));
    TEST_ASSERT_EQUAL_INT_MESSAGE(will, save_bonus(&ch, SAVING_WILL) - base[SAVING_WILL], race_name(race));
}

void test_save_bonuses(void)
{
    check_saves(RACE_HUMAN, 0, 0, 0);
    check_saves(RACE_HALF_ELF, 0, 0, 1);
    check_saves(RACE_HALF_ORC, 0, 0, 0);
    check_saves(RACE_HILL_DWARF, 2, 0, 0);
    check_saves(RACE_MOUNTAIN_DWARF, 2, 0, 0);
    check_saves(RACE_LIGHTFOOT_HALFLING, 1, 1, 1);
    check_saves(RACE_DEEP_HALFLING, 1, 1, 1);
    check_saves(RACE_INFERNAL_TIEFLING, 0, 0, 1);
    check_saves(RACE_ABYSSAL_TIEFLING, 0, 0, 1);
    check_saves(RACE_GRAVE_TIEFLING, 0, 0, 1);
    check_saves(RACE_RED_DRAGONBORN, 1, 0, 0);
    check_saves(RACE_BLUE_DRAGONBORN, 1, 0, 0);
    check_saves(RACE_WHITE_DRAGONBORN, 1, 0, 0);
    check_saves(RACE_GREEN_DRAGONBORN, 1, 0, 0);
    check_saves(RACE_HIGH_ELF, 0, 0, 2);
    check_saves(RACE_WOOD_ELF, 0, 0, 2);
    check_saves(RACE_DROW, 0, 2, 2);
}

void test_experience_bonus(void)
{
    int saved = CONFIG_MAX_EXP_GAIN;

    CONFIG_MAX_EXP_GAIN = 100000;
    GET_RACE(&ch) = RACE_HUMAN;
    TEST_ASSERT_EQUAL_INT(1100, calculate_exp_gain(&ch, 1000));
    GET_RACE(&ch) = RACE_HALF_ELF;
    TEST_ASSERT_EQUAL_INT(1050, calculate_exp_gain(&ch, 1000));
    GET_RACE(&ch) = RACE_HALF_ORC;
    TEST_ASSERT_EQUAL_INT(1050, calculate_exp_gain(&ch, 1000));
    GET_RACE(&ch) = RACE_HILL_DWARF;
    TEST_ASSERT_EQUAL_INT(1000, calculate_exp_gain(&ch, 1000));
    GET_RACE(&ch) = RACE_HUMAN;
    TEST_ASSERT_EQUAL_INT(-1000, calculate_exp_gain(&ch, -1000));
    TEST_ASSERT_EQUAL_INT(100000, calculate_exp_gain(&ch, 100000));
    CONFIG_MAX_EXP_GAIN = saved;
}

void test_seeing_in_the_dark(void)
{
    GET_RACE(&ch) = RACE_HUMAN;
    TEST_ASSERT_FALSE(race_sees_in_dark(&ch, 0));
    GET_RACE(&ch) = RACE_HILL_DWARF;
    TEST_ASSERT_TRUE(race_sees_in_dark(&ch, 0));
    GET_RACE(&ch) = RACE_HALF_ELF;
    TEST_ASSERT_TRUE(race_sees_in_dark(&ch, 0));
    SET_BIT_AR(rooms[0].room_flags, ROOM_DARK);
    TEST_ASSERT_FALSE(race_sees_in_dark(&ch, 0));
    GET_RACE(&ch) = RACE_HALF_ORC;
    TEST_ASSERT_TRUE(race_sees_in_dark(&ch, 0));
    REMOVE_BIT_AR(rooms[0].room_flags, ROOM_DARK);
    SET_BIT_AR(rooms[0].room_flags, ROOM_INDOORS);
    GET_RACE(&ch) = RACE_HALF_ELF;
    TEST_ASSERT_FALSE(race_sees_in_dark(&ch, 0));
    TEST_ASSERT_FALSE(race_sees_in_dark(&ch, NOWHERE));
}

void test_blindness_beats_racial_sight(void)
{
    SET_BIT_AR(rooms[0].room_flags, ROOM_DARK);
    GET_RACE(&ch) = RACE_HILL_DWARF;
    TEST_ASSERT_TRUE(LIGHT_OK(&ch));
    SET_BIT_AR(AFF_FLAGS(&ch), AFF_BLIND);
    TEST_ASSERT_FALSE(LIGHT_OK(&ch));
}

static void check_daylight(bool weak)
{
    TEST_ASSERT_EQUAL_INT(weak, weakened_by_daylight(&ch));
    TEST_ASSERT_EQUAL_INT(weak ? -1 : 0, race_attack_bonus(&ch));
    TEST_ASSERT_EQUAL_INT(weak ? 0 : 2, race_save_bonus(&ch, SAVING_WILL));
    TEST_ASSERT_EQUAL_INT(weak ? 0 : 2, race_save_bonus(&ch, SAVING_REFLEX));
}

void test_drow_are_weaker_in_daylight(void)
{
    int night_attack;

    GET_RACE(&ch) = RACE_DROW;
    check_daylight(FALSE);
    night_attack = attack_bonus(&ch);

    weather_info.sunlight = SUN_RISE;
    check_daylight(TRUE);
    weather_info.sunlight = SUN_LIGHT;
    check_daylight(TRUE);
    TEST_ASSERT_EQUAL_INT(night_attack - 1, attack_bonus(&ch));
    weather_info.sunlight = SUN_SET;
    check_daylight(FALSE);

    /* Shelter: indoors, or a room that is always dark or under the spell. */
    weather_info.sunlight = SUN_LIGHT;
    SET_BIT_AR(rooms[0].room_flags, ROOM_DARK);
    check_daylight(FALSE);
    REMOVE_BIT_AR(rooms[0].room_flags, ROOM_DARK);
    SET_BIT_AR(rooms[0].room_flags, ROOM_INDOORS);
    check_daylight(FALSE);
    REMOVE_BIT_AR(rooms[0].room_flags, ROOM_INDOORS);
    rooms[0].sector_type = SECT_INSIDE;
    check_daylight(FALSE);
    IN_ROOM(&ch) = NOWHERE;
    check_daylight(FALSE);
}

void test_daylight_leaves_other_elves_alone(void)
{
    weather_info.sunlight = SUN_LIGHT;
    GET_RACE(&ch) = RACE_WOOD_ELF;
    TEST_ASSERT_FALSE(weakened_by_daylight(&ch));
    TEST_ASSERT_EQUAL_INT(2, race_save_bonus(&ch, SAVING_WILL));
}

void test_high_elf_mana(void)
{
    GET_RACE(&ch) = RACE_HIGH_ELF;
    TEST_ASSERT_EQUAL_INT(90, race_mana_cost(&ch, 100));
    TEST_ASSERT_EQUAL_INT(14, race_mana_cost(&ch, 15));
    TEST_ASSERT_EQUAL_INT(0, race_mana_cost(&ch, 0));
    GET_RACE(&ch) = RACE_WOOD_ELF;
    TEST_ASSERT_EQUAL_INT(100, race_mana_cost(&ch, 100));
}

void test_wood_elf_movement(void)
{
    int sector, usual;

    for (sector = 0; sector < NUM_ROOM_SECTORS; sector++) {
        GET_RACE(&ch) = RACE_HIGH_ELF;
        usual = race_movement_loss(&ch, sector);
        TEST_ASSERT_EQUAL_INT(2 * movement_loss[sector], usual);
        GET_RACE(&ch) = RACE_WOOD_ELF;
        if (sector == SECT_FOREST || sector == SECT_FIELD || sector == SECT_HILLS)
            TEST_ASSERT_EQUAL_INT(usual / 2, race_movement_loss(&ch, sector));
        else
            TEST_ASSERT_EQUAL_INT(usual, race_movement_loss(&ch, sector));
    }
}

void test_mountain_dwarf_armor(void)
{
    ch.aff_abils.dex = 11;
    GET_RACE(&ch) = RACE_HILL_DWARF;
    TEST_ASSERT_EQUAL_INT(10, compute_armor_class(&ch));
    GET_RACE(&ch) = RACE_MOUNTAIN_DWARF;
    TEST_ASSERT_EQUAL_INT(11, compute_armor_class(&ch));
}

void test_small_traits(void)
{
    GET_RACE(&ch) = RACE_HUMAN;
    TEST_ASSERT_EQUAL_INT(80, race_bash_chance(&ch, 80));
    TEST_ASSERT_EQUAL_INT(1000, race_shop_price(&ch, 1000));
    TEST_ASSERT_EQUAL_INT(0, race_skill_bonus(&ch, SKILL_SNEAK));
    TEST_ASSERT_EQUAL_INT(20, race_hit_gain(&ch, 20));
    TEST_ASSERT_FALSE(race_resists_sleep(&ch));

    GET_RACE(&ch) = RACE_MOUNTAIN_DWARF;
    TEST_ASSERT_EQUAL_INT(40, race_bash_chance(&ch, 80));
    GET_RACE(&ch) = RACE_HALF_ELF;
    TEST_ASSERT_EQUAL_INT(900, race_shop_price(&ch, 1000));
    TEST_ASSERT_TRUE(race_resists_sleep(&ch));
    GET_RACE(&ch) = RACE_LIGHTFOOT_HALFLING;
    TEST_ASSERT_EQUAL_INT(10, race_skill_bonus(&ch, SKILL_SNEAK));
    TEST_ASSERT_EQUAL_INT(10, race_skill_bonus(&ch, SKILL_HIDE));
    TEST_ASSERT_EQUAL_INT(0, race_skill_bonus(&ch, SKILL_STEAL));
    GET_RACE(&ch) = RACE_WOOD_ELF;
    TEST_ASSERT_EQUAL_INT(10, race_skill_bonus(&ch, SKILL_SNEAK));
    TEST_ASSERT_EQUAL_INT(10, race_skill_bonus(&ch, SKILL_HIDE));
    TEST_ASSERT_EQUAL_INT(10, race_skill_bonus(&ch, SKILL_TRACK));
    TEST_ASSERT_TRUE(race_resists_sleep(&ch));
    GET_RACE(&ch) = RACE_DEEP_HALFLING;
    TEST_ASSERT_EQUAL_INT(25, race_hit_gain(&ch, 20));
}

/* The dice differ, so add up many levels: 1 more hit point on each. */
void test_hill_dwarf_hit_points_each_level(void)
{
    int race, i, total[2] = { 0, 0 };

    ch.real_abils.con = 10;
    for (race = 0; race < 2; race++) {
        GET_RACE(&ch) = race ? RACE_HILL_DWARF : RACE_MOUNTAIN_DWARF;
        circle_srandom(42);
        for (i = 0; i < 200; i++) {
            ch.points.max_hit = 0;
            advance_level(&ch);
            total[race] += ch.points.max_hit;
        }
    }
    TEST_ASSERT_EQUAL_INT(200, total[1] - total[0]);
}

void test_human_practices_every_third_level(void)
{
    int level, race, total[2] = { 0, 0 };

    for (race = 0; race < 2; race++) {
        GET_RACE(&ch) = race ? RACE_HUMAN : RACE_HALF_ELF;
        GET_PRACTICES(&ch) = 0;
        for (level = 1; level <= 30; level++) {
            GET_LEVEL(&ch) = level;
            advance_level(&ch);
        }
        total[race] = GET_PRACTICES(&ch);
    }
    TEST_ASSERT_EQUAL_INT(10, total[1] - total[0]);
}

void test_last_stand(void)
{
    GET_RACE(&ch) = RACE_HALF_ORC;
    TEST_ASSERT_FALSE(race_last_stand(&ch, 19));   /* Leaves 1 anyway. */
    TEST_ASSERT_TRUE(race_last_stand(&ch, 20));
    TEST_ASSERT_FALSE(race_last_stand(&ch, 20));   /* Used up. */
    GET_LAST_STAND(&ch) -= LAST_STAND_WAIT - 60;
    TEST_ASSERT_FALSE(race_last_stand(&ch, 20));
    GET_LAST_STAND(&ch) -= 60;
    TEST_ASSERT_TRUE(race_last_stand(&ch, 500));

    GET_LAST_STAND(&ch) = 0;
    GET_HIT(&ch) = 0;                              /* Already down. */
    TEST_ASSERT_FALSE(race_last_stand(&ch, 5));

    GET_HIT(&ch) = 20;
    GET_RACE(&ch) = RACE_HUMAN;
    TEST_ASSERT_FALSE(race_last_stand(&ch, 500));
}

void test_a_revenant_gets_up_with_a_quarter_of_their_health(void)
{
    GET_RACE(&ch) = RACE_REVENANT;
    GET_MAX_HIT(&ch) = 400;
    GET_HIT(&ch) = 20;
    GET_LAST_STAND(&ch) = 0;
    TEST_ASSERT_EQUAL_INT(0, race_last_stand(&ch, 19));
    TEST_ASSERT_EQUAL_INT(100, race_last_stand(&ch, 20));
    GET_LAST_STAND(&ch) -= LAST_STAND_WAIT;
    TEST_ASSERT_EQUAL_INT(0, race_last_stand(&ch, 20));
    GET_LAST_STAND(&ch) -= REVENANT_WAIT - LAST_STAND_WAIT;
    TEST_ASSERT_EQUAL_INT(100, race_last_stand(&ch, 500));
}

void test_healing_does_less_for_a_revenant(void)
{
    GET_RACE(&ch) = RACE_REVENANT;
    TEST_ASSERT_EQUAL_INT(75, race_healing(&ch, 100));
    TEST_ASSERT_EQUAL_INT(1, race_healing(&ch, 1));
    TEST_ASSERT_EQUAL_INT(0, race_healing(&ch, 0));
    TEST_ASSERT_TRUE(race_resists_sleep(&ch));
    TEST_ASSERT_TRUE(race_resists(&ch, DAMAGE_DEATH));
    GET_RACE(&ch) = RACE_AASIMAR;
    TEST_ASSERT_EQUAL_INT(100, race_healing(&ch, 100));
}

void test_an_aasimar_glows(void)
{
    GET_RACE(&ch) = RACE_AASIMAR;
    TEST_ASSERT_EQUAL_INT(-20, race_skill_bonus(&ch, SKILL_SNEAK));
    TEST_ASSERT_EQUAL_INT(-20, race_skill_bonus(&ch, SKILL_HIDE));
    TEST_ASSERT_EQUAL_INT(0, race_skill_bonus(&ch, SKILL_TRACK));
    TEST_ASSERT_TRUE(race_has_daylight(&ch));
    TEST_ASSERT_TRUE(race_sees_in_dark(&ch, 0));
    TEST_ASSERT_TRUE(race_resists(&ch, DAMAGE_DEATH));
    GET_RACE(&ch) = RACE_UNBOUND;
    TEST_ASSERT_FALSE(race_has_daylight(&ch));
}

void test_half_elves_resist_sleep_spells(void)
{
    struct char_data caster;
    int race, tries;

    memset(&caster, 0, sizeof(caster));
    SET_BIT_AR(MOB_FLAGS(&caster), MOB_ISNPC);
    GET_LEVEL(&caster) = 30;
    caster.aff_abils.intel = 25;

    for (race = RACE_HUMAN; race <= RACE_HALF_ELF; race++) {
        GET_RACE(&ch) = race;
        GET_POS(&ch) = POS_STANDING;
        for (tries = 0; tries < 50 && GET_POS(&ch) == POS_STANDING; tries++)
            mag_affects(30, &caster, &ch, SPELL_SLEEP, SAVING_WILL);
        TEST_ASSERT_EQUAL_INT(race == RACE_HUMAN ? POS_SLEEPING : POS_STANDING, GET_POS(&ch));
        while (ch.affected)
            affect_remove(&ch, ch.affected);
    }
}

void test_menu_answers(void)
{
    TEST_ASSERT_EQUAL_INT(RACE_FAMILY_HUMAN, parse_race_family("1"));
    TEST_ASSERT_EQUAL_INT(RACE_FAMILY_HALFLING, parse_race_family("halfling"));
    TEST_ASSERT_EQUAL_INT(RACE_FAMILY_DWARF, parse_race_family("d"));
    TEST_ASSERT_EQUAL_INT(RACE_CHOICE_NONE, parse_race_family("h"));
    TEST_ASSERT_EQUAL_INT(RACE_CHOICE_NONE, parse_race_family(""));
    TEST_ASSERT_EQUAL_INT(RACE_CHOICE_NONE, parse_race_family("7"));
    TEST_ASSERT_EQUAL_INT(RACE_CHOICE_NONE, parse_race_family("-1"));
    TEST_ASSERT_EQUAL_INT(RACE_FAMILY_TIEFLING, parse_race_family("5"));
    TEST_ASSERT_EQUAL_INT(RACE_FAMILY_DRAGONBORN, parse_race_family("dragonborn"));
    TEST_ASSERT_EQUAL_INT(RACE_GRAVE_TIEFLING, parse_race_kind(RACE_FAMILY_TIEFLING, "3"));
    TEST_ASSERT_EQUAL_INT(RACE_BLUE_DRAGONBORN, parse_race_kind(RACE_FAMILY_DRAGONBORN, "blue"));

    TEST_ASSERT_EQUAL_INT(RACE_HALF_ORC, parse_race_kind(RACE_FAMILY_HUMAN, "3"));
    TEST_ASSERT_EQUAL_INT(RACE_NONE, parse_race_kind(RACE_FAMILY_HUMAN, "4"));
    TEST_ASSERT_EQUAL_INT(RACE_NONE, parse_race_kind(RACE_FAMILY_HUMAN, "half"));
    TEST_ASSERT_EQUAL_INT(RACE_NONE, parse_race_kind(RACE_FAMILY_HUMAN, ""));
    TEST_ASSERT_EQUAL_INT(RACE_NONE, parse_race_kind(RACE_FAMILY_HUMAN, "hill"));
    TEST_ASSERT_EQUAL_INT(RACE_MOUNTAIN_DWARF, parse_race_kind(RACE_FAMILY_DWARF, "mountain"));

    TEST_ASSERT_EQUAL_INT(RACE_DEEP_HALFLING, parse_race("deep halfling"));
    TEST_ASSERT_EQUAL_INT(RACE_DROW, parse_race("drow"));
    TEST_ASSERT_EQUAL_INT(RACE_HIGH_ELF, parse_race_kind(RACE_FAMILY_ELF, "1"));
    TEST_ASSERT_EQUAL_INT(RACE_DROW, parse_race_kind(RACE_FAMILY_ELF, "3"));
    TEST_ASSERT_EQUAL_INT(RACE_NONE, parse_race("gnome"));

    TEST_ASSERT_EQUAL_INT(APPLY_CON, parse_human_score("3"));
    TEST_ASSERT_EQUAL_INT(APPLY_WIS, parse_human_score("wis"));
    TEST_ASSERT_EQUAL_INT(APPLY_NONE, parse_human_score("c"));
    TEST_ASSERT_EQUAL_INT(APPLY_NONE, parse_human_score("7"));
}

static void check_spell(int race, int spell, int level)
{
    become(race);
    TEST_ASSERT_EQUAL_INT_MESSAGE(level, race_spell_level(&ch, spell), race_name(race));
    GET_LEVEL(&ch) = level - 1;
    TEST_ASSERT_FALSE_MESSAGE(race_knows_spell(&ch, spell), race_name(race));
    GET_LEVEL(&ch) = level;
    TEST_ASSERT_TRUE_MESSAGE(race_knows_spell(&ch, spell), race_name(race));
}

void test_each_kind_learns_its_spells(void)
{
    check_spell(RACE_HALF_ELF, SPELL_DETECT_MAGIC, 5);
    check_spell(RACE_HALF_ELF, SPELL_INVISIBLE, 15);
    check_spell(RACE_HALF_ORC, SPELL_STRENGTH, 8);
    check_spell(RACE_HALF_ORC, SPELL_SENSE_LIFE, 20);
    check_spell(RACE_HILL_DWARF, SPELL_DETECT_POISON, 5);
    check_spell(RACE_HILL_DWARF, SPELL_REMOVE_POISON, 15);
    check_spell(RACE_MOUNTAIN_DWARF, SPELL_DETECT_INVIS, 5);
    check_spell(RACE_MOUNTAIN_DWARF, SPELL_STRENGTH, 12);
    check_spell(RACE_LIGHTFOOT_HALFLING, SPELL_INVISIBLE, 8);
    check_spell(RACE_LIGHTFOOT_HALFLING, SPELL_WORD_OF_RECALL, 15);
    check_spell(RACE_DEEP_HALFLING, SPELL_CREATE_FOOD, 5);
    check_spell(RACE_DEEP_HALFLING, SPELL_CURE_CRITIC, 15);
    check_spell(RACE_HIGH_ELF, SPELL_BLESS, 8);
    check_spell(RACE_HIGH_ELF, SPELL_WORD_OF_RECALL, 15);
    check_spell(RACE_WOOD_ELF, SPELL_CURE_LIGHT, 5);
    check_spell(RACE_WOOD_ELF, SPELL_WATERWALK, 15);
    check_spell(RACE_DROW, SPELL_FAERIE_FIRE, 2);
    check_spell(RACE_DROW, SPELL_DARKNESS, 8);
    check_spell(RACE_DROW, SPELL_INVISIBLE, 15);
    check_spell(RACE_INFERNAL_TIEFLING, SPELL_BURNING_HANDS, 8);
    check_spell(RACE_INFERNAL_TIEFLING, SPELL_DARKNESS, 15);
    check_spell(RACE_ABYSSAL_TIEFLING, SPELL_STRENGTH, 8);
    check_spell(RACE_ABYSSAL_TIEFLING, SPELL_POISON, 15);
    check_spell(RACE_GRAVE_TIEFLING, SPELL_CHILL_TOUCH, 5);
    check_spell(RACE_GRAVE_TIEFLING, SPELL_ENERGY_DRAIN, 18);
    check_spell(RACE_RED_DRAGONBORN, SPELL_BURNING_HANDS, 10);
    check_spell(RACE_BLUE_DRAGONBORN, SPELL_SHOCKING_GRASP, 10);
    check_spell(RACE_WHITE_DRAGONBORN, SPELL_CHILL_TOUCH, 10);
    check_spell(RACE_GREEN_DRAGONBORN, SPELL_POISON, 15);

    become(RACE_HUMAN);
    TEST_ASSERT_EQUAL_INT(0, race_spell(&ch, 0));
    become(RACE_NONE);
    TEST_ASSERT_EQUAL_INT(0, race_spell(&ch, 0));
    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
    become(RACE_DROW);
    TEST_ASSERT_FALSE(race_knows_spell(&ch, SPELL_FAERIE_FIRE));
}

void test_faerie_fire_penalty_grows_to_the_last_level(void)
{
    static const int first_level[] = { 2, 18, 34, 50 };
    int i;

    TEST_ASSERT_EQUAL_INT(2, faerie_fire_penalty(1));
    for (i = 0; i < 4; i++) {
        TEST_ASSERT_EQUAL_INT(i + 2, faerie_fire_penalty(first_level[i]));
        if (i)
            TEST_ASSERT_EQUAL_INT(i + 1, faerie_fire_penalty(first_level[i] - 1));
    }
    TEST_ASSERT_EQUAL_INT(5, faerie_fire_penalty(LVL_IMMORT - 1));
    TEST_ASSERT_EQUAL_INT(5, faerie_fire_penalty(LVL_IMPL));
}

/* A monster in the room with ch, for spells to land on. */
static struct char_data mob;

static void place_mob(void)
{
    extern struct player_special_data dummy_mob;

    memset(&mob, 0, sizeof(mob));
    SET_BIT_AR(MOB_FLAGS(&mob), MOB_ISNPC);
    mob.player_specials = &dummy_mob;
    GET_POS(&mob) = POS_STANDING;
    GET_LEVEL(&mob) = 5;
    GET_AC(&mob) = 200;
    GET_HIT(&mob) = GET_MAX_HIT(&mob) = 50;
    mob.next_in_room = &ch;
    rooms[0].people = &mob;
}

void test_faerie_fire_lowers_armor_and_does_not_add_up(void)
{
    place_mob();
    become(RACE_DROW);
    mag_affects(18, &ch, &mob, SPELL_FAERIE_FIRE, SAVING_WILL);
    TEST_ASSERT_TRUE(AFF_FLAGGED(&mob, AFF_OUTLINED));
    TEST_ASSERT_EQUAL_INT(170, GET_AC(&mob));
    TEST_ASSERT_EQUAL_PTR(&ch, FIGHTING(&mob));

    /* A weaker cast starts the time over and keeps the deeper penalty. */
    mob.affected->duration = 1;
    mag_affects(2, &ch, &mob, SPELL_FAERIE_FIRE, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(170, GET_AC(&mob));
    TEST_ASSERT_EQUAL_INT(2, mob.affected->duration);
    TEST_ASSERT_NULL(mob.affected->next);

    mag_affects(50, &ch, &mob, SPELL_FAERIE_FIRE, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(150, GET_AC(&mob));

    affect_from_char(&mob, SPELL_FAERIE_FIRE);
    TEST_ASSERT_EQUAL_INT(200, GET_AC(&mob));
    TEST_ASSERT_FALSE(AFF_FLAGGED(&mob, AFF_OUTLINED));
    stop_fighting(&mob);
}

void test_armor_mirrors_faerie_fire(void)
{
    int level;

    for (level = 1; level <= LVL_IMPL; level++) {
        place_mob();
        mag_affects(level, &ch, &mob, SPELL_ARMOR, SAVING_WILL);
        TEST_ASSERT_EQUAL_INT(200 + 10 * faerie_fire_penalty(level), GET_AC(&mob));
        mag_affects(level, &ch, &mob, SPELL_FAERIE_FIRE, SAVING_WILL);
        TEST_ASSERT_EQUAL_INT(200, GET_AC(&mob));
        affect_from_char(&mob, SPELL_FAERIE_FIRE);
        affect_from_char(&mob, SPELL_ARMOR);
        TEST_ASSERT_EQUAL_INT(200, GET_AC(&mob));
        if (FIGHTING(&mob))
            stop_fighting(&mob);
    }
}

void test_armor_keeps_the_better_bonus_and_does_not_add_up(void)
{
    place_mob();
    mag_affects(50, &ch, &mob, SPELL_ARMOR, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(250, GET_AC(&mob));

    /* A weaker cast adds time and takes nothing away. */
    mag_affects(1, &ch, &mob, SPELL_ARMOR, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(250, GET_AC(&mob));
    TEST_ASSERT_EQUAL_INT(48, mob.affected->duration);
    TEST_ASSERT_NULL(mob.affected->next);
    affect_from_char(&mob, SPELL_ARMOR);
    TEST_ASSERT_EQUAL_INT(200, GET_AC(&mob));

    /* A stronger one replaces a weaker one. */
    mag_affects(1, &ch, &mob, SPELL_ARMOR, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(220, GET_AC(&mob));
    mag_affects(18, &ch, &mob, SPELL_ARMOR, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(230, GET_AC(&mob));
    TEST_ASSERT_NULL(mob.affected->next);
    affect_from_char(&mob, SPELL_ARMOR);
    TEST_ASSERT_EQUAL_INT(200, GET_AC(&mob));
}

void test_mana_shields_cost_and_absorb(void)
{
    static const struct { int spell, level, mana, points; } cases[] = {
        { SPELL_LESSER_MANA_SHIELD, 5, 15, 15 }, { SPELL_LESSER_MANA_SHIELD, 50, 60, 60 },
        { SPELL_MANA_SHIELD, 20, 40, 60 }, { SPELL_MANA_SHIELD, 50, 70, 105 },
        { SPELL_GREATER_MANA_SHIELD, 35, 85, 170 }, { SPELL_GREATER_MANA_SHIELD, 50, 100, 200 },
        { SPELL_FIRE_SHIELD, 50, 60, 45 }, { SPELL_ICE_SHIELD, 50, 70, 45 },
        { SPELL_STORM_SHIELD, 50, 75, 45 }
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        TEST_ASSERT_EQUAL_INT(cases[i].mana, shield_mana(cases[i].spell, cases[i].level));
        mag_affects(cases[i].level, &ch, &ch, cases[i].spell, SAVING_WILL);
        TEST_ASSERT_EQUAL_INT(cases[i].points, shield_points(&ch));
        /* Each one replaced the last. */
        TEST_ASSERT_NULL(ch.affected->next);
        TEST_ASSERT_EQUAL_INT(8, ch.affected->duration);
    }
    affect_from_char(&ch, SPELL_STORM_SHIELD);
    TEST_ASSERT_EQUAL_INT(0, shield_points(&ch));
}

void test_shield_absorbs_until_it_is_used_up(void)
{
    mag_affects(5, &ch, &ch, SPELL_LESSER_MANA_SHIELD, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(0, shield_absorb(&ch, 10));
    TEST_ASSERT_EQUAL_INT(5, shield_points(&ch));

    /* What the shield cannot take gets through, and the shield is gone. */
    TEST_ASSERT_EQUAL_INT(7, shield_absorb(&ch, 12));
    TEST_ASSERT_NULL(ch.affected);

    /* A shield used up exactly is gone too. */
    mag_affects(5, &ch, &ch, SPELL_LESSER_MANA_SHIELD, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(0, shield_absorb(&ch, 15));
    TEST_ASSERT_NULL(ch.affected);

    /* Without one, all of it gets through, and healing scripts still heal. */
    TEST_ASSERT_EQUAL_INT(15, shield_absorb(&ch, 15));
    mag_affects(5, &ch, &ch, SPELL_LESSER_MANA_SHIELD, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(-5, shield_absorb(&ch, -5));
    TEST_ASSERT_EQUAL_INT(15, shield_points(&ch));
    affect_from_char(&ch, SPELL_LESSER_MANA_SHIELD);
}

void test_elemental_shield_outlasts_its_hit_points(void)
{
    mag_affects(50, &ch, &ch, SPELL_FIRE_SHIELD, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(5, shield_absorb(&ch, 50));
    TEST_ASSERT_NOT_NULL(shield_affect(&ch));
    TEST_ASSERT_EQUAL_INT(0, shield_points(&ch));
    TEST_ASSERT_EQUAL_INT(7, shield_absorb(&ch, 7));
    affect_from_char(&ch, SPELL_FIRE_SHIELD);
}

void test_spirit_guardians_and_sanctuary_end_each_other(void)
{
    GET_LEVEL(&ch) = 40;
    mag_affects(50, &ch, &ch, SPELL_SANCTUARY, SAVING_WILL);
    mag_affects(50, &ch, &ch, SPELL_SPIRIT_GUARDIANS, SAVING_WILL);
    TEST_ASSERT_FALSE(AFF_FLAGGED(&ch, AFF_SANCTUARY));
    TEST_ASSERT_TRUE(affected_by_spell(&ch, SPELL_SPIRIT_GUARDIANS));

    mag_affects(50, &ch, &ch, SPELL_SANCTUARY, SAVING_WILL);
    TEST_ASSERT_TRUE(AFF_FLAGGED(&ch, AFF_SANCTUARY));
    TEST_ASSERT_FALSE(affected_by_spell(&ch, SPELL_SPIRIT_GUARDIANS));
    affect_from_char(&ch, SPELL_SANCTUARY);

    /* A sanctuary from an item keeps the guardians away. */
    SET_BIT_AR(AFF_FLAGS(&ch), AFF_SANCTUARY);
    mag_affects(50, &ch, &ch, SPELL_SPIRIT_GUARDIANS, SAVING_WILL);
    TEST_ASSERT_FALSE(affected_by_spell(&ch, SPELL_SPIRIT_GUARDIANS));
    REMOVE_BIT_AR(AFF_FLAGS(&ch), AFF_SANCTUARY);
}

void test_spirit_guardians_stay_beside_a_sanctuary_from_level_41(void)
{
    GET_LEVEL(&ch) = 41;
    mag_affects(41, &ch, &ch, SPELL_GREATER_SANCTUARY, SAVING_WILL);
    mag_affects(41, &ch, &ch, SPELL_SPIRIT_GUARDIANS, SAVING_WILL);
    TEST_ASSERT_TRUE(affected_by_spell(&ch, SPELL_GREATER_SANCTUARY));
    TEST_ASSERT_TRUE(affected_by_spell(&ch, SPELL_SPIRIT_GUARDIANS));

    affect_from_char(&ch, SPELL_GREATER_SANCTUARY);
    mag_affects(41, &ch, &ch, SPELL_SANCTUARY, SAVING_WILL);
    TEST_ASSERT_TRUE(affected_by_spell(&ch, SPELL_SPIRIT_GUARDIANS));
    affect_from_char(&ch, SPELL_SANCTUARY);
    affect_from_char(&ch, SPELL_SPIRIT_GUARDIANS);
}

void test_greater_sanctuary_replaces_the_normal_one(void)
{
    GET_LEVEL(&ch) = 40;
    mag_affects(50, &ch, &ch, SPELL_SANCTUARY, SAVING_WILL);
    mag_affects(50, &ch, &ch, SPELL_GREATER_SANCTUARY, SAVING_WILL);
    TEST_ASSERT_FALSE(affected_by_spell(&ch, SPELL_SANCTUARY));
    TEST_ASSERT_TRUE(affected_by_spell(&ch, SPELL_GREATER_SANCTUARY));
    TEST_ASSERT_TRUE(AFF_FLAGGED(&ch, AFF_SANCTUARY));

    /* The normal one has nothing to add. */
    mag_affects(50, &ch, &ch, SPELL_SANCTUARY, SAVING_WILL);
    TEST_ASSERT_FALSE(affected_by_spell(&ch, SPELL_SANCTUARY));

    mag_affects(50, &ch, &ch, SPELL_SPIRIT_GUARDIANS, SAVING_WILL);
    TEST_ASSERT_FALSE(affected_by_spell(&ch, SPELL_GREATER_SANCTUARY));
    TEST_ASSERT_FALSE(AFF_FLAGGED(&ch, AFF_SANCTUARY));
    mag_affects(50, &ch, &ch, SPELL_GREATER_SANCTUARY, SAVING_WILL);
    TEST_ASSERT_FALSE(affected_by_spell(&ch, SPELL_SPIRIT_GUARDIANS));
    affect_from_char(&ch, SPELL_GREATER_SANCTUARY);
}

void test_protection_from_elements_halves_three_types(void)
{
    int type;

    mag_affects(50, &ch, &ch, SPELL_PROT_FROM_ELEMENTS, SAVING_WILL);
    for (type = DAMAGE_NONE; type < NUM_DAMAGE_TYPES; type++) {
        bool halved = type == DAMAGE_FIRE || type == DAMAGE_COLD || type == DAMAGE_LIGHTNING;

        TEST_ASSERT_EQUAL_INT(halved ? 10 : 20, resisted_damage(&ch, 20, type));
    }

    /* A race that resists fire too still takes half, not a quarter. */
    GET_RACE(&ch) = RACE_RED_DRAGONBORN;
    TEST_ASSERT_EQUAL_INT(10, resisted_damage(&ch, 20, DAMAGE_FIRE));
    GET_RACE(&ch) = RACE_NONE;
    affect_from_char(&ch, SPELL_PROT_FROM_ELEMENTS);
    TEST_ASSERT_EQUAL_INT(20, resisted_damage(&ch, 20, DAMAGE_COLD));
}

void test_only_one_armor_spell_at_a_time(void)
{
    int base = GET_AC(&ch);

    /* A better armor spell replaces a weaker one. */
    mag_affects(33, &ch, &ch, SPELL_ARMOR, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(base + 30, GET_AC(&ch));
    mag_affects(33, &ch, &ch, SPELL_MAGIC_ARMOR, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(base + 50, GET_AC(&ch));
    TEST_ASSERT_NULL(ch.affected->next);
    mag_affects(33, &ch, &ch, SPELL_ARCANE_ARMOR, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(base + 100, GET_AC(&ch));
    TEST_ASSERT_NULL(ch.affected->next);

    /* A weaker one does nothing. */
    mag_affects(33, &ch, &ch, SPELL_MAGIC_ARMOR, SAVING_WILL);
    mag_affects(50, &ch, &ch, SPELL_ARMOR, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(base + 100, GET_AC(&ch));
    TEST_ASSERT_NULL(ch.affected->next);
    TEST_ASSERT_EQUAL_INT(24, ch.affected->duration);

    /* Casting the same one again only adds time. */
    mag_affects(33, &ch, &ch, SPELL_ARCANE_ARMOR, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(base + 100, GET_AC(&ch));
    TEST_ASSERT_EQUAL_INT(48, ch.affected->duration);
    TEST_ASSERT_NULL(ch.affected->next);

    /* A mana shield is not an armor spell. */
    mag_affects(35, &ch, &ch, SPELL_GREATER_MANA_SHIELD, SAVING_WILL);
    TEST_ASSERT_TRUE(affected_by_spell(&ch, SPELL_ARCANE_ARMOR));
    TEST_ASSERT_EQUAL_INT(170, shield_points(&ch));
    affect_from_char(&ch, SPELL_GREATER_MANA_SHIELD);
    affect_from_char(&ch, SPELL_ARCANE_ARMOR);
    TEST_ASSERT_EQUAL_INT(base, GET_AC(&ch));
}

void test_magic_armor_protects_only_the_caster(void)
{
    place_mob();
    mag_affects(33, &ch, &mob, SPELL_MAGIC_ARMOR, SAVING_WILL);
    mag_affects(33, &ch, &mob, SPELL_ARCANE_ARMOR, SAVING_WILL);
    TEST_ASSERT_NULL(mob.affected);
    TEST_ASSERT_NULL(ch.affected);
}

void test_shield_protects_only_the_caster(void)
{
    place_mob();
    mag_affects(5, &ch, &mob, SPELL_LESSER_MANA_SHIELD, SAVING_WILL);
    TEST_ASSERT_NULL(mob.affected);
    TEST_ASSERT_NULL(ch.affected);
}

void test_strength_does_not_add_up(void)
{
    place_mob();
    mob.real_abils.str = mob.aff_abils.str = 12;
    mag_affects(10, &ch, &mob, SPELL_STRENGTH, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(13, GET_STR(&mob));

    /* A second cast only starts the time over. */
    mob.affected->duration = 1;
    mag_affects(10, &ch, &mob, SPELL_STRENGTH, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(13, GET_STR(&mob));
    TEST_ASSERT_EQUAL_INT(GET_LEVEL(&ch) / 2 + 4, mob.affected->duration);
    TEST_ASSERT_NULL(mob.affected->next);

    /* A stronger one replaces it, and a weaker one takes nothing away. */
    mag_affects(19, &ch, &mob, SPELL_STRENGTH, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(14, GET_STR(&mob));
    mob.affected->duration = 90;
    mag_affects(10, &ch, &mob, SPELL_STRENGTH, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(14, GET_STR(&mob));
    TEST_ASSERT_EQUAL_INT(90, mob.affected->duration);

    affect_from_char(&mob, SPELL_STRENGTH);
    TEST_ASSERT_EQUAL_INT(12, GET_STR(&mob));
}

static bool sees(struct char_data *who, struct char_data *whom)
{
    return CAN_SEE(who, whom);
}

void test_faerie_fire_shows_the_target(void)
{
    place_mob();
    become(RACE_HUMAN);
    mag_affects(10, &mob, &mob, SPELL_INVISIBLE, SAVING_WILL);
    SET_BIT_AR(AFF_FLAGS(&mob), AFF_HIDE);
    TEST_ASSERT_FALSE(sees(&ch, &mob));

    mag_affects(10, &ch, &mob, SPELL_FAERIE_FIRE, SAVING_WILL);
    TEST_ASSERT_FALSE(AFF_FLAGGED(&mob, AFF_INVISIBLE));
    TEST_ASSERT_FALSE(AFF_FLAGGED(&mob, AFF_HIDE));
    TEST_ASSERT_TRUE(sees(&ch, &mob));

    /* Invisibility does not take hold while the light lasts. */
    mag_affects(10, &mob, &mob, SPELL_INVISIBLE, SAVING_WILL);
    TEST_ASSERT_FALSE(AFF_FLAGGED(&mob, AFF_INVISIBLE));
    SET_BIT_AR(AFF_FLAGS(&mob), AFF_INVISIBLE); /* as from gear */
    TEST_ASSERT_TRUE(sees(&ch, &mob));

    /* Darkness does not cover it, but blindness still beats it. */
    SET_BIT_AR(rooms[0].room_flags, ROOM_DARK);
    TEST_ASSERT_TRUE(sees(&ch, &mob));
    TEST_ASSERT_FALSE(sees(&mob, &ch));
    SET_BIT_AR(AFF_FLAGS(&ch), AFF_BLIND);
    TEST_ASSERT_FALSE(sees(&ch, &mob));
    stop_fighting(&mob);
    affect_from_char(&mob, SPELL_FAERIE_FIRE);
}

void test_faerie_fire_obeys_the_player_killing_rule(void)
{
    struct player_special_data other_specials;
    struct char_data other;
    int saved = CONFIG_PK_SETTING;

    memset(&other, 0, sizeof(other));
    memset(&other_specials, 0, sizeof(other_specials));
    other.player_specials = &other_specials;
    GET_POS(&other) = POS_STANDING;
    CONFIG_PK_SETTING = CONFIG_PK_OFF;
    mag_affects(10, &ch, &other, SPELL_FAERIE_FIRE, SAVING_WILL);
    CONFIG_PK_SETTING = saved;
    TEST_ASSERT_NULL(other.affected);
}

static void check_resistance(int race, int resisted)
{
    int type;

    GET_RACE(&ch) = race;
    for (type = DAMAGE_NONE; type < NUM_DAMAGE_TYPES; type++)
        TEST_ASSERT_EQUAL_INT_MESSAGE(type != DAMAGE_NONE && type == resisted,
            race_resists(&ch, type), race_name(race));
}

void test_resistances(void)
{
    int race;

    for (race = RACE_NONE; race <= RACE_DROW; race++)
        check_resistance(race, DAMAGE_NONE);
    check_resistance(RACE_INFERNAL_TIEFLING, DAMAGE_FIRE);
    check_resistance(RACE_ABYSSAL_TIEFLING, DAMAGE_POISON);
    check_resistance(RACE_GRAVE_TIEFLING, DAMAGE_DEATH);
    check_resistance(RACE_RED_DRAGONBORN, DAMAGE_FIRE);
    check_resistance(RACE_BLUE_DRAGONBORN, DAMAGE_LIGHTNING);
    check_resistance(RACE_WHITE_DRAGONBORN, DAMAGE_COLD);
    check_resistance(RACE_GREEN_DRAGONBORN, DAMAGE_POISON);
}

/* A dragonborn breathes the element they resist, and a dragonsouled the one that
 * does nothing to them. */
void test_breath_weapons(void)
{
    int race;

    for (race = RACE_NONE; race < NUM_RACES; race++) {
        GET_RACE(&ch) = race;
        TEST_ASSERT_EQUAL_INT_MESSAGE(race_family(race) == RACE_FAMILY_DRAGONBORN || race == RACE_DRAGONSOULED,
            race_breath(&ch) != 0, race_name(race));
        if (race_breath(&ch))
            TEST_ASSERT_TRUE_MESSAGE(race_resists(&ch, spell_damage_type(race_breath(&ch))) ||
                race_is_immune(&ch, spell_damage_type(race_breath(&ch))), race_name(race));
    }
    TEST_ASSERT_EQUAL_INT(SAVING_REFLEX, spell_save_type(SPELL_FIRE_BREATH));
    TEST_ASSERT_EQUAL_INT(SAVING_REFLEX, spell_save_type(SPELL_LIGHTNING_BREATH));
    TEST_ASSERT_EQUAL_INT(SAVING_FORT, spell_save_type(SPELL_FROST_BREATH));
    TEST_ASSERT_EQUAL_INT(SAVING_FORT, spell_save_type(SPELL_POISON_BREATH));

    TEST_ASSERT_EQUAL_INT(2, breath_dice(1));
    TEST_ASSERT_EQUAL_INT(2, breath_dice(4));
    TEST_ASSERT_EQUAL_INT(3, breath_dice(5));
    TEST_ASSERT_EQUAL_INT(8, breath_dice(30));

    GET_RACE(&ch) = RACE_RED_DRAGONBORN;
    TEST_ASSERT_EQUAL_INT(0, breath_wait(&ch));
    GET_LAST_BREATH(&ch) = time(0) - 20;
    TEST_ASSERT_INT_WITHIN(1, 100, breath_wait(&ch));
    GET_LAST_BREATH(&ch) = time(0) - BREATH_WAIT;
    TEST_ASSERT_EQUAL_INT(0, breath_wait(&ch));
}

static void test_item_regeneration_adds_to_each_tick(void)
{
    int hit = hit_gain(&ch), mana = mana_gain(&ch);

    ch.points.bonuses[APPLY_HIT_REGEN - FIRST_BONUS_APPLY] = 8;
    ch.points.bonuses[APPLY_MANA_REGEN - FIRST_BONUS_APPLY] = 30; /* above the limit */
    TEST_ASSERT_EQUAL_INT(hit + 8, hit_gain(&ch));
    TEST_ASSERT_EQUAL_INT(mana + 20, mana_gain(&ch));
}

static void test_hungry_items_halve_healing(void)
{
    struct obj_data one, two;
    int hit = hit_gain(&ch), mana = mana_gain(&ch);

    memset(&one, 0, sizeof(one));
    SET_BIT_AR(GET_OBJ_EXTRA(&one), ITEM_HUNGRY);
    two = one;
    GET_EQ(&ch, WEAR_HEAD) = &one;
    TEST_ASSERT_EQUAL_INT(hit / 2, hit_gain(&ch));
    GET_EQ(&ch, WEAR_WIELD) = &two;
    TEST_ASSERT_EQUAL_INT(hit / 2, hit_gain(&ch));
    TEST_ASSERT_EQUAL_INT(mana, mana_gain(&ch));
    GET_EQ(&ch, WEAR_HEAD) = GET_EQ(&ch, WEAR_WIELD) = NULL;
}

/* 5% of the maximum comes back each game hour, on top of what everyone gets. */
static void test_a_share_of_hit_points_and_mana_comes_back(void)
{
    int hit, mana;

    GET_COND(&ch, HUNGER) = GET_COND(&ch, THIRST) = 24;
    GET_MAX_HIT(&ch) = GET_MAX_MANA(&ch) = 0;
    hit = hit_gain(&ch);
    mana = mana_gain(&ch);
    GET_MAX_HIT(&ch) = 1000;
    GET_MAX_MANA(&ch) = 600;
    TEST_ASSERT_EQUAL_INT(hit + 50, hit_gain(&ch));
    TEST_ASSERT_EQUAL_INT(mana + 30, mana_gain(&ch));
}

void test_vampires_suffer_in_daylight(void)
{
    int night_attack, night_save;

    GET_RACE(&ch) = RACE_VAMPIRE;
    night_attack = attack_bonus(&ch);
    night_save = race_save_bonus(&ch, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(10, race_blood_percent(&ch));
    weather_info.sunlight = SUN_LIGHT;
    TEST_ASSERT_EQUAL_INT(night_attack - 2, attack_bonus(&ch));
    TEST_ASSERT_EQUAL_INT(night_save - 2, race_save_bonus(&ch, SAVING_WILL));
    TEST_ASSERT_EQUAL_INT(0, race_blood_percent(&ch));
    SET_BIT_AR(rooms[0].room_flags, ROOM_INDOORS);
    TEST_ASSERT_EQUAL_INT(night_attack, attack_bonus(&ch));
    TEST_ASSERT_EQUAL_INT(10, race_blood_percent(&ch));
}

void test_vampires_need_no_food_and_fear_no_poison(void)
{
    GET_RACE(&ch) = RACE_VAMPIRE;
    GET_COND(&ch, HUNGER) = GET_COND(&ch, THIRST) = 24;
    gain_condition(&ch, HUNGER, -1);
    gain_condition(&ch, THIRST, -1);
    TEST_ASSERT_EQUAL_INT(24, GET_COND(&ch, HUNGER));
    TEST_ASSERT_EQUAL_INT(23, GET_COND(&ch, THIRST));
    TEST_ASSERT_TRUE(race_is_immune(&ch, DAMAGE_POISON));
    TEST_ASSERT_TRUE(race_needs_no_food(&ch));
    TEST_ASSERT_FALSE(race_needs_no_drink(&ch));
    GET_RACE(&ch) = RACE_UNBOUND;
    TEST_ASSERT_FALSE(race_is_immune(&ch, DAMAGE_POISON));
    TEST_ASSERT_FALSE(race_needs_no_food(&ch));
}

void test_the_unbound_cannot_be_held(void)
{
    GET_RACE(&ch) = RACE_UNBOUND;
    TEST_ASSERT_TRUE(race_is_unbound(&ch));
    TEST_ASSERT_TRUE(race_resists_sleep(&ch));
    TEST_ASSERT_EQUAL_INT(1, race_save_bonus(&ch, SAVING_FORT));
    TEST_ASSERT_EQUAL_INT(1, race_save_bonus(&ch, SAVING_REFLEX));
    TEST_ASSERT_EQUAL_INT(1, race_save_bonus(&ch, SAVING_WILL));
    /* Protective spells last half as long, but at least an hour. */
    TEST_ASSERT_EQUAL_INT(12, race_spell_hours(&ch, 24));
    TEST_ASSERT_EQUAL_INT(1, race_spell_hours(&ch, 1));
    GET_RACE(&ch) = RACE_HIGH_ELF;
    TEST_ASSERT_FALSE(race_is_unbound(&ch));
    TEST_ASSERT_EQUAL_INT(24, race_spell_hours(&ch, 24));
}

/* A new character can't pick the races of those who remort. */
void test_remort_races_are_not_on_the_menus(void)
{
    TEST_ASSERT_EQUAL_INT(RACE_CHOICE_NONE, parse_race_family("vampire"));
    TEST_ASSERT_EQUAL_INT(RACE_CHOICE_NONE, parse_race_family("unbound"));
    TEST_ASSERT_EQUAL_INT(RACE_CHOICE_NONE, parse_race_family("revenant"));
    TEST_ASSERT_EQUAL_INT(RACE_CHOICE_NONE, parse_race_family("aasimar"));
}

void test_those_who_remorted_gain_less_experience(void)
{
    int saved = CONFIG_MAX_EXP_GAIN;

    CONFIG_MAX_EXP_GAIN = 1000000;
    GET_RACE(&ch) = RACE_VAMPIRE;
    TEST_ASSERT_EQUAL_INT(1000, calculate_exp_gain(&ch, 1000));
    GET_REMORTS(&ch) = 1;
    TEST_ASSERT_EQUAL_INT(900, calculate_exp_gain(&ch, 1000));
    TEST_ASSERT_EQUAL_INT(1, calculate_exp_gain(&ch, 1));
    /* The same after another remort. */
    GET_REMORTS(&ch) = 3;
    TEST_ASSERT_EQUAL_INT(900, calculate_exp_gain(&ch, 1000));
    CONFIG_MAX_EXP_GAIN = saved;
}

/* Stands in for the one in darklight.c, which test_quest.c covers. */
int yielded_gain(struct char_data *victim, int gain)
{
    return IS_YIELDED(victim) ? gain / 2 : gain;
}

/* The price for what a kill gives them. */
void test_the_yielded_recover_half_as_fast(void)
{
    int hit, mana;

    GET_MAX_HIT(&ch) = GET_MAX_MANA(&ch) = 400;
    GET_COND(&ch, HUNGER) = GET_COND(&ch, THIRST) = 24;
    hit = hit_gain(&ch);
    mana = mana_gain(&ch);
    TEST_ASSERT_TRUE(hit > 1 && mana > 1);
    GET_PATH(&ch) = PATH_YIELDED;
    TEST_ASSERT_EQUAL_INT(hit / 2, hit_gain(&ch));
    TEST_ASSERT_EQUAL_INT(mana / 2, mana_gain(&ch));
    GET_PATH(&ch) = PATH_ASCENDED;
    TEST_ASSERT_EQUAL_INT(hit, hit_gain(&ch));
}

void test_a_dragonsouled_follows_the_blood_they_were_born_with(void)
{
    GET_RACE(&ch) = RACE_DRAGONSOULED;
    GET_REMORTS(&ch) = 1;
    GET_FIRST_RACE(&ch) = RACE_WHITE_DRAGONBORN;
    GET_LEVEL(&ch) = 25;
    TEST_ASSERT_EQUAL_INT(SPELL_FROST_BREATH, race_breath(&ch));
    TEST_ASSERT_EQUAL_INT(breath_dice(25) + 2, race_breath_dice(&ch));
    TEST_ASSERT_TRUE(race_knows_spell(&ch, SPELL_CHILL_TOUCH));
    TEST_ASSERT_TRUE(race_knows_spell(&ch, SPELL_FLY));
    TEST_ASSERT_FALSE(race_knows_spell(&ch, SPELL_BURNING_HANDS));
    TEST_ASSERT_EQUAL_INT(0, resisted_damage(&ch, 100, DAMAGE_COLD));
    TEST_ASSERT_EQUAL_INT(125, resisted_damage(&ch, 100, DAMAGE_FIRE));
    TEST_ASSERT_EQUAL_INT(100, resisted_damage(&ch, 100, DAMAGE_POISON));
    GET_FIRST_RACE(&ch) = RACE_GREEN_DRAGONBORN;
    TEST_ASSERT_TRUE(race_is_immune(&ch, DAMAGE_POISON));
    TEST_ASSERT_EQUAL_INT(SPELL_POISON_BREATH, race_breath(&ch));
    /* The second score is a choice. */
    GET_HUMAN_SCORE(&ch) = APPLY_INT;
    TEST_ASSERT_EQUAL_INT(2, race_score_bonus(&ch, APPLY_INT));
    TEST_ASSERT_EQUAL_INT(2, race_score_bonus(&ch, APPLY_CON));
    TEST_ASSERT_EQUAL_INT(0, race_score_bonus(&ch, APPLY_STR));
    TEST_ASSERT_FALSE(needs_human_score(&ch));
}

void test_the_wounds_of_a_half_troll_close_until_fire_touches_them(void)
{
    struct char_data foe;
    int i;

    memset(&foe, 0, sizeof(foe));
    GET_RACE(&ch) = RACE_HALF_TROLL;
    for (i = 0; i < 9; i++)
        TEST_ASSERT_FALSE(race_closes_wounds(&ch));    /* Not outside a fight. */
    FIGHTING(&ch) = &foe;
    TEST_ASSERT_FALSE(race_closes_wounds(&ch));
    TEST_ASSERT_FALSE(race_closes_wounds(&ch));
    TEST_ASSERT_TRUE(race_closes_wounds(&ch));
    TEST_ASSERT_FALSE(race_closes_wounds(&ch));

    TEST_ASSERT_EQUAL_INT(125, resisted_damage(&ch, 100, DAMAGE_FIRE));
    for (i = 0; i < SEARED_ROUNDS + 1 + TROLL_ROUNDS - 1; i++)
        TEST_ASSERT_FALSE(race_closes_wounds(&ch));
    TEST_ASSERT_TRUE(race_closes_wounds(&ch));
    FIGHTING(&ch) = NULL;
}

void test_what_the_wrought_are_made_of(void)
{
    int race;

    for (race = RACE_IRONWROUGHT; race <= RACE_GLASSWROUGHT; race++) {
        GET_RACE(&ch) = race;
        TEST_ASSERT_TRUE(race_is_immune(&ch, DAMAGE_POISON));
        TEST_ASSERT_TRUE(race_resists_sleep(&ch));
        TEST_ASSERT_TRUE(race_needs_no_food(&ch) && race_needs_no_drink(&ch));
        TEST_ASSERT_EQUAL_INT(75, race_healing(&ch, 100));
        TEST_ASSERT_EQUAL_INT(125, resisted_damage(&ch, 100, DAMAGE_LIGHTNING));
        TEST_ASSERT_EQUAL_INT(race == RACE_IRONWROUGHT ? 0 : 80, race_bash_chance(&ch, 80));
        TEST_ASSERT_EQUAL_INT(race == RACE_IRONWROUGHT, race_armor_bonus(&ch));
        TEST_ASSERT_EQUAL_INT(race == RACE_BONEWROUGHT ? 10 : 0, race_skill_bonus(&ch, SKILL_HIDE));
        TEST_ASSERT_EQUAL_INT(race == RACE_GLASSWROUGHT ? 45 : 50, race_mana_cost(&ch, 50));
        TEST_ASSERT_EQUAL_INT(race == RACE_GLASSWROUGHT ? 11 : 10, race_level_mana(&ch, 10));
        TEST_ASSERT_EQUAL_INT(race == RACE_BONEWROUGHT, race_lets_blow_through(&ch));
        TEST_ASSERT_FALSE(race_lets_blow_through(&ch));
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_each_kind_changes_its_scores);
    RUN_TEST(test_human_raises_the_score_they_choose);
    RUN_TEST(test_racial_part_is_not_stored_or_added_twice);
    RUN_TEST(test_scores_stop_at_25_without_gear);
    RUN_TEST(test_gear_takes_scores_up_to_40);
    RUN_TEST(test_old_strength_percentages);
    RUN_TEST(test_gear_changes_nothing_at_a_new_level);
    RUN_TEST(test_casting_score_adds_mana_each_level);
    RUN_TEST(test_a_stat_point_every_four_levels);
    RUN_TEST(test_penalty_stops_at_three);
    RUN_TEST(test_monsters_have_no_race);
    RUN_TEST(test_save_bonuses);
    RUN_TEST(test_experience_bonus);
    RUN_TEST(test_seeing_in_the_dark);
    RUN_TEST(test_blindness_beats_racial_sight);
    RUN_TEST(test_drow_are_weaker_in_daylight);
    RUN_TEST(test_daylight_leaves_other_elves_alone);
    RUN_TEST(test_high_elf_mana);
    RUN_TEST(test_wood_elf_movement);
    RUN_TEST(test_mountain_dwarf_armor);
    RUN_TEST(test_small_traits);
    RUN_TEST(test_hill_dwarf_hit_points_each_level);
    RUN_TEST(test_human_practices_every_third_level);
    RUN_TEST(test_last_stand);
    RUN_TEST(test_a_revenant_gets_up_with_a_quarter_of_their_health);
    RUN_TEST(test_healing_does_less_for_a_revenant);
    RUN_TEST(test_an_aasimar_glows);
    RUN_TEST(test_half_elves_resist_sleep_spells);
    RUN_TEST(test_menu_answers);
    RUN_TEST(test_resistances);
    RUN_TEST(test_breath_weapons);
    RUN_TEST(test_each_kind_learns_its_spells);
    RUN_TEST(test_faerie_fire_penalty_grows_to_the_last_level);
    RUN_TEST(test_faerie_fire_lowers_armor_and_does_not_add_up);
    RUN_TEST(test_armor_mirrors_faerie_fire);
    RUN_TEST(test_armor_keeps_the_better_bonus_and_does_not_add_up);
    RUN_TEST(test_faerie_fire_shows_the_target);
    RUN_TEST(test_mana_shields_cost_and_absorb);
    RUN_TEST(test_shield_absorbs_until_it_is_used_up);
    RUN_TEST(test_elemental_shield_outlasts_its_hit_points);
    RUN_TEST(test_spirit_guardians_and_sanctuary_end_each_other);
    RUN_TEST(test_spirit_guardians_stay_beside_a_sanctuary_from_level_41);
    RUN_TEST(test_greater_sanctuary_replaces_the_normal_one);
    RUN_TEST(test_protection_from_elements_halves_three_types);
    RUN_TEST(test_only_one_armor_spell_at_a_time);
    RUN_TEST(test_magic_armor_protects_only_the_caster);
    RUN_TEST(test_shield_protects_only_the_caster);
    RUN_TEST(test_strength_does_not_add_up);
    RUN_TEST(test_faerie_fire_obeys_the_player_killing_rule);
    RUN_TEST(test_item_regeneration_adds_to_each_tick);
    RUN_TEST(test_hungry_items_halve_healing);
    RUN_TEST(test_a_share_of_hit_points_and_mana_comes_back);

    RUN_TEST(test_vampires_suffer_in_daylight);
    RUN_TEST(test_vampires_need_no_food_and_fear_no_poison);
    RUN_TEST(test_the_unbound_cannot_be_held);
    RUN_TEST(test_remort_races_are_not_on_the_menus);
    RUN_TEST(test_those_who_remorted_gain_less_experience);
    RUN_TEST(test_the_yielded_recover_half_as_fast);
    RUN_TEST(test_a_dragonsouled_follows_the_blood_they_were_born_with);
    RUN_TEST(test_the_wounds_of_a_half_troll_close_until_fire_touches_them);
    RUN_TEST(test_what_the_wrought_are_made_of);
    return UNITY_END();
}

/**
 * @file test_feats.c
 * Unit tests for the rules in src/race.c, src/feats.c and src/psionics.c.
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
#include "psionics.h"
#include "race.h"

extern FILE *logfile;

static struct char_data ch;
static struct player_special_data player;
static char why[256];

static void set_abilities(int score)
{
  int i;

  for (i = 0; i < NUM_ABILITIES; i++)
    *ability_score(&ch.real_abils, i) = score;
  ch.aff_abils = ch.real_abils;
}

static void become(int chclass, int level, int race)
{
  GET_CLASS(&ch) = chclass;
  GET_LEVEL(&ch) = level;
  GET_RACE(&ch) = race;
}

void setUp(void)
{
  logfile = stderr;
  memset(&ch, 0, sizeof(ch));
  memset(&player, 0, sizeof(player));
  ch.player_specials = &player;
  GET_SIZE(&ch) = SIZE_MEDIUM;
  set_abilities(10);
  become(CLASS_WARRIOR, 1, RACE_ELF);
}

void tearDown(void) { logfile = NULL; }

/* ----- races ----- */

static void test_every_race_has_its_own_letter_and_name(void)
{
  char letter[2] = "";
  int i;

  for (i = 0; i < NUM_RACES; i++) {
    letter[0] = race_table[i].letter;
    TEST_ASSERT_EQUAL_INT(i, parse_race(letter));
    TEST_ASSERT_EQUAL_INT(i, parse_race(race_table[i].name));
  }
  TEST_ASSERT_EQUAL_INT(RACE_UNDEFINED, parse_race(""));
  TEST_ASSERT_EQUAL_INT(RACE_UNDEFINED, parse_race("x"));
  TEST_ASSERT_EQUAL_INT(RACE_UNDEFINED, parse_race("orcish"));
}

static void test_changing_race_moves_the_adjustments(void)
{
  set_race(&ch, RACE_HUMAN);
  set_abilities(12);

  set_race(&ch, RACE_HALF_ORC);
  TEST_ASSERT_EQUAL_INT(14, ch.real_abils.str);
  TEST_ASSERT_EQUAL_INT(10, ch.real_abils.intel);
  TEST_ASSERT_EQUAL_INT(10, ch.real_abils.cha);

  set_race(&ch, RACE_HALFLING);
  TEST_ASSERT_EQUAL_INT(10, ch.real_abils.str);
  TEST_ASSERT_EQUAL_INT(14, ch.real_abils.dex);
  TEST_ASSERT_EQUAL_INT(12, ch.real_abils.intel);
  TEST_ASSERT_EQUAL_INT(SIZE_SMALL, GET_SIZE(&ch));

  set_race(&ch, RACE_HUMAN);
  TEST_ASSERT_EQUAL_INT(12, ch.real_abils.str);
  TEST_ASSERT_EQUAL_INT(12, ch.real_abils.dex);
  TEST_ASSERT_EQUAL_INT(SIZE_MEDIUM, GET_SIZE(&ch));
}

static void test_racial_saves_and_sleep(void)
{
  GET_RACE(&ch) = RACE_DWARF;
  TEST_ASSERT_EQUAL_INT(0, race_save_bonus(&ch, SAVE_FORT, 0));
  TEST_ASSERT_EQUAL_INT(2, race_save_bonus(&ch, SAVE_FORT, SPELL_POISON));
  TEST_ASSERT_FALSE(race_resists_sleep(&ch));
  GET_RACE(&ch) = RACE_HALFLING;
  TEST_ASSERT_EQUAL_INT(1, race_save_bonus(&ch, SAVE_REF, 0));
  GET_RACE(&ch) = RACE_HALF_ELF;
  TEST_ASSERT_TRUE(race_resists_sleep(&ch));
}

static void test_new_players_are_offered_seven_races(void)
{
  char first[MAX_STRING_LENGTH], again[MAX_STRING_LENGTH];
  int i;

  race_menu(first, sizeof(first), FALSE);
  race_menu(again, sizeof(again), TRUE);
  for (i = 0; i < NUM_RACES; i++) {
    TEST_ASSERT_EQUAL_INT(i > RACE_HALFLING, is_remort_race(i));
    TEST_ASSERT_EQUAL_INT(i <= RACE_HALFLING, strstr(first, race_table[i].name) != NULL);
    TEST_ASSERT_NOT_NULL(strstr(again, race_table[i].name));
    /* Each fits on a line of the menu. */
    TEST_ASSERT_LESS_OR_EQUAL_INT(79 - 18, strlen(race_table[i].summary));
  }
  TEST_ASSERT_FALSE(is_remort_race(RACE_UNDEFINED));
  TEST_ASSERT_FALSE(is_remort_race(NUM_RACES));
}

static void test_races_and_energy(void)
{
  become(CLASS_MONK, 1, RACE_AASIMAR);
  TEST_ASSERT_EQUAL_INT(15, race_energy_damage(&ch, 20, SPELL_LIGHTNING_BOLT));
  TEST_ASSERT_EQUAL_INT(0, race_energy_damage(&ch, 3, SPELL_CHILL_TOUCH));
  TEST_ASSERT_EQUAL_INT(20, race_energy_damage(&ch, 20, SPELL_FIREBALL));
  GET_LEVEL(&ch) = 25;
  TEST_ASSERT_EQUAL_INT(10, race_energy_damage(&ch, 20, POWER_BREATH_OF_THE_DRAGON));

  become(CLASS_MONK, 1, RACE_VAMPIRE);
  TEST_ASSERT_EQUAL_INT(15, race_energy_damage(&ch, 20, SPELL_CHILL_TOUCH));
  TEST_ASSERT_EQUAL_INT(30, race_energy_damage(&ch, 20, SPELL_SEARING_LIGHT));

  become(CLASS_MONK, 1, RACE_HALF_DRAGON);
  TEST_ASSERT_EQUAL_INT(0, race_energy_damage(&ch, 20, SPELL_FIREBALL));
  TEST_ASSERT_EQUAL_INT(20, race_energy_damage(&ch, 20, SPELL_LIGHTNING_BOLT));

  become(CLASS_MONK, 1, RACE_HALF_TROLL);
  TEST_ASSERT_EQUAL_INT(30, race_energy_damage(&ch, 20, SPELL_FIREBALL));
  TEST_ASSERT_EQUAL_INT(20, race_energy_damage(&ch, 20, TYPE_SLASH));
  TEST_ASSERT_TRUE(stops_regeneration(POWER_BREATH_OF_THE_DRAGON));
  TEST_ASSERT_FALSE(stops_regeneration(SPELL_CHILL_TOUCH));

  become(CLASS_MONK, 1, RACE_HUMAN);
  TEST_ASSERT_EQUAL_INT(20, race_energy_damage(&ch, 20, SPELL_FIREBALL));
}

static void test_remort_races_grow_with_level(void)
{
  become(CLASS_MONK, 1, RACE_HALF_TROLL);
  TEST_ASSERT_EQUAL_INT(1, race_regeneration(&ch));
  TEST_ASSERT_EQUAL_INT(11, armor_class(&ch, AC_NORMAL));
  TEST_ASSERT_EQUAL_INT(10, armor_class(&ch, AC_TOUCH));
  GET_LEVEL(&ch) = 50;
  TEST_ASSERT_EQUAL_INT(6, race_regeneration(&ch));
  TEST_ASSERT_EQUAL_INT(3, race_natural_armor(&ch));
  GET_RACE(&ch) = RACE_HALF_DRAGON;
  TEST_ASSERT_EQUAL_INT(4, race_natural_armor(&ch));
  TEST_ASSERT_EQUAL_INT(0, race_regeneration(&ch));
  GET_RACE(&ch) = RACE_DWARF;
  TEST_ASSERT_EQUAL_INT(0, race_natural_armor(&ch));
}

static void test_a_vampire_and_the_sun(void)
{
  struct room_data room;

  memset(&room, 0, sizeof(room));
  world = &room;
  top_of_world = 0;
  IN_ROOM(&ch) = 0;
  become(CLASS_MONK, 50, RACE_VAMPIRE);
  TEST_ASSERT_TRUE(immune_to_poison(&ch));

  weather_info.sunlight = SUN_DARK;
  weather_info.sky = SKY_CLOUDLESS;
  TEST_ASSERT_EQUAL_INT(0, sun_penalty(&ch));
  TEST_ASSERT_EQUAL_INT(4, race_blood_drain(&ch));

  weather_info.sunlight = SUN_LIGHT;
  TEST_ASSERT_EQUAL_INT(2, sun_penalty(&ch));
  TEST_ASSERT_EQUAL_INT(0, race_blood_drain(&ch));
  TEST_ASSERT_EQUAL_INT(-2, race_save_bonus(&ch, SAVE_FORT, 0));
  GET_RACE(&ch) = RACE_HUMAN;
  TEST_ASSERT_EQUAL_INT(0, sun_penalty(&ch));
  GET_RACE(&ch) = RACE_VAMPIRE;

  weather_info.sky = SKY_RAINING;
  TEST_ASSERT_EQUAL_INT(0, sun_penalty(&ch));
  weather_info.sky = SKY_CLOUDLESS;
  SET_BIT_AR(ROOM_FLAGS(0), ROOM_INDOORS);
  TEST_ASSERT_EQUAL_INT(0, sun_penalty(&ch));

  world = NULL;
  IN_ROOM(&ch) = NOWHERE;
  weather_info.sunlight = SUN_DARK;
}

/* ----- feats ----- */

static void test_the_feat_table_is_in_order(void)
{
  int i, j;

  TEST_ASSERT_LESS_OR_EQUAL_INT(MAX_FEATS, NUM_FEATS - 1);
  for (i = 1; i < NUM_FEATS; i++) {
    TEST_ASSERT_NOT_NULL(feat_table[i].name);
    TEST_ASSERT_EQUAL_INT_MESSAGE(i, find_feat(feat_table[i].name), feat_table[i].name);
    for (j = 0; j < 2; j++)
      TEST_ASSERT_NOT_EQUAL(i, feat_table[i].needs[j]);
  }
  TEST_ASSERT_EQUAL_STRING("power attack", feat_table[FEAT_POWER_ATTACK].name);
  TEST_ASSERT_EQUAL_STRING("combat casting", feat_table[FEAT_COMBAT_CASTING].name);
  TEST_ASSERT_EQUAL_STRING("combat manifestation", feat_table[FEAT_COMBAT_MANIFESTATION].name);
  TEST_ASSERT_EQUAL_STRING("defensive roll", feat_table[FEAT_DEFENSIVE_ROLL].name);
  TEST_ASSERT_EQUAL_STRING("improved uncanny dodge", feat_table[FEAT_IMPROVED_UNCANNY_DODGE].name);
}

static void test_feats_are_found_by_abbreviation(void)
{
  TEST_ASSERT_EQUAL_INT(FEAT_POWER_ATTACK, find_feat("pow att"));
  TEST_ASSERT_EQUAL_INT(FEAT_DODGE, find_feat("Dodge"));
  TEST_ASSERT_EQUAL_INT(FEAT_WEAPON_FOCUS, find_feat("weapon foc"));
  TEST_ASSERT_EQUAL_INT(FEAT_NONE, find_feat(""));
  TEST_ASSERT_EQUAL_INT(FEAT_NONE, find_feat("juggling"));
}

static void test_feats_earned_by_level(void)
{
  become(CLASS_CLERIC, 1, RACE_ELF);
  TEST_ASSERT_EQUAL_INT(1, general_feats_earned(&ch));
  GET_RACE(&ch) = RACE_HUMAN;
  TEST_ASSERT_EQUAL_INT(2, general_feats_earned(&ch));
  GET_LEVEL(&ch) = 7;
  TEST_ASSERT_EQUAL_INT(3, general_feats_earned(&ch));
  GET_LEVEL(&ch) = 50;
  TEST_ASSERT_EQUAL_INT(9, general_feats_earned(&ch));
  TEST_ASSERT_EQUAL_INT(0, bonus_feats_earned(&ch));

  become(CLASS_WARRIOR, 1, RACE_ELF);
  TEST_ASSERT_EQUAL_INT(1, bonus_feats_earned(&ch));
  GET_LEVEL(&ch) = 50;
  TEST_ASSERT_EQUAL_INT(11, bonus_feats_earned(&ch));
}

static void test_requirements_are_enforced(void)
{
  become(CLASS_WARRIOR, 1, RACE_ELF);
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_POWER_ATTACK, why, sizeof(why)));
  TEST_ASSERT_NOT_NULL(strstr(why, "Str"));

  ch.real_abils.str = 13;
  TEST_ASSERT_TRUE(can_choose_feat(&ch, FEAT_POWER_ATTACK, why, sizeof(why)));
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_CLEAVE, why, sizeof(why)));
  learn_feat(&ch, FEAT_POWER_ATTACK);
  TEST_ASSERT_TRUE(can_choose_feat(&ch, FEAT_CLEAVE, why, sizeof(why)));
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_POWER_ATTACK, why, sizeof(why)));
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_EXTRA_ATTACK, why, sizeof(why)));
}

/* A first-level fighter has one feat of any sort and one combat feat. */
static void test_bonus_feats_come_from_the_class_list(void)
{
  become(CLASS_WARRIOR, 1, RACE_ELF);
  ch.real_abils.dex = 13;
  learn_feat(&ch, FEAT_IRON_WILL);
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_TOUGHNESS, why, sizeof(why)));
  TEST_ASSERT_TRUE(can_choose_feat(&ch, FEAT_DODGE, why, sizeof(why)));
  learn_feat(&ch, FEAT_DODGE);
  TEST_ASSERT_EQUAL_INT(0, feats_unspent(&ch));
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_IMPROVED_INITIATIVE, why, sizeof(why)));
}

static void test_feat_points_come_and_go(void)
{
  GET_HIT(&ch) = GET_MAX_HIT(&ch) = 20;
  GET_PSP(&ch) = GET_MAX_PSP(&ch) = 5;

  learn_feat(&ch, FEAT_TOUGHNESS);
  TEST_ASSERT_EQUAL_INT(28, GET_MAX_HIT(&ch));
  learn_feat(&ch, FEAT_PSIONIC_TALENT);
  learn_feat(&ch, FEAT_PSIONIC_TALENT);
  TEST_ASSERT_EQUAL_INT(10, GET_MAX_PSP(&ch));
  learn_feat(&ch, FEAT_PSIONIC_BODY);
  TEST_ASSERT_EQUAL_INT(34, GET_MAX_HIT(&ch));   /* three psionic feats */

  forget_feat(&ch, FEAT_PSIONIC_TALENT);
  TEST_ASSERT_EQUAL_INT(5, GET_MAX_PSP(&ch));
  TEST_ASSERT_EQUAL_INT(30, GET_MAX_HIT(&ch));
  forget_feat(&ch, FEAT_PSIONIC_BODY);
  forget_feat(&ch, FEAT_TOUGHNESS);
  TEST_ASSERT_EQUAL_INT(20, GET_MAX_HIT(&ch));
  TEST_ASSERT_EQUAL_INT(20, GET_HIT(&ch));
}

static void test_class_feats_come_with_levels(void)
{
  become(CLASS_THIEF, 1, RACE_ELF);
  TEST_ASSERT_EQUAL_INT(1, sneak_attack_dice(&ch));
  TEST_ASSERT_FALSE(has_feat(&ch, FEAT_EVASION));
  GET_LEVEL(&ch) = 50;
  TEST_ASSERT_EQUAL_INT(10, sneak_attack_dice(&ch));
  TEST_ASSERT_TRUE(has_feat(&ch, FEAT_EVASION));
  TEST_ASSERT_TRUE(has_feat(&ch, FEAT_IMPROVED_UNCANNY_DODGE));

  become(CLASS_WARRIOR, 1, RACE_ELF);
  TEST_ASSERT_FALSE(has_feat(&ch, FEAT_EXTRA_ATTACK));
  GET_LEVEL(&ch) = 50;
  TEST_ASSERT_EQUAL_INT(3, feat_rank(&ch, FEAT_EXTRA_ATTACK));
}

static void test_skill_chance_adds_ability_race_and_feats(void)
{
  TEST_ASSERT_EQUAL_INT(0, skill_chance(&ch, SKILL_HIDE));

  GET_SKILL(&ch, SKILL_HIDE) = 50;
  TEST_ASSERT_EQUAL_INT(50, skill_chance(&ch, SKILL_HIDE));
  ch.aff_abils.dex = 16;
  TEST_ASSERT_EQUAL_INT(65, skill_chance(&ch, SKILL_HIDE));
  GET_RACE(&ch) = RACE_HALFLING;
  GET_SIZE(&ch) = SIZE_SMALL;
  TEST_ASSERT_EQUAL_INT(95, skill_chance(&ch, SKILL_HIDE));
  learn_feat(&ch, FEAT_STEALTHY);
  TEST_ASSERT_EQUAL_INT(105, skill_chance(&ch, SKILL_HIDE));
}

static void test_defenses_grow_with_skill_and_level(void)
{
  become(CLASS_THIEF, 20, RACE_DWARF);
  /* Never learned: level alone gives nothing. */
  TEST_ASSERT_EQUAL_INT(0, defense_chance(&ch, SKILL_PARRY));
  TEST_ASSERT_EQUAL_INT(0, defense_chance(&ch, SKILL_EVADE));

  GET_SKILL(&ch, SKILL_PARRY) = GET_SKILL(&ch, SKILL_EVADE) = 40;
  TEST_ASSERT_EQUAL_INT(20, defense_chance(&ch, SKILL_PARRY));
  TEST_ASSERT_EQUAL_INT(13, defense_chance(&ch, SKILL_EVADE));
  GET_LEVEL(&ch) = 40;
  TEST_ASSERT_EQUAL_INT(20, defense_chance(&ch, SKILL_PARRY));
  TEST_ASSERT_EQUAL_INT(18, defense_chance(&ch, SKILL_EVADE));

  /* No amount of Dexterity makes anyone untouchable. */
  GET_SKILL(&ch, SKILL_PARRY) = GET_SKILL(&ch, SKILL_EVADE) = 100;
  ch.aff_abils.dex = 40;
  TEST_ASSERT_EQUAL_INT(PARRY_MAX, defense_chance(&ch, SKILL_PARRY));
  TEST_ASSERT_EQUAL_INT(EVADE_MAX, defense_chance(&ch, SKILL_EVADE));
}

static void test_ability_points_every_ten_levels(void)
{
  GET_LEVEL(&ch) = 9;
  TEST_ASSERT_EQUAL_INT(0, ability_raises_unspent(&ch));
  GET_LEVEL(&ch) = 20;
  TEST_ASSERT_EQUAL_INT(2, ability_raises_unspent(&ch));
  GET_ABILITY_RAISES(&ch) = 1;
  TEST_ASSERT_EQUAL_INT(1, ability_raises_unspent(&ch));
  GET_LEVEL(&ch) = LVL_IMPL;
  TEST_ASSERT_EQUAL_INT(5, ability_raises_earned(&ch));
}

static void test_metamagic_dice(void)
{
  TEST_ASSERT_EQUAL_INT(65, meta_apply_dice(META_MAXIMIZE, 10, 6, 5));
  TEST_ASSERT_EQUAL_INT(15, meta_apply_dice(META_EMPOWER, 5, 1, 5));
  TEST_ASSERT_EQUAL_INT(10, meta_apply_dice(META_NONE, 5, 1, 5));
}

/* ----- psionics ----- */

static void test_the_power_table_is_in_order(void)
{
  int i;

  for (i = 0; i < NUM_POWERS; i++) {
    TEST_ASSERT_EQUAL_INT_MESSAGE(FIRST_POWER + i, power_table[i].num, power_table[i].name);
    TEST_ASSERT_EQUAL_PTR(&power_table[i], get_power(FIRST_POWER + i));
    TEST_ASSERT_TRUE(power_table[i].level >= 1 && power_table[i].level <= 9);
    if (i > 0)
      TEST_ASSERT_TRUE(power_table[i].level >= power_table[i - 1].level);
  }
  TEST_ASSERT_NULL(get_power(FIRST_POWER - 1));
  TEST_ASSERT_NULL(get_power(LAST_POWER + 1));
}

static void test_powers_come_when_they_can_be_paid_for(void)
{
  int level;

  TEST_ASSERT_EQUAL_INT(1, power_cost(1));
  TEST_ASSERT_EQUAL_INT(17, power_cost(9));
  for (level = 1; level <= 9; level++) {
    TEST_ASSERT_GREATER_OR_EQUAL_INT(power_cost(level), effective_level(power_min_level(level)));
    if (level > 1)
      TEST_ASSERT_LESS_THAN_INT(power_cost(level), effective_level(power_min_level(level) - 1));
  }
}

static void test_power_points_follow_wisdom_and_constitution(void)
{
  GET_CLASS(&ch) = CLASS_WARRIOR;
  TEST_ASSERT_EQUAL_INT(1, psp_per_level(&ch));
  GET_CLASS(&ch) = CLASS_PSION;
  TEST_ASSERT_EQUAL_INT(5, psp_per_level(&ch));
  ch.real_abils.wis = 14;
  ch.real_abils.con = 12;
  TEST_ASSERT_EQUAL_INT(8, psp_per_level(&ch));
  ch.real_abils.wis = 6;
  ch.real_abils.con = 8;
  TEST_ASSERT_EQUAL_INT(5, psp_per_level(&ch));
}

static void test_only_psions_learn_powers(void)
{
  become(CLASS_WARRIOR, 50, RACE_ELF);
  TEST_ASSERT_EQUAL_INT(0, powers_unspent(&ch));
  become(CLASS_PSION, 1, RACE_ELF);
  TEST_ASSERT_EQUAL_INT(3, powers_unspent(&ch));
  GET_SKILL(&ch, POWER_VIGOR) = 100;
  TEST_ASSERT_EQUAL_INT(2, powers_unspent(&ch));
  GET_LEVEL(&ch) = 50;
  TEST_ASSERT_EQUAL_INT(36, powers_earned(&ch));
  TEST_ASSERT_LESS_OR_EQUAL_INT(NUM_POWERS, powers_earned(&ch));
}

int main(void)
{
  UNITY_BEGIN();

  RUN_TEST(test_every_race_has_its_own_letter_and_name);
  RUN_TEST(test_changing_race_moves_the_adjustments);
  RUN_TEST(test_racial_saves_and_sleep);
  RUN_TEST(test_new_players_are_offered_seven_races);
  RUN_TEST(test_races_and_energy);
  RUN_TEST(test_remort_races_grow_with_level);
  RUN_TEST(test_a_vampire_and_the_sun);

  RUN_TEST(test_the_feat_table_is_in_order);
  RUN_TEST(test_feats_are_found_by_abbreviation);
  RUN_TEST(test_feats_earned_by_level);
  RUN_TEST(test_requirements_are_enforced);
  RUN_TEST(test_bonus_feats_come_from_the_class_list);
  RUN_TEST(test_feat_points_come_and_go);
  RUN_TEST(test_class_feats_come_with_levels);
  RUN_TEST(test_skill_chance_adds_ability_race_and_feats);
  RUN_TEST(test_defenses_grow_with_skill_and_level);
  RUN_TEST(test_ability_points_every_ten_levels);
  RUN_TEST(test_metamagic_dice);

  RUN_TEST(test_the_power_table_is_in_order);
  RUN_TEST(test_powers_come_when_they_can_be_paid_for);
  RUN_TEST(test_power_points_follow_wisdom_and_constitution);
  RUN_TEST(test_only_psions_learn_powers);

  return UNITY_END();
}

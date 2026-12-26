/**
 * @file test_remort.c
 * Unit tests for src/remort.c: who may choose which class, and the legacies
 * that only those who have remorted can choose.
 */

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "class.h"
#include "d20.h"
#include "feats.h"
#include "interpreter.h"
#include "psionics.h"
#include "race.h"
#include "remort.h"
#include "spells.h"

extern FILE *logfile;

static struct char_data ch;
static struct player_special_data player;
static char why[256];

static void become(int chclass, int level, int remorts)
{
  GET_CLASS(&ch) = chclass;
  GET_LEVEL(&ch) = level;
  GET_REMORTS(&ch) = remorts;
}

void setUp(void)
{
  int i;

  logfile = stderr;
  memset(&ch, 0, sizeof(ch));
  memset(&player, 0, sizeof(player));
  ch.player_specials = &player;
  GET_SIZE(&ch) = SIZE_MEDIUM;
  GET_RACE(&ch) = RACE_DWARF;
  for (i = 0; i < NUM_ABILITIES; i++)
    *ability_score(&ch.real_abils, i) = 10;
  ch.aff_abils = ch.real_abils;
  mag_assign_spells();
  init_spell_levels();
}

void tearDown(void) { logfile = NULL; }

/* ----- classes ----- */

static void test_new_players_are_offered_four_classes(void)
{
  static const int first[] = { CLASS_WARRIOR, CLASS_THIEF, CLASS_CLERIC, CLASS_MAGIC_USER };
  static const int later[] = { CLASS_MONK, CLASS_WARLOCK, CLASS_PALADIN, CLASS_RANGER, CLASS_PSION };
  int i;

  for (i = 0; i < 4; i++)
    TEST_ASSERT_FALSE(is_remort_class(first[i]));
  for (i = 0; i < 5; i++)
    TEST_ASSERT_TRUE(is_remort_class(later[i]));
  TEST_ASSERT_FALSE(is_remort_class(CLASS_UNDEFINED));
  TEST_ASSERT_EQUAL_INT(NUM_CLASSES, 4 + 5);

  TEST_ASSERT_NOT_NULL(strstr(class_menu, "ighter"));
  TEST_ASSERT_NULL(strstr(class_menu, "onk"));
  TEST_ASSERT_NOT_NULL(strstr(remort_class_menu, "onk"));
  TEST_ASSERT_NULL(strstr(remort_class_menu, "ighter"));
}

static void test_remorting_comes_before_the_staff_levels(void)
{
  TEST_ASSERT_LESS_THAN(LVL_IMMORT, REMORT_LEVEL);
}

/* ----- choosing legacies ----- */

static void test_legacies_are_only_for_those_who_remorted(void)
{
  become(CLASS_WARRIOR, 50, 0);
  TEST_ASSERT_EQUAL_INT(0, legacies_earned(&ch));
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_WAR_LEGACY, why, sizeof(why)));
  TEST_ASSERT_NOT_NULL(strstr(why, "remorted"));
  become(CLASS_RANGER, 1, 1);
  TEST_ASSERT_TRUE(can_choose_feat(&ch, FEAT_WAR_LEGACY, why, sizeof(why)));
}

static void test_each_time_around_gives_one_legacy(void)
{
  become(CLASS_RANGER, 1, 1);
  TEST_ASSERT_EQUAL_INT(1, legacies_earned(&ch));
  become(CLASS_RANGER, 1, 9);
  TEST_ASSERT_EQUAL_INT(MAX_FREE_LEGACIES, legacies_earned(&ch));
  SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
  TEST_ASSERT_EQUAL_INT(0, legacies_earned(&ch));
}

static void test_what_pays_for_a_legacy(void)
{
  int general, before;

  /* A dwarf has one general feat at level 1, and one legacy. */
  become(CLASS_RANGER, 1, 1);
  before = feats_unspent(&ch);
  GET_FEAT(&ch, FEAT_ARCANE_LEGACY) = 1;
  TEST_ASSERT_EQUAL_INT(before - 1, feats_unspent(&ch));
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_ARCANE_LEGACY, why, sizeof(why)));

  /* The legacy took nothing from the general feat, which can be a second. */
  TEST_ASSERT_TRUE(can_choose_feat(&ch, FEAT_IRON_WILL, why, sizeof(why)));
  TEST_ASSERT_TRUE(can_choose_feat(&ch, FEAT_WAR_LEGACY, why, sizeof(why)));
  general = general_feats_earned(&ch);
  TEST_ASSERT_EQUAL_INT(1, general);
  GET_FEAT(&ch, FEAT_WAR_LEGACY) = 1;
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_IRON_WILL, why, sizeof(why)));
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_DIVINE_LEGACY, why, sizeof(why)));

  /* A free legacy cannot be anything else. */
  GET_FEAT(&ch, FEAT_ARCANE_LEGACY) = GET_FEAT(&ch, FEAT_WAR_LEGACY) = 0;
  GET_FEAT(&ch, FEAT_IRON_WILL) = 1;
  TEST_ASSERT_FALSE(can_choose_feat(&ch, FEAT_TOUGHNESS, why, sizeof(why)));
  TEST_ASSERT_TRUE(can_choose_feat(&ch, FEAT_DIVINE_LEGACY, why, sizeof(why)));
}

/* ----- what legacies give ----- */

static void test_every_legacy_gives_magic_that_can_be_used(void)
{
  int feat, num, level, found;

  for (feat = FEAT_ARCANE_LEGACY; feat <= FEAT_OPEN_MIND_LEGACY; feat++) {
    TEST_ASSERT_EQUAL_INT(FEAT_TYPE_LEGACY, feat_table[feat].type);
    memset(&player, 0, sizeof(player));
    GET_FEAT(&ch, feat) = 1;
    become(CLASS_WARRIOR, 50, 1);
    for (num = 1, found = 0; num <= MAX_SPELLS; num++) {
      if ((level = legacy_level(&ch, num)) > LVL_IMMORT)
        continue;
      found++;
      TEST_ASSERT_TRUE_MESSAGE(level < LVL_IMMORT, skill_name(num));
      TEST_ASSERT_NOT_NULL_MESSAGE(strstr(feat_table[feat].summary, skill_name(num)) ||
          num == SPELL_WATERWALK || num == SPELL_INVISIBLE || num == SPELL_DETECT_INVIS ?
          skill_name(num) : NULL, skill_name(num));
      if (IS_POWER(num)) {
        /* On the first level it can be used, there are points enough for it. */
        become(CLASS_WARRIOR, level, 1);
        TEST_ASSERT_TRUE_MESSAGE(power_limit(&ch, num) >= power_cost(get_power(num)->level),
            skill_name(num));
        become(CLASS_WARRIOR, 50, 1);
      } else
        TEST_ASSERT_TRUE_MESSAGE(spell_info[num].mana_max > 0 && spell_info[num].mana_max <= 100,
            skill_name(num));
    }
    TEST_ASSERT_TRUE_MESSAGE(found >= 3, feat_table[feat].name);
  }
}

static void test_a_legacy_opens_with_its_level(void)
{
  become(CLASS_WARRIOR, 11, 1);
  TEST_ASSERT_EQUAL_INT(0, magic_known(&ch, SPELL_MAGIC_MISSILE));
  GET_FEAT(&ch, FEAT_ARCANE_LEGACY) = 1;
  TEST_ASSERT_EQUAL_INT(LEGACY_SKILL, magic_known(&ch, SPELL_MAGIC_MISSILE));
  TEST_ASSERT_EQUAL_INT(0, magic_known(&ch, SPELL_ARMOR));
  GET_LEVEL(&ch) = 12;
  TEST_ASSERT_EQUAL_INT(LEGACY_SKILL, magic_known(&ch, SPELL_ARMOR));
  TEST_ASSERT_EQUAL_INT(12, magic_min_level(&ch, SPELL_ARMOR));
  TEST_ASSERT_EQUAL_INT(0, magic_known(&ch, SPELL_CURE_LIGHT));
}

static void test_legacies_work_at_half_level(void)
{
  become(CLASS_WARRIOR, 1, 1);
  GET_FEAT(&ch, FEAT_ARCANE_LEGACY) = GET_FEAT(&ch, FEAT_DIVINE_LEGACY) = 1;
  GET_FEAT(&ch, FEAT_ENERGY_LEGACY) = 1;
  TEST_ASSERT_EQUAL_INT(1, magic_caster_level(&ch, SPELL_MAGIC_MISSILE));
  GET_LEVEL(&ch) = 40;
  TEST_ASSERT_EQUAL_INT(20, magic_caster_level(&ch, SPELL_MAGIC_MISSILE));
  TEST_ASSERT_EQUAL_INT(20, magic_caster_level(&ch, POWER_ENERGY_RAY));
  TEST_ASSERT_EQUAL_INT(8, power_limit(&ch, POWER_ENERGY_RAY));
  /* Overchannel adds one point, two from level 25 and three at level 50. */
  become(CLASS_PSION, 24, 1);
  TEST_ASSERT_EQUAL_INT(9 + 1, power_limit(&ch, POWER_ENERGY_RAY));
  GET_LEVEL(&ch) = 25;
  TEST_ASSERT_EQUAL_INT(10 + 2, power_limit(&ch, POWER_ENERGY_RAY));
  GET_LEVEL(&ch) = 50;
  TEST_ASSERT_EQUAL_INT(20 + 3, power_limit(&ch, POWER_ENERGY_RAY));

  /* Unless their class is good at such things. */
  become(CLASS_PSION, 40, 1);
  TEST_ASSERT_EQUAL_INT(40, magic_caster_level(&ch, POWER_ENERGY_RAY));
  TEST_ASSERT_EQUAL_INT(20, magic_caster_level(&ch, SPELL_MAGIC_MISSILE));
  become(CLASS_CLERIC, 40, 1);
  TEST_ASSERT_EQUAL_INT(40, magic_caster_level(&ch, SPELL_MAGIC_MISSILE));
}

static void test_a_legacy_never_weakens_a_class(void)
{
  become(CLASS_CLERIC, 30, 1);
  SET_SKILL(&ch, SPELL_CURE_LIGHT, 95);
  GET_FEAT(&ch, FEAT_DIVINE_LEGACY) = 1;
  TEST_ASSERT_EQUAL_INT(95, magic_known(&ch, SPELL_CURE_LIGHT));
  TEST_ASSERT_EQUAL_INT(30, magic_caster_level(&ch, SPELL_CURE_LIGHT));
  TEST_ASSERT_EQUAL_INT(spell_info[SPELL_CURE_LIGHT].min_level[CLASS_CLERIC],
      magic_min_level(&ch, SPELL_CURE_LIGHT));
}

int main(void)
{
  UNITY_BEGIN();
  RUN_TEST(test_new_players_are_offered_four_classes);
  RUN_TEST(test_remorting_comes_before_the_staff_levels);
  RUN_TEST(test_legacies_are_only_for_those_who_remorted);
  RUN_TEST(test_each_time_around_gives_one_legacy);
  RUN_TEST(test_what_pays_for_a_legacy);
  RUN_TEST(test_every_legacy_gives_magic_that_can_be_used);
  RUN_TEST(test_a_legacy_opens_with_its_level);
  RUN_TEST(test_legacies_work_at_half_level);
  RUN_TEST(test_a_legacy_never_weakens_a_class);
  return UNITY_END();
}

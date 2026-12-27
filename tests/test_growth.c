/**
 * @file test_growth.c
 * Unit tests for what levels give (src/class.c), and how rest gives it back
 * (src/limits.c). What a blow does to someone in a trance is in test_quest.c.
 */

#include <string.h>

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "spells.h"
#include "class.h"
#include "d20.h"
#include "feats.h"
#include "race.h"

extern FILE *logfile;

/* act.wizard.c is not in the build. */
void reboot_wizlists(void) { }

/* Nor is handler.c. */
bool affected_by_spell(struct char_data *ch, int spell)
{
  struct affected_type *af;

  for (af = ch->affected; af; af = af->next)
    if (af->spell == spell)
      return TRUE;

  return FALSE;
}

static struct char_data ch;
static struct player_special_data player;
static struct affected_type renewal;
static struct affected_type sick = { .spell = SPELL_POTION_POISON };

static void set_scores(int intel, int wis, int con)
{
  ch.real_abils.intel = intel;
  ch.real_abils.wis = wis;
  ch.real_abils.con = con;
  ch.aff_abils = ch.real_abils;
}

static void become(int chclass, int level)
{
  GET_CLASS(&ch) = chclass;
  GET_LEVEL(&ch) = level;
}

static void set_maximums(int max)
{
  GET_MAX_HIT(&ch) = GET_MAX_MANA(&ch) = GET_MAX_PSP(&ch) = max;
  GET_HIT(&ch) = GET_MANA(&ch) = GET_PSP(&ch) = 1;
}

void setUp(void)
{
  int i;

  logfile = stderr;
  circle_srandom(1);
  memset(&ch, 0, sizeof(ch));
  memset(&player, 0, sizeof(player));
  memset(&renewal, 0, sizeof(renewal));
  ch.player_specials = &player;
  GET_SIZE(&ch) = SIZE_MEDIUM;
  GET_POS(&ch) = POS_STANDING;
  GET_RACE(&ch) = RACE_DWARF;
  ch.player.time.birth = time(0);
  for (i = 0; i < 3; i++)
    GET_COND(&ch, i) = 24;
  for (i = 0; i < NUM_ABILITIES; i++)
    *ability_score(&ch.real_abils, i) = 10;
  ch.aff_abils = ch.real_abils;
  become(CLASS_WARRIOR, 1);
  renewal.spell = SPELL_RENEWAL;
  renewal.duration = 8;
}

void tearDown(void) { logfile = NULL; }

/* ----- what levels give ----- */

/* The hit points that one level can give, at least and at most. */
static void check_level(int chclass, int level, int least, int most)
{
  int i, hp, low = 10000, high = 0;

  become(chclass, level);
  for (i = 0; i < 3000; i++) {
    GET_MAX_HIT(&ch) = 0;
    advance_level(&ch);
    hp = GET_MAX_HIT(&ch);
    low = MIN(low, hp);
    high = MAX(high, hp);
  }
  TEST_ASSERT_EQUAL_INT(least, low);
  TEST_ASSERT_EQUAL_INT(most, high);
}

static void test_first_level_is_twenty_and_constitution(void)
{
  set_scores(10, 10, 14);
  check_level(CLASS_MAGIC_USER, 1, 22, 22);
  check_level(CLASS_MONK, 1, 22, 22);
  check_level(CLASS_WARRIOR, 1, 23, 23);
  set_scores(10, 10, 8);
  check_level(CLASS_THIEF, 1, 19, 19);
}

static void test_later_levels_roll_two_dice(void)
{
  set_scores(10, 10, 14);
  check_level(CLASS_MAGIC_USER, 2, 4, 10);
  check_level(CLASS_CLERIC, 2, 4, 18);
  check_level(CLASS_MONK, 2, 4, 18);
  check_level(CLASS_PALADIN, 2, 4, 22);
  check_level(CLASS_RANGER, 2, 4, 22);
  /* The fighter's extra one. */
  check_level(CLASS_WARRIOR, 2, 5, 23);
}

static void test_a_level_always_gives_a_hit_point(void)
{
  set_scores(10, 10, 4);
  check_level(CLASS_MAGIC_USER, 2, 1, 5);
}

static int mana_from_levels(int chclass, int level)
{
  int i;

  GET_MAX_MANA(&ch) = START_MANA;
  for (i = 1; i <= level; i++) {
    become(chclass, i);
    advance_level(&ch);
  }

  return GET_MAX_MANA(&ch);
}

static void test_mana_grows_with_class_intelligence_and_wisdom(void)
{
  TEST_ASSERT_EQUAL_INT(START_MANA, mana_from_levels(CLASS_MAGIC_USER, 1));
  TEST_ASSERT_EQUAL_INT(100 + 49 * 10, mana_from_levels(CLASS_MAGIC_USER, 50));
  TEST_ASSERT_EQUAL_INT(100 + 49 * 10, mana_from_levels(CLASS_CLERIC, 50));
  TEST_ASSERT_EQUAL_INT(100 + 49 * 5, mana_from_levels(CLASS_PALADIN, 50));
  TEST_ASSERT_EQUAL_INT(100 + 49 * 5, mana_from_levels(CLASS_RANGER, 50));
  TEST_ASSERT_EQUAL_INT(100 + 49 * 2, mana_from_levels(CLASS_WARRIOR, 50));
  TEST_ASSERT_EQUAL_INT(100 + 49 * 2, mana_from_levels(CLASS_PSION, 50));

  /* Both modifiers count, and between them never take anything away. */
  set_scores(18, 12, 10);
  become(CLASS_MAGIC_USER, 10);
  TEST_ASSERT_EQUAL_INT(15, mana_per_level(&ch));
  set_scores(14, 8, 10);
  TEST_ASSERT_EQUAL_INT(11, mana_per_level(&ch));
  set_scores(8, 8, 10);
  TEST_ASSERT_EQUAL_INT(10, mana_per_level(&ch));
}

static void test_everyone_gets_two_practices_and_half_their_wisdom(void)
{
  static const int classes[] = { CLASS_WARRIOR, CLASS_MAGIC_USER, CLASS_THIEF, CLASS_MONK };
  size_t i;

  for (i = 0; i < sizeof(classes) / sizeof(*classes); i++) {
    become(classes[i], 2);
    set_scores(10, 6, 10);
    TEST_ASSERT_EQUAL_INT(2, practices_per_level(&ch));
    set_scores(10, 13, 10);
    TEST_ASSERT_EQUAL_INT(2, practices_per_level(&ch));
    set_scores(10, 14, 10);
    TEST_ASSERT_EQUAL_INT(3, practices_per_level(&ch));
    set_scores(10, 18, 10);
    TEST_ASSERT_EQUAL_INT(4, practices_per_level(&ch));
  }
  GET_RACE(&ch) = RACE_HUMAN;
  TEST_ASSERT_EQUAL_INT(4, practices_per_level(&ch));
  GET_LEVEL(&ch) = 3;
  TEST_ASSERT_EQUAL_INT(5, practices_per_level(&ch));
}

/* What someone has on when they gain a level makes no difference to it. */
static void test_worn_abilities_do_not_count(void)
{
  set_scores(10, 10, 10);
  ch.aff_abils.con = ch.aff_abils.wis = ch.aff_abils.intel = 20;
  check_level(CLASS_THIEF, 1, 20, 20);
  TEST_ASSERT_EQUAL_INT(2, mana_per_level(&ch));
  TEST_ASSERT_EQUAL_INT(2, practices_per_level(&ch));
}

/* ----- characters from before ----- */

static void test_old_characters_get_the_average_of_every_level(void)
{
  /* The modifiers in the balance plan, and the totals that it promised. */
  set_scores(10, 12, 14);
  become(CLASS_WARRIOR, 50);
  GET_HIT(&ch) = 12;
  recalculate_growth(&ch);
  TEST_ASSERT_EQUAL_INT(709, GET_MAX_HIT(&ch));
  TEST_ASSERT_EQUAL_INT(709, GET_HIT(&ch));
  TEST_ASSERT_EQUAL_INT(100 + 49 * 3, GET_MAX_MANA(&ch));

  become(CLASS_RANGER, 50);
  recalculate_growth(&ch);
  TEST_ASSERT_EQUAL_INT(659, GET_MAX_HIT(&ch));

  become(CLASS_MAGIC_USER, 1);
  recalculate_growth(&ch);
  TEST_ASSERT_EQUAL_INT(22, GET_MAX_HIT(&ch));
  TEST_ASSERT_EQUAL_INT(100, GET_MAX_MANA(&ch));
}

static void test_old_characters_keep_what_feats_and_spells_add(void)
{
  struct affected_type stronger;

  memset(&stronger, 0, sizeof(stronger));
  stronger.location = APPLY_HIT;
  stronger.modifier = 30;
  ch.affected = &stronger;
  GET_FEAT(&ch, FEAT_TOUGHNESS) = 2;
  become(CLASS_THIEF, 2);
  GET_HIT(&ch) = -5;
  recalculate_growth(&ch);
  TEST_ASSERT_EQUAL_INT(20 + 7 + 16 + 30, GET_MAX_HIT(&ch));
  /* This is no way to get up from a death bed. */
  TEST_ASSERT_EQUAL_INT(-5, GET_HIT(&ch));
}

static void test_old_characters_only_gain_practices(void)
{
  GET_PRACTICES(&ch) = 7;
  set_scores(10, 14, 10);
  become(CLASS_WARRIOR, 10);
  recalculate_growth(&ch);
  /* Three a level now, and two at most before. */
  TEST_ASSERT_EQUAL_INT(7 + 10, GET_PRACTICES(&ch));

  /* A wise cleric had as many, or more. */
  set_scores(10, 18, 10);
  become(CLASS_CLERIC, 10);
  GET_PRACTICES(&ch) = 7;
  recalculate_growth(&ch);
  TEST_ASSERT_EQUAL_INT(7, GET_PRACTICES(&ch));
}

static void test_old_immortals_get_the_most(void)
{
  become(CLASS_MAGIC_USER, LVL_IMPL);
  recalculate_growth(&ch);
  TEST_ASSERT_EQUAL_INT(20 + 49 * 8, GET_MAX_HIT(&ch));
  GET_MAX_HIT(&ch) = 5000;
  recalculate_growth(&ch);
  TEST_ASSERT_EQUAL_INT(5000, GET_MAX_HIT(&ch));
}

/* ----- rest ----- */

static void test_a_full_sleep_takes_eight_hours(void)
{
  static const int classes[] = { CLASS_WARRIOR, CLASS_MAGIC_USER, CLASS_PSION };
  size_t i;
  int max;

  GET_POS(&ch) = POS_SLEEPING;
  for (i = 0; i < sizeof(classes) / sizeof(*classes); i++)
    for (max = 400; max < 420; max++) {
      become(classes[i], 50);
      set_maximums(max);
      TEST_ASSERT_EQUAL_INT((max + 7) / 8, hit_gain(&ch));
      TEST_ASSERT_TRUE(8 * mana_gain(&ch) >= max);
      TEST_ASSERT_TRUE(8 * psp_gain(&ch) >= max);
    }
}

static void test_positions_have_their_shares(void)
{
  become(CLASS_WARRIOR, 50);
  set_maximums(1280);
  GET_POS(&ch) = POS_SLEEPING;
  TEST_ASSERT_EQUAL_INT(160, hit_gain(&ch));
  GET_POS(&ch) = POS_RESTING;
  TEST_ASSERT_EQUAL_INT(120, hit_gain(&ch));
  TEST_ASSERT_EQUAL_INT(120, mana_gain(&ch));
  TEST_ASSERT_EQUAL_INT(120, psp_gain(&ch));
  GET_POS(&ch) = POS_SITTING;
  TEST_ASSERT_EQUAL_INT(100, hit_gain(&ch));
  GET_POS(&ch) = POS_STANDING;
  TEST_ASSERT_EQUAL_INT(80, hit_gain(&ch));
  /* The unconscious mend no faster than they did. */
  GET_POS(&ch) = POS_INCAP;
  TEST_ASSERT_TRUE(hit_gain(&ch) < 40);
}

static void test_the_small_gain_no_less_than_before(void)
{
  set_maximums(20);
  GET_POS(&ch) = POS_SLEEPING;
  TEST_ASSERT_TRUE(hit_gain(&ch) >= 12);
}

static void test_hunger_and_poison_still_slow_it(void)
{
  become(CLASS_WARRIOR, 50);
  set_maximums(1280);
  GET_POS(&ch) = POS_SLEEPING;
  GET_COND(&ch, HUNGER) = 0;
  TEST_ASSERT_EQUAL_INT(40, hit_gain(&ch));
  TEST_ASSERT_EQUAL_INT(40, mana_gain(&ch));
  SET_BIT_AR(AFF_FLAGS(&ch), AFF_POISON);
  TEST_ASSERT_EQUAL_INT(10, hit_gain(&ch));

  /* Too many potions do the same, but the two do not add up. */
  ch.affected = &sick;
  TEST_ASSERT_EQUAL_INT(10, hit_gain(&ch));
  REMOVE_BIT_AR(AFF_FLAGS(&ch), AFF_POISON);
  TEST_ASSERT_EQUAL_INT(10, hit_gain(&ch));
  TEST_ASSERT_EQUAL_INT(10, mana_gain(&ch));
}

static void test_renewal_doubles_healing_off_your_feet(void)
{
  become(CLASS_WARRIOR, 50);
  set_maximums(1280);
  ch.affected = &renewal;
  GET_POS(&ch) = POS_SLEEPING;
  TEST_ASSERT_EQUAL_INT(320, hit_gain(&ch));
  TEST_ASSERT_EQUAL_INT(160, mana_gain(&ch));
  GET_POS(&ch) = POS_SITTING;
  TEST_ASSERT_EQUAL_INT(200, hit_gain(&ch));
  GET_POS(&ch) = POS_STANDING;
  TEST_ASSERT_EQUAL_INT(80, hit_gain(&ch));
}

static void test_a_trance_is_worth_twice_as_much_as_sleep(void)
{
  become(CLASS_MONK, 50);
  set_maximums(1280);
  GET_POS(&ch) = POS_RESTING;
  ch.char_specials.meditating = TRUE;
  TEST_ASSERT_EQUAL_INT(320, hit_gain(&ch));
  TEST_ASSERT_EQUAL_INT(120, mana_gain(&ch));
  /* Renewal adds nothing to it. */
  ch.affected = &renewal;
  TEST_ASSERT_EQUAL_INT(320, hit_gain(&ch));
  /* Getting up ends it. */
  GET_POS(&ch) = POS_STANDING;
  TEST_ASSERT_EQUAL_INT(80, hit_gain(&ch));
}

static void test_clear_mind_is_worth_what_was_learned(void)
{
  become(CLASS_MAGIC_USER, 50);
  set_maximums(1280);
  GET_POS(&ch) = POS_RESTING;
  GET_SKILL(&ch, SKILL_CLEAR_MIND) = 19;
  TEST_ASSERT_EQUAL_INT(144, mana_gain(&ch));
  GET_SKILL(&ch, SKILL_CLEAR_MIND) = 95;
  TEST_ASSERT_EQUAL_INT(240, mana_gain(&ch));
  GET_SKILL(&ch, SKILL_CLEAR_MIND) = 100;
  TEST_ASSERT_EQUAL_INT(240, mana_gain(&ch));
  TEST_ASSERT_EQUAL_INT(120, hit_gain(&ch));
}

int main(void)
{
  UNITY_BEGIN();

  RUN_TEST(test_first_level_is_twenty_and_constitution);
  RUN_TEST(test_later_levels_roll_two_dice);
  RUN_TEST(test_a_level_always_gives_a_hit_point);
  RUN_TEST(test_mana_grows_with_class_intelligence_and_wisdom);
  RUN_TEST(test_everyone_gets_two_practices_and_half_their_wisdom);
  RUN_TEST(test_worn_abilities_do_not_count);

  RUN_TEST(test_old_characters_get_the_average_of_every_level);
  RUN_TEST(test_old_characters_keep_what_feats_and_spells_add);
  RUN_TEST(test_old_characters_only_gain_practices);
  RUN_TEST(test_old_immortals_get_the_most);

  RUN_TEST(test_a_full_sleep_takes_eight_hours);
  RUN_TEST(test_positions_have_their_shares);
  RUN_TEST(test_the_small_gain_no_less_than_before);
  RUN_TEST(test_hunger_and_poison_still_slow_it);
  RUN_TEST(test_renewal_doubles_healing_off_your_feet);
  RUN_TEST(test_a_trance_is_worth_twice_as_much_as_sleep);
  RUN_TEST(test_clear_mind_is_worth_what_was_learned);

  return UNITY_END();
}

/**
 * @file test_remort.c
 * Unit tests for src/remort.c: what someone may remember, the dialog, and the
 * change itself. It includes remort.c to follow the steps of the dialog.
 */
#include "unity.h"
#include "remort.c"

extern FILE *logfile;

static struct char_data ch;
static struct player_special_data specials;
static struct descriptor_data desc;
static struct room_data rooms[2];
static int houses, crash_saves;

/* The parts of the game that the change reaches. */
struct spell_info_type spell_info[TOP_SPELL_DEFINE + 1];
int spell_sort_info[MAX_SKILLS + 1];
extern room_rnum r_mortal_start_room;
bool is_spell(int num) { return num > 0 && num <= MAX_SPELLS; }
void end_darklight(struct char_data *who) { (void)who; }
void House_clear_owned(long owner) { (void)owner; houses = 0; }
int House_count_owned(long owner) { (void)owner; return houses; }
void save_char(struct char_data *who) { (void)who; }
int Crash_crashsave(struct char_data *who) { (void)who; return ++crash_saves; }
const char *skill_name(int num) { return spell_info[num].name ? spell_info[num].name : "!UNUSED!"; }
sbyte *real_score(struct char_data *who, int apply)
{
  switch (apply) {
  case APPLY_STR: return &who->real_abils.str;
  case APPLY_DEX: return &who->real_abils.dex;
  case APPLY_CON: return &who->real_abils.con;
  case APPLY_INT: return &who->real_abils.intel;
  case APPLY_WIS: return &who->real_abils.wis;
  }
  return &who->real_abils.cha;
}

static void learn(int num, const char *name, int chclass, int level)
{
  spell_info[num].name = name;
  spell_info[num].min_level[chclass] = level;
  SET_SKILL(&ch, num, 80);
}

void setUp(void)
{
  int i, j;

  logfile = stdout;
  memset(&ch, 0, sizeof(ch));
  memset(&specials, 0, sizeof(specials));
  memset(&desc, 0, sizeof(desc));
  memset(rooms, 0, sizeof(rooms));
  memset(spell_info, 0, sizeof(spell_info));
  for (i = 0; i <= TOP_SPELL_DEFINE; i++)
    for (j = 0; j < NUM_CLASSES; j++)
      spell_info[i].min_level[j] = LVL_IMMORT;
  for (i = 1; i <= MAX_SKILLS; i++)
    spell_sort_info[i] = i;
  houses = crash_saves = 0;

  rooms[0].number = REMORT_ROOM;
  rooms[1].number = 3001;
  rooms[0].name = rooms[1].name = "room";
  world = rooms;
  top_of_world = 1;
  r_mortal_start_room = 1;

  ch.player_specials = &specials;
  ch.player.name = "Hero";
  ch.desc = &desc;
  desc.character = &ch;
  desc.output = desc.small_outbuf;
  desc.bufspace = SMALL_BUFSIZE - 1;
  STATE(&desc) = CON_PLAYING;
  IN_ROOM(&ch) = NOWHERE;
  GET_POS(&ch) = POS_STANDING;
  GET_LEVEL(&ch) = REMORT_LEVEL;
  GET_RACE(&ch) = RACE_HUMAN;
  GET_CLASS(&ch) = CLASS_CLERIC;
  char_to_room(&ch, 0);

  learn(SKILL_TURN_UNDEAD, "turn undead", CLASS_CLERIC, 2);
  learn(SKILL_DODGE, "dodge", CLASS_CLERIC, 5);
  learn(SKILL_HIDE, "hide", CLASS_CLERIC, 31);
  learn(SPELL_SUMMON, "summon", CLASS_CLERIC, 10);
  learn(SPELL_HEAL, "heal", CLASS_CLERIC, 16);
  learn(SPELL_BLESS, "bless", CLASS_CLERIC, 5);
  learn(SPELL_CURSE, "curse", CLASS_CLERIC, 21);
  spell_info[SPELL_BLESS].min_level[CLASS_GRAVEWARDEN] = 5;
}

void tearDown(void)
{
  remort_cancel(&desc);
  free(ch.player.title);
  world = NULL;
  top_of_world = 0;
}

/* The output piles up, and has nowhere to go. */
static void say(const char *text)
{
  char line[MAX_INPUT_LENGTH];

  desc.output = desc.small_outbuf;
  desc.bufptr = 0;
  desc.bufspace = SMALL_BUFSIZE - 1;
  strlcpy(line, text, sizeof(line));
  if (STATE(&desc) == CON_REMORT)
    remort_parse(&desc, line);
  else
    do_remort(&ch, line, 0, 0);
}

static void test_what_can_be_remembered(void)
{
  TEST_ASSERT_TRUE(can_remember(&ch, SKILL_TURN_UNDEAD, CLASS_GRAVEWARDEN));
  TEST_ASSERT_TRUE(can_remember(&ch, SPELL_SUMMON, CLASS_GRAVEWARDEN));
  /* Healing, protection and dodge never are. */
  TEST_ASSERT_FALSE(can_remember(&ch, SPELL_HEAL, CLASS_GRAVEWARDEN));
  TEST_ASSERT_FALSE(can_remember(&ch, SKILL_DODGE, CLASS_GRAVEWARDEN));
  /* Learned above level 30. */
  TEST_ASSERT_FALSE(can_remember(&ch, SKILL_HIDE, CLASS_GRAVEWARDEN));
  /* The new class learns it as early. */
  TEST_ASSERT_FALSE(can_remember(&ch, SPELL_BLESS, CLASS_GRAVEWARDEN));
  TEST_ASSERT_TRUE(can_remember(&ch, SPELL_BLESS, CLASS_REAVER));
  /* What only a remort class has. */
  SET_SKILL(&ch, SPELL_SUNLANCE, 100);
  TEST_ASSERT_FALSE(can_remember(&ch, SPELL_SUNLANCE, CLASS_REAVER));
  /* Never learned at all. */
  SET_SKILL(&ch, SPELL_SUMMON, 0);
  TEST_ASSERT_FALSE(can_remember(&ch, SPELL_SUMMON, CLASS_GRAVEWARDEN));
}

static void test_remort_needs_the_last_level_and_the_place(void)
{
  GET_LEVEL(&ch) = REMORT_LEVEL - 1;
  say("begin");
  TEST_ASSERT_EQUAL_INT(CON_PLAYING, STATE(&desc));
  GET_LEVEL(&ch) = LVL_IMMORT;
  say("begin");
  TEST_ASSERT_EQUAL_INT(CON_PLAYING, STATE(&desc));
  GET_LEVEL(&ch) = REMORT_LEVEL;
  char_from_room(&ch);
  char_to_room(&ch, 1);
  say("begin");
  TEST_ASSERT_EQUAL_INT(CON_PLAYING, STATE(&desc));
  char_from_room(&ch);
  char_to_room(&ch, 0);
  say("");
  TEST_ASSERT_EQUAL_INT(CON_PLAYING, STATE(&desc));
  say("begin");
  TEST_ASSERT_EQUAL_INT(CON_REMORT, STATE(&desc));
}

static void test_cancelling_changes_nothing(void)
{
  say("begin");
  say("ascend");
  say("unbound");
  say("1");
  say("done");
  say("turn undead");
  say("summon");
  TEST_ASSERT_EQUAL_INT(STEP_CONFIRM, desc.remort->step);
  /* Nothing but the name will do. */
  say("yes");
  TEST_ASSERT_EQUAL_INT(CON_REMORT, STATE(&desc));
  say("cancel");
  TEST_ASSERT_EQUAL_INT(CON_PLAYING, STATE(&desc));
  TEST_ASSERT_NULL(desc.remort);
  TEST_ASSERT_FALSE(PLR_FLAGGED(&ch, PLR_WRITING));
  TEST_ASSERT_EQUAL_INT(REMORT_LEVEL, GET_LEVEL(&ch));
  TEST_ASSERT_EQUAL_INT(CLASS_CLERIC, GET_CLASS(&ch));
  TEST_ASSERT_EQUAL_INT(0, GET_REMORTS(&ch));
  TEST_ASSERT_EQUAL_INT(80, GET_SKILL(&ch, SPELL_HEAL));
}

static void test_a_path_keeps_to_its_own_races_and_classes(void)
{
  say("begin");
  say("yield");
  say("unbound");
  TEST_ASSERT_EQUAL_INT(STEP_RACE, desc.remort->step);
  say("4");
  TEST_ASSERT_EQUAL_INT(STEP_RACE, desc.remort->step);
  say("aasimar");
  TEST_ASSERT_EQUAL_INT(STEP_RACE, desc.remort->step);
  say("vampire");
  say("gravewarden");
  TEST_ASSERT_EQUAL_INT(STEP_CLASS, desc.remort->step);
  say("inquisitor");
  TEST_ASSERT_EQUAL_INT(STEP_CLASS, desc.remort->step);
  say("reaver");
  TEST_ASSERT_EQUAL_INT(STEP_SCORES, desc.remort->step);
}

static void test_the_hunters_want_dexterity_first(void)
{
  say("begin");
  say("yield");
  say("revenant");
  say("nightblade");
  TEST_ASSERT_EQUAL_INT(STEP_SCORES, desc.remort->step);
  TEST_ASSERT_EQUAL_INT(RACE_REVENANT, desc.remort->race);
  TEST_ASSERT_EQUAL_INT(16, desc.remort->scores[score_index(APPLY_DEX)]);
  TEST_ASSERT_EQUAL_INT(12, desc.remort->scores[score_index(APPLY_INT)]);
  say("cancel");
  say("begin");
  say("ascend");
  say("aasimar");
  say("inquisitor");
  TEST_ASSERT_EQUAL_INT(STEP_SCORES, desc.remort->step);
  TEST_ASSERT_EQUAL_INT(16, desc.remort->scores[score_index(APPLY_DEX)]);
  TEST_ASSERT_EQUAL_INT(12, desc.remort->scores[score_index(APPLY_WIS)]);
  say("cancel");
}

static void test_the_casters_want_what_their_mana_comes_from(void)
{
  say("begin");
  say("yield");
  say("vampire");
  say("warlock");
  TEST_ASSERT_EQUAL_INT(STEP_SCORES, desc.remort->step);
  TEST_ASSERT_EQUAL_INT(16, desc.remort->scores[score_index(APPLY_INT)]);
  TEST_ASSERT_EQUAL_INT(14, desc.remort->scores[score_index(APPLY_CON)]);
  say("cancel");
  say("begin");
  say("ascend");
  say("aasimar");
  say("dawncaller");
  TEST_ASSERT_EQUAL_INT(STEP_SCORES, desc.remort->step);
  TEST_ASSERT_EQUAL_INT(16, desc.remort->scores[score_index(APPLY_WIS)]);
  TEST_ASSERT_EQUAL_INT(14, desc.remort->scores[score_index(APPLY_INT)]);
  say("cancel");
}

static void test_both_paths_lead_to_the_balance(void)
{
  say("begin");
  say("yield");
  say("revenant");
  say("monk");
  TEST_ASSERT_EQUAL_INT(STEP_SCORES, desc.remort->step);
  TEST_ASSERT_EQUAL_INT(16, desc.remort->scores[score_index(APPLY_DEX)]);
  TEST_ASSERT_EQUAL_INT(14, desc.remort->scores[score_index(APPLY_WIS)]);
  say("cancel");
  say("begin");
  say("ascend");
  say("unbound");
  say("psion");
  TEST_ASSERT_EQUAL_INT(STEP_SCORES, desc.remort->step);
  TEST_ASSERT_EQUAL_INT(CLASS_PSION, desc.remort->chclass);
  TEST_ASSERT_EQUAL_INT(16, desc.remort->scores[score_index(APPLY_INT)]);
  TEST_ASSERT_EQUAL_INT(14, desc.remort->scores[score_index(APPLY_WIS)]);
  say("cancel");
}

static void test_birth_decides_the_neutral_races(void)
{
  say("begin");
  say("yield");
  say("ironwrought");
  TEST_ASSERT_EQUAL_INT(STEP_RACE, desc.remort->step);
  say("3");
  TEST_ASSERT_EQUAL_INT(RACE_HALF_TROLL, desc.remort->race);
  say("monk");
  TEST_ASSERT_EQUAL_INT(STEP_SCORES, desc.remort->step);
  say("cancel");

  GET_RACE(&ch) = RACE_WOOD_ELF;
  say("begin");
  say("ascend");
  say("half-troll");
  TEST_ASSERT_EQUAL_INT(STEP_RACE, desc.remort->step);
  say("glasswrought");
  TEST_ASSERT_EQUAL_INT(RACE_GLASSWROUGHT, desc.remort->race);
  say("cancel");

  /* It is the first life that counts, and not the last one. */
  GET_RACE(&ch) = RACE_VAMPIRE;
  GET_REMORTS(&ch) = 1;
  GET_FIRST_RACE(&ch) = RACE_BLUE_DRAGONBORN;
  say("begin");
  say("yield");
  say("dragonsouled");
  TEST_ASSERT_EQUAL_INT(RACE_DRAGONSOULED, desc.remort->race);
  say("cancel");
}

static void test_a_dragonsouled_chooses_a_score(void)
{
  GET_RACE(&ch) = RACE_RED_DRAGONBORN;
  say("begin");
  say("yield");
  say("dragonsouled");
  say("warlock");
  TEST_ASSERT_EQUAL_INT(STEP_RAISE, desc.remort->step);
  say("con");
  TEST_ASSERT_EQUAL_INT(STEP_RAISE, desc.remort->step);
  say("int");
  TEST_ASSERT_EQUAL_INT(STEP_SCORES, desc.remort->step);
  TEST_ASSERT_EQUAL_INT(2, chosen_bonus(&ch, desc.remort, APPLY_INT));
  TEST_ASSERT_EQUAL_INT(2, chosen_bonus(&ch, desc.remort, APPLY_CON));
  TEST_ASSERT_EQUAL_INT(RACE_RED_DRAGONBORN, GET_RACE(&ch));
  TEST_ASSERT_EQUAL_INT(APPLY_NONE, GET_HUMAN_SCORE(&ch));
  say("done");
  say("none");
  say("none");
  say("hero");
  TEST_ASSERT_EQUAL_INT(RACE_DRAGONSOULED, GET_RACE(&ch));
  TEST_ASSERT_EQUAL_INT(APPLY_INT, GET_HUMAN_SCORE(&ch));
  TEST_ASSERT_EQUAL_INT(18, GET_INT(&ch));
  TEST_ASSERT_EQUAL_INT(16, GET_CON(&ch));
}

static void become_gravewarden(void)
{
  say("begin");
  say("ascend");
  say("1");
  say("1");
  say("swap str con");
  say("done");
  say("dodge");
  TEST_ASSERT_EQUAL_INT(STEP_SKILL, desc.remort->step);
  say("turn undead");
  say("heal");
  TEST_ASSERT_EQUAL_INT(STEP_SPELL, desc.remort->step);
  say("summon");
  say("hero");
}

static void test_remort_starts_over(void)
{
  GET_GOLD(&ch) = 500;
  GET_BANK_GOLD(&ch) = 9000;
  GET_PRACTICES(&ch) = 12;
  GET_ALIGNMENT(&ch) = 700;
  houses = 1;
  become_gravewarden();

  TEST_ASSERT_EQUAL_INT(CON_PLAYING, STATE(&desc));
  TEST_ASSERT_EQUAL_INT(1, GET_LEVEL(&ch));
  TEST_ASSERT_EQUAL_INT(RACE_UNBOUND, GET_RACE(&ch));
  TEST_ASSERT_EQUAL_INT(CLASS_GRAVEWARDEN, GET_CLASS(&ch));
  TEST_ASSERT_EQUAL_INT(PATH_ASCENDED, GET_PATH(&ch));
  TEST_ASSERT_EQUAL_INT(1, GET_REMORTS(&ch));
  TEST_ASSERT_EQUAL_INT(RACE_HUMAN, GET_FIRST_RACE(&ch));
  TEST_ASSERT_EQUAL_INT(CLASS_CLERIC, GET_FIRST_CLASS(&ch));
  /* 14 and 16, swapped. */
  TEST_ASSERT_EQUAL_INT(14, ch.real_abils.str);
  TEST_ASSERT_EQUAL_INT(16, ch.real_abils.con);
  TEST_ASSERT_EQUAL_INT(13, ch.real_abils.wis);
  TEST_ASSERT_EQUAL_INT(15, GET_WIS(&ch));
  TEST_ASSERT_EQUAL_INT(0, GET_GOLD(&ch));
  TEST_ASSERT_EQUAL_INT(0, GET_BANK_GOLD(&ch));
  TEST_ASSERT_EQUAL_INT(0, houses);
  TEST_ASSERT_EQUAL_INT(0, GET_SKILL(&ch, SPELL_HEAL));
  TEST_ASSERT_EQUAL_INT(0, GET_SKILL(&ch, SPELL_SUMMON));
  TEST_ASSERT_EQUAL_INT(700, GET_ALIGNMENT(&ch));
  TEST_ASSERT_EQUAL_INT(1, IN_ROOM(&ch));
  TEST_ASSERT_TRUE(crash_saves > 0);
}

static void test_memories_come_back_at_their_level(void)
{
  become_gravewarden();
  TEST_ASSERT_EQUAL_INT(SKILL_TURN_UNDEAD, GET_REMEMBERED(&ch, 0).num);
  TEST_ASSERT_EQUAL_INT(2, GET_REMEMBERED(&ch, 0).level);
  TEST_ASSERT_EQUAL_INT(SPELL_SUMMON, GET_REMEMBERED(&ch, 1).num);
  recall_abilities(&ch, 2);
  TEST_ASSERT_EQUAL_INT(80, GET_SKILL(&ch, SKILL_TURN_UNDEAD));
  recall_abilities(&ch, 9);
  TEST_ASSERT_EQUAL_INT(0, GET_SKILL(&ch, SPELL_SUMMON));
  recall_abilities(&ch, 10);
  TEST_ASSERT_EQUAL_INT(80, GET_SKILL(&ch, SPELL_SUMMON));
}

static void test_a_second_remort_keeps_or_swaps(void)
{
  become_gravewarden();
  GET_LEVEL(&ch) = REMORT_LEVEL;
  char_from_room(&ch);
  char_to_room(&ch, 0);
  learn(SPELL_SMITE, "smite", CLASS_GRAVEWARDEN, 20);
  say("begin");
  say("yield");
  say("vampire");
  say("reaver");
  say("done");
  say("keep");
  say("smite");
  say("hero");
  TEST_ASSERT_EQUAL_INT(2, GET_REMORTS(&ch));
  TEST_ASSERT_EQUAL_INT(PATH_YIELDED, GET_PATH(&ch));
  TEST_ASSERT_EQUAL_INT(CLASS_CLERIC, GET_FIRST_CLASS(&ch));
  TEST_ASSERT_EQUAL_INT(RACE_HUMAN, GET_FIRST_RACE(&ch));
  TEST_ASSERT_EQUAL_INT(SKILL_TURN_UNDEAD, GET_REMEMBERED(&ch, 0).num);
  TEST_ASSERT_EQUAL_INT(2, GET_REMEMBERED(&ch, 0).level);
  TEST_ASSERT_EQUAL_INT(80, GET_REMEMBERED(&ch, 0).learned);
  TEST_ASSERT_EQUAL_INT(SPELL_SMITE, GET_REMEMBERED(&ch, 1).num);
  TEST_ASSERT_EQUAL_INT(20, GET_REMEMBERED(&ch, 1).level);
}

/* A class without spells remembers a second skill instead. */
static void test_a_class_without_spells_remembers_two_skills(void)
{
  GET_CLASS(&ch) = CLASS_WARRIOR;
  learn(SKILL_BASH, "bash", CLASS_WARRIOR, 12);
  learn(SKILL_RESCUE, "rescue", CLASS_WARRIOR, 3);
  say("begin");
  say("yield");
  say("1");
  say("1");
  say("done");
  say("bash");
  say("bash");
  TEST_ASSERT_EQUAL_INT(STEP_SPELL, desc.remort->step);
  say("rescue");
  say("hero");
  TEST_ASSERT_EQUAL_INT(SKILL_BASH, GET_REMEMBERED(&ch, 0).num);
  TEST_ASSERT_EQUAL_INT(SKILL_RESCUE, GET_REMEMBERED(&ch, 1).num);
}

static void test_remort_classes_use_no_shield(void)
{
  struct obj_data shield;
  struct char_data *who = &ch;

  memset(&shield, 0, sizeof(shield));
  SET_BIT_AR(GET_OBJ_WEAR(&shield), ITEM_WEAR_SHIELD);
  GET_CLASS(who) = CLASS_WARRIOR;
  TEST_ASSERT_FALSE(invalid_class(who, &shield));
  GET_CLASS(who) = CLASS_REAVER;
  TEST_ASSERT_TRUE(invalid_class(who, &shield));
  GET_CLASS(who) = CLASS_GRAVEWARDEN;
  TEST_ASSERT_TRUE(invalid_class(who, &shield));
  REMOVE_BIT_AR(GET_OBJ_WEAR(&shield), ITEM_WEAR_SHIELD);
  TEST_ASSERT_FALSE(invalid_class(who, &shield));
  SET_BIT_AR(GET_OBJ_EXTRA(&shield), ITEM_ANTI_GRAVEWARDEN);
  TEST_ASSERT_TRUE(invalid_class(who, &shield));
}

int main(void)
{
  UNITY_BEGIN();
  RUN_TEST(test_what_can_be_remembered);
  RUN_TEST(test_remort_needs_the_last_level_and_the_place);
  RUN_TEST(test_cancelling_changes_nothing);
  RUN_TEST(test_a_path_keeps_to_its_own_races_and_classes);
  RUN_TEST(test_the_hunters_want_dexterity_first);
  RUN_TEST(test_the_casters_want_what_their_mana_comes_from);
  RUN_TEST(test_both_paths_lead_to_the_balance);
  RUN_TEST(test_birth_decides_the_neutral_races);
  RUN_TEST(test_a_dragonsouled_chooses_a_score);
  RUN_TEST(test_remort_starts_over);
  RUN_TEST(test_memories_come_back_at_their_level);
  RUN_TEST(test_a_second_remort_keeps_or_swaps);
  RUN_TEST(test_a_class_without_spells_remembers_two_skills);
  RUN_TEST(test_remort_classes_use_no_shield);
  return UNITY_END();
}

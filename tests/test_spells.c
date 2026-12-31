/**
 * @file test_spells.c
 * Learning spells once, from a guildmaster or a scroll, and casting them
 * without ever failing: spell_parser.c and the guild in spec_procs.c.
 */

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "db.h"
#include "handler.h"
#include "interpreter.h"
#include "class.h"
#include "race.h"
#include "dg_scripts.h"
#include "spells.h"
#include "spec_procs.h"

extern FILE *logfile;
extern struct player_special_data dummy_mob;

SPECIAL(guild);

/* The spell effects and the script hooks, which these tests have no use for. */
struct zone_data *zone_table;
zone_rnum top_of_zone_table;

void perform_act(const char *orig, struct char_data *ch, struct obj_data *obj,
    void *vict_obj, struct char_data *to)
{ (void)orig; (void)ch; (void)obj; (void)vict_obj; (void)to; }

int cast_wtrigger(char_data *actor, char_data *vict, obj_data *obj, int spellnum)
{ (void)actor; (void)vict; (void)obj; (void)spellnum; return 1; }
int cast_otrigger(char_data *actor, obj_data *obj, int spellnum)
{ (void)actor; (void)obj; (void)spellnum; return 1; }
int cast_mtrigger(char_data *actor, char_data *ch, int spellnum)
{ (void)actor; (void)ch; (void)spellnum; return 1; }

#define NO_EFFECT(name) \
  ASPELL(name) { (void)level; (void)ch; (void)victim; (void)obj; }
NO_EFFECT(spell_create_water)
NO_EFFECT(spell_recall)
NO_EFFECT(spell_teleport)
NO_EFFECT(spell_summon)
NO_EFFECT(spell_locate_object)
NO_EFFECT(spell_charm)
NO_EFFECT(spell_identify)
NO_EFFECT(spell_enchant_weapon)
NO_EFFECT(spell_detect_poison)

int mag_damage(int level, struct char_data *ch, struct char_data *victim, int spellnum, int savetype)
{ (void)level; (void)ch; (void)victim; (void)spellnum; (void)savetype; return 0; }
int mag_multi(int level, struct char_data *ch, struct char_data *victim, int spellnum, int savetype)
{ (void)level; (void)ch; (void)victim; (void)spellnum; (void)savetype; return 0; }
void mag_affects(int level, struct char_data *ch, struct char_data *victim, int spellnum, int savetype)
{ (void)level; (void)ch; (void)victim; (void)spellnum; (void)savetype; }
void mag_points(int level, struct char_data *ch, struct char_data *victim, int spellnum, int savetype)
{ (void)level; (void)ch; (void)victim; (void)spellnum; (void)savetype; }

void mag_unaffects(int level, struct char_data *ch, struct char_data *victim, int spellnum, int type)
{ (void)level; (void)ch; (void)victim; (void)spellnum; (void)type; }
void mag_alter_objs(int level, struct char_data *ch, struct obj_data *obj, int spellnum, int type)
{ (void)level; (void)ch; (void)obj; (void)spellnum; (void)type; }
void mag_summons(int level, struct char_data *ch, struct obj_data *obj, int spellnum, int savetype)
{ (void)level; (void)ch; (void)obj; (void)spellnum; (void)savetype; }
void mag_groups(int level, struct char_data *ch, int spellnum, int savetype)
{ (void)level; (void)ch; (void)spellnum; (void)savetype; }
void mag_masses(int level, struct char_data *ch, int spellnum, int savetype)
{ (void)level; (void)ch; (void)spellnum; (void)savetype; }
void mag_areas(int level, struct char_data *ch, int spellnum, int savetype)
{ (void)level; (void)ch; (void)spellnum; (void)savetype; }
void mag_creations(int level, struct char_data *ch, int spellnum)
{ (void)level; (void)ch; (void)spellnum; }
void mag_rooms(int level, struct char_data *ch, int spellnum)
{ (void)level; (void)ch; (void)spellnum; }
void begin_rescue_action(void) { }
void end_rescue_action(void) { }

static struct room_data rooms[1];
static struct zone_data zones[1];
static struct char_data student;
static struct player_special_data student_specials;
static struct descriptor_data desc;
static struct command_info commands[] = {
  { "practice", "pr", POS_RESTING, NULL, 1, 0 },
  { "learn", "lear", POS_RESTING, NULL, 1, 0 },
  { "look", "l", POS_RESTING, NULL, 0, 0 },
  { "\n", "zzz", 0, NULL, 0, 0 }
};
static struct char_data *master;
static struct char_data master_mob;

void setUp(void)
{
  logfile = stdout;

  memset(rooms, 0, sizeof(rooms));
  memset(zones, 0, sizeof(zones));
  rooms[0].number = 3001;
  world = rooms;
  top_of_world = 0;
  zone_table = zones;
  top_of_zone_table = 0;

  mag_assign_spells();
  init_spell_levels();

  memset(&student, 0, sizeof(student));
  memset(&student_specials, 0, sizeof(student_specials));
  memset(&desc, 0, sizeof(desc));
  student.player_specials = &student_specials;
  student.player.name = "Student";
  student.desc = &desc;
  desc.character = &student;
  GET_CLASS(&student) = CLASS_MAGIC_USER;
  GET_LEVEL(&student) = 15;
  GET_POS(&student) = POS_STANDING;
  GET_HIT(&student) = student.points.max_hit = 100;
  GET_MANA(&student) = student.points.max_mana = 1000;
  rooms[0].people = &student;

  memset(&master_mob, 0, sizeof(master_mob));
  SET_BIT_AR(MOB_FLAGS(&master_mob), MOB_ISNPC);
  master_mob.player_specials = &dummy_mob;
  master = &master_mob;

  complete_cmd_info = commands;
}

void tearDown(void) { logfile = NULL; }

/* Give the guildmaster a command, the way the command interpreter does. */
static int at_guild(int cmd, const char *argument)
{
  char buf[MAX_INPUT_LENGTH];

  strlcpy(buf, argument, sizeof(buf));
  return guild(&student, master, cmd, buf);
}

static void cast(const char *argument)
{
  char buf[MAX_INPUT_LENGTH];

  strlcpy(buf, argument, sizeof(buf));
  do_cast(&student, buf, 0, 0);
}

static struct obj_data *give_scroll(int first, int second, int third)
{
  struct obj_data *scroll = calloc(1, sizeof(*scroll));

  TEST_ASSERT_NOT_NULL(scroll);
  scroll->item_number = NOTHING;
  IN_ROOM(scroll) = NOWHERE;
  scroll->next = object_list;
  object_list = scroll;
  scroll->name = strdup("scroll");
  scroll->short_description = strdup("a scroll");
  GET_OBJ_TYPE(scroll) = ITEM_SCROLL;
  GET_OBJ_VAL(scroll, 0) = 10;
  GET_OBJ_VAL(scroll, 1) = first;
  GET_OBJ_VAL(scroll, 2) = second;
  GET_OBJ_VAL(scroll, 3) = third;
  obj_to_char(scroll, &student);
  return scroll;
}

/* The blank scroll that scribing writes on. */
struct obj_data *read_object(obj_vnum nr, int type)
{
  struct obj_data *scroll = give_scroll(-1, -1, -1);

  (void)type;
  TEST_ASSERT_EQUAL_INT(SCRIBED_SCROLL_VNUM, nr);
  obj_from_char(scroll);
  return scroll;
}

static void study(void)
{
  char buf[] = "scroll";

  do_study(&student, buf, 0, 0);
}

static void drop_scroll(void)
{
  while (student.carrying)
    extract_obj(student.carrying);
}

static void test_price_follows_the_level_of_the_spell(void)
{
  TEST_ASSERT_EQUAL_INT(0, spell_learn_cost(&student, SPELL_MAGIC_MISSILE));
  TEST_ASSERT_EQUAL_INT(100, spell_learn_cost(&student, SPELL_DETECT_MAGIC));
  TEST_ASSERT_EQUAL_INT(750, spell_learn_cost(&student, SPELL_FIREBALL));
}

static void test_guildmaster_teaches_a_spell_for_gold(void)
{
  GET_GOLD(&student) = 800;
  GET_PRACTICES(&student) = 0;

  TEST_ASSERT_TRUE(at_guild(1, " fireball"));
  TEST_ASSERT_GREATER_THAN_INT(0, GET_SKILL(&student, SPELL_FIREBALL));
  TEST_ASSERT_EQUAL_INT(50, GET_GOLD(&student));
}

static void test_guildmaster_takes_practice_and_quotes_too(void)
{
  TEST_ASSERT_TRUE(at_guild(0, " 'magic missile'"));
  TEST_ASSERT_GREATER_THAN_INT(0, GET_SKILL(&student, SPELL_MAGIC_MISSILE));
}

static void test_guildmaster_refuses_without_enough_gold(void)
{
  GET_GOLD(&student) = 749;

  TEST_ASSERT_TRUE(at_guild(1, " fireball"));
  TEST_ASSERT_EQUAL_INT(0, GET_SKILL(&student, SPELL_FIREBALL));
  TEST_ASSERT_EQUAL_INT(749, GET_GOLD(&student));
}

static void test_a_known_spell_is_not_charged_for_again(void)
{
  GET_GOLD(&student) = 1000;
  SET_SKILL(&student, SPELL_FIREBALL, 25);  /* partly practiced in the old game */

  at_guild(1, " fireball");
  TEST_ASSERT_EQUAL_INT(1000, GET_GOLD(&student));
}

static void test_guildmaster_refuses_spells_out_of_reach(void)
{
  GET_GOLD(&student) = 100000;

  at_guild(1, " clone");       /* level 30 */
  at_guild(1, " cure light");  /* clerics only */
  TEST_ASSERT_EQUAL_INT(0, GET_SKILL(&student, SPELL_CLONE));
  TEST_ASSERT_EQUAL_INT(0, GET_SKILL(&student, SPELL_CURE_LIGHT));
  TEST_ASSERT_EQUAL_INT(100000, GET_GOLD(&student));
}

static void test_skills_still_take_practice_sessions(void)
{
  GET_CLASS(&student) = CLASS_WARRIOR;
  GET_GOLD(&student) = 1000;
  GET_PRACTICES(&student) = 1;
  student.aff_abils.intel = 13;

  at_guild(0, " kick");
  TEST_ASSERT_EQUAL_INT(0, GET_PRACTICES(&student));
  TEST_ASSERT_EQUAL_INT(1000, GET_GOLD(&student));
  TEST_ASSERT_TRUE(GET_SKILL(&student, SKILL_KICK) > 0 && GET_SKILL(&student, SKILL_KICK) < 80);

  at_guild(0, " bash");  /* no sessions left */
  TEST_ASSERT_EQUAL_INT(0, GET_SKILL(&student, SKILL_BASH));
}

static void test_every_class_practices_skills_up_to_its_own_limit(void)
{
  const int limits[][2] = {
    { CLASS_MAGIC_USER, 75 }, { CLASS_CLERIC, 75 }, { CLASS_THIEF, 85 }, { CLASS_WARRIOR, 80 }
  };
  size_t i;
  int session;

  for (i = 0; i < sizeof(limits) / sizeof(limits[0]); i++) {
    GET_CLASS(&student) = limits[i][0];
    GET_PRACTICES(&student) = 10;
    SET_SKILL(&student, SKILL_BANDAGE, 0);

    at_guild(0, " bandage");
    TEST_ASSERT_EQUAL_INT(15, GET_SKILL(&student, SKILL_BANDAGE));
    for (session = 0; session < 9; session++)
      at_guild(0, " bandage");
    TEST_ASSERT_EQUAL_INT(limits[i][1], GET_SKILL(&student, SKILL_BANDAGE));
    /* A session is only used while there is something left to learn. */
    TEST_ASSERT_EQUAL_INT(10 - (limits[i][1] + 14) / 15, GET_PRACTICES(&student));
  }
}

static void test_attack_skill_levels(void)
{
  static const int levels[][3] = {
    { SKILL_SECOND_ATTACK, CLASS_WARRIOR, 6 }, { SKILL_SECOND_ATTACK, CLASS_THIEF, 9 },
    { SKILL_SECOND_ATTACK, CLASS_CLERIC, 16 }, { SKILL_THIRD_ATTACK, CLASS_WARRIOR, 14 },
    { SKILL_THIRD_ATTACK, CLASS_THIEF, 19 }, { SKILL_FOURTH_ATTACK, CLASS_WARRIOR, 24 },
    { SKILL_SLASHING, CLASS_WARRIOR, 4 }, { SKILL_PIERCING, CLASS_WARRIOR, 4 },
    { SKILL_BLUDGEONING, CLASS_WARRIOR, 4 }, { SKILL_PIERCING, CLASS_THIEF, 13 },
    { SKILL_BLUDGEONING, CLASS_CLERIC, 6 },
    { SKILL_CIRCLE, CLASS_THIEF, 7 }, { SKILL_SECOND_BACKSTAB, CLASS_THIEF, 18 },
    { SKILL_EVADE, CLASS_MAGIC_USER, 12 }, { SKILL_EVADE, CLASS_THIEF, 14 },
    { SKILL_DODGE, CLASS_THIEF, 8 }, { SPELL_EARTHQUAKE, CLASS_CLERIC, 8 },
    { SKILL_SHIELD_BLOCK, CLASS_CLERIC, 8 }, { SKILL_PARRY, CLASS_WARRIOR, 10 },
    { SKILL_DISARM, CLASS_WARRIOR, 20 },
    { SKILL_TREAT_POISON, CLASS_THIEF, 11 }, { SKILL_TREAT_POISON, CLASS_WARRIOR, 13 },
    { SKILL_POISON_BLADE, CLASS_THIEF, 16 },
    { SKILL_SCOUT, CLASS_THIEF, 7 },
    { SKILL_SHARPEN_BLADE, CLASS_WARRIOR, 5 }, { SKILL_SHARPEN_BLADE, CLASS_THIEF, 8 },
    { SKILL_ARCANE_LORE, CLASS_MAGIC_USER, 6 }, { SKILL_SCRIBE_SCROLL, CLASS_MAGIC_USER, 15 },
    { SKILL_ENHANCED_DAMAGE, CLASS_WARRIOR, 15 }, { SKILL_TAUNT, CLASS_WARRIOR, 18 },
    { SKILL_FEINT, CLASS_WARRIOR, 22 }, { SKILL_FEINT, CLASS_THIEF, 20 },
    { SKILL_CLEAVE, CLASS_WARRIOR, 26 }, { SKILL_COUNTER_ATTACK, CLASS_WARRIOR, 28 },
    { SKILL_COUNTER_ATTACK, CLASS_THIEF, 32 }, { SKILL_SECOND_WIND, CLASS_WARRIOR, 31 },
    { SKILL_EXECUTE, CLASS_WARRIOR, 40 }, { SKILL_DIRTY_TRICK, CLASS_THIEF, 20 },
    { SKILL_CRIPPLING_STRIKE, CLASS_THIEF, 28 }, { SKILL_VANISH, CLASS_THIEF, 35 },
    { SKILL_TWO_WEAPON, CLASS_THIEF, 38 }, { SPELL_MIRROR_IMAGE, CLASS_MAGIC_USER, 18 },
    { SPELL_SLOW, CLASS_MAGIC_USER, 26 }, { SKILL_ARCANE_FOCUS, CLASS_MAGIC_USER, 31 },
    { SPELL_HASTE, CLASS_MAGIC_USER, 34 }, { SPELL_DISINTEGRATE, CLASS_MAGIC_USER, 42 },
    { SKILL_TURN_UNDEAD, CLASS_CLERIC, 28 }, { SPELL_HOLY_WORD, CLASS_CLERIC, 44 },
    { SPELL_SMITE, CLASS_CLERIC, 14 }, { SPELL_POWER_WORD_PAIN, CLASS_CLERIC, 31 },
    { SPELL_POWER_WORD_STUN, CLASS_CLERIC, 41 }, { SPELL_POWER_WORD_KILL, CLASS_CLERIC, 47 },
    { SPELL_MAGIC_ARMOR, CLASS_MAGIC_USER, 17 }, { SPELL_ARCANE_ARMOR, CLASS_MAGIC_USER, 33 }
  };
  size_t i;

  for (i = 0; i < sizeof(levels) / sizeof(levels[0]); i++)
    TEST_ASSERT_EQUAL_INT(levels[i][2], spell_info[levels[i][0]].min_level[levels[i][1]]);
  TEST_ASSERT_GREATER_OR_EQUAL_INT(LVL_IMMORT, spell_info[SKILL_FOURTH_ATTACK].min_level[CLASS_THIEF]);
  TEST_ASSERT_GREATER_OR_EQUAL_INT(LVL_IMMORT, spell_info[SKILL_SECOND_ATTACK].min_level[CLASS_MAGIC_USER]);
  TEST_ASSERT_GREATER_OR_EQUAL_INT(LVL_IMMORT, spell_info[SKILL_TREAT_POISON].min_level[CLASS_MAGIC_USER]);
  TEST_ASSERT_GREATER_OR_EQUAL_INT(LVL_IMMORT, spell_info[SKILL_SCOUT].min_level[CLASS_WARRIOR]);
  TEST_ASSERT_GREATER_OR_EQUAL_INT(LVL_IMMORT, spell_info[SKILL_DODGE].min_level[CLASS_MAGIC_USER]);
}

static void test_sessions_earned_each_level(void)
{
  student.real_abils.wis = 18;
  TEST_ASSERT_EQUAL_INT(5, practices_per_level(&student));
  student.real_abils.wis = 8;
  TEST_ASSERT_EQUAL_INT(2, practices_per_level(&student));
  GET_CLASS(&student) = CLASS_WARRIOR;
  TEST_ASSERT_EQUAL_INT(3, practices_per_level(&student));
  GET_CLASS(&student) = CLASS_THIEF;
  TEST_ASSERT_EQUAL_INT(3, practices_per_level(&student));
}

static void test_meditating_doubles_the_mana_of_resting(void)
{
  int resting, share = 10;  /* 5% of the maximum comes back whatever you do */

  GET_MAX_MANA(&student) = 200;
  GET_COND(&student, HUNGER) = GET_COND(&student, THIRST) = 24;
  GET_POS(&student) = POS_RESTING;
  resting = mana_gain(&student);
  student.char_specials.meditating = TRUE;
  TEST_ASSERT_EQUAL_INT(2 * (resting - share) + share, mana_gain(&student));

  /* The mark means nothing once up. */
  GET_POS(&student) = POS_STANDING;
  TEST_ASSERT_LESS_THAN_INT(resting, mana_gain(&student));
}

static void test_studying_a_scroll_teaches_it_and_uses_it_up(void)
{
  give_scroll(SPELL_FIREBALL, SPELL_BLESS, SPELL_CLONE);

  study();
  TEST_ASSERT_GREATER_THAN_INT(0, GET_SKILL(&student, SPELL_FIREBALL));
  TEST_ASSERT_EQUAL_INT(0, GET_SKILL(&student, SPELL_BLESS));  /* clerics only */
  TEST_ASSERT_EQUAL_INT(0, GET_SKILL(&student, SPELL_CLONE));  /* level 30 */
  TEST_ASSERT_NULL(student.carrying);
}

static void test_a_scroll_with_nothing_to_teach_is_kept(void)
{
  struct obj_data *scroll = give_scroll(SPELL_FIREBALL, -1, -1);

  SET_SKILL(&student, SPELL_FIREBALL, 100);
  study();
  TEST_ASSERT_EQUAL_PTR(scroll, student.carrying);
  drop_scroll();

  scroll = give_scroll(SPELL_CLONE, SPELL_HEAL, 0);
  study();
  TEST_ASSERT_EQUAL_PTR(scroll, student.carrying);
  drop_scroll();
}

static void test_a_known_spell_never_fails(void)
{
  int i;

  SET_SKILL(&student, SPELL_ARMOR, 1);
  for (i = 0; i < 500; i++) {
    GET_MANA(&student) = 1000;
    cast(" 'armor'");
    TEST_ASSERT_EQUAL_INT(985, GET_MANA(&student));  /* a failure cost half */
  }
}

static void test_casting_still_needs_the_mana_and_the_spell(void)
{
  SET_SKILL(&student, SPELL_ARMOR, 100);
  GET_MANA(&student) = 14;
  cast(" 'armor'");
  TEST_ASSERT_EQUAL_INT(14, GET_MANA(&student));

  GET_MANA(&student) = 1000;
  cast(" 'strength'");  /* in reach, but not learned */
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(&student));
}

static void test_who_gets_the_spells_that_changed_hands(void)
{
  TEST_ASSERT_EQUAL_INT(21, spell_info[SPELL_TELEPORT].min_level[CLASS_MAGIC_USER]);
  TEST_ASSERT_EQUAL_INT(13, spell_info[SPELL_WATERWALK].min_level[CLASS_CLERIC]);
  TEST_ASSERT_EQUAL_INT(20, spell_info[SPELL_GROUP_RECALL].min_level[CLASS_CLERIC]);
  TEST_ASSERT_GREATER_OR_EQUAL_INT(LVL_IMMORT, spell_info[SPELL_CONTROL_WEATHER].min_level[CLASS_CLERIC]);
  TEST_ASSERT_FALSE(is_spell(SPELL_VENTRILOQUATE));
}

static void test_who_gets_the_new_spells(void)
{
  TEST_ASSERT_EQUAL_INT(8, spell_info[SPELL_SCORCHING_RAY].min_level[CLASS_MAGIC_USER]);
  TEST_ASSERT_EQUAL_INT(19, spell_info[SPELL_ICE_STORM].min_level[CLASS_MAGIC_USER]);
  TEST_ASSERT_EQUAL_INT(24, spell_info[SPELL_CHAIN_LIGHTNING].min_level[CLASS_MAGIC_USER]);
  TEST_ASSERT_EQUAL_INT(21, spell_info[SPELL_FLAME_STRIKE].min_level[CLASS_CLERIC]);
}

static void test_teleport_is_for_the_caster_alone(void)
{
  TEST_ASSERT_TRUE(IS_SET(spell_info[SPELL_TELEPORT].targets, TAR_SELF_ONLY));
}

static void scribe(const char *argument)
{
  char buf[MAX_INPUT_LENGTH];

  strlcpy(buf, argument, sizeof(buf));
  do_scribe(&student, buf, 0, 0);
}

static void test_scribing_writes_a_known_spell_on_a_scroll(void)
{
  int level = spell_info[SPELL_FIREBALL].min_level[CLASS_MAGIC_USER];

  student.aff_abils.str = student.aff_abils.dex = 15;
  SET_SKILL(&student, SKILL_SCRIBE_SCROLL, 101);
  GET_GOLD(&student) = 10000;

  /* Not a spell the student knows. */
  scribe(" fireball");
  TEST_ASSERT_NULL(student.carrying);
  TEST_ASSERT_EQUAL_INT(10000, GET_GOLD(&student));

  SET_SKILL(&student, SPELL_FIREBALL, 100);
  scribe(" 'fireball'");
  TEST_ASSERT_NOT_NULL(student.carrying);
  TEST_ASSERT_EQUAL_STRING("a scroll of fireball", student.carrying->short_description);
  TEST_ASSERT_EQUAL_INT(GET_LEVEL(&student), GET_OBJ_VAL(student.carrying, 0));
  TEST_ASSERT_EQUAL_INT(SPELL_FIREBALL, GET_OBJ_VAL(student.carrying, 1));
  TEST_ASSERT_EQUAL_INT(10000 - 25 * level, GET_GOLD(&student));
  TEST_ASSERT_LESS_THAN_INT(1000, GET_MANA(&student));

  /* Whoever gets it can learn the spell from it. */
  SET_SKILL(&student, SPELL_FIREBALL, 0);
  study();
  TEST_ASSERT_GREATER_THAN_INT(0, GET_SKILL(&student, SPELL_FIREBALL));
  TEST_ASSERT_NULL(student.carrying);
}

static void test_a_failed_scroll_costs_half_the_gold(void)
{
  int level = spell_info[SPELL_FIREBALL].min_level[CLASS_MAGIC_USER];

  student.aff_abils.str = student.aff_abils.dex = 15;
  SET_SKILL(&student, SPELL_FIREBALL, 100);
  SET_SKILL(&student, SKILL_SCRIBE_SCROLL, -1);
  GET_GOLD(&student) = 10000;
  scribe(" fireball");
  TEST_ASSERT_NULL(student.carrying);
  TEST_ASSERT_EQUAL_INT(10000 - 25 * level / 2, GET_GOLD(&student));
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(&student));

  /* Too little gold or mana costs nothing. */
  SET_SKILL(&student, SKILL_SCRIBE_SCROLL, 101);
  GET_GOLD(&student) = 25 * level - 1;
  scribe(" fireball");
  TEST_ASSERT_EQUAL_INT(25 * level - 1, GET_GOLD(&student));
  GET_GOLD(&student) = 10000;
  GET_MANA(&student) = 0;
  scribe(" fireball");
  TEST_ASSERT_EQUAL_INT(10000, GET_GOLD(&student));
  TEST_ASSERT_NULL(student.carrying);
}

/* A warrior learns no spells, so everything here comes from the race. */
static void test_a_race_gives_any_class_its_spells(void)
{
  int spell = SPELL_DARKNESS;

  GET_CLASS(&student) = CLASS_WARRIOR;
  GET_RACE(&student) = RACE_DROW;
  GET_LEVEL(&student) = 7;
  cast(" 'darkness'");
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(&student));

  GET_LEVEL(&student) = 8;
  TEST_ASSERT_TRUE(knows_spell(&student, spell));
  TEST_ASSERT_FALSE(class_knows_spell(&student, spell));
  cast(" 'darkness'");
  TEST_ASSERT_EQUAL_INT(1000 - spell_info[spell].mana_max, GET_MANA(&student));

  /* Another race loses it again, with nothing left behind. */
  GET_RACE(&student) = RACE_HUMAN;
  TEST_ASSERT_FALSE(knows_spell(&student, spell));
}

static void test_a_racial_spell_never_gets_cheaper(void)
{
  int spell = SPELL_INVISIBLE;

  GET_RACE(&student) = RACE_DROW;
  GET_CLASS(&student) = CLASS_WARRIOR;
  GET_LEVEL(&student) = LVL_IMMORT - 1;
  TEST_ASSERT_EQUAL_INT(spell_info[spell].mana_max, mag_manacost(&student, spell));

  /* Learned through the class as well, it costs what it costs the class. */
  GET_CLASS(&student) = CLASS_MAGIC_USER;
  TEST_ASSERT_EQUAL_INT(spell_info[spell].mana_max, mag_manacost(&student, spell));
  SET_SKILL(&student, spell, 100);
  GET_LEVEL(&student) = 30;
  TEST_ASSERT_EQUAL_INT(spell_info[spell].mana_min, mag_manacost(&student, spell));
}

static void test_mage_spells_get_cheaper_above_level_30(void)
{
  int spell = SPELL_INVISIBLE, cost = spell_info[SPELL_INVISIBLE].mana_min;

  GET_RACE(&student) = RACE_HUMAN;
  GET_CLASS(&student) = CLASS_MAGIC_USER;
  SET_SKILL(&student, spell, 100);
  GET_LEVEL(&student) = 30;
  TEST_ASSERT_EQUAL_INT(cost, mag_manacost(&student, spell));
  GET_LEVEL(&student) = 35;
  TEST_ASSERT_EQUAL_INT(cost * 100 / 125, mag_manacost(&student, spell));
  GET_LEVEL(&student) = 40;
  TEST_ASSERT_EQUAL_INT(cost * 100 / 150, mag_manacost(&student, spell));
  GET_LEVEL(&student) = 50;
  TEST_ASSERT_EQUAL_INT(cost * 100 / 150, mag_manacost(&student, spell));
}

static void test_a_guildmaster_still_teaches_a_racial_spell(void)
{
  GET_RACE(&student) = RACE_DROW;
  GET_GOLD(&student) = 100000;
  at_guild(1, " invisibility");
  TEST_ASSERT_TRUE(class_knows_spell(&student, SPELL_INVISIBLE));
  TEST_ASSERT_LESS_THAN_INT(100000, GET_GOLD(&student));
}

static void test_a_racial_spell_cannot_be_scribed(void)
{
  student.aff_abils.str = student.aff_abils.dex = 15;
  GET_CLASS(&student) = CLASS_CLERIC;
  GET_RACE(&student) = RACE_DROW;
  SET_SKILL(&student, SKILL_SCRIBE_SCROLL, 101);
  GET_GOLD(&student) = 10000;
  scribe(" faerie fire");
  TEST_ASSERT_NULL(student.carrying);
  TEST_ASSERT_EQUAL_INT(10000, GET_GOLD(&student));
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(&student));
}

static void test_no_class_learns_faerie_fire(void)
{
  int class;

  for (class = 0; class < NUM_CLASSES; class++)
    TEST_ASSERT_GREATER_OR_EQUAL_INT(LVL_IMMORT, spell_info[SPELL_FAERIE_FIRE].min_level[class]);
}

int main(void)
{
  UNITY_BEGIN();
  RUN_TEST(test_price_follows_the_level_of_the_spell);
  RUN_TEST(test_guildmaster_teaches_a_spell_for_gold);
  RUN_TEST(test_guildmaster_takes_practice_and_quotes_too);
  RUN_TEST(test_guildmaster_refuses_without_enough_gold);
  RUN_TEST(test_a_known_spell_is_not_charged_for_again);
  RUN_TEST(test_guildmaster_refuses_spells_out_of_reach);
  RUN_TEST(test_skills_still_take_practice_sessions);
  RUN_TEST(test_every_class_practices_skills_up_to_its_own_limit);
  RUN_TEST(test_sessions_earned_each_level);
  RUN_TEST(test_attack_skill_levels);
  RUN_TEST(test_meditating_doubles_the_mana_of_resting);
  RUN_TEST(test_studying_a_scroll_teaches_it_and_uses_it_up);
  RUN_TEST(test_a_scroll_with_nothing_to_teach_is_kept);
  RUN_TEST(test_a_known_spell_never_fails);
  RUN_TEST(test_casting_still_needs_the_mana_and_the_spell);
  RUN_TEST(test_who_gets_the_spells_that_changed_hands);
  RUN_TEST(test_who_gets_the_new_spells);
  RUN_TEST(test_teleport_is_for_the_caster_alone);
  RUN_TEST(test_scribing_writes_a_known_spell_on_a_scroll);
  RUN_TEST(test_a_failed_scroll_costs_half_the_gold);
  RUN_TEST(test_a_race_gives_any_class_its_spells);
  RUN_TEST(test_a_racial_spell_never_gets_cheaper);
  RUN_TEST(test_mage_spells_get_cheaper_above_level_30);
  RUN_TEST(test_a_guildmaster_still_teaches_a_racial_spell);
  RUN_TEST(test_a_racial_spell_cannot_be_scribed);
  RUN_TEST(test_no_class_learns_faerie_fire);
  return UNITY_END();
}

/**
 * @file test_potion.c
 * Unit tests for potion poisoning (src/potion.c), by way of quaffing potions
 * (src/spell_parser.c).
 */

#include <string.h>

#include "unity.h"

#include "../src/potion.c"
#include "class.h"
#include "dg_scripts.h"
#include "fight.h"
#include "mud_event.h"

extern FILE *logfile;

void reboot_wizlists(void) { }

/* What magic.c and spell_parser.c would reach for in the running game. */
void begin_rescue_action(void) { }
void end_rescue_action(void) { }
void check_rescue_on_recovery(struct char_data *c, struct char_data *patient, int old_position)
{ (void)c; (void)patient; (void)old_position; }
void update_pos(struct char_data *victim) { (void)victim; }
void stabilize(struct char_data *c) { (void)c; }
void stun_char(struct char_data *c, int rounds) { (void)c; (void)rounds; }
void use_action(struct char_data *c) { (void)c; }
void set_fighting(struct char_data *c, struct char_data *vict) { (void)c; (void)vict; }
bool ranged_touch(struct char_data *c, struct char_data *victim) { (void)c; (void)victim; return FALSE; }
bool pk_allowed(struct char_data *c, struct char_data *victim) { (void)c; (void)victim; return FALSE; }
int damage(struct char_data *c, struct char_data *victim, int dam, int attacktype)
{ (void)c; (void)victim; (void)dam; (void)attacktype; return 0; }
struct obj_data *read_object(obj_vnum nr, int type) { (void)nr; (void)type; return NULL; }
struct char_data *read_mobile(mob_vnum nr, int type) { (void)nr; (void)type; return NULL; }
struct mud_event_data *new_mud_event(event_id id, void *owner, char *variables)
{ (void)id; (void)owner; (void)variables; return NULL; }
void attach_mud_event(struct mud_event_data *event, long time) { (void)event; (void)time; }
void assign_powers(void) { }
void assign_gifts(void) { }
void load_otrigger(obj_data *obj) { (void)obj; }
void load_mtrigger(char_data *c) { (void)c; }
int cast_wtrigger(char_data *actor, char_data *vict, obj_data *obj, int spellnum)
{ (void)actor; (void)vict; (void)obj; (void)spellnum; return 1; }
int cast_mtrigger(char_data *actor, char_data *c, int spellnum)
{ (void)actor; (void)c; (void)spellnum; return 1; }
int cast_otrigger(char_data *actor, obj_data *obj, int spellnum)
{ (void)actor; (void)obj; (void)spellnum; return 1; }
int consume_otrigger(obj_data *obj, char_data *actor, int cmd)
{ (void)obj; (void)actor; (void)cmd; return 1; }
#define NO_SPELL(name) ASPELL(name) { (void)level; (void)ch; (void)victim; (void)obj; }
NO_SPELL(spell_charm)
NO_SPELL(spell_create_water)
NO_SPELL(spell_detect_poison)
NO_SPELL(spell_enchant_weapon)
NO_SPELL(spell_identify)
NO_SPELL(spell_locate_object)
NO_SPELL(spell_recall)
NO_SPELL(spell_summon)
NO_SPELL(spell_teleport)

static struct char_data ch;
static struct player_special_data player;
static struct room_data room;

void setUp(void)
{
  int i;

  logfile = stderr;
  circle_srandom(7);
  mag_assign_spells();
  memset(&ch, 0, sizeof(ch));
  memset(&player, 0, sizeof(player));
  memset(&room, 0, sizeof(room));
  world = &room;
  top_of_world = 0;
  room.people = &ch;

  ch.player_specials = &player;
  ch.player.name = "Drinker";
  IN_ROOM(&ch) = 0;
  GET_LEVEL(&ch) = 20;
  GET_CLASS(&ch) = CLASS_WARRIOR;
  GET_POS(&ch) = POS_STANDING;
  for (i = 0; i < NUM_ABILITIES; i++)
    *ability_score(&ch.real_abils, i) = 10;
  ch.aff_abils = ch.real_abils;
  GET_MAX_HIT(&ch) = 200;
  GET_HIT(&ch) = 100;
  GET_MAX_MANA(&ch) = 200;
  GET_MANA(&ch) = 10;
}

void tearDown(void)
{
  while (ch.affected)
    affect_remove(&ch, ch.affected);
}

static struct obj_data *potion(int level, int one, int two, int three)
{
  struct obj_data *obj;

  CREATE(obj, struct obj_data, 1);
  obj->item_number = NOTHING;
  IN_ROOM(obj) = NOWHERE;
  GET_OBJ_TYPE(obj) = ITEM_POTION;
  obj->name = strdup("potion");
  obj->short_description = strdup("a potion");
  GET_OBJ_VAL(obj, 0) = level;
  GET_OBJ_VAL(obj, 1) = one;
  GET_OBJ_VAL(obj, 2) = two;
  GET_OBJ_VAL(obj, 3) = three;
  obj->next = object_list;
  object_list = obj;
  return obj;
}

static int tier_of(int level, int one, int two, int three)
{
  struct obj_data obj;

  memset(&obj, 0, sizeof(obj));
  GET_OBJ_VAL(&obj, 0) = level;
  GET_OBJ_VAL(&obj, 1) = one;
  GET_OBJ_VAL(&obj, 2) = two;
  GET_OBJ_VAL(&obj, 3) = three;
  return potion_tier(&obj);
}

/* TRUE if there is nothing left of the potion. */
static bool quaff(int level, int one, int two, int three)
{
  struct obj_data *obj = potion(level, one, two, three);

  obj_to_char(obj, &ch);
  mag_objectmagic(&ch, obj, "");
  if (!ch.carrying)
    return TRUE;
  extract_obj(ch.carrying);
  return FALSE;
}

static bool quaff_healing(void)
{
  return quaff(10, SPELL_CURE_LIGHT, SPELL_CURE_LIGHT, SPELL_CURE_LIGHT);
}

/* As if so many had been drunk just now. */
static void have_drunk(int potions)
{
  int i;

  for (i = 0; i < POTION_MEMORY; i++)
    GET_POTION_TIME(&ch, i) = i < potions ? time(0) : 0;
}

static void test_the_brews_have_their_own_tiers(void)
{
  TEST_ASSERT_EQUAL_INT(1, tier_of(10, SPELL_CURE_LIGHT, SPELL_CURE_LIGHT, SPELL_CURE_LIGHT));
  TEST_ASSERT_EQUAL_INT(2, tier_of(20, SPELL_CURE_CRITIC, SPELL_CURE_CRITIC, -1));
  TEST_ASSERT_EQUAL_INT(3, tier_of(30, SPELL_CURE_CRITIC, SPELL_CURE_CRITIC, SPELL_CURE_CRITIC));
  TEST_ASSERT_EQUAL_INT(4, tier_of(20, SPELL_HEAL, -1, -1));
  TEST_ASSERT_EQUAL_INT(5, tier_of(30, SPELL_HEAL, -1, -1));
  TEST_ASSERT_EQUAL_INT(2, tier_of(20, SPELL_RESTORE_MANA, -1, -1));
  TEST_ASSERT_EQUAL_INT(3, tier_of(30, SPELL_RESTORE_MANA, -1, -1));
  TEST_ASSERT_EQUAL_INT(4, tier_of(40, SPELL_RESTORE_MANA, -1, -1));
  TEST_ASSERT_EQUAL_INT(5, tier_of(60, SPELL_RESTORE_MANA, -1, -1));
}

static void test_a_mana_potion_gives_mana(void)
{
  TEST_ASSERT_TRUE(quaff(20, SPELL_RESTORE_MANA, -1, -1));
  TEST_ASSERT_EQUAL_INT(60, GET_MANA(&ch));
  GET_MANA(&ch) = 190;
  quaff(20, SPELL_RESTORE_MANA, -1, -1);
  TEST_ASSERT_EQUAL_INT(200, GET_MANA(&ch));
}

static void test_the_safe_number(void)
{
  int i;

  TEST_ASSERT_EQUAL_INT(2, safe_potions(&ch));
  ch.aff_abils.con = 18;                          /* From a belt, say */
  TEST_ASSERT_EQUAL_INT(2, safe_potions(&ch));
  ch.real_abils.con = 16;
  TEST_ASSERT_EQUAL_INT(3, safe_potions(&ch));

  /* Three never make anyone with that ill. */
  for (i = 0; i < 300; i++) {
    have_drunk(2);
    quaff_healing();
    TEST_ASSERT_FALSE(potion_sick(&ch));
  }
}

static void test_only_healing_and_mana_count(void)
{
  int i;

  for (i = 0; i < 5; i++)
    quaff(20, SPELL_STRENGTH, SPELL_REMOVE_POISON, -1);
  TEST_ASSERT_EQUAL_INT(0, recent_potions(&ch));
  quaff_healing();
  quaff(20, SPELL_RESTORE_MANA, -1, -1);
  TEST_ASSERT_EQUAL_INT(2, recent_potions(&ch));
  quaff(20, SPELL_STRENGTH, SPELL_CURE_LIGHT, -1);
  TEST_ASSERT_EQUAL_INT(3, recent_potions(&ch));
}

static void test_potions_are_forgotten_after_an_hour(void)
{
  int i;

  have_drunk(2);
  GET_POTION_TIME(&ch, 0) -= SECS_PER_MUD_HOUR;
  TEST_ASSERT_EQUAL_INT(1, recent_potions(&ch));

  /* There is always room to remember one more. */
  for (i = 0; i < 3 * POTION_MEMORY; i++)
    remember_potion(&ch);
  TEST_ASSERT_EQUAL_INT(POTION_MEMORY, recent_potions(&ch));
}

/* How often in 4000 a tier 1 potion makes ch sick after so many others. */
static int times_sick(int potions)
{
  int i, sick = 0;

  for (i = 0; i < 4000; i++) {
    have_drunk(potions);
    GET_HIT(&ch) = 100;
    quaff_healing();
    if (potion_sick(&ch)) {
      sick++;
      affect_from_char(&ch, SPELL_POTION_POISON);
    }
  }

  return sick;
}

static void test_each_one_more_is_harder_to_keep_down(void)
{
  int bonus = save_bonus(&ch, SAVE_FORT);

  /* Against 15 and then 20, on a d20. */
  TEST_ASSERT_EQUAL_INT(0, times_sick(1));
  TEST_ASSERT_INT_WITHIN(150, 200 * (14 - bonus), times_sick(2));
  TEST_ASSERT_INT_WITHIN(150, 200 * (19 - bonus), times_sick(3));
}

static void test_what_poisoning_does(void)
{
  poison_with_potions(&ch);
  TEST_ASSERT_EQUAL_INT(80, GET_HIT(&ch));
  TEST_ASSERT_EQUAL_INT(8, GET_STR(&ch));
  TEST_ASSERT_EQUAL_INT(-2, GET_HITROLL(&ch));

  /* The first is refused and kept, and the second only does the other half. */
  TEST_ASSERT_FALSE(quaff_healing());
  TEST_ASSERT_EQUAL_INT(80, GET_HIT(&ch));
  TEST_ASSERT_TRUE(quaff(20, SPELL_CURE_LIGHT, SPELL_DETECT_INVIS, -1));
  TEST_ASSERT_EQUAL_INT(80, GET_HIT(&ch));
  TEST_ASSERT_TRUE(AFF_FLAGGED(&ch, AFF_DETECT_INVIS) != 0);
  TEST_ASSERT_EQUAL_INT(0, recent_potions(&ch));
}

static void test_poisoning_never_kills(void)
{
  GET_HIT(&ch) = 5;
  poison_with_potions(&ch);
  TEST_ASSERT_EQUAL_INT(1, GET_HIT(&ch));
  affect_from_char(&ch, SPELL_POTION_POISON);

  GET_HIT(&ch) = -3;                              /* Nor heals the dying */
  poison_with_potions(&ch);
  TEST_ASSERT_EQUAL_INT(-3, GET_HIT(&ch));
}

static void test_an_antidote_cures_it_but_not_the_count(void)
{
  struct affected_type af;

  have_drunk(3);
  poison_with_potions(&ch);
  new_affect(&af);
  af.spell = SPELL_POISON;
  af.duration = 5;
  SET_BIT_AR(af.bitvector, AFF_POISON);
  affect_to_char(&ch, &af);

  TEST_ASSERT_TRUE(quaff(10, SPELL_REMOVE_POISON, -1, -1));
  TEST_ASSERT_FALSE(potion_sick(&ch));
  TEST_ASSERT_FALSE(AFF_FLAGGED(&ch, AFF_POISON) != 0);
  TEST_ASSERT_EQUAL_INT(10, GET_STR(&ch));
  TEST_ASSERT_EQUAL_INT(3, recent_potions(&ch));
}

static void test_it_lasts_two_hours(void)
{
  poison_with_potions(&ch);
  character_list = &ch;
  affect_update();
  affect_update();
  TEST_ASSERT_TRUE(potion_sick(&ch));
  affect_update();
  TEST_ASSERT_FALSE(potion_sick(&ch));
  character_list = NULL;
}

static void test_monsters_drink_as_they_like(void)
{
  int i;

  SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
  for (i = 0; i < 20; i++)
    TEST_ASSERT_TRUE(quaff_healing());
  TEST_ASSERT_FALSE(potion_sick(&ch));
}

int main(void)
{
  UNITY_BEGIN();
  RUN_TEST(test_the_brews_have_their_own_tiers);
  RUN_TEST(test_a_mana_potion_gives_mana);
  RUN_TEST(test_the_safe_number);
  RUN_TEST(test_only_healing_and_mana_count);
  RUN_TEST(test_potions_are_forgotten_after_an_hour);
  RUN_TEST(test_each_one_more_is_harder_to_keep_down);
  RUN_TEST(test_what_poisoning_does);
  RUN_TEST(test_poisoning_never_kills);
  RUN_TEST(test_an_antidote_cures_it_but_not_the_count);
  RUN_TEST(test_it_lasts_two_hours);
  RUN_TEST(test_monsters_drink_as_they_like);
  return UNITY_END();
}

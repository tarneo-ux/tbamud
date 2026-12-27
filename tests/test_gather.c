/**
 * @file test_gather.c
 * Unit tests for ore and herbs (src/gather.c): how many turn up and where, and
 * what comes of working them. Objects are made up here, not read from files.
 */

#include <string.h>

#include "unity.h"

#include "../src/gather.c"

#define ROOMS 40

extern FILE *logfile;

/* What db.c and handler.c would do, in as little as the tests need. */
static struct room_data rooms[ROOMS];
static struct room_direction_data way_out;
static struct index_data index_table[100];
static struct zone_data zones[1];
struct zone_data *zone_table = zones;
zone_rnum top_of_zone_table = 0;

void reboot_wizlists(void) { }

obj_rnum real_object(obj_vnum vnum)
{
  return (vnum >= 1000 && vnum < 1100) ? vnum - 1000 : NOTHING;
}

struct obj_data *read_object(obj_vnum nr, int type)
{
  struct obj_data *obj;

  (void)type;
  CREATE(obj, struct obj_data, 1);
  obj->item_number = nr;
  obj->name = "thing";
  IN_ROOM(obj) = NOWHERE;
  GET_OBJ_WEIGHT(obj) = 1;
  obj->next = object_list;
  object_list = obj;
  return obj;
}

void obj_to_room(struct obj_data *obj, room_rnum room)
{
  obj->next_content = world[room].contents;
  world[room].contents = obj;
  IN_ROOM(obj) = room;
}

void obj_to_char(struct obj_data *obj, struct char_data *ch)
{
  obj->next_content = ch->carrying;
  ch->carrying = obj;
  IS_CARRYING_W(ch) += GET_OBJ_WEIGHT(obj);
  IS_CARRYING_N(ch)++;
}

void extract_obj(struct obj_data *obj)
{
  struct obj_data *temp;

  if (IN_ROOM(obj) != NOWHERE) {
    REMOVE_FROM_LIST(obj, world[IN_ROOM(obj)].contents, next_content);
  }
  REMOVE_FROM_LIST(obj, object_list, next);
  free(obj);
}

int isname(const char *str, const char *namelist)
{
  return strstr(namelist, str) != NULL;
}

struct obj_data *get_obj_in_list_vis(struct char_data *ch, char *name, int *number,
    struct obj_data *list)
{
  (void)ch; (void)number;
  for (; list; list = list->next_content)
    if (isname(name, list->name))
      return list;
  return NULL;
}

static struct char_data ch;
static struct player_special_data player;
static struct obj_data tool;

static int count(int first, struct obj_data *list, bool in_room)
{
  int n = 0;

  for (; list; list = in_room ? list->next_content : list->next)
    if (GET_OBJ_VNUM(list) >= first && GET_OBJ_VNUM(list) < first + NUM_TIERS)
      n++;
  return n;
}

void setUp(void)
{
  int i;

  logfile = stderr;
  circle_srandom(7);

  memset(rooms, 0, sizeof(rooms));
  memset(zones, 0, sizeof(zones));
  memset(&ch, 0, sizeof(ch));
  memset(&player, 0, sizeof(player));
  memset(&tool, 0, sizeof(tool));

  for (i = 0; i < 100; i++)
    index_table[i].vnum = 1000 + i;
  obj_index = index_table;
  top_of_objt = 99;
  world = rooms;
  top_of_world = ROOMS - 1;
  for (i = 0; i < ROOMS; i++)
    rooms[i].dir_option[0] = &way_out;

  zones[0].number = 40;
  zones[0].min_level = 12;
  zones[0].max_level = 16;

  ch.player_specials = &player;
  ch.player.name = "Digger";
  IN_ROOM(&ch) = 0;
  GET_LEVEL(&ch) = 10;
  GET_CLASS(&ch) = CLASS_WARRIOR;
  GET_POS(&ch) = POS_STANDING;
  ch.real_abils.str = ch.real_abils.wis = ch.real_abils.dex = 10;
  ch.aff_abils = ch.real_abils;
  rooms[0].light = 1;

  tool.item_number = NOTHING;
  tool.name = "pick sickle";
}

void tearDown(void)
{
  while (object_list)
    extract_obj(object_list);
  free_gathering();
}

static void flag_rooms(int first, int last, int flag)
{
  for (; first <= last; first++)
    SET_BIT_AR(ROOM_FLAGS(first), flag);
}

static void test_a_level_gives_a_tier(void)
{
  TEST_ASSERT_EQUAL_INT(1, level_tier(-1));
  TEST_ASSERT_EQUAL_INT(1, level_tier(9));
  TEST_ASSERT_EQUAL_INT(2, level_tier(10));
  TEST_ASSERT_EQUAL_INT(4, level_tier(39));
  TEST_ASSERT_EQUAL_INT(5, level_tier(40));
  TEST_ASSERT_EQUAL_INT(5, level_tier(60));
}

static void test_flagged_rooms_share_the_veins(void)
{
  TEST_ASSERT_EQUAL_INT(0, gather_target(0));
  TEST_ASSERT_EQUAL_INT(1, gather_target(1));
  TEST_ASSERT_EQUAL_INT(2, gather_target(4));
  TEST_ASSERT_EQUAL_INT(3, gather_target(13));
  TEST_ASSERT_EQUAL_INT(8, gather_target(100));
}

static void test_the_file_comes_before_the_levels(void)
{
  struct gather_zone *entry;

  TEST_ASSERT_EQUAL_INT(2, gather_tier(0, GATHER_ORE));

  CREATE(entry, struct gather_zone, 1);
  entry->zone = 40;
  entry->tier[GATHER_ORE] = 4;
  gather_zones = entry;
  num_gather_zones = 1;

  TEST_ASSERT_EQUAL_INT(4, gather_tier(0, GATHER_ORE));
  TEST_ASSERT_EQUAL_INT(2, gather_tier(0, GATHER_HERB));   /* None given */
}

static void test_nothing_grows_without_flags(void)
{
  int i;

  for (i = 0; i < ROOMS; i++)
    rooms[i].sector_type = SECT_MOUNTAIN;
  stock_gathering();
  TEST_ASSERT_NULL(object_list);
}

static void test_a_zone_is_stocked_once(void)
{
  int i;

  flag_rooms(10, 21, ROOM_ORE);
  flag_rooms(22, 39, ROOM_HERB);
  stock_gathering();
  stock_gathering();

  TEST_ASSERT_EQUAL_INT(2, count(VEIN_VNUM, object_list, FALSE));
  TEST_ASSERT_EQUAL_INT(3, count(PATCH_VNUM, object_list, FALSE));

  /* No terrain here lets any stray, and no room has two. */
  for (i = 0; i < ROOMS; i++) {
    TEST_ASSERT_TRUE(count(VEIN_VNUM, rooms[i].contents, TRUE) <= (i >= 10 && i <= 21));
    TEST_ASSERT_TRUE(count(PATCH_VNUM, rooms[i].contents, TRUE) <= (i >= 22));
  }
}

static void test_some_rooms_never_have_any(void)
{
  flag_rooms(10, 14, ROOM_ORE);
  SET_BIT_AR(ROOM_FLAGS(10), ROOM_DEATH);
  SET_BIT_AR(ROOM_FLAGS(11), ROOM_GODROOM);
  SET_BIT_AR(ROOM_FLAGS(12), ROOM_HOUSE);
  SET_BIT_AR(ROOM_FLAGS(13), ROOM_PRIVATE);
  rooms[14].dir_option[0] = NULL;
  stock_gathering();
  TEST_ASSERT_NULL(object_list);
}

static void test_a_few_stray(void)
{
  int i, strays = 0;

  flag_rooms(10, 29, ROOM_ORE);
  for (i = 0; i < 10; i++)
    rooms[i].sector_type = SECT_HILLS;

  for (i = 0; i < 500; i++) {
    stock_gathering();
    while (object_list) {
      strays += IN_ROOM(object_list) < 10;
      extract_obj(object_list);
    }
  }

  /* 4 veins, 500 times, and one in ten strays. */
  TEST_ASSERT_INT_WITHIN(60, 200, strays);
}

static void test_what_is_gone_comes_back(void)
{
  int hours;

  flag_rooms(10, 21, ROOM_ORE);
  for (hours = 0; hours < 200 && count(VEIN_VNUM, object_list, FALSE) < 2; hours++)
    gather_update();
  TEST_ASSERT_EQUAL_INT(2, count(VEIN_VNUM, object_list, FALSE));
  gather_update();
  TEST_ASSERT_EQUAL_INT(2, count(VEIN_VNUM, object_list, FALSE));
}

static void test_scores_and_rangers(void)
{
  ch.real_abils.str = 16;
  ch.real_abils.wis = 8;
  ch.aff_abils.str = 30;                                  /* Does not count */
  TEST_ASSERT_EQUAL_INT(3, gather_bonus(&ch, GATHER_ORE));
  TEST_ASSERT_EQUAL_INT(-1, gather_bonus(&ch, GATHER_HERB));
  GET_CLASS(&ch) = CLASS_RANGER;
  TEST_ASSERT_EQUAL_INT(4, gather_bonus(&ch, GATHER_ORE));

  /* A smith knows ore, but not herbs. Level 10 holds the rank to 5. */
  GET_CRAFT_RANK(&ch, CRAFT_SMITHING) = 9;
  TEST_ASSERT_EQUAL_INT(9, gather_bonus(&ch, GATHER_ORE));
  TEST_ASSERT_EQUAL_INT(0, gather_bonus(&ch, GATHER_HERB));

  TEST_ASSERT_EQUAL_INT(7, gather_dc(1));
  TEST_ASSERT_EQUAL_INT(27, gather_dc(5));
}

static void test_a_tool_is_needed(void)
{
  obj_to_room(read_object(real_object(VEIN_VNUM), REAL), 0);
  do_gather(&ch, "", 0, GATHER_ORE);
  TEST_ASSERT_EQUAL_INT(1, count(VEIN_VNUM, rooms[0].contents, TRUE));
  TEST_ASSERT_NULL(ch.carrying);
}

static void test_ore_is_not_gathered(void)
{
  ch.carrying = &tool;
  obj_to_room(read_object(real_object(VEIN_VNUM), REAL), 0);
  do_gather(&ch, "", 0, GATHER_HERB);
  TEST_ASSERT_EQUAL_INT(1, count(VEIN_VNUM, rooms[0].contents, TRUE));
}

/* Work one node of a tier, and return how much came of it. */
static int work(int tier)
{
  int got;

  ch.carrying = &tool;
  tool.next_content = NULL;
  IS_CARRYING_W(&ch) = IS_CARRYING_N(&ch) = 0;
  obj_to_room(read_object(real_object(VEIN_VNUM + tier - 1), REAL), 0);
  do_gather(&ch, "", 0, GATHER_ORE);
  TEST_ASSERT_EQUAL_INT(0, count(VEIN_VNUM, rooms[0].contents, TRUE));
  got = count(ORE_VNUM + tier - 1, ch.carrying, TRUE);
  ch.carrying = NULL;
  while (object_list)
    extract_obj(object_list);
  return got;
}

static void test_a_vein_gives_ore(void)
{
  int i, got, failed = 0;

  for (i = 0; i < 1000; i++) {
    got = work(1);
    TEST_ASSERT_TRUE(got >= 1 && got <= 4);
    failed += got == 1;
  }
  TEST_ASSERT_INT_WITHIN(60, 300, failed);                /* 6 in 20 */

  for (i = 0; i < 50; i++)
    TEST_ASSERT_EQUAL_INT(1, work(5));                    /* 27 is out of reach */
}

static void test_a_one_always_fails(void)
{
  int i, failed = 0;

  ch.real_abils.str = 40;
  for (i = 0; i < 1000; i++)
    failed += work(1) == 1;
  TEST_ASSERT_INT_WITHIN(30, 50, failed);
}

static void test_what_is_too_much_falls(void)
{
  ch.carrying = &tool;
  IS_CARRYING_N(&ch) = 100;
  obj_to_room(read_object(real_object(VEIN_VNUM), REAL), 0);
  do_gather(&ch, "", 0, GATHER_ORE);
  TEST_ASSERT_EQUAL_PTR(&tool, ch.carrying);
  TEST_ASSERT_TRUE(count(ORE_VNUM, rooms[0].contents, TRUE) >= 1);
}

static struct obj_data corpse;

static void harvest(int skill)
{
  GET_SKILL(&ch, SKILL_HARVEST) = skill;
  do_harvest(&ch, "", 0, 0);
}

static void test_a_corpse_gives_one_try(void)
{
  memset(&corpse, 0, sizeof(corpse));
  corpse.item_number = NOTHING;
  corpse.name = "corpse";
  GET_OBJ_TYPE(&corpse) = ITEM_CONTAINER;
  GET_OBJ_VAL(&corpse, 3) = 1;
  corpse.harvest.tier = 2;
  corpse.harvest.hide = 2;
  corpse.harvest.bone = 1;
  rooms[0].contents = &corpse;
  tool.name = "knife";

  harvest(100);                                   /* No knife */
  TEST_ASSERT_EQUAL_INT(2, corpse.harvest.tier);
  ch.carrying = &tool;
  harvest(0);                                     /* Never learned */
  TEST_ASSERT_EQUAL_INT(2, corpse.harvest.tier);

  harvest(100);
  TEST_ASSERT_EQUAL_INT(0, corpse.harvest.tier);
  TEST_ASSERT_EQUAL_INT(2, count(HIDE_VNUM + 1, ch.carrying, TRUE));
  TEST_ASSERT_EQUAL_INT(1, count(BONE_VNUM + 1, ch.carrying, TRUE));
  harvest(100);
  TEST_ASSERT_EQUAL_INT(2, count(HIDE_VNUM + 1, ch.carrying, TRUE));
}

int main(void)
{
  UNITY_BEGIN();
  RUN_TEST(test_a_level_gives_a_tier);
  RUN_TEST(test_flagged_rooms_share_the_veins);
  RUN_TEST(test_the_file_comes_before_the_levels);
  RUN_TEST(test_nothing_grows_without_flags);
  RUN_TEST(test_a_zone_is_stocked_once);
  RUN_TEST(test_some_rooms_never_have_any);
  RUN_TEST(test_a_few_stray);
  RUN_TEST(test_what_is_gone_comes_back);
  RUN_TEST(test_scores_and_rangers);
  RUN_TEST(test_a_tool_is_needed);
  RUN_TEST(test_ore_is_not_gathered);
  RUN_TEST(test_a_vein_gives_ore);
  RUN_TEST(test_a_one_always_fails);
  RUN_TEST(test_what_is_too_much_falls);
  RUN_TEST(test_a_corpse_gives_one_try);
  return UNITY_END();
}

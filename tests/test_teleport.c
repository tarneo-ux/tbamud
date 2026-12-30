/* Tests for the teleporter and the zones it remembers, in teleport.c. */
#include "unity.h"

#include "../src/teleport.c"

/* db.c is not linked. */
struct zone_data *zone_table = NULL;
zone_rnum top_of_zone_table = -1;

static struct zone_data zones[] = {
  { .name = "Northern Midgaard", .number = 30, .min_level = 1, .max_level = 5 },
  { .name = "Rome", .number = 120, .min_level = 20, .max_level = 25 },
  { .name = "New Thalos", .number = 54, .min_level = 12, .max_level = 18 },
  { .name = "New Thalos Wilds", .number = 55, .min_level = 12, .max_level = 18 },
  { .name = "The Proving Halls", .number = 186, .min_level = 1, .max_level = 3 },
  { .name = "Jade Forest", .number = 4, .min_level = 1, .max_level = 3 },
  { .name = "Somewhere Unlisted", .number = 9999, .min_level = 1, .max_level = 3 },
};
#define NUM_TEST_ZONES ((int)(sizeof(zones) / sizeof(zones[0])))

static struct room_data rooms[NUM_TEST_ZONES];
static struct char_data ch;
static struct player_special_data specials;
static struct descriptor_data desc;
static struct obj_data device;
static struct index_data objs[1];
static char shown[MAX_STRING_LENGTH];

zone_rnum real_zone(zone_vnum vnum)
{
  int i;

  for (i = 0; i < NUM_TEST_ZONES; i++)
    if (zones[i].number == vnum)
      return i;
  return NOWHERE;
}

/* One room for each test zone, found by the arrival room of its place. */
room_rnum real_room(room_vnum vnum)
{
  int i;

  for (i = 0; i < NUM_PLACES; i++)
    if (places[i].room == vnum)
      return real_zone(places[i].zones[0]);
  return NOWHERE;
}

void char_from_room(struct char_data *c) { IN_ROOM(c) = NOWHERE; }
void char_to_room(struct char_data *c, room_rnum room)
{
  IN_ROOM(c) = room;
  visit_zone(c);
}

size_t send_to_char(struct char_data *c, const char *messg, ...)
{
  size_t len = strlen(shown);
  va_list args;

  (void)c;
  va_start(args, messg);
  vsnprintf(shown + len, sizeof(shown) - len, messg, args);
  va_end(args);
  return strlen(shown);
}

void page_string(struct descriptor_data *d, char *str, int keep_internal)
{
  (void)d;
  TEST_ASSERT_EQUAL_INT(TRUE, keep_internal);
  strlcat(shown, str, sizeof(shown));
}

char *one_argument(char *argument, char *first_arg)
{
  skip_spaces(&argument);
  while (*argument && !isspace((unsigned char)*argument)) {
    *first_arg++ = LOWER(*argument);
    argument++;
  }
  *first_arg = '\0';
  return argument;
}

void skip_spaces(char **string)
{
  while (isspace((unsigned char)**string))
    (*string)++;
}

int is_abbrev(const char *arg1, const char *arg2)
{
  return *arg1 && !strn_cmp(arg1, arg2, strlen(arg1));
}

/* Everything that belongs to a room walk is out of scope here. */
int enter_wtrigger(struct room_data *room, struct char_data *actor, int dir)
{ (void)room; (void)actor; (void)dir; return 1; }

void setUp(void)
{
  int i;

  logfile = stderr;
  shown[0] = '\0';
  zone_table = zones;
  top_of_zone_table = NUM_TEST_ZONES - 1;
  memset(rooms, 0, sizeof(rooms));
  for (i = 0; i < NUM_TEST_ZONES; i++)
    rooms[i].zone = i;
  world = rooms;
  top_of_world = NUM_TEST_ZONES - 1;

  memset(&ch, 0, sizeof(ch));
  memset(&specials, 0, sizeof(specials));
  memset(&desc, 0, sizeof(desc));
  memset(&device, 0, sizeof(device));
  ch.player_specials = &specials;
  ch.desc = &desc;
  ch.player.level = 5;
  GET_POS(&ch) = POS_STANDING;
  objs[0].vnum = 3006;
  obj_index = objs;
  top_of_objt = 0;
  ch.carrying = &device;
}

void tearDown(void)
{
  free(specials.saved.visited_zones);
  specials.saved.visited_zones = NULL;
}

static void type(const char *text)
{
  char arg[MAX_INPUT_LENGTH];

  shown[0] = '\0';
  strlcpy(arg, text, sizeof(arg));
  TEST_ASSERT_TRUE(use_teleporter(&ch, arg));
}

static void enter(zone_vnum zone)
{
  char_to_room(&ch, real_zone(zone));
}

static zone_vnum here(void)
{
  return zones[IN_ROOM(&ch)].number;
}

static void test_first_visit_is_announced_once(void)
{
  enter(120);
  TEST_ASSERT_EQUAL_STRING("The teleporter hums. It will remember Rome\tn.\r\n", shown);
  TEST_ASSERT_TRUE(has_visited_zone(&ch, 120));
  shown[0] = '\0';
  enter(120);
  TEST_ASSERT_EQUAL_STRING("", shown);
  TEST_ASSERT_EQUAL_INT(1, specials.saved.num_visited_zones);
}

static void test_visit_without_teleporter_is_remembered_quietly(void)
{
  ch.carrying = NULL;
  enter(120);
  TEST_ASSERT_EQUAL_STRING("", shown);
  TEST_ASSERT_TRUE(has_visited_zone(&ch, 120));
}

static void test_home_and_unlisted_zones_are_quiet(void)
{
  TEST_ASSERT_TRUE(has_visited_zone(&ch, 30));
  enter(30);
  enter(9999);
  enter(4);
  TEST_ASSERT_EQUAL_STRING("", shown);
  TEST_ASSERT_TRUE(has_visited_zone(&ch, 9999));
}

static void test_any_part_of_a_place_counts(void)
{
  enter(55);
  TEST_ASSERT_TRUE(has_visited_zone(&ch, 54));
  shown[0] = '\0';
  enter(54);
  TEST_ASSERT_EQUAL_STRING("", shown);
}

static void test_mobs_are_ignored(void)
{
  SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
  enter(120);
  TEST_ASSERT_EQUAL_INT(0, specials.saved.num_visited_zones);
  TEST_ASSERT_FALSE(has_visited_zone(&ch, 120));
  type("rome");
  TEST_ASSERT_EQUAL_INT(120, here());
}

static void test_save_and_load(void)
{
  FILE *fl = tmpfile();
  char line[MAX_INPUT_LENGTH];

  TEST_ASSERT_NOT_NULL(fl);
  enter(120);
  enter(55);
  save_visited_zones(fl, &ch);
  fprintf(fl, "Next: 1\n");
  tearDown();
  specials.saved.num_visited_zones = 0;

  rewind(fl);
  TEST_ASSERT_TRUE(get_line(fl, line, sizeof(line)));
  TEST_ASSERT_EQUAL_STRING("Vist:", line);
  load_visited_zones(fl, &ch);
  TEST_ASSERT_EQUAL_INT(2, specials.saved.num_visited_zones);
  TEST_ASSERT_TRUE(has_visited_zone(&ch, 120));
  TEST_ASSERT_TRUE(has_visited_zone(&ch, 54));
  /* The rest of the player file is still there to be read. */
  TEST_ASSERT_TRUE(get_line(fl, line, sizeof(line)));
  TEST_ASSERT_EQUAL_STRING("Next: 1", line);
  fclose(fl);
}

static void test_nothing_visited_saves_nothing_and_short_file_ends(void)
{
  FILE *fl = tmpfile();

  TEST_ASSERT_NOT_NULL(fl);
  save_visited_zones(fl, &ch);
  TEST_ASSERT_EQUAL_INT(0, ftell(fl));
  fprintf(fl, "120\n55\n");
  rewind(fl);
  load_visited_zones(fl, &ch);
  TEST_ASSERT_EQUAL_INT(2, specials.saved.num_visited_zones);
  fclose(fl);
}

static void test_refused_until_visited(void)
{
  enter(30);
  type("rome");
  TEST_ASSERT_NOT_NULL(strstr(shown, "doesn't know the way to Rome"));
  TEST_ASSERT_EQUAL_INT(30, here());

  enter(120);
  enter(30);
  type("rome");
  TEST_ASSERT_EQUAL_INT(120, here());
}

static void test_no_road_places_are_open(void)
{
  enter(30);
  type("jade");
  TEST_ASSERT_EQUAL_INT(4, here());
}

static void test_ways_to_name_a_place(void)
{
  enter(55);
  enter(120);
  enter(30); type("new thalos");  TEST_ASSERT_EQUAL_INT(54, here());
  enter(30); type("newthalos");   TEST_ASSERT_EQUAL_INT(54, here());
  enter(30); type("rom ");        TEST_ASSERT_EQUAL_INT(120, here());
  enter(186);
  enter(30); type("proving halls"); TEST_ASSERT_EQUAL_INT(186, here());
  type("midgaard");               TEST_ASSERT_EQUAL_INT(30, here());
  type("nosuchplace");
  TEST_ASSERT_NOT_NULL(strstr(shown, "doesn't know that place"));
  TEST_ASSERT_EQUAL_INT(30, here());
}

static void test_refused_while_fighting_or_asleep(void)
{
  struct char_data foe;

  memset(&foe, 0, sizeof(foe));
  enter(120);
  enter(30);
  FIGHTING(&ch) = &foe;
  type("rome");
  TEST_ASSERT_NOT_NULL(strstr(shown, "fighting"));
  TEST_ASSERT_EQUAL_INT(30, here());
  FIGHTING(&ch) = NULL;
  GET_POS(&ch) = POS_SLEEPING;
  type("rome");
  TEST_ASSERT_EQUAL_INT(30, here());
}

static void test_needs_the_teleporter(void)
{
  enter(120);
  enter(30);
  ch.carrying = NULL;
  type("rome");
  TEST_ASSERT_NOT_NULL(strstr(shown, "You need a teleporter"));
  TEST_ASSERT_EQUAL_INT(30, here());
  GET_EQ(&ch, WEAR_HOLD) = &device;
  type("rome");
  TEST_ASSERT_EQUAL_INT(120, here());
}

static void test_list(void)
{
  enter(120);
  type("");
  TEST_ASSERT_NOT_NULL(strstr(shown, "Midgaard"));
  TEST_ASSERT_NOT_NULL(strstr(shown, "20-25"));
  TEST_ASSERT_NOT_NULL(strstr(shown, "walk to 2 more places"));
  TEST_ASSERT_NULL(strstr(shown, "New Thalos"));
  TEST_ASSERT_TRUE(strstr(shown, "Jade Forest") > strstr(shown, "No road goes"));
}

static void test_builders_keep_the_other_form(void)
{
  char by_room[] = " bob 3001", by_place[] = " rome 3001", rome[] = " rome";

  enter(30);
  ch.player.level = LVL_BUILDER;
  TEST_ASSERT_FALSE(use_teleporter(&ch, by_room));
  TEST_ASSERT_FALSE(use_teleporter(&ch, by_place));
  TEST_ASSERT_TRUE(use_teleporter(&ch, rome));
  TEST_ASSERT_EQUAL_INT(120, here());
  ch.carrying = NULL;
  TEST_ASSERT_FALSE(use_teleporter(&ch, rome));
}

static void test_table_has_no_repeated_names_or_zones(void)
{
  char list[MAX_INPUT_LENGTH], name[MAX_INPUT_LENGTH], *rest;
  int i, j, k;

  for (i = 0; i < NUM_PLACES; i++)
    for (j = i + 1; j < NUM_PLACES; j++) {
      strlcpy(list, places[i].names, sizeof(list));
      for (rest = one_argument(list, name); *name; rest = one_argument(rest, name))
        TEST_ASSERT_FALSE_MESSAGE(matches_names(name, places[j].names, FALSE), name);
      for (k = 0; k < MAX_PLACE_ZONES; k++)
        if (places[i].zones[k] != NOWHERE)
          TEST_ASSERT_TRUE_MESSAGE(place_of_zone(places[i].zones[k]) == &places[i], places[i].names);
    }
}

int main(void)
{
  UNITY_BEGIN();
  RUN_TEST(test_first_visit_is_announced_once);
  RUN_TEST(test_visit_without_teleporter_is_remembered_quietly);
  RUN_TEST(test_home_and_unlisted_zones_are_quiet);
  RUN_TEST(test_any_part_of_a_place_counts);
  RUN_TEST(test_mobs_are_ignored);
  RUN_TEST(test_save_and_load);
  RUN_TEST(test_nothing_visited_saves_nothing_and_short_file_ends);
  RUN_TEST(test_refused_until_visited);
  RUN_TEST(test_no_road_places_are_open);
  RUN_TEST(test_ways_to_name_a_place);
  RUN_TEST(test_refused_while_fighting_or_asleep);
  RUN_TEST(test_needs_the_teleporter);
  RUN_TEST(test_list);
  RUN_TEST(test_builders_keep_the_other_form);
  RUN_TEST(test_table_has_no_repeated_names_or_zones);
  return UNITY_END();
}

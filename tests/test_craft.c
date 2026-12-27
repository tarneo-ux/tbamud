/**
 * @file test_craft.c
 * Unit tests for crafts (src/craft.c): ranks and how they grow, choosing a
 * recipe, what an attempt uses up, masterworks and salvage. Objects are made up
 * here, not read from files.
 */

#include <string.h>

#include "unity.h"

#include "../src/craft.c"

extern FILE *logfile;

/* What db.c and handler.c would do, in as little as the tests need. The first
 * hundred objects are what recipes make, and the rest are materials. */
#define PROTOS 200

static struct room_data room;
static struct index_data index_table[PROTOS];
static struct obj_data protos[PROTOS];

void reboot_wizlists(void) { }
void page_string(struct descriptor_data *d, char *str, int keep_internal)
{
  (void)d; (void)str; (void)keep_internal;
}

obj_rnum real_object(obj_vnum vnum)
{
  if (vnum >= 800 && vnum < 900)
    return vnum - 800;
  return (vnum >= 1000 && vnum < 1100) ? vnum - 900 : NOTHING;
}

struct obj_data *read_object(obj_vnum nr, int type)
{
  struct obj_data *obj;
  obj_rnum i = type == VIRTUAL ? real_object(nr) : nr;

  CREATE(obj, struct obj_data, 1);
  *obj = protos[i];
  IN_ROOM(obj) = NOWHERE;
  obj->next = object_list;
  object_list = obj;
  return obj;
}

void obj_to_room(struct obj_data *obj, room_rnum rnum)
{
  obj->next_content = world[rnum].contents;
  world[rnum].contents = obj;
  IN_ROOM(obj) = rnum;
}

void obj_to_char(struct obj_data *obj, struct char_data *ch)
{
  obj->next_content = ch->carrying;
  ch->carrying = obj;
  obj->carried_by = ch;
}

static void obj_into(struct obj_data *obj, struct obj_data *bag)
{
  obj->next_content = bag->contains;
  bag->contains = obj;
  obj->in_obj = bag;
}

void extract_obj(struct obj_data *obj)
{
  struct obj_data *temp;

  if (obj->carried_by) {
    REMOVE_FROM_LIST(obj, obj->carried_by->carrying, next_content);
  } else if (obj->in_obj) {
    REMOVE_FROM_LIST(obj, obj->in_obj->contains, next_content);
  } else if (IN_ROOM(obj) != NOWHERE) {
    REMOVE_FROM_LIST(obj, world[IN_ROOM(obj)].contents, next_content);
  }
  REMOVE_FROM_LIST(obj, object_list, next);
  free(obj);
}

int isname(const char *str, const char *namelist)
{
  char buf[256], *word;

  snprintf(buf, sizeof(buf), "%s", namelist);
  for (word = strtok(buf, " "); word; word = strtok(NULL, " "))
    if (!str_cmp(word, str))
      return 1;
  return 0;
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

static struct recipe book[] = {
  { CRAFT_SMITHING, 801, 1, { 4, 0, 1, 0 } },
  { CRAFT_SMITHING, 810, 1, { 0, 0, 6, 1 } },
  { CRAFT_SMITHING, 806, 1, { 6, 0, 2, 0 } },
  { CRAFT_SMITHING, 821, 2, { 4, 0, 1, 0 } },
  { CRAFT_ALCHEMY, 1060, 1, { 0, 2, 0, 1 } },
  { CRAFT_ALCHEMY, 1070, 1, { 0, 3, 0, 0 } }
};

static void proto(int vnum, int type, const char *name, const char *title)
{
  struct obj_data *obj = &protos[real_object(vnum)];

  obj->item_number = real_object(vnum);
  GET_OBJ_TYPE(obj) = type;
  obj->name = (char *)name;
  obj->short_description = (char *)title;
  obj->description = (char *)title;
  GET_OBJ_COST(obj) = 25;
}

void setUp(void)
{
  int i;

  logfile = stderr;
  circle_srandom(7);
  memset(&room, 0, sizeof(room));
  memset(protos, 0, sizeof(protos));
  memset(&ch, 0, sizeof(ch));
  memset(&player, 0, sizeof(player));

  for (i = 0; i < PROTOS; i++) {
    index_table[i].vnum = i < 100 ? 800 + i : 900 + i;
    protos[i].item_number = i;
    protos[i].name = protos[i].short_description = protos[i].description = "thing";
  }
  obj_index = index_table;
  obj_proto = protos;
  top_of_objt = PROTOS - 1;
  world = &room;
  top_of_world = 0;
  SET_BIT_AR(ROOM_FLAGS(0), ROOM_FORGE);
  SET_BIT_AR(ROOM_FLAGS(0), ROOM_LAB);
  room.light = 1;

  proto(801, ITEM_WEAPON, "sword long copper", "a copper long sword");
  proto(806, ITEM_ARMOR, "breastplate copper", "a copper breastplate");
  proto(810, ITEM_ARMOR, "jerkin rough hide", "a rough hide jerkin");
  proto(821, ITEM_WEAPON, "sword long iron", "an iron long sword");
  proto(1060, ITEM_POTION, "potion healing yarrow", "a yarrow potion of healing");
  proto(1070, ITEM_OTHER, "flask oil tempering yarrow", "a flask of yarrow tempering oil");
  proto(VIAL_VNUM, ITEM_OTHER, "vial empty", "an empty vial");
  protos[1].affected[0].location = APPLY_DAMROLL;
  protos[1].affected[0].modifier = 1;
  GET_OBJ_VAL(&protos[6], 0) = 7;
  SET_BIT_AR(GET_OBJ_WEAR(&protos[6]), ITEM_WEAR_BODY);
  GET_OBJ_VAL(&protos[10], 0) = 3;
  SET_BIT_AR(GET_OBJ_WEAR(&protos[10]), ITEM_WEAR_BODY);

  recipes = book;
  num_recipes = sizeof(book) / sizeof(*book);

  ch.player_specials = &player;
  ch.player.name = "Smith";
  IN_ROOM(&ch) = 0;
  GET_LEVEL(&ch) = 20;
  GET_CLASS(&ch) = CLASS_THIEF;
  GET_POS(&ch) = POS_STANDING;
  for (i = 0; i < NUM_ABILITIES; i++)
    *ability_score(&ch.real_abils, i) = 10;
  ch.aff_abils = ch.real_abils;
}

void tearDown(void)
{
  while (object_list)
    extract_obj(object_list);
}

static void carry(int material, int tier, int amount)
{
  while (amount-- > 0)
    obj_to_char(read_object(material_vnum(material, tier), VIRTUAL), &ch);
}

static int carried(int material, int tier)
{
  return count_material(ch.carrying, material_vnum(material, tier));
}

static void drop_everything(void)
{
  while (object_list)
    extract_obj(object_list);
}

/* As if the player had typed it. */
static void forge(const char *what)
{
  char arg[64];

  snprintf(arg, sizeof(arg), " %s", what);
  do_craft(&ch, arg, 0, CRAFT_SMITHING);
}

static void test_half_a_level_is_the_limit(void)
{
  TEST_ASSERT_EQUAL_INT(1, craft_rank_cap(1));
  TEST_ASSERT_EQUAL_INT(5, craft_rank_cap(9));
  TEST_ASSERT_EQUAL_INT(25, craft_rank_cap(49));
  TEST_ASSERT_EQUAL_INT(25, craft_rank_cap(60));

  /* A smith who has remorted. */
  GET_CRAFT_RANK(&ch, CRAFT_SMITHING) = 25;
  GET_LEVEL(&ch) = 1;
  TEST_ASSERT_EQUAL_INT(1, craft_rank(&ch, CRAFT_SMITHING));
  GET_LEVEL(&ch) = 30;
  TEST_ASSERT_EQUAL_INT(15, craft_rank(&ch, CRAFT_SMITHING));
}

static void test_ranks_open_tiers(void)
{
  TEST_ASSERT_EQUAL_INT(1, rank_tier(0));
  TEST_ASSERT_EQUAL_INT(1, rank_tier(4));
  TEST_ASSERT_EQUAL_INT(2, rank_tier(5));
  TEST_ASSERT_EQUAL_INT(5, rank_tier(20));
  TEST_ASSERT_EQUAL_INT(5, rank_tier(25));
  TEST_ASSERT_EQUAL_INT(12, craft_dc(1));
  TEST_ASSERT_EQUAL_INT(32, craft_dc(5));
}

static void test_bonuses(void)
{
  ch.real_abils.str = 16;
  ch.real_abils.dex = 12;
  ch.aff_abils.str = 30;                          /* Does not count */
  TEST_ASSERT_EQUAL_INT(3, craft_bonus(&ch, &book[0]));
  TEST_ASSERT_EQUAL_INT(1, craft_bonus(&ch, &book[1]));

  GET_CLASS(&ch) = CLASS_WARRIOR;
  GET_RACE(&ch) = RACE_DWARF;
  TEST_ASSERT_EQUAL_INT(6, craft_bonus(&ch, &book[0]));
  TEST_ASSERT_EQUAL_INT(2, craft_bonus(&ch, &book[1]));   /* Dwarves know metal */

  ch.real_abils.intel = 14;
  TEST_ASSERT_EQUAL_INT(2, craft_bonus(&ch, &book[4]));
  GET_CLASS(&ch) = CLASS_CLERIC;
  GET_RACE(&ch) = RACE_GNOME;
  TEST_ASSERT_EQUAL_INT(5, craft_bonus(&ch, &book[4]));
}

static void test_practice_makes_ranks(void)
{
  int i;

  /* Rank 1 takes 4 points: two successes, or four failures. */
  practice_craft(&ch, CRAFT_SMITHING, 1, TRUE);
  TEST_ASSERT_EQUAL_INT(0, GET_CRAFT_RANK(&ch, CRAFT_SMITHING));
  practice_craft(&ch, CRAFT_SMITHING, 1, TRUE);
  TEST_ASSERT_EQUAL_INT(1, GET_CRAFT_RANK(&ch, CRAFT_SMITHING));
  TEST_ASSERT_EQUAL_INT(0, GET_CRAFT_PROGRESS(&ch, CRAFT_SMITHING));
  for (i = 0; i < 5; i++)
    practice_craft(&ch, CRAFT_SMITHING, 1, FALSE);
  TEST_ASSERT_EQUAL_INT(2, GET_CRAFT_RANK(&ch, CRAFT_SMITHING));

  /* One tier down teaches half as much, and two tiers down nothing. */
  GET_CRAFT_RANK(&ch, CRAFT_SMITHING) = 5;
  practice_craft(&ch, CRAFT_SMITHING, 1, TRUE);
  TEST_ASSERT_EQUAL_INT(2, GET_CRAFT_PROGRESS(&ch, CRAFT_SMITHING));
  practice_craft(&ch, CRAFT_SMITHING, 1, FALSE);
  TEST_ASSERT_EQUAL_INT(3, GET_CRAFT_PROGRESS(&ch, CRAFT_SMITHING));
  GET_LEVEL(&ch) = 40;
  GET_CRAFT_RANK(&ch, CRAFT_SMITHING) = 10;
  practice_craft(&ch, CRAFT_SMITHING, 1, TRUE);
  TEST_ASSERT_EQUAL_INT(3, GET_CRAFT_PROGRESS(&ch, CRAFT_SMITHING));

  /* Nobody goes past what their level allows. */
  GET_LEVEL(&ch) = 20;
  practice_craft(&ch, CRAFT_SMITHING, 3, TRUE);
  TEST_ASSERT_EQUAL_INT(3, GET_CRAFT_PROGRESS(&ch, CRAFT_SMITHING));
}

static void test_the_best_recipe_is_chosen(void)
{
  TEST_ASSERT_EQUAL_PTR(&book[0], find_recipe(&ch, CRAFT_SMITHING, "sword"));
  TEST_ASSERT_EQUAL_PTR(&book[3], find_recipe(&ch, CRAFT_SMITHING, "iron sword"));
  GET_CRAFT_RANK(&ch, CRAFT_SMITHING) = 5;
  TEST_ASSERT_EQUAL_PTR(&book[3], find_recipe(&ch, CRAFT_SMITHING, "long sword"));
  TEST_ASSERT_EQUAL_PTR(&book[0], find_recipe(&ch, CRAFT_SMITHING, "copper sword"));
  TEST_ASSERT_NULL(find_recipe(&ch, CRAFT_SMITHING, "copper jerkin"));
  TEST_ASSERT_NULL(find_recipe(&ch, CRAFT_ALCHEMY, "sword"));
}

static void test_nothing_is_used_without_a_forge_or_the_rank_or_materials(void)
{
  carry(MATERIAL_ORE, 1, 4);
  forge("copper sword");                          /* No hide */
  TEST_ASSERT_EQUAL_INT(4, carried(MATERIAL_ORE, 1));

  carry(MATERIAL_HIDE, 1, 1);
  REMOVE_BIT_AR(ROOM_FLAGS(0), ROOM_FORGE);
  forge("copper sword");
  TEST_ASSERT_EQUAL_INT(4, carried(MATERIAL_ORE, 1));

  SET_BIT_AR(ROOM_FLAGS(0), ROOM_FORGE);
  carry(MATERIAL_ORE, 2, 4);
  carry(MATERIAL_HIDE, 2, 1);
  forge("iron sword");                            /* Takes rank 5 */
  TEST_ASSERT_EQUAL_INT(4, carried(MATERIAL_ORE, 2));
  TEST_ASSERT_EQUAL_INT(0, GET_CRAFT_PROGRESS(&ch, CRAFT_SMITHING));
}

static void test_success_and_failure(void)
{
  int i, made = 0, masterworks = 0;
  struct obj_data *obj;

  ch.real_abils.str = 20;                         /* 7 to 16 make one, 17 a masterwork */
  for (i = 0; i < 2000; i++) {
    GET_CRAFT_RANK(&ch, CRAFT_SMITHING) = GET_CRAFT_PROGRESS(&ch, CRAFT_SMITHING) = 0;
    carry(MATERIAL_ORE, 1, 4);
    carry(MATERIAL_HIDE, 1, 1);
    forge("copper sword");
    for (obj = ch.carrying; obj && GET_OBJ_VNUM(obj) != 801; obj = obj->next_content)
      ;
    if (obj) {
      made++;
      TEST_ASSERT_EQUAL_INT(0, carried(MATERIAL_ORE, 1));
      TEST_ASSERT_EQUAL_INT(0, carried(MATERIAL_HIDE, 1));
      TEST_ASSERT_EQUAL_INT(4, GET_CRAFT_PROGRESS(&ch, CRAFT_SMITHING));
      if (isname("masterwork", obj->name)) {
        masterworks++;
        free(obj->name);
        free(obj->description);
        free(obj->short_description);
      }
    } else {
      TEST_ASSERT_EQUAL_INT(2, carried(MATERIAL_ORE, 1));
      TEST_ASSERT_EQUAL_INT(0, carried(MATERIAL_HIDE, 1));
      TEST_ASSERT_EQUAL_INT(2, GET_CRAFT_PROGRESS(&ch, CRAFT_SMITHING));
    }
    drop_everything();
  }
  TEST_ASSERT_INT_WITHIN(90, 1400, made);
  TEST_ASSERT_INT_WITHIN(80, 400, masterworks);
}

static void test_a_bag_of_materials_will_do(void)
{
  struct obj_data *bag = read_object(850, VIRTUAL);
  int i;

  GET_OBJ_TYPE(bag) = ITEM_CONTAINER;
  obj_to_char(bag, &ch);
  for (i = 0; i < 3; i++)
    obj_into(read_object(material_vnum(MATERIAL_ORE, 1), VIRTUAL), bag);
  carry(MATERIAL_ORE, 1, 1);

  TEST_ASSERT_EQUAL_INT(4, carried(MATERIAL_ORE, 1));
  GET_OBJ_VAL(bag, 1) = CONT_CLOSED;
  TEST_ASSERT_EQUAL_INT(1, carried(MATERIAL_ORE, 1));
  GET_OBJ_VAL(bag, 1) = 0;
  use_material(&ch, MATERIAL_ORE, 1, 4);
  TEST_ASSERT_EQUAL_INT(0, carried(MATERIAL_ORE, 1));
  TEST_ASSERT_NULL(bag->contains);
}

static int count_of(obj_vnum vnum)
{
  return count_material(ch.carrying, vnum);
}

static void test_brewing_fills_vials(void)
{
  int i, ones = 0, twos = 0;

  ch.real_abils.intel = 20;                       /* 7 to 16 make one, 17 makes two */
  for (i = 0; i < 2000; i++) {
    GET_CRAFT_RANK(&ch, CRAFT_ALCHEMY) = GET_CRAFT_PROGRESS(&ch, CRAFT_ALCHEMY) = 0;
    carry(MATERIAL_HERB, 1, 2);
    carry(MATERIAL_BONE, 1, 1);
    do_craft(&ch, " healing", 0, CRAFT_ALCHEMY);  /* No vial, so nothing happens */
    TEST_ASSERT_EQUAL_INT(2, carried(MATERIAL_HERB, 1));

    obj_to_char(read_object(VIAL_VNUM, VIRTUAL), &ch);
    do_craft(&ch, " healing", 0, CRAFT_ALCHEMY);
    ones += count_of(1060) == 1;
    twos += count_of(1060) == 2;
    TEST_ASSERT_EQUAL_INT(count_of(1060) ? 0 : 1, count_of(VIAL_VNUM));
    TEST_ASSERT_EQUAL_INT(count_of(1060) ? 0 : 1, carried(MATERIAL_HERB, 1));
    TEST_ASSERT_EQUAL_INT(0, carried(MATERIAL_BONE, 1));
    drop_everything();
  }
  TEST_ASSERT_INT_WITHIN(90, 1000, ones);
  TEST_ASSERT_INT_WITHIN(80, 400, twos);
}

static void test_potions_cannot_be_salvaged(void)
{
  obj_to_char(read_object(1060, VIRTUAL), &ch);
  do_salvage(&ch, " potion", 0, 0);
  TEST_ASSERT_EQUAL_INT(1, count_of(1060));
}

static void test_a_smith_asks_for_oil(void)
{
  char with[] = "long sword with oil  ", plain[] = "long sword", alone[] = "sword oil", oil[] = "oil";

  TEST_ASSERT_TRUE(wants_oil(with));
  TEST_ASSERT_EQUAL_STRING("long sword", with);
  TEST_ASSERT_FALSE(wants_oil(plain));
  TEST_ASSERT_EQUAL_STRING("long sword", plain);
  TEST_ASSERT_TRUE(wants_oil(alone));
  TEST_ASSERT_EQUAL_STRING("sword", alone);
  TEST_ASSERT_FALSE(wants_oil(oil));
}

static void test_oil_helps_and_is_used_up(void)
{
  int i, made = 0;

  for (i = 0; i < 2000; i++) {
    GET_CRAFT_RANK(&ch, CRAFT_SMITHING) = GET_CRAFT_PROGRESS(&ch, CRAFT_SMITHING) = 0;
    carry(MATERIAL_ORE, 1, 4);
    carry(MATERIAL_HIDE, 1, 1);
    forge("copper sword with oil");               /* None yet, so nothing happens */
    TEST_ASSERT_EQUAL_INT(4, carried(MATERIAL_ORE, 1));

    obj_to_char(read_object(OIL_VNUM, VIRTUAL), &ch);
    forge("copper sword with oil");               /* 10 or more */
    TEST_ASSERT_EQUAL_INT(0, count_of(OIL_VNUM));
    made += count_of(801);
    drop_everything();

    /* It stays where it is unless the smith asks for it. */
    carry(MATERIAL_ORE, 1, 4);
    carry(MATERIAL_HIDE, 1, 1);
    obj_to_char(read_object(OIL_VNUM, VIRTUAL), &ch);
    forge("copper sword");
    TEST_ASSERT_EQUAL_INT(1, count_of(OIL_VNUM));
    drop_everything();
  }
  TEST_ASSERT_INT_WITHIN(90, 1100, made);
}

static struct obj_data *masterwork(const struct recipe *recipe)
{
  struct obj_data *obj = read_object(recipe->object, VIRTUAL);

  make_masterwork(obj, recipe);
  return obj;
}

static void forget_strings(struct obj_data *obj)
{
  free(obj->name);
  free(obj->description);
  free(obj->short_description);
}

static void test_masterworks(void)
{
  struct obj_data *obj = masterwork(&book[0]);

  TEST_ASSERT_EQUAL_STRING("a masterwork copper long sword", obj->short_description);
  TEST_ASSERT_EQUAL_STRING("sword long copper masterwork", obj->name);
  TEST_ASSERT_EQUAL_INT(APPLY_DAMROLL, obj->affected[0].location);
  TEST_ASSERT_EQUAL_INT(2, obj->affected[0].modifier);
  TEST_ASSERT_EQUAL_INT(APPLY_HITROLL, obj->affected[1].location);
  TEST_ASSERT_EQUAL_INT(1, obj->affected[1].modifier);
  TEST_ASSERT_EQUAL_INT(1, protos[1].affected[0].modifier);
  TEST_ASSERT_EQUAL_STRING("a copper long sword", protos[1].short_description);
  forget_strings(obj);

  obj = masterwork(&book[3]);
  TEST_ASSERT_EQUAL_STRING("a masterwork iron long sword", obj->short_description);
  forget_strings(obj);

  obj = masterwork(&book[2]);
  TEST_ASSERT_EQUAL_INT(8, GET_OBJ_VAL(obj, 0));
  forget_strings(obj);

  /* Leather gives hit points instead, to stay light. */
  obj = masterwork(&book[1]);
  TEST_ASSERT_EQUAL_INT(3, GET_OBJ_VAL(obj, 0));
  TEST_ASSERT_EQUAL_INT(APPLY_HIT, obj->affected[0].location);
  TEST_ASSERT_EQUAL_INT(10, obj->affected[0].modifier);
  forget_strings(obj);
}

static void test_salvage_gives_half_back(void)
{
  obj_to_char(read_object(806, VIRTUAL), &ch);
  do_salvage(&ch, " breastplate", 0, 0);
  TEST_ASSERT_EQUAL_INT(3, carried(MATERIAL_ORE, 1));
  TEST_ASSERT_EQUAL_INT(1, carried(MATERIAL_HIDE, 1));

  /* Only what was crafted. */
  drop_everything();
  proto(850, ITEM_ARMOR, "helm", "a helm");
  obj_to_char(read_object(850, VIRTUAL), &ch);
  do_salvage(&ch, " helm", 0, 0);
  TEST_ASSERT_NOT_NULL(ch.carrying);
  TEST_ASSERT_EQUAL_INT(850, GET_OBJ_VNUM(ch.carrying));
}

int main(void)
{
  UNITY_BEGIN();
  RUN_TEST(test_half_a_level_is_the_limit);
  RUN_TEST(test_ranks_open_tiers);
  RUN_TEST(test_bonuses);
  RUN_TEST(test_practice_makes_ranks);
  RUN_TEST(test_the_best_recipe_is_chosen);
  RUN_TEST(test_nothing_is_used_without_a_forge_or_the_rank_or_materials);
  RUN_TEST(test_success_and_failure);
  RUN_TEST(test_a_bag_of_materials_will_do);
  RUN_TEST(test_brewing_fills_vials);
  RUN_TEST(test_potions_cannot_be_salvaged);
  RUN_TEST(test_a_smith_asks_for_oil);
  RUN_TEST(test_oil_helps_and_is_used_up);
  RUN_TEST(test_masterworks);
  RUN_TEST(test_salvage_gives_half_back);
  return UNITY_END();
}

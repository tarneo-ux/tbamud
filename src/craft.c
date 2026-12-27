/**************************************************************************
*  File: craft.c                                           Part of tbaMUD *
*  Usage: Making things in workshops, and getting better at it.           *
*                                                                         *
*  Every craft has a rank, which goes up with use and costs no practices. *
*  Recipes are in lib/misc/recipes. What they make are ordinary objects,  *
*  so the numbers of a sword or a helmet can be changed with oedit.       *
*                                                                         *
*  All rights reserved.  See license for complete information.            *
**************************************************************************/

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "interpreter.h"
#include "handler.h"
#include "db.h"
#include "act.h"
#include "modify.h"
#include "class.h"
#include "constants.h"
#include "d20.h"
#include "race.h"
#include "craft.h"
#include "gather.h"

/* Must be in the same order as the defines in structs.h. */
const char *craft_names[] = { "smithing", "alchemy", "\n" };

static const struct {
  int room_flag;              /* Where it is done */
  const char *command;
  const char *no_room;
} crafts[NUM_CRAFTS] = {
  { ROOM_FORGE, "forge", "You need a forge for that. There is one inside the east gate of Midgaard.\r\n" },
  { ROOM_LAB, "brew", "You need an alchemist's workshop for that. There is one inside the west gate of Midgaard.\r\n" }
};

static const struct {
  obj_vnum first;             /* The first tier's. The others follow it. */
  const char *pieces[2];      /* One, and more than one */
  const char *names[NUM_TIERS];
} materials[NUM_MATERIALS] = {
  { ORE_VNUM,  { "lump", "lumps" },
    { "copper ore", "iron ore", "cold iron ore", "mithral ore", "adamantine ore" } },
  { HERB_VNUM, { "bunch", "bunches" },
    { "yarrow", "feverfew", "nightshade", "moonwort", "dragonsbane" } },
  { HIDE_VNUM, { "piece", "pieces" },
    { "rough hide", "thick hide", "heavy hide", "great hide", "elder hide" } },
  { BONE_VNUM, { "piece", "pieces" },
    { "small bone", "sturdy bone", "dense bone", "great bone", "elder bone" } }
};

static struct recipe *recipes = NULL;
static int num_recipes = 0;

/* ------------------------------------------------------------------------
 * Recipes
 * ------------------------------------------------------------------------ */

static int find_craft(const char *name)
{
  int craft;

  for (craft = 0; craft < NUM_CRAFTS; craft++)
    if (!str_cmp(name, craft_names[craft]))
      return craft;

  return -1;
}

static bool recipe_ok(const struct recipe *recipe)
{
  int i, total = 0;

  for (i = 0; i < NUM_MATERIALS; i++) {
    if (recipe->needs[i] < 0)
      return FALSE;
    total += recipe->needs[i];
  }

  return recipe->craft >= 0 && crafts[recipe->craft].command && recipe->tier >= 1 && recipe->tier <= NUM_TIERS && total > 0;
}

void load_recipes(void)
{
  FILE *fl;
  char line[READ_SIZE], craft[READ_SIZE];
  struct recipe entry;
  int object;

  free_recipes();

  if (!(fl = fopen(RECIPE_FILE, "r"))) {
    log("No recipe file '%s': nothing can be made.", RECIPE_FILE);
    return;
  }

  while (get_line(fl, line, sizeof(line))) {
    if (*line == '$')
      break;
    if (sscanf(line, "%s %d %d %d %d %d %d", craft, &object, &entry.tier,
               &entry.needs[MATERIAL_ORE], &entry.needs[MATERIAL_HERB],
               &entry.needs[MATERIAL_HIDE], &entry.needs[MATERIAL_BONE]) != 7) {
      log("SYSERR: Bad line in %s: '%s'", RECIPE_FILE, line);
      continue;
    }
    entry.craft = find_craft(craft);
    entry.object = object;
    if (!recipe_ok(&entry)) {
      log("SYSERR: Bad recipe in %s: '%s'", RECIPE_FILE, line);
      continue;
    }
    if (real_object(entry.object) == NOTHING)   /* As in the mini-mud */
      continue;
    RECREATE(recipes, struct recipe, num_recipes + 1);
    recipes[num_recipes++] = entry;
  }

  fclose(fl);
}

void free_recipes(void)
{
  if (recipes)
    free(recipes);
  recipes = NULL;
  num_recipes = 0;
}

obj_vnum material_vnum(int material, int tier)
{
  return materials[material].first + tier - 1;
}

/* The recipe that made obj, or NULL. */
static const struct recipe *recipe_of(struct obj_data *obj)
{
  int i;

  for (i = 0; i < num_recipes; i++)
    if (GET_OBJ_VNUM(obj) == recipes[i].object)
      return &recipes[i];

  return NULL;
}

static struct obj_data *recipe_proto(const struct recipe *recipe)
{
  return &obj_proto[real_object(recipe->object)];
}

/* Is every word of argument one of the keywords of what a recipe makes? */
static bool recipe_matches(const struct recipe *recipe, char *argument)
{
  char word[MAX_INPUT_LENGTH];

  for (argument = one_argument(argument, word); *word; argument = one_argument(argument, word))
    if (!isname(word, recipe_proto(recipe)->name))
      return FALSE;

  return TRUE;
}

/* What ch means by argument: the best that they can make, or if they can make
 * none, the simplest. */
static const struct recipe *find_recipe(struct char_data *ch, int craft, char *argument)
{
  const struct recipe *best = NULL;
  int i, tier = rank_tier(craft_rank(ch, craft));

  for (i = 0; i < num_recipes; i++) {
    if (recipes[i].craft != craft || !recipe_matches(&recipes[i], argument))
      continue;
    if (!best || (recipes[i].tier <= tier ? recipes[i].tier > best->tier || best->tier > tier :
                                            recipes[i].tier < best->tier))
      best = &recipes[i];
  }

  return best;
}

/* ------------------------------------------------------------------------
 * Ranks
 * ------------------------------------------------------------------------ */

/* Nobody is better at a craft than half their level, rounded up. */
int craft_rank_cap(int level)
{
  return MAX(0, MIN(MAX_CRAFT_RANK, (level + 1) / 2));
}

/* The rank that ch works at. Someone who has remorted may have a higher one,
 * and grows back into it. */
int craft_rank(struct char_data *ch, int craft)
{
  return IS_NPC(ch) ? 0 : MIN(GET_CRAFT_RANK(ch, craft), craft_rank_cap(GET_LEVEL(ch)));
}

/* The best tier open to a rank. */
int rank_tier(int rank)
{
  return MAX(1, MIN(NUM_TIERS, rank / RANKS_PER_TIER + 1));
}

int craft_dc(int tier)
{
  return 7 + 5 * tier;
}

/* Metal takes strength, leather a steady hand, and potions a sharp mind. Only
 * a character's own scores count, so nobody changes clothes to work. */
int craft_bonus(struct char_data *ch, const struct recipe *recipe)
{
  bool metal = recipe->needs[MATERIAL_ORE] > 0;
  int bonus;

  if (recipe->craft == CRAFT_ALCHEMY) {
    bonus = ability_mod(ch->real_abils.intel);
    if (IS_MAGIC_USER(ch) || IS_CLERIC(ch))
      bonus++;
    if (GET_RACE(ch) == RACE_GNOME)
      bonus += 2;
    return bonus;
  }

  bonus = ability_mod(metal ? ch->real_abils.str : ch->real_abils.dex);
  if (IS_WARRIOR(ch) || IS_PALADIN(ch))
    bonus++;
  if (metal && GET_RACE(ch) == RACE_DWARF)
    bonus += 2;

  return bonus;
}

/* Progress is counted in half points. This many lead to the next rank. */
static int progress_needed(int rank)
{
  return 2 * (4 + rank);
}

/* Learn from an attempt. Only work near the best that ch can do teaches
 * anything, and success teaches twice as much as failure. */
void practice_craft(struct char_data *ch, int craft, int tier, bool success)
{
  int below = rank_tier(craft_rank(ch, craft)) - tier;

  if (below > 1 || GET_CRAFT_RANK(ch, craft) >= craft_rank_cap(GET_LEVEL(ch)))
    return;

  GET_CRAFT_PROGRESS(ch, craft) += (success ? 4 : 2) / (below > 0 ? 2 : 1);

  if (GET_CRAFT_PROGRESS(ch, craft) < progress_needed(GET_CRAFT_RANK(ch, craft)))
    return;

  GET_CRAFT_PROGRESS(ch, craft) -= progress_needed(GET_CRAFT_RANK(ch, craft));
  GET_CRAFT_RANK(ch, craft)++;
  send_to_char(ch, "\tYYou reach rank %d in %s!\tn\r\n", GET_CRAFT_RANK(ch, craft),
      craft_names[craft]);
}

static void show_rank(struct char_data *ch, int craft)
{
  int rank = craft_rank(ch, craft), full = GET_CRAFT_RANK(ch, craft);
  int half = GET_CRAFT_PROGRESS(ch, craft);

  send_to_char(ch, "Your rank in %s is %d.", craft_names[craft], rank);
  if (full > rank)
    send_to_char(ch, " You have reached %d before, and your level will\r\n"
        "bring it back.\r\n", full);
  else if (full >= MAX_CRAFT_RANK)
    send_to_char(ch, " There is nothing more to learn.\r\n");
  else if (full >= craft_rank_cap(GET_LEVEL(ch)))
    send_to_char(ch, " To go further, you need to gain a level.\r\n");
  else
    send_to_char(ch, " You have %d%s of the %d points it takes to reach the next.\r\n",
        half / 2, half % 2 ? ".5" : "", progress_needed(full) / 2);
}

/* ------------------------------------------------------------------------
 * Materials
 * ------------------------------------------------------------------------ */

/* The next of a kind in a list or in open containers there. */
static struct obj_data *find_material(struct obj_data *list, obj_vnum vnum)
{
  struct obj_data *found;

  for (; list; list = list->next_content) {
    if (GET_OBJ_VNUM(list) == vnum)
      return list;
    if (GET_OBJ_TYPE(list) == ITEM_CONTAINER && !OBJVAL_FLAGGED(list, CONT_CLOSED) &&
        (found = find_material(list->contains, vnum)))
      return found;
  }

  return NULL;
}

static int count_material(struct obj_data *list, obj_vnum vnum)
{
  int count = 0;

  for (; list; list = list->next_content) {
    if (GET_OBJ_VNUM(list) == vnum)
      count++;
    else if (GET_OBJ_TYPE(list) == ITEM_CONTAINER && !OBJVAL_FLAGGED(list, CONT_CLOSED))
      count += count_material(list->contains, vnum);
  }

  return count;
}

static void use_material(struct char_data *ch, int material, int tier, int amount)
{
  struct obj_data *obj;

  while (amount-- > 0 && (obj = find_material(ch->carrying, material_vnum(material, tier))))
    extract_obj(obj);
}

/* Give ch some of a material. What they cannot carry is left on the ground. */
void give_material(struct char_data *ch, int material, int tier, int amount)
{
  obj_rnum proto = real_object(material_vnum(material, tier));
  struct obj_data *obj;
  int i, dropped = 0;

  if (proto == NOTHING) {
    log("SYSERR: No object #%d for what %s gathered.", material_vnum(material, tier), GET_NAME(ch));
    return;
  }

  send_to_char(ch, "You get %d %s of %s.\r\n", amount, materials[material].pieces[amount > 1],
      materials[material].names[tier - 1]);

  for (i = 0; i < amount; i++) {
    obj = read_object(proto, REAL);
    if (CAN_CARRY_OBJ(ch, obj))
      obj_to_char(obj, ch);
    else {
      obj_to_room(obj, IN_ROOM(ch));
      dropped++;
    }
  }

  if (dropped)
    send_to_char(ch, "You cannot carry %s, and leave %s on the ground.\r\n",
        dropped == amount ? "any more" : "it all",
        dropped == amount ? "everything" : "the rest");
}

/* "4 copper ore and 1 rough hide" */
static void list_needs(const struct recipe *recipe, char *buf, size_t size)
{
  int i, kinds = 0, listed = 0;
  size_t len = 0;

  for (i = 0; i < NUM_MATERIALS; i++)
    kinds += recipe->needs[i] > 0;

  *buf = '\0';
  for (i = 0; i < NUM_MATERIALS && len < size; i++) {
    if (!recipe->needs[i])
      continue;
    len += snprintf(buf + len, size - len, "%s%d %s",
        !listed ? "" : listed + 1 == kinds ? " and " : ", ",
        recipe->needs[i], materials[i].names[recipe->tier - 1]);
    listed++;
  }
}

static bool has_needs(struct char_data *ch, const struct recipe *recipe)
{
  int i;

  for (i = 0; i < NUM_MATERIALS; i++)
    if (count_material(ch->carrying, material_vnum(i, recipe->tier)) < recipe->needs[i])
      return FALSE;

  return recipe->craft != CRAFT_ALCHEMY || find_material(ch->carrying, VIAL_VNUM);
}

/* A smith can ask for tempering oil: "long sword with oil". Take that off the
 * end of argument, and say whether it was there. */
static bool wants_oil(char *argument)
{
  char *word, *end = argument + strlen(argument);

  while (end > argument && isspace(*(end - 1)))
    *--end = '\0';
  if (!(word = strrchr(argument, ' ')) || str_cmp(word + 1, "oil"))
    return FALSE;
  *word = '\0';
  if ((word = strrchr(argument, ' ')) && !str_cmp(word + 1, "with"))
    *word = '\0';

  return TRUE;
}

/* ------------------------------------------------------------------------
 * Making things
 * ------------------------------------------------------------------------ */

static void add_to_apply(struct obj_data *obj, int location, int amount)
{
  int i;

  for (i = 0; i < MAX_OBJ_AFFECT; i++)
    if (obj->affected[i].location == location) {
      obj->affected[i].modifier += amount;
      return;
    }
  for (i = 0; i < MAX_OBJ_AFFECT; i++)
    if (obj->affected[i].location == APPLY_NONE) {
      obj->affected[i].location = location;
      obj->affected[i].modifier = amount;
      return;
    }
}

/* Turn a new object into the best of its kind. */
void make_masterwork(struct obj_data *obj, const struct recipe *recipe)
{
  char buf[MAX_STRING_LENGTH], *rest = obj->short_description;

  if (GET_OBJ_TYPE(obj) == ITEM_WEAPON) {
    add_to_apply(obj, APPLY_HITROLL, 1);
    add_to_apply(obj, APPLY_DAMROLL, 1);
  } else if (CAN_WEAR(obj, ITEM_WEAR_BODY) && !recipe->needs[MATERIAL_ORE])
    add_to_apply(obj, APPLY_HIT, 10);        /* Leather has to stay light */
  else if (GET_OBJ_TYPE(obj) == ITEM_ARMOR)
    GET_OBJ_VAL(obj, 0)++;

  GET_OBJ_COST(obj) *= 2;

  /* The strings still belong to the prototype, so they are not freed. */
  if (!strncmp(rest, "a ", 2))
    rest += 2;
  else if (!strncmp(rest, "an ", 3))
    rest += 3;
  snprintf(buf, sizeof(buf), "a masterwork %s", rest);
  obj->short_description = strdup(buf);
  snprintf(buf, sizeof(buf), "A masterwork %s lies here.", rest);
  obj->description = strdup(buf);
  snprintf(buf, sizeof(buf), "%s masterwork", obj->name);
  obj->name = strdup(buf);
}

/* What ch can make, and what it takes. */
static void list_recipes(struct char_data *ch, int craft)
{
  char buf[MAX_STRING_LENGTH], needs[MAX_INPUT_LENGTH];
  int i, tier, best = rank_tier(craft_rank(ch, craft));
  size_t len = 0;
  bool heading;

  show_rank(ch, craft);
  if (craft == CRAFT_ALCHEMY)
    send_to_char(ch, "Everything you brew also takes an empty vial.\r\n");

  *buf = '\0';
  for (tier = 1; tier <= best; tier++)
    for (heading = FALSE, i = 0; i < num_recipes && len < sizeof(buf); i++) {
      if (recipes[i].craft != craft || recipes[i].tier != tier)
        continue;
      if (!heading)
        len += snprintf(buf + len, sizeof(buf) - len,
            "\r\nTier %d, for levels %d and up. You need %d, or %d %s.\r\n",
            tier, MAX(1, 10 * (tier - 1)), craft_dc(tier), craft_dc(tier) + MASTERWORK_MARGIN,
            craft == CRAFT_ALCHEMY ? "to make two" : "for a masterwork");
      heading = TRUE;
      if (len >= sizeof(buf))
        break;
      list_needs(&recipes[i], needs, sizeof(needs));
      len += snprintf(buf + len, sizeof(buf) - len, "  %-36s d20 %+3d   %s\r\n",
          recipe_proto(&recipes[i])->short_description,
          craft_rank(ch, craft) + craft_bonus(ch, &recipes[i]), needs);
    }

  page_string(ch->desc, buf, TRUE);
}

/* What ch cannot carry is left on the ground. */
static void hand_over(struct char_data *ch, struct obj_data *obj)
{
  if (CAN_CARRY_OBJ(ch, obj))
    obj_to_char(obj, ch);
  else {
    send_to_char(ch, "You cannot carry it, and leave it on the ground.\r\n");
    obj_to_room(obj, IN_ROOM(ch));
  }
}

static void finish_object(struct char_data *ch, const struct recipe *recipe, bool masterwork)
{
  struct obj_data *obj = read_object(recipe->object, VIRTUAL);

  if (!obj)
    return;

  if (masterwork && recipe->craft == CRAFT_ALCHEMY)
    act("\tYYou have outdone yourself! There is enough for two of $p.\tn", FALSE, ch, obj, 0, TO_CHAR);
  else {
    if (masterwork)
      make_masterwork(obj, recipe);
    act(masterwork ? "\tYYou have outdone yourself! You make $p.\tn" : "You make $p.",
        FALSE, ch, obj, 0, TO_CHAR);
  }
  act("$n makes $p.", TRUE, ch, obj, 0, TO_ROOM);

  hand_over(ch, obj);
  if (masterwork && recipe->craft == CRAFT_ALCHEMY && (obj = read_object(recipe->object, VIRTUAL)))
    hand_over(ch, obj);
}

ACMD(do_craft)
{
  const struct recipe *recipe;
  char needs[MAX_INPUT_LENGTH];
  int craft = subcmd, i, die, bonus, total;
  bool success, oil;
  struct obj_data *extra = NULL;       /* The oil or the vial */

  if (IS_NPC(ch))
    return;

  skip_spaces(&argument);
  if (!*argument) {
    list_recipes(ch, craft);
    return;
  }
  if (FIGHTING(ch)) {
    send_to_char(ch, "You are too busy fighting!\r\n");
    return;
  }
  if (!ROOM_FLAGGED(IN_ROOM(ch), crafts[craft].room_flag)) {
    send_to_char(ch, "%s", crafts[craft].no_room);
    return;
  }
  oil = craft == CRAFT_SMITHING && wants_oil(argument);
  if (!(recipe = find_recipe(ch, craft, argument))) {
    send_to_char(ch, "You know of no way to make that. Type '%s' to see what you can make.\r\n",
        crafts[craft].command);
    return;
  }
  if (recipe->tier > rank_tier(craft_rank(ch, craft))) {
    send_to_char(ch, "You need rank %d in %s to make %s.\r\n",
        (recipe->tier - 1) * RANKS_PER_TIER, craft_names[craft],
        recipe_proto(recipe)->short_description);
    return;
  }
  if (!has_needs(ch, recipe)) {
    list_needs(recipe, needs, sizeof(needs));
    send_to_char(ch, "To make %s, you need %s%s.\r\n", recipe_proto(recipe)->short_description,
        needs, craft == CRAFT_ALCHEMY ? ", and an empty vial" : "");
    return;
  }
  if (oil && !(extra = find_material(ch->carrying, OIL_VNUM + recipe->tier - 1))) {
    send_to_char(ch, "To make %s, you need oil of tier %d. Alchemists brew it from %s.\r\n",
        recipe_proto(recipe)->short_description, recipe->tier,
        materials[MATERIAL_HERB].names[recipe->tier - 1]);
    return;
  }

  die = roll_d20();
  bonus = craft_rank(ch, craft) + craft_bonus(ch, recipe) + (oil ? OIL_BONUS : 0);
  total = die + bonus;
  success = die != 1 && total >= craft_dc(recipe->tier);

  if (!PRF_FLAGGED(ch, PRF_NOROLLS))
    send_to_char(ch, "[%s: %d %c %d = %d against %d]\r\n",
        craft == CRAFT_SMITHING ? "Smithing" : "Alchemy", die, bonus < 0 ? '-' : '+',
        abs(bonus), total, craft_dc(recipe->tier));

  for (i = 0; i < NUM_MATERIALS; i++)
    use_material(ch, i, recipe->tier, success ? recipe->needs[i] : (recipe->needs[i] + 1) / 2);
  /* The oil is gone either way, but a vial is only filled if there is something
   * to put in it. */
  if (craft == CRAFT_ALCHEMY && success)
    extra = find_material(ch->carrying, VIAL_VNUM);
  if (extra)
    extract_obj(extra);

  if (success)
    finish_object(ch, recipe, total >= craft_dc(recipe->tier) + MASTERWORK_MARGIN);
  else {
    send_to_char(ch, "You fail to make %s, and ruin half of the materials.\r\n",
        recipe_proto(recipe)->short_description);
    act("$n works for a while, and throws away what comes of it.", TRUE, ch, 0, 0, TO_ROOM);
  }

  practice_craft(ch, craft, recipe->tier, success);
  WAIT_STATE(ch, PULSE_VIOLENCE * 2);
}

/* Take something crafted apart, for half of what went into it. */
ACMD(do_salvage)
{
  char arg[MAX_INPUT_LENGTH];
  const struct recipe *recipe;
  struct obj_data *obj;
  int i;

  if (IS_NPC(ch))
    return;

  one_argument(argument, arg);
  if (!*arg) {
    send_to_char(ch, "What do you want to salvage?\r\n");
    return;
  }
  if (FIGHTING(ch)) {
    send_to_char(ch, "You are too busy fighting!\r\n");
    return;
  }
  if (!(obj = get_obj_in_list_vis(ch, arg, NULL, ch->carrying))) {
    send_to_char(ch, "You don't seem to have %s %s.\r\n", AN(arg), arg);
    return;
  }
  if (!(recipe = recipe_of(obj))) {
    act("$p was not made by a crafter. You would get nothing useful out of it.",
        FALSE, ch, obj, 0, TO_CHAR);
    return;
  }
  if (recipe->craft == CRAFT_ALCHEMY) {
    act("There is no getting the herbs back out of $p.", FALSE, ch, obj, 0, TO_CHAR);
    return;
  }
  if (!ROOM_FLAGGED(IN_ROOM(ch), crafts[recipe->craft].room_flag)) {
    send_to_char(ch, "%s", crafts[recipe->craft].no_room);
    return;
  }

  act("You take $p apart.", FALSE, ch, obj, 0, TO_CHAR);
  act("$n takes $p apart.", TRUE, ch, obj, 0, TO_ROOM);
  extract_obj(obj);
  for (i = 0; i < NUM_MATERIALS; i++)
    if (recipe->needs[i] / 2 > 0)
      give_material(ch, i, recipe->tier, recipe->needs[i] / 2);

  WAIT_STATE(ch, PULSE_VIOLENCE);
}

/**************************************************************************
*  File: gather.c                                          Part of tbaMUD *
*  Usage: Mining, picking herbs and harvesting corpses, for materials.    *
*                                                                         *
*  Veins and patches are objects that nobody can pick up. They turn up in *
*  random rooms, nearly always ones that a builder has flagged ORE or     *
*  HERB. Each is gone once it has been worked, and another turns up       *
*  somewhere else in the zone after a while.                              *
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
#include "class.h"
#include "d20.h"
#include "feats.h"
#include "spells.h"
#include "gather.h"

/* A zone aims for one vein for this many flagged rooms, within limits. */
#define ROOMS_PER_NODE      6
#define MIN_NODES           2
#define MAX_NODES           8

/* One in this many of what is missing turns up again each game hour. */
#define REGROW_CHANCE       5

/* One in this many turns up away from the flagged rooms. */
#define STRAY_CHANCE       10

static const struct {
  int flag;                       /* Rooms where it is likely */
  int sectors[2];                 /* Rooms where it can stray */
  obj_vnum node;                  /* What stands in the room... */
  int material;                   /* ...and what it gives */
  const char *tool;               /* Keyword that a tool must have */
  const char *skill;              /* What a player's dice are for */
  const char *no_tool;
  const char *none_here;
  const char *fail;
  const char *to_room;
  int craft;                      /* The craft whose rank helps */
} kinds[NUM_GATHER_KINDS] = {
  { ROOM_ORE, { SECT_HILLS, SECT_MOUNTAIN }, VEIN_VNUM, MATERIAL_ORE, "pick", "Mining",
    "You need a pick to mine with. The smith by the east gate of Midgaard sells them.\r\n",
    "You see no vein of ore here.\r\n",
    "The vein shatters under your pick, and most of the ore is lost.\r\n",
    "$n swings a pick at $p until nothing is left of it.",
    CRAFT_SMITHING },
  { ROOM_HERB, { SECT_FIELD, SECT_FOREST }, PATCH_VNUM, MATERIAL_HERB, "sickle", "Gathering",
    "You need a sickle to gather herbs. The alchemist by the west gate of Midgaard sells them.\r\n",
    "You see no herbs worth gathering here.\r\n",
    "You crush most of the herbs as you cut them.\r\n",
    "$n cuts $p down to the roots.",
    CRAFT_ALCHEMY }
};

static struct gather_zone *gather_zones = NULL;
static int num_gather_zones = 0;

/* ------------------------------------------------------------------------
 * Which tier a zone has
 * ------------------------------------------------------------------------ */

/* Read the tier of each zone. A zone that is not in the file goes by its
 * level range, so a builder only needs the room flags to get started. */
void load_gathering(void)
{
  FILE *fl;
  char line[READ_SIZE];
  struct gather_zone entry;
  int zone;

  free_gathering();

  if (!(fl = fopen(GATHER_FILE, "r"))) {
    log("No gathering file '%s': every zone goes by its level range.", GATHER_FILE);
    return;
  }

  while (get_line(fl, line, sizeof(line))) {
    if (*line == '$')
      break;
    if (sscanf(line, "%d %d %d", &zone, &entry.tier[GATHER_ORE],
               &entry.tier[GATHER_HERB]) != 3 ||
        entry.tier[GATHER_ORE] < 0 || entry.tier[GATHER_ORE] > NUM_TIERS ||
        entry.tier[GATHER_HERB] < 0 || entry.tier[GATHER_HERB] > NUM_TIERS) {
      log("SYSERR: Bad line in %s: '%s'", GATHER_FILE, line);
      continue;
    }
    entry.zone = zone;
    RECREATE(gather_zones, struct gather_zone, num_gather_zones + 1);
    gather_zones[num_gather_zones++] = entry;
  }

  fclose(fl);
}

void free_gathering(void)
{
  if (gather_zones)
    free(gather_zones);
  gather_zones = NULL;
  num_gather_zones = 0;
}

int level_tier(int level)
{
  return MAX(1, MIN(NUM_TIERS, level / 10 + 1));
}

int gather_tier(zone_rnum zone, int kind)
{
  int i;

  for (i = 0; i < num_gather_zones; i++)
    if (gather_zones[i].zone == zone_table[zone].number && gather_zones[i].tier[kind])
      return gather_zones[i].tier[kind];

  return level_tier((zone_table[zone].min_level + zone_table[zone].max_level) / 2);
}

/* ------------------------------------------------------------------------
 * Where veins and patches turn up
 * ------------------------------------------------------------------------ */

/* How many there should be in a zone with so many flagged rooms. */
int gather_target(int rooms)
{
  if (rooms <= 0)
    return 0;

  /* No more than there are rooms for, in a zone with only one. */
  return MIN(rooms, MAX(MIN_NODES, MIN(MAX_NODES, (rooms + ROOMS_PER_NODE - 1) / ROOMS_PER_NODE)));
}

/* The kind of thing that obj is to gather, or -1. */
static int node_kind(struct obj_data *obj)
{
  int kind;

  for (kind = 0; kind < NUM_GATHER_KINDS; kind++)
    if (GET_OBJ_VNUM(obj) != NOTHING && GET_OBJ_VNUM(obj) >= kinds[kind].node &&
        GET_OBJ_VNUM(obj) < kinds[kind].node + NUM_TIERS)
      return kind;

  return -1;
}

static bool room_is_free(room_rnum room)
{
  struct obj_data *obj;
  int door;

  if (ROOM_FLAGGED(room, ROOM_DEATH) || ROOM_FLAGGED(room, ROOM_GODROOM) ||
      ROOM_FLAGGED(room, ROOM_HOUSE) || ROOM_FLAGGED(room, ROOM_PRIVATE))
    return FALSE;

  for (door = 0; door < NUM_OF_DIRS && !W_EXIT(room, door); door++)
    ;
  if (door == NUM_OF_DIRS)
    return FALSE;

  for (obj = world[room].contents; obj; obj = obj->next_content)
    if (node_kind(obj) >= 0)
      return FALSE;

  return TRUE;
}

static bool room_suits(room_rnum room, int kind, bool stray)
{
  /* A bool is only a char, too small to hold the flag itself. */
  bool flagged = ROOM_FLAGGED(room, kinds[kind].flag) ? TRUE : FALSE;

  if (!stray)
    return flagged;

  return !flagged &&
         (world[room].sector_type == kinds[kind].sectors[0] ||
          world[room].sector_type == kinds[kind].sectors[1]);
}

/* A random room of zone for one more, or NOWHERE. */
static room_rnum pick_room(zone_rnum zone, int kind, bool stray)
{
  room_rnum room, choice = NOWHERE;
  int seen = 0;

  for (room = 0; room <= top_of_world; room++)
    if (world[room].zone == zone && room_suits(room, kind, stray) &&
        room_is_free(room) && rand_number(1, ++seen) == 1)
      choice = room;

  return choice;
}

static void grow_one(zone_rnum zone, int kind)
{
  obj_rnum proto = real_object(kinds[kind].node + gather_tier(zone, kind) - 1);
  room_rnum room = NOWHERE;

  if (proto == NOTHING)
    return;

  if (rand_number(1, STRAY_CHANCE) == 1)
    room = pick_room(zone, kind, TRUE);
  if (room == NOWHERE)
    room = pick_room(zone, kind, FALSE);
  if (room != NOWHERE)
    obj_to_room(read_object(proto, REAL), room);
}

/* Bring every zone closer to what it should have, or all the way there. The
 * flags are counted each time, so a builder's changes work at once. */
static void grow(bool all)
{
  struct obj_data *obj;
  room_rnum room;
  zone_rnum zone;
  struct { int of[NUM_GATHER_KINDS]; } *missing;
  int kind;

  if (!(missing = calloc(top_of_zone_table + 1, sizeof(*missing)))) {
    log("SYSERR: No memory to place ore and herbs.");
    return;
  }

  for (room = 0; room <= top_of_world; room++)
    for (kind = 0; kind < NUM_GATHER_KINDS; kind++)
      if (ROOM_FLAGGED(room, kinds[kind].flag))
        missing[world[room].zone].of[kind]++;

  for (zone = 0; zone <= top_of_zone_table; zone++)
    for (kind = 0; kind < NUM_GATHER_KINDS; kind++)
      missing[zone].of[kind] = gather_target(missing[zone].of[kind]);

  for (obj = object_list; obj; obj = obj->next)
    if (IN_ROOM(obj) != NOWHERE && (kind = node_kind(obj)) >= 0)
      missing[world[IN_ROOM(obj)].zone].of[kind]--;

  for (zone = 0; zone <= top_of_zone_table; zone++)
    for (kind = 0; kind < NUM_GATHER_KINDS; kind++)
      for (; missing[zone].of[kind] > 0; missing[zone].of[kind]--)
        if (all || rand_number(1, REGROW_CHANCE) == 1)
          grow_one(zone, kind);

  free(missing);
}

/* When the game starts, everything is there already. */
void stock_gathering(void)
{
  grow(TRUE);
}

/* Called once each game hour. */
void gather_update(void)
{
  grow(FALSE);
}

/* ------------------------------------------------------------------------
 * Mining and picking
 * ------------------------------------------------------------------------ */

int gather_dc(int tier)
{
  return 2 + 5 * tier;
}

/* Only a character's own scores count, so nobody changes clothes to dig. */
int gather_bonus(struct char_data *ch, int kind)
{
  int score = (kind == GATHER_ORE) ? ch->real_abils.str : ch->real_abils.wis;

  return craft_rank(ch, kinds[kind].craft) + ability_mod(score) + (IS_RANGER(ch) ? 1 : 0);
}

static bool has_tool(struct char_data *ch, const char *keyword)
{
  struct obj_data *obj;
  int i;

  for (i = 0; i < NUM_WEARS; i++)
    if (GET_EQ(ch, i) && isname(keyword, GET_EQ(ch, i)->name))
      return TRUE;
  for (obj = ch->carrying; obj; obj = obj->next_content)
    if (isname(keyword, obj->name))
      return TRUE;

  return FALSE;
}

ACMD(do_gather)
{
  struct obj_data *node;
  int kind = subcmd, tier, die, bonus;
  bool success;

  if (IS_NPC(ch))
    return;

  if (FIGHTING(ch)) {
    send_to_char(ch, "You are too busy fighting!\r\n");
    return;
  }

  for (node = world[IN_ROOM(ch)].contents; node; node = node->next_content)
    if (node_kind(node) == kind && CAN_SEE_OBJ(ch, node))
      break;

  if (!node) {
    send_to_char(ch, "%s", kinds[kind].none_here);
    return;
  }
  if (!has_tool(ch, kinds[kind].tool)) {
    send_to_char(ch, "%s", kinds[kind].no_tool);
    return;
  }

  tier = GET_OBJ_VNUM(node) - kinds[kind].node + 1;
  die = roll_d20();
  bonus = gather_bonus(ch, kind);
  success = die != 1 && die + bonus >= gather_dc(tier);

  act(kinds[kind].to_room, TRUE, ch, node, 0, TO_ROOM);
  if (!PRF_FLAGGED(ch, PRF_NOROLLS))
    send_to_char(ch, "[%s: %d %c %d = %d against %d]\r\n", kinds[kind].skill, die,
        bonus < 0 ? '-' : '+', abs(bonus), die + bonus, gather_dc(tier));
  if (!success)
    send_to_char(ch, "%s", kinds[kind].fail);

  extract_obj(node);
  give_material(ch, kinds[kind].material, tier, success ? rand_number(2, 4) : 1);

  WAIT_STATE(ch, PULSE_VIOLENCE * 2);
}

/* The corpse that ch means: one that still has something to give, if any. */
static struct obj_data *find_corpse(struct char_data *ch, char *name)
{
  struct obj_data *obj;

  for (obj = world[IN_ROOM(ch)].contents; obj; obj = obj->next_content)
    if (IS_CORPSE(obj) && obj->harvest.tier && CAN_SEE_OBJ(ch, obj) && isname(name, obj->name))
      return obj;

  return get_obj_in_list_vis(ch, name, NULL, world[IN_ROOM(ch)].contents);
}

/* harvest <corpse>: take the hide and the bone of what was killed. Each corpse
 * gives one try. */
ACMD(do_harvest)
{
  char arg[MAX_INPUT_LENGTH];
  struct obj_data *corpse;
  struct harvest_data harvest;

  if (IS_NPC(ch))
    return;

  if (!GET_SKILL(ch, SKILL_HARVEST)) {
    send_to_char(ch, "You do not know how. From level 5, you can practice it at your guild.\r\n");
    return;
  }
  if (FIGHTING(ch)) {
    send_to_char(ch, "You are too busy fighting!\r\n");
    return;
  }

  one_argument(argument, arg);
  if (!(corpse = find_corpse(ch, *arg ? arg : strcpy(arg, "corpse")))) {
    send_to_char(ch, "You see nothing like that to harvest here.\r\n");
    return;
  }
  if (!IS_CORPSE(corpse) || !corpse->harvest.tier) {
    act("There is nothing to harvest from $p.", FALSE, ch, corpse, 0, TO_CHAR);
    return;
  }
  if (!has_tool(ch, "knife")) {
    send_to_char(ch, "You need a knife for that. The smith by the east gate of Midgaard sells them.\r\n");
    return;
  }

  harvest = corpse->harvest;
  corpse->harvest.tier = 0;
  WAIT_STATE(ch, PULSE_VIOLENCE * 2);

  act("$n sets to work on $p with a knife.", TRUE, ch, corpse, 0, TO_ROOM);
  if (rand_number(1, 100) > skill_chance(ch, SKILL_HARVEST) + (IS_RANGER(ch) ? 5 : 0)) {
    act("Your knife slips, and you ruin what there was to take from $p.", FALSE, ch, corpse, 0, TO_CHAR);
    return;
  }

  act("You take what you can use from $p.", FALSE, ch, corpse, 0, TO_CHAR);
  if (harvest.hide)
    give_material(ch, MATERIAL_HIDE, harvest.tier, harvest.hide);
  if (harvest.bone)
    give_material(ch, MATERIAL_BONE, harvest.tier, harvest.bone);
}

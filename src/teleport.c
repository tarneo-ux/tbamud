/**************************************************************************
*  File: teleport.c                                        Part of tbaMUD *
*  Usage: The teleporter, and the zones that each player has visited.     *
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
#include "dg_scripts.h"
#include "modify.h"
#include "screen.h"
#include "teleport.h"

#define MAX_PLACE_ZONES 3

/** The zone whose places every player knows from the start. */
#define HOME_ZONE 30

/** The objects that work as a teleporter. */
static const obj_vnum teleporter_vnums[] = { 82, 3006 };

/** Everywhere the teleporter can go.  A place that is built as several zones
 * is one line here, with its main zone first: being in any of the zones counts
 * as having been to the place.
 *
 * A place with a road can only be teleported to by a player who has been there.
 * A place without one is open to everybody, since there is no other way in.
 * Change FALSE to TRUE here when a zone gets a walking path. */
static const struct teleport_place {
  const char *names;                 /**< Words that players can type. */
  room_vnum room;                    /**< Where they arrive. */
  zone_vnum zones[MAX_PLACE_ZONES];  /**< Unused entries are NOWHERE. */
  bool has_road;                     /**< Can be walked to from Midgaard. */
} places[] = {
  /* Places that can be reached on foot from Midgaard. */
  { "river minos", 914, { 9, NOWHERE, NOWHERE }, TRUE },
  { "magic", 2500, { 25, 26, NOWHERE }, TRUE },
  { "midgaard", 3001, { 30, 31, 32 }, TRUE },
  { "swords", 3300, { 33, NOWHERE, NOWHERE }, TRUE },
  { "miden'nir", 3502, { 35, NOWHERE, NOWHERE }, TRUE },
  { "chess", 3600, { 36, NOWHERE, NOWHERE }, TRUE },
  { "unquiet", 4000, { 40, 41, NOWHERE }, TRUE },
  { "eastern", 5028, { 50, NOWHERE, NOWHERE }, TRUE },
  { "webbed", 5100, { 51, NOWHERE, NOWHERE }, TRUE },
  { "oldthalos", 5200, { 52, NOWHERE, NOWHERE }, TRUE },
  { "pyramid", 5301, { 53, NOWHERE, NOWHERE }, TRUE },
  { "newthalos", 5413, { 54, 55, 56 }, TRUE },
  { "haon-dor haondor", 6092, { 60, NOWHERE, NOWHERE }, TRUE },
  { "deep", 6100, { 61, NOWHERE, NOWHERE }, TRUE },
  { "enclave", 6203, { 62, NOWHERE, NOWHERE }, TRUE },
  { "arachnos", 6301, { 63, NOWHERE, NOWHERE }, TRUE },
  { "buried", 6400, { 64, NOWHERE, NOWHERE }, TRUE },
  { "dwarven", 6500, { 65, NOWHERE, NOWHERE }, TRUE },
  { "sewers", 7026, { 70, NOWHERE, NOWHERE }, TRUE },
  { "undersewer", 7111, { 71, NOWHERE, NOWHERE }, TRUE },
  { "rememberers", 7279, { 72, NOWHERE, NOWHERE }, TRUE },
  { "tunnels", 7300, { 73, NOWHERE, NOWHERE }, TRUE },
  { "redferne", 7914, { 79, NOWHERE, NOWHERE }, TRUE },
  { "rome", 12064, { 120, NOWHERE, NOWHERE }, TRUE },
  { "welmar", 15003, { 150, NOWHERE, NOWHERE }, TRUE },
  { "proving newbie", 18600, { 186, NOWHERE, NOWHERE }, TRUE },
  { "dragonspyre", 25000, { 250, NOWHERE, NOWHERE }, TRUE },
  { "vampyre", 25200, { 252, NOWHERE, NOWHERE }, TRUE },
  { "mansion", 25907, { 259, NOWHERE, NOWHERE }, TRUE },
  { "banshide", 26400, { 264, NOWHERE, NOWHERE }, TRUE },
  { "ankou", 26600, { 266, NOWHERE, NOWHERE }, TRUE },
  { "hearthdown", 27700, { 277, NOWHERE, NOWHERE }, TRUE },
  { "kerjim", 28200, { 282, NOWHERE, NOWHERE }, TRUE },
  { "ghenna", 28400, { 284, NOWHERE, NOWHERE }, TRUE },
  { "cathedral", 29900, { 299, NOWHERE, NOWHERE }, TRUE },
  { "baron", 30800, { 308, NOWHERE, NOWHERE }, TRUE },
  { "westlawn", 30900, { 309, NOWHERE, NOWHERE }, TRUE },
  /* Places with no road to them yet. */
  { "sanctus", 100, { 1, NOWHERE, NOWHERE }, FALSE },
  { "jade", 499, { 4, NOWHERE, NOWHERE }, FALSE },
  { "sea", 600, { 6, NOWHERE, NOWHERE }, FALSE },
  { "camelot", 775, { 7, NOWHERE, NOWHERE }, FALSE },
  { "spider", 1999, { 19, NOWHERE, NOWHERE }, FALSE },
  { "arena", 2000, { 20, NOWHERE, NOWHERE }, FALSE },
  { "tower", 2200, { 22, NOWHERE, NOWHERE }, FALSE },
  { "memlin", 2798, { 27, NOWHERE, NOWHERE }, FALSE },
  { "capital", 3702, { 37, NOWHERE, NOWHERE }, FALSE },
  { "haven", 3998, { 39, NOWHERE, NOWHERE }, FALSE },
  { "chasm", 4200, { 42, NOWHERE, NOWHERE }, FALSE },
  { "arctic", 4396, { 43, NOWHERE, NOWHERE }, FALSE },
  { "orc", 4401, { 44, NOWHERE, NOWHERE }, FALSE },
  { "monastery", 4512, { 45, NOWHERE, NOWHERE }, FALSE },
  { "ant", 4600, { 46, NOWHERE, NOWHERE }, FALSE },
  { "zodiac", 5701, { 57, NOWHERE, NOWHERE }, FALSE },
  { "zamba", 7500, { 75, NOWHERE, NOWHERE }, FALSE },
  { "gidean", 7801, { 78, NOWHERE, NOWHERE }, FALSE },
  { "glumgold", 8301, { 83, NOWHERE, NOWHERE }, FALSE },
  { "duke", 8660, { 86, NOWHERE, NOWHERE }, FALSE },
  { "oasis", 9000, { 90, NOWHERE, NOWHERE }, FALSE },
  { "domiae", 9603, { 96, NOWHERE, NOWHERE }, FALSE },
  { "northern", 10004, { 100, NOWHERE, NOWHERE }, FALSE },
  { "south", 10101, { 101, NOWHERE, NOWHERE }, FALSE },
  { "orchan", 10401, { 104, NOWHERE, NOWHERE }, FALSE },
  { "elcardo", 10604, { 106, NOWHERE, NOWHERE }, FALSE },
  { "iuel", 10701, { 107, NOWHERE, NOWHERE }, FALSE },
  { "omega", 11501, { 115, NOWHERE, NOWHERE }, FALSE },
  { "torres", 11701, { 117, NOWHERE, NOWHERE }, FALSE },
  { "dollhouse", 11899, { 118, NOWHERE, NOWHERE }, FALSE },
  { "hannah", 12500, { 125, NOWHERE, NOWHERE }, FALSE },
  { "maze", 13001, { 130, NOWHERE, NOWHERE }, FALSE },
  { "wyvern", 14000, { 140, NOWHERE, NOWHERE }, FALSE },
  { "caves", 16999, { 169, NOWHERE, NOWHERE }, FALSE },
  { "cardinal", 17501, { 175, NOWHERE, NOWHERE }, FALSE },
  { "western", 20001, { 200, NOWHERE, NOWHERE }, FALSE },
  { "sapphire", 20101, { 201, NOWHERE, NOWHERE }, FALSE },
  { "tarot", 21101, { 211, NOWHERE, NOWHERE }, FALSE },
  { "kitchen", 22001, { 220, NOWHERE, NOWHERE }, FALSE },
  { "terringham", 23200, { 232, NOWHERE, NOWHERE }, FALSE },
  { "dragon", 23300, { 233, NOWHERE, NOWHERE }, FALSE },
  { "mines", 23500, { 235, NOWHERE, NOWHERE }, FALSE },
  { "aldin", 23601, { 236, NOWHERE, NOWHERE }, FALSE },
  { "crystal", 23875, { 238, NOWHERE, NOWHERE }, FALSE },
  { "pass", 23901, { 239, NOWHERE, NOWHERE }, FALSE },
  { "maura", 24000, { 240, NOWHERE, NOWHERE }, FALSE },
  { "new", 24200, { 242, NOWHERE, NOWHERE }, FALSE },
  { "valley", 24300, { 243, NOWHERE, NOWHERE }, FALSE },
  { "prison", 24457, { 244, NOWHERE, NOWHERE }, FALSE },
  { "nether", 24500, { 245, NOWHERE, NOWHERE }, FALSE },
  { "yard", 24700, { 247, NOWHERE, NOWHERE }, FALSE },
  { "elven", 24801, { 248, NOWHERE, NOWHERE }, FALSE },
  { "windmill", 25300, { 253, NOWHERE, NOWHERE }, FALSE },
  { "village", 25400, { 254, NOWHERE, NOWHERE }, FALSE },
  { "shipwreck", 25516, { 255, NOWHERE, NOWHERE }, FALSE },
  { "keep", 25645, { 256, NOWHERE, NOWHERE }, FALSE },
  { "jareth", 25705, { 257, NOWHERE, NOWHERE }, FALSE },
  { "light", 25800, { 258, NOWHERE, NOWHERE }, FALSE },
  { "grasslands", 26000, { 260, NOWHERE, NOWHERE }, FALSE },
  { "igor's", 26100, { 261, NOWHERE, NOWHERE }, FALSE },
  { "forest", 26201, { 262, NOWHERE, NOWHERE }, FALSE },
  { "farmlands", 26300, { 263, NOWHERE, NOWHERE }, FALSE },
  { "beach", 26500, { 265, NOWHERE, NOWHERE }, FALSE },
  { "vice", 26728, { 267, NOWHERE, NOWHERE }, FALSE },
  { "desert", 26900, { 269, NOWHERE, NOWHERE }, FALSE },
  { "wasteland", 27001, { 270, NOWHERE, NOWHERE }, FALSE },
  { "sundhaven", 27119, { 271, NOWHERE, NOWHERE }, FALSE },
  { "smurfville", 27400, { 274, NOWHERE, NOWHERE }, FALSE },
  { "sparta", 27501, { 275, NOWHERE, NOWHERE }, FALSE },
  { "oceania", 27800, { 278, NOWHERE, NOWHERE }, FALSE },
  { "notre", 27900, { 279, NOWHERE, NOWHERE }, FALSE },
  { "khanjar", 28100, { 281, NOWHERE, NOWHERE }, FALSE },
  { "haunted", 28300, { 283, NOWHERE, NOWHERE }, FALSE },
  { "hell", 28601, { 286, NOWHERE, NOWHERE }, FALSE },
  { "goblin", 28700, { 287, NOWHERE, NOWHERE }, FALSE },
  { "galaxy", 28801, { 288, NOWHERE, NOWHERE }, FALSE },
  { "werith's", 28900, { 289, NOWHERE, NOWHERE }, FALSE },
  { "lizard", 29000, { 290, NOWHERE, NOWHERE }, FALSE },
  { "black", 29100, { 291, NOWHERE, NOWHERE }, FALSE },
  { "kerofk", 29202, { 292, NOWHERE, NOWHERE }, FALSE },
  { "trade", 29400, { 294, NOWHERE, NOWHERE }, FALSE },
  { "jungle", 29500, { 295, NOWHERE, NOWHERE }, FALSE },
  { "desire", 29801, { 298, NOWHERE, NOWHERE }, FALSE },
  { "ancalador", 30000, { 300, NOWHERE, NOWHERE }, FALSE },
  { "campus", 30100, { 301, NOWHERE, NOWHERE }, FALSE },
  { "bull", 30401, { 304, NOWHERE, NOWHERE }, FALSE },
  { "chessboard", 30537, { 305, NOWHERE, NOWHERE }, FALSE },
  { "castle", 30700, { 307, NOWHERE, NOWHERE }, FALSE },
  { "graye", 31003, { 310, NOWHERE, NOWHERE }, FALSE },
  { "teeth", 31100, { 311, NOWHERE, NOWHERE }, FALSE },
  { "leper", 31200, { 312, NOWHERE, NOWHERE }, FALSE },
  { "altar", 31400, { 314, NOWHERE, NOWHERE }, FALSE },
  { "mcgintey", 31500, { 315, NOWHERE, NOWHERE }, FALSE },
  { "wharf", 31700, { 317, NOWHERE, NOWHERE }, FALSE },
  { "dock", 31801, { 318, NOWHERE, NOWHERE }, FALSE },
  { "yllnthad", 31900, { 319, NOWHERE, NOWHERE }, FALSE },
  { "bay", 32200, { 322, NOWHERE, NOWHERE }, FALSE },
  { "pale", 32300, { 323, NOWHERE, NOWHERE }, FALSE },
  { "army", 32400, { 324, NOWHERE, NOWHERE }, FALSE },
  { "revelry", 32500, { 325, NOWHERE, NOWHERE }, FALSE },
  { "perimeter", 32600, { 326, NOWHERE, NOWHERE }, FALSE },
  { "asylum", 34501, { 345, NOWHERE, NOWHERE }, FALSE },
  { "ultima", 55685, { 555, 556, NOWHERE }, FALSE }
};

#define NUM_PLACES ((int)(sizeof(places) / sizeof(places[0])))

static bool in_visited_list(const struct char_data *ch, zone_vnum zone)
{
  int i;

  for (i = 0; i < ch->player_specials->saved.num_visited_zones; i++)
    if (ch->player_specials->saved.visited_zones[i] == zone)
      return TRUE;

  return FALSE;
}

static void add_visited_zone(struct char_data *ch, zone_vnum zone)
{
  struct player_special_data_saved *saved = &ch->player_specials->saved;

  if (in_visited_list(ch, zone))
    return;

  /* RECREATE needs a block to grow, and there is none before the first zone. */
  if (!saved->visited_zones)
    CREATE(saved->visited_zones, zone_vnum, 1);
  else
    RECREATE(saved->visited_zones, zone_vnum, saved->num_visited_zones + 1);
  saved->visited_zones[saved->num_visited_zones++] = zone;
}

static const struct teleport_place *place_of_zone(zone_vnum zone)
{
  int i, j;

  for (i = 0; i < NUM_PLACES; i++)
    for (j = 0; j < MAX_PLACE_ZONES; j++)
      if (places[i].zones[j] != NOWHERE && places[i].zones[j] == zone)
        return &places[i];

  return NULL;
}

static bool knows_place(const struct char_data *ch, const struct teleport_place *place)
{
  int i;

  if (place->zones[0] == HOME_ZONE)
    return TRUE;

  for (i = 0; i < MAX_PLACE_ZONES; i++)
    if (place->zones[i] != NOWHERE && in_visited_list(ch, place->zones[i]))
      return TRUE;

  return FALSE;
}

static bool can_teleport_to(const struct char_data *ch, const struct teleport_place *place)
{
  return !place->has_road || GET_LEVEL(ch) >= LVL_IMMORT || knows_place(ch, place);
}

/* A world can be run without some of the zones in the list. */
static bool place_exists(const struct teleport_place *place)
{
  return real_zone(place->zones[0]) != NOWHERE && real_room(place->room) != NOWHERE;
}

static const char *place_title(const struct teleport_place *place)
{
  /* Midgaard's main zone is only called after its northern half. */
  if (place->zones[0] == HOME_ZONE)
    return "Midgaard";

  return zone_table[real_zone(place->zones[0])].name;
}

/** Whether a player has been to a zone, or to another part of the same place. */
bool has_visited_zone(const struct char_data *ch, zone_vnum zone)
{
  const struct teleport_place *place;

  if (IS_NPC(ch) || !ch->player_specials)
    return FALSE;

  if ((place = place_of_zone(zone)))
    return knows_place(ch, place);

  return in_visited_list(ch, zone);
}

static bool has_teleporter(struct char_data *ch)
{
  struct obj_data *obj;
  size_t i;
  int pos;

  for (i = 0; i < sizeof(teleporter_vnums) / sizeof(teleporter_vnums[0]); i++) {
    for (obj = ch->carrying; obj; obj = obj->next_content)
      if (GET_OBJ_VNUM(obj) == teleporter_vnums[i])
        return TRUE;
    for (pos = 0; pos < NUM_WEARS; pos++)
      if (GET_EQ(ch, pos) && GET_OBJ_VNUM(GET_EQ(ch, pos)) == teleporter_vnums[i])
        return TRUE;
  }

  return FALSE;
}

/** Remember the zone a player is standing in.  Called whenever a character is
 * put into a room, however they got there. */
void visit_zone(struct char_data *ch)
{
  const struct teleport_place *place;
  zone_vnum zone;
  bool is_new;

  if (IS_NPC(ch) || !ch->player_specials || IN_ROOM(ch) == NOWHERE)
    return;

  zone = zone_table[world[IN_ROOM(ch)].zone].number;
  if (in_visited_list(ch, zone))
    return;

  place = place_of_zone(zone);
  is_new = place && place->has_road && !knows_place(ch, place);
  add_visited_zone(ch, zone);

  if (is_new && place_exists(place) && has_teleporter(ch))
    send_to_char(ch, "The teleporter hums. It will remember %s\tn.\r\n", place_title(place));
}

void save_visited_zones(FILE *fl, const struct char_data *ch)
{
  int i;

  if (ch->player_specials->saved.num_visited_zones <= 0)
    return;

  fprintf(fl, "Vist:\n");
  for (i = 0; i < ch->player_specials->saved.num_visited_zones; i++)
    fprintf(fl, "%d\n", (int)ch->player_specials->saved.visited_zones[i]);
  fprintf(fl, "-1\n");
}

void load_visited_zones(FILE *fl, struct char_data *ch)
{
  char line[MAX_INPUT_LENGTH + 1];
  int num;

  /* End of file has to end the list too, in case the player file was cut short. */
  while (get_line(fl, line, sizeof(line)) && sscanf(line, "%d", &num) == 1 && num >= 0)
    add_visited_zone(ch, (zone_vnum)num);
}

/* Is word one of the words in names?  With abbrev, the start of one will do. */
static bool matches_names(const char *word, const char *names, bool abbrev)
{
  char list[MAX_INPUT_LENGTH], name[MAX_INPUT_LENGTH], *rest;

  strlcpy(list, names, sizeof(list));
  for (rest = one_argument(list, name); *name; rest = one_argument(rest, name))
    if (abbrev ? is_abbrev(word, name) : !str_cmp(word, name))
      return TRUE;

  return FALSE;
}

static bool matches_title(const char *text, const struct teleport_place *place)
{
  const char *title = place_title(place);

  return is_abbrev(text, title) || (!strn_cmp(title, "The ", 4) && is_abbrev(text, title + 4));
}

/* Find the place a player means.  If several fit, one that they can go to comes
 * first.  A builder may be typing "teleport <player> <room>" instead, so with
 * strict, an argument of several words has to be the name of a zone. */
static const struct teleport_place *find_place(const struct char_data *ch, const char *argument, bool strict)
{
  enum { WHOLE_NAME, TITLE, FIRST_WORD, SHORT_NAME, SHORT_TITLE, NUM_STEPS };
  const struct teleport_place *refused;
  char first[MAX_INPUT_LENGTH], whole[MAX_INPUT_LENGTH];
  bool several, fits;
  int step, i;

  strlcpy(whole, argument, sizeof(whole));
  for (i = (int)strlen(whole); i > 0 && isspace((unsigned char)whole[i - 1]); i--)
    whole[i - 1] = '\0';
  strlcpy(first, whole, sizeof(first));
  first[strcspn(first, " \t")] = '\0';
  several = strcmp(first, whole) != 0;

  for (step = 0; step < NUM_STEPS; step++) {
    if (several && strict && step != TITLE)
      continue;

    refused = NULL;
    for (i = 0; i < NUM_PLACES; i++) {
      if (!place_exists(&places[i]))
        continue;

      switch (step) {
      case WHOLE_NAME:  fits = !several && matches_names(first, places[i].names, FALSE); break;
      case TITLE:       fits = several && matches_title(whole, &places[i]); break;
      case FIRST_WORD:  fits = matches_names(first, places[i].names, FALSE); break;
      case SHORT_NAME:  fits = matches_names(first, places[i].names, TRUE); break;
      default:          fits = !several && matches_title(whole, &places[i]); break;
      }

      if (fits && can_teleport_to(ch, &places[i]))
        return &places[i];
      if (fits && !refused)
        refused = &places[i];
    }
    if (refused)
      return refused;
  }

  return NULL;
}

static int compare_places(const void *a, const void *b)
{
  const struct teleport_place *x = *(const struct teleport_place * const *)a;
  const struct teleport_place *y = *(const struct teleport_place * const *)b;
  const struct zone_data *zx = &zone_table[real_zone(x->zones[0])];
  const struct zone_data *zy = &zone_table[real_zone(y->zones[0])];

  if (zx->min_level != zy->min_level)
    return zx->min_level < zy->min_level ? -1 : 1;
  if (zx->max_level != zy->max_level)
    return zx->max_level < zy->max_level ? -1 : 1;
  return str_cmp(x->names, y->names);
}

static size_t add_place_line(char *buf, size_t len, size_t size, const struct teleport_place *place)
{
  const struct zone_data *zone = &zone_table[real_zone(place->zones[0])];
  char name[MAX_INPUT_LENGTH], names[MAX_INPUT_LENGTH], levels[32];

  strlcpy(names, place->names, sizeof(names));
  one_argument(names, name);

  if (zone->min_level < 0 || zone->max_level < 0)
    strlcpy(levels, "any", sizeof(levels));
  else
    snprintf(levels, sizeof(levels), "%d-%d", (int)zone->min_level, (int)zone->max_level);

  if (len < size)
    len += snprintf(buf + len, size - len, "  \tc%-13s\tn %-7s %s\tn\r\n", name, levels, place_title(place));
  return len;
}

static void list_places(struct char_data *ch)
{
  const struct teleport_place *sorted[sizeof(places) / sizeof(places[0])];
  char buf[MAX_STRING_LENGTH];
  size_t len = 0;
  int i, count = 0, unknown = 0;

  for (i = 0; i < NUM_PLACES; i++)
    if (place_exists(&places[i]))
      sorted[count++] = &places[i];
  qsort(sorted, count, sizeof(sorted[0]), compare_places);

  len += snprintf(buf + len, sizeof(buf) - len, "The teleporter remembers these places:\r\n");
  for (i = 0; i < count; i++) {
    if (!sorted[i]->has_road)
      continue;
    if (can_teleport_to(ch, sorted[i]))
      len = add_place_line(buf, len, sizeof(buf), sorted[i]);
    else
      unknown++;
  }
  if (unknown && len < sizeof(buf))
    len += snprintf(buf + len, sizeof(buf) - len,
                    "You can walk to %d more place%s that you haven't been to yet.\r\n",
                    unknown, unknown == 1 ? "" : "s");

  if (len < sizeof(buf))
    len += snprintf(buf + len, sizeof(buf) - len,
                    "\r\nNo road goes to these places, so the teleporter takes anybody there:\r\n");
  for (i = 0; i < count; i++)
    if (!sorted[i]->has_road)
      len = add_place_line(buf, len, sizeof(buf), sorted[i]);

  if (len < sizeof(buf))
    snprintf(buf + len, sizeof(buf) - len, "\r\nType 'teleport <name>' to go to one of them.\r\n");

  if (ch->desc)
    page_string(ch->desc, buf, TRUE);
}

static void go_to_place(struct char_data *ch, const struct teleport_place *place)
{
  send_to_char(ch, "You attempt to manipulate space and time.\r\n");
  act("$n attempts to manipulate space and time, and steps into another realm.", TRUE, ch, 0, 0, TO_ROOM);

  char_from_room(ch);
  char_to_room(ch, real_room(place->room));

  /* Triggers in the world listen for the words "steps out of space and time." */
  act("$n steps out of space and time.", TRUE, ch, 0, 0, TO_ROOM);
  look_at_room(ch, 0);
  enter_wtrigger(&world[IN_ROOM(ch)], ch, -1);
  WAIT_STATE(ch, PULSE_VIOLENCE / 2);
}

/** Handle "teleport" for somebody who uses the teleporter.
 * @retval bool FALSE if a builder meant the other form of the command, which
 * moves somebody else. */
bool use_teleporter(struct char_data *ch, char *argument)
{
  const struct teleport_place *place;
  bool builder = GET_LEVEL(ch) >= LVL_BUILDER;

  if (IS_NPC(ch)) {
    if (!builder)
      send_to_char(ch, "%s", CONFIG_HUH);
    return !builder;
  }

  skip_spaces(&argument);

  if (!has_teleporter(ch)) {
    if (builder)
      return FALSE;
    send_to_char(ch, "You need a teleporter for that. There's one in the Reading Room, west of the temple in Midgaard.\r\n");
    return TRUE;
  }

  if (!*argument) {
    list_places(ch);
    return TRUE;
  }

  if (!(place = find_place(ch, argument, builder))) {
    if (builder)
      return FALSE;
    send_to_char(ch, "The teleporter doesn't know that place. Type 'teleport' to see where it can go.\r\n");
    return TRUE;
  }

  if (GET_POS(ch) <= POS_SLEEPING)
    send_to_char(ch, "You can only dream about it.\r\n");
  else if (FIGHTING(ch) || GET_POS(ch) == POS_FIGHTING)
    send_to_char(ch, "You can't use the teleporter while you're fighting!\r\n");
  else if (!can_teleport_to(ch, place))
    send_to_char(ch, "The teleporter doesn't know the way to %s\tn. Walk there once, and it will remember.\r\n",
                 place_title(place));
  else
    go_to_place(ch, place);

  return TRUE;
}

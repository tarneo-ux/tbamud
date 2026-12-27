/**
* @file gather.h
* Ore veins and herb patches: where they turn up, and what comes of them.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _GATHER_H_
#define _GATHER_H_

/* The kinds of thing to gather. Also the subcommands of do_gather. */
#define GATHER_ORE          0
#define GATHER_HERB         1
#define NUM_GATHER_KINDS    2

/** Materials come in five tiers, for levels 1-9, 10-19 and so on. */
#define NUM_TIERS           5

/* Objects, one for each tier from the first. They are in lib/world/obj/10.obj. */
#define VEIN_VNUM           1000   /**< What is mined, in the room */
#define PATCH_VNUM          1010   /**< What is picked, in the room */
#define ORE_VNUM            1020   /**< What mining gives */
#define HERB_VNUM           1030   /**< What picking gives */

/** What there is to gather in a zone. It is read from GATHER_FILE. */
struct gather_zone
{
  zone_vnum zone;
  int tier[NUM_GATHER_KINDS];   /**< 0 if none is given */
};

void load_gathering(void);
void free_gathering(void);
void stock_gathering(void);
void gather_update(void);

int level_tier(int level);
int gather_tier(zone_rnum zone, int kind);
int gather_target(int rooms);
int gather_dc(int tier);
int gather_bonus(struct char_data *ch, int kind);

ACMD(do_gather);

#endif /* _GATHER_H_ */

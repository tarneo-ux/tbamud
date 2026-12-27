/**
* @file craft.h
* Crafts: the ranks characters have in them, and making things from recipes.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _CRAFT_H_
#define _CRAFT_H_

/* The crafts themselves (CRAFT_SMITHING...) are in structs.h, because ranks
 * are saved with the character. */

/** Materials and recipes come in five tiers, for levels 1-9, 10-19 and so on. */
#define NUM_TIERS            5

#define MAX_CRAFT_RANK      25

/** A new tier of recipes opens each time this many ranks are gained. */
#define RANKS_PER_TIER       5

/** Beating the difficulty by this much makes a masterwork. */
#define MASTERWORK_MARGIN   10

/* What recipes call for. */
#define MATERIAL_ORE         0
#define MATERIAL_HERB        1
#define MATERIAL_HIDE        2
#define MATERIAL_BONE        3
#define NUM_MATERIALS        4

/* The objects they are, one for each tier from the first, in
 * lib/world/obj/10.obj. */
#define ORE_VNUM          1020
#define HERB_VNUM         1030
#define HIDE_VNUM         1040
#define BONE_VNUM         1050

/** Tempering oils follow the tiers in the same way. */
#define OIL_VNUM          1070
/** What a smith adds to the roll by using one. */
#define OIL_BONUS            2

/** What every potion and oil is brewed into. */
#define VIAL_VNUM         1093

/** One thing that can be made. They are read from RECIPE_FILE. */
struct recipe
{
  int craft;                  /**< CRAFT_xxx */
  obj_vnum object;            /**< What it makes */
  int tier;                   /**< 1 to NUM_TIERS */
  int needs[NUM_MATERIALS];   /**< How many, all of the same tier */
};

extern const char *craft_names[];

void load_recipes(void);
void free_recipes(void);
obj_vnum material_vnum(int material, int tier);
void give_material(struct char_data *ch, int material, int tier, int amount);

int craft_rank_cap(int level);
int craft_rank(struct char_data *ch, int craft);
int rank_tier(int rank);
int craft_dc(int tier);
int craft_bonus(struct char_data *ch, const struct recipe *recipe);
void practice_craft(struct char_data *ch, int craft, int tier, bool success);
void make_masterwork(struct obj_data *obj, const struct recipe *recipe);

ACMD(do_craft);
ACMD(do_salvage);

#endif /* _CRAFT_H_ */

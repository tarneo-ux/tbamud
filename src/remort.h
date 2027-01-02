/**
* @file remort.h
* Beginning again at level 1, on one of the two paths out of the darklight.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _REMORT_H_
#define _REMORT_H_

/** The level at which a player can remort: the last mortal one. */
#define REMORT_LEVEL        (LVL_IMMORT - 1)

/** The one room where anyone can, at the far edge of Ghenna. */
#define REMORT_ROOM         28000

/** The last level an ability can have been learned at to be remembered. */
#define REMEMBERED_LEVEL    30

/** What a player has chosen to become. Nothing happens to the character until all
 * of it is settled. */
struct remort_choice
{
  int step;                 /**< Which question has been asked */
  int path, race, chclass;
  int raised;               /**< The APPLY_ score that a dragonsouled adds to, or none */
  int scores[6];            /**< Before what the race adds. See remort.c */
  struct remembered_ability remembered[NUM_REMEMBERED];
};

/* The dialog */
ACMD(do_remort);
void remort_parse(struct descriptor_data *d, char *arg);
void remort_cancel(struct descriptor_data *d);
void remort_character(struct char_data *ch, const struct remort_choice *choice);

/* What is left of earlier lives */
const char *path_name(int path);
bool can_remember(struct char_data *ch, int num, int new_class);
void recall_abilities(struct char_data *ch, int level);
void show_remort_score(struct char_data *ch);

#endif /* _REMORT_H_ */

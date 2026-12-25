/**
* @file remort.h
* Starting over at level 1 in one of the stronger classes, and the legacies
* that only those who have done so can choose.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _REMORT_H_
#define _REMORT_H_

/** The level at which a player can remort: the last mortal one. */
#define REMORT_LEVEL        (LVL_IMMORT - 1)

/** Legacies that remorting gives for nothing, at most. */
#define MAX_FREE_LEGACIES   3

/** How well anyone knows the spells and powers of a legacy, in percent. */
#define LEGACY_SKILL        85

/** What a player has chosen to become. Nothing happens to the character until
 * all of it is settled. */
struct remort_choice
{
  int step;                        /**< Which question has been asked */
  int sex, race, chclass;
  struct char_ability_data abils;  /**< Before what the race adds */
};

/* The dialog. */
ACMD(do_remort);
void remort_parse(struct descriptor_data *d, char *arg);
void remort_cancel(struct descriptor_data *d);
void remort_character(struct char_data *ch, const struct remort_choice *choice);

/* Legacies. */
int legacies_earned(struct char_data *ch);
int legacy_level(struct char_data *ch, int num);
int magic_known(struct char_data *ch, int num);
int magic_min_level(struct char_data *ch, int num);
int magic_caster_level(struct char_data *ch, int num);
void list_legacy_magic(struct char_data *ch, char *buf, size_t size, size_t *len);

#endif /* _REMORT_H_ */

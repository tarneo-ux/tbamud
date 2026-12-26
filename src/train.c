/**************************************************************************
*  File: train.c                                           Part of tbaMUD *
*  Usage: Commands for skills and feats, and training on gaining levels.  *
*                                                                         *
*  All rights reserved.  See license for complete information.            *
**************************************************************************/

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "interpreter.h"
#include "db.h"
#include "spells.h"
#include "handler.h"
#include "constants.h"
#include "modify.h"
#include "spec_procs.h"
#include "class.h"
#include "d20.h"
#include "feats.h"
#include "psionics.h"
#include "warlock.h"
#include "train.h"

/* Add to a list being built up for page_string(). */
static void add_line(char *buf, size_t size, size_t *len, const char *format, ...)
  __attribute__ ((format (printf, 4, 5)));

static void add_line(char *buf, size_t size, size_t *len, const char *format, ...)
{
  va_list args;
  int ret;

  if (*len >= size)
    return;
  va_start(args, format);
  ret = vsnprintf(buf + *len, size - *len, format, args);
  va_end(args);
  *len = (ret < 0) ? size : *len + ret;
}

static void show_feat(struct char_data *ch, int feat)
{
  const struct feat_info *info = &feat_table[feat];
  char needs[MAX_INPUT_LENGTH], why[MAX_INPUT_LENGTH + 64];

  feat_requirements(feat, needs, sizeof(needs));
  send_to_char(ch, "%s (%s)\r\n%s.\r\nNeeds: %s.\r\n", info->name, feat_type_names[info->type],
      info->summary, *needs ? needs : "nothing");
  if (info->repeats)
    send_to_char(ch, "It can be taken more than once.\r\n");
  if (has_feat(ch, feat) && !info->repeats)
    send_to_char(ch, "You have this feat.\r\n");
  else if (can_choose_feat(ch, feat, why, sizeof(why)))
    send_to_char(ch, "You can choose it: 'train %s' at a guildmaster.\r\n", info->name);
  else
    send_to_char(ch, "%s\r\n", why);
}

/* Every feat of the kinds asked for, with its requirements. */
static void list_feats(struct char_data *ch, bool all)
{
  char buf[MAX_STRING_LENGTH], needs[MAX_INPUT_LENGTH];
  size_t len = 0;
  int type, i;
  bool heading, any = FALSE;

  for (type = 0; type < NUM_FEAT_TYPES; type++) {
    heading = FALSE;
    for (i = 1; i < NUM_FEATS; i++) {
      if (feat_table[i].type != type || (!all && !can_choose_feat(ch, i, NULL, 0)))
        continue;
      if (!heading)
        add_line(buf, sizeof(buf), &len, "%s%s feats\r\n", any ? "\r\n" : "", feat_type_names[type]);
      heading = any = TRUE;
      feat_requirements(i, needs, sizeof(needs));
      add_line(buf, sizeof(buf), &len, " %c %-28s %s\r\n", has_feat(ch, i) ? '*' : ' ',
          feat_table[i].name, all ? (*needs ? needs : "-") : feat_table[i].summary);
    }
  }
  if (!any)
    add_line(buf, sizeof(buf), &len, "There are no feats you can choose now.\r\n");
  else if (all)
    add_line(buf, sizeof(buf), &len, "\r\nYou have those marked *. 'feats <name>' tells you about one.\r\n");

  page_string(ch->desc, buf, TRUE);
}

/* feats, feats available, feats all, or feats <name> */
ACMD(do_feats)
{
  char buf[MAX_STRING_LENGTH];
  size_t len = 0;
  int i, rank, unspent, feat;
  bool any = FALSE;

  if (IS_NPC(ch))
    return;
  skip_spaces(&argument);

  if (*argument) {
    if (!str_cmp(argument, "all"))
      list_feats(ch, TRUE);
    else if (is_abbrev(argument, "available"))
      list_feats(ch, FALSE);
    else if ((feat = find_feat(argument)) != FEAT_NONE)
      show_feat(ch, feat);
    else
      send_to_char(ch, "There is no such feat. Usage: feats [available | all | <name>]\r\n");
    return;
  }

  add_line(buf, sizeof(buf), &len, "Your feats:\r\n");
  for (i = 1; i < NUM_FEATS; i++) {
    if ((rank = feat_rank(ch, i)) < 1)
      continue;
    any = TRUE;
    if (rank > 1)
      add_line(buf, sizeof(buf), &len, "  %-25s x%-2d %s\r\n", feat_table[i].name, rank, feat_table[i].summary);
    else
      add_line(buf, sizeof(buf), &len, "  %-28s %s\r\n", feat_table[i].name, feat_table[i].summary);
  }
  if (!any)
    add_line(buf, sizeof(buf), &len, "  None.\r\n");
  if ((unspent = feats_unspent(ch)) > 0)
    add_line(buf, sizeof(buf), &len,
        "You can choose %d more. See 'feats available', then 'train <feat>' at a guildmaster.\r\n", unspent);

  page_string(ch->desc, buf, TRUE);
}

/* What ch can do, and how likely it is to work. */
ACMD(do_skills)
{
  char buf[MAX_STRING_LENGTH];
  size_t len = 0;
  int i, level;
  bool any = FALSE;

  if (IS_NPC(ch))
    return;

  add_line(buf, sizeof(buf), &len, "Skill                 Practiced   Chance\r\n");
  for (i = MAX_SPELLS + 1; i <= LAST_SKILL; i++) {
    if (!str_cmp(spell_info[i].name, unused_spellname))
      continue;
    level = spell_info[i].min_level[(int) GET_CLASS(ch)];
    if (!GET_SKILL(ch, i) && level >= LVL_IMMORT)
      continue;
    any = TRUE;
    if (GET_SKILL(ch, i))
      add_line(buf, sizeof(buf), &len, "%-22s %7d%% %7d%%\r\n", spell_info[i].name,
          GET_SKILL(ch, i), MIN(100, skill_chance(ch, i)));
    else if (level > GET_LEVEL(ch))
      add_line(buf, sizeof(buf), &len, "%-22s at level %d\r\n", spell_info[i].name, level);
    else
      add_line(buf, sizeof(buf), &len, "%-22s not practiced yet\r\n", spell_info[i].name);
  }
  if (!any)
    add_line(buf, sizeof(buf), &len, "Your class has no skills. Its spells are under 'practice'.\r\n");
  else
    add_line(buf, sizeof(buf), &len, "The chance counts your abilities, race and feats.\r\n");

  page_string(ch->desc, buf, TRUE);
}

static struct char_data *find_guildmaster(struct char_data *ch)
{
  struct char_data *mob;

  for (mob = world[IN_ROOM(ch)].people; mob; mob = mob->next_in_room)
    if (IS_MOB(mob) && GET_MOB_SPEC(mob) == guild && AWAKE(mob))
      return mob;

  return NULL;
}

static bool can_learn_power(struct char_data *ch, int num)
{
  return IS_PSION(ch) && !GET_SKILL(ch, num) &&
         GET_LEVEL(ch) >= spell_info[num].min_level[CLASS_PSION];
}

static void list_learnable_powers(struct char_data *ch)
{
  char buf[MAX_STRING_LENGTH];
  size_t len = 0;
  int i, unspent = powers_unspent(ch);
  bool any = FALSE;

  if (!IS_PSION(ch)) {
    send_to_char(ch, "Only psions learn powers.\r\n");
    return;
  }

  add_line(buf, sizeof(buf), &len, "You can learn %d power%s now.\r\n", unspent, unspent == 1 ? "" : "s");
  for (i = 0; i < NUM_POWERS; i++)
    if (can_learn_power(ch, power_table[i].num)) {
      any = TRUE;
      add_line(buf, sizeof(buf), &len, "%2d pp  %-26s %s\r\n", power_cost(power_table[i].level),
          power_table[i].name, power_table[i].summary);
    }
  if (!any)
    add_line(buf, sizeof(buf), &len, "You know every power you are ready for.\r\n");

  page_string(ch->desc, buf, TRUE);
}

static void list_learnable_gifts(struct char_data *ch)
{
  char buf[MAX_STRING_LENGTH];
  size_t len = 0;
  int i, unspent = gifts_unspent(ch);

  if (!IS_WARLOCK(ch)) {
    send_to_char(ch, "Only warlocks have gifts.\r\n");
    return;
  }

  add_line(buf, sizeof(buf), &len, "You can learn %d gift%s now.\r\n", unspent, unspent == 1 ? "" : "s");
  for (i = 0; i < NUM_GIFTS; i++)
    if (can_learn_gift(ch, gift_table[i].num))
      add_line(buf, sizeof(buf), &len, "  %-18s %s\r\n", gift_table[i].name, gift_table[i].summary);

  page_string(ch->desc, buf, TRUE);
}

static int find_gift(const char *name, bool whole)
{
  int i;

  for (i = 0; i < NUM_GIFTS; i++)
    if (whole ? !str_cmp(name, gift_table[i].name) : is_abbrev(name, gift_table[i].name))
      return gift_table[i].num;

  return -1;
}

static void show_training(struct char_data *ch);

static void learn_gift(struct char_data *ch, int gift)
{
  if (!IS_WARLOCK(ch))
    send_to_char(ch, "Only warlocks have gifts.\r\n");
  else if (GET_SKILL(ch, gift))
    send_to_char(ch, "You have that gift already.\r\n");
  else if (!can_learn_gift(ch, gift))
    send_to_char(ch, "You will not be ready for that until level %d.\r\n", get_gift(gift)->level);
  else if (gifts_unspent(ch) < 1)
    send_to_char(ch, "You cannot learn any more gifts yet. You gain one every fourth level.\r\n");
  else {
    SET_SKILL(ch, gift, 100);
    send_to_char(ch, "You have the gift of %s.\r\n", get_gift(gift)->name);
    show_training(ch);
  }
}

/* One more point in an ability, and what it would have given at every level. */
static void raise_ability(struct char_data *ch, int which)
{
  int con = ability_mod(ch->real_abils.con), psp, hp, mana;
  struct char_ability_data worn = ch->aff_abils;

  /* What levels gave depends on the character, not on what they have on. */
  ch->aff_abils = ch->real_abils;
  psp = psp_per_level(ch);
  mana = mana_per_level(ch);
  (*ability_score(&ch->real_abils, which))++;
  ch->aff_abils = ch->real_abils;
  psp = (psp_per_level(ch) - psp) * GET_LEVEL(ch);
  mana = (mana_per_level(ch) - mana) * (GET_LEVEL(ch) - 1);
  ch->aff_abils = worn;

  hp = (ability_mod(ch->real_abils.con) - con) * GET_LEVEL(ch);
  GET_ABILITY_RAISES(ch)++;
  GET_MAX_HIT(ch) += hp;
  GET_HIT(ch) += hp;
  GET_MAX_PSP(ch) += psp;
  GET_PSP(ch) += psp;
  GET_MAX_MANA(ch) += mana;
  GET_MANA(ch) += mana;
  affect_total(ch);

  send_to_char(ch, "Your %s rises to %d.\r\n", ability_names[which],
      *ability_score(&ch->real_abils, which));
  if (hp || psp || mana)
    send_to_char(ch, "You gain %d hit points, %d mana and %d power points.\r\n", hp, mana, psp);
}

static int find_ability(const char *name)
{
  int i;

  for (i = 0; i < NUM_ABILITIES; i++)
    if (!str_cmp(name, ability_abbrevs[i]) || !str_cmp(name, ability_names[i]))
      return i;

  return -1;
}

/* A power by its whole name, or by the start of it. */
static int find_power(const char *name, bool whole)
{
  int i;

  for (i = 0; i < NUM_POWERS; i++)
    if (whole ? !str_cmp(name, power_table[i].name) : is_abbrev(name, power_table[i].name))
      return power_table[i].num;

  return -1;
}

static void show_training(struct char_data *ch)
{
  int feats = feats_unspent(ch), powers = powers_unspent(ch), raises = ability_raises_unspent(ch);
  int gifts = gifts_unspent(ch);

  if (!feats && !powers && !gifts && !raises) {
    send_to_char(ch, "You have nothing to train until you gain more levels.\r\n");
    return;
  }
  if (feats)
    send_to_char(ch, "%d feat%s to choose: 'feats available' lists them, 'train <feat>' takes one.\r\n",
        feats, feats == 1 ? "" : "s");
  if (powers)
    send_to_char(ch, "%d power%s to learn: 'train powers' lists them, 'train <power>' learns one.\r\n",
        powers, powers == 1 ? "" : "s");
  if (gifts)
    send_to_char(ch, "%d gift%s to learn: 'train gifts' lists them, 'train <gift>' learns one.\r\n",
        gifts, gifts == 1 ? "" : "s");
  if (raises)
    send_to_char(ch, "%d ability point%s to spend: 'train str', dex, con, int, wis or cha.\r\n",
        raises, raises == 1 ? "" : "s");
  if (!find_guildmaster(ch))
    send_to_char(ch, "You need a guildmaster to train you.\r\n");
}

/* train [powers | gifts | <feat> | <power> | <gift> | <ability>] */
ACMD(do_train)
{
  char why[MAX_INPUT_LENGTH + 64];
  int ability, feat, power, gift;

  if (IS_NPC(ch))
    return;
  skip_spaces(&argument);

  if (!*argument) {
    show_training(ch);
    return;
  }
  if (!str_cmp(argument, "powers")) {
    list_learnable_powers(ch);
    return;
  }
  if (!str_cmp(argument, "gifts")) {
    list_learnable_gifts(ch);
    return;
  }
  if (!find_guildmaster(ch)) {
    send_to_char(ch, "You need a guildmaster to train you.\r\n");
    return;
  }

  if ((ability = find_ability(argument)) >= 0) {
    if (ability_raises_unspent(ch) < 1)
      send_to_char(ch, "You have no ability points to spend. You gain one every tenth level.\r\n");
    else if (*ability_score(&ch->real_abils, ability) >= ABILITY_MAX)
      send_to_char(ch, "It cannot go any higher.\r\n");
    else
      raise_ability(ch, ability);
    return;
  }

  /* Whole names first, so that neither list hides the other. */
  feat = find_feat(argument);
  power = find_power(argument, TRUE);
  gift = find_gift(argument, TRUE);
  /* A warlock who types the start of a gift does not mean a power. */
  if (power < 0 && gift < 0 && feat == FEAT_NONE) {
    if (IS_WARLOCK(ch))
      gift = find_gift(argument, FALSE);
    if (gift < 0)
      power = find_power(argument, FALSE);
    if (power < 0 && gift < 0)
      gift = find_gift(argument, FALSE);
  }

  if (gift >= 0) {
    learn_gift(ch, gift);
    return;
  }

  if (power >= 0) {
    if (!IS_PSION(ch))
      send_to_char(ch, "Only psions learn powers.\r\n");
    else if (GET_SKILL(ch, power))
      send_to_char(ch, "You know that power already.\r\n");
    else if (!can_learn_power(ch, power))
      send_to_char(ch, "You will not be ready for that until level %d.\r\n",
          spell_info[power].min_level[CLASS_PSION]);
    else if (powers_unspent(ch) < 1)
      send_to_char(ch, "You cannot learn any more powers until you gain a level.\r\n");
    else {
      SET_SKILL(ch, power, 100);
      send_to_char(ch, "You learn %s.\r\n", spell_info[power].name);
      show_training(ch);
    }
    return;
  }

  if (feat == FEAT_NONE) {
    send_to_char(ch, "There is no such feat, power, gift or ability.\r\n");
    return;
  }
  if (!can_choose_feat(ch, feat, why, sizeof(why))) {
    send_to_char(ch, "%s\r\n", why);
    return;
  }
  learn_feat(ch, feat);
  affect_total(ch);
  send_to_char(ch, "You now have the %s feat.\r\n%s.\r\n", feat_table[feat].name, feat_table[feat].summary);
  show_training(ch);
}

/* The number for power attack or expertise, or -1 if what was typed is no good. */
static int read_trade(struct char_data *ch, char *argument, int feat, int limit, int current,
                      const char *what)
{
  char arg[MAX_INPUT_LENGTH];
  int amount;

  if (IS_NPC(ch))
    return -1;
  if (!has_feat(ch, feat)) {
    send_to_char(ch, "You need the %s feat for that.\r\n", feat_table[feat].name);
    return -1;
  }

  one_argument(argument, arg);
  if (!*arg) {
    send_to_char(ch, "You are trading %d. You can trade up to %d %s, or 'off'.\r\n", current, limit, what);
    return -1;
  }
  if (!str_cmp(arg, "off"))
    return 0;
  if (!str_cmp(arg, "max"))
    return limit;
  amount = atoi(arg);
  if (!isdigit(*arg) || amount > limit) {
    send_to_char(ch, "You can trade from 0 to %d %s.\r\n", limit, what);
    return -1;
  }

  return amount;
}

ACMD(do_powerattack)
{
  int amount = read_trade(ch, argument, FEAT_POWER_ATTACK, char_base_attack(ch),
      IS_NPC(ch) ? 0 : GET_POWER_ATTACK(ch), "attack for damage");

  if (amount < 0)
    return;
  GET_POWER_ATTACK(ch) = amount;
  if (amount)
    send_to_char(ch, "You take %d from your attack rolls to add to your damage.\r\n", amount);
  else
    send_to_char(ch, "You strike with care again.\r\n");
}

ACMD(do_expertise)
{
  int amount = read_trade(ch, argument, FEAT_COMBAT_EXPERTISE, MIN(5, char_base_attack(ch)),
      IS_NPC(ch) ? 0 : GET_EXPERTISE(ch), "attack for armor class");

  if (amount < 0)
    return;
  GET_EXPERTISE(ch) = amount;
  if (amount)
    send_to_char(ch, "You take %d from your attack rolls to add to your armor class.\r\n", amount);
  else
    send_to_char(ch, "You give all your attention to your attacks again.\r\n");
}

/* metamagic or metapsionic [extend | empower | maximize | quicken | twin | off] */
ACMD(do_metamagic)
{
  char arg[MAX_INPUT_LENGTH];
  bool power = (subcmd == SCMD_METAPSIONIC);
  const char *kind = power ? "powers" : "spells";
  int meta;

  if (IS_NPC(ch))
    return;
  one_argument(argument, arg);

  if (!*arg) {
    send_to_char(ch, "Readied for your %s: %s. You can use:", kind, meta_names[(int) GET_METAMAGIC(ch)]);
    for (meta = 1; meta < NUM_META; meta++)
      if (meta_feat(ch, meta, power) != FEAT_NONE && has_feat(ch, meta_feat(ch, meta, power)))
        send_to_char(ch, " %s", meta_names[meta]);
    send_to_char(ch, " off.\r\n");
    return;
  }
  if (!str_cmp(arg, "off") || !str_cmp(arg, "none")) {
    GET_METAMAGIC(ch) = META_NONE;
    send_to_char(ch, "Your %s will be as they come.\r\n", kind);
    return;
  }

  for (meta = 1; meta < NUM_META; meta++)
    if (is_abbrev(arg, meta_names[meta]))
      break;
  if (meta >= NUM_META || meta_feat(ch, meta, power) == FEAT_NONE) {
    send_to_char(ch, "There is no such way to change your %s.\r\n", kind);
    return;
  }
  if (!has_feat(ch, meta_feat(ch, meta, power))) {
    send_to_char(ch, "You need the %s feat for that.\r\n", feat_table[meta_feat(ch, meta, power)].name);
    return;
  }
  GET_METAMAGIC(ch) = meta;
  send_to_char(ch, "You will %s your %s, until you turn it off.\r\n", meta_names[meta], kind);
}

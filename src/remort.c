/**
* @file remort.c
* Beginning again at level 1, on one of the two paths out of the darklight.
*
* A player at the last mortal level can go to the place in Ghenna where the
* darklight is brightest, and give in to it or rise beyond it. They become one of
* the races, and one of the classes, that only belong to that path. Almost
* everything from before is gone, apart from a skill and a spell that come back at
* the level where they were learned. darklight.c has what the paths do in a fight.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "interpreter.h"
#include "handler.h"
#include "db.h"
#include "spells.h"
#include "spec_procs.h"
#include "act.h"
#include "class.h"
#include "config.h"
#include "constants.h"
#include "fight.h"
#include "house.h"
#include "mud_event.h"
#include "race.h"
#include "hybrid.h"
#include "darklight.h"
#include "caster.h"
#include "remort.h"

/* ------------------------------------------------------------------------
 * The paths, with their races and classes
 * ------------------------------------------------------------------------ */

/* The most choices any list below has. */
#define MAX_CHOICES  8

static const struct {
  const char *name, *choose;      /* What the player is, and what they type. */
  const char *text;
  int races[MAX_CHOICES];         /* The lists end at a 0, or NO_CLASS. */
  int classes[MAX_CHOICES];
} paths[NUM_PATHS] = {
  { "", "", "", { RACE_NONE }, { CLASS_UNDEFINED } },
  { "Yielded", "yield",
    "You have fought it for so long that you know its every face, and it has never\r\n"
    "lied to you about what it is.  Stop fighting.  Let it in.\r\n"
    "  - A kill gives you back 20% of your hit points and mana, unless the victim is\r\n"
    "    more than 5 levels below you.\r\n"
    "  - The undead never attack you first.\r\n"
    "  - In exchange, you recover half as fast by resting, and bandages do nothing\r\n"
    "    for you.\r\n",
    { RACE_VAMPIRE, RACE_REVENANT, RACE_NONE }, { CLASS_REAVER, CLASS_NIGHTBLADE, CLASS_WARLOCK, CLASS_MONK, CLASS_PSION,
      CLASS_UNDEFINED } },
  { "Ascended", "ascend",
    "You have fought it for so long that there is nothing left in you for it to\r\n"
    "hold.  Walk through it, and come out on the other side.\r\n"
    "  - Below half of your hit points, you deal 20% more damage and take 20% less.\r\n"
    "  - You see the undead coming, even if they are hidden.\r\n"
    "  - In exchange, every undead up to 5 levels above you attacks you on sight.\r\n",
    { RACE_UNBOUND, RACE_AASIMAR, RACE_NONE }, { CLASS_GRAVEWARDEN, CLASS_INQUISITOR, CLASS_DAWNCALLER, CLASS_MONK, CLASS_PSION,
      CLASS_UNDEFINED } }
};

/* Three more races are open on both paths, but each only to some: what someone becomes
 * goes by what they were born as. */
static const struct {
  int family;                     /* Of the first race. */
  int races[MAX_CHOICES];
} birth_races[] = {
  { RACE_FAMILY_HUMAN,      { RACE_HALF_TROLL, RACE_NONE } },
  { RACE_FAMILY_DRAGONBORN, { RACE_DRAGONSOULED, RACE_NONE } },
  { RACE_FAMILY_ELF,        { RACE_IRONWROUGHT, RACE_BONEWROUGHT, RACE_GLASSWROUGHT, RACE_NONE } },
  { RACE_FAMILY_DWARF,      { RACE_IRONWROUGHT, RACE_BONEWROUGHT, RACE_GLASSWROUGHT, RACE_NONE } },
  { RACE_FAMILY_HALFLING,   { RACE_IRONWROUGHT, RACE_BONEWROUGHT, RACE_GLASSWROUGHT, RACE_NONE } },
  { RACE_FAMILY_TIEFLING,   { RACE_IRONWROUGHT, RACE_BONEWROUGHT, RACE_GLASSWROUGHT, RACE_NONE } }
};
#define NUM_BIRTH_RACES ((int) (sizeof(birth_races) / sizeof(birth_races[0])))

const char *path_name(int path)
{
  return paths[path > PATH_NONE && path < NUM_PATHS ? path : PATH_NONE].name;
}

/* A few words on each of the remort classes. */
static const char *class_text(int chclass)
{
  switch (chclass) {
  case CLASS_REAVER:
    return "a warrior whose blows drink the life they spill.  Gets arcane mana from\r\n"
      "     Intelligence.  Wears and wields what a warrior can, but no shields.";
  case CLASS_GRAVEWARDEN:
    return "a warrior who makes the ground holy and holds it.  Gets divine mana\r\n"
      "     from Wisdom.  Wears and wields what a warrior can, but no shields.";
  case CLASS_NIGHTBLADE:
    return "a thief who steps from shadow to shadow, and stabs from each.  Gets arcane\r\n"
      "     mana from Intelligence.  Wears and wields what a thief can, but no shields.";
  case CLASS_INQUISITOR:
    return "a thief who marks one enemy at a time, and lets nothing save it.  Gets\r\n"
      "     divine mana from Wisdom.  Wears and wields what a thief can, but no shields.";
  case CLASS_WARLOCK:
    return "a caster who pays the darklight for stronger fire.  Gets arcane mana from\r\n"
      "     Intelligence.  Wears and wields what a magic user can, but no shields.";
  case CLASS_DAWNCALLER:
    return "a caster who burns enemies and heals friends with the same light.  Gets\r\n"
      "     divine mana from Wisdom.  Wears and wields what a magic user can, but no\r\n"
      "     shields.";
  case CLASS_MONK:
    return "a fighter with bare hands, still between the dark and the light.  Has half\r\n"
      "     of what each path gives, and pays less for it.  Gets mana from Wisdom.\r\n"
      "     Wears what a thief can, but no weapons or shields.";
  case CLASS_PSION:
    return "a mind that turns between dark and light thoughts.  Has half of what each\r\n"
      "     path gives, and pays less for it.  Gets mana from Intelligence.  Wears\r\n"
      "     and wields what a magic user can, but no shields.";
  }
  return "";
}

/* ------------------------------------------------------------------------
 * Ability scores: the same six for everyone, about what a roll gives, so that
 * nobody has a reason to cancel and try again. The player says which goes where.
 * ------------------------------------------------------------------------ */

static const int score_order[6] = { APPLY_STR, APPLY_DEX, APPLY_CON, APPLY_INT, APPLY_WIS, APPLY_CHA };
static const int score_values[6] = { 16, 14, 13, 12, 10, 9 };

static int score_index(int apply)
{
  int i;

  for (i = 0; i < 6; i++)
    if (score_order[i] == apply)
      return i;
  return 0;
}

/* Put the best scores where the class has the most use for them, as
 * roll_real_abils() does. */
static void suggest_scores(struct remort_choice *choice)
{
  static const int reaver[6] = { APPLY_STR, APPLY_CON, APPLY_INT, APPLY_DEX, APPLY_WIS, APPLY_CHA };
  static const int gravewarden[6] = { APPLY_STR, APPLY_CON, APPLY_WIS, APPLY_DEX, APPLY_INT, APPLY_CHA };
  static const int nightblade[6] = { APPLY_DEX, APPLY_STR, APPLY_CON, APPLY_INT, APPLY_WIS, APPLY_CHA };
  static const int inquisitor[6] = { APPLY_DEX, APPLY_STR, APPLY_CON, APPLY_WIS, APPLY_INT, APPLY_CHA };
  static const int warlock[6] = { APPLY_INT, APPLY_CON, APPLY_DEX, APPLY_WIS, APPLY_STR, APPLY_CHA };
  static const int dawncaller[6] = { APPLY_WIS, APPLY_INT, APPLY_CON, APPLY_DEX, APPLY_STR, APPLY_CHA };
  static const int monk[6] = { APPLY_DEX, APPLY_WIS, APPLY_CON, APPLY_STR, APPLY_INT, APPLY_CHA };
  static const int psion[6] = { APPLY_INT, APPLY_WIS, APPLY_CON, APPLY_DEX, APPLY_STR, APPLY_CHA };
  const int *wanted = reaver;
  int i;

  if (choice->chclass == CLASS_GRAVEWARDEN)
    wanted = gravewarden;
  else if (choice->chclass == CLASS_NIGHTBLADE)
    wanted = nightblade;
  else if (choice->chclass == CLASS_INQUISITOR)
    wanted = inquisitor;
  else if (choice->chclass == CLASS_WARLOCK)
    wanted = warlock;
  else if (choice->chclass == CLASS_DAWNCALLER)
    wanted = dawncaller;
  else if (choice->chclass == CLASS_MONK)
    wanted = monk;
  else if (choice->chclass == CLASS_PSION)
    wanted = psion;

  for (i = 0; i < 6; i++)
    choice->scores[score_index(wanted[i])] = score_values[i];
}

/* What the race that ch has chosen adds to a score, though they are not of it yet. */
static int chosen_bonus(struct char_data *ch, const struct remort_choice *choice, int apply)
{
  int bonus, race = GET_RACE(ch), raised = GET_HUMAN_SCORE(ch);

  GET_RACE(ch) = choice->race;
  GET_HUMAN_SCORE(ch) = choice->raised;
  bonus = race_score_bonus(ch, apply);
  GET_RACE(ch) = race;
  GET_HUMAN_SCORE(ch) = raised;
  return bonus;
}

static void show_scores(struct descriptor_data *d)
{
  struct remort_choice *choice = d->remort;
  int i, bonus;

  write_to_output(d, "\r\n");
  for (i = 0; i < 6; i++) {
    write_to_output(d, "  %-13s %2d", score_name(score_order[i]), choice->scores[i]);
    if ((bonus = chosen_bonus(d->character, choice, score_order[i])))
      write_to_output(d, " %+d = %d", bonus, choice->scores[i] + bonus);
    write_to_output(d, "\r\n");
  }
}

/* ------------------------------------------------------------------------
 * What someone remembers from an earlier life
 * ------------------------------------------------------------------------ */

/* Whether a skill or spell is one that nobody carries into another life: healing,
 * protection and extra attacks, which would do too much for everyone else, what
 * takes a shield, which no remort class can use, and the spells that only a remort
 * class has. */
static bool never_remembered(int num)
{
  switch (num) {
  case SKILL_SECOND_ATTACK:
  case SKILL_THIRD_ATTACK:
  case SKILL_FOURTH_ATTACK:
  case SKILL_TWO_WEAPON:
  case SKILL_SECOND_BACKSTAB:
  case SKILL_CLEAVE:
  case SPELL_HASTE:

  case SPELL_CURE_LIGHT:
  case SPELL_CURE_CRITIC:
  case SPELL_HEAL:
  case SPELL_GROUP_HEAL:
  case SPELL_LESSER_REGENERATION:
  case SPELL_GREATER_REGENERATION:

  case SPELL_SANCTUARY:
  case SPELL_GREATER_SANCTUARY:
  case SPELL_ARMOR:
  case SPELL_GROUP_ARMOR:
  case SPELL_MAGIC_ARMOR:
  case SPELL_ARCANE_ARMOR:
  case SKILL_DODGE:

  case SKILL_SHIELD_BLOCK:
  case SKILL_SHATTER:
  case SPELL_RUNE_WARDING:
  case SPELL_RUNE_SPITE:
  case SPELL_RUNE_HAVEN:
  case SPELL_RUNE_SEALING:

  case SPELL_DARKFIRE:
  case SPELL_SUNLANCE:
  case SPELL_FIRST_LIGHT:
  case SPELL_MIND_THRUST:
  case SPELL_FORCE_WALL:
    return TRUE;
  }
  return FALSE;
}

/* Whether ch can take a skill or spell of the class they have now into a life as
 * new_class. What that class learns as early anyway is no use to remember. */
bool can_remember(struct char_data *ch, int num, int new_class)
{
  int level = spell_info[num].min_level[(int) GET_CLASS(ch)];

  return level <= REMEMBERED_LEVEL && GET_SKILL(ch, num) > 0 && !never_remembered(num) &&
    spell_info[num].min_level[new_class] > level;
}

/* Whether ch's class has any spell at a level that could be remembered. Those
 * without remember a second skill instead. */
static bool class_has_spells(struct char_data *ch)
{
  int i;

  for (i = 1; i <= MAX_SPELLS; i++)
    if (is_spell(i) && spell_info[i].min_level[(int) GET_CLASS(ch)] <= REMEMBERED_LEVEL)
      return TRUE;
  return FALSE;
}

/* Whether a skill or spell can go in one of the two places. The first is for a
 * skill. What was there stays a choice. */
static bool fits_place(struct descriptor_data *d, int place, int num)
{
  struct char_data *ch = d->character;

  if (GET_REMEMBERED(ch, place).num == num)
    return TRUE;
  if (place == 1 && (d->remort->remembered[0].num == num || GET_REMEMBERED(ch, 0).num == num))
    return FALSE;
  if (place == 0 && GET_REMEMBERED(ch, 1).num == num)
    return FALSE;
  return is_spell(num) == (place == 1 && class_has_spells(ch)) &&
    can_remember(ch, num, d->remort->chclass);
}

/* Write down what ch takes along, with how well they know it. */
static void fill_place(struct descriptor_data *d, int place, int num)
{
  struct char_data *ch = d->character;
  struct remembered_ability *slot = &d->remort->remembered[place], *old = &GET_REMEMBERED(ch, place);

  slot->num = num;
  if (!num) {
    slot->level = slot->learned = 0;
  } else if (old->num == num) {
    slot->level = old->level;
    slot->learned = MAX(old->learned, GET_SKILL(ch, num));
  } else {
    slot->level = spell_info[num].min_level[(int) GET_CLASS(ch)];
    slot->learned = GET_SKILL(ch, num);
  }
}

static int level_for_place(struct char_data *ch, int place, int num)
{
  return GET_REMEMBERED(ch, place).num == num ? GET_REMEMBERED(ch, place).level :
    spell_info[num].min_level[(int) GET_CLASS(ch)];
}

/* Ask what to remember. Returns FALSE if there is nothing to choose from. */
static bool ask_place(struct descriptor_data *d, int place)
{
  struct char_data *ch = d->character;
  int i, num, count = 0, carried = GET_REMEMBERED(ch, place).num;
  bool spells = place == 1 && class_has_spells(ch);

  for (i = 1; i <= MAX_SKILLS; i++) {
    num = spell_sort_info[i];
    if (num < 1 || num > MAX_SKILLS || !fits_place(d, place, num))
      continue;
    if (!count++)
      write_to_output(d, "\r\nYou will remember one %s of your old life.  It comes back at the level shown,\r\n"
        "as well as you know it now.\r\n\r\n",
        spells ? "spell" : place == 1 ? "more skill" : "skill");
    write_to_output(d, "  %-22s level %2d%s\r\n", skill_name(num), level_for_place(ch, place, num),
      num == carried ? "  (the one you carry now)" : "");
  }
  if (!count)
    return FALSE;
  write_to_output(d, "\r\nType the name of one, %sor 'none': ",
    carried ? "'keep' for the one you carry, " : "");
  return TRUE;
}

/* The skill or spell that arg names among those on offer, or 0. */
static int parse_place(struct descriptor_data *d, int place, const char *arg)
{
  int i, found = 0;

  for (i = 1; i <= MAX_SKILLS; i++) {
    if (!fits_place(d, place, i))
      continue;
    if (!str_cmp(arg, skill_name(i)))
      return i;
    if (!found && is_abbrev(arg, skill_name(i)))
      found = i;
  }
  return found;
}

/* Give ch back what they remember on reaching the given level. */
void recall_abilities(struct char_data *ch, int level)
{
  int i, num;

  if (IS_NPC(ch))
    return;
  for (i = 0; i < NUM_REMEMBERED; i++) {
    num = GET_REMEMBERED(ch, i).num;
    if (!num || GET_REMEMBERED(ch, i).level != level)
      continue;
    SET_SKILL(ch, num, MAX(GET_SKILL(ch, num), GET_REMEMBERED(ch, i).learned));
    send_to_char(ch, "Something stirs from a life you no longer have: you remember %s!\r\n", skill_name(num));
  }
}

/* The lines that SCORE adds for someone who has remorted. */
void show_remort_score(struct char_data *ch)
{
  char buf[MAX_INPUT_LENGTH] = "";
  int i;

  if (GET_REMORTS(ch) < 1)
    return;
  send_to_char(ch, "%s, and once a %s %s\r\n\r\n", path_name(GET_PATH(ch)), race_name(GET_FIRST_RACE(ch)),
    pc_class_types[GET_FIRST_CLASS(ch)]);

  for (i = 0; i < NUM_REMEMBERED; i++)
    if (GET_REMEMBERED(ch, i).num)
      snprintf(buf + strlen(buf), sizeof(buf) - strlen(buf), "%s%s (level %d)", *buf ? ", " : "",
        skill_name(GET_REMEMBERED(ch, i).num), GET_REMEMBERED(ch, i).level);
  if (*buf)
    score_line(ch, "Remembered", "%s", buf);
}

/* ------------------------------------------------------------------------
 * The change itself
 * ------------------------------------------------------------------------ */

/* Everything ch has with them or keeps in a house, the house itself, and all their
 * money. */
static void take_belongings(struct char_data *ch)
{
  int i;

  for (i = 0; i < NUM_WEARS; i++)
    if (GET_EQ(ch, i))
      extract_obj(unequip_char(ch, i));
  while (ch->carrying)
    extract_obj(ch->carrying);
  House_clear_owned(GET_IDNUM(ch));

  GET_GOLD(ch) = 0;
  GET_BANK_GOLD(ch) = 0;
}

/* Everyone and everything that is with ch, and every effect of a fight. */
static void cut_ties(struct char_data *ch)
{
  if (FIGHTING(ch))
    stop_fighting(ch);
  char_from_furniture(ch);
  if (ch->followers || ch->master)
    die_follower(ch);
  if (GROUP(ch))
    leave_group(ch);
  clear_char_event_list(ch);
  end_darklight(ch);
  ch->char_specials.imbued = ch->char_specials.imbued_hits = 0;
  ch->char_specials.holy_strike = FALSE;
  ch->char_specials.twincast = 0;
  ch->char_specials.poison_rounds = ch->char_specials.pain_rounds = ch->char_specials.regen_rounds = 0;
}

/* Everything a new character does not have yet. */
static void unlearn(struct char_data *ch)
{
  int i;

  while (ch->affected)
    affect_remove(ch, ch->affected);
  for (i = 0; i < AF_ARRAY_MAX; i++)
    AFF_FLAGS(ch)[i] = 0;
  for (i = 1; i <= MAX_SKILLS; i++)
    SET_SKILL(ch, i, 0);
  GET_PRACTICES(ch) = 0;
  GET_WIMP_LEV(ch) = 0;
  GET_STAT_POINTS_USED(ch) = 0;
  GET_HUMAN_SCORE(ch) = APPLY_NONE;

  /* So that the powers of the new class and race are ready. */
  GET_LAST_STAND(ch) = GET_LAST_BREATH(ch) = GET_LAST_SECOND_WIND(ch) = GET_LAST_VANISH(ch) = 0;
  for (i = 0; i < NUM_TIMED_POWERS; i++)
    GET_LAST_POWER(ch, i) = 0;
  GET_PACT(ch) = PACT_NONE;
}

/* Make ch a new level 1 character. Their name, settings, aliases, mail, alignment,
 * quests and the places they have been stay as they were. */
void remort_character(struct char_data *ch, const struct remort_choice *choice)
{
  int i, old_class = GET_CLASS(ch);

  act("Light and dark close over $n, and when they part, there is no one there.",
    TRUE, ch, 0, 0, TO_ROOM);

  cut_ties(ch);
  take_belongings(ch);
  unlearn(ch);

  if (GET_REMORTS(ch) < 1) {
    GET_FIRST_RACE(ch) = GET_RACE(ch);
    GET_FIRST_CLASS(ch) = old_class;
  }
  GET_REMORTS(ch)++;
  GET_PATH(ch) = choice->path;
  GET_RACE(ch) = choice->race;
  GET_CLASS(ch) = choice->chclass;
  GET_HUMAN_SCORE(ch) = choice->raised;
  for (i = 0; i < NUM_REMEMBERED; i++)
    GET_REMEMBERED(ch, i) = choice->remembered[i];
  for (i = 0; i < 6; i++)
    *real_score(ch, score_order[i]) = choice->scores[i];
  affect_total(ch);

  begin_first_level(ch);
  GET_POS(ch) = POS_STANDING;

  char_from_room(ch);
  char_to_room(ch, r_mortal_start_room);
  save_char(ch);
  Crash_crashsave(ch);

  mudlog(BRF, MAX(LVL_IMMORT, GET_INVIS_LEV(ch)), TRUE, "%s has remorted from %s to %s %s (%s).",
    GET_NAME(ch), pc_class_types[old_class], race_name(choice->race), pc_class_types[choice->chclass],
    path_name(choice->path));
}

/* ------------------------------------------------------------------------
 * The dialog
 * ------------------------------------------------------------------------ */

enum { STEP_PATH, STEP_RACE, STEP_CLASS, STEP_RAISE, STEP_SCORES, STEP_SKILL, STEP_SPELL, STEP_CONFIRM };

/* Can ch remort now? If not, they are told why. */
static bool can_remort(struct char_data *ch)
{
  if (GET_LEVEL(ch) >= LVL_IMMORT) {
    send_to_char(ch, "The darklight has no hold on an immortal.\r\n");
    return FALSE;
  }
  if (GET_LEVEL(ch) < REMORT_LEVEL) {
    send_to_char(ch, "You can remort at level %d.  See HELP REMORT.\r\n", REMORT_LEVEL);
    return FALSE;
  }
  if (!VALID_ROOM_RNUM(IN_ROOM(ch)) || GET_ROOM_VNUM(IN_ROOM(ch)) != REMORT_ROOM) {
    send_to_char(ch, "You have to face the darklight where it is brightest, at the far edge of\r\n"
      "Ghenna.  See HELP REMORT.\r\n");
    return FALSE;
  }
  if (FIGHTING(ch) || GET_POS(ch) != POS_STANDING || AFF_FLAGGED(ch, AFF_CHARM)) {
    send_to_char(ch, "You must be on your feet, at peace and your own master for that.\r\n");
    return FALSE;
  }
  return TRUE;
}

/* The dialog is over, one way or the other. */
void remort_cancel(struct descriptor_data *d)
{
  if (d->remort)
    free(d->remort);
  d->remort = NULL;
  if (STATE(d) == CON_REMORT) {
    STATE(d) = CON_PLAYING;
    if (d->character && !IS_NPC(d->character))
      REMOVE_BIT_AR(PLR_FLAGS(d->character), PLR_WRITING);
  }
}

static void show_paths(struct char_data *ch)
{
  int i;

  for (i = PATH_NONE + 1; i < NUM_PATHS; i++)
    send_to_char(ch, "\tW%s\tn\r\n%s\r\n", i == PATH_YIELDED ? "To yield" : "To ascend", paths[i].text);
}

/* remort, or remort begin */
ACMD(do_remort)
{
  char arg[MAX_INPUT_LENGTH];

  if (IS_NPC(ch) || !ch->desc || ch->desc->original || !can_remort(ch))
    return;

  one_argument(argument, arg);
  if (str_cmp(arg, "begin")) {
    send_to_char(ch, "\r\nYou have gone as far as a mortal can.  Here, there are two ways on, and on either\r\n"
      "you begin again at level 1, as a race and a class that no newcomer can choose.\r\n\r\n");
    show_paths(ch);
    send_to_char(ch, "\tRYou lose, for good:\tn\r\n"
      "  - your levels, skills, spells and practice sessions\r\n"
      "  - everything you wear and carry, and all your gold, bank included\r\n"
      "  - your house, if you have one, and everything in it\r\n"
      "  - your race and class\r\n\r\n"
      "You keep your name and settings, your mail, your quests and every place the\r\n"
      "teleporter knows you have been.  One skill and one spell come back to you at the\r\n"
      "level where you first learned them.  From then on, you gain 10%% less experience.\r\n\r\n"
      "Type 'remort begin' to choose who you will be.  Nothing is lost until you have\r\n"
      "seen all your choices and confirmed them.\r\n");
    return;
  }

  CREATE(ch->desc->remort, struct remort_choice, 1);
  ch->desc->remort->step = STEP_PATH;
  STATE(ch->desc) = CON_REMORT;
  SET_BIT_AR(PLR_FLAGS(ch), PLR_WRITING);
  act("$n closes $s eyes, and grows very still.", TRUE, ch, 0, 0, TO_ROOM);
  write_to_output(ch->desc, "\r\nType 'cancel' at any time to stay as you are.\r\n\r\n"
    "Will you yield to the darklight, or ascend beyond it? (\t(yield\t)/\t(ascend\t)) ");
}

/* List what someone can choose from, and return how many of them belong to their path
 * alone. The list ends as those in paths do. */
static int list_choices(struct descriptor_data *d, bool classes, int list[MAX_CHOICES])
{
  const int *own = classes ? paths[d->remort->path].classes : paths[d->remort->path].races;
  int i, j, num = 0, count, none = classes ? CLASS_UNDEFINED : RACE_NONE;

  for (i = 0; i < MAX_CHOICES; i++)
    list[i] = none;
  for (i = 0; i < MAX_CHOICES && own[i] != none; i++)
    list[num++] = own[i];
  count = num;
  for (i = 0; i < NUM_BIRTH_RACES && !classes; i++)
    if (birth_races[i].family == race_family(first_race(d->character)))
      for (j = 0; birth_races[i].races[j] != none && num < MAX_CHOICES; j++)
        list[num++] = birth_races[i].races[j];
  return count;
}

static void show_choices(struct descriptor_data *d, bool classes)
{
  int list[MAX_CHOICES], i, own = list_choices(d, classes, list);

  write_to_output(d, "\r\n%s of the %s:\r\n\r\n", classes ? "Classes" : "Races", path_name(d->remort->path));
  for (i = 0; i < MAX_CHOICES && list[i] != (classes ? CLASS_UNDEFINED : RACE_NONE); i++) {
    if (i == own && !classes)
      write_to_output(d, "\r\nAnd on either path, for someone who was born as you were:\r\n\r\n");
    write_to_output(d, "  \t(%d\t)) ", i + 1);
    if (classes)
      write_to_output(d, "%s: %s\r\n", pc_class_types[list[i]], class_text(list[i]));
    else
      show_race(d, list[i]);
  }
  write_to_output(d, "\r\n%s: ", classes ? "Class" : "Race");
}

/* The race or class that arg names, by its number on the list or its name. */
static int parse_choice(struct descriptor_data *d, const char *arg, bool classes)
{
  int list[MAX_CHOICES], i, none = classes ? CLASS_UNDEFINED : RACE_NONE, num = is_number(arg) ? atoi(arg) : 0;

  list_choices(d, classes, list);
  for (i = 0; i < MAX_CHOICES && list[i] != none; i++)
    if (num == i + 1 || (*arg && is_abbrev(arg, classes ? pc_class_types[list[i]] : race_name(list[i]))))
      return list[i];
  return none;
}

static void ask_scores(struct descriptor_data *d)
{
  d->remort->step = STEP_SCORES;
  show_scores(d);
  write_to_output(d, "\r\nType two scores to swap them, such as 'swap str con', or 'done': ");
}

/* The scores as the class would have them, to begin with. */
static void suggest_and_ask(struct descriptor_data *d)
{
  const char *name = pc_class_types[d->remort->chclass];

  suggest_scores(d->remort);
  write_to_output(d, "\r\nThese are your ability scores, arranged as %s %s would want them.\r\n", AN(name), name);
  ask_scores(d);
}

static void ask_confirmation(struct descriptor_data *d)
{
  struct char_data *ch = d->character;
  struct remort_choice *choice = d->remort;
  int i;

  choice->step = STEP_CONFIRM;
  write_to_output(d, "\r\n%s will be a level 1 %s %s, one of the %s.\r\n", GET_NAME(ch),
    race_name(choice->race), pc_class_types[choice->chclass], path_name(choice->path));
  show_scores(d);
  for (i = 0; i < NUM_REMEMBERED; i++)
    if (choice->remembered[i].num)
      write_to_output(d, "  Remembers %s at level %d.\r\n", skill_name(choice->remembered[i].num),
        choice->remembered[i].level);
  write_to_output(d, "\r\n\tRTHIS CANNOT BE UNDONE.\tn  You will lose your level %d %s, everything you wear\r\n"
    "and carry, %d gold in hand and %d in the bank.%s\r\n\r\n"
    "Type your name to go through with it, or 'cancel' to stay as you are: ",
    GET_LEVEL(ch), pc_class_types[(int) GET_CLASS(ch)], GET_GOLD(ch), GET_BANK_GOLD(ch),
    House_count_owned(GET_IDNUM(ch)) ? "\r\n\tRYour house and everything in it will be gone too.\tn" : "");
}

/* Ask for what to remember, starting with the given place, and go on to the end if
 * there is nothing to ask. */
static void ask_remembered(struct descriptor_data *d, int place)
{
  for (; place < NUM_REMEMBERED; place++) {
    fill_place(d, place, 0);
    d->remort->step = STEP_SKILL + place;
    if (ask_place(d, place))
      return;
  }
  ask_confirmation(d);
}

/* swap <score> <score>. Returns whether arg made sense. */
static bool swap_scores(struct descriptor_data *d, char *arg)
{
  char word[MAX_INPUT_LENGTH], first[MAX_INPUT_LENGTH], second[MAX_INPUT_LENGTH];
  int a, b, saved;

  arg = one_argument(arg, word);
  if (!is_abbrev(word, "swap"))
    return FALSE;
  two_arguments(arg, first, second);
  if (is_number(first) || is_number(second))
    return FALSE;
  a = parse_human_score(first);
  b = parse_human_score(second);
  if (a == APPLY_NONE || b == APPLY_NONE)
    return FALSE;

  a = score_index(a);
  b = score_index(b);
  saved = d->remort->scores[a];
  d->remort->scores[a] = d->remort->scores[b];
  d->remort->scores[b] = saved;
  return TRUE;
}

/* One line of input from someone in the dialog. */
void remort_parse(struct descriptor_data *d, char *arg)
{
  struct remort_choice *choice = d->remort, chosen;
  struct char_data *ch = d->character;
  int i;

  skip_spaces(&arg);
  for (i = strlen(arg); i > 0 && isspace((unsigned char) arg[i - 1]); )
    arg[--i] = '\0';
  if (!str_cmp(arg, "cancel")) {
    remort_cancel(d);
    send_to_char(ch, "You open your eyes.  Nothing has changed.\r\n");
    act("$n opens $s eyes.", TRUE, ch, 0, 0, TO_ROOM);
    return;
  }

  switch (choice->step) {
  case STEP_PATH:
    for (i = PATH_NONE + 1; i < NUM_PATHS; i++)
      if (*arg && is_abbrev(arg, paths[i].choose))
        break;
    if (i == NUM_PATHS) {
      write_to_output(d, "Type yield, ascend or cancel: ");
      return;
    }
    choice->path = i;
    choice->step = STEP_RACE;
    show_choices(d, FALSE);
    return;

  case STEP_RACE:
    if ((i = parse_choice(d, arg, FALSE)) == RACE_NONE) {
      write_to_output(d, "That's not one of them.\r\nRace: ");
      return;
    }
    choice->race = i;
    choice->step = STEP_CLASS;
    show_choices(d, TRUE);
    return;

  case STEP_CLASS:
    if ((i = parse_choice(d, arg, TRUE)) == CLASS_UNDEFINED) {
      write_to_output(d, "That's not one of them.\r\nClass: ");
      return;
    }
    choice->chclass = i;
    if (choice->race == RACE_DRAGONSOULED) {
      choice->step = STEP_RAISE;
      write_to_output(d, "\r\nThe dragon in you adds 2 to one more score than Constitution.\r\n"
        "Which one? (\t(str\t), \t(dex\t), \t(int\t), \t(wis\t) or \t(cha\t)) ");
      return;
    }
    suggest_and_ask(d);
    return;

  case STEP_RAISE:
    i = is_number(arg) ? APPLY_NONE : parse_human_score(arg);
    if (i == APPLY_NONE || i == APPLY_CON) {
      write_to_output(d, "Type str, dex, int, wis or cha: ");
      return;
    }
    choice->raised = i;
    suggest_and_ask(d);
    return;

  case STEP_SCORES:
    if (*arg && is_abbrev(arg, "done"))
      ask_remembered(d, 0);
    else if (swap_scores(d, arg))
      ask_scores(d);
    else
      write_to_output(d, "Type 'swap' and two scores, such as 'swap str con', or 'done': ");
    return;

  case STEP_SKILL:
  case STEP_SPELL:
    i = choice->step - STEP_SKILL;
    if (!str_cmp(arg, "keep") && GET_REMEMBERED(ch, i).num)
      fill_place(d, i, GET_REMEMBERED(ch, i).num);
    else if (str_cmp(arg, "none")) {
      int num = *arg ? parse_place(d, i, arg) : 0;

      if (!num) {
        write_to_output(d, "That's not one of them.  Type a name from the list, or 'none': ");
        return;
      }
      fill_place(d, i, num);
    }
    ask_remembered(d, i + 1);
    return;

  case STEP_CONFIRM:
    if (str_cmp(arg, GET_NAME(ch))) {
      write_to_output(d, "Type %s to go through with it, or 'cancel' to stay as you are: ", GET_NAME(ch));
      return;
    }
    break;
  }

  /* The world has not stood still while they were choosing. */
  chosen = *choice;
  remort_cancel(d);
  if (!can_remort(ch))
    return;

  send_to_char(ch, "\r\n%s\r\n\r\n", chosen.path == PATH_YIELDED ?
    "You stop fighting.  The darklight pours in where everything you were used to be, and\r\n"
    "somewhere in the middle of it something opens your eyes." :
    "You walk into the darklight, and it can find nothing to hold.  Everything you were\r\n"
    "burns away.  You keep walking, and open your eyes.");
  remort_character(ch, &chosen);
  send_to_char(ch, "\r\n");
  act("$n appears, looking about as if seeing the world for the first time.", TRUE, ch, 0, 0, TO_ROOM);
  look_at_room(ch, 0);
}

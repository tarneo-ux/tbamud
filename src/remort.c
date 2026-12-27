/**************************************************************************
*  File: remort.c                                          Part of tbaMUD *
*  Usage: Starting over in a stronger class, and what comes of it.        *
*                                                                         *
*  A player at the last mortal level can give up everything but a name    *
*  and begin again at level 1, in one of the classes that new players are *
*  not offered. Those who have can also choose legacies: feats that give  *
*  a few spells or psionic powers to someone of any class.                *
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
#include "spells.h"
#include "act.h"
#include "class.h"
#include "config.h"
#include "constants.h"
#include "d20.h"
#include "dg_scripts.h"
#include "feats.h"
#include "fight.h"
#include "house.h"
#include "mud_event.h"
#include "psionics.h"
#include "quest.h"
#include "race.h"
#include "remort.h"

/* ------------------------------------------------------------------------
 * Legacies
 * ------------------------------------------------------------------------ */

/* What each legacy gives, and from what level. All of it works as if at half
 * the character's level, so a power must not come before half that level can
 * pay for it. */
static const struct { int feat, num, level; } legacy_magic[] = {
  { FEAT_ARCANE_LEGACY,    SPELL_MAGIC_MISSILE,          1 },
  { FEAT_ARCANE_LEGACY,    SPELL_ARMOR,                 12 },
  { FEAT_ARCANE_LEGACY,    SPELL_DISPEL_MAGIC,          26 },
  { FEAT_ARCANE_LEGACY,    SPELL_LIGHTNING_BOLT,        30 },

  { FEAT_DIVINE_LEGACY,    SPELL_CURE_LIGHT,             1 },
  { FEAT_DIVINE_LEGACY,    SPELL_BLESS,                 16 },
  { FEAT_DIVINE_LEGACY,    SPELL_CURE_CRITIC,           30 },
  { FEAT_DIVINE_LEGACY,    SPELL_REMOVE_POISON,         32 },

  { FEAT_WILD_LEGACY,      SPELL_INFRAVISION,            1 },
  { FEAT_WILD_LEGACY,      SPELL_WATERWALK,             10 },
  { FEAT_WILD_LEGACY,      SPELL_BARKSKIN,              20 },
  { FEAT_WILD_LEGACY,      SPELL_CALL_LIGHTNING,        36 },

  { FEAT_SHADOW_LEGACY,    SPELL_DETECT_INVIS,           1 },
  { FEAT_SHADOW_LEGACY,    SPELL_INVISIBLE,             12 },
  { FEAT_SHADOW_LEGACY,    SPELL_SLEEP,                 26 },
  { FEAT_SHADOW_LEGACY,    SPELL_BLINDNESS,             30 },

  { FEAT_WAYFARER_LEGACY,  SPELL_CREATE_FOOD,            1 },
  { FEAT_WAYFARER_LEGACY,  SPELL_CREATE_WATER,           1 },
  { FEAT_WAYFARER_LEGACY,  SPELL_WORD_OF_RECALL,        15 },
  { FEAT_WAYFARER_LEGACY,  SPELL_FLY,                   35 },

  { FEAT_LIVING_LEGACY,    POWER_VIGOR,                  1 },
  { FEAT_LIVING_LEGACY,    POWER_BIOFEEDBACK,           16 },
  { FEAT_LIVING_LEGACY,    POWER_BODY_ADJUSTMENT,       26 },

  { FEAT_WAR_LEGACY,       POWER_OFFENSIVE_PRECOGNITION, 1 },
  { FEAT_WAR_LEGACY,       POWER_DEFENSIVE_PRECOGNITION, 10 },
  { FEAT_WAR_LEGACY,       POWER_DEMORALIZE,            20 },

  { FEAT_ENERGY_LEGACY,    POWER_ENERGY_RAY,             1 },
  { FEAT_ENERGY_LEGACY,    POWER_ENERGY_MISSILE,        16 },
  { FEAT_ENERGY_LEGACY,    POWER_ENERGY_BOLT,           26 },

  { FEAT_OPEN_MIND_LEGACY, POWER_ENTANGLING_ECTOPLASM,   1 },
  { FEAT_OPEN_MIND_LEGACY, POWER_SUSTENANCE,            16 },
  { FEAT_OPEN_MIND_LEGACY, POWER_TOUCHSIGHT,            26 },
  { FEAT_OPEN_MIND_LEGACY, POWER_DIMENSION_DOOR,        36 },
  { FEAT_OPEN_MIND_LEGACY, POWER_TELEPORT,              46 },
};

#define NUM_LEGACY_MAGIC  (sizeof(legacy_magic) / sizeof(*legacy_magic))

/* Each time around gives one legacy. More can be had for general feats. */
int legacies_earned(struct char_data *ch)
{
  return IS_NPC(ch) ? 0 : MIN(GET_REMORTS(ch), MAX_FREE_LEGACIES);
}

/* The level at which ch's legacies give a spell or a power, or a level beyond
 * them all. */
int legacy_level(struct char_data *ch, int num)
{
  int best = LVL_IMPL + 1;
  size_t i;

  if (IS_NPC(ch))
    return best;
  for (i = 0; i < NUM_LEGACY_MAGIC; i++)
    if (legacy_magic[i].num == num && GET_FEAT(ch, legacy_magic[i].feat))
      best = MIN(best, legacy_magic[i].level);

  return best;
}

/* Has ch learned this from their own class, and grown into it? */
static bool from_class(struct char_data *ch, int num)
{
  return GET_SKILL(ch, num) > 0 && GET_LEVEL(ch) >= spell_info[num].min_level[(int) GET_CLASS(ch)];
}

/* How well ch knows a spell or a power, from their class or a legacy. */
int magic_known(struct char_data *ch, int num)
{
  int learned = IS_NPC(ch) ? 0 : GET_SKILL(ch, num);

  return GET_LEVEL(ch) >= legacy_level(ch, num) ? MAX(learned, LEGACY_SKILL) : learned;
}

/* The first level at which ch could use a spell or a power. */
int magic_min_level(struct char_data *ch, int num)
{
  return MIN(spell_info[num].min_level[(int) GET_CLASS(ch)], legacy_level(ch, num));
}

/* The level at which ch uses a spell or a power, on the 50-level scale. What
 * comes from a legacy works at half strength, unless ch is good at that kind of
 * magic anyway. */
int magic_caster_level(struct char_data *ch, int num)
{
  int level = IS_POWER(num) ? GET_LEVEL(ch) : caster_level(ch);

  if (IS_NPC(ch) || GET_LEVEL(ch) >= LVL_IMMORT || from_class(ch, num) ||
      GET_LEVEL(ch) < legacy_level(ch, num) || (IS_POWER(num) && IS_PSION(ch)))
    return level;

  return MAX(IS_POWER(num) ? 0 : level, MAX(1, GET_LEVEL(ch) / 2));
}

/* Add the spells that ch has from legacies to a list. */
void list_legacy_magic(struct char_data *ch, char *buf, size_t size, size_t *len)
{
  size_t i;
  int num;
  bool heading = FALSE;

  for (i = 0; i < NUM_LEGACY_MAGIC && *len < size; i++) {
    num = legacy_magic[i].num;
    if (IS_POWER(num) || !GET_FEAT(ch, legacy_magic[i].feat))
      continue;
    if (!heading)
      *len += snprintf(buf + *len, size - *len, "From your legacies, with no need to practice:\r\n");
    heading = TRUE;
    if (*len >= size)
      break;
    if (GET_LEVEL(ch) >= legacy_magic[i].level)
      *len += snprintf(buf + *len, size - *len, "%-20s\r\n", spell_info[num].name);
    else
      *len += snprintf(buf + *len, size - *len, "%-20s  at level %d\r\n", spell_info[num].name,
          legacy_magic[i].level);
  }
}

/* ------------------------------------------------------------------------
 * The change itself
 * ------------------------------------------------------------------------ */

/* Everything ch has with them or keeps in a house, the house itself, and all
 * their money. */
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

/* Everyone and everything ch has ties to. */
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
}

static void forget_deeds(struct char_data *ch)
{
  clear_quest(ch);
  if (ch->player_specials->saved.completed_quests)
    free(ch->player_specials->saved.completed_quests);
  ch->player_specials->saved.completed_quests = NULL;
  GET_NUM_QUESTS(ch) = 0;
  GET_QUESTPOINTS(ch) = 0;

  /* What the scripts of the world remember of them. */
  if (SCRIPT(ch)) {
    free_varlist(SCRIPT(ch)->global_vars);
    SCRIPT(ch)->global_vars = NULL;
  }

  GET_ALIGNMENT(ch) = 0;
  REMOVE_BIT_AR(PLR_FLAGS(ch), PLR_KILLER);
  REMOVE_BIT_AR(PLR_FLAGS(ch), PLR_THIEF);
}

/* Everything a level 0 character does not have yet. do_start() does the rest. */
static void unlearn(struct char_data *ch)
{
  int i;

  while (ch->affected)
    affect_remove(ch, ch->affected);
  for (i = 0; i < AF_ARRAY_MAX; i++)
    AFF_FLAGS(ch)[i] = 0;
  for (i = 1; i <= MAX_SKILLS; i++)
    SET_SKILL(ch, i, 0);
  for (i = 0; i <= MAX_FEATS; i++)
    GET_FEAT(ch, i) = 0;
  for (i = 0; i < NUM_OF_SAVING_THROWS; i++)
    GET_SAVE(ch, i) = 0;
  for (i = 0; i < NUM_AC_PARTS; i++)
    GET_AC_BASE(ch, i) = 0;
  GET_HITROLL(ch) = 0;
  GET_DAMROLL(ch) = 0;
  GET_PRACTICES(ch) = 0;
  GET_EXP(ch) = 0;
  GET_WIMP_LEV(ch) = 0;

  GET_POWER_ATTACK(ch) = 0;
  GET_EXPERTISE(ch) = 0;
  GET_METAMAGIC(ch) = META_NONE;
  GET_FOCUS_USE(ch) = FOCUS_NOTHING;
  PSI_FOCUS(ch) = FALSE;
  ch->char_specials.strike = 0;
}

/* Make ch a new level 1 character who has only their name from the old one, and
 * what their hands have learned of a craft: see craft_rank(). The account goes on as it was: the password, settings and aliases, and
 * anything the staff have marked on it. */
void remort_character(struct char_data *ch, const struct remort_choice *choice)
{
  int old_class = GET_CLASS(ch);

  act("Light pours from $n, brighter and brighter, until there is no one in it.",
      TRUE, ch, 0, 0, TO_ROOM);

  cut_ties(ch);
  take_belongings(ch);
  forget_deeds(ch);
  unlearn(ch);

  GET_SEX(ch) = choice->sex;
  GET_RACE(ch) = choice->race;
  GET_CLASS(ch) = choice->chclass;
  GET_SIZE(ch) = race_table[choice->race].size;
  roll_build(ch);
  ch->real_abils = choice->abils;
  apply_race(ch, choice->race, 1);
  ch->aff_abils = ch->real_abils;

  if (ch->player.description)
    free(ch->player.description);
  ch->player.description = NULL;
  ch->player.time.birth = ch->player.time.logon = time(0);
  ch->player.time.played = 0;
  REMOVE_BIT_AR(PLR_FLAGS(ch), PLR_LOADROOM);
  GET_LOADROOM(ch) = NOWHERE;

  GET_REMORTS(ch) = MIN(GET_REMORTS(ch) + 1, 100);
  do_start(ch);
  GET_POS(ch) = POS_STANDING;

  char_from_room(ch);
  char_to_room(ch, r_mortal_start_room);
  save_char(ch);
  Crash_crashsave(ch);

  mudlog(BRF, MAX(LVL_IMMORT, GET_INVIS_LEV(ch)), TRUE, "%s has remorted from %s to %s.",
      GET_NAME(ch), pc_class_types[old_class], pc_class_types[choice->chclass]);
}

/* ------------------------------------------------------------------------
 * The dialog
 * ------------------------------------------------------------------------ */

enum { STEP_SEX, STEP_RACE, STEP_CLASS, STEP_ABILITIES, STEP_CONFIRM };

/* Can ch remort now? If not, they are told why. */
static bool can_remort(struct char_data *ch)
{
  if (GET_LEVEL(ch) >= LVL_IMMORT) {
    send_to_char(ch, "Remorting is for players. It would take your place among the staff from you.\r\n");
    return FALSE;
  }
  if (GET_LEVEL(ch) < REMORT_LEVEL) {
    send_to_char(ch, "You can remort at level %d. See 'help remort'.\r\n", REMORT_LEVEL);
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

static void show_warning(struct char_data *ch)
{
  send_to_char(ch,
      "\r\nYou have gone as far as a mortal can. You can stop here, and stay as you\r\n"
      "are, or REMORT: begin again at level 1 in a stronger class that new players\r\n"
      "cannot choose. You can also be an aasimar, a vampire, a half-dragon or a\r\n"
      "half-troll. 'help remort races' tells you about them.\r\n\r\n"
      "\tRYou keep only your name and your craft ranks.\tn You lose, for good:\r\n\r\n"
      "  - everything you wear and carry, and all your gold, bank included\r\n"
      "  - your house, if you have one, and everything in it\r\n"
      "  - your levels, skills, spells, powers and feats\r\n"
      "  - your race, class, ability scores, title and description\r\n"
      "  - your quest points, and every quest you have done\r\n\r\n"
      "You can choose a legacy: a feat with spells or psionic powers of its own,\r\n"
      "open only to those who have remorted. 'help legacies' lists them.\r\n\r\n"
      "Type 'remort begin' to choose who you will be. Nothing is lost until you have\r\n"
      "seen all your choices and confirmed them.\r\n");
}

/* remort, or remort begin */
ACMD(do_remort)
{
  char arg[MAX_INPUT_LENGTH];

  if (IS_NPC(ch) || !ch->desc || ch->desc->original || !can_remort(ch))
    return;

  one_argument(argument, arg);
  if (str_cmp(arg, "begin")) {
    show_warning(ch);
    return;
  }

  CREATE(ch->desc->remort, struct remort_choice, 1);
  ch->desc->remort->step = STEP_SEX;
  STATE(ch->desc) = CON_REMORT;
  SET_BIT_AR(PLR_FLAGS(ch), PLR_WRITING);
  act("$n closes $s eyes, and grows very still.", TRUE, ch, 0, 0, TO_ROOM);
  write_to_output(ch->desc, "\r\nType 'cancel' at any time to stay as you are.\r\n\r\n"
      "What will your sex be (\t(M\t)/\t(F\t))? ");
}

static void ask_confirmation(struct descriptor_data *d)
{
  struct char_data *ch = d->character;
  struct remort_choice *choice = d->remort;
  const struct race_info *race = &race_table[choice->race];
  int i;

  write_to_output(d, "\r\n%s will be a level 1 %s %s:", GET_NAME(ch), race->name,
      pc_class_types[choice->chclass]);
  for (i = 0; i < NUM_ABILITIES; i++)
    write_to_output(d, " %s %d", ability_abbrevs[i],
        *ability_score(&choice->abils, i) + race->ability[i]);
  write_to_output(d,
      ".\r\n\r\n\tRTHIS CANNOT BE UNDONE.\tn You will lose your level %d %s, everything you wear and\r\n"
      "carry, and %d gold in hand and %d in the bank.%s Only your name and craft ranks stay.\r\n\r\n"
      "Type your name to go through with it, or 'cancel' to stay as you are: ",
      GET_LEVEL(ch), pc_class_types[(int) GET_CLASS(ch)], GET_GOLD(ch), GET_BANK_GOLD(ch),
      House_count_owned(GET_IDNUM(ch)) ? "\r\n\tRYour house and everything in it will be gone too.\tn" : "");
}

/* One line of input from someone in the dialog. */
void remort_parse(struct descriptor_data *d, char *arg)
{
  struct remort_choice *choice = d->remort, chosen;
  struct char_data *ch = d->character;
  char menu[MAX_STRING_LENGTH];
  int i;

  skip_spaces(&arg);
  if (!str_cmp(arg, "cancel")) {
    remort_cancel(d);
    send_to_char(ch, "You open your eyes. Nothing has changed.\r\n");
    return;
  }

  switch (choice->step) {
  case STEP_SEX:
    if (UPPER(*arg) != 'M' && UPPER(*arg) != 'F') {
      write_to_output(d, "Type M or F, or 'cancel': ");
      return;
    }
    choice->sex = (UPPER(*arg) == 'M') ? SEX_MALE : SEX_FEMALE;
    race_menu(menu, sizeof(menu), TRUE);
    write_to_output(d, "%s", menu);
    choice->step = STEP_RACE;
    return;

  case STEP_RACE:
    if ((i = parse_race(arg)) == RACE_UNDEFINED) {
      write_to_output(d, "\r\nThat's not a race.\r\nRace: ");
      return;
    }
    choice->race = i;
    write_to_output(d, "%s\r\nClass: ", remort_class_menu);
    choice->step = STEP_CLASS;
    return;

  case STEP_CLASS:
    i = parse_class_name(arg);
    if (!is_remort_class(i)) {
      write_to_output(d, i == CLASS_UNDEFINED ? "\r\nThat's not a class.\r\nClass: " :
          "\r\nThat is a class for new players. Choose one from the list.\r\nClass: ");
      return;
    }
    choice->chclass = i;
    for (i = 0; i < NUM_ABILITIES; i++)
      *ability_score(&choice->abils, i) = POINT_BUY_MIN;
    show_point_buy(d, &choice->abils, choice->race);
    choice->step = STEP_ABILITIES;
    return;

  case STEP_ABILITIES:
    if (!parse_point_buy(d, arg, &choice->abils, choice->race, choice->chclass))
      return;
    choice->step = STEP_CONFIRM;
    ask_confirmation(d);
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

  remort_character(ch, &chosen);
  send_to_char(ch, "\r\nEverything you were falls away. Then you smell incense, and open your eyes.\r\n\r\n");
  act("$n appears, looking about as if seeing the world for the first time.", TRUE, ch, 0, 0, TO_ROOM);
  look_at_room(ch, 0);
  show_unspent(ch);
}

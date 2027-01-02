/**************************************************************************
*  File: act.informative.c                                 Part of tbaMUD *
*  Usage: Player-level commands of an informative nature.                 *
*                                                                         *
*  All rights reserved.  See license for complete information.            *
*                                                                         *
*  Copyright (C) 1993, 94 by the Trustees of the Johns Hopkins University *
*  CircleMUD is based on DikuMUD, Copyright (C) 1990, 1991.               *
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
#include "screen.h"
#include "constants.h"
#include "dg_scripts.h"
#include "mud_event.h"
#include "mail.h"         /**< For the has_mail function */
#include "act.h"
#include "oasis.h"
#include "class.h"
#include "race.h"
#include "hybrid.h"
#include "darklight.h"
#include "remort.h"
#include "fight.h"
#include "modify.h"
#include "asciimap.h"
#include "quest.h"
#include "teleport.h"

/* prototypes of local functions */
/* do_diagnose utility functions */
static void diag_char_to_char(struct char_data *i, struct char_data *ch);
/* do_look and do_examine utility functions */
static void do_auto_exits(struct char_data *ch);
static void list_char_to_char(struct char_data *list, struct char_data *ch);
static void list_one_char(struct char_data *i, struct char_data *ch);
static void look_at_char(struct char_data *i, struct char_data *ch);
static void look_at_target(struct char_data *ch, char *arg);
static void look_in_direction(struct char_data *ch, int dir);
static void look_in_obj(struct char_data *ch, char *arg);
/* do_look, do_inventory utility functions */
static void list_obj_to_char(struct obj_data *list, struct char_data *ch, int mode, int show);
/* do_look, do_equipment, do_examine, do_inventory */
static void show_obj_to_char(struct obj_data *obj, struct char_data *ch, int mode);
static void show_obj_modifiers(struct obj_data *obj, struct char_data *ch);
/* do_where utility functions */
static void perform_immort_where(char_data *ch, const char *arg);
static void perform_mortal_where(struct char_data *ch, char *arg);
static size_t print_object_location(int num, const obj_data *obj, const char_data *ch,
  char *buf, size_t len, size_t buf_size, int recur);
/* Subcommands */
/* For show_obj_to_char 'mode'.    /-- arbitrary */
#define SHOW_OBJ_LONG     0
#define SHOW_OBJ_SHORT    1
#define SHOW_OBJ_ACTION   2

static void show_obj_to_char(struct obj_data *obj, struct char_data *ch, int mode)
{
  int found = 0;
  struct char_data *temp;

  if (!obj || !ch) {
    log("SYSERR: NULL pointer in show_obj_to_char(): obj=%p ch=%p", (void *)obj, (void *)ch);
    /*  SYSERR_DESC: Somehow a NULL pointer was sent to show_obj_to_char() in
     *  either the 'obj' or the 'ch' variable.  The error will indicate which
     *  was NULL by listing both of the pointers passed to it.  This is often a
     *  difficult one to trace, and may require stepping through a debugger. */
    return;
  }

  if ((mode == 0) && obj->description) {
    if (GET_OBJ_VAL(obj, 1) != 0 || OBJ_SAT_IN_BY(obj)) {
      for (temp = OBJ_SAT_IN_BY(obj); temp; temp = NEXT_SITTING(temp)) {
        if (temp == ch)
          found++;
      }
      if (found) {
        send_to_char(ch, "You are %s upon %s.", GET_POS(ch) == POS_SITTING ? "sitting" :
        "resting", obj->short_description);
        goto end;
      }
    }
  }

  switch (mode) {
  case SHOW_OBJ_LONG:
    /* Hide objects starting with . from non-holylighted people. - Elaseth */
    if (*obj->description == '.' && (IS_NPC(ch) || !PRF_FLAGGED(ch, PRF_HOLYLIGHT)))
      return;

    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_SHOWVNUMS)) {
      send_to_char(ch, "[%d] ", GET_OBJ_VNUM(obj));
      if (SCRIPT(obj)) {
        if (!TRIGGERS(SCRIPT(obj))->next)
          send_to_char(ch, "[T%d] ", GET_TRIG_VNUM(TRIGGERS(SCRIPT(obj))));
        else
          send_to_char(ch, "[TRIGS] ");
      }
    }
    send_to_char(ch, "%s", CCGRN(ch, C_NRM));
    send_to_char(ch, "%s", obj->description);
    break;

  case SHOW_OBJ_SHORT:
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_SHOWVNUMS)) {
      send_to_char(ch, "[%d] ", GET_OBJ_VNUM(obj));
      if (SCRIPT(obj)) {
        if (!TRIGGERS(SCRIPT(obj))->next)
          send_to_char(ch, "[T%d] ", GET_TRIG_VNUM(TRIGGERS(SCRIPT(obj))));
        else
          send_to_char(ch, "[TRIGS] ");
      }
    }
    send_to_char(ch, "%s", obj->short_description);
    break;

  case SHOW_OBJ_ACTION:
    switch (GET_OBJ_TYPE(obj)) {
    case ITEM_NOTE:
      if (obj->action_description) {
        char notebuf[MAX_NOTE_LENGTH + 64];

        snprintf(notebuf, sizeof(notebuf), "There is something written on it:\r\n\r\n%s", obj->action_description);
        page_string(ch->desc, notebuf, TRUE);
      } else
    send_to_char(ch, "It's blank.\r\n");
      return;

    case ITEM_DRINKCON:
      send_to_char(ch, "It looks like a drink container.");
      break;

    default:
      send_to_char(ch, "You see nothing special..");
      break;
    }
    break;

  default:
    log("SYSERR: Bad display mode (%d) in show_obj_to_char().", mode);
    /*  SYSERR_DESC:  show_obj_to_char() has some predefined 'mode's (argument
     *  #3) to tell it what to display to the character when it is called.  If
     *  the mode is not one of these, it will output this error, and indicate
     *  what mode was passed to it.  To correct it, you will need to find the
     *  call with the incorrect mode and change it to an acceptable mode. */
    return;
  }
  end:

  show_obj_modifiers(obj, ch);
  send_to_char(ch, "\r\n");
}

static void show_obj_modifiers(struct obj_data *obj, struct char_data *ch)
{
  if (OBJ_FLAGGED(obj, ITEM_INVISIBLE))
    send_to_char(ch, " (invisible)");

  if (OBJ_FLAGGED(obj, ITEM_BLESS) && AFF_FLAGGED(ch, AFF_DETECT_ALIGN))
    send_to_char(ch, " ..It glows blue!");

  if (OBJ_FLAGGED(obj, ITEM_MAGIC) && AFF_FLAGGED(ch, AFF_DETECT_MAGIC))
    send_to_char(ch, " ..It glows yellow!");

  if (OBJ_FLAGGED(obj, ITEM_GLOW))
    send_to_char(ch, " ..It has a soft glowing aura!");

  if (OBJ_FLAGGED(obj, ITEM_HUM))
    send_to_char(ch, " ..It emits a faint humming sound!");

  if (OBJ_FLAGGED(obj, ITEM_FLAMING))
    send_to_char(ch, " ..It is wreathed in flames!");

  if (OBJ_FLAGGED(obj, ITEM_FROST))
    send_to_char(ch, " ..It is white with frost!");

  if (OBJ_FLAGGED(obj, ITEM_SHOCK))
    send_to_char(ch, " ..It crackles with lightning!");

  if (obj->sharp_hits)
    send_to_char(ch, " ..It has a keen edge!");

  if (obj->poison_hits)
    send_to_char(ch, " ..It glistens with poison!");
}

static void list_obj_to_char(struct obj_data *list, struct char_data *ch, int mode, int show)
{
  struct obj_data *i, *j, *display;
  bool found;
  int num;

  found = FALSE;

  /* Loop through the list of objects */
  for (i = list; i; i = i->next_content) {
    num = 0;

    /* Check the list to see if we've already counted this object */
    for (j = list; j != i; j = j->next_content)
      if ((j->short_description == i->short_description && j->name == i->name) ||
          (!strcmp(j->short_description, i->short_description) && !strcmp(j->name, i->name)))
        break; /* found a matching object */
    if (j != i)
      continue; /* we counted object i earlier in the list */

    /* Count matching objects, including this one */
    for (display = j = i; j; j = j->next_content)
      /* This if-clause should be exactly the same as the one in the loop above */
      if ((j->short_description == i->short_description && j->name == i->name) ||
          (!strcmp(j->short_description, i->short_description) && !strcmp(j->name, i->name)))
        if (CAN_SEE_OBJ(ch, j)) {
          ++num;
          /* If the original item can't be seen, switch it for this one */
          if (display == i && !CAN_SEE_OBJ(ch, display))
            display = j;
        }

    /* When looking in room, hide objects starting with '.', except for holylight */
    if (num > 0 && (mode != SHOW_OBJ_LONG || *display->description != '.' ||
        (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_HOLYLIGHT)))) {
      if (mode == SHOW_OBJ_LONG)
        send_to_char(ch, "%s", CCGRN(ch, C_NRM));
      if (num != 1)
        send_to_char(ch, "(%2i) ", num);
      show_obj_to_char(display, ch, mode);
      send_to_char(ch, "%s", CCNRM(ch, C_NRM));
      found = TRUE;
    }
  }
  if (!found && show)
    send_to_char(ch, "  Nothing.\r\n");
}

static void diag_char_to_char(struct char_data *i, struct char_data *ch)
{
  struct {
    byte percent;
    const char *text;
  } diagnosis[] = {
    { 100, "is in excellent condition."            },
    {  90, "has a few scratches."            },
    {  75, "has some small wounds and bruises."        },
    {  50, "has quite a few wounds."            },
    {  30, "has some big nasty wounds and scratches."    },
    {  15, "looks pretty hurt."                },
    {   0, "is in awful condition."            },
    {  -1, "is bleeding awfully from big wounds."    },
  };
  int percent, ar_index;
  const char *pers = PERS(i, ch);

  if (GET_MAX_HIT(i) > 0)
    percent = (100 * GET_HIT(i)) / GET_MAX_HIT(i);
  else
    percent = -1;        /* How could MAX_HIT be < 1?? */

  for (ar_index = 0; diagnosis[ar_index].percent >= 0; ar_index++)
    if (percent >= diagnosis[ar_index].percent)
      break;

  send_to_char(ch, "%c%s %s\r\n", UPPER(*pers), pers + 1, diagnosis[ar_index].text);
}

static void look_at_char(struct char_data *i, struct char_data *ch)
{
  int j, found;

  if (!ch->desc)
    return;

   if (i->player.description)
    send_to_char(ch, "%s", i->player.description);
  else
    act("You see nothing special about $m.", FALSE, i, 0, ch, TO_VICT);

  diag_char_to_char(i, ch);

  found = FALSE;
  for (j = 0; !found && j < NUM_WEARS; j++)
    if (GET_EQ(i, j) && CAN_SEE_OBJ(ch, GET_EQ(i, j)))
      found = TRUE;

  if (found) {
    send_to_char(ch, "\r\n");    /* act() does capitalization. */
    act("$n is using:", FALSE, i, 0, ch, TO_VICT);
    for (j = 0; j < NUM_WEARS; j++)
      if (GET_EQ(i, j) && CAN_SEE_OBJ(ch, GET_EQ(i, j))) {
        send_to_char(ch, "%s", wear_where[j]);
        show_obj_to_char(GET_EQ(i, j), ch, SHOW_OBJ_SHORT);
      }
  }
  if (ch != i && (IS_THIEF(ch) || GET_LEVEL(ch) >= LVL_IMMORT)) {
    act("\r\nYou attempt to peek at $s inventory:", FALSE, i, 0, ch, TO_VICT);
    list_obj_to_char(i->carrying, ch, SHOW_OBJ_SHORT, TRUE);
  }
}

/* Show ch what awaits anyone who hits i. */
static void show_guard(struct char_data *i, struct char_data *ch)
{
  struct affected_type *shield = shield_affect(i);

  if (shield && shield->spell == SPELL_FIRE_SHIELD)
    act("...$e is wreathed in flames!", FALSE, i, 0, ch, TO_VICT);
  if (shield && shield->spell == SPELL_ICE_SHIELD)
    act("...$e is encased in jagged ice!", FALSE, i, 0, ch, TO_VICT);
  if (shield && shield->spell == SPELL_STORM_SHIELD)
    act("...$e is surrounded by a crackling storm!", FALSE, i, 0, ch, TO_VICT);
  if (mirror_images(i))
    act("...$e is surrounded by copies of $mself!", FALSE, i, 0, ch, TO_VICT);
  if (affected_by_spell(i, SPELL_SPIRIT_GUARDIANS))
    act("...$e is circled by guardian spirits!", FALSE, i, 0, ch, TO_VICT);
}

static void list_one_char(struct char_data *i, struct char_data *ch)
{
  struct obj_data *furniture;
  const char *positions[] = {
    " is lying here, dead.",
    " is lying here, mortally wounded.",
    " is lying here, incapacitated.",
    " is lying here, stunned.",
    " is sleeping here.",
    " is resting here.",
    " is sitting here.",
    "!FIGHTING!",
    " is standing here."
  };

  if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_SHOWVNUMS)) {
    if (IS_NPC(i))
      send_to_char(ch, "[%d] ", GET_MOB_VNUM(i));
    if (SCRIPT(i) && TRIGGERS(SCRIPT(i))) {
      if (!TRIGGERS(SCRIPT(i))->next)
        send_to_char(ch, "[T%d] ", GET_TRIG_VNUM(TRIGGERS(SCRIPT(i))));
      else
        send_to_char(ch, "[TRIGS] ");
    }
  }

  if (GROUP(i)) {
    if (GROUP(i) == GROUP(ch))
      send_to_char(ch, "(%s%s%s) ", CBGRN(ch, C_NRM),
              GROUP_LEADER(GROUP(i)) == i ? "leader" : "group",
              CCNRM(ch, C_NRM));
    else
      send_to_char(ch, "(%s%s%s) ", CBRED(ch, C_NRM),
              GROUP_LEADER(GROUP(i)) == i ? "leader" : "group",
              CCNRM(ch, C_NRM));
  }

  if (IS_NPC(i) && i->player.long_descr && GET_POS(i) == GET_DEFAULT_POS(i)) {
    if (AFF_FLAGGED(i, AFF_INVISIBLE))
      send_to_char(ch, "*");

    if (AFF_FLAGGED(ch, AFF_DETECT_ALIGN)) {
      if (IS_EVIL(i))
        send_to_char(ch, "(Red Aura) ");
      else if (IS_GOOD(i))
        send_to_char(ch, "(Blue Aura) ");
    }
    send_to_char(ch, "%s", i->player.long_descr);

    if (AFF_FLAGGED(i, AFF_SANCTUARY))
      act("...$e glows with a bright light!", FALSE, i, 0, ch, TO_VICT);
    if (AFF_FLAGGED(i, AFF_OUTLINED))
      act("...$e is outlined in pale light!", FALSE, i, 0, ch, TO_VICT);
    show_guard(i, ch);
    if (AFF_FLAGGED(i, AFF_BLIND) && GET_LEVEL(i) < LVL_IMMORT)
      act("...$e is groping around blindly!", FALSE, i, 0, ch, TO_VICT);

    return;
  }

  if (IS_NPC(i))
    send_to_char(ch, "%c%s", UPPER(*i->player.short_descr), i->player.short_descr + 1);
  else
    send_to_char(ch, "%s%s%s", i->player.name, *GET_TITLE(i) ? " " : "", GET_TITLE(i));

  if (AFF_FLAGGED(i, AFF_INVISIBLE))
    send_to_char(ch, " (invisible)");
  if (AFF_FLAGGED(i, AFF_HIDE))
    send_to_char(ch, " (hidden)");
  if (!IS_NPC(i) && !i->desc)
    send_to_char(ch, " (linkless)");
  if (!IS_NPC(i) && PLR_FLAGGED(i, PLR_WRITING))
    send_to_char(ch, " (writing)");
  if (!IS_NPC(i) && PRF_FLAGGED(i, PRF_BUILDWALK))
    send_to_char(ch, " (buildwalk)");
  if (!IS_NPC(i) && PRF_FLAGGED(i, PRF_AFK))
    send_to_char(ch, " (AFK)");

  if (GET_POS(i) != POS_FIGHTING) {
    if (!SITTING(i))
      send_to_char(ch, "%s", positions[(int) GET_POS(i)]);
    else {
      furniture = SITTING(i);
      send_to_char(ch, " is %s upon %s.", (GET_POS(i) == POS_SLEEPING ?
        "sleeping" : (GET_POS(i) == POS_RESTING ? "resting" : "sitting")),
        OBJS(furniture, ch));
    }
  } else {
    if (FIGHTING(i)) {
      send_to_char(ch, " is here, fighting ");
      if (FIGHTING(i) == ch)
        send_to_char(ch, "YOU!");
      else {
        if (IN_ROOM(i) == IN_ROOM(FIGHTING(i)))
          send_to_char(ch, "%s!", PERS(FIGHTING(i), ch));
        else
          send_to_char(ch,  "someone who has already left!");
      }
    } else            /* NIL fighting pointer */
      send_to_char(ch, " is here struggling with thin air.");
  }

  if (AFF_FLAGGED(ch, AFF_DETECT_ALIGN)) {
    if (IS_EVIL(i))
      send_to_char(ch, " (Red Aura)");
    else if (IS_GOOD(i))
      send_to_char(ch, " (Blue Aura)");
  }
  send_to_char(ch, "\r\n");

  if (AFF_FLAGGED(i, AFF_SANCTUARY))
    act("...$e glows with a bright light!", FALSE, i, 0, ch, TO_VICT);
  if (AFF_FLAGGED(i, AFF_OUTLINED))
    act("...$e is outlined in pale light!", FALSE, i, 0, ch, TO_VICT);
  show_guard(i, ch);
}

static void list_char_to_char(struct char_data *list, struct char_data *ch)
{
  struct char_data *i;

  for (i = list; i; i = i->next_in_room)
    if (ch != i) {
      /* hide npcs whose description starts with a '.' from non-holylighted people - Idea from Elaseth of TBA */
      if (!IS_NPC(ch) && !PRF_FLAGGED(ch, PRF_HOLYLIGHT) &&
             IS_NPC(i) && i->player.long_descr && *i->player.long_descr == '.')
        continue;
      send_to_char(ch, "%s", CCYEL(ch, C_NRM));
      if (CAN_SEE(ch, i))
        list_one_char(i, ch);
      else if (IS_DARK(IN_ROOM(ch)) && !CAN_SEE_IN_DARK(ch, IN_ROOM(ch)) &&
           AFF_FLAGGED(i, AFF_INFRAVISION))
        send_to_char(ch, "You see a pair of glowing red eyes looking your way.\r\n");
      send_to_char(ch, "%s", CCNRM(ch, C_NRM));
    }
}

static void do_auto_exits(struct char_data *ch)
{
  int door, slen = 0;

  send_to_char(ch, "%s[ Exits: ", CCCYN(ch, C_NRM));

  for (door = 0; door < DIR_COUNT; door++) {
    if (!EXIT(ch, door) || EXIT(ch, door)->to_room == NOWHERE)
      continue;
    if (EXIT_FLAGGED(EXIT(ch, door), EX_CLOSED) && !CONFIG_DISP_CLOSED_DOORS)
      continue;
    if (EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN) && !PRF_FLAGGED(ch, PRF_HOLYLIGHT))
      continue;
    if (EXIT_FLAGGED(EXIT(ch, door), EX_CLOSED))
      send_to_char(ch, "%s(%s)%s ", EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN) ? CCWHT(ch, C_NRM) : CCRED(ch, C_NRM), autoexits[door], CCCYN(ch, C_NRM));
    else if (EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN))
      send_to_char(ch, "%s%s%s ", CCWHT(ch, C_NRM), autoexits[door], CCCYN(ch, C_NRM));
    else
      send_to_char(ch, "\t(%s\t) ", autoexits[door]);
    slen++;
  }

  send_to_char(ch, "%s]%s\r\n", slen ? "" : "None!", CCNRM(ch, C_NRM));
}

ACMD(do_exits)
{
  int door, len = 0;

  if (AFF_FLAGGED(ch, AFF_BLIND) && GET_LEVEL(ch) < LVL_IMMORT)
  {
    send_to_char(ch, "You can't see a damned thing, you're blind!\r\n");
    return;
  }

  send_to_char(ch, "Obvious exits:\r\n");

  for (door = 0; door < DIR_COUNT; door++)
  {
    if (!EXIT(ch, door) || EXIT(ch, door)->to_room == NOWHERE)
      continue;
    if (EXIT_FLAGGED(EXIT(ch, door), EX_CLOSED) && !CONFIG_DISP_CLOSED_DOORS)
      continue;
    if (EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN) && !PRF_FLAGGED(ch, PRF_HOLYLIGHT))
      continue;

    len++;

    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_SHOWVNUMS) && !EXIT_FLAGGED(EXIT(ch, door), EX_CLOSED))
    {
      send_to_char(ch, "%-5s -[%5d]%s %s\r\n", dirs[door], GET_ROOM_VNUM(EXIT(ch, door)->to_room),
        EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN) ? "[HIDDEN]" : "", world[EXIT(ch, door)->to_room].name);
    }
    else if (CONFIG_DISP_CLOSED_DOORS && EXIT_FLAGGED(EXIT(ch, door), EX_CLOSED))
    {
      /*But we tell them the door is closed */
      send_to_char(ch, "%-5s - The %s is closed%s\r\n", dirs[door],
        (EXIT(ch, door)->keyword) ? fname(EXIT(ch, door)->keyword) : "opening",
        EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN) ? " and hidden." : ".");
    }
    else
    {
      send_to_char(ch, "%-5s - %s\r\n", dirs[door], IS_DARK(EXIT(ch, door)->to_room) &&
        !CAN_SEE_IN_DARK(ch, EXIT(ch, door)->to_room) ? "Too dark to tell." : world[EXIT(ch, door)->to_room].name);
    }
  }
    if (!len)
      send_to_char(ch, " None.\r\n");
}

void look_at_room(struct char_data *ch, int ignore_brief)
{
  trig_data * t;
  struct room_data *rm = &world[IN_ROOM(ch)];
  struct char_data *tch;
  room_vnum target_room;

  target_room = IN_ROOM(ch);

  if (!ch->desc)
    return;

  if (IS_DARK(IN_ROOM(ch)) && !CAN_SEE_IN_DARK(ch, IN_ROOM(ch))){
    send_to_char(ch, "It is pitch black...\r\n");
    /* Faerie fire shows its target even here. */
    for (tch = rm->people; tch; tch = tch->next_in_room)
      if (tch != ch && AFF_FLAGGED(tch, AFF_OUTLINED) && CAN_SEE(ch, tch))
        list_one_char(tch, ch);
    return;
  }
  else if (AFF_FLAGGED(ch, AFF_BLIND) && GET_LEVEL(ch) < LVL_IMMORT) {
    send_to_char(ch, "You see nothing but infinite darkness...\r\n");
    return;
  }

  send_to_char(ch, "%s", CCYEL(ch, C_NRM));
  if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_SHOWVNUMS)) {
    char buf[MAX_STRING_LENGTH];

    sprintbitarray(ROOM_FLAGS(IN_ROOM(ch)), room_bits, RF_ARRAY_MAX, buf);
    send_to_char(ch, "[%5d] ", GET_ROOM_VNUM(IN_ROOM(ch)));
    send_to_char(ch, "%s[ %s][ %s ]", world[IN_ROOM(ch)].name, buf, sector_types[world[IN_ROOM(ch)].sector_type]);

    /* Triggers, not merely a script: a room can hold one for its variables
     * alone, and a bare [T] reads as a room with triggers it will not
     * name. */
    if (SCRIPT(rm) && TRIGGERS(SCRIPT(rm))) {
      send_to_char(ch, "[T");
      for (t = TRIGGERS(SCRIPT(rm)); t; t = t->next)
        send_to_char(ch, " %d", GET_TRIG_VNUM(t));
      send_to_char(ch, "]");
    }
  }
  else
    send_to_char(ch, "%s", world[IN_ROOM(ch)].name);

  send_to_char(ch, "%s\r\n", CCNRM(ch, C_NRM));

  if ((!IS_NPC(ch) && !PRF_FLAGGED(ch, PRF_BRIEF)) || ignore_brief ||
    ROOM_FLAGGED(IN_ROOM(ch), ROOM_DEATH)) {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTOMAP) && can_see_map(ch))
      str_and_map(world[target_room].description, ch, target_room);
    else
       send_to_char(ch, "%s", world[IN_ROOM(ch)].description);
  }


  /*autoexits */
  if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTOEXIT))
    do_auto_exits(ch);

  /*now list characters &objects */
  list_obj_to_char(world[IN_ROOM(ch)].contents, ch, SHOW_OBJ_LONG, FALSE);
  list_char_to_char(world[IN_ROOM(ch)].people, ch);
}

static void look_in_direction(struct char_data *ch, int dir)
{
  if (dir >= 0 && dir < DIR_COUNT && EXIT(ch, dir)) {
    if (EXIT(ch, dir)->general_description)
      send_to_char(ch, "%s", EXIT(ch, dir)->general_description);
    else
      send_to_char(ch, "You see nothing special.\r\n");

    if (EXIT_FLAGGED(EXIT(ch, dir), EX_CLOSED) && EXIT(ch, dir)->keyword)
      send_to_char(ch, "The %s is closed.\r\n", fname(EXIT(ch, dir)->keyword));
    else if (EXIT_FLAGGED(EXIT(ch, dir), EX_ISDOOR) && EXIT(ch, dir)->keyword)
      send_to_char(ch, "The %s is open.\r\n", fname(EXIT(ch, dir)->keyword));
  } else
    send_to_char(ch, "Nothing special there...\r\n");
}

static void look_in_obj(struct char_data *ch, char *arg)
{
  struct obj_data *obj = NULL;
  struct char_data *dummy = NULL;
  int amt, bits;

  if (!*arg)
    send_to_char(ch, "Look in what?\r\n");
  else if (!(bits = generic_find(arg, FIND_OBJ_INV | FIND_OBJ_ROOM |
                 FIND_OBJ_EQUIP, ch, &dummy, &obj))) {
    send_to_char(ch, "There doesn't seem to be %s %s here.\r\n", AN(skip_number(arg)), skip_number(arg));
  } else if ((GET_OBJ_TYPE(obj) != ITEM_DRINKCON) &&
         (GET_OBJ_TYPE(obj) != ITEM_FOUNTAIN) &&
         (GET_OBJ_TYPE(obj) != ITEM_CONTAINER))
    send_to_char(ch, "There's nothing inside that!\r\n");
  else {
    if (GET_OBJ_TYPE(obj) == ITEM_CONTAINER) {
      if (OBJVAL_FLAGGED(obj, CONT_CLOSED) && (GET_LEVEL(ch) < LVL_IMMORT || !PRF_FLAGGED(ch, PRF_NOHASSLE)))
        send_to_char(ch, "It is closed.\r\n");
      else {
        send_to_char(ch, "%s", fname(obj->name));
        switch (bits) {
        case FIND_OBJ_INV:
          send_to_char(ch, " (carried): \r\n");
          break;
        case FIND_OBJ_ROOM:
          send_to_char(ch, " (here): \r\n");
          break;
        case FIND_OBJ_EQUIP:
          send_to_char(ch, " (used): \r\n");
          break;
        }

        list_obj_to_char(obj->contains, ch, SHOW_OBJ_SHORT, TRUE);
      }
    } else {        /* item must be a fountain or drink container */
      if ((GET_OBJ_VAL(obj, 1) == 0) && (GET_OBJ_VAL(obj, 0) != -1))
        send_to_char(ch, "It is empty.\r\n");
      else {
        if (GET_OBJ_VAL(obj, 0) < 0)
        {
          char buf2[MAX_STRING_LENGTH];
          sprinttype(GET_OBJ_VAL(obj, 2), color_liquid, buf2, sizeof(buf2));
          send_to_char(ch, "It's full of a %s liquid.\r\n", buf2);
        }
        else if (GET_OBJ_VAL(obj,1)>GET_OBJ_VAL(obj,0))
          send_to_char(ch, "Its contents seem somewhat murky.\r\n"); /* BUG */
        else
        {
          char buf2[MAX_STRING_LENGTH];

          /* Capacity divides here, and nothing has established that it is
           * not zero.  oedit's drink-container arm takes any integer for
           * the capacity and the contents both, and check_object() only
           * compares the two when the capacity is already above zero -- so
           * it never establishes the thing this line needs.  A capacity of
           * 0 with NEGATIVE contents is SIGFPE and the MUD is gone -- the
           * guards above catch contents of 0, a negative capacity, and
           * contents above the capacity, so negative contents is the shape
           * that gets through.  Object #335, the marble fountain, is
           * 0 -1 0 0 and ships in a room zone 3 resets it into.
           *
           * fullness[] holds four entries and ends in "", not the "\n"
           * sentinel the string tables use.  Clamp nonpositive contents
           * before calculating fullness, and widen the multiplication to
           * avoid signed int overflow.  The guard above ensures contents
           * do not exceed capacity, so the quotient fits in amt (0..3). */
          if (GET_OBJ_VAL(obj, 0) <= 0 || GET_OBJ_VAL(obj, 1) <= 0)
            amt = 0;
          else
            amt = (GET_OBJ_VAL(obj, 1) * 3LL) / GET_OBJ_VAL(obj, 0);

          if (amt < 0)
            amt = 0;
          else if (amt > 3)
            amt = 3;

          sprinttype(GET_OBJ_VAL(obj, 2), color_liquid, buf2, sizeof(buf2));
          send_to_char(ch, "It's %sfull of a %s liquid.\r\n", fullness[amt], buf2);
        }
      }
    }
  }
}

char *find_exdesc(char *word, struct extra_descr_data *list)
{
  struct extra_descr_data *i;

  for (i = list; i; i = i->next)
    if (*i->keyword == '.' ? isname(word, i->keyword + 1) : isname(word, i->keyword))
      return (i->description);

  return (NULL);
}

/* Given the argument "look at <target>", figure out what object or char
 * matches the target.  First, see if there is another char in the room with
 * the name.  Then check local objs for exdescs. Thanks to Angus Mezick for
 * the suggested fix to this problem. */
static void look_at_target(struct char_data *ch, char *arg)
{
  int bits, found = FALSE, j, fnum, i = 0;
  struct char_data *found_char = NULL;
  struct obj_data *obj, *found_obj = NULL;
  char *desc;
  /* A last.<name> lookup cannot stop at the match it wants -- it only knows
   * which one that was once the lists run out -- so it holds the description
   * instead of printing on sight.  Room descriptions page, the rest do not.
   * The description it keeps is the found object's own; if nothing answered to
   * the name as an object, it is the last match anywhere.  Taking any last
   * match would let one object's description be shown for another, since this
   * count and generic_find()'s are walked separately. */
  char *last_desc = NULL;
  int last_paged = FALSE;

  if (!ch->desc)
    return;

  if (!*arg) {
    send_to_char(ch, "Look at what?\r\n");
    return;
  }

  bits = generic_find(arg, FIND_OBJ_INV | FIND_OBJ_ROOM | FIND_OBJ_EQUIP |
              FIND_CHAR_ROOM, ch, &found_char, &found_obj);

  /* Is the target a character? */
  if (found_char != NULL) {
    look_at_char(found_char, ch);
    if (ch != found_char) {
      if (CAN_SEE(found_char, ch))
    act("$n looks at you.", TRUE, ch, 0, found_char, TO_VICT);
      act("$n looks at $N.", TRUE, ch, 0, found_char, TO_NOTVICT);
    }
    return;
  }

  /* Strip off "number." from 2.foo and friends. */
  if (!(fnum = get_number(&arg))) {
    send_to_char(ch, "Look at what?\r\n");
    return;
  }

  /* Does the argument match an extra desc in the room? */
  if ((desc = find_exdesc(arg, world[IN_ROOM(ch)].ex_description)) != NULL) {
    if (fnum == FIND_INDEX_LAST) {
      if (found_obj == NULL) {
	last_desc = desc;
	last_paged = TRUE;
      }
    } else if (++i == fnum) {
      page_string(ch->desc, desc, FALSE);
      return;
    }
  }

  /* Does the argument match an extra desc in the char's equipment? */
  for (j = 0; j < NUM_WEARS && !found; j++)
    if (GET_EQ(ch, j) && CAN_SEE_OBJ(ch, GET_EQ(ch, j)))
      if ((desc = find_exdesc(arg, GET_EQ(ch, j)->ex_description)) != NULL) {
	if (fnum == FIND_INDEX_LAST) {
	  if (found_obj == NULL || GET_EQ(ch, j) == found_obj) {
	    last_desc = desc;
	    last_paged = FALSE;
	  }
	} else if (++i == fnum) {
	  send_to_char(ch, "%s", desc);
	  found = TRUE;
	}
      }

  /* Does the argument match an extra desc in the char's inventory? */
  for (obj = ch->carrying; obj && !found; obj = obj->next_content) {
    if (CAN_SEE_OBJ(ch, obj))
      if ((desc = find_exdesc(arg, obj->ex_description)) != NULL) {
	if (fnum == FIND_INDEX_LAST) {
	  if (found_obj == NULL || obj == found_obj) {
	    last_desc = desc;
	    last_paged = FALSE;
	  }
	} else if (++i == fnum) {
	  send_to_char(ch, "%s", desc);
	  found = TRUE;
	}
      }
  }

  /* Does the argument match an extra desc of an object in the room? */
  for (obj = world[IN_ROOM(ch)].contents; obj && !found; obj = obj->next_content)
    if (CAN_SEE_OBJ(ch, obj))
      if ((desc = find_exdesc(arg, obj->ex_description)) != NULL) {
	if (fnum == FIND_INDEX_LAST) {
	  if (found_obj == NULL || obj == found_obj) {
	    last_desc = desc;
	    last_paged = FALSE;
	  }
	} else if (++i == fnum) {
	  send_to_char(ch, "%s", desc);
	  found = TRUE;
	}
      }

  /* last.<name> ran every list to the end; whatever it settled on is the one.
   * Nothing settles when the object it found has no description of its own,
   * and it falls through to that object below.  A room description still pages
   * and returns, as it does above. */
  if (last_desc) {
    if (last_paged) {
      page_string(ch->desc, last_desc, FALSE);
      return;
    }
    send_to_char(ch, "%s", last_desc);
    found = TRUE;
  }

  /* If an object was found back in generic_find */
  if (bits) {
    if (!found)
      show_obj_to_char(found_obj, ch, SHOW_OBJ_ACTION);
    else {
      show_obj_modifiers(found_obj, ch);
      send_to_char(ch, "\r\n");
    }
  } else if (!found)
    send_to_char(ch, "You do not see that here.\r\n");
}

ACMD(do_look)
{
  int look_type;
  int found = 0;
  char tempsave[MAX_INPUT_LENGTH];

  if (!ch->desc)
    return;

  if (GET_POS(ch) < POS_SLEEPING)
    send_to_char(ch, "You can't see anything but stars!\r\n");
  else if (AFF_FLAGGED(ch, AFF_BLIND) && GET_LEVEL(ch) < LVL_IMMORT)
    send_to_char(ch, "You can't see a damned thing, you're blind!\r\n");
  else if (IS_DARK(IN_ROOM(ch)) && !CAN_SEE_IN_DARK(ch, IN_ROOM(ch))) {
    send_to_char(ch, "It is pitch black...\r\n");
    list_char_to_char(world[IN_ROOM(ch)].people, ch);    /* glowing red eyes */
  } else {
    char arg[MAX_INPUT_LENGTH], arg2[MAX_INPUT_LENGTH];

    half_chop(argument, arg, arg2);

    if (subcmd == SCMD_READ) {
      if (!*arg)
    send_to_char(ch, "Read what?\r\n");
      else
    look_at_target(ch, strcpy(tempsave, arg));
      return;
    }
    if (!*arg)            /* "look" alone, without an argument at all */
      look_at_room(ch, 1);
    else if (is_abbrev(arg, "in"))
      look_in_obj(ch, arg2);
    /* did the char type 'look <direction>?' */
    else if ((look_type = search_block(arg, dirs, FALSE)) >= 0)
      look_in_direction(ch, look_type);
    else if (is_abbrev(arg, "at"))
      look_at_target(ch, strcpy(tempsave, arg2));
    else if (is_abbrev(arg, "around")) {
      struct extra_descr_data *i;

      for (i = world[IN_ROOM(ch)].ex_description; i; i = i->next) {
        if (*i->keyword != '.') {
          send_to_char(ch, "%s%s:\r\n%s",
          (found ? "\r\n" : ""), i->keyword, i->description);
          found = 1;
        }
      }
      if (!found)
         send_to_char(ch, "You couldn't find anything noticeable.\r\n");
    } else
      look_at_target(ch, strcpy(tempsave, arg));
  }
}

ACMD(do_examine)
{
  struct char_data *tmp_char;
  struct obj_data *tmp_object;
  char tempsave[MAX_INPUT_LENGTH], arg[MAX_INPUT_LENGTH];

  one_argument(argument, arg);

  if (!*arg) {
    send_to_char(ch, "Examine what?\r\n");
    return;
  }

  /* look_at_target() eats the number. */
  look_at_target(ch, strcpy(tempsave, arg));    /* strcpy: OK */

  generic_find(arg, FIND_OBJ_INV | FIND_OBJ_ROOM | FIND_CHAR_ROOM |
              FIND_OBJ_EQUIP, ch, &tmp_char, &tmp_object);

  if (tmp_object) {
    if ((GET_OBJ_TYPE(tmp_object) == ITEM_DRINKCON) ||
    (GET_OBJ_TYPE(tmp_object) == ITEM_FOUNTAIN) ||
    (GET_OBJ_TYPE(tmp_object) == ITEM_CONTAINER)) {
      send_to_char(ch, "When you look inside, you see:\r\n");
      look_in_obj(ch, arg);
    }
  }
}

ACMD(do_gold)
{
  if (GET_GOLD(ch) == 0)
    send_to_char(ch, "You're broke!\r\n");
  else if (GET_GOLD(ch) == 1)
    send_to_char(ch, "You have one miserable little gold coin.\r\n");
  else
    send_to_char(ch, "You have %d gold coins.\r\n", GET_GOLD(ch));
}

/* The score screen */
#define SCORE_WIDTH   78  /* Columns it may use. */
#define SCORE_INDENT  16  /* Where the text behind a label starts. */
#define SCORE_BAR     30  /* Characters inside a bar. */

/* The length of a color code at s, or 0 if there is none. */
static int color_code_length(const char *s)
{
  const char *end = NULL;

  if (*s == '\x1B')
    end = strchr(s, 'm');
  else if (*s == '\t' && s[1] == '[')
    end = strchr(s, ']');
  else if (*s == '\t' && s[1])
    end = s + 1;
  return end ? (int) (end - s) + 1 : 0;
}

/** Show a label of the score screen with text behind it. Text that is too long
 * goes on in the next line, below where it started.
 * @param label What to call it, or "" to go on with the label above. */
void score_line(struct char_data *ch, const char *label, const char *format, ...)
{
  char text[MAX_STRING_LENGTH / 4], out[MAX_STRING_LENGTH / 2];
  const char *s, *word;
  size_t len;
  int column = SCORE_INDENT, width, code;
  va_list args;

  va_start(args, format);
  vsnprintf(text, sizeof(text), format, args);
  va_end(args);

  len = snprintf(out, sizeof(out), "  %-*s", SCORE_INDENT - 2, label);
  for (s = text; *s; s = word) {
    /* A word, with the spaces in front of it. */
    for (word = s, width = 0; *word == ' '; word++)
      width++;
    while (*word && *word != ' ')
      if ((code = color_code_length(word)))
        word += code;
      else {
        word++;
        width++;
      }
    if (column + width > SCORE_WIDTH && column > SCORE_INDENT) {
      for (; *s == ' '; s++)
        width--;
      len += snprintf(out + len, sizeof(out) - len, "\r\n%*s", SCORE_INDENT, "");
      column = SCORE_INDENT;
    }
    if (len + (word - s) + SCORE_INDENT + 8 >= sizeof(out))
      break;
    memcpy(out + len, s, word - s);
    len += word - s;
    out[len] = '\0';
    column += width;
  }
  send_to_char(ch, "%s%s\r\n", out, QNRM);
}

/** Show on the score screen when a power can be used again. */
void score_ready(struct char_data *ch, const char *label, int seconds)
{
  if (seconds > 0)
    score_line(ch, label, "Ready in %d second%s", seconds, seconds == 1 ? "" : "s");
  else
    score_line(ch, label, "%sReady", QGRN);
}

static void score_heading(struct char_data *ch, const char *title)
{
  char line[SCORE_WIDTH + 1];
  int len = SCORE_WIDTH - strlen(title) - 1;

  memset(line, '-', len);
  line[len] = '\0';
  send_to_char(ch, "\r\n%s%s%s %s\r\n", QCYN, title, QNRM, line);
}

/* Two labels with short values in one line. */
static void score_pair(struct char_data *ch, const char *label, const char *color,
  const char *value, const char *label2, const char *value2)
{
  send_to_char(ch, "  %-14s%s%-22s%s  %-16s%s%s%s\r\n", label, color, value, QNRM,
    label2, QBWHT, value2, QNRM);
}

/* The part of a bar that is full. It looks empty or full only if it is. */
static int bar_fill(int now, int most)
{
  if (now <= 0 || most <= 0)
    return 0;
  if (now >= most)
    return SCORE_BAR;
  return MAX(1, (int) ((long long) now * SCORE_BAR / most));
}

static void score_bar(struct char_data *ch, const char *label, const char *color, int now, int most)
{
  static const char full[] = "##############################", empty[] = "------------------------------";
  int fill = bar_fill(now, most);

  send_to_char(ch, "  %-14s[%s%.*s%s%.*s]", label, color, fill, full, QNRM, SCORE_BAR - fill, empty);
}

static void score_points(struct char_data *ch, const char *label, const char *color, int now, int most)
{
  score_bar(ch, label, color, now, most);
  send_to_char(ch, "  %s%4d%s / %d\r\n", color, now, QNRM, most);
}

/* Write a number with commas into buf. */
static const char *with_commas(int number, char *buf, size_t size)
{
  char digits[16];
  size_t len = 0;
  int i, count = snprintf(digits, sizeof(digits), "%u", number < 0 ? 0U - number : (unsigned) number);

  *buf = '\0';
  if (number < 0)
    len = snprintf(buf, size, "-");
  for (i = 0; i < count && len + 2 < size; i++)
    len += snprintf(buf + len, size - len, "%c%s", digits[i],
      (count - i) % 3 == 1 && i < count - 1 ? "," : "");
  return buf;
}

/* Add to a list with commas between its entries. */
static void list_add(char *list, size_t size, const char *format, ...) __attribute__ ((format (printf, 3, 4)));
static void list_add(char *list, size_t size, const char *format, ...)
{
  size_t len = strlen(list);
  va_list args;

  if (len)
    len += snprintf(list + len, size - len, ", ");
  if (len >= size)
    return;
  va_start(args, format);
  vsnprintf(list + len, size - len, format, args);
  va_end(args);
}

/* What to call a bonus from a spell, behind its number. */
static const char *affect_bonus_name(int location)
{
  switch (location) {
  case APPLY_AGE:           return "years of age";
  case APPLY_CHAR_WEIGHT:   return "weight";
  case APPLY_CHAR_HEIGHT:   return "height";
  case APPLY_MANA:          return "mana";
  case APPLY_HIT:           return "hit points";
  case APPLY_MOVE:          return "movement";
  case APPLY_HITROLL:       return "to hit";
  case APPLY_DAMROLL:       return "damage";
  case APPLY_SAVING_FORT:   return "Fortitude";
  case APPLY_SAVING_REFLEX: return "Reflex";
  case APPLY_SAVING_WILL:   return "Will";
  case APPLY_STR:
  case APPLY_DEX:
  case APPLY_INT:
  case APPLY_WIS:
  case APPLY_CON:
  case APPLY_CHA:           return score_name(location);
  }
  return location >= FIRST_BONUS_APPLY && location < NUM_APPLIES ?
    bonus_info[location - FIRST_BONUS_APPLY].name : NULL;
}

/* Whether two affects are parts of the same spell. Scripts share one number for all
 * that they do, so those also have to end together. */
static bool same_spell(const struct affected_type *a, const struct affected_type *b)
{
  return a->spell == b->spell && (a->spell != SPELL_DG_AFFECT || a->duration == b->duration);
}

/* What the spell that af belongs to changes, for score. */
static void describe_affect(struct char_data *ch, struct affected_type *af, char *buf, size_t size)
{
  struct affected_type *part;
  const char *name;
  int saves[3] = { 0, 0, 0 }, i;
  bool one_bonus;

  *buf = '\0';
  for (part = af; part; part = part->next)
    if (same_spell(part, af) && part->location >= APPLY_SAVING_FORT && part->location <= APPLY_SAVING_WILL)
      saves[part->location - APPLY_SAVING_FORT] += part->modifier;
  one_bonus = saves[0] && saves[0] == saves[1] && saves[0] == saves[2];

  for (part = af; part; part = part->next) {
    if (!same_spell(part, af) || !part->modifier)
      continue;
    if (part->location == APPLY_AC) {
      /* Ten armor points are one armor class. */
      if (part->modifier % 10)
        list_add(buf, size, "%+d armor points", part->modifier);
      else
        list_add(buf, size, "%+d armor class", part->modifier / 10);
    } else if (one_bonus && part->location >= APPLY_SAVING_FORT && part->location <= APPLY_SAVING_WILL)
      continue;
    else if ((name = affect_bonus_name(part->location)))
      list_add(buf, size, "%+d%s %s", part->modifier, apply_unit(part->location), name);
  }
  if (one_bonus)
    list_add(buf, size, "%+d to saving throws", saves[0]);

  if (is_rune(af->spell) && !GET_EQ(ch, WEAR_SHIELD))
    list_add(buf, size, "needs a shield to work");
  else if (af == shield_affect(ch)) {
    if (af->spell == SPELL_MIRROR_IMAGE)
      list_add(buf, size, "%d image%s left", af->modifier, af->modifier == 1 ? "" : "s");
    else
      list_add(buf, size, "absorbs %d more damage", af->modifier);
  }

  /* The list of affects counts down to 0, and ends one hour after that. */
  if (af->duration >= 0) {
    i = af->duration + 1;
    list_add(buf, size, "%d hour%s left", i, i == 1 ? "" : "s");
  }
}

static void score_spells(struct char_data *ch)
{
  struct affected_type *af, *before;
  char buf[MAX_STRING_LENGTH / 8], name[64];
  bool found = FALSE;

  for (af = ch->affected; af; af = af->next) {
    /* Someone who tries to sneak is not told whether it worked. */
    if (af->spell == SKILL_SNEAK)
      continue;
    for (before = ch->affected; before != af && !same_spell(before, af); before = before->next)
      ;
    if (before != af)
      continue;
    describe_affect(ch, af, buf, sizeof(buf));
    strlcpy(name, af->spell == SPELL_DG_AFFECT ? "other magic" : skill_name(af->spell), sizeof(name));
    score_line(ch, found ? "" : "Spells", "%s%s%s", CAP(name), *buf ? ": " : "", buf);
    found = TRUE;
  }
}

/* Whether a flag is on ch without a spell that score already lists. */
static bool flag_without_spell(struct char_data *ch, int flag)
{
  struct affected_type *af;

  if (!AFF_FLAGGED(ch, flag))
    return FALSE;
  for (af = ch->affected; af; af = af->next)
    if (IS_SET_AR(af->bitvector, flag))
      return FALSE;
  return TRUE;
}

static void score_condition(struct char_data *ch)
{
  char buf[MAX_STRING_LENGTH / 8] = "";
  const char *bad = QBRED, *nrm = QNRM;

  switch (GET_POS(ch)) {
  case POS_DEAD:
    list_add(buf, sizeof(buf), "%sDead%s", bad, nrm);
    break;
  case POS_MORTALLYW:
    list_add(buf, sizeof(buf), "%sMortally wounded, and in need of help%s", bad, nrm);
    break;
  case POS_INCAP:
    list_add(buf, sizeof(buf), "%sIncapacitated, and slowly fading away%s", bad, nrm);
    break;
  case POS_STUNNED:
    list_add(buf, sizeof(buf), "%sStunned, and unable to move%s", bad, nrm);
    break;
  case POS_SLEEPING:
    list_add(buf, sizeof(buf), "Sleeping");
    break;
  case POS_RESTING:
    list_add(buf, sizeof(buf), "%s", IS_MEDITATING(ch) ? "Meditating" : "Resting");
    break;
  case POS_SITTING:
    if (SITTING(ch))
      list_add(buf, sizeof(buf), "Sitting upon %s", SITTING(ch)->short_description);
    else
      list_add(buf, sizeof(buf), "Sitting");
    break;
  case POS_FIGHTING:
    list_add(buf, sizeof(buf), "Fighting %s", FIGHTING(ch) ? PERS(FIGHTING(ch), ch) : "thin air");
    break;
  case POS_STANDING:
    list_add(buf, sizeof(buf), "Standing");
    break;
  default:
    list_add(buf, sizeof(buf), "Floating");
    break;
  }

  if (GET_COND(ch, HUNGER) == 0)
    list_add(buf, sizeof(buf), "%shungry%s", bad, nrm);
  if (GET_COND(ch, THIRST) == 0)
    list_add(buf, sizeof(buf), "%sthirsty%s", bad, nrm);
  if (GET_COND(ch, DRUNK) > 10)
    list_add(buf, sizeof(buf), "%sdrunk%s", bad, nrm);
  if (AFF_FLAGGED(ch, AFF_POISON))
    list_add(buf, sizeof(buf), "%spoisoned (%s)%s", bad, poison_level_name(poison_level(ch)), nrm);
  if (AFF_FLAGGED(ch, AFF_BLIND) && GET_LEVEL(ch) < LVL_IMMORT)
    list_add(buf, sizeof(buf), "%sblind%s", bad, nrm);
  if (AFF_FLAGGED(ch, AFF_CHARM))
    list_add(buf, sizeof(buf), "%scharmed%s", bad, nrm);
  if (AFF_FLAGGED(ch, AFF_OUTLINED))
    list_add(buf, sizeof(buf), "%soutlined by pale light, so anyone can see you%s", bad, nrm);
  if (weakened_by_daylight(ch))
    list_add(buf, sizeof(buf), "%sdaylight weakens your attacks and saving throws%s", bad, nrm);
  if (ch->char_specials.regen_rounds)
    list_add(buf, sizeof(buf), "wounds closing by themselves");
  if (flag_without_spell(ch, AFF_INVISIBLE))
    list_add(buf, sizeof(buf), "invisible");
  if (flag_without_spell(ch, AFF_SANCTUARY))
    list_add(buf, sizeof(buf), "protected by sanctuary");
  if (flag_without_spell(ch, AFF_DETECT_INVIS))
    list_add(buf, sizeof(buf), "sees invisible things");
  if (flag_without_spell(ch, AFF_INFRAVISION))
    list_add(buf, sizeof(buf), "sees in the dark");
  if (PRF_FLAGGED(ch, PRF_SUMMONABLE))
    list_add(buf, sizeof(buf), "other players can summon you");

  score_line(ch, "Condition", "%s", buf);
}

static void score_resistances(struct char_data *ch)
{
  char buf[MAX_INPUT_LENGTH] = "", weak[MAX_INPUT_LENGTH] = "";
  int i, percent;

  for (i = DAMAGE_NONE + 1; i < NUM_DAMAGE_TYPES; i++)
    if ((percent = damage_resistance(ch, i)))
      list_add(percent > 0 ? buf : weak, sizeof(buf), "%d%% %s %s damage", abs(percent),
        percent > 0 ? "less" : "more", i == DAMAGE_DEATH ? "death magic" : damage_types[i]);
  if (*buf)
    score_line(ch, "Resistances", "%s", CAP(buf));
  if (*weak)
    score_line(ch, "Weaknesses", "%s", CAP(weak));
}

static void score_items(struct char_data *ch)
{
  char buf[MAX_STRING_LENGTH / 8] = "";
  struct obj_data *obj;
  const char *label = "From items", *name, *end;
  int i, j;

  for (i = FIRST_BONUS_APPLY; i < NUM_APPLIES; i++) {
    /* Resistances have their own line. */
    if ((i >= APPLY_RESIST_FIRE && i <= APPLY_RESIST_POISON) || !apply_bonus(ch, i))
      continue;
    /* "Regen" will do here, so that both kinds fit in one line. */
    name = bonus_info[i - FIRST_BONUS_APPLY].name;
    end = strstr(name, "eneration");
    list_add(buf, sizeof(buf), "%.*s %+d%s%s", (int) (end ? end - name : strlen(name)), name,
      apply_bonus(ch, i), apply_unit(i),
      apply_bonus(ch, i) == bonus_info[i - FIRST_BONUS_APPLY].limit ? " (the most)" : "");
  }
  if (*buf) {
    score_line(ch, label, "%s", CAP(buf));
    label = "";
  }

  for (i = 0; i < NUM_WEARS; i++)
    for (j = 0; (obj = GET_EQ(ch, i)) && j < NUM_ABILITIES; j++)
      if (item_has_ability(obj, j)) {
        strlcpy(buf, obj->short_description, sizeof(buf));
        score_line(ch, label, "%s%s: %s", CAP(buf), QNRM, ability_info[j].text);
        label = "";
      }
}

static void score_progress(struct char_data *ch)
{
  struct time_info_data playing = *real_time_passed((time(0) - ch->player.time.logon) +
    ch->player.time.played, 0);
  qst_rnum rnum;
  char buf[64], buf2[64];

  snprintf(buf2, sizeof(buf2), "%d", GET_QUESTPOINTS(ch));
  score_pair(ch, "Gold", QYEL, with_commas(GET_GOLD(ch), buf, sizeof(buf)), "Quest points", buf2);
  snprintf(buf2, sizeof(buf2), "%d day%s, %d hour%s", playing.day, playing.day == 1 ? "" : "s",
    playing.hours, playing.hours == 1 ? "" : "s");
  score_pair(ch, "Experience", QBWHT, with_commas(GET_EXP(ch), buf, sizeof(buf)), "Time played", buf2);

  if (GET_QUEST(ch) == NOTHING) {
    score_line(ch, "Quests", "%d done, none in progress", GET_NUM_QUESTS(ch));
    return;
  }

  /* GET_QUEST() holding something is not the same as it still resolving.
   * delete_quest() does not clear the vnum from the players who are on
   * that quest, so this has to survive real_quest() answering NOTHING
   * rather than read aquest_table[NOTHING].  Every other reader of
   * GET_QUEST() already tests this -- quest_progress(), quest_quit() and
   * autoquest_trigger_check() all do.  Saying so rather than clearing it
   * here: the quest commands clear the stale vnum the next time one of
   * them is used, and score reports state, it does not repair it. */
  rnum = real_quest(GET_QUEST(ch));
  *buf = '\0';
  if (PRF_FLAGGED(ch, PRF_SHOWVNUMS))
    snprintf(buf, sizeof(buf), " [%d]", GET_QUEST(ch));
  if (rnum == NOTHING)
    score_line(ch, "Quests", "%d done, and your current one no longer exists%s", GET_NUM_QUESTS(ch), buf);
  else
    score_line(ch, "Quests", "%d done, now on: %s%s%s", GET_NUM_QUESTS(ch), QST_NAME(rnum), QNRM, buf);
}

static void score_immortal(struct char_data *ch)
{
  char buf[MAX_INPUT_LENGTH];

  score_heading(ch, "Immortal");
  score_line(ch, "Poofin", "%s %s", GET_NAME(ch), POOFIN(ch) ? POOFIN(ch) : "appears with an ear-splitting bang.");
  score_line(ch, "Poofout", "%s %s", GET_NAME(ch), POOFOUT(ch) ? POOFOUT(ch) : "disappears in a puff of smoke.");
  if (GET_LEVEL(ch) >= LVL_BUILDER) {
    sprint_olc_access(ch, buf, sizeof(buf));
    score_line(ch, "OLC access", "%s", buf);
  }
}

ACMD(do_score)
{
  static const int scores[] = { APPLY_STR, APPLY_DEX, APPLY_CON, APPLY_INT, APPLY_WIS, APPLY_CHA };
  const int now[] = { GET_STR(ch), GET_DEX(ch), GET_CON(ch), GET_INT(ch), GET_WIS(ch), GET_CHA(ch) };
  char buf[MAX_INPUT_LENGTH], buf2[64];
  int i, size, start, needed;

  if (IS_NPC(ch))
    return;

  sprinttype(GET_CLASS(ch), pc_class_types, buf, sizeof(buf));
  send_to_char(ch, "%s%s%s %s%s\r\n", QBWHT, GET_NAME(ch), QNRM, GET_TITLE(ch) ? GET_TITLE(ch) : "", QNRM);
  send_to_char(ch, "Level %s%d%s %s %s, %s (%d), age %d%s\r\n\r\n", QBWHT, GET_LEVEL(ch), QNRM,
    race_name(GET_RACE(ch)), buf, IS_GOOD(ch) ? "good" : IS_EVIL(ch) ? "evil" : "neutral",
    GET_ALIGNMENT(ch), GET_AGE(ch),
    age(ch)->month == 0 && age(ch)->day == 0 ? " (it's your birthday today)" : "");

  show_remort_score(ch);

  score_points(ch, "Hit points", QGRN, GET_HIT(ch), GET_MAX_HIT(ch));
  score_points(ch, "Mana", QBBLU, GET_MANA(ch), GET_MAX_MANA(ch));
  score_points(ch, "Movement", QYEL, GET_MOVE(ch), GET_MAX_MOVE(ch));
  if (GET_LEVEL(ch) < LVL_IMMORT) {
    start = level_exp(GET_CLASS(ch), GET_LEVEL(ch));
    needed = level_exp(GET_CLASS(ch), GET_LEVEL(ch) + 1);
    i = MAX(0, MIN(GET_EXP(ch), needed) - start);
    score_bar(ch, "Experience", QCYN, i, needed - start);
    send_to_char(ch, "  %s%3d%%%s   %s to level %d\r\n", QCYN,
      needed > start ? (int) (100LL * i / (needed - start)) : 100, QNRM,
      with_commas(MAX(0, needed - GET_EXP(ch)), buf, sizeof(buf)), GET_LEVEL(ch) + 1);
  }

  score_heading(ch, "Abilities");
  for (i = 0; i < 6; i++) {
    snprintf(buf, sizeof(buf), "%.3s", score_name(scores[i]));
    send_to_char(ch, "%s%s %s%2d%s %+d", i ? "    " : "  ", CAP(buf), QBWHT, now[i], QNRM, ABILITY_MOD(now[i]));
  }
  send_to_char(ch, "\r\n");
  if ((i = stat_points_left(ch)) > 0)
    send_to_char(ch, "  %sYou have %d stat point%s to use.  Type 'improve'.%s\r\n", QBYEL, i, i == 1 ? "" : "s", QNRM);

  score_heading(ch, "Attack and defense");
  snprintf(buf, sizeof(buf), "%+d", attack_bonus(ch));
  snprintf(buf2, sizeof(buf2), "%d", compute_armor_class(ch));
  score_pair(ch, "Attack bonus", QBWHT, buf, "Armor class", buf2);
  damage_dice(ch, &i, &size);
  snprintf(buf, sizeof(buf), "%dd%d%+d", i, size, damage_bonus(ch));
  snprintf(buf2, sizeof(buf2), "%+d", save_bonus(ch, SAVING_FORT));
  score_pair(ch, "Damage", QBWHT, buf, "Fortitude", buf2);
  snprintf(buf2, sizeof(buf2), "%+d", save_bonus(ch, SAVING_REFLEX));
  score_pair(ch, "Critical hit", QBWHT, char_crit_type(ch)->name, "Reflex", buf2);
  snprintf(buf2, sizeof(buf2), "%+d", save_bonus(ch, SAVING_WILL));
  score_pair(ch, "", "", "", "Will", buf2);
  score_resistances(ch);

  score_heading(ch, "Effects and powers");
  score_spells(ch);
  score_items(ch);
  if (race_breath(ch))
    score_ready(ch, "Breath weapon", breath_wait(ch));
  if (race_has_daylight(ch))
    score_ready(ch, "Daylight", breath_wait(ch));
  if (GET_SKILL(ch, SKILL_SECOND_WIND))
    score_ready(ch, "Second wind", second_wind_wait(ch));
  if (GET_SKILL(ch, SKILL_VANISH))
    score_ready(ch, "Vanish", vanish_wait(ch));
  show_hybrid_score(ch);
  show_darklight_score(ch);
  score_condition(ch);

  score_heading(ch, "Progress");
  score_progress(ch);

  if (GET_LEVEL(ch) >= LVL_IMMORT)
    score_immortal(ch);
}

ACMD(do_inventory)
{
  send_to_char(ch, "You are carrying:\r\n");
  list_obj_to_char(ch->carrying, ch, SHOW_OBJ_SHORT, TRUE);
}

ACMD(do_equipment)
{
  int i, found = 0;

  send_to_char(ch, "You are using:\r\n");
  for (i = 0; i < NUM_WEARS; i++) {
    if (GET_EQ(ch, i)) {
      found = TRUE;
      if (CAN_SEE_OBJ(ch, GET_EQ(ch, i))) {
        send_to_char(ch, "%s", wear_where[i]);
        show_obj_to_char(GET_EQ(ch, i), ch, SHOW_OBJ_SHORT);
      } else {
        send_to_char(ch, "%s", wear_where[i]);
        send_to_char(ch, "Something.\r\n");
      }
    }
  }
  if (!found)
    send_to_char(ch, " Nothing.\r\n");
}

ACMD(do_time)
{
  const char *suf;
  int weekday, day;

  /* day in [1..35] */
  day = time_info.day + 1;

  /* 35 days in a month, 7 days a week */
  weekday = ((35 * time_info.month) + day) % 7;

  send_to_char(ch, "It is %d o'clock %s, on %s.\r\n",
      (time_info.hours % 12 == 0) ? 12 : (time_info.hours % 12),
      time_info.hours >= 12 ? "pm" : "am", weekdays[weekday]);

  /* Peter Ajamian supplied the following as a fix for a bug introduced in the
   * ordinal display that caused 11, 12, and 13 to be incorrectly displayed as
   * 11st, 12nd, and 13rd.  Nate Winters had already submitted a fix, but it
   * hard-coded a limit on ordinal display which I want to avoid. -dak */
  suf = "th";

  if (((day % 100) / 10) != 1) {
    switch (day % 10) {
    case 1:
      suf = "st";
      break;
    case 2:
      suf = "nd";
      break;
    case 3:
      suf = "rd";
      break;
    }
  }
  send_to_char(ch, "The %d%s Day of the %s, Year %d.\r\n",
      day, suf, month_name[time_info.month], time_info.year);
}

ACMD(do_weather)
{
  const char *sky_look[] = {
    "cloudless",
    "cloudy",
    "rainy",
    "lit by flashes of lightning"
  };

  if (OUTSIDE(ch))
    {
    send_to_char(ch, "The sky is %s and %s.\r\n", sky_look[weather_info.sky],
        weather_info.change >= 0 ? "you feel a warm wind from south" :
         "your foot tells you bad weather is due");
    if (GET_LEVEL(ch) >= LVL_GOD)
      send_to_char(ch, "Pressure: %d (change: %d), Sky: %d (%s)\r\n",
                 weather_info.pressure,
                 weather_info.change,
                 weather_info.sky,
                 sky_look[weather_info.sky]);
    }
  else
    send_to_char(ch, "You have no feeling about the weather at all.\r\n");
}

/* puts -'s instead of spaces */
void space_to_minus(char *str)
{
  while ((str = strchr(str, ' ')) != NULL)
    *str = '-';
}

int search_help(const char *argument, int level)
{
  int chk, bot, top, mid, minlen;

   bot = 0;
   /* top_of_helpt is a COUNT -- load_help fills the table with
    * help_table[top_of_helpt++] -- so the last row is top_of_helpt - 1.
    * Every other walk of this table in the tree bounds itself with
    * `< top_of_helpt`; this one seeded an inclusive search at the count
    * itself, so mid could land exactly one element past the end and the
    * strn_cmp below read a keywords pointer out of whatever follows the
    * allocation.
    *
    * It is a hard crash, not a stray read. index_boot callocs the table to
    * exactly rec_count rows, so help_table[top_of_helpt] is not part of the
    * table at all: its keywords field is whatever the allocator keeps past
    * the block (the next chunk's size word, 0x71 when measured), and
    * strn_cmp dereferences it. Plain builds die there just as sanitised
    * ones do.
    *
    * Reachable by any player at any level: do_help passes straight through
    * here, and any argument that sorts after the last keyword walks the
    * search up to the top. With the stock help files that is `~` followed
    * by anything.
    *
    * An empty table would be safe too -- top becomes -1 and the loop does
    * not run -- though it cannot arise: index_boot exit(1)s on a help file
    * with no records, and free_help_table NULLs the table, which do_help
    * checks. */
   top = top_of_helpt - 1;
   minlen = strlen(argument);

  while (bot <= top) {
    mid = (bot + top) / 2;

    if (!(chk = strn_cmp(argument, help_table[mid].keywords, minlen)))  {
      while ((mid > 0) && !strn_cmp(argument, help_table[mid - 1].keywords, minlen))
         mid--;

      /* Walk past rows this player is not high enough for, and stop at the
       * end of the RUN OF MATCHES rather than at wherever the binary search
       * happened to land. The old bound was (bot + top) / 2 -- the mid it
       * just came from -- so which restricted entries a mortal could see
       * depended on the shape of the search, and moving `top` by one moved
       * it. With `help sco`, master landed on `score` (min_level 0) and
       * answered; bounding at the corrected mid landed on `scopy`
       * (min_level 51) with nowhere to advance to, and a mortal got
       * "There is no help on that word." Thirty-odd abbreviations changed
       * that way, in both directions.
       *
       * The run of matches is the honest bound: advance while the next row
       * still matches the argument, and stop at the table edge. */
      while (level < help_table[mid].min_level && mid + 1 < top_of_helpt &&
             !strn_cmp(argument, help_table[mid + 1].keywords, minlen))
        mid++;
      if (strn_cmp(argument, help_table[mid].keywords, minlen) || level < help_table[mid].min_level)
        break;

      return (mid);
    }
    else if (chk > 0)
      bot = mid + 1;
    else
      top = mid - 1;
  }
  return NOWHERE;
}

ACMD(do_help)
{
  int mid = 0;
  int i, found = 0;

    if (!ch->desc)
    return;

  skip_spaces(&argument);

  if (!help_table) {
    send_to_char(ch, "No help available.\r\n");
    return;
  }

  if (!*argument) {
    if (GET_LEVEL(ch) < LVL_IMMORT)
      page_string(ch->desc, help, 0);
    else
      page_string(ch->desc, ihelp, 0);
    return;
  }

  space_to_minus(argument);

  if ((mid = search_help(argument, GET_LEVEL(ch))) == NOWHERE) {
    send_to_char(ch, "There is no help on that word.\r\n");
    mudlog(NRM, MIN(LVL_IMPL, GET_INVIS_LEV(ch)), TRUE,
      "%s tried to get help on %s", GET_NAME(ch), argument);
    for (i = 0; i < top_of_helpt; i++)  {
      if (help_table[i].min_level > GET_LEVEL(ch))
        continue;
      /* To help narrow down results, if they don't start with the same letters, move on. */
      if (*argument != *help_table[i].keywords)
        continue;
      if (levenshtein_distance(argument, help_table[i].keywords) <= 2) {
        if (!found) {
          send_to_char(ch, "\r\nDid you mean:\r\n");
          found = 1;
        }
        /* MXP's attribute is href; a <send> with no href sends its own text
         * as the command, so the old link= form ran the keyword instead of
         * asking for its help.
         * A keyword can hold tag characters (the stock file has <topic> and
         * show->zones), and the protocol layer closes a tag at the first
         * '>' it meets, so those are listed as plain text. */
        if (strpbrk(help_table[i].keywords, "<>\"&"))
          send_to_char(ch, "  %s\r\n", help_table[i].keywords);
        else
          send_to_char(ch, "  \t<send href=\"help %s\">%s\t</send>\r\n", help_table[i].keywords, help_table[i].keywords);
      }
    }
    return;
  }
  page_string(ch->desc, help_table[mid].entry, 0);
}

#define WHO_FORMAT \
"Usage: who [minlev[-maxlev]] [-n name] [-c classlist] [-k] [-l] [-n] [-q] [-r] [-s] [-z]\r\n"

/* Written by Rhade */
ACMD(do_who)
{
  struct descriptor_data *d;
  struct char_data *tch;
  int i, num_can_see = 0;
  char name_search[MAX_INPUT_LENGTH], buf[MAX_INPUT_LENGTH];
  char mode;
  int low = 0, high = LVL_IMPL, localwho = 0, questwho = 0;
  int showclass = 0, short_list = 0, outlaws = 0;
  int who_room = 0, showgroup = 0, showleader = 0;

  struct {
    char *disp;
    int min_level;
    int max_level;
    int count; /* must always start as 0 */
  } rank[] = {
    { "Immortals\r\n---------\r\n", LVL_IMMORT, LVL_IMPL, 0},
    { "Mortals\r\n-------\r\n", 1, LVL_IMMORT - 1, 0 },
    { "\n", 0, 0, 0 }
  };

  skip_spaces(&argument);
  strcpy(buf, argument);   /* strcpy: OK (sizeof: argument == buf) */
  name_search[0] = '\0';

  while (*buf) {
    char arg[MAX_INPUT_LENGTH], buf1[MAX_INPUT_LENGTH];

    half_chop(buf, arg, buf1);
    if (isdigit(*arg)) {
      sscanf(arg, "%d-%d", &low, &high);
      strcpy(buf, buf1);   /* strcpy: OK (sizeof: buf1 == buf) */
    } else if (*arg == '-') {
      mode = *(arg + 1);       /* just in case; we destroy arg in the switch */
      switch (mode) {
      case 'k':
        outlaws = 1;
        strcpy(buf, buf1);   /* strcpy: OK (sizeof: buf1 == buf) */
        break;
      case 'z':
        localwho = 1;
        strcpy(buf, buf1);   /* strcpy: OK (sizeof: buf1 == buf) */
        break;
      case 's':
        short_list = 1;
        strcpy(buf, buf1);   /* strcpy: OK (sizeof: buf1 == buf) */
        break;
      case 'q':
        questwho = 1;
        strcpy(buf, buf1);   /* strcpy: OK (sizeof: buf1 == buf) */
        break;
      case 'n':
        half_chop(buf1, name_search, buf);
        break;
      case 'r':
        who_room = 1;
        strcpy(buf, buf1);   /* strcpy: OK (sizeof: buf1 == buf) */
        break;
      case 'c':
        half_chop(buf1, arg, buf);
        showclass = find_class_bitvector(arg);
        break;
      case 'l':
        showleader = 1;
        strcpy(buf, buf1);   /* strcpy: OK (sizeof: buf1 == buf) */
        break;
      case 'g':
        showgroup = 1;
        strcpy(buf, buf1);   /* strcpy: OK (sizeof: buf1 == buf) */
        break;
      default:
        send_to_char(ch, "%s", WHO_FORMAT);
        return;
      }
    } else {
      send_to_char(ch, "%s", WHO_FORMAT);
      return;
    }
  }

  for (d = descriptor_list; d && !short_list; d = d->next) {
    if (d->original)
      tch = d->original;
    else if (!(tch = d->character))
      continue;

    if (CAN_SEE(ch, tch) && IS_PLAYING(d)) {
      if (*name_search && str_cmp(GET_NAME(tch), name_search) &&
          !strstr(GET_TITLE(tch), name_search))
        continue;
      if (!CAN_SEE(ch, tch) || GET_LEVEL(tch) < low || GET_LEVEL(tch) > high)
        continue;
      if (outlaws && !PLR_FLAGGED(tch, PLR_KILLER) && !PLR_FLAGGED(tch, PLR_THIEF))
        continue;
      if (questwho && !PRF_FLAGGED(tch, PRF_QUEST))
        continue;
      if (localwho && world[IN_ROOM(ch)].zone != world[IN_ROOM(tch)].zone)
        continue;
      if (who_room && (IN_ROOM(tch) != IN_ROOM(ch)))
        continue;
      if (showclass && !(showclass & (1 << GET_CLASS(tch))))
        continue;
      if (showgroup && !GROUP(tch))
        continue;
      if (showleader && (!GROUP(tch) || GROUP_LEADER(GROUP(tch)) != tch))
        continue;
      for (i = 0; *rank[i].disp != '\n'; i++)
        if (GET_LEVEL(tch) >= rank[i].min_level && GET_LEVEL(tch) <= rank[i].max_level)
          rank[i].count++;
    }
  }

  for (i = 0; *rank[i].disp != '\n'; i++) {
    if (!rank[i].count && !short_list)
      continue;

    if (short_list)
      send_to_char(ch, "Players\r\n-------\r\n");
    else
      send_to_char(ch, "%s", rank[i].disp);

    for (d = descriptor_list; d; d = d->next) {
      if (d->original)
        tch = d->original;
      else if (!(tch = d->character))
        continue;

      if ((GET_LEVEL(tch) < rank[i].min_level || GET_LEVEL(tch) > rank[i].max_level) && !short_list)
        continue;
      if (!IS_PLAYING(d))
        continue;
      if (*name_search && str_cmp(GET_NAME(tch), name_search) &&
          !strstr(GET_TITLE(tch), name_search))
        continue;
      if (!CAN_SEE(ch, tch) || GET_LEVEL(tch) < low || GET_LEVEL(tch) > high)
        continue;
      if (outlaws && !PLR_FLAGGED(tch, PLR_KILLER) && !PLR_FLAGGED(tch, PLR_THIEF))
        continue;
      if (questwho && !PRF_FLAGGED(tch, PRF_QUEST))
        continue;
      if (localwho && world[IN_ROOM(ch)].zone != world[IN_ROOM(tch)].zone)
        continue;
      if (who_room && (IN_ROOM(tch) != IN_ROOM(ch)))
        continue;
      if (showclass && !(showclass & (1 << GET_CLASS(tch))))
        continue;
      if (showgroup && !GROUP(tch))
        continue;
      if (showleader && (!GROUP(tch) || GROUP_LEADER(GROUP(tch)) != tch))
        continue;

      if (short_list) {
        send_to_char(ch, "%s[%2d %s] %-12.12s%s%s",
          (GET_LEVEL(tch) >= LVL_IMMORT ? CCYEL(ch, C_SPR) : ""),
          GET_LEVEL(tch), CLASS_ABBR(tch), GET_NAME(tch),
          CCNRM(ch, C_SPR), ((!(++num_can_see % 4)) ? "\r\n" : ""));
      } else {
        num_can_see++;
        send_to_char(ch, "%s[%2d %s] %s%s%s%s",
            (GET_LEVEL(tch) >= LVL_IMMORT ? CCYEL(ch, C_SPR) : ""),
            GET_LEVEL(tch), CLASS_ABBR(tch),
            GET_NAME(tch), (*GET_TITLE(tch) ? " " : ""), GET_TITLE(tch),
            CCNRM(ch, C_SPR));

        if (GET_INVIS_LEV(tch))
          send_to_char(ch, " (i%d)", GET_INVIS_LEV(tch));
        else if (AFF_FLAGGED(tch, AFF_INVISIBLE))
          send_to_char(ch, " (invis)");

        if (PLR_FLAGGED(tch, PLR_MAILING))
          send_to_char(ch, " (mailing)");
        else if (d->olc)
          send_to_char(ch, " (OLC)");
        else if (PLR_FLAGGED(tch, PLR_WRITING))
          send_to_char(ch, " (writing)");

        if (d->original)
          send_to_char(ch, " (out of body)");

        if (d->connected == CON_OEDIT)
          send_to_char(ch, " (Object Edit)");
        if (d->connected == CON_MEDIT)
          send_to_char(ch, " (Mobile Edit)");
        if (d->connected == CON_ZEDIT)
          send_to_char(ch, " (Zone Edit)");
        if (d->connected == CON_SEDIT)
          send_to_char(ch, " (Shop Edit)");
        if (d->connected == CON_REDIT)
          send_to_char(ch, " (Room Edit)");
        if (d->connected == CON_TEDIT)
          send_to_char(ch, " (Text Edit)");
        if (d->connected == CON_TRIGEDIT)
          send_to_char(ch, " (Trigger Edit)");
        if (d->connected == CON_AEDIT)
          send_to_char(ch, " (Social Edit)");
        if (d->connected == CON_CEDIT)
          send_to_char(ch, " (Configuration Edit)");
        if (d->connected == CON_HEDIT)
          send_to_char(ch, " (Help edit)");
        if (d->connected == CON_QEDIT)
          send_to_char(ch, " (Quest Edit)");
        if (PRF_FLAGGED(tch, PRF_BUILDWALK))
          send_to_char(ch, " (Buildwalking)");
        if (PRF_FLAGGED(tch, PRF_AFK))
          send_to_char(ch, " (AFK)");
        if (PRF_FLAGGED(tch, PRF_NOGOSS))
          send_to_char(ch, " (nogos)");
        if (PRF_FLAGGED(tch, PRF_NOWIZ))
          send_to_char(ch, " (nowiz)");
        if (PRF_FLAGGED(tch, PRF_NOSHOUT))
          send_to_char(ch, " (noshout)");
        if (PRF_FLAGGED(tch, PRF_NOTELL))
          send_to_char(ch, " (notell)");
        if (PRF_FLAGGED(tch, PRF_QUEST))
          send_to_char(ch, " (quest)");
        if (PLR_FLAGGED(tch, PLR_THIEF))
          send_to_char(ch, " (THIEF)");
        if (PLR_FLAGGED(tch, PLR_KILLER))
          send_to_char(ch, " (KILLER)");
        send_to_char(ch, "\r\n");
      }
    }
    send_to_char(ch, "\r\n");
    if (short_list)
      break;
  }
  if (short_list && num_can_see % 4)
    send_to_char(ch, "\r\n");
  if (!num_can_see)
    send_to_char(ch, "Nobody at all!\r\n");
  else if (num_can_see == 1)
    send_to_char(ch, "One lonely character displayed.\r\n");
  else
    send_to_char(ch, "%d characters displayed.\r\n", num_can_see);

  if (IS_HAPPYHOUR > 0){
    send_to_char(ch, "It's a Happy Hour! Type \tRhappyhour\tW to see the current bonuses.\r\n");
  }
}

#define USERS_FORMAT \
"format: users [-l minlevel[-maxlevel]] [-n name] [-h host] [-c classlist] [-o] [-p]\r\n"

ACMD(do_users)
{
  char line[200], line2[220], idletime[10], classname[20];
  char state[30], timestr[9], mode;
  char name_search[MAX_INPUT_LENGTH], host_search[MAX_INPUT_LENGTH];
  struct char_data *tch;
  struct descriptor_data *d;
  int low = 0, high = LVL_IMPL, num_can_see = 0;
  int showclass = 0, outlaws = 0, playing = 0, deadweight = 0;
  char buf[MAX_INPUT_LENGTH], arg[MAX_INPUT_LENGTH];

  host_search[0] = name_search[0] = '\0';

  strcpy(buf, argument);    /* strcpy: OK (sizeof: argument == buf) */
  while (*buf) {
    char buf1[MAX_INPUT_LENGTH];

    half_chop(buf, arg, buf1);
    if (*arg == '-') {
      mode = *(arg + 1);  /* just in case; we destroy arg in the switch */
      switch (mode) {
      case 'o':
      case 'k':
    outlaws = 1;
    playing = 1;
    strcpy(buf, buf1);    /* strcpy: OK (sizeof: buf1 == buf) */
    break;
      case 'p':
    playing = 1;
    strcpy(buf, buf1);    /* strcpy: OK (sizeof: buf1 == buf) */
    break;
      case 'd':
    deadweight = 1;
    strcpy(buf, buf1);    /* strcpy: OK (sizeof: buf1 == buf) */
    break;
      case 'l':
    playing = 1;
    half_chop(buf1, arg, buf);
    sscanf(arg, "%d-%d", &low, &high);
    break;
      case 'n':
    playing = 1;
    half_chop(buf1, name_search, buf);
    break;
      case 'h':
    playing = 1;
    half_chop(buf1, host_search, buf);
    break;
      case 'c':
    playing = 1;
    half_chop(buf1, arg, buf);
    showclass = find_class_bitvector(arg);
    break;
      default:
    send_to_char(ch, "%s", USERS_FORMAT);
    return;
      }                /* end of switch */

    } else {            /* endif */
      send_to_char(ch, "%s", USERS_FORMAT);
      return;
    }
  }                /* end while (parser) */
  send_to_char(ch,
     "Num Class   Name         State          Idl   Login\t*   Site\r\n"
     "--- ------- ------------ -------------- ----- -------- ------------------------\r\n");

  one_argument(argument, arg);

  for (d = descriptor_list; d; d = d->next) {
    if (STATE(d) != CON_PLAYING && playing)
      continue;
    if (STATE(d) == CON_PLAYING && deadweight)
      continue;
    if (IS_PLAYING(d)) {
      if (d->original)
        tch = d->original;
      else if (!(tch = d->character))
        continue;

      if (*host_search && !strstr(d->host, host_search))
        continue;
      if (*name_search && str_cmp(GET_NAME(tch), name_search))
        continue;
      if (!CAN_SEE(ch, tch) || GET_LEVEL(tch) < low || GET_LEVEL(tch) > high)
        continue;
      if (outlaws && !PLR_FLAGGED(tch, PLR_KILLER) &&
      !PLR_FLAGGED(tch, PLR_THIEF))
        continue;
      if (showclass && !(showclass & (1 << GET_CLASS(tch))))
        continue;
      if (GET_INVIS_LEV(tch) > GET_LEVEL(ch))
        continue;

      if (d->original)
    sprintf(classname, "[%2d %s]", GET_LEVEL(d->original),
        CLASS_ABBR(d->original));
      else
    sprintf(classname, "[%2d %s]", GET_LEVEL(d->character),
        CLASS_ABBR(d->character));
    } else
      strcpy(classname, "   -   ");

    strftime(timestr, sizeof(timestr), "%H:%M:%S", localtime(&(d->login_time)));

    if (STATE(d) == CON_PLAYING && d->original)
      strcpy(state, "Switched");
    else
      strcpy(state, connected_types[STATE(d)]);

    if (d->character && STATE(d) == CON_PLAYING)
      sprintf(idletime, "%5d", d->character->char_specials.timer *
          SECS_PER_MUD_HOUR / SECS_PER_REAL_MIN);
    else
      strcpy(idletime, "     ");

    sprintf(line, "%3d %-7s %-12s %-14s %-3s %-8s ", d->desc_num, classname,
    d->original && d->original->player.name ? d->original->player.name :
    d->character && d->character->player.name ? d->character->player.name :
    "UNDEFINED",
    state, idletime, timestr);

    if (*d->host)
      sprintf(line + strlen(line), "[%s]\r\n", d->host);
    else
      strcat(line, "[Hostname unknown]\r\n");

    if (STATE(d) != CON_PLAYING) {
      sprintf(line2, "%s%s%s", CCGRN(ch, C_SPR), line, CCNRM(ch, C_SPR));
      strcpy(line, line2);
    }
    if (STATE(d) != CON_PLAYING || (STATE(d) == CON_PLAYING && CAN_SEE(ch, d->character))) {
      send_to_char(ch, "%s", line);
      num_can_see++;
    }
  }

  send_to_char(ch, "\r\n%d visible sockets connected.\r\n", num_can_see);
}

/* Generic page_string function for displaying text */
ACMD(do_gen_ps)
{
  if (IS_NPC(ch)) {
    send_to_char(ch, "Not for mobiles!\r\n");
    return;
  }

  switch (subcmd) {
  case SCMD_CREDITS:
    page_string(ch->desc, credits, 0);
    break;
  case SCMD_NEWS:
    GET_LAST_NEWS(ch) = time(0);
    page_string(ch->desc, news, 0);
    break;
  case SCMD_INFO:
    page_string(ch->desc, info, 0);
    break;
  case SCMD_WIZLIST:
    page_string(ch->desc, wizlist, 0);
    break;
  case SCMD_IMMLIST:
    page_string(ch->desc, immlist, 0);
    break;
  case SCMD_HANDBOOK:
    page_string(ch->desc, handbook, 0);
    break;
  case SCMD_POLICIES:
    page_string(ch->desc, policies, 0);
    break;
  case SCMD_MOTD:
    GET_LAST_MOTD(ch) = time(0);
    page_string(ch->desc, motd, 0);
    break;
  case SCMD_IMOTD:
    page_string(ch->desc, imotd, 0);
    break;
  case SCMD_CLEAR:
    send_to_char(ch, "\033[H\033[J");
    break;
  case SCMD_VERSION:
    send_to_char(ch, "%s\r\n", tbamud_version);
    break;
  case SCMD_WHOAMI:
    send_to_char(ch, "%s\r\n", GET_NAME(ch));
    break;
  default:
    log("SYSERR: Unhandled case in do_gen_ps. (%d)", subcmd);
    /* SYSERR_DESC: General page string function for such things as 'credits',
     * 'news', 'wizlist', 'clear', 'version'.  This occurs when a call is made
     * to this routine that is not one of the predefined calls.  To correct it,
     * either a case needs to be added into the function to account for the
     * subcmd that is being passed to it, or the call to the function needs to
     * have the correct subcmd put into place. */
    return;
  }
}

static void perform_mortal_where(struct char_data *ch, char *arg)
{
  struct char_data *i;
  struct descriptor_data *d;
  int j;

  if (!*arg) {
    j = world[(IN_ROOM(ch))].zone;
    send_to_char(ch, "Players in %s\tn.\r\n--------------------\r\n", zone_table[j].name);
    for (d = descriptor_list; d; d = d->next) {
      if (STATE(d) != CON_PLAYING || d->character == ch)
    continue;
      if ((i = (d->original ? d->original : d->character)) == NULL)
    continue;
      if (IN_ROOM(i) == NOWHERE || !CAN_SEE(ch, i))
    continue;
      if (world[IN_ROOM(ch)].zone != world[IN_ROOM(i)].zone)
    continue;
      send_to_char(ch, "%-20s%s - %s%s\r\n", GET_NAME(i), QNRM, world[IN_ROOM(i)].name, QNRM);
    }
  } else {            /* print only FIRST char, not all. */
    for (i = character_list; i; i = i->next) {
      if (IN_ROOM(i) == NOWHERE || i == ch)
    continue;
      if (!CAN_SEE(ch, i) || world[IN_ROOM(i)].zone != world[IN_ROOM(ch)].zone)
    continue;
      if (!isname(arg, i->player.name))
    continue;
      send_to_char(ch, "%-25s%s - %s%s\r\n", GET_NAME(i), QNRM, world[IN_ROOM(i)].name, QNRM);
      return;
    }
    send_to_char(ch, "Nobody around by that name.\r\n");
  }
}

static size_t print_object_location(const int num, const obj_data *obj, const char_data *ch, // NOLINT(*-no-recursion)
                   char *buf, size_t len, const size_t buf_size, const int recur)
{
  size_t nlen = 0;

  if (num > 0)
    nlen = snprintf(buf + len, buf_size - len, "O%4d. %-25s%s - ", num, obj->short_description, QNRM);
  else
    nlen = snprintf(buf + len, buf_size - len, "%37s", " - ");

  len += nlen;
  nlen = 0;
  if (len > buf_size)
    return len; // let the caller know we overflowed

  if (SCRIPT(obj)) {
    if (!TRIGGERS(SCRIPT(obj))->next)
      nlen = snprintf(buf + len, buf_size - len, "[T%d] ", GET_TRIG_VNUM(TRIGGERS(SCRIPT(obj))));
    else
      nlen = snprintf(buf + len, buf_size - len, "[TRIGS] ");
  }

  len += nlen;
  if (len > buf_size)
    return len; // let the caller know we overflowed

  if (IN_ROOM(obj) != NOWHERE)
    nlen = snprintf(buf + len, buf_size - len, "[%5d] %s%s\r\n", GET_ROOM_VNUM(IN_ROOM(obj)), world[IN_ROOM(obj)].name, QNRM);
  else if (obj->carried_by) {
    if (PRF_FLAGGED(ch, PRF_SHOWVNUMS))
      nlen = snprintf(buf + len, buf_size - len, "carried by [%5d] %s%s\r\n", GET_MOB_VNUM(obj->carried_by), PERS(obj->carried_by, ch), QNRM);
    else
      nlen = snprintf(buf + len, buf_size - len, "carried by %s%s\r\n", PERS(obj->carried_by, ch), QNRM);
    if (PRF_FLAGGED(ch, PRF_VERBOSE) && IN_ROOM(obj->carried_by) != NOWHERE && len + nlen < buf_size)
      nlen += snprintf(buf + len + nlen, buf_size - len - nlen, "%37sin [%5d] %s%s\r\n", " - ", GET_ROOM_VNUM(IN_ROOM(obj->carried_by)), world[IN_ROOM(obj->carried_by)].name, QNRM);
  } else if (obj->worn_by) {
    if (PRF_FLAGGED(ch, PRF_SHOWVNUMS))
      nlen = snprintf(buf + len, buf_size - len, "worn by [%5d] %s%s\r\n", GET_MOB_VNUM(obj->worn_by), PERS(obj->worn_by, ch), QNRM);
    else
      nlen = snprintf(buf + len, buf_size - len, "worn by %s%s\r\n", PERS(obj->worn_by, ch), QNRM);
    if (PRF_FLAGGED(ch, PRF_VERBOSE) && IN_ROOM(obj->worn_by) != NOWHERE && len + nlen < buf_size)
      nlen += snprintf(buf + len + nlen, buf_size - len - nlen, "%37sin [%5d] %s%s\r\n", " - ", GET_ROOM_VNUM(IN_ROOM(obj->worn_by)), world[IN_ROOM(obj->worn_by)].name, QNRM);
  } else if (obj->in_obj) {
    nlen = snprintf(buf + len, buf_size - len, "inside %s%s%s\r\n", obj->in_obj->short_description, QNRM, (recur ? ", which is" : " "));
    if (recur && nlen + len < buf_size) {
      len += nlen;
      nlen = 0;
      len = print_object_location(0, obj->in_obj, ch, buf, len, buf_size, recur);
    }
  } else
    nlen = snprintf(buf + len, buf_size - len, "in an unknown location\r\n");
  len += nlen;
  return len;
}

static void perform_immort_where(char_data *ch, const char *arg)
{
  char_data *i;
  obj_data *k;
  struct descriptor_data *d;
  int num = 0, found = FALSE; // "num" here needs to match the lookup in do_stat, so "stat 4.sword" finds the right one
  const char *error_message = "\r\n***OVERFLOW***\r\n";
  char buf[MAX_STRING_LENGTH];
  size_t len = 0, nlen = 0;
  const size_t buf_size = sizeof(buf) - strlen(error_message) - 1;

  if (!*arg) {
    send_to_char(ch, "Players  Room    Location                       Zone\r\n");
    send_to_char(ch, "-------- ------- ------------------------------ -------------------\r\n");
    for (d = descriptor_list; d; d = d->next)
      if (IS_PLAYING(d)) {
        i = (d->original ? d->original : d->character);
        if (i && CAN_SEE(ch, i) && (IN_ROOM(i) != NOWHERE)) {
          if (d->original)
            send_to_char(ch, "%-8s%s - [%5d] %s%s (in %s%s)\r\n",
              GET_NAME(i), QNRM, GET_ROOM_VNUM(IN_ROOM(d->character)),
              world[IN_ROOM(d->character)].name, QNRM, GET_NAME(d->character), QNRM);
          else
            send_to_char(ch, "%-8s%s %s[%s%5d%s]%s %-*s%s %s%s\r\n", GET_NAME(i), QNRM,
              QCYN, QYEL, GET_ROOM_VNUM(IN_ROOM(i)), QCYN, QNRM,
              30+count_color_chars(world[IN_ROOM(i)].name), world[IN_ROOM(i)].name, QNRM,
              zone_table[(world[IN_ROOM(i)].zone)].name, QNRM);
        }
      }
  } else {
    if (PRF_FLAGGED(ch, PRF_VERBOSE))
      len = snprintf(buf, buf_size, "   ### Mob name                   - Room #  Room name\r\n");

    for (i = character_list; i; i = i->next)
      if (CAN_SEE(ch, i) && IN_ROOM(i) != NOWHERE && isname(arg, i->player.name)) {
        found = 1;
        nlen = snprintf(buf + len, buf_size - len, "M%4d. %-25s%s - [%5d] %-25s%s", ++num, GET_NAME(i), QNRM,
               GET_ROOM_VNUM(IN_ROOM(i)), world[IN_ROOM(i)].name, QNRM);
        if (len + nlen >= buf_size) {
          len += snprintf(buf + len, buf_size - len, "%s", error_message);
          break;
        }
        len += nlen;
        if (SCRIPT(i) && TRIGGERS(SCRIPT(i))) {
          if (!TRIGGERS(SCRIPT(i))->next)
            nlen = snprintf(buf + len, buf_size - len, "[T%d]", GET_TRIG_VNUM(TRIGGERS(SCRIPT(i))));
          else
            nlen = snprintf(buf + len, buf_size - len, "[TRIGS]");

          if (len + nlen >= buf_size) {
            snprintf(buf + len, buf_size - len, "%s", error_message);
            break;
          }
          len += nlen;
        }
        nlen = snprintf(buf + len, buf_size - len, "%s\r\n", QNRM);
        if (len + nlen >= buf_size) {
          snprintf(buf + len, buf_size - len, "%s", error_message);
          break;
        }
        len += nlen;
      }

    if (PRF_FLAGGED(ch, PRF_VERBOSE) && len < buf_size) {
      nlen = snprintf(buf + len, buf_size - len, "  ###  Object name                 Location\r\n");
      if (len + nlen >= buf_size) {
        snprintf(buf + len, buf_size - len, "%s", error_message);
      }
      len += nlen;
    }

    if (len < buf_size) {
      for (k = object_list; k; k = k->next) {
        if (CAN_SEE_OBJ(ch, k) && isname(arg, k->name)) {
          found = 1;
          len = print_object_location(++num, k, ch, buf, len, buf_size, TRUE);
          if (len >= buf_size) {
            snprintf(buf + buf_size, sizeof(buf) - buf_size, "%s", error_message);
            break;
          }
        }
      }
    }

    if (!found)
      send_to_char(ch, "Couldn't find any such thing.\r\n");
    else
      page_string(ch->desc, buf, TRUE);
  }
}

ACMD(do_where)
{
  char arg[MAX_INPUT_LENGTH];

  one_argument(argument, arg);

  if (GET_LEVEL(ch) >= LVL_IMMORT)
    perform_immort_where(ch, arg);
  else
    perform_mortal_where(ch, arg);
}

ACMD(do_levels)
{
  char buf[MAX_STRING_LENGTH], arg[MAX_STRING_LENGTH];
  size_t len = 0, nlen;
  int i, ret, min_lev=1, max_lev=LVL_IMMORT, val;

  if (IS_NPC(ch)) {
    send_to_char(ch, "You ain't nothin' but a hound-dog.\r\n");
    return;
  }
  one_argument(argument, arg);

  if (*arg) {
    if (isdigit(*arg)) {
      ret = sscanf(arg, "%d-%d", &min_lev, &max_lev);
      if (ret == 0) {
        /* No valid args found */
        min_lev = 1;
        max_lev = LVL_IMMORT;
      }
      else if (ret == 1) {
        /* One arg = range is (num) either side of current level */
        val = min_lev;
        max_lev = MIN(GET_LEVEL(ch) + val, LVL_IMMORT);
        min_lev = MAX(GET_LEVEL(ch) - val, 1);
      }
      else if (ret == 2) {
        /* Two args = min-max range limit - just do sanity checks */
        min_lev = MAX(min_lev, 1);
        max_lev = MIN(max_lev + 1, LVL_IMMORT);
      }
    }
    else
    {
      send_to_char(ch, "Usage: %slevels [<min>-<max> | <range>]%s\r\n\r\n", QYEL, QNRM);
      send_to_char(ch, "Displays exp required for levels.\r\n");
      send_to_char(ch, "%slevels       %s- shows all levels (1-%d)\r\n", QCYN, QNRM, (LVL_IMMORT-1));
      send_to_char(ch, "%slevels 5     %s- shows 5 levels either side of your current level\r\n", QCYN, QNRM);
      send_to_char(ch, "%slevels 10-40 %s- shows level 10 to level 40\r\n",QCYN, QNRM);
      return;
    }
  }

  for (i = min_lev; i < max_lev; i++) {
    nlen = snprintf(buf + len, sizeof(buf) - len, "[%2d] %8d-%-8d : ", (int)i,
    level_exp(GET_CLASS(ch), i), level_exp(GET_CLASS(ch), i + 1) - 1);
    if (len + nlen >= sizeof(buf))
      break;
    len += nlen;

    switch (GET_SEX(ch)) {
    case SEX_MALE:
    case SEX_NEUTRAL:
      nlen = snprintf(buf + len, sizeof(buf) - len, "%s\r\n", title_male(GET_CLASS(ch), i));
      break;
    case SEX_FEMALE:
      nlen = snprintf(buf + len, sizeof(buf) - len, "%s\r\n", title_female(GET_CLASS(ch), i));
      break;
    default:
      nlen = snprintf(buf + len, sizeof(buf) - len, "Oh dear.  You seem to be sexless.\r\n");
      break;
    }
    if (len + nlen >= sizeof(buf))
      break;
    len += nlen;
  }

  if (len < sizeof(buf) && max_lev == LVL_IMMORT)
    snprintf(buf + len, sizeof(buf) - len, "[%2d] %8d          : Immortality\r\n",
        LVL_IMMORT, level_exp(GET_CLASS(ch), LVL_IMMORT));
  page_string(ch->desc, buf, TRUE);
}

ACMD(do_consider)
{
  char buf[MAX_INPUT_LENGTH];
  struct char_data *victim;
  int diff;

  one_argument(argument, buf);

  if (!(victim = get_char_vis(ch, buf, NULL, FIND_CHAR_ROOM))) {
    send_to_char(ch, "Consider killing who?\r\n");
    return;
  }
  if (victim == ch) {
    send_to_char(ch, "Easy!  Very easy indeed!\r\n");
    return;
  }
  if (!IS_NPC(victim)) {
    send_to_char(ch, "Would you like to borrow a cross and a shovel?\r\n");
    return;
  }
  diff = (GET_LEVEL(victim) - GET_LEVEL(ch));

  if (diff <= -10)
    send_to_char(ch, "Now where did that chicken go?\r\n");
  else if (diff <= -5)
    send_to_char(ch, "You could do it with a needle!\r\n");
  else if (diff <= -2)
    send_to_char(ch, "Easy.\r\n");
  else if (diff <= -1)
    send_to_char(ch, "Fairly easy.\r\n");
  else if (diff == 0)
    send_to_char(ch, "The perfect match!\r\n");
  else if (diff <= 1)
    send_to_char(ch, "You would need some luck!\r\n");
  else if (diff <= 2)
    send_to_char(ch, "You would need a lot of luck!\r\n");
  else if (diff <= 3)
    send_to_char(ch, "You would need a lot of luck and great equipment!\r\n");
  else if (diff <= 5)
    send_to_char(ch, "Do you feel lucky, punk?\r\n");
  else if (diff <= 10)
    send_to_char(ch, "Are you mad!?\r\n");
  else if (diff <= 100)
    send_to_char(ch, "You ARE mad!\r\n");
}

ACMD(do_diagnose)
{
  char buf[MAX_INPUT_LENGTH];
  struct char_data *vict;

  one_argument(argument, buf);

  if (*buf) {
    if (!(vict = get_char_vis(ch, buf, NULL, FIND_CHAR_ROOM)))
      send_to_char(ch, "%s", CONFIG_NOPERSON);
    else
      diag_char_to_char(vict, ch);
  } else {
    if (FIGHTING(ch))
      diag_char_to_char(FIGHTING(ch), ch);
    else
      send_to_char(ch, "Diagnose who?\r\n");
  }
}

ACMD(do_toggle)
{
  char buf2[4], arg[MAX_INPUT_LENGTH], arg2[MAX_INPUT_LENGTH];
  int toggle, tp, wimp_lev, result = 0, len = 0, i;
  const char *types[] = { "off", "brief", "normal", "on", "\n" };

    const struct {
    char *command;
    bitvector_t toggle; /* this needs changing once hashmaps are implemented */
    char min_level;
    char *disable_msg;
    char *enable_msg;
  } tog_messages[] = {
    {"summonable", PRF_SUMMONABLE, 0,
    "You are now safe from summoning by other players.\r\n",
    "You may now be summoned by other players.\r\n"},
    {"nohassle", PRF_NOHASSLE, LVL_IMMORT,
    "Nohassle disabled.\r\n",
    "Nohassle enabled.\r\n"},
    {"brief", PRF_BRIEF, 0,
    "Brief mode off.\r\n",
    "Brief mode on.\r\n"},
    {"compact", PRF_COMPACT, 0,
    "Compact mode off.\r\n",
    "Compact mode on.\r\n"},
    {"notell", PRF_NOTELL, 0,
    "You can now hear tells.\r\n",
    "You are now deaf to tells.\r\n"},
    {"noauction", PRF_NOAUCT, 0,
    "You can now hear auctions.\r\n",
    "You are now deaf to auctions.\r\n"},
    {"noshout", PRF_NOSHOUT, 0,
    "You can now hear shouts.\r\n",
    "You are now deaf to shouts.\r\n"},
    {"nogossip", PRF_NOGOSS, 0,
    "You can now hear gossip.\r\n",
    "You are now deaf to gossip.\r\n"},
    {"nograts", PRF_NOGRATZ, 0,
    "You can now hear gratz.\r\n",
    "You are now deaf to gratz.\r\n"},
    {"nowiz", PRF_NOWIZ, LVL_IMMORT,
    "You can now hear the Wiz-channel.\r\n",
    "You are now deaf to the Wiz-channel.\r\n"},
    {"quest", PRF_QUEST, 0,
    "You are no longer part of the Quest.\r\n",
    "Okay, you are part of the Quest.\r\n"},
    {"showvnums", PRF_SHOWVNUMS, LVL_IMMORT,
    "You will no longer see the vnums.\r\n",
    "You will now see the vnums.\r\n"},
    {"norepeat", PRF_NOREPEAT, 0,
    "You will now have your communication repeated.\r\n",
    "You will no longer have your communication repeated.\r\n"},
    {"holylight", PRF_HOLYLIGHT, LVL_IMMORT,
    "HolyLight mode off.\r\n",
    "HolyLight mode on.\r\n"},
    {"slownameserver", 0, LVL_IMPL,
    "Nameserver_is_slow changed to OFF; IP addresses will now be resolved.\r\n",
    "Nameserver_is_slow changed to ON; sitenames will no longer be resolved.\r\n"},
    {"autoexits", PRF_AUTOEXIT, 0,
    "Autoexits disabled.\r\n",
    "Autoexits enabled.\r\n"},
    {"trackthru", 0, LVL_IMPL,
    "Players can no longer track through doors.\r\n",
    "Players can now track through doors.\r\n"},
    {"clsolc", PRF_CLS, LVL_BUILDER,
    "You will no longer clear screen in OLC.\r\n",
    "You will now clear screen in OLC.\r\n"},
    {"buildwalk", PRF_BUILDWALK, LVL_BUILDER,
    "Buildwalk is now Off.\r\n",
    "Buildwalk is now On.\r\n"},
    {"afk", PRF_AFK, 0,
    "AFK is now Off.\r\n",
    "AFK is now On.\r\n"},
    {"autoloot", PRF_AUTOLOOT, 0,
    "Autoloot disabled.\r\n",
    "Autoloot enabled.\r\n"},
    {"autogold", PRF_AUTOGOLD, 0,
    "Autogold disabled.\r\n",
    "Autogold enabled.\r\n"},
    {"autosplit", PRF_AUTOSPLIT, 0,
    "Autosplit disabled.\r\n",
    "Autosplit enabled.\r\n"},
    {"autosac", PRF_AUTOSAC, 0,
    "Autosac disabled.\r\n",
    "Autosac enabled.\r\n"},
    {"autoassist", PRF_AUTOASSIST, 0,
    "Autoassist disabled.\r\n",
    "Autoassist enabled.\r\n"},
    {"automap", PRF_AUTOMAP, 1,
    "You will no longer see the mini-map.\r\n",
    "You will now see a mini-map at the side of room descriptions.\r\n"},
    {"autokey", PRF_AUTOKEY, 0,
    "You will now have to unlock doors manually before opening.\r\n",
    "You will now automatically unlock doors when opening them (if you have the key).\r\n"},
    {"autodoor", PRF_AUTODOOR, 0,
    "You will now need to specify a door direction when opening, closing and unlocking.\r\n",
    "You will now find the next available door when opening, closing or unlocking.\r\n"},
    {"zoneresets", PRF_ZONERESETS, LVL_IMPL,
    "You will no longer see zone resets.\r\n",
    "You will now see zone resets.\r\n"},
    {"syslog", 0, LVL_IMMORT, "\n", "\n"},
    {"wimpy", 0, 0, "\n", "\n"},
    {"pagelength", 0, 0, "\n", "\n"},
    {"screenwidth", 0, 0, "\n", "\n"},
    {"color", 0, 0, "\n", "\n"},
    {"verbose", PRF_VERBOSE, LVL_IMMORT,
      "You will no longer see verbose output in listings.\n",
      "You will now see verbose listings.\n"},
    {"\n", 0, -1, "\n", "\n"} /* must be last */
  };

  if (IS_NPC(ch))
    return;

  argument = one_argument(argument, arg);
  any_one_arg(argument, arg2); /* so that we don't skip 'on' */

  if (!*arg) {
    if (!GET_WIMP_LEV(ch))
      strcpy(buf2, "OFF");        /* strcpy: OK */
    else
      snprintf(buf2, sizeof(buf2), "%-3.3d", GET_WIMP_LEV(ch));  /* thanks to Ironfist for the fix for the buffer overrun here */
      

    if (GET_LEVEL(ch) == LVL_IMPL) {
      send_to_char(ch,
        " SlowNameserver: %-3s   "
    "                        "
    " Trackthru Doors: %-3s\r\n",

    ONOFF(CONFIG_NS_IS_SLOW),
    ONOFF(CONFIG_TRACK_T_DOORS));
    }

    if (GET_LEVEL(ch) >= LVL_IMMORT) {
      send_to_char(ch,
        "      Buildwalk: %-3s    "
        "          NoWiz: %-3s    "
        "         ClsOLC: %-3s\r\n"
        "       NoHassle: %-3s    "
        "      Holylight: %-3s    "
        "      ShowVnums: %-3s\r\n"
        "         Syslog: %-3s    "
        "        Verbose: %-3s%s  ",

        ONOFF(PRF_FLAGGED(ch, PRF_BUILDWALK)),
        ONOFF(PRF_FLAGGED(ch, PRF_NOWIZ)),
        ONOFF(PRF_FLAGGED(ch, PRF_CLS)),
        ONOFF(PRF_FLAGGED(ch, PRF_NOHASSLE)),
        ONOFF(PRF_FLAGGED(ch, PRF_HOLYLIGHT)),
        ONOFF(PRF_FLAGGED(ch, PRF_SHOWVNUMS)),
        types[(PRF_FLAGGED(ch, PRF_LOG1) ? 1 : 0) + (PRF_FLAGGED(ch, PRF_LOG2) ? 2 : 0)],
        ONOFF(PRF_FLAGGED(ch, PRF_VERBOSE)),
        GET_LEVEL(ch) == LVL_IMPL ? "" : "\r\n");
    }
    if (GET_LEVEL(ch) >= LVL_IMPL) {
      send_to_char(ch,
        "     ZoneResets: %-3s\r\n",
        ONOFF(PRF_FLAGGED(ch, PRF_ZONERESETS)));
    }

  send_to_char(ch,
    "Hit Pnt Display: %-3s    "
    "          Brief: %-3s    "
    "     Summonable: %-3s\r\n"

    "   Move Display: %-3s    "
    "        Compact: %-3s    "
    "          Quest: %-3s\r\n"

    "   Mana Display: %-3s    "
    "         NoTell: %-3s    "
    "       NoRepeat: %-3s\r\n"

    "      AutoExits: %-3s    "
    "        NoShout: %-3s    "
    "          Wimpy: %-3s\r\n"

    "       NoGossip: %-3s    "
    "      NoAuction: %-3s    "
    "        NoGrats: %-3s\r\n"

    "       AutoLoot: %-3s    "
    "       AutoGold: %-3s    "
    "      AutoSplit: %-3s\r\n"

    "        AutoSac: %-3s    "
    "     AutoAssist: %-3s    "
    "        AutoMap: %-3s\r\n"

    "     Pagelength: %-3d    "
    "    Screenwidth: %-3d    "
    "            AFK: %-3s\r\n"

    "        Autokey: %-3s    "
    "       Autodoor: %-3s    "
    "          Color: %s     \r\n ",

    ONOFF(PRF_FLAGGED(ch, PRF_DISPHP)),
    ONOFF(PRF_FLAGGED(ch, PRF_BRIEF)),
    ONOFF(PRF_FLAGGED(ch, PRF_SUMMONABLE)),

    ONOFF(PRF_FLAGGED(ch, PRF_DISPMOVE)),
    ONOFF(PRF_FLAGGED(ch, PRF_COMPACT)),
    ONOFF(PRF_FLAGGED(ch, PRF_QUEST)),

    ONOFF(PRF_FLAGGED(ch, PRF_DISPMANA)),
    ONOFF(PRF_FLAGGED(ch, PRF_NOTELL)),
    ONOFF(PRF_FLAGGED(ch, PRF_NOREPEAT)),

    ONOFF(PRF_FLAGGED(ch, PRF_AUTOEXIT)),
    ONOFF(PRF_FLAGGED(ch, PRF_NOSHOUT)),
    buf2,

    ONOFF(PRF_FLAGGED(ch, PRF_NOGOSS)),
    ONOFF(PRF_FLAGGED(ch, PRF_NOAUCT)),
    ONOFF(PRF_FLAGGED(ch, PRF_NOGRATZ)),

    ONOFF(PRF_FLAGGED(ch, PRF_AUTOLOOT)),
    ONOFF(PRF_FLAGGED(ch, PRF_AUTOGOLD)),
    ONOFF(PRF_FLAGGED(ch, PRF_AUTOSPLIT)),

    ONOFF(PRF_FLAGGED(ch, PRF_AUTOSAC)),
    ONOFF(PRF_FLAGGED(ch, PRF_AUTOASSIST)),
    ONOFF(PRF_FLAGGED(ch, PRF_AUTOMAP)),

    GET_PAGE_LENGTH(ch),
    GET_SCREEN_WIDTH(ch),
    ONOFF(PRF_FLAGGED(ch, PRF_AFK)),

    ONOFF(PRF_FLAGGED(ch, PRF_AUTOKEY)),
    ONOFF(PRF_FLAGGED(ch, PRF_AUTODOOR)),
    types[COLOR_LEV(ch)]);
    return;
  }

  len = strlen(arg);
  for (toggle = 0; *tog_messages[toggle].command != '\n'; toggle++)
    if (!strncmp(arg, tog_messages[toggle].command, len))
      break;

  if (*tog_messages[toggle].command == '\n' || tog_messages[toggle].min_level > GET_LEVEL(ch)) {
    send_to_char(ch, "You can't toggle that!\r\n");
    return;
  }

  switch (toggle) {
  case SCMD_COLOR:
    if (!*arg2) {
      send_to_char(ch, "Your current color level is %s.\r\n", types[COLOR_LEV(ch)]);
      return;
    }

    if (((tp = search_block(arg2, types, FALSE)) == -1)) {
      send_to_char(ch, "Usage: toggle color { Off | Brief | Normal | On }\r\n");
      return;
    }
    REMOVE_BIT_AR(PRF_FLAGS(ch), PRF_COLOR_1);
    REMOVE_BIT_AR(PRF_FLAGS(ch), PRF_COLOR_2);
    if (tp & 1) SET_BIT_AR(PRF_FLAGS(ch), PRF_COLOR_1);
    if (tp & 2) SET_BIT_AR(PRF_FLAGS(ch), PRF_COLOR_2);

    send_to_char(ch, "Your %scolor%s is now %s.\r\n", CCRED(ch, C_SPR), CCNRM(ch, C_OFF), types[tp]);
    return;
  case SCMD_SYSLOG:
    if (!*arg2) {
      send_to_char(ch, "Your syslog is currently %s.\r\n",
        types[(PRF_FLAGGED(ch, PRF_LOG1) ? 1 : 0) + (PRF_FLAGGED(ch, PRF_LOG2) ? 2 : 0)]);
      return;
    }
    if (((tp = search_block(arg2, types, FALSE)) == -1)) {
      send_to_char(ch, "Usage: toggle syslog { Off | Brief | Normal | On }\r\n");
      return;
    }
    REMOVE_BIT_AR(PRF_FLAGS(ch), PRF_LOG1);
    REMOVE_BIT_AR(PRF_FLAGS(ch), PRF_LOG2);
    if (tp & 1) SET_BIT_AR(PRF_FLAGS(ch), PRF_LOG1);
    if (tp & 2) SET_BIT_AR(PRF_FLAGS(ch), PRF_LOG2);

    send_to_char(ch, "Your syslog is now %s.\r\n", types[tp]);
    return;
  case SCMD_SLOWNS:
    result = (CONFIG_NS_IS_SLOW = !CONFIG_NS_IS_SLOW);
    break;
  case SCMD_TRACK:
    result = (CONFIG_TRACK_T_DOORS = !CONFIG_TRACK_T_DOORS);
    break;
  case SCMD_BUILDWALK:
    if (GET_LEVEL(ch) < LVL_BUILDER) {
      send_to_char(ch, "Builders only, sorry.\r\n");
      return;
    }
    result = PRF_TOG_CHK(ch, PRF_BUILDWALK);
    if (PRF_FLAGGED(ch, PRF_BUILDWALK)) {
      for (i=0; *arg2 && *(sector_types[i]) != '\n'; i++)
        if (is_abbrev(arg2, sector_types[i]))
          break;
      if (*(sector_types[i]) == '\n')
        i=0;
      GET_BUILDWALK_SECTOR(ch) = i;
      send_to_char(ch, "Default sector type is %s\r\n", sector_types[i]);
      mudlog(CMP, GET_LEVEL(ch), TRUE,
             "OLC: %s turned buildwalk on.  Allowed zone %d", GET_NAME(ch), GET_OLC_ZONE(ch));
    } else
      mudlog(CMP, GET_LEVEL(ch), TRUE,
             "OLC: %s turned buildwalk off.  Allowed zone %d", GET_NAME(ch), GET_OLC_ZONE(ch));
    break;
  case SCMD_AFK:
    if ((result = PRF_TOG_CHK(ch, PRF_AFK)))
      act("$n is now away from $s keyboard.", TRUE, ch, 0, 0, TO_ROOM);
    else {
      act("$n has returned to $s keyboard.", TRUE, ch, 0, 0, TO_ROOM);
      if (has_mail(GET_IDNUM(ch)))
        send_to_char(ch, "You have mail waiting.\r\n");
    }
    break;
  case SCMD_WIMPY:
    if (!*arg2) {
      if (GET_WIMP_LEV(ch)) {
        send_to_char(ch, "Your current wimp level is %d hit points.\r\n", GET_WIMP_LEV(ch));
        return;
      } else {
        send_to_char(ch, "At the moment, you're not a wimp.  (sure, sure...)\r\n");
        return;
      }
    }
    if (isdigit(*arg2)) {
      if ((wimp_lev = atoi(arg2)) != 0) {
        if (wimp_lev < 0)
          send_to_char(ch, "Heh, heh, heh.. we are jolly funny today, eh?\r\n");
        else if (wimp_lev > GET_MAX_HIT(ch))
          send_to_char(ch, "That doesn't make much sense, now does it?\r\n");
        else if (wimp_lev > (GET_MAX_HIT(ch) / 2))
          send_to_char(ch, "You can't set your wimp level above half your hit points.\r\n");
        else {
          send_to_char(ch, "Okay, you'll wimp out if you drop below %d hit points.", wimp_lev);
          GET_WIMP_LEV(ch) = wimp_lev;
        }
      } else {
        send_to_char(ch, "Okay, you'll now tough out fights to the bitter end.");
        GET_WIMP_LEV(ch) = 0;
      }
    } else
      send_to_char(ch, "Specify at how many hit points you want to wimp out at.  (0 to disable)\r\n");
    break;
  case SCMD_PAGELENGTH:
    if (!*arg2)
      send_to_char(ch, "Your current page length is set to %d lines.", GET_PAGE_LENGTH(ch));
    else if (is_number(arg2)) {
      GET_PAGE_LENGTH(ch) = MIN(MAX(atoi(arg2), 5), 255);
      send_to_char(ch, "Okay, your page length is now set to %d lines.", GET_PAGE_LENGTH(ch));
    } else
      send_to_char(ch, "Please specify a number of lines (5 - 255).");
    break;
  case SCMD_SCREENWIDTH:
    if (!*arg2)
      send_to_char(ch, "Your current screen width is set to %d characters.", GET_SCREEN_WIDTH(ch));
    else if (is_number(arg2)) {
      GET_SCREEN_WIDTH(ch) = MIN(MAX(atoi(arg2), 40), 200);
      send_to_char(ch, "Okay, your screen width is now set to %d characters.", GET_SCREEN_WIDTH(ch));
    } else
      send_to_char(ch, "Please specify a number of characters (40 - 200).");
    break;
  case SCMD_AUTOMAP:
    if (can_see_map(ch)) {
      if (!*arg2) {
        TOGGLE_BIT_AR(PRF_FLAGS(ch), tog_messages[toggle].toggle);
        result = (PRF_FLAGGED(ch, tog_messages[toggle].toggle));
      } else if (!strcmp(arg2, "on")) {
        SET_BIT_AR(PRF_FLAGS(ch), tog_messages[toggle].toggle);
        result = 1;
      } else if (!strcmp(arg2, "off")) {
        REMOVE_BIT_AR(PRF_FLAGS(ch), tog_messages[toggle].toggle);
      } else {
        send_to_char(ch, "Value for %s must either be 'on' or 'off'.\r\n", tog_messages[toggle].command);
        return;
      }
    } else
      send_to_char(ch, "Sorry, automap is currently disabled.\r\n");
    break;
  default:
    if (!*arg2) {
      TOGGLE_BIT_AR(PRF_FLAGS(ch), tog_messages[toggle].toggle);
      result = (PRF_FLAGGED(ch, tog_messages[toggle].toggle));
    } else if (!strcmp(arg2, "on")) {
      SET_BIT_AR(PRF_FLAGS(ch), tog_messages[toggle].toggle);
      result = 1;
    } else if (!strcmp(arg2, "off")) {
      REMOVE_BIT_AR(PRF_FLAGS(ch), tog_messages[toggle].toggle);
    } else {
      send_to_char(ch, "Value for %s must either be 'on' or 'off'.\r\n", tog_messages[toggle].command);
      return;
    }
  }
  if (result)
    send_to_char(ch, "%s", tog_messages[toggle].enable_msg);
  else
    send_to_char(ch, "%s", tog_messages[toggle].disable_msg);
}

ACMD(do_commands)
{
  int no, i, cmd_num;
  int socials = 0;
  const char *commands[1000];
  int overflow = sizeof(commands) / sizeof(commands[0]);

  if (!ch->desc)
    return;

  if (subcmd == SCMD_SOCIALS)
    socials = 1;

  send_to_char(ch, "The following %s are available to you:\r\n", socials ? "socials" : "commands");

  /* cmd_num starts at 1, not 0, to remove 'RESERVED' */
  for (no = 0, cmd_num = 1;
       complete_cmd_info[cmd_sort_info[cmd_num]].command[0] != '\n';
       ++cmd_num) {

    i = cmd_sort_info[cmd_num];

    if (complete_cmd_info[i].minimum_level < 0 || GET_LEVEL(ch) < complete_cmd_info[i].minimum_level)

      continue;

    if (complete_cmd_info[i].minimum_level >= LVL_IMMORT)
      continue;

    if (socials != (complete_cmd_info[i].command_pointer == do_action))
      continue;

    if (--overflow < 0)
      continue;

    /* matching command: copy to commands list */
    commands[no++] = complete_cmd_info[i].command;
  }

  /* display commands list in a nice columnized format */
  column_list(ch, 0, commands, no, FALSE);
}

void free_history(struct char_data *ch, int type)
{
  struct txt_block *tmp = GET_HISTORY(ch, type), *ftmp;

  while ((ftmp = tmp)) {
    tmp = tmp->next;
    if (ftmp->text)
      free(ftmp->text);
    free(ftmp);
  }
  GET_HISTORY(ch, type) = NULL;
}

ACMD(do_history)
{
  char arg[MAX_INPUT_LENGTH];
  int type;

  one_argument(argument, arg);

  type = search_block(arg, history_types, FALSE);
  if (!*arg || type < 0) {
    int i;

    send_to_char(ch, "Usage: history <");
    for (i = 0; *history_types[i] != '\n'; i++) {
      send_to_char(ch, " %s ", history_types[i]);
      if (*history_types[i + 1] == '\n')
        send_to_char(ch, ">\r\n");
      else
        send_to_char(ch, "|");
    }
    return;
  }

  if (GET_HISTORY(ch, type) && GET_HISTORY(ch, type)->text && *GET_HISTORY(ch, type)->text) {
    struct txt_block *tmp;
    for (tmp = GET_HISTORY(ch, type); tmp; tmp = tmp->next)
      send_to_char(ch, "%s", tmp->text);
/* Make this a 1 if you want history to clear after viewing */
#if 0
      free_history(ch, type);
#endif
  } else
    send_to_char(ch, "You have no history in that channel.\r\n");
}

#define HIST_LENGTH 100
void add_history(struct char_data *ch, char *str, int type)
{
  int i = 0;
  char time_str[MAX_STRING_LENGTH], buf[MAX_STRING_LENGTH];
  struct txt_block *tmp;
  time_t ct;

  if (IS_NPC(ch))
    return;

  tmp = GET_HISTORY(ch, type);
  ct = time(0);
  strftime(time_str, sizeof(time_str), "%H:%M ", localtime(&ct));

  sprintf(buf, "%s%s", time_str, str);

  if (!tmp) {
    CREATE(GET_HISTORY(ch, type), struct txt_block, 1);
    GET_HISTORY(ch, type)->text = strdup(buf);
  }
  else {
    while (tmp->next)
      tmp = tmp->next;
    CREATE(tmp->next, struct txt_block, 1);
    tmp->next->text = strdup(buf);

    for (tmp = GET_HISTORY(ch, type); tmp; tmp = tmp->next, i++);

    for (; i > HIST_LENGTH && GET_HISTORY(ch, type); i--) {
      tmp = GET_HISTORY(ch, type);
      GET_HISTORY(ch, type) = tmp->next;
      if (tmp->text)
        free(tmp->text);
      free(tmp);
    }
  }
  /* add this history message to ALL */
  if (type != HIST_ALL)
    add_history(ch, str, HIST_ALL);
}

ACMD(do_whois)
{
  struct char_data *victim = 0;
  int hours;
  int got_from_file = 0;
  char buf[MAX_STRING_LENGTH];

  one_argument(argument, buf);

  if (!*buf) {
    send_to_char(ch, "Whois who?\r\n");
    return;
  }

  if (!(victim=get_player_vis(ch, buf, NULL, FIND_CHAR_WORLD)))
  {
     CREATE(victim, struct char_data, 1);
     clear_char(victim);

     new_mobile_data(victim);

     CREATE(victim->player_specials, struct player_special_data, 1);

     if (load_char(buf, victim) > -1)
       got_from_file = 1;
     else {
        send_to_char (ch, "There is no such player.\r\n");
        free_char (victim);
        return;
     }
  }

  /* We either have our victim from file or he's playing or function has returned. */
  sprinttype(GET_SEX(victim), genders, buf, sizeof(buf));
  send_to_char(ch, "Name: %s %s\r\nSex: %s\r\n", GET_NAME(victim),
                   (victim->player.title ? victim->player.title : ""), buf);

  sprinttype (victim->player.chclass, pc_class_types, buf, sizeof(buf));
  send_to_char(ch, "Class: %s\r\n", buf);

  send_to_char(ch, "Level: %d\r\n", GET_LEVEL(victim));

  if (!(GET_LEVEL(victim) < LVL_IMMORT) || (GET_LEVEL(ch) >= GET_LEVEL(victim))) {
    strftime(buf, sizeof(buf), "%a %b %d %Y", localtime(&(victim->player.time.logon)));

    hours = (time(0) - victim->player.time.logon) / 3600;

    if (!got_from_file) {
      send_to_char(ch, "Last Logon: Playing now!  (Idle %d Minutes)",
           victim->char_specials.timer * SECS_PER_MUD_HOUR / SECS_PER_REAL_MIN);

      if (!victim->desc)
        send_to_char(ch, "  (Linkless)\r\n");
      else
        send_to_char(ch, "\r\n");

      if (PRF_FLAGGED(victim, PRF_AFK))
        send_to_char(ch, "%s%s is afk right now, so %s may not respond to communication.%s\r\n", CBGRN(ch, C_NRM), GET_NAME(victim), HSSH(victim), CCNRM(ch, C_NRM));
    }
    else if (hours > 0)
      send_to_char(ch, "Last Logon: %s (%d days & %d hours ago.)\r\n", buf, hours/24, hours%24);
    else
      send_to_char(ch, "Last Logon: %s (0 hours & %d minutes ago.)\r\n",
                   buf, (int)(time(0) - victim->player.time.logon)/60);
  }

  if (has_mail(GET_IDNUM(victim)))
     act("$E$u has mail waiting.", FALSE, ch, 0, victim, TO_CHAR);
  else
     act("$E$u has no mail waiting.", FALSE, ch, 0, victim, TO_CHAR);

  if (PLR_FLAGGED(victim, PLR_DELETED))
    send_to_char (ch, "***DELETED***\r\n");

  if (!got_from_file && victim->desc != NULL && GET_LEVEL(ch) >= LVL_GOD) {
    protocol_t * prot = victim->desc->pProtocol;
    send_to_char(ch, "Client:  %s [%s]\r\n", prot->pVariables[eMSDP_CLIENT_ID]->pValueString, prot->pVariables[eMSDP_CLIENT_VERSION]->pValueString ? prot->pVariables[eMSDP_CLIENT_VERSION]->pValueString : "Unknown");
    send_to_char(ch, "Color:   %s\r\n", prot->pVariables[eMSDP_XTERM_256_COLORS]->ValueInt ? "Xterm" : (prot->pVariables[eMSDP_ANSI_COLORS]->ValueInt ? "Ansi" : "None"));
    send_to_char(ch, "MXP:     %s\r\n", prot->bMXP ? "Yes" : "No");
    send_to_char(ch, "Charset: %s\r\n", prot->bCHARSET ? "Yes" : "No");
    send_to_char(ch, "MSP:     %s\r\n", prot->bMSP ? "Yes" : "No");
    send_to_char(ch, "ATCP:    %s\r\n", prot->bATCP ? "Yes" : "No");
    send_to_char(ch, "MSDP:    %s\r\n", prot->bMSDP ? "Yes" : "No");
  }

  if (got_from_file)
    free_char (victim);
}

static bool get_zone_levels(zone_rnum znum, char *buf)
{
  /* Create a string for the level restrictions for this zone. */
  if ((zone_table[znum].min_level == -1) && (zone_table[znum].max_level == -1)) {
    sprintf(buf, "<Not Set!>");
    return FALSE;
  }

  if (zone_table[znum].min_level == -1) {
    sprintf(buf, "Up to level %d", zone_table[znum].max_level);
    return TRUE;
  }

  if (zone_table[znum].max_level == -1) {
    sprintf(buf, "Above level %d", zone_table[znum].min_level);
    return TRUE;
  }

  sprintf(buf, "Levels %d to %d", zone_table[znum].min_level, zone_table[znum].max_level);
  return TRUE;
}

static void append_area_text(char **buf, size_t *cap, size_t *len, const char *fmt, ...)
    __attribute__ ((format (printf, 4, 5)));

static void append_area_text(char **buf, size_t *cap, size_t *len, const char *fmt, ...)
{
  va_list args;
  int written;

  for (;;) {
    size_t avail = *cap - *len;

    va_start(args, fmt);
    written = vsnprintf(*buf + *len, avail, fmt, args);
    va_end(args);

    /* Retry on any truncation convention: Windows _vsnprintf returns -1,
     * bundled bsd-snprintf.c returns strlen() (up to avail - 1), and C99
     * vsnprintf returns >= avail. Requiring written + 1 < avail guarantees
     * an untruncated, NUL-terminated write on all three. */
    if (written >= 0 && (size_t)written + 1 < avail) {
      *len += (size_t)written;
      return;
    }

    if (written >= 0) {
      while (*cap - *len <= (size_t)written + 1)
        *cap *= 2;
    } else {
      *cap *= 2;
    }
    RECREATE(*buf, char, *cap);
  }
}

/* Zones that have been renamed, with the name longtime players knew them by.
 * Add a line here whenever a zone is renamed. */
static const struct {
  zone_vnum number;
  const char *name;
} former_zone_names[] = {
  { 26, "High Tower of Magic II" },
  { 40, "Mines of Moria" },
  { 41, "Mines of Moria" },
  { 51, "Drow City" },
  { 52, "City of Thalos" },
  { 55, "New Thalos II" },
  { 61, "Haon-Dor, Light Forest II" },
  { 64, "Rand's Tower" },
  { 70, "Sewer, First Level" },
  { 71, "Second Sewer" },
  { 72, "Sewer Maze" },
  { 73, "Tunnels in the Sewer" },
  { 186, "Newbie Zone" },
  { 277, "Shire" }
};

/** Find the name a zone had before it was renamed.
 * @param number The vnum of the zone.
 * @retval const char * The old name, or NULL if the zone was never renamed. */
static const char *former_zone_name(zone_vnum number)
{
  size_t i;

  for (i = 0; i < sizeof(former_zone_names) / sizeof(former_zone_names[0]); i++)
    if (former_zone_names[i].number == number)
      return former_zone_names[i].name;

  return NULL;
}

ACMD(do_areas)
{
  int i, hilev=-1, lolev=-1, zcount=0, lev_set;
  size_t len = 0, cap = 4096;
  char arg[MAX_INPUT_LENGTH], *second, lev_str[MAX_INPUT_LENGTH], *buf;
  bool show_zone = FALSE, overlap = FALSE, overlap_shown = FALSE;
  bool visited, visited_shown = FALSE;
  const char *old_name;

  one_argument(argument, arg);

  if (*arg) {
    /* There was an arg typed - check for level range */
    second = strchr(arg, '-');
    if (second) {
      /* Check for 1st value */
      if (second == arg)
        lolev = 0;
      else
        lolev = atoi(arg);

      /* Check for 2nd value */
      if (*(second+1) == '\0' || !isdigit(*(second+1)) )
        hilev = 100;
      else
        hilev = atoi(second+1);

    } else {
      /* No range - single number */
      lolev = atoi(arg);
      hilev = -1;  /* No high level - indicates single level */
    }
  }
  if (hilev != -1 && lolev > hilev) {
    /* Swap hi and lo lev if needed */
    i     = lolev;
    lolev = hilev;
    hilev = i;
  }
  CREATE(buf, char, cap);

  if (hilev != -1)
    append_area_text(&buf, &cap, &len, "Checking range: %s%d to %d%s\r\n", QYEL, lolev, hilev, QNRM);
  else if (lolev != -1)
    append_area_text(&buf, &cap, &len, "Checking level: %s%d%s\r\n", QYEL, lolev, QNRM);
  else
    append_area_text(&buf, &cap, &len, "Checking all areas.\r\n");

  for (i = 0; i <= top_of_zone_table; i++) {    /* Go through the whole zone table */
    show_zone = FALSE;
    overlap = FALSE;

    if (ZONE_FLAGGED(i, ZONE_GRID)) {           /* Is this zone 'on the grid' ?    */
      /* An unset min level (-1) counts as level 0. */
      int minlvl = ZONE_MINLVL(i) < 0 ? 0 : ZONE_MINLVL(i);

      if (lolev == -1) {
        /* No range supplied, show all zones */
        show_zone = TRUE;
      } else if ((hilev == -1) && (lolev >= ZONE_MINLVL(i)) && (lolev <= ZONE_MAXLVL(i))) {
        /* Single number supplied, it's in this zone's range */
        show_zone = TRUE;
      } else if (hilev != -1 &&
                 ((lolev >= ZONE_MINLVL(i) && hilev <= ZONE_MAXLVL(i)) ||
                  (ZONE_MAXLVL(i) >= minlvl && lolev <= minlvl && hilev >= ZONE_MAXLVL(i)))) {
        /* One range completely contains the other. A zone with no max level,
         * or a min above its max, never counts as contained. */
        show_zone = TRUE;
      } else if ((hilev != -1) && ((lolev >= ZONE_MINLVL(i) && lolev <= ZONE_MAXLVL(i)) || (hilev <= ZONE_MAXLVL(i) && hilev >= ZONE_MINLVL(i)))) {
        /* Range supplied, it overlaps this zone's range */
        show_zone = TRUE;
        overlap = TRUE;
      } else if (ZONE_MAXLVL(i) < 0 && (lolev >= ZONE_MINLVL(i))) {
        /* Max level not set for this zone, but specified min in range */
        show_zone = TRUE;
      } else if (ZONE_MAXLVL(i) < 0 && (hilev >= ZONE_MINLVL(i))) {
        /* Max level not set for this zone, so just display it as red */
        show_zone = TRUE;
        overlap = TRUE;
      }
    }

    if (show_zone) {
      if (overlap) overlap_shown = TRUE;
      visited = has_visited_zone(ch, zone_table[i].number);
      if (visited) visited_shown = TRUE;
      lev_set = get_zone_levels(i, lev_str);
      old_name = former_zone_name(zone_table[i].number);
      append_area_text(&buf, &cap, &len, "\tn(%3d)%s%s%-*s\tn %s%s\tn%s%s%s\r\n", ++zcount,
                 visited ? "*" : " ", overlap ? QRED : QCYN,
                 count_color_chars(zone_table[i].name)+30, zone_table[i].name,
                 lev_set ? "\tc" : "\tn", lev_set ? lev_str : "All Levels",
                 old_name ? " (was " : "", old_name ? old_name : "", old_name ? ")" : "");
    }
  }
  append_area_text(&buf, &cap, &len, "%s%d%s area%s found.\r\n", QYEL, zcount, QNRM, zcount == 1 ? "" : "s");

  if (visited_shown)
    append_area_text(&buf, &cap, &len, "You have been to the areas marked with a *.\r\n");

  if (overlap_shown) {
    append_area_text(&buf, &cap, &len, "Areas shown in \trred\tn may have some creatures outside the specified range.\r\n");
  }

  if (zcount == 0)
    send_to_char(ch, "No areas found.\r\n");
  else
    page_string(ch->desc, buf, TRUE);

  free(buf);
}

static bool list_scanned_chars(struct char_data * list, struct char_data * ch, int
distance, int door)
{
  char buf[MAX_STRING_LENGTH], buf2[MAX_STRING_LENGTH - 1];

  const char *how_far[] = {
    "close by",
    "a ways off",
    "far off to the"
  };

  struct char_data *i;
  int count = 0;
  *buf = '\0';

/* this loop is a quick, easy way to help make a grammatical sentence
   (i.e., "You see x, x, y, and z." with commas, "and", etc.) */

  for (i = list; i; i = i->next_in_room)

/* put any other conditions for scanning someone in this if statement -
   i.e., if (CAN_SEE(ch, i) && condition2 && condition3) or whatever */

    if (CAN_SEE(ch, i))
     count++;

  if (!count)
    return (FALSE);

  for (i = list; i; i = i->next_in_room) {

/* make sure to add changes to the if statement above to this one also, using
   or's to join them.. i.e.,
   if (!CAN_SEE(ch, i) || !condition2 || !condition3) */

    if (!CAN_SEE(ch, i))
      continue;
    if (!*buf)
      snprintf(buf, sizeof(buf), "You see %s", GET_NAME(i));
    else
      strncat(buf, GET_NAME(i), sizeof(buf) - strlen(buf) - 1);
    if (--count > 1)
      strncat(buf, ", ", sizeof(buf) - strlen(buf) - 1);
    else if (count == 1)
      strncat(buf, " and ", sizeof(buf) - strlen(buf) - 1);
    else {
      snprintf(buf2, sizeof(buf2), " %s %s.\r\n", how_far[distance], dirs[door]);
      strncat(buf, buf2, sizeof(buf) - strlen(buf) - 1);
    }

  }
  send_to_char(ch, "%s", buf);
  return (TRUE);
}

ACMD(do_scan)
{
  int door;
  bool found=FALSE;

  int range;
  int maxrange = 3;

  room_rnum scanned_room = IN_ROOM(ch);

  if (IS_AFFECTED(ch, AFF_BLIND)) {
    send_to_char(ch, "You can't see a damned thing, you're blind!\r\n");
    return;
  }

  for (door = 0; door < DIR_COUNT; door++) {
    for (range = 1; range<= maxrange; range++) {
      if (world[scanned_room].dir_option[door] && world[scanned_room].dir_option[door]->to_room != NOWHERE &&
       !IS_SET(world[scanned_room].dir_option[door]->exit_info, EX_CLOSED) &&
       !IS_SET(world[scanned_room].dir_option[door]->exit_info, EX_HIDDEN)) {
        scanned_room = world[scanned_room].dir_option[door]->to_room;
        if (IS_DARK(scanned_room) && !CAN_SEE_IN_DARK(ch, scanned_room)) {
          if (world[scanned_room].people)
            send_to_char(ch, "%s: It's too dark to see, but you can hear shuffling.\r\n", dirs[door]);
          else
            send_to_char(ch, "%s: It is too dark to see anything.\r\n", dirs[door]);
          found=TRUE;
        } else {
          if (world[scanned_room].people &&
              list_scanned_chars(world[scanned_room].people, ch, range - 1, door))
            found=TRUE;
        }
      }                  // end of if
      else
        break;
    }                    // end of range
    scanned_room = IN_ROOM(ch);
  }                      // end of directions
  if (!found) {
    send_to_char(ch, "You don't see anything nearby!\r\n");
  }
} // end of do_scan

/* A look into the next room, without going there. A failed look says so, and
 * never that the room is safe. */
ACMD(do_scout)
{
  char arg[MAX_INPUT_LENGTH];
  struct room_direction_data *exit;
  struct char_data *tch;
  struct obj_data *light;
  room_rnum room;
  int door, seen = 0;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_SCOUT)) {
    send_to_char(ch, "You have no idea how to scout ahead.\r\n");
    return;
  }
  if (FIGHTING(ch)) {
    send_to_char(ch, "You are too busy fighting!\r\n");
    return;
  }
  if (AFF_FLAGGED(ch, AFF_BLIND)) {
    send_to_char(ch, "You can't see a damned thing, you're blind!\r\n");
    return;
  }

  one_argument(argument, arg);

  if (!*arg) {
    send_to_char(ch, "Scout in which direction?\r\n");
    return;
  }
  if ((door = search_block(arg, dirs, FALSE)) < 0 &&
      (door = search_block(arg, autoexits, FALSE)) < 0) {
    send_to_char(ch, "That is not a direction.\r\n");
    return;
  }

  exit = door < DIR_COUNT ? EXIT(ch, door) : NULL;
  if (!exit || exit->to_room == NOWHERE || EXIT_FLAGGED(exit, EX_HIDDEN)) {
    send_to_char(ch, "There is no way to go in that direction.\r\n");
    return;
  }
  if (EXIT_FLAGGED(exit, EX_CLOSED)) {
    send_to_char(ch, "The way is closed, and you can't see past it.\r\n");
    return;
  }

  room = exit->to_room;
  act("$n peers carefully ahead.", TRUE, ch, 0, 0, TO_ROOM);
  WAIT_STATE(ch, PULSE_VIOLENCE);

  /* 101% is a complete failure */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_SCOUT)) {
    send_to_char(ch, "You can't get a good look.\r\n");
    return;
  }
  /* A light of your own shines in there too. */
  light = GET_EQ(ch, WEAR_LIGHT);
  if (IS_DARK(room) && !CAN_SEE_IN_DARK(ch, room) &&
      !(light && GET_OBJ_TYPE(light) == ITEM_LIGHT && GET_OBJ_VAL(light, 2))) {
    send_to_char(ch, "It is too dark there to get a good look.\r\n");
    return;
  }

  send_to_char(ch, "You scout %s: %s\r\n", dirs[door], world[room].name);
  if (ROOM_FLAGGED(room, ROOM_TRAP) || ROOM_FLAGGED(room, ROOM_DEATH))
    send_to_char(ch, "%sIt is a trap!  Going there could kill you.%s\r\n",
      CCRED(ch, C_NRM), CCNRM(ch, C_NRM));
  else
    send_to_char(ch, "You see no sign of a trap.\r\n");

  for (tch = world[room].people; tch; tch = tch->next_in_room) {
    if (!CAN_SEE(ch, tch))
      continue;
    seen++;
    send_to_char(ch, "  %s%s%s%s\r\n", GET_NAME(tch),
      mob_would_attack(tch, ch) ? CCRED(ch, C_NRM) : "",
      mob_would_attack(tch, ch) ? " would attack you on sight!" : "",
      CCNRM(ch, C_NRM));
  }
  if (!seen)
    send_to_char(ch, "You see nobody there.\r\n");
}

/* What anyone with an eye for it can tell about an item. The magic in it takes
 * the identify spell. */
ACMD(do_lore)
{
  char arg[MAX_INPUT_LENGTH], type[MAX_STRING_LENGTH];
  struct char_data *tmp;
  struct obj_data *obj;

  if (IS_NPC(ch) || !GET_SKILL(ch, SKILL_ARCANE_LORE)) {
    send_to_char(ch, "You don't know enough about such things.\r\n");
    return;
  }
  if (FIGHTING(ch)) {
    send_to_char(ch, "You have no time to study anything in the middle of a fight!\r\n");
    return;
  }

  one_argument(argument, arg);

  if (!*arg) {
    send_to_char(ch, "What do you want to know more about?\r\n");
    return;
  }
  if (!generic_find(arg, FIND_OBJ_INV | FIND_OBJ_EQUIP | FIND_OBJ_ROOM, ch, &tmp, &obj) || !obj) {
    send_to_char(ch, "You don't see that here.\r\n");
    return;
  }

  WAIT_STATE(ch, PULSE_VIOLENCE);

  /* 101% is a complete failure */
  if (rand_number(1, 101) > GET_SKILL(ch, SKILL_ARCANE_LORE)) {
    act("You can't recall anything useful about $p.", FALSE, ch, obj, 0, TO_CHAR);
    return;
  }

  sprinttype(GET_OBJ_TYPE(obj), item_types, type, sizeof(type));
  act("You recall what you know about $p:", FALSE, ch, obj, 0, TO_CHAR);
  send_to_char(ch, "Type: %s, Weight: %d, Value: %d\r\n", type, GET_OBJ_WEIGHT(obj), GET_OBJ_COST(obj));

  if (GET_OBJ_TYPE(obj) == ITEM_WEAPON) {
    int mastery = weapon_mastery(obj);

    send_to_char(ch, "Damage: %dd%d, %s, average %.1f\r\n", GET_OBJ_VAL(obj, 1), GET_OBJ_VAL(obj, 2),
      mastery == SKILL_SLASHING ? "slashing" : mastery == SKILL_PIERCING ? "piercing" : "bludgeoning",
      ((GET_OBJ_VAL(obj, 2) + 1) / 2.0) * GET_OBJ_VAL(obj, 1));
    send_to_char(ch, "Critical hit: %s\r\n", weapon_crit_type(obj)->name);
  } else if (GET_OBJ_TYPE(obj) == ITEM_ARMOR)
    send_to_char(ch, "Armor: %d\r\n", GET_OBJ_VAL(obj, 0));
}

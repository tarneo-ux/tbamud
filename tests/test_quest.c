/* Rescue quests need a living, stable captive and a living player.  A
 * captive left dying when the last guard falls can still be healed or
 * bandaged to finish the rescue.  Kills, heals and bandages count for the
 * side that made them: a charmed pet's master and the whole group, if they
 * are in the room. */
#include <limits.h>

#include "unity.h"
#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "dg_scripts.h"
#include "mud_event.h"
#include "fight.h"
#include "shop.h"
#include "warlock.h"
#include "feats.h"
#include "handler.h"
#include "spells.h"
#include "act.h"
#include "quest.h"
#include "comm.h"
#include "d20.h"

/* Globals defined strongly in test_stubs.c */
extern FILE *logfile;
extern struct room_data *world;
extern room_rnum top_of_world;
extern struct index_data *mob_index;
extern mob_rnum top_of_mobt;
extern room_rnum r_mortal_start_room;

/* db.c is not linked, so the quest table lives here. */
struct aq_data *aquest_table = NULL;
qst_rnum total_quests = 0;
struct message_list fight_messages[MAX_MESSAGES];
byte saving_throws(int class_num, int type, int level)
{ (void)class_num; (void)type; (void)level; return 100; }

/* generic_complete_quest() refers to these; the fixture quests reward no
 * gold, experience or object, so none of them is reached. */
obj_rnum real_object(obj_vnum vnum) { (void)vnum; return NOTHING; }
struct obj_data *read_object(obj_vnum nr, int type) { (void)nr; (void)type; return NULL; }
void gain_exp(struct char_data *ch, int gain) { (void)ch; (void)gain; }
int backstab_mult(int level) { (void)level; return 2; }
int increase_gold(struct char_data *ch, int amt) { (void)ch; return amt; }

/* The fixture controls scripts and movement, and stubs shops and mobile memory. */
mob_rnum real_mobile(mob_vnum vnum) { (void)vnum; return NOBODY; }
int ok_damage_shopkeeper(struct char_data *ch, struct char_data *victim)
{ (void)ch; (void)victim; return TRUE; }
int damage_mtrigger(struct char_data *ch, struct char_data *victim, int dam, int attacktype)
{ (void)ch; (void)victim; (void)attacktype; return dam; }
static room_rnum death_script_room;
static room_rnum death_script_killer_room;
static void (*death_script)(struct char_data *victim);
static void (*death_announcement_script)(struct char_data *victim);

char *act(const char *str, int hide_invisible, struct char_data *ch,
          struct obj_data *obj, void *vict_obj, int type)
{
  if (death_announcement_script && type == TO_ROOM && !strcmp(str, "$n is dead!  R.I.P."))
    death_announcement_script(ch);
  return NULL;
}

int death_mtrigger(struct char_data *ch, struct char_data *killer)
{
  if (death_script)
    death_script(ch);
  if (death_script_room != NOWHERE) {
    char_from_room(ch);
    char_to_room(ch, death_script_room);
  }
  if (death_script_killer_room != NOWHERE) {
    char_from_room(killer);
    char_to_room(killer, death_script_killer_room);
  }
  return TRUE;
}
int remove_otrigger(struct obj_data *obj, struct char_data *ch)
{ (void)obj; (void)ch; return TRUE; }
void remember(struct char_data *ch, struct char_data *victim)
{ (void)ch; (void)victim; }

/* The movement path is real. The fixture supplies ordinary rooms and lets
 * an entry trigger reject a move after the character changes rooms. */
static struct zone_data test_zones[2];
struct zone_data *zone_table = test_zones;
static struct char_data *fleeing_mob;
static bool reject_entry;
static struct char_data *recall_pet;
static struct char_data *guard_killed_by_cast_trigger;
static struct char_data *guard_attacked_by_caster;
static struct char_data *guard_killed_by_consume_trigger;
int leave_mtrigger(char_data *ch, int dir)
{
  TEST_ASSERT_EQUAL_PTR_MESSAGE(fleeing_mob, ch, "unexpected movement during combat");
  return TRUE;
}
int leave_wtrigger(room_data *room, char_data *ch, int dir) { return TRUE; }
int leave_otrigger(room_data *room, char_data *ch, int dir) { return TRUE; }
int entry_mtrigger(char_data *ch) { return TRUE; }
void fight_mtrigger(struct char_data *ch) {}
void hitprcnt_mtrigger(struct char_data *ch) {}
int enter_wtrigger(room_data *room, char_data *ch, int dir)
{
  if (reject_entry) {
    reject_entry = FALSE;
    return FALSE;
  }
  return TRUE;
}
void entry_memory_mtrigger(char_data *ch) {}
int House_can_enter(struct char_data *ch, room_vnum house) { return TRUE; }
int find_eq_pos(struct char_data *ch, struct obj_data *obj, char *arg) { return -1; }
bool can_equip_obj(struct obj_data *obj) { return FALSE; }

struct obj_data *create_obj(void)
{
  struct obj_data *obj = calloc(1, sizeof(*obj));

  TEST_ASSERT_NOT_NULL(obj);
  obj->next = object_list;
  object_list = obj;
  return obj;
}

enum { CELL, HALL };                   /* room rnums */
enum { CAPTIVE, GUARD, PET };          /* mob rnums */

#define Q_KILL    9   /* kill the guard */
#define Q_RESCUE 10   /* save the captive */
#define Q_CLEAR  11   /* clear the target room */
#define Q_FIND   12   /* find the captive */

static char empty[] = "";
static struct room_data rooms[2];
static struct index_data mobs[3];
static struct aq_data quests[2];
static struct char_data *made[16];
static int num_made;

static void init_quest(struct aq_data *q, qst_vnum vnum, int type, int target)
{
  q->vnum = vnum;
  q->name = q->desc = q->info = q->done = q->quit = empty;
  q->type = type;
  q->qm = NOBODY;
  q->target = target;
  q->prereq = NOTHING;
  q->value[4] = -1;  /* no time limit */
  q->value[6] = 1;   /* quantity */
  q->obj_reward = NOTHING;
  q->prev_quest = NOTHING;
  q->next_quest = NOTHING;
}

static struct char_data *new_char(void)
{
  struct char_data *ch = calloc(1, sizeof(*ch));

  TEST_ASSERT_NOT_NULL(ch);
  TEST_ASSERT_TRUE(num_made < (int)(sizeof(made) / sizeof(made[0])));
  made[num_made++] = ch;
  ch->next = character_list;
  character_list = ch;
  IN_ROOM(ch) = NOWHERE;
  GET_POS(ch) = POS_STANDING;
  return ch;
}

/* A player with no quest yet, so placing them completes nothing. */
static struct char_data *new_player(room_rnum room)
{
  struct char_data *ch = new_char();

  ch->player_specials = calloc(1, sizeof(*ch->player_specials));
  TEST_ASSERT_NOT_NULL(ch->player_specials);
  clear_quest(ch);
  char_to_room(ch, room);
  return ch;
}

static struct char_data *new_mob(mob_rnum nr, room_rnum room)
{
  struct char_data *mob = new_char();

  SET_BIT_AR(MOB_FLAGS(mob), MOB_ISNPC);
  mob->nr = nr;
  mob->player_specials = &dummy_mob;
  mob_index[nr].number++;
  char_to_room(mob, room);
  return mob;
}

static struct char_data *new_pet(struct char_data *master, room_rnum room)
{
  struct char_data *pet = new_mob(PET, room);

  SET_BIT_AR(AFF_FLAGS(pet), AFF_CHARM);
  pet->master = master;
  return pet;
}

static void give_quest(struct char_data *ch, qst_vnum vnum)
{
  set_quest(ch, real_quest(vnum));
}

/* What extract_char() does to a mob before die() runs the checks. */
static void kill_mob(struct char_data *mob)
{
  SET_BIT_AR(MOB_FLAGS(mob), MOB_NOTDEADYET);
}

/* The rescue check die() runs for the holder once mob has died. */
static void holder_sees_death(struct char_data *holder, struct char_data *mob)
{
  kill_mob(mob);
  autoquest_trigger_check(holder, mob, NULL, AQ_MOB_SAVE);
}

static void assert_rescued(struct char_data *holder)
{
  TEST_ASSERT_EQUAL_INT(NOTHING, GET_QUEST(holder));
  TEST_ASSERT_TRUE(is_complete(holder, Q_RESCUE));
}

static void assert_not_rescued(struct char_data *holder)
{
  TEST_ASSERT_EQUAL_INT(Q_RESCUE, GET_QUEST(holder));
  TEST_ASSERT_FALSE(is_complete(holder, Q_RESCUE));
}

void setUp(void)
{
  /* Log to stdout, not stderr.  make test sends both to one file, and
   * stdout is buffered there while stderr is not, so a line logged to
   * stderr (a player's death, say) can land in the middle of a Unity
   * result line and drop that test from the JUnit report.  On stdout it
   * comes out in order, and Unity prints a passing test's result line
   * whole once the test is over. */
  logfile = stdout;
  death_script_room = NOWHERE;
  death_script_killer_room = NOWHERE;
  death_script = NULL;
  death_announcement_script = NULL;
  fleeing_mob = NULL;
  reject_entry = FALSE;
  recall_pet = NULL;
  guard_killed_by_cast_trigger = NULL;
  guard_attacked_by_caster = NULL;
  guard_killed_by_consume_trigger = NULL;
  memset(spell_info, 0, (TOP_SPELL_DEFINE + 1) * sizeof(*spell_info));

  memset(rooms, 0, sizeof(rooms));
  rooms[CELL].number = 3001;
  rooms[CELL].name = "cell";
  rooms[HALL].number = 3002;
  rooms[HALL].name = "hall";
  world = rooms;
  top_of_world = HALL;

  memset(mobs, 0, sizeof(mobs));
  mobs[CAPTIVE].vnum = 200;
  mobs[GUARD].vnum = 300;
  mobs[PET].vnum = 400;
  mob_index = mobs;
  top_of_mobt = PET;

  memset(quests, 0, sizeof(quests));
  init_quest(&quests[0], Q_RESCUE, AQ_MOB_SAVE, 200);
  aquest_table = quests;
  total_quests = 1;

  group_list = create_list();
  num_made = 0;
}

void tearDown(void)
{
  int n;
  struct obj_data *obj;

  for (n = 0; n < num_made; n++)
    leave_group(made[n]);
  free_list(group_list);
  extract_pending_chars();
  character_list = NULL;
  combat_list = NULL;
  for (n = 0; n < num_made; n++) {
    struct char_data *ch = made[n];

    if (ch->player_specials != &dummy_mob) {
      free(ch->player_specials->saved.completed_quests);
      free(ch->player_specials);
    }
    free(ch);
  }
  while ((obj = object_list)) {
    object_list = obj->next;
    free(obj->name);
    free(obj->description);
    free(obj->short_description);
    free(obj);
  }
  num_made = 0;
  world = NULL;
  top_of_world = 0;
  mob_index = NULL;
  top_of_mobt = 0;
  aquest_table = NULL;
  total_quests = 0;
  logfile = NULL;
}

static void test_rescue_completes_when_the_captive_is_left_alive(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_rescued(holder);
}

static void test_rescue_waits_while_a_captor_lives(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);

  new_mob(GUARD, CELL);
  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_not_rescued(holder);
}

static void test_rescue_needs_the_captive_in_the_room(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);

  new_mob(CAPTIVE, HALL);
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_not_rescued(holder);
}

static void test_a_player_death_does_not_complete_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *victim = new_player(CELL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  GET_POS(victim) = POS_DEAD;
  SET_BIT_AR(PLR_FLAGS(victim), PLR_NOTDEADYET);
  autoquest_trigger_check(holder, victim, NULL, AQ_MOB_SAVE);
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_an_npc_death_in_another_room_does_not_complete_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, HALL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_a_missing_kill_victim_does_not_complete_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  autoquest_trigger_check(holder, NULL, NULL, AQ_MOB_SAVE);
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void kill_cell_guard(struct char_data *holder)
{
  struct char_data *guard = new_mob(GUARD, CELL);
  guard->player.name = guard->player.short_descr = "guard";
  GET_HIT(guard) = GET_MAX_HIT(guard) = 10;
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, guard, 30, TYPE_HIT));
  TEST_ASSERT_TRUE(DEAD(guard));
  TEST_ASSERT_EQUAL_INT(death_script_room == NOWHERE ? CELL : death_script_room, IN_ROOM(guard));
}

static void test_moving_the_dying_guard_preserves_a_local_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);

  death_script_room = HALL;
  kill_cell_guard(holder);
  TEST_ASSERT_EQUAL_INT(CELL, IN_ROOM(holder));
  assert_rescued(holder);
}

static void test_death_script_cannot_transfer_a_rescue_to_its_destination(void)
{
  struct char_data *holder = new_player(CELL);
  new_mob(CAPTIVE, HALL);
  give_quest(holder, Q_RESCUE);
  death_script_room = HALL;
  death_script_killer_room = HALL;

  kill_cell_guard(holder);
  TEST_ASSERT_EQUAL_INT(HALL, IN_ROOM(holder));
  assert_not_rescued(holder);
}

static void give_room_clear_quest(struct char_data *holder, room_rnum target)
{
  init_quest(&quests[0], Q_CLEAR, AQ_ROOM_CLEAR, GET_ROOM_VNUM(target));
  give_quest(holder, Q_CLEAR);
}

static void test_local_kill_completes_a_room_clear(void)
{
  struct char_data *holder = new_player(CELL);
  give_room_clear_quest(holder, CELL);

  kill_cell_guard(holder);
  TEST_ASSERT_TRUE(is_complete(holder, Q_CLEAR));
}

static void test_moving_only_the_dying_guard_preserves_a_room_clear(void)
{
  struct char_data *holder = new_player(CELL);
  give_room_clear_quest(holder, CELL);
  death_script_room = HALL;

  kill_cell_guard(holder);
  TEST_ASSERT_EQUAL_INT(CELL, IN_ROOM(holder));
  TEST_ASSERT_TRUE(is_complete(holder, Q_CLEAR));
}

static void test_moving_only_the_killer_to_an_empty_target_room_gives_no_clear(void)
{
  struct char_data *holder = new_player(CELL);
  give_room_clear_quest(holder, HALL);
  death_script_killer_room = HALL;

  kill_cell_guard(holder);
  TEST_ASSERT_EQUAL_INT(HALL, IN_ROOM(holder));
  TEST_ASSERT_EQUAL_INT(Q_CLEAR, GET_QUEST(holder));
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_killer_brought_to_the_death_room_by_a_script_gets_no_clear(void)
{
  struct char_data *holder = new_player(HALL);
  give_room_clear_quest(holder, CELL);
  death_script_killer_room = CELL;

  kill_cell_guard(holder);
  TEST_ASSERT_EQUAL_INT(CELL, IN_ROOM(holder));
  TEST_ASSERT_EQUAL_INT(Q_CLEAR, GET_QUEST(holder));
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_a_living_pet_does_not_complete_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_pet(holder, CELL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  autoquest_trigger_check(holder, pet, NULL, AQ_MOB_SAVE);
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_rescue_kill_check_rejects_a_dead_charmed_pet(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_pet(holder, CELL);
  struct char_data *captive = new_mob(CAPTIVE, CELL);

  GET_HIT(captive) = GET_MAX_HIT(captive) = 10;
  give_quest(holder, Q_RESCUE);
  kill_mob(pet);
  TEST_ASSERT_TRUE(is_player_pet(pet));
  TEST_ASSERT_FALSE(pet->mob_specials.fought_as_player_pet);
  check_rescue_on_kill(holder, pet, CELL);
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_rescue_trigger_rejects_a_dead_former_pet(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *former_pet = new_mob(PET, CELL);
  struct char_data *captive = new_mob(CAPTIVE, CELL);

  GET_HIT(captive) = GET_MAX_HIT(captive) = 10;
  give_quest(holder, Q_RESCUE);
  former_pet->mob_specials.fought_as_player_pet = TRUE;
  kill_mob(former_pet);
  TEST_ASSERT_FALSE(is_player_pet(former_pet));
  autoquest_trigger_check(holder, former_pet, NULL, AQ_MOB_SAVE);
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_rescue_fails_when_the_captive_died_first(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);

  kill_mob(new_mob(CAPTIVE, CELL));
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_not_rescued(holder);
}

static void test_killing_a_copy_of_the_captive_is_no_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *captive = new_mob(CAPTIVE, CELL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, captive);
  assert_not_rescued(holder);
}

static void test_a_dying_captive_does_not_count(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);

  GET_POS(new_mob(CAPTIVE, CELL)) = POS_MORTALLYW;
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_not_rescued(holder);
}

static void test_a_stunned_captive_still_counts(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);

  GET_POS(new_mob(CAPTIVE, CELL)) = POS_STUNNED;
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_rescued(holder);
}

static void test_a_players_pet_may_stay_with_the_captive(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);

  new_mob(CAPTIVE, CELL);
  new_pet(holder, CELL);
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_rescued(holder);
}

static void test_a_captors_charmed_minion_blocks_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);

  new_mob(CAPTIVE, CELL);
  new_pet(guard, CELL);
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_not_rescued(holder);
}

static struct char_data *new_combat_pet(struct char_data *owner)
{
  static char name[] = "pet";
  struct char_data *pet = new_mob(PET, IN_ROOM(owner));
  struct affected_type charm;

  pet->player.name = pet->player.short_descr = name;
  GET_HIT(pet) = GET_MAX_HIT(pet) = 10;
  add_follower(pet, owner);
  new_affect(&charm);
  charm.spell = SPELL_CHARM;
  charm.duration = 10;
  SET_BIT_AR(charm.bitvector, AFF_CHARM);
  affect_to_char(pet, &charm);
  TEST_ASSERT_TRUE(AFF_FLAGGED(pet, AFF_CHARM));
  return pet;
}

static void test_killing_another_players_charmed_pet_does_not_complete_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *owner = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  TEST_ASSERT_TRUE(DEAD(pet));
  assert_not_rescued(holder);
  /* Death removed the charm. The public trigger can still see the victim. */
  TEST_ASSERT_FALSE(is_player_pet(pet));
  autoquest_trigger_check(holder, pet, NULL, AQ_MOB_SAVE);
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_killing_a_pet_after_the_owners_first_hit_does_not_complete_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  TEST_ASSERT_EQUAL_INT(1, damage(holder, pet, 1, TYPE_HIT));
  TEST_ASSERT_FALSE(DEAD(pet));
  TEST_ASSERT_FALSE(AFF_FLAGGED(pet, AFF_CHARM));
  TEST_ASSERT_NULL(pet->master);
  assert_not_rescued(holder);

  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  TEST_ASSERT_TRUE(DEAD(pet));
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_a_former_pet_counts_in_a_later_fight(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *former_pet = new_combat_pet(owner);
  struct char_data *holder = new_player(CELL);

  new_mob(CAPTIVE, CELL);
  TEST_ASSERT_EQUAL_INT(1, damage(owner, former_pet, 1, TYPE_HIT));
  /* A successful flee moves the owner and disengages their opponent. */
  char_from_room(owner);
  char_to_room(owner, HALL);
  stop_fighting(former_pet);

  give_quest(holder, Q_RESCUE);
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, former_pet, 30, TYPE_HIT));
  assert_rescued(holder);
}

static void test_rescuing_a_former_pets_owner_does_not_make_its_death_count(void)
{
  char argument[] = "owner";
  struct char_data *owner = new_player(CELL);
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);
  struct char_data *captive = new_mob(CAPTIVE, CELL);

  owner->player.name = "owner";
  holder->player.name = "ally";
  captive->player.name = captive->player.short_descr = "captive";
  GET_HIT(captive) = GET_MAX_HIT(captive) = 10;
  SET_SKILL(holder, SKILL_RESCUE, 101);
  give_quest(holder, Q_RESCUE);

  TEST_ASSERT_EQUAL_INT(1, damage(owner, pet, 1, TYPE_HIT));
  TEST_ASSERT_NULL(pet->master);
  TEST_ASSERT_EQUAL_PTR(owner, FIGHTING(pet));
  do_rescue(holder, argument, 0, 0);
  TEST_ASSERT_NULL(FIGHTING(owner));
  TEST_ASSERT_EQUAL_PTR(pet, FIGHTING(holder));
  TEST_ASSERT_EQUAL_PTR(holder, FIGHTING(pet));

  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_a_downed_former_pet_still_being_attacked_does_not_count(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  TEST_ASSERT_EQUAL_INT(14, damage(holder, pet, 14, TYPE_HIT));
  TEST_ASSERT_NULL(FIGHTING(pet));
  TEST_ASSERT_EQUAL_PTR(pet, FIGHTING(holder));
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_not_rescued(holder);
}

static struct char_data *down_pet_while_fighting_another_mob(struct char_data *owner, int hit)
{
  struct char_data *pet = new_combat_pet(owner);
  /* Another player's charmed pet can remain when the room is clear. */
  struct char_data *opponent = new_pet(new_player(CELL), CELL);
  opponent->player.name = opponent->player.short_descr = "opponent";
  GET_HIT(opponent) = GET_MAX_HIT(opponent) = 10;

  TEST_ASSERT_EQUAL_INT(1, damage(owner, opponent, 1, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(hit, damage(owner, pet, hit, TYPE_HIT));
  TEST_ASSERT_EQUAL_PTR(opponent, FIGHTING(owner));
  TEST_ASSERT_TRUE(is_player_pet(opponent));
  TEST_ASSERT_NULL(FIGHTING(pet));
  TEST_ASSERT_NULL(pet->master);
  return pet;
}

static void test_finishing_a_stunned_pet_while_fighting_another_mob_does_not_count(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet;

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  pet = down_pet_while_fighting_another_mob(holder, 10);
  TEST_ASSERT_EQUAL_INT(POS_STUNNED, GET_POS(pet));
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_returning_to_finish_a_dying_pet_does_not_count(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  TEST_ASSERT_EQUAL_INT(14, damage(holder, pet, 14, TYPE_HIT));
  char_from_room(holder);
  char_to_room(holder, HALL);
  char_from_room(holder);
  char_to_room(holder, CELL);
  TEST_ASSERT_EQUAL_INT(POS_MORTALLYW, GET_POS(pet));
  TEST_ASSERT_NULL(FIGHTING(holder));
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_recovered_idle_former_pet_counts_in_a_new_fight(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *pet = down_pet_while_fighting_another_mob(owner, 14);
  struct char_data *holder = new_player(CELL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  TEST_ASSERT_EQUAL_INT(POS_MORTALLYW, GET_POS(pet));
  mag_points(20, holder, pet, SPELL_HEAL, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(pet));
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_rescued(holder);
}

static void test_healing_a_pet_with_an_active_attacker_preserves_the_fight(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *healer = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  TEST_ASSERT_EQUAL_INT(14, damage(holder, pet, 14, TYPE_HIT));
  mag_points(20, healer, pet, SPELL_HEAL, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(pet));
  TEST_ASSERT_EQUAL_PTR(pet, FIGHTING(holder));
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_not_rescued(holder);
}

/* mtransform loads a fresh prototype before copying the ongoing fight. */
struct char_data *read_mobile(mob_vnum vnum, int type)
{
  struct char_data *mob;

  TEST_ASSERT_EQUAL_INT(VIRTUAL, type);
  TEST_ASSERT_EQUAL_INT(mob_index[GUARD].vnum, vnum);
  mob = new_char();
  SET_BIT_AR(MOB_FLAGS(mob), MOB_ISNPC);
  mob->nr = GUARD;
  mob->player.name = mob->player.short_descr = "guard";
  mob->player_specials = &dummy_mob;
  mob_index[GUARD].number++;
  return mob;
}

void script_vlog(const char *format, va_list args)
{
  (void)format; (void)args;
  TEST_FAIL_MESSAGE("unexpected script error");
}

static void test_a_former_pet_transformed_during_the_fight_does_not_count(void)
{
  char argument[] = "300";
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  TEST_ASSERT_EQUAL_INT(1, damage(holder, pet, 1, TYPE_HIT));
  do_mtransform(pet, argument, 0, 0);
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_not_rescued(holder);
  free(pet->player.name);
  free(pet->player.short_descr);
}

static void test_a_bashed_pet_stays_stunned_until_it_recovers(void)
{
  char target[] = "pet";
  struct char_data *owner = new_player(CELL);
  struct char_data *holder = new_player(CELL);
  struct char_data *opponent = new_pet(holder, CELL);
  struct char_data *pet = new_combat_pet(owner);
  struct obj_data *weapon = create_obj();

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  GET_HIT(pet) = 1;
  set_fighting(owner, opponent);
  IN_ROOM(weapon) = NOWHERE;
  GET_OBJ_TYPE(weapon) = ITEM_WEAPON;
  equip_char(owner, weapon, WEAR_WIELD);
  /* Sure to land unless the attack roll is a 1, which this seed's is not. */
  SET_SKILL(owner, SKILL_BASH, 101);
  owner->real_abils.str = owner->aff_abils.str = 10;
  GET_SIZE(owner) = SIZE_COLOSSAL;
  GET_HITROLL(owner) = 40;
  circle_srandom(3);
  do_bash(owner, target, 0, 0);
  TEST_ASSERT_EQUAL_PTR(weapon, unequip_char(owner, WEAR_WIELD));

  TEST_ASSERT_EQUAL_PTR(opponent, FIGHTING(owner));
  TEST_ASSERT_NULL(FIGHTING(pet));
  TEST_ASSERT_EQUAL_INT(0, GET_HIT(pet));
  TEST_ASSERT_EQUAL_INT(POS_STUNNED, GET_POS(pet));
  TEST_ASSERT_TRUE(pet->mob_specials.fought_as_player_pet);
  mag_points(20, holder, pet, SPELL_HEAL, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(pet));
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_rescued(holder);
}

static void test_a_dead_holder_is_not_rewarded(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  SET_BIT_AR(PLR_FLAGS(holder), PLR_NOTDEADYET);
  holder_sees_death(holder, guard);
  assert_not_rescued(holder);
}

static struct char_data *earthquake_target(mob_rnum nr, int hit_points)
{
  struct char_data *mob = new_mob(nr, CELL);

  mob->player.name = mob->player.short_descr = nr == CAPTIVE ? "captive" : "guard";
  GET_HIT(mob) = GET_MAX_HIT(mob) = hit_points;
  /* No jumping clear, so that an earthquake kills the weak outright. */
  GET_SAVE(mob, SAVE_REF) = -50;
  return mob;
}

static void test_earthquake_kills_guard_before_captive(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *captive = earthquake_target(CAPTIVE, 1);
  struct char_data *guard = earthquake_target(GUARD, 1);

  /* Each new arrival is added at the head of the room list. */
  give_quest(holder, Q_RESCUE);
  mag_areas(30, holder, SPELL_EARTHQUAKE, 1);
  TEST_ASSERT_TRUE(DEAD(guard));
  TEST_ASSERT_TRUE(DEAD(captive));
  assert_not_rescued(holder);
}

static void test_earthquake_kills_captive_before_guard(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = earthquake_target(GUARD, 1);
  struct char_data *captive = earthquake_target(CAPTIVE, 1);

  give_quest(holder, Q_RESCUE);
  mag_areas(30, holder, SPELL_EARTHQUAKE, 1);
  TEST_ASSERT_TRUE(DEAD(captive));
  TEST_ASSERT_TRUE(DEAD(guard));
  assert_not_rescued(holder);
}

static void load_replacement_captive(struct char_data *victim)
{
  if (GET_MOB_RNUM(victim) == CAPTIVE)
    earthquake_target(CAPTIVE, 100);
}

static void test_a_replacement_captive_cannot_survive_for_the_original(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *captive = earthquake_target(CAPTIVE, 1);

  earthquake_target(GUARD, 1);
  give_quest(holder, Q_RESCUE);
  death_script = load_replacement_captive;
  mag_areas(30, holder, SPELL_EARTHQUAKE, 1);
  TEST_ASSERT_TRUE(DEAD(captive));
  TEST_ASSERT_EQUAL_INT(100, GET_HIT(world[CELL].people));
  assert_not_rescued(holder);
}

static void test_a_replacement_loaded_before_the_guard_dies_cannot_count(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = earthquake_target(GUARD, 1);
  struct char_data *captive = earthquake_target(CAPTIVE, 1);

  give_quest(holder, Q_RESCUE);
  death_script = load_replacement_captive;
  mag_areas(30, holder, SPELL_EARTHQUAKE, 1);
  TEST_ASSERT_TRUE(DEAD(guard));
  TEST_ASSERT_TRUE(DEAD(captive));
  TEST_ASSERT_EQUAL_INT(100, GET_HIT(world[CELL].people));
  assert_not_rescued(holder);
}

static void test_one_earthquake_advances_one_goal_when_the_captive_survives(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *first_captive = earthquake_target(CAPTIVE, 100);
  struct char_data *second_captive = earthquake_target(CAPTIVE, 100);
  struct char_data *dead_captive = earthquake_target(CAPTIVE, 1);
  struct char_data *first = earthquake_target(GUARD, 1);
  struct char_data *second = earthquake_target(GUARD, 1);

  QST_QUANTITY(0) = 2;
  give_quest(holder, Q_RESCUE);
  mag_areas(30, holder, SPELL_EARTHQUAKE, 1);
  TEST_ASSERT_TRUE(DEAD(first));
  TEST_ASSERT_TRUE(DEAD(second));
  TEST_ASSERT_TRUE(DEAD(dead_captive));
  TEST_ASSERT_TRUE(GET_HIT(first_captive) > 0);
  TEST_ASSERT_TRUE(GET_HIT(second_captive) > 0);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_killing_a_guard_completes_a_legacy_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);

  new_mob(CAPTIVE, CELL);
  QST_QUANTITY(0) = INT_MIN;
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_rescued(holder);
}

static void test_visiting_a_room_completes_a_quest_with_a_nonpositive_count(void)
{
  const int quantities[] = {INT_MIN, -1, 0};
  size_t i;

  init_quest(&quests[0], 11, AQ_ROOM_FIND, rooms[CELL].number);
  QST_POINTS(0) = 7;
  for (i = 0; i < sizeof(quantities) / sizeof(quantities[0]); i++) {
    struct char_data *holder = new_player(HALL);

    QST_QUANTITY(0) = quantities[i];
    give_quest(holder, QST_NUM(0));
    char_from_room(holder);
    char_to_room(holder, CELL);
    TEST_ASSERT_EQUAL_INT(NOTHING, GET_QUEST(holder));
    TEST_ASSERT_EQUAL_INT(0, GET_QUEST_COUNTER(holder));
    TEST_ASSERT_TRUE(is_complete(holder, QST_NUM(0)));
    TEST_ASSERT_EQUAL_INT(7, GET_QUESTPOINTS(holder));
  }
}

static void test_room_quest_rewards_only_the_last_goal(void)
{
  struct char_data *holder = new_player(CELL);

  init_quest(&quests[0], 11, AQ_ROOM_FIND, rooms[CELL].number);
  QST_QUANTITY(0) = 2;
  QST_POINTS(0) = 7;
  give_quest(holder, QST_NUM(0));
  autoquest_trigger_check(holder, NULL, NULL, AQ_ROOM_FIND);
  TEST_ASSERT_EQUAL_INT(QST_NUM(0), GET_QUEST(holder));
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
  TEST_ASSERT_EQUAL_INT(0, GET_QUESTPOINTS(holder));
  autoquest_trigger_check(holder, NULL, NULL, AQ_ROOM_FIND);
  TEST_ASSERT_TRUE(is_complete(holder, QST_NUM(0)));
  TEST_ASSERT_EQUAL_INT(7, GET_QUESTPOINTS(holder));
}

/* A captive left incapacitated, as by an earthquake that also killed the
 * last guard. */
static struct char_data *new_dying_captive(room_rnum room)
{
  static char name[] = "captive";
  struct char_data *captive = new_mob(CAPTIVE, room);

  captive->player.name = name;
  GET_MAX_HIT(captive) = 20;
  GET_HIT(captive) = -4;
  GET_POS(captive) = POS_INCAP;
  return captive;
}

static void test_healing_a_captive_left_dying_finishes_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);
  struct char_data *captive = new_dying_captive(CELL);

  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_not_rescued(holder);

  /* cure critic heals at least 11, so the captive ends up standing. */
  mag_points(20, holder, captive, SPELL_CURE_CRITIC, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(captive));
  assert_rescued(holder);
}

static void test_a_heal_that_leaves_the_captive_dying_finishes_nothing(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *captive = new_dying_captive(CELL);

  GET_HIT(captive) = -10;
  update_pos(captive);
  give_quest(holder, Q_RESCUE);
  circle_srandom(3);  /* The first level-zero Cure Light restores 7 HP. */

  mag_points(0, holder, captive, SPELL_CURE_LIGHT, 0);
  TEST_ASSERT_EQUAL_INT(POS_INCAP, GET_POS(captive));
  assert_not_rescued(holder);
}

static void test_bandaging_a_captive_left_dying_finishes_the_rescue(void)
{
  char arg[] = "captive";
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);
  struct char_data *captive = new_dying_captive(CELL);

  /* The roll is rand_number(1, 101), so 101 never fails. */
  SET_SKILL(holder, SKILL_BANDAGE, 101);
  holder->aff_abils.wis = 10;
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_not_rescued(holder);

  do_bandage(holder, arg, 0, 0);
  TEST_ASSERT_EQUAL_INT(POS_STUNNED, GET_POS(captive));
  assert_rescued(holder);
}

/* Treating minor injuries in a clear room leaves the quest open. */
static void test_healing_a_captive_that_was_not_dying_finishes_nothing(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *captive = new_mob(CAPTIVE, CELL);

  GET_MAX_HIT(captive) = 20;
  GET_HIT(captive) = 5;
  give_quest(holder, Q_RESCUE);
  mag_points(20, holder, captive, SPELL_CURE_CRITIC, 0);
  assert_not_rescued(holder);
}

/* The holder's own pet, left dying in a cell someone else cleared. */
static struct char_data *new_dying_pet(struct char_data *master, room_rnum room)
{
  static char name[] = "pet";
  struct char_data *pet = new_pet(master, room);

  pet->player.name = name;
  GET_MAX_HIT(pet) = 20;
  GET_HIT(pet) = -4;
  GET_POS(pet) = POS_INCAP;
  return pet;
}

/* A pet may stay with the captive, so healing one changes nothing about the
 * rescue; only the captive's own recovery can finish it. */
static void test_healing_a_dying_pet_finishes_nothing(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_dying_pet(holder, CELL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  mag_points(20, holder, pet, SPELL_CURE_CRITIC, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(pet));
  assert_not_rescued(holder);
}

static void test_bandaging_a_dying_pet_finishes_nothing(void)
{
  char arg[] = "pet";
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_dying_pet(holder, CELL);

  new_mob(CAPTIVE, CELL);
  SET_SKILL(holder, SKILL_BANDAGE, 101);
  holder->aff_abils.wis = 10;
  give_quest(holder, Q_RESCUE);
  do_bandage(holder, arg, 0, 0);
  TEST_ASSERT_EQUAL_INT(POS_STUNNED, GET_POS(pet));
  assert_not_rescued(holder);
}

static struct char_data *new_pending_corpse(room_rnum room)
{
  static char name[] = "guard";
  struct char_data *corpse = new_mob(GUARD, room);

  corpse->player.name = name;
  GET_MAX_HIT(corpse) = 20;
  GET_HIT(corpse) = -11;
  GET_POS(corpse) = POS_DEAD;
  kill_mob(corpse);
  return corpse;
}

static void test_healing_a_pending_corpse_finishes_nothing(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *corpse = new_pending_corpse(CELL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);

  /* A healing spell can receive an NPC still in the room during extraction. */
  mag_points(20, holder, corpse, SPELL_HEAL, 0);
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_bandaging_a_pending_corpse_finishes_nothing(void)
{
  char arg[] = "guard";
  struct char_data *holder = new_player(CELL);

  new_mob(CAPTIVE, CELL);
  new_pending_corpse(CELL);
  SET_SKILL(holder, SKILL_BANDAGE, 101);
  give_quest(holder, Q_RESCUE);

  do_bandage(holder, arg, 0, 0);
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void treat_the_same_captive_twice(struct char_data *holder,
                                        struct char_data *captive)
{
  char arg[] = "captive";

  GET_HIT(captive) = -4;
  update_pos(captive);
  mag_points(20, holder, captive, SPELL_CURE_CRITIC, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(captive));

  GET_HIT(captive) = -4;
  update_pos(captive);
  SET_SKILL(holder, SKILL_BANDAGE, 101);
  do_bandage(holder, arg, 0, 0);
  TEST_ASSERT_EQUAL_INT(POS_STUNNED, GET_POS(captive));
}

static void test_repeated_treatment_does_not_spend_multi_target_goals(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *captive = new_dying_captive(CELL);

  QST_QUANTITY(0) = 2;
  give_quest(holder, Q_RESCUE);

  treat_the_same_captive_twice(holder, captive);
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(2, GET_QUEST_COUNTER(holder));
}

static void test_treatment_preserves_multiple_goals_after_the_quest_quantity_is_lowered(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *captive = new_dying_captive(CELL);

  QST_QUANTITY(0) = 2;
  give_quest(holder, Q_RESCUE);
  QST_QUANTITY(0) = 1;

  treat_the_same_captive_twice(holder, captive);
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(2, GET_QUEST_COUNTER(holder));
}

static void test_treatment_does_not_finish_a_multi_target_quest_with_one_goal_left(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);
  struct char_data *captive = new_dying_captive(CELL);

  GET_HIT(captive) = 5;
  update_pos(captive);
  QST_QUANTITY(0) = 2;
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));

  treat_the_same_captive_twice(holder, captive);
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_healing_the_captive_in_an_already_clear_room_completes_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *captive = new_dying_captive(CELL);

  give_quest(holder, Q_RESCUE);
  mag_points(20, holder, captive, SPELL_CURE_CRITIC, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(captive));
  assert_rescued(holder);
}

static void test_healing_completes_a_rescue_with_a_nonpositive_quantity(void)
{
  const int quantities[] = {0, INT_MIN};
  size_t i;

  for (i = 0; i < sizeof(quantities) / sizeof(quantities[0]); i++) {
    struct char_data *holder = new_player(CELL);
    struct char_data *captive = new_dying_captive(CELL);

    QST_QUANTITY(0) = quantities[i];
    give_quest(holder, Q_RESCUE);
    TEST_ASSERT_EQUAL_INT(quantities[i], GET_QUEST_COUNTER(holder));
    mag_points(20, holder, captive, SPELL_CURE_CRITIC, 0);
    assert_rescued(holder);
  }
}

static void test_bandaging_the_captive_in_an_already_clear_room_completes_the_rescue(void)
{
  char arg[] = "captive";
  struct char_data *holder = new_player(CELL);
  struct char_data *captive = new_dying_captive(CELL);

  SET_SKILL(holder, SKILL_BANDAGE, 101);
  give_quest(holder, Q_RESCUE);
  do_bandage(holder, arg, 0, 0);
  TEST_ASSERT_EQUAL_INT(POS_STUNNED, GET_POS(captive));
  assert_rescued(holder);
}

static void test_healing_a_remote_copy_does_not_rescue_the_local_captive(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *remote_captive = new_dying_captive(HALL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);

  mag_points(20, holder, remote_captive, SPELL_CURE_CRITIC, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(remote_captive));
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

/* From here on, kills, heals and bandages count for the side that made
 * them: a charmed pet's master and the whole group, if they are in the
 * room. */

static void group_up(struct char_data *leader, struct char_data *member)
{
  join_group(member, GROUP(leader) ? GROUP(leader) : create_group(leader));
}

static void move_to(struct char_data *ch, room_rnum room)
{
  char_from_room(ch);
  char_to_room(ch, room);
}

static struct char_data *new_guard(room_rnum room)
{
  static char name[] = "guard";
  struct char_data *guard = new_mob(GUARD, room);

  guard->player.name = guard->player.short_descr = name;
  return guard;
}

static void assert_cleared(struct char_data *holder)
{
  TEST_ASSERT_EQUAL_INT(NOTHING, GET_QUEST(holder));
  TEST_ASSERT_TRUE(is_complete(holder, Q_CLEAR));
}

static void assert_not_cleared(struct char_data *holder)
{
  TEST_ASSERT_EQUAL_INT(Q_CLEAR, GET_QUEST(holder));
  TEST_ASSERT_FALSE(is_complete(holder, Q_CLEAR));
}

/* A death script that moves one player. */
static struct char_data *script_moves;
static room_rnum script_moves_to;
static void move_someone(struct char_data *victim)
{
  (void)victim;
  move_to(script_moves, script_moves_to);
}

static void test_a_pets_kill_completes_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_pet(holder, CELL);
  struct char_data *guard = new_guard(CELL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  die(guard, pet);
  assert_rescued(holder);
}

static void test_a_groupmates_kill_completes_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *guard = new_guard(CELL);

  new_mob(CAPTIVE, CELL);
  group_up(holder, mate);
  give_quest(holder, Q_RESCUE);
  die(guard, mate);
  assert_rescued(holder);
}

static void test_a_groupmates_pets_kill_completes_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(HALL);  /* sent the pet in alone */
  struct char_data *pet = new_pet(mate, CELL);
  struct char_data *guard = new_guard(CELL);

  new_mob(CAPTIVE, CELL);
  group_up(holder, mate);
  give_quest(holder, Q_RESCUE);
  die(guard, pet);
  assert_rescued(holder);
}

static void test_a_pets_kill_clears_the_room(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_pet(holder, CELL);
  struct char_data *guard = new_guard(CELL);

  give_room_clear_quest(holder, CELL);
  die(guard, pet);
  assert_cleared(holder);  /* the pet is still in the room */
}

static void test_a_groupmates_kill_clears_the_room(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *guard = new_guard(CELL);

  group_up(holder, mate);
  give_room_clear_quest(holder, CELL);
  die(guard, mate);
  assert_cleared(holder);
}

/* Killing the guard finishes Q_KILL, which unlocks the given stage. */
static void chain_kill_stage(qst_vnum next, int type, int target)
{
  init_quest(&quests[0], Q_KILL, AQ_MOB_KILL, mobs[GUARD].vnum);
  init_quest(&quests[1], next, type, target);
  quests[0].next_quest = next;
  total_quests = 2;
}

/* As on master, the death that finishes a kill stage also counts toward the
 * stage it unlocks.  Otherwise killing the room's last mob would leave a
 * Room clear or rescue that nothing could finish until the zone reset. */
static void test_a_kill_also_clears_the_room_for_the_stage_it_unlocks(void)
{
  struct char_data *holder = new_player(CELL);

  chain_kill_stage(Q_CLEAR, AQ_ROOM_CLEAR, rooms[CELL].number);
  give_quest(holder, Q_KILL);
  kill_cell_guard(holder);
  TEST_ASSERT_TRUE(is_complete(holder, Q_KILL));
  assert_cleared(holder);
}

static void test_a_kill_also_finishes_the_rescue_it_unlocks(void)
{
  struct char_data *holder = new_player(CELL);

  new_mob(CAPTIVE, CELL);
  chain_kill_stage(Q_RESCUE, AQ_MOB_SAVE, mobs[CAPTIVE].vnum);
  give_quest(holder, Q_KILL);
  kill_cell_guard(holder);
  TEST_ASSERT_TRUE(is_complete(holder, Q_KILL));
  assert_rescued(holder);
}

static void test_a_groupmates_kill_also_clears_the_room_for_the_stage_it_unlocks(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);

  chain_kill_stage(Q_CLEAR, AQ_ROOM_CLEAR, rooms[CELL].number);
  group_up(holder, mate);
  give_quest(holder, Q_KILL);
  kill_cell_guard(mate);
  TEST_ASSERT_TRUE(is_complete(holder, Q_KILL));
  assert_cleared(holder);
}

/* A charmed pet kills for its master's side, so its kill also finishes a
 * Kill mob stage for the master and their group in the victim's zone. */
static void kill_stage_only(void)
{
  init_quest(&quests[0], Q_KILL, AQ_MOB_KILL, mobs[GUARD].vnum);
}

static void test_a_pets_kill_finishes_its_masters_kill_stage(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_pet(holder, CELL);

  kill_stage_only();
  give_quest(holder, Q_KILL);
  kill_cell_guard(pet);
  TEST_ASSERT_TRUE(is_complete(holder, Q_KILL));
}

static void test_a_pets_kill_also_clears_the_room_for_the_stage_it_unlocks(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_pet(holder, CELL);

  chain_kill_stage(Q_CLEAR, AQ_ROOM_CLEAR, rooms[CELL].number);
  give_quest(holder, Q_KILL);
  kill_cell_guard(pet);
  TEST_ASSERT_TRUE(is_complete(holder, Q_KILL));
  assert_cleared(holder);  /* the pet is still in the room */
}

static void test_a_groupmates_pets_kill_finishes_the_holders_kill_stage(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(HALL);  /* sent the pet in alone */
  struct char_data *pet = new_pet(mate, CELL);

  kill_stage_only();
  group_up(holder, mate);
  give_quest(holder, Q_KILL);
  kill_cell_guard(pet);
  TEST_ASSERT_TRUE(is_complete(holder, Q_KILL));
}

static void test_a_pets_kill_in_another_zone_finishes_no_kill_stage(void)
{
  struct char_data *holder = new_player(HALL);
  struct char_data *pet = new_pet(holder, CELL);

  rooms[HALL].zone = 1;
  kill_stage_only();
  give_quest(holder, Q_KILL);
  kill_cell_guard(pet);
  TEST_ASSERT_EQUAL_INT(Q_KILL, GET_QUEST(holder));
  TEST_ASSERT_FALSE(is_complete(holder, Q_KILL));
}

/* A death script that breaks the killing pet's charm. */
static struct char_data *script_frees;
static void free_the_pet(struct char_data *victim)
{
  (void)victim;
  REMOVE_BIT_AR(AFF_FLAGS(script_frees), AFF_CHARM);
  script_frees->master = NULL;
}

static void test_a_pet_freed_by_the_death_script_still_finishes_its_masters_kill_stage(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_pet(holder, CELL);

  kill_stage_only();
  give_quest(holder, Q_KILL);
  script_frees = pet;
  death_script = free_the_pet;
  kill_cell_guard(pet);
  TEST_ASSERT_FALSE(is_player_pet(pet));
  TEST_ASSERT_TRUE(is_complete(holder, Q_KILL));
}

static void test_a_pet_bleeding_out_does_not_count_as_its_masters_kill(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);

  init_quest(&quests[0], Q_KILL, AQ_MOB_KILL, mobs[PET].vnum);
  give_quest(holder, Q_KILL);
  GET_HIT(pet) = -10;
  update_pos(pet);
  TEST_ASSERT_EQUAL_INT(-1, damage(pet, pet, 2, TYPE_SUFFERING));
  TEST_ASSERT_TRUE(DEAD(pet));
  TEST_ASSERT_EQUAL_INT(Q_KILL, GET_QUEST(holder));
}

static void master_hits_pet_during_announcement(struct char_data *victim)
{
  (void)victim;
  TEST_ASSERT_EQUAL_INT(0, damage(script_frees->master, script_frees, 0, TYPE_HIT));
}

static void test_a_pet_freed_by_the_killing_blow_message_still_completes_the_kill_stage(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);

  kill_stage_only();
  give_quest(holder, Q_KILL);
  script_frees = pet;
  death_announcement_script = master_hits_pet_during_announcement;
  kill_cell_guard(pet);
  TEST_ASSERT_FALSE(is_player_pet(pet));
  TEST_ASSERT_TRUE(is_complete(holder, Q_KILL));
}

static void test_kill_stage_uses_the_zone_of_the_lethal_hit(void)
{
  struct char_data *owner = new_player(HALL);
  struct char_data *mate = new_player(CELL);
  struct char_data *pet = new_pet(owner, CELL);

  rooms[HALL].zone = 1;
  group_up(owner, mate);
  kill_stage_only();
  give_quest(owner, Q_KILL);
  give_quest(mate, Q_KILL);
  death_script_room = HALL;
  kill_cell_guard(pet);
  TEST_ASSERT_EQUAL_INT(Q_KILL, GET_QUEST(owner));
  TEST_ASSERT_TRUE(is_complete(mate, Q_KILL));
}

static struct char_data *joining_player, *group_owner;
static void join_group_after_kill(struct char_data *victim)
{
  (void)victim;
  group_up(group_owner, joining_player);
}

static void test_joining_the_group_after_the_hit_gives_no_kill_stage(void)
{
  group_owner = new_player(CELL);
  joining_player = new_player(CELL);
  kill_stage_only();
  give_quest(joining_player, Q_KILL);
  death_script = join_group_after_kill;
  kill_cell_guard(new_pet(group_owner, CELL));
  TEST_ASSERT_EQUAL_PTR(GROUP(group_owner), GROUP(joining_player));
  TEST_ASSERT_EQUAL_INT(Q_KILL, GET_QUEST(joining_player));
}

static int recall_count;

/* Model a recall arrival trigger ordering the ungrouped pet to kill a guard. */
ASPELL(spell_recall)
{
  move_to(victim, HALL);
  recall_count++;
  if (recall_pet) {
    kill_cell_guard(recall_pet);
    recall_pet = NULL;
  }
}

static void test_a_pets_kill_during_group_recall_credits_every_group_member(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *last = new_player(CELL);

  group_up(owner, mate);
  group_up(owner, last);
  kill_stage_only();
  give_quest(owner, Q_KILL);
  give_quest(mate, Q_KILL);
  give_quest(last, Q_KILL);
  recall_pet = new_pet(owner, CELL);
  recall_count = 0;
  mag_groups(30, owner, SPELL_GROUP_RECALL, 0);
  TEST_ASSERT_EQUAL_INT(3, recall_count);
  TEST_ASSERT_TRUE(is_complete(owner, Q_KILL));
  TEST_ASSERT_TRUE(is_complete(mate, Q_KILL));
  TEST_ASSERT_TRUE(is_complete(last, Q_KILL));
}

static void test_rescuing_a_charmed_captive_does_not_also_complete_the_next_room_clear(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);

  new_pet(mate, CELL);  /* The captive may also stay for the next room clear. */
  init_quest(&quests[0], Q_RESCUE, AQ_MOB_SAVE, mobs[PET].vnum);
  init_quest(&quests[1], Q_CLEAR, AQ_ROOM_CLEAR, rooms[CELL].number);
  quests[0].next_quest = Q_CLEAR;
  total_quests = 2;
  group_up(holder, mate);
  give_quest(holder, Q_RESCUE);

  kill_cell_guard(mate);
  TEST_ASSERT_TRUE(is_complete(holder, Q_RESCUE));
  assert_not_cleared(holder);
  kill_cell_guard(mate);
  assert_cleared(holder);
}

static void test_a_killer_moved_by_the_death_script_cannot_rescue_for_the_group(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);

  new_mob(CAPTIVE, CELL);
  group_up(holder, mate);
  give_quest(holder, Q_RESCUE);
  death_script_killer_room = HALL;
  kill_cell_guard(mate);
  TEST_ASSERT_EQUAL_INT(HALL, IN_ROOM(mate));
  assert_not_rescued(holder);
}

static void test_a_killing_pet_moved_by_the_death_script_cannot_clear_for_its_master(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_pet(holder, CELL);
  struct char_data *guard = new_guard(CELL);

  give_room_clear_quest(holder, CELL);
  death_script_killer_room = HALL;
  die(guard, pet);
  TEST_ASSERT_EQUAL_INT(HALL, IN_ROOM(pet));
  assert_not_cleared(holder);
}

static void test_a_kill_in_another_room_does_not_count(void)
{
  struct char_data *holder = new_player(HALL);
  struct char_data *mate = new_player(CELL);
  struct char_data *guard = new_guard(CELL);

  new_mob(CAPTIVE, HALL);  /* alone with the holder, but nobody killed here */
  group_up(holder, mate);
  give_quest(holder, Q_RESCUE);
  die(guard, mate);
  assert_not_rescued(holder);
}

static void test_a_groupmates_kill_from_another_room_does_not_count(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(HALL);
  struct char_data *guard = new_guard(CELL);

  new_mob(CAPTIVE, CELL);
  group_up(holder, mate);
  give_quest(holder, Q_RESCUE);
  die(guard, mate);
  assert_not_rescued(holder);
}

static void test_a_cell_someone_else_cleared_stays_open(void)
{
  struct char_data *holder = new_player(HALL);
  struct char_data *stranger = new_player(CELL);
  struct char_data *guard = new_guard(CELL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  die(guard, stranger);
  assert_not_rescued(holder);

  move_to(holder, CELL);
  assert_not_rescued(holder);
}

static void test_a_dead_groupmate_is_not_credited(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *guard = new_guard(CELL);

  group_up(holder, mate);
  give_room_clear_quest(holder, CELL);
  SET_BIT_AR(PLR_FLAGS(holder), PLR_NOTDEADYET);
  die(guard, mate);
  assert_not_cleared(holder);
}

static void kill_someone(struct char_data *victim)
{
  (void)victim;
  SET_BIT_AR(PLR_FLAGS(script_moves), PLR_NOTDEADYET);
}

static void test_a_groupmate_a_death_script_kills_gets_no_credit(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *guard = new_guard(CELL);

  group_up(holder, mate);
  give_room_clear_quest(holder, CELL);
  script_moves = holder;
  death_script = kill_someone;
  die(guard, mate);
  assert_not_cleared(holder);
}

static int script_position;

static void set_witness_position(struct char_data *victim)
{
  (void)victim;
  GET_POS(script_moves) = script_position;
}

static void test_a_witness_already_dead_before_the_script_gets_no_credit(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);

  group_up(holder, mate);
  give_room_clear_quest(holder, CELL);
  GET_POS(holder) = POS_DEAD;
  script_moves = holder;
  script_position = POS_STANDING;
  death_script = set_witness_position;
  kill_cell_guard(mate);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(holder));
  assert_not_cleared(holder);
}

static void test_a_witness_in_dead_position_after_the_script_gets_no_credit(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);

  group_up(holder, mate);
  give_room_clear_quest(holder, CELL);
  script_moves = holder;
  script_position = POS_DEAD;
  death_script = set_witness_position;
  kill_cell_guard(mate);
  TEST_ASSERT_FALSE(DEAD(holder));  /* extraction has not been scheduled */
  TEST_ASSERT_EQUAL_INT(POS_DEAD, GET_POS(holder));
  assert_not_cleared(holder);
}

static void test_a_groupmate_brought_in_by_the_lethal_hit_message_gets_no_credit(void)
{
  struct char_data *holder = new_player(HALL);
  struct char_data *mate = new_player(CELL);

  new_mob(CAPTIVE, CELL);
  group_up(holder, mate);
  give_quest(holder, Q_RESCUE);
  script_moves = holder;
  script_moves_to = CELL;
  death_announcement_script = move_someone;
  kill_cell_guard(mate);
  TEST_ASSERT_EQUAL_INT(CELL, IN_ROOM(holder));
  assert_not_rescued(holder);
}

static void heal_after_death_announcement(struct char_data *victim)
{
  GET_HIT(victim) = GET_MAX_HIT(victim);
  update_pos(victim);
}

static void heal_then_strike_from_announcement(struct char_data *victim)
{
  death_announcement_script = NULL;
  heal_after_death_announcement(victim);
  TEST_ASSERT_EQUAL_INT(-1, damage(script_moves, victim, 30, TYPE_HIT));
}

static void test_a_healed_victim_can_be_killed_during_the_same_announcement(void)
{
  struct char_data *first = new_player(CELL);
  struct char_data *second = new_player(CELL);

  give_room_clear_quest(first, CELL);
  give_room_clear_quest(second, CELL);
  script_moves = second;
  death_announcement_script = heal_then_strike_from_announcement;
  kill_cell_guard(first);
  assert_not_cleared(first);
  assert_cleared(second);
}

static void heal_then_script_damage_from_announcement(struct char_data *victim)
{
  death_announcement_script = NULL;
  /* The original blow left the guard at -20 HP. Bring it back just above death. */
  script_damage(victim, -12);
  TEST_ASSERT_EQUAL_INT(POS_INCAP, GET_POS(victim));
  script_damage(victim, 1);
  TEST_ASSERT_EQUAL_INT(POS_MORTALLYW, GET_POS(victim));
  TEST_ASSERT_FALSE(DEAD(victim));
  script_damage(victim, 1);
}

static void test_a_script_killing_a_revived_victim_gives_no_credit_for_the_first_hit(void)
{
  struct char_data *holder = new_player(CELL);

  give_room_clear_quest(holder, CELL);
  death_announcement_script = heal_then_script_damage_from_announcement;
  kill_cell_guard(holder);
  assert_not_cleared(holder);
}

static void test_a_reversed_lethal_hit_does_not_credit_a_later_strangers_kill(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *stranger = new_player(CELL);
  struct char_data *guard = new_guard(CELL);

  GET_HIT(guard) = GET_MAX_HIT(guard) = 10;
  give_room_clear_quest(holder, CELL);
  death_announcement_script = heal_after_death_announcement;
  TEST_ASSERT_EQUAL_INT(30, damage(holder, guard, 30, TYPE_HIT));
  TEST_ASSERT_FALSE(DEAD(guard));
  assert_not_cleared(holder);

  death_announcement_script = NULL;
  TEST_ASSERT_EQUAL_INT(-1, damage(stranger, guard, 30, TYPE_HIT));
  TEST_ASSERT_TRUE(DEAD(guard));
  assert_not_cleared(holder);
}

static void test_a_groupmate_a_death_script_brings_in_gets_no_credit(void)
{
  struct char_data *holder = new_player(HALL);
  struct char_data *mate = new_player(CELL);
  struct char_data *guard = new_guard(CELL);

  group_up(holder, mate);
  give_room_clear_quest(holder, CELL);
  script_moves = holder;
  script_moves_to = CELL;
  death_script = move_someone;
  die(guard, mate);
  TEST_ASSERT_EQUAL_INT(CELL, IN_ROOM(holder));
  assert_not_cleared(holder);
}

static void test_a_groupmate_a_death_script_takes_away_gets_no_credit(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *guard = new_guard(CELL);

  group_up(holder, mate);
  give_room_clear_quest(holder, HALL);  /* empty, so any check there passes */
  script_moves = holder;
  script_moves_to = HALL;
  death_script = move_someone;
  die(guard, mate);
  TEST_ASSERT_EQUAL_INT(HALL, IN_ROOM(holder));
  assert_not_cleared(holder);
}

static void test_killing_a_pet_clears_no_room(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(new_player(CELL));

  give_room_clear_quest(holder, CELL);
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  TEST_ASSERT_TRUE(DEAD(pet));
  assert_not_cleared(holder);
}

static void test_a_groupmate_killing_a_pet_after_charm_expires_clears_no_room(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);

  group_up(owner, mate);
  give_room_clear_quest(owner, CELL);
  TEST_ASSERT_EQUAL_INT(1, damage(mate, pet, 1, TYPE_HIT));
  pet->affected->duration = 0;
  affect_update();
  TEST_ASSERT_FALSE(is_player_pet(pet));
  TEST_ASSERT_EQUAL_INT(-1, damage(mate, pet, 30, TYPE_HIT));
  assert_not_cleared(owner);
}

static void test_a_pet_that_started_the_fight_still_counts_as_a_pet_when_it_dies(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);
  struct char_data *opponent = new_pet(mate, CELL);

  opponent->player.name = opponent->player.short_descr = "opponent";
  GET_HIT(opponent) = GET_MAX_HIT(opponent) = 10;
  group_up(owner, mate);
  give_room_clear_quest(owner, CELL);
  TEST_ASSERT_EQUAL_INT(1, damage(pet, opponent, 1, TYPE_HIT));
  pet->affected->duration = 0;
  affect_update();
  TEST_ASSERT_FALSE(is_player_pet(pet));
  TEST_ASSERT_EQUAL_INT(-1, damage(mate, pet, 30, TYPE_HIT));
  assert_not_cleared(owner);
}

static void test_a_former_pet_still_in_combat_can_stay_when_the_room_is_cleared(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);

  group_up(owner, mate);
  give_room_clear_quest(owner, CELL);
  TEST_ASSERT_EQUAL_INT(1, damage(owner, pet, 1, TYPE_HIT));
  TEST_ASSERT_FALSE(is_player_pet(pet));
  TEST_ASSERT_EQUAL_PTR(owner, FIGHTING(pet));
  kill_cell_guard(mate);
  assert_cleared(owner);
}

static void test_a_groupmate_can_stabilize_the_captive_beside_a_fighting_former_pet(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *healer = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);
  struct char_data *captive = new_dying_captive(CELL);

  group_up(owner, healer);
  give_quest(owner, Q_RESCUE);
  TEST_ASSERT_EQUAL_INT(1, damage(owner, pet, 1, TYPE_HIT));
  TEST_ASSERT_FALSE(is_player_pet(pet));
  TEST_ASSERT_EQUAL_PTR(owner, FIGHTING(pet));
  mag_points(20, healer, captive, SPELL_HEAL, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(captive));
  assert_rescued(owner);
}

static void test_a_recovered_idle_former_pet_must_be_killed_to_clear_the_room(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);

  group_up(owner, mate);
  give_room_clear_quest(owner, CELL);
  TEST_ASSERT_EQUAL_INT(1, damage(owner, pet, 1, TYPE_HIT));
  stop_fighting(owner);
  stop_fighting(pet);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(pet));
  kill_cell_guard(mate);
  assert_not_cleared(owner);
  TEST_ASSERT_EQUAL_INT(-1, damage(mate, pet, 30, TYPE_HIT));
  assert_cleared(owner);
}

static void test_a_players_death_clears_no_room(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *victim = new_player(CELL);
  struct kill_witnesses *witnesses;

  give_room_clear_quest(holder, CELL);
  witnesses = note_kill_witnesses(holder, CELL);
  SET_BIT_AR(PLR_FLAGS(victim), PLR_NOTDEADYET);
  credit_kill_witnesses(witnesses, victim);
  assert_not_cleared(holder);
}

static void test_a_pet_dying_of_its_wounds_credits_nobody(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);

  new_mob(CAPTIVE, CELL);  /* someone else killed the guards */
  give_quest(holder, Q_RESCUE);
  die(pet, pet);
  assert_not_rescued(holder);
}

/* A mob can be in a player's group without being charmed. */
static void test_a_groupmate_dying_of_its_wounds_credits_nobody(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *hireling = new_guard(CELL);

  new_mob(CAPTIVE, CELL);
  group_up(holder, hireling);
  give_quest(holder, Q_RESCUE);
  die(hireling, hireling);
  assert_not_rescued(holder);
}

static void test_a_groupmates_earthquake_that_spares_the_captive_completes_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *captive = earthquake_target(CAPTIVE, 100);
  struct char_data *guard = earthquake_target(GUARD, 1);

  group_up(holder, mate);
  give_quest(holder, Q_RESCUE);
  mag_areas(30, mate, SPELL_EARTHQUAKE, 1);
  TEST_ASSERT_TRUE(DEAD(guard));
  TEST_ASSERT_TRUE(GET_HIT(captive) > 0);
  assert_rescued(holder);
}

static void test_a_groupmates_earthquake_must_spare_the_captive(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *captive = earthquake_target(CAPTIVE, 1);
  struct char_data *guard = earthquake_target(GUARD, 1);

  /* Each new arrival is added at the head of the room list. */
  group_up(holder, mate);
  give_quest(holder, Q_RESCUE);
  mag_areas(30, mate, SPELL_EARTHQUAKE, 1);
  TEST_ASSERT_TRUE(DEAD(guard));
  TEST_ASSERT_TRUE(DEAD(captive));
  assert_not_rescued(holder);
}

static void test_a_groupmates_heal_finishes_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *cleric = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);
  struct char_data *captive = new_dying_captive(CELL);

  group_up(holder, cleric);
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_not_rescued(holder);

  mag_points(20, cleric, captive, SPELL_CURE_CRITIC, 0);
  assert_rescued(holder);
}

static void test_a_groupmates_bandage_finishes_the_rescue(void)
{
  char arg[] = "captive";
  struct char_data *holder = new_player(CELL);
  struct char_data *medic = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);

  new_dying_captive(CELL);
  SET_SKILL(medic, SKILL_BANDAGE, 101);
  group_up(holder, medic);
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_not_rescued(holder);

  do_bandage(medic, arg, 0, 0);
  assert_rescued(holder);
}

static void test_a_groupmates_heal_does_not_reward_a_dead_holder(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *cleric = new_player(CELL);
  struct char_data *captive = new_dying_captive(CELL);

  group_up(holder, cleric);
  give_quest(holder, Q_RESCUE);
  SET_BIT_AR(PLR_FLAGS(holder), PLR_NOTDEADYET);
  mag_points(20, cleric, captive, SPELL_CURE_CRITIC, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(captive));
  assert_not_rescued(holder);
}

static void test_a_heal_from_another_room_credits_nobody(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *cleric = new_player(HALL);
  struct char_data *captive = new_dying_captive(CELL);

  group_up(holder, cleric);
  give_quest(holder, Q_RESCUE);
  mag_points(20, cleric, captive, SPELL_CURE_CRITIC, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(captive));
  assert_not_rescued(holder);
}

static void test_a_healer_in_dead_position_cannot_rescue_for_a_living_groupmate(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *healer = new_player(CELL);
  struct char_data *captive = new_dying_captive(CELL);

  group_up(holder, healer);
  give_quest(holder, Q_RESCUE);
  GET_POS(healer) = POS_DEAD;
  mag_points(20, healer, captive, SPELL_HEAL, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(captive));
  assert_not_rescued(holder);
}

/* Group heal walks the group with simple_list() and heals each member in
 * turn.  The rescue check that healing a dying member runs walks the same
 * group, and must leave group heal's place in it alone. */
static void test_a_group_heal_heals_a_dying_pet_once(void)
{
  struct char_data *cleric = new_player(CELL);
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_pet(holder, CELL);

  GET_MAX_HIT(cleric) = GET_HIT(cleric) = 100;
  GET_MAX_HIT(holder) = GET_HIT(holder) = 100;
  GET_MAX_HIT(pet) = 1000;
  GET_HIT(pet) = -4;
  GET_POS(pet) = POS_INCAP;
  group_up(cleric, holder);
  group_up(cleric, pet);

  mag_groups(30, cleric, SPELL_GROUP_HEAL, 0);
  /* One heal at level 30, and no more. */
  TEST_ASSERT_EQUAL_INT(-4 + 180, GET_HIT(pet));
}

static void test_a_mob_charmed_during_an_existing_fight_clears_no_room(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *guard = new_guard(CELL);
  struct affected_type charm;

  GET_HIT(guard) = GET_MAX_HIT(guard) = 10;
  group_up(holder, mate);
  give_room_clear_quest(holder, CELL);
  TEST_ASSERT_EQUAL_INT(1, damage(mate, guard, 1, TYPE_HIT));

  /* The guard gains and loses charm between two hits in the same fight. */
  add_follower(guard, holder);
  new_affect(&charm);
  charm.spell = SPELL_CHARM;
  charm.duration = 0;
  SET_BIT_AR(charm.bitvector, AFF_CHARM);
  affect_to_char(guard, &charm);
  TEST_ASSERT_TRUE(is_player_pet(guard));
  affect_update();
  TEST_ASSERT_FALSE(is_player_pet(guard));
  TEST_ASSERT_EQUAL_PTR(mate, FIGHTING(guard));

  TEST_ASSERT_EQUAL_INT(-1, damage(mate, guard, 30, TYPE_HIT));
  assert_not_cleared(holder);
}

static void test_killing_a_former_pets_sole_attacker_still_clears_the_room(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);
  struct char_data *guard1 = new_guard(CELL);
  struct char_data *guard2 = new_guard(CELL);

  GET_HIT(guard1) = GET_MAX_HIT(guard1) = 10;
  GET_HIT(guard2) = GET_MAX_HIT(guard2) = 10;
  group_up(owner, mate);
  give_room_clear_quest(owner, CELL);

  /* Pet fights guard1 while guard2 also targets pet, then charm expires. */
  TEST_ASSERT_EQUAL_INT(1, damage(pet, guard1, 1, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(1, damage(guard2, pet, 1, TYPE_HIT));
  pet->affected->duration = 0;
  affect_update();
  TEST_ASSERT_FALSE(is_player_pet(pet));

  /* Killing guard1 ends the first pulse with only guard2 targeting pet. */
  TEST_ASSERT_EQUAL_INT(-1, damage(mate, guard1, 30, TYPE_HIT));
  extract_pending_chars();
  TEST_ASSERT_NULL(FIGHTING(pet));
  TEST_ASSERT_EQUAL_PTR(pet, FIGHTING(guard2));
  TEST_ASSERT_TRUE(pet->mob_specials.fought_as_player_pet);
  assert_not_cleared(owner);

  /* Killing guard2 must still treat pet as part of this fight, then
   * end-of-pulse extraction clears pet's flag once it is idle. */
  TEST_ASSERT_EQUAL_INT(-1, damage(mate, guard2, 30, TYPE_HIT));
  assert_cleared(owner);
  extract_pending_chars();
  TEST_ASSERT_FALSE(pet->mob_specials.fought_as_player_pet);
  stop_follower(pet);
}

static void test_earthquake_killing_sole_attacker_and_former_pet_gives_no_credit(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *owner = new_player(CELL);
  struct char_data *captive = earthquake_target(CAPTIVE, 100);
  struct char_data *pet = new_combat_pet(owner);
  struct char_data *attacker_pet = new_combat_pet(owner);

  give_quest(holder, Q_RESCUE);
  TEST_ASSERT_EQUAL_INT(1, damage(attacker_pet, pet, 1, TYPE_HIT));
  pet->affected->duration = 0;
  attacker_pet->affected->duration = 0;
  affect_update();
  stop_fighting(pet);
  TEST_ASSERT_NULL(FIGHTING(pet));
  TEST_ASSERT_EQUAL_PTR(pet, FIGHTING(attacker_pet));
  TEST_ASSERT_TRUE(pet->mob_specials.fought_as_player_pet);

  /* attacker_pet is ahead of pet in the room list, so earthquake kills it
   * first; pet must stay marked as a former pet for the rest of the spell. */
  GET_HIT(attacker_pet) = 1;
  GET_HIT(pet) = 1;
  mag_areas(30, holder, SPELL_EARTHQUAKE, 1);
  TEST_ASSERT_TRUE(DEAD(attacker_pet));
  TEST_ASSERT_TRUE(DEAD(pet));
  TEST_ASSERT_TRUE(GET_HIT(captive) > 0);
  assert_not_rescued(holder);
}

static void test_earthquake_sparing_a_former_pet_whose_sole_attacker_dies_completes_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *captive = earthquake_target(CAPTIVE, 100);
  struct char_data *pet = new_combat_pet(holder);
  struct char_data *guard = earthquake_target(GUARD, 10);

  GET_HIT(pet) = GET_MAX_HIT(pet) = 100;
  group_up(holder, mate);
  give_quest(holder, Q_RESCUE);
  TEST_ASSERT_EQUAL_INT(1, damage(guard, pet, 1, TYPE_HIT));
  pet->affected->duration = 0;
  affect_update();
  stop_fighting(pet);
  TEST_ASSERT_NULL(FIGHTING(pet));
  TEST_ASSERT_EQUAL_PTR(pet, FIGHTING(guard));

  GET_HIT(guard) = 1;
  mag_areas(30, mate, SPELL_EARTHQUAKE, 1);
  TEST_ASSERT_TRUE(DEAD(guard));
  TEST_ASSERT_TRUE(GET_HIT(pet) > 0);
  TEST_ASSERT_TRUE(GET_HIT(captive) > 0);
  assert_rescued(holder);
  extract_pending_chars();
  /* The earthquake also hit pet, so pet is now fighting mate until it disengages. */
  TEST_ASSERT_EQUAL_PTR(mate, FIGHTING(pet));
  TEST_ASSERT_TRUE(pet->mob_specials.fought_as_player_pet);
  stop_fighting(pet);
  if (FIGHTING(mate) == pet)
    stop_fighting(mate);
  TEST_ASSERT_FALSE(pet->mob_specials.fought_as_player_pet);
  stop_follower(pet);
}

static void test_stunning_a_sole_attacker_mid_area_action_keeps_former_pet_marked(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *owner = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);
  struct char_data *attacker_pet = new_combat_pet(owner);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  TEST_ASSERT_EQUAL_INT(1, damage(attacker_pet, pet, 1, TYPE_HIT));
  pet->affected->duration = 0;
  attacker_pet->affected->duration = 0;
  affect_update();
  stop_fighting(pet);
  TEST_ASSERT_NULL(FIGHTING(pet));
  TEST_ASSERT_EQUAL_PTR(pet, FIGHTING(attacker_pet));

  /* Down attacker_pet mid-action: pet must stay marked through
   * the rest of the area action, so killing pet next grants no rescue credit. */
  begin_rescue_action();
  TEST_ASSERT_EQUAL_INT(14, damage(holder, attacker_pet, 14, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(POS_MORTALLYW, GET_POS(attacker_pet));
  TEST_ASSERT_NULL(FIGHTING(attacker_pet));
  TEST_ASSERT_TRUE(pet->mob_specials.fought_as_player_pet);
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  end_rescue_action();
  assert_not_rescued(holder);
  stop_follower(attacker_pet);
}

static void test_a_poisoned_downed_pet_losing_charm_clears_no_room(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);

  give_room_clear_quest(holder, CELL);
  /* Self-damage (like poison ticks in point_update) downs pet without combat. */
  TEST_ASSERT_EQUAL_INT(14, damage(pet, pet, 14, SPELL_POISON));
  TEST_ASSERT_EQUAL_INT(POS_MORTALLYW, GET_POS(pet));
  TEST_ASSERT_NULL(FIGHTING(pet));

  pet->affected->duration = 0;
  affect_update();
  TEST_ASSERT_FALSE(is_player_pet(pet));
  TEST_ASSERT_TRUE(pet->mob_specials.fought_as_player_pet);

  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_not_cleared(holder);
}

static void test_a_downed_pet_whose_owner_leaves_clears_no_room(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);

  give_room_clear_quest(holder, CELL);
  /* Simulate script_damage() or non-combat downing, then owner quitting/dying. */
  GET_HIT(pet) = -4;
  GET_POS(pet) = POS_INCAP;
  stop_follower(pet);
  TEST_ASSERT_FALSE(is_player_pet(pet));
  TEST_ASSERT_TRUE(pet->mob_specials.fought_as_player_pet);

  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_not_cleared(holder);
}

static void test_a_downed_former_pet_counts_after_recovering_outside_combat(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);

  give_room_clear_quest(holder, CELL);
  GET_HIT(pet) = -4;
  GET_POS(pet) = POS_INCAP;
  stop_follower(pet);
  TEST_ASSERT_TRUE(pet->mob_specials.fought_as_player_pet);

  mag_points(20, holder, pet, SPELL_HEAL, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(pet));
  TEST_ASSERT_FALSE(pet->mob_specials.fought_as_player_pet);

  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_cleared(holder);
}

static void test_a_mob_charmed_while_downed_stays_a_pet_when_charm_expires(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *holder = new_player(CELL);
  struct char_data *guard = new_guard(CELL);
  struct affected_type charm;

  give_room_clear_quest(holder, CELL);
  GET_HIT(guard) = -4;
  GET_POS(guard) = POS_INCAP;

  add_follower(guard, owner);
  new_affect(&charm);
  charm.spell = SPELL_CHARM;
  charm.duration = 0;
  SET_BIT_AR(charm.bitvector, AFF_CHARM);
  affect_to_char(guard, &charm);
  TEST_ASSERT_TRUE(is_player_pet(guard));
  TEST_ASSERT_TRUE(guard->mob_specials.fought_as_player_pet);

  affect_update();
  TEST_ASSERT_FALSE(is_player_pet(guard));
  TEST_ASSERT_TRUE(guard->mob_specials.fought_as_player_pet);

  TEST_ASSERT_EQUAL_INT(-1, damage(holder, guard, 30, TYPE_HIT));
  assert_not_cleared(holder);
}

static void test_credit_kill_witnesses_rejects_null_and_living_victims(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *stranger_mob = new_guard(CELL);
  struct char_data *living_guard = new_guard(HALL);
  struct kill_witnesses *witnesses;

  /* An ungrouped, uncharmed mob has no player side to record. */
  TEST_ASSERT_NULL(note_kill_witnesses(stranger_mob, CELL));
  char_from_room(stranger_mob);
  char_to_room(stranger_mob, HALL);

  give_room_clear_quest(holder, CELL);
  witnesses = note_kill_witnesses(holder, CELL);
  TEST_ASSERT_NOT_NULL(witnesses);
  credit_kill_witnesses(witnesses, NULL);
  assert_not_cleared(holder);

  witnesses = note_kill_witnesses(holder, CELL);
  TEST_ASSERT_NOT_NULL(witnesses);
  credit_kill_witnesses(witnesses, living_guard);
  assert_not_cleared(holder);
}

static void test_a_large_group_credits_every_living_quest_holder_in_the_room(void)
{
  struct char_data *members[5];
  struct char_data *guard = new_guard(CELL);
  int n;

  for (n = 0; n < 5; n++) {
    members[n] = new_player(CELL);
    if (n > 0)
      group_up(members[0], members[n]);
  }
  for (n = 0; n < 5; n++)
    give_room_clear_quest(members[n], CELL);

  die(guard, members[4]);
  for (n = 0; n < 5; n++)
    assert_cleared(members[n]);
}

static void expire_charm_while_fighting(struct char_data *pet, struct char_data *guard)
{
  TEST_ASSERT_EQUAL_INT(1, damage(guard, pet, 1, TYPE_HIT));
  pet->affected->duration = 0;
  affect_update();
  TEST_ASSERT_FALSE(is_player_pet(pet));
  TEST_ASSERT_EQUAL_PTR(pet, FIGHTING(guard));
  TEST_ASSERT_EQUAL_PTR(guard, FIGHTING(pet));
}

static void test_an_earthquake_that_makes_a_guard_flee_cannot_count_the_former_pet_it_kills(void)
{
  static struct room_direction_data exit_to_hall;
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);
  struct char_data *guard = new_guard(CELL);  /* earthquake hits the newest arrival first */
  int dir;

  exit_to_hall.to_room = HALL;
  for (dir = 0; dir < DIR_COUNT; dir++)
    rooms[CELL].dir_option[dir] = &exit_to_hall;
  fleeing_mob = guard;
  GET_HIT(guard) = 50;
  GET_MAX_HIT(guard) = 400;
  give_room_clear_quest(holder, CELL);
  expire_charm_while_fighting(pet, guard);
  SET_BIT_AR(MOB_FLAGS(guard), MOB_WIMPY);
  GET_HIT(pet) = 1;

  mag_areas(30, holder, SPELL_EARTHQUAKE, 1);
  TEST_ASSERT_EQUAL_INT(HALL, IN_ROOM(guard));
  TEST_ASSERT_TRUE(DEAD(pet));
  assert_not_cleared(holder);
}

static void test_an_idle_former_pet_counts_in_a_new_fight_before_the_next_heartbeat(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *stranger = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);
  struct char_data *guard = new_guard(CELL);

  GET_HIT(guard) = GET_MAX_HIT(guard) = 10;
  give_room_clear_quest(holder, CELL);
  expire_charm_while_fighting(pet, guard);
  stop_fighting(pet);  /* Only guard is targeting pet. */

  TEST_ASSERT_EQUAL_INT(-1, damage(stranger, guard, 30, TYPE_HIT));
  assert_not_cleared(holder);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(pet));
  TEST_ASSERT_FALSE(has_combat_opponent(pet));
  TEST_ASSERT_EQUAL_INT(1, damage(holder, pet, 1, TYPE_HIT));
  extract_pending_chars();
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_cleared(holder);
}

static void test_a_former_pet_blocks_a_clear_after_its_opponent_recalls(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);
  struct char_data *guard = new_guard(CELL);

  GET_HIT(guard) = GET_MAX_HIT(guard) = 10;
  give_room_clear_quest(holder, CELL);
  TEST_ASSERT_EQUAL_INT(1, damage(owner, pet, 1, TYPE_HIT));
  char_from_room(owner);
  char_to_room(owner, HALL);

  TEST_ASSERT_EQUAL_PTR(owner, FIGHTING(pet));
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, guard, 30, TYPE_HIT));
  assert_not_cleared(holder);
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_cleared(holder);
}

static void test_a_teleported_former_pet_counts_in_a_new_fight(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *holder = new_player(HALL);
  struct char_data *pet = new_combat_pet(owner);

  give_room_clear_quest(holder, HALL);
  TEST_ASSERT_EQUAL_INT(1, damage(owner, pet, 1, TYPE_HIT));
  char_from_room(pet);
  char_to_room(pet, HALL);

  TEST_ASSERT_EQUAL_PTR(pet, FIGHTING(owner));
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_cleared(holder);
}

static void test_a_same_room_teleport_keeps_a_former_pet_in_its_fight(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);

  give_room_clear_quest(holder, CELL);
  TEST_ASSERT_EQUAL_INT(1, damage(owner, pet, 1, TYPE_HIT));
  char_from_room(pet);
  char_to_room(pet, CELL);

  TEST_ASSERT_EQUAL_PTR(pet, FIGHTING(owner));
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_not_cleared(holder);
}

static void test_a_rejected_move_keeps_a_former_pet_in_its_fight(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);
  struct room_direction_data exit_to_hall = {0};

  give_room_clear_quest(holder, CELL);
  TEST_ASSERT_EQUAL_INT(1, damage(owner, pet, 1, TYPE_HIT));
  exit_to_hall.to_room = HALL;
  rooms[CELL].dir_option[NORTH] = &exit_to_hall;
  fleeing_mob = pet;
  reject_entry = TRUE;
  TEST_ASSERT_EQUAL_INT(0, do_simple_move(pet, NORTH, FALSE));
  TEST_ASSERT_FALSE(reject_entry);
  TEST_ASSERT_EQUAL_INT(CELL, IN_ROOM(pet));
  TEST_ASSERT_EQUAL_PTR(pet, FIGHTING(owner));
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_not_cleared(holder);
}

static void test_a_former_pet_keeps_fighting_an_opponent_teleported_in_place(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);

  give_room_clear_quest(holder, CELL);
  TEST_ASSERT_EQUAL_INT(1, damage(owner, pet, 1, TYPE_HIT));
  char_from_room(owner);
  char_to_room(owner, CELL);

  TEST_ASSERT_EQUAL_PTR(owner, FIGHTING(pet));
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_not_cleared(holder);
}

/* Here the former pet is still attacking the guard when the guard dies.  Its
 * only combat link is to a mob awaiting extraction, so the next attack treats
 * it as an ordinary mobile without waiting for the heartbeat. */
static void test_a_former_pet_attacking_a_dead_guard_counts_in_a_new_fight(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *stranger = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);
  struct char_data *guard = new_guard(CELL);

  GET_HIT(guard) = GET_MAX_HIT(guard) = 10;
  give_room_clear_quest(holder, CELL);
  expire_charm_while_fighting(pet, guard);
  TEST_ASSERT_EQUAL_INT(-1, damage(stranger, guard, 30, TYPE_HIT));
  TEST_ASSERT_EQUAL_PTR(guard, FIGHTING(pet));  /* Unlinked at extraction. */
  TEST_ASSERT_FALSE(pet->mob_specials.fought_as_player_pet);
  assert_not_cleared(holder);
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_cleared(holder);
}

static void heal_former_pet(struct char_data *guard)
{
  (void)guard;
  GET_HIT(script_moves)++;
  update_pos(script_moves);
}

static void test_a_death_script_healing_a_former_pet_preserves_the_current_kill_credit(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);
  struct char_data *guard = new_guard(CELL);

  GET_HIT(guard) = GET_MAX_HIT(guard) = 10;
  give_room_clear_quest(holder, CELL);
  expire_charm_while_fighting(pet, guard);
  stop_fighting(pet);
  script_moves = pet;
  death_script = heal_former_pet;
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, guard, 30, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(GET_MAX_HIT(pet), GET_HIT(pet));
  assert_cleared(holder);
  stop_follower(pet);
}

static struct char_data *guard_attacking_holder;

static void groupmate_finishes_guard_during_holders_death(struct char_data *holder)
{
  struct char_data *mate = GROUP_LEADER(GROUP(holder));

  death_script = NULL;  /* The guard has no death script of its own. */
  TEST_ASSERT_EQUAL_INT(-1, damage(mate, guard_attacking_holder, 30, TYPE_HIT));
}

static void test_a_dying_holder_cannot_share_a_guard_kill_triggered_by_their_death(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *guard = new_guard(CELL);

  holder->player.name = "holder";
  mate->player.name = "mate";
  GET_HIT(holder) = GET_MAX_HIT(holder) = 10;
  GET_HIT(guard) = GET_MAX_HIT(guard) = 10;
  group_up(mate, holder);
  give_room_clear_quest(holder, CELL);
  give_room_clear_quest(mate, CELL);
  guard_attacking_holder = guard;
  death_script = groupmate_finishes_guard_during_holders_death;
  TEST_ASSERT_EQUAL_INT(-1, damage(guard, holder, 30, TYPE_HIT));
  TEST_ASSERT_TRUE(DEAD(guard));
  assert_cleared(mate);
  assert_not_cleared(holder);
}

/* The captive's death script has a groupmate kill the last guard.  The
 * captive still stands in the room until extraction, but it is dying, so
 * the rescue fails. */
static struct char_data *guard_killing_captive, *mate_avenging_captive;

static void groupmate_finishes_guard_during_captives_death(struct char_data *captive)
{
  (void)captive;
  death_script = NULL;  /* The guard has no death script of its own. */
  TEST_ASSERT_EQUAL_INT(-1, damage(mate_avenging_captive, guard_killing_captive, 30, TYPE_HIT));
}

static void test_a_dying_captive_is_not_rescued_by_a_kill_during_its_death(void)
{
  static char name[] = "captive";
  struct char_data *holder = new_player(CELL);
  struct char_data *captive = new_mob(CAPTIVE, CELL);

  mate_avenging_captive = new_player(CELL);
  guard_killing_captive = new_guard(CELL);
  captive->player.name = captive->player.short_descr = name;
  GET_HIT(captive) = GET_MAX_HIT(captive) = 10;
  GET_HIT(guard_killing_captive) = GET_MAX_HIT(guard_killing_captive) = 10;
  group_up(holder, mate_avenging_captive);
  give_quest(holder, Q_RESCUE);
  death_script = groupmate_finishes_guard_during_captives_death;
  TEST_ASSERT_EQUAL_INT(-1, damage(guard_killing_captive, captive, 30, TYPE_HIT));
  TEST_ASSERT_TRUE(DEAD(guard_killing_captive));
  TEST_ASSERT_TRUE(DEAD(captive));
  assert_not_rescued(holder);
}

/* Death and dying */
static struct char_data *new_wounded_player(int hit)
{
  struct char_data *ch = new_player(CELL);

  ch->player.name = "wounded";
  GET_MAX_HIT(ch) = 20;
  GET_HIT(ch) = hit;
  return ch;
}

static void test_hit_points_decide_who_is_dying(void)
{
  struct char_data *ch = new_wounded_player(0);

  update_pos(ch);
  TEST_ASSERT_EQUAL_INT(POS_STUNNED, GET_POS(ch));
  GET_HIT(ch) = -1;
  update_pos(ch);
  TEST_ASSERT_EQUAL_INT(POS_MORTALLYW, GET_POS(ch));
  GET_HIT(ch) = -9;
  update_pos(ch);
  TEST_ASSERT_EQUAL_INT(POS_MORTALLYW, GET_POS(ch));
  GET_HIT(ch) = -10;
  update_pos(ch);
  TEST_ASSERT_EQUAL_INT(POS_DEAD, GET_POS(ch));
}

static void test_a_new_wound_reopens_a_stable_one(void)
{
  struct char_data *ch = new_wounded_player(-3);
  struct char_data *guard = new_guard(CELL);

  update_pos(ch);
  stabilize(ch);
  TEST_ASSERT_EQUAL_INT(POS_INCAP, GET_POS(ch));
  update_pos(ch);
  TEST_ASSERT_EQUAL_INT(POS_INCAP, GET_POS(ch));
  damage(guard, ch, 1, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(POS_MORTALLYW, GET_POS(ch));
}

static void test_any_healing_stops_the_bleeding(void)
{
  struct char_data *ch = new_wounded_player(-9);

  update_pos(ch);
  mag_points(1, ch, ch, SPELL_CURE_LIGHT, 0);
  TEST_ASSERT_NOT_EQUAL_INT(POS_MORTALLYW, GET_POS(ch));
}

/* Left alone, someone dying either stabilizes or dies within ten rounds. */
static void test_bleeding_ends_one_way_or_the_other(void)
{
  int i, round, survived = 0;
  struct char_data *ch = new_wounded_player(20);

  r_mortal_start_room = HALL;
  for (i = 0; i < 300; i++) {
    GET_HIT(ch) = -1;
    GET_POS(ch) = POS_STANDING;
    update_pos(ch);
    char_from_room(ch);
    char_to_room(ch, CELL);
    for (round = 0; round < 10 && GET_POS(ch) == POS_MORTALLYW; round++)
      perform_violence();
    if (GET_POS(ch) == POS_INCAP) {
      survived++;
      TEST_ASSERT_EQUAL_INT(CELL, IN_ROOM(ch));
      TEST_ASSERT_GREATER_THAN_INT(DEATH_HP, GET_HIT(ch));
    } else
      TEST_ASSERT_EQUAL_INT(HALL, IN_ROOM(ch));
  }
  /* Nine chances of one in ten: 61%. */
  TEST_ASSERT_INT_WITHIN(45, 184, survived);
  r_mortal_start_room = CELL;
}

static void test_a_dead_player_wakes_in_the_temple_with_everything(void)
{
  struct char_data *ch = new_wounded_player(5);
  struct char_data *guard = new_guard(CELL);
  struct obj_data *sword = create_obj();

  r_mortal_start_room = HALL;
  GET_EXP(ch) = 12345;
  GET_GOLD(ch) = 678;
  obj_to_char(sword, ch);
  TEST_ASSERT_EQUAL_INT(-1, damage(guard, ch, 40, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(HALL, IN_ROOM(ch));
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(ch));
  TEST_ASSERT_EQUAL_INT(10, GET_HIT(ch));
  TEST_ASSERT_EQUAL_INT(12345, GET_EXP(ch));
  TEST_ASSERT_EQUAL_INT(678, GET_GOLD(ch));
  TEST_ASSERT_EQUAL_PTR(sword, ch->carrying);
  TEST_ASSERT_NULL(rooms[CELL].contents);
  TEST_ASSERT_NULL(FIGHTING(guard));
  TEST_ASSERT_NULL(FIGHTING(ch));
  r_mortal_start_room = CELL;
}

static void test_a_monster_leaves_the_fallen_for_someone_still_fighting(void)
{
  struct char_data *first = new_wounded_player(5);
  struct char_data *second = new_wounded_player(20);
  struct char_data *guard = new_guard(CELL);

  GET_HIT(guard) = GET_MAX_HIT(guard) = 500;
  damage(second, guard, 1, TYPE_HIT);
  stop_fighting(guard);
  damage(guard, first, 1, TYPE_HIT);
  TEST_ASSERT_EQUAL_PTR(first, FIGHTING(guard));
  damage(guard, first, 6, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(POS_MORTALLYW, GET_POS(first));
  TEST_ASSERT_EQUAL_PTR(second, FIGHTING(guard));
}

/* Other spell routines referenced by call_magic() are outside this fixture. */
ASPELL(spell_charm) {}
ASPELL(spell_create_water) {}
ASPELL(spell_detect_poison) {}
ASPELL(spell_enchant_weapon) {}
ASPELL(spell_identify) {}
ASPELL(spell_locate_object) {}
ASPELL(spell_summon) {}
ASPELL(spell_teleport) {}
void load_mtrigger(char_data *ch) {}
void load_otrigger(obj_data *obj) {}
struct mud_event_data *new_mud_event(event_id id, void *owner, char *vars) { return NULL; }
void attach_mud_event(struct mud_event_data *event, long time) {}

int cast_wtrigger(char_data *caster, char_data *vict, obj_data *obj, int spellnum)
{
  if (guard_attacked_by_caster) {
    struct char_data *guard = guard_attacked_by_caster;
    guard_attacked_by_caster = NULL;
    damage(caster, guard, 30, TYPE_HIT);
  }
  if (guard_killed_by_cast_trigger) {
    script_damage(guard_killed_by_cast_trigger, 100);
    guard_killed_by_cast_trigger = NULL;
  }
  return 1;
}

int cast_otrigger(char_data *caster, obj_data *obj, int spellnum) { return 1; }
int cast_mtrigger(char_data *caster, char_data *vict, int spellnum) { return 1; }

int consume_otrigger(obj_data *obj, char_data *actor, int cmd)
{
  if (guard_killed_by_consume_trigger) {
    script_damage(guard_killed_by_consume_trigger, 100);
    guard_killed_by_consume_trigger = NULL;
  }
  return 1;
}

static void test_a_cast_trigger_killing_the_last_opponent_preserves_pet_status_for_the_spell(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);
  struct char_data *guard = new_guard(CELL);

  GET_HIT(guard) = GET_MAX_HIT(guard) = 40;
  give_room_clear_quest(holder, CELL);
  expire_charm_while_fighting(pet, guard);
  GET_HIT(pet) = 1;
  guard_killed_by_cast_trigger = guard;
  spell_info[SPELL_EARTHQUAKE].routines = MAG_AREAS;
  TEST_ASSERT_EQUAL_INT(1, call_magic(holder, NULL, NULL, SPELL_EARTHQUAKE, 30, CAST_SPELL));
  TEST_ASSERT_TRUE(DEAD(guard));
  TEST_ASSERT_TRUE(DEAD(pet));
  assert_not_cleared(holder);
}

static void check_rescue_after_cast_trigger(bool captive_survives)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *caster = new_player(CELL);
  struct char_data *captive = earthquake_target(CAPTIVE, captive_survives ? 100 : 1);
  struct char_data *guard = earthquake_target(GUARD, 1);

  group_up(holder, caster);
  give_quest(holder, Q_RESCUE);
  guard_attacked_by_caster = guard;
  spell_info[SPELL_EARTHQUAKE].routines = MAG_AREAS;
  TEST_ASSERT_EQUAL_INT(1, call_magic(caster, NULL, NULL, SPELL_EARTHQUAKE, 30, CAST_SPELL));
  TEST_ASSERT_TRUE(DEAD(guard));
  if (captive_survives) {
    TEST_ASSERT_TRUE(GET_HIT(captive) > 0);
    assert_rescued(holder);
  } else {
    TEST_ASSERT_TRUE(DEAD(captive));
    assert_not_rescued(holder);
  }
}

static void test_a_cast_trigger_guard_kill_counts_if_the_captive_survives(void)
{
  check_rescue_after_cast_trigger(TRUE);
}

static void test_a_cast_trigger_guard_kill_cannot_rescue_a_captive_killed_by_the_spell(void)
{
  check_rescue_after_cast_trigger(FALSE);
}

static void test_an_earthquake_potion_preserves_pet_status_from_its_consume_trigger(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(holder);
  struct char_data *guard = new_guard(CELL);
  struct obj_data *potion = create_obj();
  char target[] = "";

  GET_HIT(guard) = GET_MAX_HIT(guard) = 40;
  give_room_clear_quest(holder, CELL);
  expire_charm_while_fighting(pet, guard);
  GET_HIT(pet) = 1;
  guard_killed_by_consume_trigger = guard;
  spell_info[SPELL_EARTHQUAKE].routines = MAG_AREAS;
  IN_ROOM(potion) = NOWHERE;
  GET_OBJ_RNUM(potion) = NOTHING;
  GET_OBJ_TYPE(potion) = ITEM_POTION;
  GET_OBJ_VAL(potion, 0) = 30;
  GET_OBJ_VAL(potion, 1) = SPELL_EARTHQUAKE;
  mag_objectmagic(holder, potion, target);
  free(potion);  /* free_obj() is stubbed in this fixture. */
  TEST_ASSERT_TRUE(DEAD(guard));
  TEST_ASSERT_TRUE(DEAD(pet));
  assert_not_cleared(holder);
}

static struct char_data *nested_actor, *nested_target;

static void kill_remaining_guard_during_death(struct char_data *victim)
{
  (void)victim;
  death_script = NULL;
  TEST_ASSERT_EQUAL_INT(-1, damage(nested_actor, nested_target, 30, TYPE_HIT));
}

static void test_killing_the_last_guard_during_a_poison_death_clears_the_room(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *guard1 = new_guard(CELL);
  struct char_data *guard2 = new_guard(CELL);

  GET_HIT(guard1) = GET_MAX_HIT(guard1) = 10;
  GET_HIT(guard2) = GET_MAX_HIT(guard2) = 10;
  give_room_clear_quest(holder, CELL);
  nested_actor = holder;
  nested_target = guard2;
  death_script = kill_remaining_guard_during_death;
  TEST_ASSERT_EQUAL_INT(-1, damage(guard1, guard1, 30, SPELL_POISON));
  TEST_ASSERT_TRUE(DEAD(guard1));
  TEST_ASSERT_TRUE(DEAD(guard2));
  assert_cleared(holder);
}

static void heal_captive_during_death(struct char_data *victim)
{
  (void)victim;
  death_script = NULL;
  mag_points(20, nested_actor, nested_target, SPELL_HEAL, 0);
}

static void test_healing_a_captive_during_a_guards_poison_death_finishes_the_rescue(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *healer = new_player(CELL);
  struct char_data *guard = new_guard(CELL);
  struct char_data *captive = new_dying_captive(CELL);

  GET_HIT(guard) = GET_MAX_HIT(guard) = 10;
  group_up(holder, healer);
  give_quest(holder, Q_RESCUE);
  nested_actor = healer;
  nested_target = captive;
  death_script = heal_captive_during_death;
  TEST_ASSERT_EQUAL_INT(-1, damage(guard, guard, 30, SPELL_POISON));
  TEST_ASSERT_TRUE(DEAD(guard));
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(captive));
  assert_rescued(holder);
}

static void test_a_pet_with_a_stale_combat_link_clears_pet_flag_after_nonlethal_hit(void)
{
  struct char_data *owner = new_player(CELL);
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_combat_pet(owner);
  struct char_data *guard1 = new_guard(CELL);
  struct char_data *guard2 = new_guard(CELL);

  GET_HIT(guard1) = GET_MAX_HIT(guard1) = 10;
  GET_HIT(guard2) = GET_MAX_HIT(guard2) = 10;
  give_room_clear_quest(holder, CELL);
  /* pet fights guard1, then guard1 leaves the room (stale FIGHTING link). */
  TEST_ASSERT_EQUAL_INT(1, damage(pet, guard1, 1, TYPE_HIT));
  char_from_room(guard1);
  char_to_room(guard1, HALL);
  TEST_ASSERT_EQUAL_PTR(guard1, FIGHTING(pet));
  TEST_ASSERT_FALSE(pet->mob_specials.fought_as_player_pet);

  /* guard2 is already fighting owner, so pet's hit attaches no new links. */
  TEST_ASSERT_EQUAL_INT(1, damage(owner, guard2, 1, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(1, damage(pet, guard2, 1, TYPE_HIT));
  TEST_ASSERT_FALSE(has_combat_opponent(pet));
  TEST_ASSERT_FALSE(pet->mob_specials.fought_as_player_pet);

  /* Once charm expires while idle, pet must be killed to clear the room. */
  pet->affected->duration = 0;
  affect_update();
  TEST_ASSERT_FALSE(is_player_pet(pet));
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, guard2, 30, TYPE_HIT));
  assert_not_cleared(holder);
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_cleared(holder);
}

static void test_extra_mob_copies_do_not_advance_the_next_quest_stage(void)
{
  struct char_data *holder = new_player(HALL);

  new_mob(CAPTIVE, CELL);
  new_mob(CAPTIVE, CELL);
  init_quest(&quests[0], Q_FIND, AQ_MOB_FIND, mobs[CAPTIVE].vnum);
  init_quest(&quests[1], Q_KILL, AQ_MOB_KILL, mobs[GUARD].vnum);
  quests[0].next_quest = Q_KILL;
  quests[1].value[6] = 2;
  total_quests = 2;

  give_quest(holder, Q_FIND);
  char_from_room(holder);
  char_to_room(holder, CELL);

  TEST_ASSERT_TRUE(is_complete(holder, Q_FIND));
  TEST_ASSERT_EQUAL_INT(Q_KILL, GET_QUEST(holder));
  TEST_ASSERT_FALSE(is_complete(holder, Q_KILL));
  TEST_ASSERT_EQUAL_INT(2, GET_QUEST_COUNTER(holder));
}

static void test_multi_target_mob_find_stops_before_the_next_quest_stage(void)
{
  struct char_data *holder = new_player(HALL);

  new_mob(CAPTIVE, CELL);
  new_mob(CAPTIVE, CELL);
  new_mob(CAPTIVE, CELL);
  init_quest(&quests[0], Q_FIND, AQ_MOB_FIND, mobs[CAPTIVE].vnum);
  init_quest(&quests[1], Q_KILL, AQ_MOB_KILL, mobs[GUARD].vnum);
  quests[0].value[6] = 2;
  quests[0].next_quest = Q_KILL;
  total_quests = 2;

  give_quest(holder, Q_FIND);
  char_from_room(holder);
  char_to_room(holder, CELL);

  TEST_ASSERT_TRUE(is_complete(holder, Q_FIND));
  TEST_ASSERT_EQUAL_INT(Q_KILL, GET_QUEST(holder));
  TEST_ASSERT_FALSE(is_complete(holder, Q_KILL));
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_multi_target_mob_find_counts_available_copies_in_room(void)
{
  struct char_data *holder = new_player(HALL);

  new_mob(CAPTIVE, CELL);
  new_mob(GUARD, CELL);
  new_mob(CAPTIVE, CELL);
  init_quest(&quests[0], Q_FIND, AQ_MOB_FIND, mobs[CAPTIVE].vnum);
  quests[0].value[6] = 3;
  total_quests = 1;

  give_quest(holder, Q_FIND);
  char_from_room(holder);
  char_to_room(holder, CELL);

  TEST_ASSERT_EQUAL_INT(Q_FIND, GET_QUEST(holder));
  TEST_ASSERT_FALSE(is_complete(holder, Q_FIND));
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_unchained_mob_find_completes_once_with_multiple_copies(void)
{
  struct char_data *holder = new_player(HALL);

  new_mob(CAPTIVE, CELL);
  new_mob(CAPTIVE, CELL);
  init_quest(&quests[0], Q_FIND, AQ_MOB_FIND, mobs[CAPTIVE].vnum);
  QST_POINTS(0) = 7;
  total_quests = 1;

  give_quest(holder, Q_FIND);
  char_from_room(holder);
  char_to_room(holder, CELL);

  TEST_ASSERT_TRUE(is_complete(holder, Q_FIND));
  TEST_ASSERT_EQUAL_INT(NOTHING, GET_QUEST(holder));
  TEST_ASSERT_EQUAL_INT(0, GET_QUEST_COUNTER(holder));
  TEST_ASSERT_EQUAL_INT(7, GET_QUESTPOINTS(holder));
}

/* ----- a monk's trance, and the renewal spell ----- */

static void test_a_blow_does_double_and_breaks_a_trance(void)
{
  struct char_data *monk = new_player(CELL);
  struct char_data *guard = new_guard(CELL);
  struct descriptor_data desc;

  memset(&desc, 0, sizeof(desc));
  monk->desc = &desc;   /* the linkless run away */
  GET_HIT(monk) = GET_MAX_HIT(monk) = 500;
  GET_POS(monk) = POS_RESTING;
  monk->char_specials.meditating = TRUE;

  /* Poison is not a blow. */
  damage(monk, monk, 2, SPELL_POISON);
  TEST_ASSERT_TRUE(IS_MEDITATING(monk));
  TEST_ASSERT_EQUAL_INT(498, GET_HIT(monk));

  /* A miss rouses the monk, but the next blow still finds them open. */
  damage(guard, monk, 0, TYPE_HIT);
  TEST_ASSERT_FALSE(IS_MEDITATING(monk));
  damage(guard, monk, 20, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(458, GET_HIT(monk));

  damage(guard, monk, 20, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(438, GET_HIT(monk));

  /* A trance left before the fight, or a fight ago, is of no account. */
  stop_fighting(monk);
  monk->char_specials.meditating = TRUE;
  damage(guard, monk, 20, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(418, GET_HIT(monk));
  stop_fighting(monk);
  GET_POS(monk) = POS_RESTING;
  monk->char_specials.meditating = TRUE;
  damage(guard, monk, 0, TYPE_HIT);
  stop_fighting(monk);
  damage(guard, monk, 20, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(398, GET_HIT(monk));
  monk->desc = NULL;
}

static void test_getting_up_ends_a_trance_for_good(void)
{
  struct char_data *monk = new_player(CELL);

  GET_POS(monk) = POS_RESTING;
  monk->char_specials.meditating = TRUE;
  do_stand(monk, "", 0, 0);
  TEST_ASSERT_FALSE(IS_MEDITATING(monk));
  do_rest(monk, "", 0, 0);
  TEST_ASSERT_EQUAL_INT(POS_RESTING, GET_POS(monk));
  TEST_ASSERT_FALSE(IS_MEDITATING(monk));

  monk->char_specials.meditating = TRUE;
  do_rest(monk, "", 0, 0);
  TEST_ASSERT_EQUAL_INT(POS_RESTING, GET_POS(monk));
  TEST_ASSERT_FALSE(IS_MEDITATING(monk));
}

static void test_renewal_lasts_eight_hours_however_often_it_is_cast(void)
{
  struct char_data *cleric = new_player(CELL);

  mag_affects(10, cleric, cleric, SPELL_RENEWAL, 0);
  TEST_ASSERT_TRUE(affected_by_spell(cleric, SPELL_RENEWAL));
  cleric->affected->duration = 3;
  mag_affects(10, cleric, cleric, SPELL_RENEWAL, 0);
  TEST_ASSERT_EQUAL_INT(8, cleric->affected->duration);
  TEST_ASSERT_NULL(cleric->affected->next);
}

/* ----- a rogue's circle ----- */

static struct obj_data circling_knife;

/* A rogue who cannot miss, facing a guard who will last. */
static struct char_data *new_rogue(int level, struct char_data *guard)
{
  static struct descriptor_data desc;
  struct char_data *rogue = new_player(CELL);

  memset(&desc, 0, sizeof(desc));
  rogue->desc = &desc;   /* the linkless run away */
  GET_CLASS(rogue) = CLASS_THIEF;
  GET_LEVEL(rogue) = level;
  GET_HITROLL(rogue) = 100;
  GET_HIT(rogue) = GET_MAX_HIT(rogue) = 1000;
  GET_HIT(guard) = GET_MAX_HIT(guard) = 10000;

  memset(&circling_knife, 0, sizeof(circling_knife));
  GET_OBJ_TYPE(&circling_knife) = ITEM_WEAPON;
  GET_OBJ_VAL(&circling_knife, 1) = 1;
  GET_OBJ_VAL(&circling_knife, 2) = 1;
  GET_OBJ_VAL(&circling_knife, 3) = TYPE_PIERCE - TYPE_HIT;
  GET_EQ(rogue, WEAR_WIELD) = &circling_knife;
  return rogue;
}

/* The most that one circle did in many. */
static int best_circle(struct char_data *rogue, struct char_data *guard)
{
  int i, best = 0, before;

  for (i = 0; i < 2000; i++) {
    before = GET_HIT(guard) = 10000;
    do_circle(rogue, "", 0, 0);
    best = MAX(best, before - GET_HIT(guard));
  }

  return best;
}

static void test_a_circle_adds_half_the_sneak_attack_dice(void)
{
  struct char_data *guard = new_guard(CELL);
  struct char_data *rogue = new_rogue(4, guard);
  int best;

  set_fighting(rogue, guard);
  set_fighting(guard, rogue);
  TEST_ASSERT_EQUAL_INT(0, best_circle(rogue, guard));   /* not learned yet */

  /* Level 10 is the SRD's 4th: two dice of sneak attack, and one here. */
  GET_LEVEL(rogue) = 10;
  best = best_circle(rogue, guard);
  TEST_ASSERT_TRUE(best >= 7 && best <= 6 + 2);   /* a natural 20 doubles the knife */

  /* From 25 there are two stabs. */
  GET_LEVEL(rogue) = 25;
  best = best_circle(rogue, guard);
  TEST_ASSERT_TRUE(best > 6 * ((sneak_attack_dice(rogue) + 1) / 2) + 2);
  TEST_ASSERT_TRUE(best <= 2 * (6 * ((sneak_attack_dice(rogue) + 1) / 2) + 2));

  GET_EQ(rogue, WEAR_WIELD) = NULL;
  rogue->desc = NULL;
}

static void test_a_circle_needs_a_foe_who_is_watching_and_a_point(void)
{
  struct char_data *guard = new_guard(CELL);
  struct char_data *tank = new_player(CELL);
  struct char_data *rogue = new_rogue(10, guard);

  do_circle(rogue, "", 0, 0);   /* nobody to circle */
  TEST_ASSERT_NULL(FIGHTING(rogue));

  set_fighting(rogue, guard);
  set_fighting(guard, tank);
  TEST_ASSERT_EQUAL_INT(0, best_circle(rogue, guard));

  FIGHTING(guard) = rogue;
  GET_OBJ_VAL(&circling_knife, 3) = TYPE_SLASH - TYPE_HIT;
  TEST_ASSERT_EQUAL_INT(0, best_circle(rogue, guard));
  GET_OBJ_VAL(&circling_knife, 3) = TYPE_PIERCE - TYPE_HIT;
  TEST_ASSERT_TRUE(best_circle(rogue, guard) > 0);

  GET_EQ(rogue, WEAR_WIELD) = NULL;
  rogue->desc = NULL;
}

/* Harder to kill than any one spell, and never quick enough to dodge it. */
static struct char_data *sturdy_mob(mob_rnum nr)
{
  struct char_data *mob = earthquake_target(nr, 1000);

  GET_SAVE(mob, SAVE_WILL) = -50;
  return mob;
}

static int wounds(struct char_data *ch)
{
  return GET_MAX_HIT(ch) - GET_HIT(ch);
}

static void set_routines(int spellnum, int routines)
{
  spell_info[spellnum].routines = routines;
  spell_info[spellnum].violent = TRUE;
}

static void test_a_fireball_fills_the_room_but_spares_players_and_services(void)
{
  struct char_data *caster = new_player(CELL), *stranger = new_player(CELL);
  struct char_data *idle = sturdy_mob(GUARD), *foe = sturdy_mob(GUARD);
  struct char_data *hidden = sturdy_mob(GUARD), *lurker = sturdy_mob(GUARD);
  struct char_data *safe = sturdy_mob(GUARD), *keeper = sturdy_mob(CAPTIVE);
  struct char_data *pet = new_combat_pet(stranger);
  int old_pk = CONFIG_PK_SETTING;

  set_routines(SPELL_FIREBALL, MAG_AREAS);
  CONFIG_PK_SETTING = CONFIG_PK_FREEFORALL;
  GET_HIT(stranger) = GET_MAX_HIT(stranger) = 1000;
  GET_HIT(pet) = GET_MAX_HIT(pet) = 1000;
  mob_index[CAPTIVE].func = shop_keeper;
  SET_BIT_AR(MOB_FLAGS(safe), MOB_NOKILL);
  SET_BIT_AR(AFF_FLAGS(hidden), AFF_INVISIBLE);
  SET_BIT_AR(AFF_FLAGS(lurker), AFF_INVISIBLE);
  set_fighting(foe, caster);
  set_fighting(lurker, caster);

  TEST_ASSERT_EQUAL_INT(1, call_magic(caster, NULL, NULL, SPELL_FIREBALL, 30, CAST_SPELL));
  CONFIG_PK_SETTING = old_pk;
  TEST_ASSERT_TRUE(wounds(idle) > 0);
  TEST_ASSERT_TRUE(wounds(foe) > 0);
  TEST_ASSERT_TRUE(wounds(lurker) > 0);
  TEST_ASSERT_EQUAL_INT(0, wounds(hidden));
  TEST_ASSERT_EQUAL_INT(0, wounds(safe));
  TEST_ASSERT_EQUAL_INT(0, wounds(keeper));
  TEST_ASSERT_EQUAL_INT(0, wounds(pet));
  TEST_ASSERT_EQUAL_INT(0, wounds(stranger));
}

static void test_a_mob_or_a_potion_burns_only_one(void)
{
  struct char_data *drinker = new_player(CELL);
  struct char_data *mage = sturdy_mob(GUARD), *bystander = sturdy_mob(GUARD);

  set_routines(SPELL_FIREBALL, MAG_AREAS);
  GET_HIT(drinker) = GET_MAX_HIT(drinker) = 1000;
  call_magic(mage, drinker, NULL, SPELL_FIREBALL, 30, CAST_SPELL);
  TEST_ASSERT_TRUE(wounds(drinker) > 0);
  TEST_ASSERT_EQUAL_INT(0, wounds(bystander));

  GET_HIT(drinker) = 1000;
  call_magic(drinker, drinker, NULL, SPELL_FIREBALL, 30, CAST_POTION);
  TEST_ASSERT_TRUE(wounds(drinker) > 0);
  TEST_ASSERT_EQUAL_INT(0, wounds(bystander));
}

static void test_a_fireball_staff_goes_off_once(void)
{
  struct char_data *caster = new_player(CELL);
  struct char_data *mobs_here[4];
  struct obj_data *staff = create_obj();
  char nothing[] = "";
  int i;

  set_routines(SPELL_FIREBALL, MAG_AREAS);
  for (i = 0; i < 4; i++)
    mobs_here[i] = sturdy_mob(GUARD);
  staff->name = strdup("staff");
  staff->short_description = strdup("a staff");
  GET_OBJ_TYPE(staff) = ITEM_STAFF;
  GET_OBJ_VAL(staff, 0) = 25;
  GET_OBJ_VAL(staff, 2) = 1;
  GET_OBJ_VAL(staff, 3) = SPELL_FIREBALL;
  mag_objectmagic(caster, staff, nothing);
  for (i = 0; i < 4; i++) {
    TEST_ASSERT_TRUE(wounds(mobs_here[i]) > 0);
    TEST_ASSERT_TRUE(wounds(mobs_here[i]) <= 60);
  }
}

static void test_a_lightning_bolt_strikes_only_its_victim(void)
{
  struct char_data *caster = new_player(CELL);
  struct char_data *victim = sturdy_mob(GUARD), *other = sturdy_mob(GUARD);

  set_routines(SPELL_LIGHTNING_BOLT, MAG_DAMAGE);
  set_fighting(other, caster);
  call_magic(caster, victim, NULL, SPELL_LIGHTNING_BOLT, 30, CAST_SPELL);
  TEST_ASSERT_TRUE(wounds(victim) > 0);
  TEST_ASSERT_EQUAL_INT(0, wounds(other));
}

static void test_call_lightning_reaches_two_more_who_are_fighting(void)
{
  struct char_data *caster = new_player(CELL);
  struct char_data *victim = sturdy_mob(GUARD), *idle = sturdy_mob(GUARD);
  struct char_data *others[3];
  int i, struck = 0;

  set_routines(SPELL_CALL_LIGHTNING, MAG_DAMAGE);
  for (i = 0; i < 3; i++) {
    others[i] = sturdy_mob(GUARD);
    set_fighting(others[i], caster);
  }
  call_magic(caster, victim, NULL, SPELL_CALL_LIGHTNING, 30, CAST_SPELL);
  TEST_ASSERT_TRUE(wounds(victim) > 0);
  TEST_ASSERT_EQUAL_INT(0, wounds(idle));
  for (i = 0; i < 3; i++) {
    struck += wounds(others[i]) > 0;
    /* Half of four bolts of at most 3d10. */
    TEST_ASSERT_TRUE(wounds(others[i]) <= 60);
  }
  TEST_ASSERT_EQUAL_INT(2, struck);
}

/* The most that a spell does to a fresh victim in many casts. */
static int most_damage(int spellnum, int level)
{
  struct char_data *caster = new_player(CELL), *victim = sturdy_mob(GUARD);
  int i, most = 0;

  for (i = 0; i < 300; i++) {
    GET_HIT(victim) = GET_MAX_HIT(victim);
    mag_damage(level, caster, victim, spellnum, spell_save_type(spellnum));
    most = MAX(most, wounds(victim));
  }
  return most;
}

static void test_harm_stops_at_seventy(void)
{
  TEST_ASSERT_EQUAL_INT(4 * effective_level(21), most_damage(SPELL_HARM, 21));
  TEST_ASSERT_EQUAL_INT(70, most_damage(SPELL_HARM, 50));
}

static void test_chain_lightning_outgrows_a_fireball(void)
{
  TEST_ASSERT_TRUE(most_damage(SPELL_FIREBALL, 50) <= 60);
  TEST_ASSERT_TRUE(most_damage(SPELL_CHAIN_LIGHTNING, 50) > 60);
}

/* Throw witchfire until it lands, and say what it did. A first throw that
 * misses is still the first, so the fight is started over for that. */
static int burn(struct char_data *ch, struct char_data *victim, bool first)
{
  int tries, before;

  for (tries = 0; tries < 200; tries++) {
    if (first) {
      if (FIGHTING(ch))
        stop_fighting(ch);
      if (FIGHTING(victim))
        stop_fighting(victim);
    }
    before = GET_HIT(victim) = GET_MAX_HIT(victim);
    use_gift(GET_LEVEL(ch), ch, victim, SKILL_WITCHFIRE);
    if (GET_HIT(victim) < before)
      return before - GET_HIT(victim);
  }
  return 0;
}

static struct char_data *new_warlock(void)
{
  struct char_data *ch = new_player(CELL);

  GET_CLASS(ch) = CLASS_WARLOCK;
  GET_LEVEL(ch) = 1;
  /* One die and 10. */
  ch->aff_abils.cha = 30;
  spell_info[SKILL_WITCHFIRE].routines = MAG_DAMAGE;
  spell_info[SKILL_WITCHFIRE].violent = TRUE;
  return ch;
}

static void test_the_first_flame_of_each_fight_does_double(void)
{
  struct char_data *ch = new_warlock();
  struct char_data *foe = sturdy_mob(GUARD), *other = sturdy_mob(GUARD);

  TEST_ASSERT_INT_WITHIN(3, 13, burn(ch, foe, TRUE));
  SET_SKILL(ch, GIFT_FIRST_FLAME, 100);
  TEST_ASSERT_INT_WITHIN(5, 27, burn(ch, foe, TRUE));
  TEST_ASSERT_INT_WITHIN(3, 13, burn(ch, foe, FALSE));

  /* Losing one of two enemies does not end the fight. */
  set_fighting(other, ch);
  stop_fighting(foe);
  stop_fighting(ch);
  TEST_ASSERT_INT_WITHIN(3, 13, burn(ch, other, FALSE));

  /* The next fight has its own first flame, even if the enemy begins it. */
  stop_fighting(other);
  stop_fighting(ch);
  set_fighting(foe, ch);
  set_fighting(ch, foe);
  TEST_ASSERT_FALSE(ch->char_specials.witchfire_thrown);
  TEST_ASSERT_INT_WITHIN(5, 27, burn(ch, other, TRUE));
}

static void test_the_hungry_flame_rolls_bigger_dice(void)
{
  struct char_data *ch = new_warlock(), *foe = sturdy_mob(GUARD);
  int i, dam, most = 0;

  SET_SKILL(ch, GIFT_HUNGRY_FLAME, 100);
  for (i = 0; i < 300; i++) {
    dam = burn(ch, foe, FALSE);
    most = MAX(most, dam);
  }
  TEST_ASSERT_EQUAL_INT(18, most);
}

static void test_devouring_fire_heals_a_sixth(void)
{
  struct char_data *ch = new_warlock(), *foe = sturdy_mob(GUARD);
  int tries, dealt = 0;

  spell_info[GIFT_DEVOURING_FIRE].routines = MAG_DAMAGE;
  GET_MAX_HIT(ch) = 1000;
  for (tries = 0; tries < 200 && !dealt; tries++) {
    GET_HIT(ch) = 500;
    GET_HIT(foe) = GET_MAX_HIT(foe);
    use_gift(50, ch, foe, GIFT_DEVOURING_FIRE);
    dealt = wounds(foe);
  }
  TEST_ASSERT_TRUE(dealt > 0);
  TEST_ASSERT_EQUAL_INT(500 + dealt / 6, GET_HIT(ch));
}

static void test_heal_grows_with_level(void)
{
  struct char_data *ch = new_player(CELL);

  GET_MAX_HIT(ch) = 1000;
  GET_HIT(ch) = 100;
  mag_points(26, ch, ch, SPELL_HEAL, 0);
  TEST_ASSERT_EQUAL_INT(100 + 150, GET_HIT(ch));
  GET_HIT(ch) = 100;
  mag_points(50, ch, ch, SPELL_HEAL, 0);
  TEST_ASSERT_EQUAL_INT(100 + 300, GET_HIT(ch));
}

int main(void)
{
  circle_srandom(1);
  UNITY_BEGIN();
  RUN_TEST(test_rescue_completes_when_the_captive_is_left_alive);
  RUN_TEST(test_rescue_waits_while_a_captor_lives);
  RUN_TEST(test_rescue_needs_the_captive_in_the_room);
  RUN_TEST(test_a_player_death_does_not_complete_the_rescue);
  RUN_TEST(test_an_npc_death_in_another_room_does_not_complete_the_rescue);
  RUN_TEST(test_a_missing_kill_victim_does_not_complete_the_rescue);
  RUN_TEST(test_moving_the_dying_guard_preserves_a_local_rescue);
  RUN_TEST(test_death_script_cannot_transfer_a_rescue_to_its_destination);
  RUN_TEST(test_local_kill_completes_a_room_clear);
  RUN_TEST(test_moving_only_the_dying_guard_preserves_a_room_clear);
  RUN_TEST(test_moving_only_the_killer_to_an_empty_target_room_gives_no_clear);
  RUN_TEST(test_killer_brought_to_the_death_room_by_a_script_gets_no_clear);
  RUN_TEST(test_a_living_pet_does_not_complete_the_rescue);
  RUN_TEST(test_rescue_kill_check_rejects_a_dead_charmed_pet);
  RUN_TEST(test_rescue_trigger_rejects_a_dead_former_pet);
  RUN_TEST(test_rescue_fails_when_the_captive_died_first);
  RUN_TEST(test_killing_a_copy_of_the_captive_is_no_rescue);
  RUN_TEST(test_a_dying_captive_does_not_count);
  RUN_TEST(test_a_stunned_captive_still_counts);
  RUN_TEST(test_a_players_pet_may_stay_with_the_captive);
  RUN_TEST(test_a_captors_charmed_minion_blocks_the_rescue);
  RUN_TEST(test_killing_another_players_charmed_pet_does_not_complete_the_rescue);
  RUN_TEST(test_killing_a_pet_after_the_owners_first_hit_does_not_complete_the_rescue);
  RUN_TEST(test_a_former_pet_counts_in_a_later_fight);
  RUN_TEST(test_rescuing_a_former_pets_owner_does_not_make_its_death_count);
  RUN_TEST(test_a_downed_former_pet_still_being_attacked_does_not_count);
  RUN_TEST(test_finishing_a_stunned_pet_while_fighting_another_mob_does_not_count);
  RUN_TEST(test_returning_to_finish_a_dying_pet_does_not_count);
  RUN_TEST(test_recovered_idle_former_pet_counts_in_a_new_fight);
  RUN_TEST(test_healing_a_pet_with_an_active_attacker_preserves_the_fight);
  RUN_TEST(test_a_former_pet_transformed_during_the_fight_does_not_count);
  RUN_TEST(test_a_bashed_pet_stays_stunned_until_it_recovers);
  RUN_TEST(test_a_dead_holder_is_not_rewarded);
  RUN_TEST(test_earthquake_kills_guard_before_captive);
  RUN_TEST(test_earthquake_kills_captive_before_guard);
  RUN_TEST(test_a_replacement_captive_cannot_survive_for_the_original);
  RUN_TEST(test_a_replacement_loaded_before_the_guard_dies_cannot_count);
  RUN_TEST(test_one_earthquake_advances_one_goal_when_the_captive_survives);
  RUN_TEST(test_killing_a_guard_completes_a_legacy_rescue);
  RUN_TEST(test_visiting_a_room_completes_a_quest_with_a_nonpositive_count);
  RUN_TEST(test_room_quest_rewards_only_the_last_goal);
  RUN_TEST(test_healing_a_captive_left_dying_finishes_the_rescue);
  RUN_TEST(test_a_heal_that_leaves_the_captive_dying_finishes_nothing);
  RUN_TEST(test_bandaging_a_captive_left_dying_finishes_the_rescue);
  RUN_TEST(test_healing_a_captive_that_was_not_dying_finishes_nothing);
  RUN_TEST(test_healing_a_dying_pet_finishes_nothing);
  RUN_TEST(test_bandaging_a_dying_pet_finishes_nothing);
  RUN_TEST(test_healing_a_pending_corpse_finishes_nothing);
  RUN_TEST(test_bandaging_a_pending_corpse_finishes_nothing);
  RUN_TEST(test_repeated_treatment_does_not_spend_multi_target_goals);
  RUN_TEST(test_treatment_preserves_multiple_goals_after_the_quest_quantity_is_lowered);
  RUN_TEST(test_treatment_does_not_finish_a_multi_target_quest_with_one_goal_left);
  RUN_TEST(test_healing_the_captive_in_an_already_clear_room_completes_the_rescue);
  RUN_TEST(test_healing_completes_a_rescue_with_a_nonpositive_quantity);
  RUN_TEST(test_bandaging_the_captive_in_an_already_clear_room_completes_the_rescue);
  RUN_TEST(test_healing_a_remote_copy_does_not_rescue_the_local_captive);
  RUN_TEST(test_a_pets_kill_completes_the_rescue);
  RUN_TEST(test_a_groupmates_kill_completes_the_rescue);
  RUN_TEST(test_a_groupmates_pets_kill_completes_the_rescue);
  RUN_TEST(test_a_pets_kill_clears_the_room);
  RUN_TEST(test_a_groupmates_kill_clears_the_room);
  RUN_TEST(test_a_kill_also_clears_the_room_for_the_stage_it_unlocks);
  RUN_TEST(test_a_kill_also_finishes_the_rescue_it_unlocks);
  RUN_TEST(test_a_groupmates_kill_also_clears_the_room_for_the_stage_it_unlocks);
  RUN_TEST(test_a_pets_kill_finishes_its_masters_kill_stage);
  RUN_TEST(test_a_pets_kill_also_clears_the_room_for_the_stage_it_unlocks);
  RUN_TEST(test_a_groupmates_pets_kill_finishes_the_holders_kill_stage);
  RUN_TEST(test_a_pets_kill_in_another_zone_finishes_no_kill_stage);
  RUN_TEST(test_a_pet_freed_by_the_death_script_still_finishes_its_masters_kill_stage);
  RUN_TEST(test_a_pet_bleeding_out_does_not_count_as_its_masters_kill);
  RUN_TEST(test_a_pet_freed_by_the_killing_blow_message_still_completes_the_kill_stage);
  RUN_TEST(test_kill_stage_uses_the_zone_of_the_lethal_hit);
  RUN_TEST(test_joining_the_group_after_the_hit_gives_no_kill_stage);
  RUN_TEST(test_a_pets_kill_during_group_recall_credits_every_group_member);
  RUN_TEST(test_rescuing_a_charmed_captive_does_not_also_complete_the_next_room_clear);
  RUN_TEST(test_a_killer_moved_by_the_death_script_cannot_rescue_for_the_group);
  RUN_TEST(test_a_killing_pet_moved_by_the_death_script_cannot_clear_for_its_master);
  RUN_TEST(test_a_kill_in_another_room_does_not_count);
  RUN_TEST(test_a_groupmates_kill_from_another_room_does_not_count);
  RUN_TEST(test_a_cell_someone_else_cleared_stays_open);
  RUN_TEST(test_a_dead_groupmate_is_not_credited);
  RUN_TEST(test_a_groupmate_a_death_script_kills_gets_no_credit);
  RUN_TEST(test_a_witness_already_dead_before_the_script_gets_no_credit);
  RUN_TEST(test_a_witness_in_dead_position_after_the_script_gets_no_credit);
  RUN_TEST(test_a_groupmate_brought_in_by_the_lethal_hit_message_gets_no_credit);
  RUN_TEST(test_a_healed_victim_can_be_killed_during_the_same_announcement);
  RUN_TEST(test_a_script_killing_a_revived_victim_gives_no_credit_for_the_first_hit);
  RUN_TEST(test_a_reversed_lethal_hit_does_not_credit_a_later_strangers_kill);
  RUN_TEST(test_a_groupmate_a_death_script_brings_in_gets_no_credit);
  RUN_TEST(test_a_groupmate_a_death_script_takes_away_gets_no_credit);
  RUN_TEST(test_killing_a_pet_clears_no_room);
  RUN_TEST(test_a_groupmate_killing_a_pet_after_charm_expires_clears_no_room);
  RUN_TEST(test_a_pet_that_started_the_fight_still_counts_as_a_pet_when_it_dies);
  RUN_TEST(test_a_former_pet_still_in_combat_can_stay_when_the_room_is_cleared);
  RUN_TEST(test_a_groupmate_can_stabilize_the_captive_beside_a_fighting_former_pet);
  RUN_TEST(test_a_recovered_idle_former_pet_must_be_killed_to_clear_the_room);
  RUN_TEST(test_a_players_death_clears_no_room);
  RUN_TEST(test_a_pet_dying_of_its_wounds_credits_nobody);
  RUN_TEST(test_a_groupmate_dying_of_its_wounds_credits_nobody);
  RUN_TEST(test_a_groupmates_earthquake_that_spares_the_captive_completes_the_rescue);
  RUN_TEST(test_a_groupmates_earthquake_must_spare_the_captive);
  RUN_TEST(test_a_groupmates_heal_finishes_the_rescue);
  RUN_TEST(test_a_groupmates_bandage_finishes_the_rescue);
  RUN_TEST(test_a_groupmates_heal_does_not_reward_a_dead_holder);
  RUN_TEST(test_a_heal_from_another_room_credits_nobody);
  RUN_TEST(test_a_healer_in_dead_position_cannot_rescue_for_a_living_groupmate);
  RUN_TEST(test_a_group_heal_heals_a_dying_pet_once);
  RUN_TEST(test_a_mob_charmed_during_an_existing_fight_clears_no_room);
  RUN_TEST(test_killing_a_former_pets_sole_attacker_still_clears_the_room);
  RUN_TEST(test_earthquake_killing_sole_attacker_and_former_pet_gives_no_credit);
  RUN_TEST(test_earthquake_sparing_a_former_pet_whose_sole_attacker_dies_completes_rescue);
  RUN_TEST(test_stunning_a_sole_attacker_mid_area_action_keeps_former_pet_marked);
  RUN_TEST(test_a_poisoned_downed_pet_losing_charm_clears_no_room);
  RUN_TEST(test_a_downed_pet_whose_owner_leaves_clears_no_room);
  RUN_TEST(test_a_downed_former_pet_counts_after_recovering_outside_combat);
  RUN_TEST(test_a_mob_charmed_while_downed_stays_a_pet_when_charm_expires);
  RUN_TEST(test_credit_kill_witnesses_rejects_null_and_living_victims);
  RUN_TEST(test_a_large_group_credits_every_living_quest_holder_in_the_room);
  RUN_TEST(test_an_earthquake_that_makes_a_guard_flee_cannot_count_the_former_pet_it_kills);
  RUN_TEST(test_an_idle_former_pet_counts_in_a_new_fight_before_the_next_heartbeat);
  RUN_TEST(test_a_former_pet_blocks_a_clear_after_its_opponent_recalls);
  RUN_TEST(test_a_teleported_former_pet_counts_in_a_new_fight);
  RUN_TEST(test_a_same_room_teleport_keeps_a_former_pet_in_its_fight);
  RUN_TEST(test_a_rejected_move_keeps_a_former_pet_in_its_fight);
  RUN_TEST(test_a_former_pet_keeps_fighting_an_opponent_teleported_in_place);
  RUN_TEST(test_a_former_pet_attacking_a_dead_guard_counts_in_a_new_fight);
  RUN_TEST(test_a_death_script_healing_a_former_pet_preserves_the_current_kill_credit);
  RUN_TEST(test_a_dying_holder_cannot_share_a_guard_kill_triggered_by_their_death);
  RUN_TEST(test_a_dying_captive_is_not_rescued_by_a_kill_during_its_death);
  RUN_TEST(test_a_cast_trigger_killing_the_last_opponent_preserves_pet_status_for_the_spell);
  RUN_TEST(test_a_cast_trigger_guard_kill_counts_if_the_captive_survives);
  RUN_TEST(test_a_cast_trigger_guard_kill_cannot_rescue_a_captive_killed_by_the_spell);
  RUN_TEST(test_an_earthquake_potion_preserves_pet_status_from_its_consume_trigger);
  RUN_TEST(test_killing_the_last_guard_during_a_poison_death_clears_the_room);
  RUN_TEST(test_healing_a_captive_during_a_guards_poison_death_finishes_the_rescue);
  RUN_TEST(test_a_pet_with_a_stale_combat_link_clears_pet_flag_after_nonlethal_hit);
  RUN_TEST(test_extra_mob_copies_do_not_advance_the_next_quest_stage);
  RUN_TEST(test_multi_target_mob_find_stops_before_the_next_quest_stage);
  RUN_TEST(test_multi_target_mob_find_counts_available_copies_in_room);
  RUN_TEST(test_unchained_mob_find_completes_once_with_multiple_copies);
  RUN_TEST(test_hit_points_decide_who_is_dying);
  RUN_TEST(test_a_new_wound_reopens_a_stable_one);
  RUN_TEST(test_any_healing_stops_the_bleeding);
  RUN_TEST(test_bleeding_ends_one_way_or_the_other);
  RUN_TEST(test_a_dead_player_wakes_in_the_temple_with_everything);
  RUN_TEST(test_a_monster_leaves_the_fallen_for_someone_still_fighting);
  RUN_TEST(test_a_blow_does_double_and_breaks_a_trance);
  RUN_TEST(test_getting_up_ends_a_trance_for_good);
  RUN_TEST(test_renewal_lasts_eight_hours_however_often_it_is_cast);
  RUN_TEST(test_a_circle_adds_half_the_sneak_attack_dice);
  RUN_TEST(test_a_circle_needs_a_foe_who_is_watching_and_a_point);
  RUN_TEST(test_a_fireball_fills_the_room_but_spares_players_and_services);
  RUN_TEST(test_a_mob_or_a_potion_burns_only_one);
  RUN_TEST(test_a_fireball_staff_goes_off_once);
  RUN_TEST(test_a_lightning_bolt_strikes_only_its_victim);
  RUN_TEST(test_call_lightning_reaches_two_more_who_are_fighting);
  RUN_TEST(test_harm_stops_at_seventy);
  RUN_TEST(test_chain_lightning_outgrows_a_fireball);
  RUN_TEST(test_the_first_flame_of_each_fight_does_double);
  RUN_TEST(test_the_hungry_flame_rolls_bigger_dice);
  RUN_TEST(test_devouring_fire_heals_a_sixth);
  RUN_TEST(test_heal_grows_with_level);
  return UNITY_END();
}

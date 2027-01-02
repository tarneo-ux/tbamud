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
#include "handler.h"
#include "spells.h"
#include "act.h"
#include "quest.h"
#include "comm.h"
#include "hybrid.h"
#include "darklight.h"
#include "hunter.h"
#include "caster.h"
#include "balance.h"
#include "constants.h"

/* Globals defined strongly in test_stubs.c */
extern FILE *logfile;
extern struct room_data *world;
extern room_rnum top_of_world;
extern struct index_data *mob_index;
extern mob_rnum top_of_mobt;

/* db.c is not linked, so the quest table lives here. */
struct aq_data *aquest_table = NULL;
qst_rnum total_quests = 0;
struct message_list fight_messages[MAX_MESSAGES];
int base_attack_bonus(int class_num, int level)
{ (void)class_num; (void)level; return 0; }
int base_save_bonus(int class_num, int type, int level)
{ (void)class_num; (void)type; (void)level; return 0; }

/* generic_complete_quest() refers to these; the fixture quests reward no
 * gold, experience or object, so none of them is reached. */
obj_rnum real_object(obj_vnum vnum) { (void)vnum; return NOTHING; }
struct obj_data *read_object(obj_vnum nr, int type) { (void)nr; (void)type; return NULL; }
static struct char_data *exp_gainer = NULL;
static int exp_gained = 0;
void gain_exp(struct char_data *ch, int gain)
{
  if (gain > 0) {
    exp_gainer = ch;
    exp_gained = gain;
  }
}
int increase_gold(struct char_data *ch, int amt) { (void)ch; return amt; }

/* The fixture controls scripts and movement, and stubs shops and mobile memory. */
mob_rnum real_mobile(mob_vnum vnum) { (void)vnum; return NOBODY; }
int ok_damage_shopkeeper(struct char_data *ch, struct char_data *victim)
{ (void)ch; (void)victim; return TRUE; }
int damage_mtrigger(struct char_data *ch, struct char_data *victim, int dam, int attacktype)
{ (void)ch; (void)victim; (void)attacktype; return dam; }
void fight_mtrigger(struct char_data *ch) { (void)ch; }
void hitprcnt_mtrigger(struct char_data *ch) { (void)ch; }
int backstab_mult(int level) { (void)level; return 4; }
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

/* What extract_char() does to a mob before raw_kill() runs the checks. */
static void kill_mob(struct char_data *mob)
{
  SET_BIT_AR(MOB_FLAGS(mob), MOB_NOTDEADYET);
}

/* The rescue check raw_kill() runs for the holder once mob has died. */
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
  pet = down_pet_while_fighting_another_mob(holder, 11);
  TEST_ASSERT_EQUAL_INT(POS_STUNNED, GET_POS(pet));
  TEST_ASSERT_EQUAL_INT(-1, damage(holder, pet, 30, TYPE_HIT));
  assert_not_rescued(holder);
  TEST_ASSERT_EQUAL_INT(1, GET_QUEST_COUNTER(holder));
}

static void test_returning_to_finish_an_incapacitated_pet_does_not_count(void)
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
  TEST_ASSERT_EQUAL_INT(POS_INCAP, GET_POS(pet));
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
  TEST_ASSERT_EQUAL_INT(POS_INCAP, GET_POS(pet));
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
  SET_SKILL(owner, SKILL_BASH, 101);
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

static int hurt(struct char_data *ch)
{
  return GET_MAX_HIT(ch) - GET_HIT(ch);
}

static struct char_data *sturdy_player(void)
{
  struct char_data *ch = new_player(CELL);

  GET_HIT(ch) = GET_MAX_HIT(ch) = 1000;
  return ch;
}

static void test_a_players_fireball_hits_every_monster_and_nobody_else(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *bystander = sturdy_player();
  struct char_data *pet = new_pet(bystander, CELL);
  struct char_data *first = earthquake_target(GUARD, 1000);
  struct char_data *second = earthquake_target(GUARD, 1000);
  struct char_data *protected = earthquake_target(GUARD, 1000);

  GET_HIT(pet) = GET_MAX_HIT(pet) = 1000;
  SET_BIT_AR(MOB_FLAGS(protected), MOB_NOKILL);
  mag_areas(15, caster, SPELL_FIREBALL, SAVING_REFLEX);
  TEST_ASSERT_GREATER_THAN_INT(0, hurt(first));
  TEST_ASSERT_GREATER_THAN_INT(0, hurt(second));
  TEST_ASSERT_EQUAL_INT(0, hurt(protected));
  TEST_ASSERT_EQUAL_INT(0, hurt(pet));
  TEST_ASSERT_EQUAL_INT(0, hurt(bystander));
  TEST_ASSERT_EQUAL_INT(0, hurt(caster));
}

static void test_a_monsters_fireball_hits_only_players(void)
{
  struct char_data *caster = earthquake_target(GUARD, 1000);
  struct char_data *ally = earthquake_target(GUARD, 1000);
  struct char_data *one = sturdy_player();
  struct char_data *two = sturdy_player();
  struct char_data *pet = new_pet(two, CELL);

  GET_HIT(pet) = GET_MAX_HIT(pet) = 1000;
  mag_areas(15, caster, SPELL_FIREBALL, SAVING_REFLEX);
  TEST_ASSERT_GREATER_THAN_INT(0, hurt(one));
  TEST_ASSERT_GREATER_THAN_INT(0, hurt(two));
  TEST_ASSERT_EQUAL_INT(0, hurt(ally));
  TEST_ASSERT_EQUAL_INT(0, hurt(pet));
}

static void test_a_pets_fireball_is_on_the_players_side(void)
{
  struct char_data *owner = sturdy_player();
  struct char_data *pet = new_pet(owner, CELL);
  struct char_data *enemy = earthquake_target(GUARD, 1000);

  mag_areas(15, pet, SPELL_FIREBALL, SAVING_REFLEX);
  TEST_ASSERT_GREATER_THAN_INT(0, hurt(enemy));
  TEST_ASSERT_EQUAL_INT(0, hurt(owner));
}

static void test_fireball_damage_stops_growing_at_level_ten(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 30000);
  int i, before, most = 0;

  for (i = 0; i < 300; i++) {
    before = GET_HIT(mob);
    mag_damage(30, caster, mob, SPELL_FIREBALL, SAVING_NONE);
    most = MAX(most, before - GET_HIT(mob));
  }
  TEST_ASSERT_TRUE(most > 35 && most <= 60);
}

static void test_a_staff_casts_an_area_spell_once(void)
{
  struct char_data *holder = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 1000);
  struct obj_data *staff = calloc(1, sizeof(*staff));
  char target[] = "";

  TEST_ASSERT_NOT_NULL(staff);
  earthquake_target(GUARD, 1000);
  earthquake_target(GUARD, 1000);
  earthquake_target(GUARD, 1000);
  spell_info[SPELL_EARTHQUAKE].routines = MAG_AREAS;
  GET_OBJ_TYPE(staff) = ITEM_STAFF;
  GET_OBJ_VAL(staff, 0) = 1;
  GET_OBJ_VAL(staff, 1) = GET_OBJ_VAL(staff, 2) = 2;
  GET_OBJ_VAL(staff, 3) = SPELL_EARTHQUAKE;
  mag_objectmagic(holder, staff, target);
  TEST_ASSERT_EQUAL_INT(1, GET_OBJ_VAL(staff, 2));
  /* One earthquake at level 1 does at most 2d8 + 1. */
  TEST_ASSERT_TRUE(hurt(mob) >= 1 && hurt(mob) <= 17);
  free(staff);
}

/* Each hit of color spray does 4d6, 14 on average. The first two tests repeat the
 * spell 100 times and tell the number of hits from the total. */
static void test_color_spray_hits_a_lone_monster_three_times(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 30000);
  int i;

  for (i = 0; i < 100; i++)
    TEST_ASSERT_EQUAL_INT(0, mag_multi(11, caster, mob, SPELL_COLOR_SPRAY, SAVING_NONE));
  /* 300 hits average 4200, with a standard deviation of about 59. */
  TEST_ASSERT_INT_WITHIN(400, 4200, hurt(mob));
}

static void test_color_spray_gives_the_extra_hit_to_the_target(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *target = earthquake_target(GUARD, 30000);
  struct char_data *other = earthquake_target(GUARD, 30000);
  int i;

  set_fighting(other, caster);
  for (i = 0; i < 100; i++)
    mag_multi(11, caster, target, SPELL_COLOR_SPRAY, SAVING_NONE);
  TEST_ASSERT_INT_WITHIN(400, 2800, hurt(target));
  TEST_ASSERT_INT_WITHIN(300, 1400, hurt(other));
}

static void test_color_spray_spares_everyone_outside_the_fight(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *stranger = sturdy_player();
  struct char_data *pet = new_pet(caster, CELL);
  struct char_data *target = earthquake_target(GUARD, 1000);
  struct char_data *idle = earthquake_target(GUARD, 1000);
  struct char_data *elsewhere = earthquake_target(GUARD, 1000);

  GET_HIT(pet) = GET_MAX_HIT(pet) = 1000;
  set_fighting(elsewhere, stranger);
  mag_multi(11, caster, target, SPELL_COLOR_SPRAY, SAVING_NONE);
  TEST_ASSERT_GREATER_THAN_INT(0, hurt(target));
  TEST_ASSERT_EQUAL_INT(0, hurt(idle));
  TEST_ASSERT_EQUAL_INT(0, hurt(elsewhere));
  TEST_ASSERT_EQUAL_INT(0, hurt(stranger));
  TEST_ASSERT_EQUAL_INT(0, hurt(pet));
  TEST_ASSERT_EQUAL_INT(0, hurt(caster));
}

static void test_color_spray_reaches_monsters_fighting_the_group(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *friend = sturdy_player();
  struct char_data *pet = new_pet(friend, CELL);
  struct char_data *target = earthquake_target(GUARD, 1000);
  struct char_data *on_friend = earthquake_target(GUARD, 1000);
  struct char_data *on_pet = earthquake_target(GUARD, 1000);

  join_group(friend, create_group(caster));
  set_fighting(on_friend, friend);
  set_fighting(on_pet, pet);
  mag_multi(11, caster, target, SPELL_COLOR_SPRAY, SAVING_NONE);
  TEST_ASSERT_TRUE(hurt(target) >= 4 && hurt(target) <= 24);
  TEST_ASSERT_TRUE(hurt(on_friend) >= 4 && hurt(on_friend) <= 24);
  TEST_ASSERT_TRUE(hurt(on_pet) >= 4 && hurt(on_pet) <= 24);
}

static void test_color_spray_moves_on_when_the_target_dies(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *target = earthquake_target(GUARD, 1);
  struct char_data *other = earthquake_target(GUARD, 1000);

  set_fighting(other, caster);
  TEST_ASSERT_EQUAL_INT(-1, mag_multi(11, caster, target, SPELL_COLOR_SPRAY, SAVING_NONE));
  TEST_ASSERT_TRUE(DEAD(target));
  /* Both hits that were left. */
  TEST_ASSERT_TRUE(hurt(other) >= 8 && hurt(other) <= 48);
}

static void test_a_monsters_color_spray_hits_only_players_fighting_it(void)
{
  struct char_data *caster = earthquake_target(GUARD, 1000);
  struct char_data *ally = earthquake_target(GUARD, 1000);
  struct char_data *target = sturdy_player();
  struct char_data *attacker = sturdy_player();
  struct char_data *bystander = sturdy_player();

  set_fighting(attacker, caster);
  mag_multi(11, caster, target, SPELL_COLOR_SPRAY, SAVING_NONE);
  TEST_ASSERT_GREATER_THAN_INT(0, hurt(target));
  TEST_ASSERT_GREATER_THAN_INT(0, hurt(attacker));
  TEST_ASSERT_EQUAL_INT(0, hurt(bystander));
  TEST_ASSERT_EQUAL_INT(0, hurt(ally));
}

static void test_a_staff_casts_a_multitarget_spell_once(void)
{
  struct char_data *holder = sturdy_player();
  struct char_data *enemy = earthquake_target(GUARD, 1000);
  struct char_data *idle = earthquake_target(GUARD, 1000);
  struct obj_data *staff = calloc(1, sizeof(*staff));
  char target[] = "";

  TEST_ASSERT_NOT_NULL(staff);
  set_fighting(enemy, holder);
  spell_info[SPELL_COLOR_SPRAY].routines = MAG_MULTI;
  GET_OBJ_TYPE(staff) = ITEM_STAFF;
  GET_OBJ_VAL(staff, 0) = 11;
  GET_OBJ_VAL(staff, 1) = GET_OBJ_VAL(staff, 2) = 2;
  GET_OBJ_VAL(staff, 3) = SPELL_COLOR_SPRAY;
  mag_objectmagic(holder, staff, target);
  TEST_ASSERT_TRUE(hurt(enemy) >= 6 && hurt(enemy) <= 72);
  TEST_ASSERT_EQUAL_INT(0, hurt(idle));
  free(staff);
}

/* Cast a spell many times without a save and check the range of one casting. */
static void assert_cast_damage(void (*cast)(struct char_data *, struct char_data *, int), int spellnum, int low, int high)
{
  struct char_data *caster = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 30000);
  int i, before, dealt;

  for (i = 0; i < 200; i++) {
    before = GET_HIT(mob);
    cast(caster, mob, spellnum);
    dealt = before - GET_HIT(mob);
    TEST_ASSERT_TRUE_MESSAGE(dealt >= low && dealt <= high, "damage out of range");
  }
}

static void cast_multi(struct char_data *ch, struct char_data *mob, int spellnum)
{
  mag_multi(24, ch, mob, spellnum, SAVING_NONE);
}

static void cast_area(struct char_data *ch, struct char_data *mob, int spellnum)
{
  (void)mob;
  mag_areas(24, ch, spellnum, SAVING_NONE);
}

static void test_scorching_ray_and_chain_lightning_do_their_damage(void)
{
  assert_cast_damage(cast_multi, SPELL_SCORCHING_RAY, 9, 39);
  assert_cast_damage(cast_multi, SPELL_CHAIN_LIGHTNING, 10, 100);
}

static void test_ice_storm_does_its_damage(void)
{
  assert_cast_damage(cast_area, SPELL_ICE_STORM, 8, 48);
}

static void test_flame_strike_does_its_damage(void)
{
  assert_cast_damage(cast_area, SPELL_FLAME_STRIKE, 8, 64);
}

static void test_holy_word_does_its_damage(void)
{
  assert_cast_damage(cast_area, SPELL_HOLY_WORD, 10, 80);
}

static void test_the_new_spells_have_the_right_saves(void)
{
  TEST_ASSERT_EQUAL_INT(SAVING_FORT, spell_save_type(SPELL_DISINTEGRATE));
  TEST_ASSERT_EQUAL_INT(SAVING_WILL, spell_save_type(SPELL_HOLY_WORD));
  TEST_ASSERT_EQUAL_INT(SAVING_WILL, spell_save_type(SPELL_SLOW));
  TEST_ASSERT_EQUAL_INT(SAVING_NONE, spell_save_type(SPELL_SCORCHING_RAY));
  TEST_ASSERT_EQUAL_INT(SAVING_NONE, spell_save_type(SPELL_ICE_STORM));
  TEST_ASSERT_EQUAL_INT(SAVING_REFLEX, spell_save_type(SPELL_FLAME_STRIKE));
  TEST_ASSERT_EQUAL_INT(SAVING_REFLEX, spell_save_type(SPELL_CHAIN_LIGHTNING));
}

static void test_chain_lightning_spreads_over_five_enemies(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *mobs[6];
  int i, hit = 0;

  for (i = 0; i < 6; i++) {
    mobs[i] = earthquake_target(GUARD, 1000);
    set_fighting(mobs[i], caster);
  }
  mag_multi(24, caster, mobs[0], SPELL_CHAIN_LIGHTNING, SAVING_NONE);
  TEST_ASSERT_GREATER_THAN_INT(0, hurt(mobs[0]));
  for (i = 0; i < 6; i++) {
    TEST_ASSERT_TRUE(hurt(mobs[i]) <= 20);
    hit += hurt(mobs[i]) > 0;
  }
  TEST_ASSERT_EQUAL_INT(5, hit);
}

/* Reciting a scroll without a target reads it on the reader, which a spell that
 * looks for its own targets must not do. */
static void test_a_multitarget_scroll_never_hits_its_reader(void)
{
  struct char_data *reader = sturdy_player();
  struct char_data *enemy = earthquake_target(GUARD, 1000);
  struct obj_data *scroll = create_obj();
  char target[] = "";

  TEST_ASSERT_NOT_NULL(scroll);
  set_fighting(reader, enemy);
  spell_info[SPELL_SCORCHING_RAY].routines = MAG_MULTI;
  spell_info[SPELL_SCORCHING_RAY].name = "scorching ray";
  IN_ROOM(scroll) = NOWHERE;
  GET_OBJ_RNUM(scroll) = NOTHING;
  GET_OBJ_TYPE(scroll) = ITEM_SCROLL;
  GET_OBJ_VAL(scroll, 0) = 8;
  GET_OBJ_VAL(scroll, 1) = SPELL_SCORCHING_RAY;
  GET_OBJ_VAL(scroll, 2) = GET_OBJ_VAL(scroll, 3) = -1;
  mag_objectmagic(reader, scroll, target);
  free(scroll);  /* free_obj() is stubbed in this fixture. */
  TEST_ASSERT_EQUAL_INT(0, hurt(reader));
  TEST_ASSERT_TRUE(hurt(enemy) >= 9 && hurt(enemy) <= 39);
}

/* Cast a damage spell over and over at a monster with the best possible save,
 * and check that every cast does between low and high damage. */
static void assert_damage_without_save(struct char_data *caster, int level, int spellnum, int low, int high)
{
  struct char_data *mob = earthquake_target(GUARD, 30000);
  int i, before, dealt;

  GET_SAVE(mob, SAVING_FORT) = GET_SAVE(mob, SAVING_REFLEX) = GET_SAVE(mob, SAVING_WILL) = 100;
  for (i = 0; i < 300; i++) {
    before = GET_HIT(mob);
    mag_damage(level, caster, mob, spellnum, spell_save_type(spellnum));
    dealt = before - GET_HIT(mob);
    TEST_ASSERT_TRUE_MESSAGE(dealt >= low && dealt <= high, "damage out of range");
  }
}

static void test_missiles_and_shocking_grasp_cannot_be_resisted(void)
{
  struct char_data *caster = new_player(CELL);

  assert_damage_without_save(caster, 1, SPELL_MAGIC_MISSILE, 4, 10);
  assert_damage_without_save(caster, 21, SPELL_MAGIC_MISSILE, 12, 30);
  GET_CLASS(caster) = CLASS_MAGIC_USER;
  assert_damage_without_save(caster, 7, SPELL_SHOCKING_GRASP, 10, 35);
  GET_CLASS(caster) = CLASS_WARRIOR;
  assert_damage_without_save(caster, 10, SPELL_SHOCKING_GRASP, 6, 21);
}

static void test_magic_missile_gains_a_missile_every_five_levels(void)
{
  TEST_ASSERT_EQUAL_INT(2, magic_missile_count(0));
  TEST_ASSERT_EQUAL_INT(2, magic_missile_count(5));
  TEST_ASSERT_EQUAL_INT(3, magic_missile_count(6));
  TEST_ASSERT_EQUAL_INT(4, magic_missile_count(11));
  TEST_ASSERT_EQUAL_INT(5, magic_missile_count(20));
  TEST_ASSERT_EQUAL_INT(6, magic_missile_count(21));
  TEST_ASSERT_EQUAL_INT(6, magic_missile_count(50));
}

/* What debug mode shows one character. */
static struct char_data *debug_reader;
static char debug_text[4096];

size_t send_to_char(struct char_data *ch, const char *messg, ...)
{
  size_t len = strlen(debug_text);
  va_list args;

  if (!ch || ch != debug_reader)
    return 0;
  va_start(args, messg);
  vsnprintf(debug_text + len, sizeof(debug_text) - len, messg, args);
  va_end(args);
  return strlen(debug_text) - len;
}

static void read_debug_text(struct char_data *reader, int mode)
{
  debug_reader = reader;
  *debug_text = '\0';
  CONFIG_DEBUG_MODE = mode;
}

static void stop_reading_debug_text(void)
{
  debug_reader = NULL;
  CONFIG_DEBUG_MODE = OFF;
}

static void test_debug_mode_shows_every_missile(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 1000);
  int one = 0, two = 0, three = 0, total = 0;
  char *rolls;

  spell_info[SPELL_MAGIC_MISSILE].name = "magic missile";
  read_debug_text(caster, NRM);
  mag_damage(6, caster, mob, SPELL_MAGIC_MISSILE, SAVING_NONE);
  stop_reading_debug_text();

  rolls = strstr(debug_text, "1d4+1 for each of 3 missiles: ");
  TEST_ASSERT_NOT_NULL(rolls);
  TEST_ASSERT_EQUAL_INT(4, sscanf(rolls, "1d4+1 for each of 3 missiles: %d + %d + %d = %d", &one, &two, &three, &total));
  TEST_ASSERT_EQUAL_INT(total, one + two + three);
  TEST_ASSERT_EQUAL_INT(hurt(mob), total);
  TEST_ASSERT_NOT_NULL(strstr(debug_text, "No attack roll, no save"));
}

static void test_debug_mode_shows_the_save_against_a_spell(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 30000);
  int i, before, rolled, halved, saves = 0, fails = 0;
  char *text;

  spell_info[SPELL_FIREBALL].name = "fireball";
  for (i = 0; i < 200; i++) {
    before = GET_HIT(mob);
    read_debug_text(caster, NRM);
    mag_damage(10, caster, mob, SPELL_FIREBALL, SAVING_REFLEX);
    stop_reading_debug_text();
    TEST_ASSERT_NOT_NULL(strstr(debug_text, "Reflex save"));
    text = strstr(debug_text, "10d6 = ");
    TEST_ASSERT_NOT_NULL(text);
    if (sscanf(text, "10d6 = %d. No attack roll, save halves it to %d", &rolled, &halved) == 2) {
      TEST_ASSERT_EQUAL_INT(rolled / 2, halved);
      TEST_ASSERT_EQUAL_INT(before - GET_HIT(mob), halved);
      saves++;
    } else {
      TEST_ASSERT_NOT_NULL(strstr(text, "save failed"));
      TEST_ASSERT_EQUAL_INT(before - GET_HIT(mob), rolled);
      fails++;
    }
  }
  /* A natural 20 saves and a natural 1 fails, so both turn up. */
  TEST_ASSERT_TRUE(saves > 0 && fails > 0);
}

/* Cast a lightning bolt with debug mode on. Returns the damage dealt, and the
 * rolled damage in rolled. */
static int debug_lightning_bolt(struct char_data *caster, struct char_data *mob, int level, int *rolled)
{
  int before = GET_HIT(mob);
  char *text;

  read_debug_text(caster, NRM);
  mag_damage(level, caster, mob, SPELL_LIGHTNING_BOLT, SAVING_NONE);
  stop_reading_debug_text();
  text = strstr(debug_text, "+7 = ");
  TEST_ASSERT_NOT_NULL(text);
  TEST_ASSERT_EQUAL_INT(1, sscanf(text, "+7 = %d", rolled));
  return before - GET_HIT(mob);
}

static void test_mage_spells_grow_above_level_30(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 30000);
  int rolled, dealt;

  spell_info[SPELL_LIGHTNING_BOLT].name = "lightning bolt";
  GET_CLASS(caster) = CLASS_MAGIC_USER;
  dealt = debug_lightning_bolt(caster, mob, 30, &rolled);
  TEST_ASSERT_EQUAL_INT(rolled, dealt);
  TEST_ASSERT_NULL(strstr(debug_text, "raised to"));

  dealt = debug_lightning_bolt(caster, mob, 40, &rolled);
  TEST_ASSERT_EQUAL_INT(rolled * 135 / 100, dealt);
  dealt = debug_lightning_bolt(caster, mob, 50, &rolled);
  TEST_ASSERT_EQUAL_INT(rolled * 170 / 100, dealt);
  TEST_ASSERT_NOT_NULL(strstr(debug_text, "raised to"));

  /* Other classes keep the damage they had. */
  GET_CLASS(caster) = CLASS_CLERIC;
  dealt = debug_lightning_bolt(caster, mob, 50, &rolled);
  TEST_ASSERT_EQUAL_INT(rolled, dealt);
}

static void test_monsters_can_shrug_off_spell_damage(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 30000);
  int rolled, dealt;

  spell_info[SPELL_LIGHTNING_BOLT].name = "lightning bolt";
  GET_CLASS(caster) = CLASS_CLERIC;
  mob->mob_specials.spell_reduction = 20;
  dealt = debug_lightning_bolt(caster, mob, 50, &rolled);
  TEST_ASSERT_EQUAL_INT(rolled - rolled * 20 / 100, dealt);
  TEST_ASSERT_NOT_NULL(strstr(debug_text, "reduced by 20% to "));

  mob->mob_specials.spell_reduction = 0;
  dealt = debug_lightning_bolt(caster, mob, 50, &rolled);
  TEST_ASSERT_EQUAL_INT(rolled, dealt);
  TEST_ASSERT_NULL(strstr(debug_text, "reduced by"));
}

static void test_tough_hides_stop_blows_but_not_spells(void)
{
  struct char_data *player = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 30000);

  mob->mob_specials.weapon_reduction = 30;
  TEST_ASSERT_EQUAL_INT(70, damage(player, mob, 100, TYPE_SLASH));
  TEST_ASSERT_EQUAL_INT(70, damage(player, mob, 100, TYPE_BLUDGEON));
  TEST_ASSERT_EQUAL_INT(35, damage(player, mob, 50, SKILL_KICK));
  TEST_ASSERT_EQUAL_INT(1, damage(player, mob, 1, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(50, damage(player, mob, 50, SPELL_HARM));
  TEST_ASSERT_EQUAL_INT(50, damage(player, mob, 50, SKILL_TURN_UNDEAD));

  mob->mob_specials.weapon_reduction = 0;
  TEST_ASSERT_EQUAL_INT(100, damage(player, mob, 100, TYPE_SLASH));
}

static void test_shield_takes_damage_before_hit_points(void)
{
  struct char_data *player = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 1000);
  int hit = GET_HIT(player);

  mag_affects(20, player, player, SPELL_MANA_SHIELD, SAVING_WILL);
  TEST_ASSERT_EQUAL_INT(40, damage(mob, player, 40, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(hit, GET_HIT(player));
  TEST_ASSERT_EQUAL_INT(20, shield_points(player));

  /* What the shield cannot take gets through. */
  damage(mob, player, 30, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(hit - 10, GET_HIT(player));
  TEST_ASSERT_NULL(shield_affect(player));
}

static void test_debug_mode_numbers_the_hits_of_a_multitarget_spell(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 1000);

  spell_info[SPELL_SCORCHING_RAY].name = "scorching ray";
  read_debug_text(caster, NRM);
  mag_multi(7, caster, mob, SPELL_SCORCHING_RAY, SAVING_NONE);
  stop_reading_debug_text();
  TEST_ASSERT_NOT_NULL(strstr(debug_text, "(hit 1 of 3): 2d6+1 = "));
  TEST_ASSERT_NOT_NULL(strstr(debug_text, "(hit 2 of 3): 2d6+1 = "));
  TEST_ASSERT_NOT_NULL(strstr(debug_text, "(hit 3 of 3): 2d6+1 = "));
}

/* No spell has an attack roll yet, so give one to a spell for the test. */
static void test_a_spell_attack_is_rolled_and_shown(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 30000);
  long routines = spell_info[SPELL_SCORCHING_RAY].routines;
  int i, before, dealt, hits = 0, misses = 0;

  GET_POS(mob) = POS_STANDING;
  spell_info[SPELL_SCORCHING_RAY].name = "scorching ray";
  spell_info[SPELL_SCORCHING_RAY].routines = MAG_DAMAGE | MAG_ATTACK;
  for (i = 0; i < 300; i++) {
    before = GET_HIT(mob);
    read_debug_text(caster, NRM);
    mag_damage(7, caster, mob, SPELL_SCORCHING_RAY, SAVING_NONE);
    stop_reading_debug_text();
    dealt = before - GET_HIT(mob);
    TEST_ASSERT_NOT_NULL(strstr(debug_text, "Your scorching ray attack on "));
    if (strstr(debug_text, ": miss]")) {
      TEST_ASSERT_EQUAL_INT(0, dealt);
      TEST_ASSERT_NULL(strstr(debug_text, "2d6"));
      misses++;
    } else {
      TEST_ASSERT_NOT_NULL(strstr(debug_text, ": hit]"));
      TEST_ASSERT_NOT_NULL(strstr(debug_text, "Attack hit, no save"));
      TEST_ASSERT_TRUE(dealt >= 3 && dealt <= 13);
      hits++;
    }
  }
  spell_info[SPELL_SCORCHING_RAY].routines = routines;
  /* A natural 1 misses and a natural 20 hits, so both turn up. */
  TEST_ASSERT_TRUE(hits > 0 && misses > 0);
}

static void test_brief_debug_mode_hides_spell_rolls(void)
{
  struct char_data *caster = sturdy_player();
  struct char_data *mob = earthquake_target(GUARD, 1000);

  read_debug_text(caster, BRF);
  mag_damage(11, caster, mob, SPELL_MAGIC_MISSILE, SAVING_NONE);
  stop_reading_debug_text();
  TEST_ASSERT_NULL(strstr(debug_text, "1d4"));
}

static void test_energy_drain_heals_the_caster_for_half(void)
{
  struct char_data *caster = new_player(CELL);
  struct char_data *mob = earthquake_target(GUARD, 1000);

  GET_MAX_HIT(caster) = 500;
  GET_HIT(caster) = 100;
  mag_damage(13, caster, mob, SPELL_ENERGY_DRAIN, spell_save_type(SPELL_ENERGY_DRAIN));
  TEST_ASSERT_TRUE(GET_HIT(mob) <= 995 && GET_HIT(mob) >= 970);
  TEST_ASSERT_EQUAL_INT(100 + (1000 - GET_HIT(mob)) / 2, GET_HIT(caster));

  GET_HIT(caster) = 499;  /* never above the maximum */
  mag_damage(13, caster, mob, SPELL_ENERGY_DRAIN, SAVING_NONE);
  TEST_ASSERT_EQUAL_INT(500, GET_HIT(caster));
}

static void test_a_killing_energy_drain_heals_only_what_was_left(void)
{
  struct char_data *caster = new_player(CELL);
  struct char_data *mob = earthquake_target(GUARD, 4);
  int i;

  GET_MAX_HIT(caster) = 500;
  GET_HIT(caster) = 100;
  /* A low roll can leave the victim dying instead of dead. */
  for (i = 0; i < 10 && !DEAD(mob); i++)
    mag_damage(13, caster, mob, SPELL_ENERGY_DRAIN, SAVING_NONE);
  TEST_ASSERT_TRUE(DEAD(mob));
  TEST_ASSERT_EQUAL_INT(102, GET_HIT(caster));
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
  give_quest(holder, Q_RESCUE);
  holder_sees_death(holder, guard);
  assert_not_rescued(holder);

  do_bandage(holder, arg, 0, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(captive));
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
  give_quest(holder, Q_RESCUE);
  do_bandage(holder, arg, 0, 0);
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(pet));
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
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(captive));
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
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(captive));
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
  raw_kill(guard, pet);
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
  raw_kill(guard, mate);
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
  raw_kill(guard, pet);
  assert_rescued(holder);
}

static void test_a_pets_kill_clears_the_room(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *pet = new_pet(holder, CELL);
  struct char_data *guard = new_guard(CELL);

  give_room_clear_quest(holder, CELL);
  raw_kill(guard, pet);
  assert_cleared(holder);  /* the pet is still in the room */
}

static void test_a_groupmates_kill_clears_the_room(void)
{
  struct char_data *holder = new_player(CELL);
  struct char_data *mate = new_player(CELL);
  struct char_data *guard = new_guard(CELL);

  group_up(holder, mate);
  give_room_clear_quest(holder, CELL);
  raw_kill(guard, mate);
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
  raw_kill(guard, pet);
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
  raw_kill(guard, mate);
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
  raw_kill(guard, mate);
  assert_not_rescued(holder);
}

static void test_a_cell_someone_else_cleared_stays_open(void)
{
  struct char_data *holder = new_player(HALL);
  struct char_data *stranger = new_player(CELL);
  struct char_data *guard = new_guard(CELL);

  new_mob(CAPTIVE, CELL);
  give_quest(holder, Q_RESCUE);
  raw_kill(guard, stranger);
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
  raw_kill(guard, mate);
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
  raw_kill(guard, mate);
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
  script_damage(victim, -11, DAMAGE_NONE);
  TEST_ASSERT_EQUAL_INT(POS_MORTALLYW, GET_POS(victim));
  script_damage(victim, 1, DAMAGE_NONE);
  TEST_ASSERT_FALSE(DEAD(victim));
  script_damage(victim, 1, DAMAGE_NONE);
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
  raw_kill(guard, mate);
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
  raw_kill(guard, mate);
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
  raw_kill(pet, pet);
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
  raw_kill(hireling, hireling);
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

/* Someone hurt but not dying, with a medic whose roll never fails. */
static struct char_data *new_medic(void)
{
  struct char_data *medic = new_player(CELL);

  SET_SKILL(medic, SKILL_BANDAGE, 101);
  GET_LEVEL(medic) = 10;
  return medic;
}

static struct char_data *new_patient(int hit)
{
  static char name[] = "patient";
  struct char_data *patient = new_mob(CAPTIVE, CELL);

  patient->player.name = name;
  GET_MAX_HIT(patient) = 100;
  GET_HIT(patient) = hit;
  update_pos(patient);
  return patient;
}

static void test_a_bandage_heals_once_a_minute(void)
{
  char arg[] = "patient";
  struct char_data *medic = new_medic();
  struct char_data *patient = new_patient(20);
  int healed;

  do_bandage(medic, arg, 0, 0);
  healed = GET_HIT(patient);
  TEST_ASSERT_INT_WITHIN(4, 34, healed);  /* 20 + 1d8 + 10; 31 to 38 */

  do_bandage(medic, arg, 0, 0);
  TEST_ASSERT_EQUAL_INT(healed, GET_HIT(patient));

  patient->char_specials.bandaged -= 60;
  do_bandage(medic, arg, 0, 0);
  TEST_ASSERT_GREATER_THAN_INT(healed, GET_HIT(patient));
}

static void test_a_bandage_heals_the_dying_from_zero(void)
{
  char arg[] = "patient";
  struct char_data *medic = new_medic();
  struct char_data *patient = new_patient(-8);

  do_bandage(medic, arg, 0, 0);
  TEST_ASSERT_INT_WITHIN(4, 14, GET_HIT(patient));  /* 0 + 1d8 + 10 */
  TEST_ASSERT_EQUAL_INT(POS_STANDING, GET_POS(patient));

  /* Dying again within the minute: back to 0, and no further. */
  GET_HIT(patient) = -8;
  update_pos(patient);
  do_bandage(medic, arg, 0, 0);
  TEST_ASSERT_EQUAL_INT(0, GET_HIT(patient));
}

static void test_a_bandage_never_heals_past_the_maximum(void)
{
  char arg[] = "patient";
  struct char_data *medic = new_medic();
  struct char_data *patient = new_patient(99);

  do_bandage(medic, arg, 0, 0);
  TEST_ASSERT_EQUAL_INT(100, GET_HIT(patient));
}

static void test_a_failed_bandage_only_hurts_the_dying(void)
{
  char arg[] = "patient";
  struct char_data *medic = new_medic();
  struct char_data *patient = new_patient(20);
  int i;

  for (i = 0; i < 50; i++) {
    SET_SKILL(medic, SKILL_BANDAGE, 1);
    do_bandage(medic, arg, 0, 0);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(20, GET_HIT(patient));
  }
}

static void test_wounds_hurt_players_where_player_killing_is_off(void)
{
  struct char_data *patient = new_player(CELL);

  CONFIG_PK_SETTING = CONFIG_PK_OFF;
  GET_MAX_HIT(patient) = 100;
  GET_HIT(patient) = -5;
  update_pos(patient);
  damage(patient, patient, 2, TYPE_SUFFERING);
  TEST_ASSERT_EQUAL_INT(-7, GET_HIT(patient));
}

/* A fighter and a monster that is always hit unless a natural 1 comes up, and is
 * too tough to die. */
static struct char_data *new_fighter(int level)
{
  struct char_data *ch = sturdy_player();

  GET_LEVEL(ch) = level;
  GET_HITROLL(ch) = 100;
  ch->real_abils.str = 10;  /* what equipping recalculates from */
  ch->aff_abils.str = 10;
  GET_MAX_HIT(ch) = 30000;
  GET_HIT(ch) = 30000;
  return ch;
}

static struct char_data *new_opponent(void)
{
  struct char_data *mob = earthquake_target(GUARD, 30000);

  GET_POS(mob) = POS_STANDING;
  return mob;
}

/* Give ch a weapon that does exactly 10 damage. */
static struct obj_data *arm(struct char_data *ch, int attack_type, int crit_type)
{
  struct obj_data *weapon = create_obj();

  IN_ROOM(weapon) = NOWHERE;
  GET_OBJ_TYPE(weapon) = ITEM_WEAPON;
  GET_OBJ_VAL(weapon, 0) = crit_type;
  GET_OBJ_VAL(weapon, 1) = 10;
  GET_OBJ_VAL(weapon, 2) = 1;
  GET_OBJ_VAL(weapon, 3) = attack_type - TYPE_HIT;
  equip_char(ch, weapon, WEAR_WIELD);
  return weapon;
}

static int times_in_debug_text(const char *words)
{
  const char *at = debug_text;
  int count = 0;

  while ((at = strstr(at, words))) {
    count++;
    at += strlen(words);
  }
  return count;
}

static void test_extra_attacks_get_harder_to_land(void)
{
  struct char_data *ch = new_fighter(24);
  struct char_data *mob = new_opponent();

  GET_HITROLL(ch) = 50;
  SET_SKILL(ch, SKILL_SECOND_ATTACK, 101);
  SET_SKILL(ch, SKILL_THIRD_ATTACK, 101);
  SET_SKILL(ch, SKILL_FOURTH_ATTACK, 101);
  set_fighting(ch, mob);
  read_debug_text(ch, NRM);
  perform_violence();
  stop_reading_debug_text();
  TEST_ASSERT_EQUAL_INT(4, times_in_debug_text("[You roll "));
  TEST_ASSERT_EQUAL_INT(1, times_in_debug_text("+50 = "));
  TEST_ASSERT_EQUAL_INT(1, times_in_debug_text("+45 = "));
  TEST_ASSERT_EQUAL_INT(1, times_in_debug_text("+40 = "));
  TEST_ASSERT_EQUAL_INT(1, times_in_debug_text("+35 = "));
}

static void test_without_the_skills_there_is_one_attack(void)
{
  struct char_data *ch = new_fighter(30);

  set_fighting(ch, new_opponent());
  read_debug_text(ch, NRM);
  perform_violence();
  stop_reading_debug_text();
  TEST_ASSERT_EQUAL_INT(1, times_in_debug_text("[You roll "));
}

static void test_monsters_attack_twice_from_level_fifteen(void)
{
  struct char_data *ch = new_fighter(30);
  struct char_data *mob = new_opponent();

  set_fighting(mob, ch);
  GET_LEVEL(mob) = 14;
  read_debug_text(ch, NRM);
  perform_violence();
  stop_reading_debug_text();
  TEST_ASSERT_EQUAL_INT(1, times_in_debug_text("against your armor class"));

  GET_LEVEL(mob) = 15;
  read_debug_text(ch, NRM);
  perform_violence();
  stop_reading_debug_text();
  TEST_ASSERT_EQUAL_INT(2, times_in_debug_text("against your armor class"));
}

static void test_extra_attacks_stop_when_the_victim_dies(void)
{
  struct char_data *ch = new_fighter(24);
  struct char_data *mob = new_opponent(), *other = new_opponent();

  SET_SKILL(ch, SKILL_SECOND_ATTACK, 101);
  SET_SKILL(ch, SKILL_THIRD_ATTACK, 101);
  SET_SKILL(ch, SKILL_FOURTH_ATTACK, 101);
  arm(ch, TYPE_SLASH, CRIT_20_X2);
  GET_DAMROLL(ch) = 100;
  GET_HIT(mob) = 1;
  set_fighting(ch, mob);
  read_debug_text(ch, NRM);
  while (!DEAD(mob)) {
    *debug_text = '\0';
    perform_violence();
  }
  stop_reading_debug_text();
  TEST_ASSERT_EQUAL_INT(1, times_in_debug_text(": hit]"));
  TEST_ASSERT_EQUAL_INT(0, hurt(other));
}

static void test_mastery_adds_to_its_own_weapons_only(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();
  struct obj_data *weapon = arm(ch, TYPE_WHIP, CRIT_20_X2);
  int i, before, dealt;

  SET_SKILL(ch, SKILL_SLASHING, 101);
  for (i = 0; i < 300; i++) {
    before = GET_HIT(mob);
    GET_OBJ_VAL(weapon, 3) = (i % 2 ? TYPE_WHIP : TYPE_CRUSH) - TYPE_HIT;
    hit(ch, mob, TYPE_UNDEFINED);
    dealt = before - GET_HIT(mob);
    /* 3 more at level 20, which a critical hit does not double. */
    if (i % 2)
      TEST_ASSERT_TRUE(dealt == 0 || dealt == 13 || dealt == 23);
    else
      TEST_ASSERT_TRUE(dealt == 0 || dealt == 10 || dealt == 20);
  }
  unequip_char(ch, WEAR_WIELD);
}

static void test_mastery_damage_grows_every_ten_levels(void)
{
  TEST_ASSERT_EQUAL_INT(1, mastery_damage(9));
  TEST_ASSERT_EQUAL_INT(2, mastery_damage(10));
  TEST_ASSERT_EQUAL_INT(3, mastery_damage(20));
  TEST_ASSERT_EQUAL_INT(4, mastery_damage(30));
}

static void test_a_slashing_critical_bleeds_for_three_rounds(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();
  int i, round, before;

  arm(ch, TYPE_SLASH, CRIT_18_X2);
  SET_SKILL(ch, SKILL_SLASHING, 101);
  for (i = 0; i < 1000 && !mob->char_specials.bleeding; i++)
    hit(ch, mob, TYPE_UNDEFINED);
  TEST_ASSERT_EQUAL_INT(3, mob->char_specials.bleeding);

  /* The wound bleeds on after the fight. */
  if (FIGHTING(ch))
    stop_fighting(ch);
  if (FIGHTING(mob))
    stop_fighting(mob);
  for (round = 1; round <= 4; round++) {
    before = GET_HIT(mob);
    perform_violence();
    if (round <= 3)
      TEST_ASSERT_TRUE(before - GET_HIT(mob) >= 1 && before - GET_HIT(mob) <= 6);
    else
      TEST_ASSERT_EQUAL_INT(before, GET_HIT(mob));
  }
  TEST_ASSERT_NULL(FIGHTING(ch));
  unequip_char(ch, WEAR_WIELD);
}

static void test_a_bludgeoning_critical_costs_a_round_of_attacks(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();
  int i;

  GET_LEVEL(mob) = 20;
  arm(ch, TYPE_POUND, CRIT_18_X2);
  SET_SKILL(ch, SKILL_BLUDGEONING, 101);
  for (i = 0; i < 1000 && !mob->char_specials.dazed; i++)
    hit(ch, mob, TYPE_UNDEFINED);
  TEST_ASSERT_TRUE(mob->char_specials.dazed);
  stop_fighting(ch);
  read_debug_text(ch, NRM);
  perform_violence();
  TEST_ASSERT_EQUAL_INT(0, times_in_debug_text("against your armor class"));
  perform_violence();
  stop_reading_debug_text();
  TEST_ASSERT_EQUAL_INT(2, times_in_debug_text("against your armor class"));
  unequip_char(ch, WEAR_WIELD);
}

/* A level 50 player who has just cast spellnum, and never hits back. */
static struct char_data *guarded_player(int spellnum)
{
  struct char_data *ch = new_fighter(50);

  GET_HITROLL(ch) = -100;
  mag_affects(50, ch, ch, spellnum, SAVING_WILL);
  return ch;
}

static void test_a_landed_blow_is_answered(void)
{
  static const struct { int spell, least, most; } cases[] = {
    { SPELL_FIRE_SHIELD, 11, 16 }, { SPELL_ICE_SHIELD, 11, 16 },
    { SPELL_STORM_SHIELD, 11, 16 }, { SPELL_SPIRIT_GUARDIANS, 11, 18 }
  };
  size_t c;
  int i, before, hurt, landed;

  for (c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
    struct char_data *ch = guarded_player(cases[c].spell);
    struct char_data *mob = new_opponent();

    for (i = 0; i < 200; i++) {
      GET_HIT(mob) = before = 20000;
      GET_HIT(ch) = 20000;
      GET_HITROLL(mob) = i % 2 ? 100 : -100;
      mag_affects(50, ch, ch, cases[c].spell, SAVING_WILL);
      landed = shield_points(ch) + GET_HIT(ch);
      hit(mob, ch, TYPE_UNDEFINED);
      landed -= shield_points(ch) + GET_HIT(ch);
      hurt = before - GET_HIT(mob);
      if (landed)
        TEST_ASSERT_TRUE(hurt >= cases[c].least && hurt <= cases[c].most);
      else
        TEST_ASSERT_EQUAL_INT(0, hurt);
    }
    /* A spell is not a blow. */
    before = GET_HIT(mob);
    damage(mob, ch, 10, SPELL_FIREBALL);
    TEST_ASSERT_EQUAL_INT(before, GET_HIT(mob));
    stop_fighting(mob);
    if (FIGHTING(ch))
      stop_fighting(ch);
  }
}

static void test_an_answered_blow_can_kill_the_attacker(void)
{
  struct char_data *ch = guarded_player(SPELL_FIRE_SHIELD);
  struct char_data *mob = new_opponent();
  int i;

  GET_LEVEL(mob) = 20;  /* It has a second attack. */
  GET_HITROLL(mob) = 100;
  GET_HIT(mob) = 1;
  set_fighting(mob, ch);
  for (i = 0; i < 100 && !DEAD(mob); i++)
    perform_violence();
  TEST_ASSERT_TRUE(DEAD(mob));
  TEST_ASSERT_NULL(FIGHTING(mob));
}

static void test_an_ice_shield_slows_for_two_rounds(void)
{
  struct char_data *ch = guarded_player(SPELL_ICE_SHIELD);
  struct char_data *mob = new_opponent();
  int i, round, slows = 0;

  GET_LEVEL(mob) = 20;
  GET_HITROLL(mob) = 100;
  set_fighting(mob, ch);
  for (i = 0; i < 2000; i++) {
    GET_HIT(ch) = GET_HIT(mob) = 20000;
    mob->char_specials.slowed = 0;
    answer_blow(ch, mob);
    slows += mob->char_specials.slowed > 0;
  }
  /* 12%, give or take. */
  TEST_ASSERT_TRUE(slows > 160 && slows < 330);

  affect_from_char(ch, SPELL_ICE_SHIELD);
  if (FIGHTING(ch))
    stop_fighting(ch);
  mob->char_specials.slowed = SLOWED_ROUNDS;
  for (round = 1; round <= 3; round++) {
    GET_HIT(ch) = 20000;
    if (FIGHTING(ch))
      stop_fighting(ch);
    read_debug_text(ch, NRM);
    GET_POS(ch) = POS_STUNNED;  /* so that only the monster attacks */
    perform_violence();
    stop_reading_debug_text();
    TEST_ASSERT_EQUAL_INT(round <= SLOWED_ROUNDS ? 1 : 2, times_in_debug_text("against your armor class"));
  }
  stop_fighting(mob);
}

static void test_a_storm_shield_dazes_those_who_fail_a_save(void)
{
  struct char_data *ch = guarded_player(SPELL_STORM_SHIELD);
  struct char_data *mob = new_opponent();
  int i, tough, dazes;

  set_fighting(mob, ch);
  for (tough = 0; tough < 2; tough++) {
    GET_SAVE(mob, SAVING_FORT) = tough ? 100 : -100;
    for (i = dazes = 0; i < 2000; i++) {
      GET_HIT(ch) = GET_HIT(mob) = 20000;
      mob->char_specials.dazed = FALSE;
      answer_blow(ch, mob);
      dazes += mob->char_specials.dazed;
    }
    /* 15%, less the natural 20s, or only the natural 1s. */
    if (tough)
      TEST_ASSERT_TRUE(dazes < 50);
    else
      TEST_ASSERT_TRUE(dazes > 200 && dazes < 380);
  }
  stop_fighting(mob);
}

static void test_sanctuaries_block_30_and_50_percent(void)
{
  struct char_data *ch = new_fighter(50);
  struct char_data *mob = new_opponent();

  TEST_ASSERT_EQUAL_INT(100, damage(ch, mob, 100, TYPE_HIT));
  SET_BIT_AR(AFF_FLAGS(mob), AFF_SANCTUARY);
  TEST_ASSERT_EQUAL_INT(70, damage(ch, mob, 100, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(1, damage(ch, mob, 2, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(1, damage(ch, mob, 1, TYPE_HIT));
  REMOVE_BIT_AR(AFF_FLAGS(mob), AFF_SANCTUARY);

  mag_affects(50, ch, mob, SPELL_GREATER_SANCTUARY, SAVING_WILL);
  TEST_ASSERT_EQUAL_INT(50, damage(ch, mob, 100, TYPE_HIT));
  stop_fighting(ch);
  stop_fighting(mob);
}

static void test_regeneration_heals_for_ten_rounds(void)
{
  struct char_data *ch = new_fighter(50);
  int round;

  TEST_ASSERT_EQUAL_INT(4, regeneration_points(SPELL_LESSER_REGENERATION, 18));
  TEST_ASSERT_EQUAL_INT(8, regeneration_points(SPELL_LESSER_REGENERATION, 50));
  TEST_ASSERT_EQUAL_INT(12, regeneration_points(SPELL_GREATER_REGENERATION, 38));
  TEST_ASSERT_EQUAL_INT(16, regeneration_points(SPELL_GREATER_REGENERATION, 50));

  GET_HIT(ch) = 100;
  mag_affects(50, ch, ch, SPELL_LESSER_REGENERATION, SAVING_WILL);
  perform_violence();
  TEST_ASSERT_EQUAL_INT(108, GET_HIT(ch));

  /* The stronger spell takes over, and the weaker one cannot take it back. */
  mag_affects(50, ch, ch, SPELL_GREATER_REGENERATION, SAVING_WILL);
  mag_affects(50, ch, ch, SPELL_LESSER_REGENERATION, SAVING_WILL);
  for (round = 1; round <= 12; round++) {
    perform_violence();
    TEST_ASSERT_EQUAL_INT(108 + 16 * MIN(round, 10), GET_HIT(ch));
  }

  /* It never heals past the maximum. */
  GET_HIT(ch) = GET_MAX_HIT(ch) - 3;
  mag_affects(50, ch, ch, SPELL_GREATER_REGENERATION, SAVING_WILL);
  perform_violence();
  TEST_ASSERT_EQUAL_INT(GET_MAX_HIT(ch), GET_HIT(ch));
}

static void test_piercing_mastery_widens_the_critical_range(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();
  int i, roll, seen = 0;

  arm(ch, TYPE_STAB, CRIT_20_X2);
  SET_SKILL(ch, SKILL_PIERCING, 101);
  for (i = 0; i < 600; i++) {
    GET_HIT(mob) = 30000;
    read_debug_text(ch, NRM);
    hit(ch, mob, TYPE_UNDEFINED);
    stop_reading_debug_text();
    TEST_ASSERT_EQUAL_INT(1, sscanf(strstr(debug_text, "You roll "), "You roll %d", &roll));
    TEST_ASSERT_EQUAL_INT(roll >= 19, strstr(debug_text, "To confirm") != NULL);
    seen += roll == 19;
  }
  TEST_ASSERT_TRUE(seen > 0);
  unequip_char(ch, WEAR_WIELD);
}

static void test_sitting_victims_take_half_as_much_again(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();
  int i, dealt;

  arm(ch, TYPE_SLASH, CRIT_20_X2);
  for (i = 0; i < 100; i++) {
    GET_HIT(mob) = 30000;
    GET_POS(mob) = POS_SITTING;
    hit(ch, mob, TYPE_UNDEFINED);
    dealt = 30000 - GET_HIT(mob);
    TEST_ASSERT_TRUE(dealt == 0 || dealt == 15 || dealt == 30);
    if (FIGHTING(mob))
      stop_fighting(mob);
  }
  unequip_char(ch, WEAR_WIELD);
}

static void test_whirlwind_strikes_each_monster_once(void)
{
  char argument[] = "";
  struct char_data *ch = new_fighter(20);
  struct char_data *friend = new_player(CELL);
  struct char_data *pet = new_pet(friend, CELL);
  struct char_data *first = new_opponent(), *second = new_opponent(), *safe = new_opponent();

  SET_BIT_AR(MOB_FLAGS(safe), MOB_NOKILL);
  GET_HIT(friend) = 50;
  GET_HIT(pet) = 50;
  SET_SKILL(ch, SKILL_WHIRLWIND, 101);
  read_debug_text(ch, NRM);
  do_whirlwind(ch, argument, 0, 0);
  stop_reading_debug_text();
  TEST_ASSERT_EQUAL_INT(2, times_in_debug_text("[You roll "));
  TEST_ASSERT_EQUAL_PTR(ch, FIGHTING(first));
  TEST_ASSERT_EQUAL_PTR(ch, FIGHTING(second));
  TEST_ASSERT_NULL(FIGHTING(safe));
  TEST_ASSERT_EQUAL_INT(50, GET_HIT(friend));
  TEST_ASSERT_EQUAL_INT(50, GET_HIT(pet));
}

/* A thief whose stabs always hit unless a natural 1 comes up. */
static struct char_data *new_stabber(void)
{
  struct char_data *ch = new_fighter(18);

  arm(ch, TYPE_PIERCE, CRIT_20_X2);
  SET_SKILL(ch, SKILL_BACKSTAB, 101);
  SET_SKILL(ch, SKILL_CIRCLE, 101);
  return ch;
}

static void end_fight(struct char_data *one, struct char_data *two)
{
  if (FIGHTING(one))
    stop_fighting(one);
  if (FIGHTING(two))
    stop_fighting(two);
}

static void test_a_second_backstab_follows_the_first(void)
{
  char target[] = "guard";
  struct char_data *ch = new_stabber();
  struct char_data *mob = new_opponent();
  int skill, first, second;

  for (skill = 0; skill <= 202; skill += 101) {
    /* Double damage at first, and triple from level 25. */
    GET_LEVEL(ch) = skill > 101 ? 25 : 24;
    SET_SKILL(ch, SKILL_SECOND_BACKSTAB, MIN(skill, 101));
    GET_HIT(mob) = 30000;
    read_debug_text(ch, NRM);
    do_backstab(ch, target, 0, 0);
    stop_reading_debug_text();
    end_fight(ch, mob);
    TEST_ASSERT_EQUAL_INT(skill ? 2 : 1, times_in_debug_text("[You roll "));
    first = times_in_debug_text("times 4, mastery");
    second = times_in_debug_text(skill > 101 ? "times 3, mastery" : "times 2, mastery");
    TEST_ASSERT_EQUAL_INT(times_in_debug_text(": hit]"), first + second);
    TEST_ASSERT_EQUAL_INT(40 * first + (skill > 101 ? 30 : 20) * second, hurt(mob));
  }
  unequip_char(ch, WEAR_WIELD);
}

static void test_enhanced_damage_adds_one_and_then_two(void)
{
  struct char_data *ch = new_fighter(34);
  struct char_data *mob = new_opponent();
  int i, before, dealt, most;

  arm(ch, TYPE_SLASH, CRIT_20_X2);
  SET_SKILL(ch, SKILL_ENHANCED_DAMAGE, 101);
  for (GET_LEVEL(ch) = 34; GET_LEVEL(ch) <= 35; GET_LEVEL(ch)++) {
    most = 0;
    for (i = 0; i < 200; i++) {
      GET_HIT(mob) = before = 30000;
      hit(ch, mob, TYPE_UNDEFINED);
      dealt = before - GET_HIT(mob);
      most = MAX(most, dealt);
      /* It adds once, also to a critical hit. */
      TEST_ASSERT_TRUE(dealt == 0 || dealt == 10 + GET_LEVEL(ch) - 33 || dealt == 20 + GET_LEVEL(ch) - 33);
    }
    TEST_ASSERT_TRUE(most > 0);
  }
  end_fight(ch, mob);
  unequip_char(ch, WEAR_WIELD);
}

static void test_a_feint_lowers_armor_class_for_two_rounds(void)
{
  char nobody[] = "";
  struct char_data *ch = new_fighter(30);
  struct char_data *mob = new_opponent();
  int normal;

  GET_AC(mob) = 200;
  normal = compute_armor_class(mob);
  SET_SKILL(ch, SKILL_FEINT, 101);
  do_feint(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(0, mob->char_specials.feinted);

  set_fighting(ch, mob);
  do_feint(ch, nobody, 0, 0);
  do_feint(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(normal - 4, compute_armor_class(mob));
  perform_violence();
  TEST_ASSERT_EQUAL_INT(normal - 4, compute_armor_class(mob));
  perform_violence();
  TEST_ASSERT_EQUAL_INT(normal, compute_armor_class(mob));
  end_fight(ch, mob);
}

static void test_a_counter_attack_answers_even_a_miss(void)
{
  struct char_data *ch = new_fighter(50);
  struct char_data *mob = new_opponent();
  int i, before, dealt, answered = 0;

  arm(ch, TYPE_SLASH, CRIT_20_X2);
  SET_SKILL(ch, SKILL_COUNTER_ATTACK, 80);
  GET_HITROLL(mob) = -100;
  set_fighting(ch, mob);
  for (i = 0; i < 3000; i++) {
    GET_HIT(mob) = before = GET_HIT(ch) = 20000;
    hit(mob, ch, TYPE_UNDEFINED);
    dealt = before - GET_HIT(mob);
    TEST_ASSERT_TRUE(dealt == 0 || dealt == 15);  /* 10 from the weapon. */
    answered += dealt > 0;
  }
  /* 10%, give or take. */
  TEST_ASSERT_TRUE(answered > 210 && answered < 400);

  /* Nobody counters while dazed. */
  ch->char_specials.dazed = TRUE;
  GET_HIT(mob) = 20000;
  for (i = 0; i < 200; i++)
    hit(mob, ch, TYPE_UNDEFINED);
  TEST_ASSERT_EQUAL_INT(20000, GET_HIT(mob));
  end_fight(ch, mob);
  unequip_char(ch, WEAR_WIELD);
}

static void test_cleave_strikes_the_next_monster_once(void)
{
  struct char_data *ch = new_fighter(30);
  struct char_data *first = new_opponent(), *second = new_opponent(), *third = new_opponent();
  struct char_data *bystander = new_opponent();

  arm(ch, TYPE_SLASH, CRIT_20_X2);
  SET_SKILL(ch, SKILL_CLEAVE, 101);
  /* Someone asleep is always hit. */
  GET_POS(first) = POS_SLEEPING;
  GET_HIT(first) = 1;
  set_fighting(second, ch);
  set_fighting(third, ch);
  GET_POS(second) = GET_POS(third) = POS_SLEEPING;
  GET_HIT(second) = GET_HIT(third) = 1;
  hit(ch, first, TYPE_UNDEFINED);
  TEST_ASSERT_TRUE(DEAD(first));
  /* The free attack killed one more, and stopped there. */
  TEST_ASSERT_EQUAL_INT(1, (DEAD(second) != 0) + (DEAD(third) != 0));
  TEST_ASSERT_EQUAL_INT(30000, GET_HIT(bystander));
  if (FIGHTING(ch))
    stop_fighting(ch);
  end_fight(second, third);
  unequip_char(ch, WEAR_WIELD);
}

static void test_execute_needs_a_weak_enemy(void)
{
  char nobody[] = "";
  struct char_data *ch = new_fighter(40);
  struct char_data *mob = new_opponent();
  int i, landed = 0;

  arm(ch, TYPE_SLASH, CRIT_20_X2);
  GET_OBJ_VAL(GET_EQ(ch, WEAR_WIELD), 1) = 30;  /* 30 dice, at least 150 damage. */
  SET_SKILL(ch, SKILL_EXECUTE, 101);
  GET_MAX_HIT(mob) = 30000;
  GET_HIT(mob) = 6000;
  set_fighting(ch, mob);
  do_execute(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(6000, GET_HIT(mob));

  for (i = 0; i < 20; i++) {
    GET_HIT(mob) = 5999;
    do_execute(ch, nobody, 0, 0);
    if (GET_HIT(mob) < 5999) {
      /* It is not held to the 100 of other skills. */
      TEST_ASSERT_TRUE(5999 - GET_HIT(mob) >= 150);
      landed++;
    }
  }
  TEST_ASSERT_TRUE(landed > 10);
  end_fight(ch, mob);
  unequip_char(ch, WEAR_WIELD);
}

static void test_second_wind_heals_a_quarter_every_ten_minutes(void)
{
  char nobody[] = "";
  struct char_data *ch = new_fighter(31);
  struct char_data *mob = new_opponent();

  SET_SKILL(ch, SKILL_SECOND_WIND, 101);
  GET_MAX_HIT(ch) = 1000;
  GET_HIT(ch) = 100;
  do_second_wind(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(100, GET_HIT(ch));  /* Only in a fight. */

  set_fighting(ch, mob);
  do_second_wind(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(350, GET_HIT(ch));
  do_second_wind(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(350, GET_HIT(ch));

  GET_LAST_SECOND_WIND(ch) = time(0) - 601;
  GET_HIT(ch) = 900;
  do_second_wind(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(1000, GET_HIT(ch));
  end_fight(ch, mob);
}

static void test_taunt_pulls_a_monster_off_a_friend(void)
{
  char nobody[] = "";
  struct char_data *ch = new_fighter(20);
  struct char_data *friend = sturdy_player();
  struct char_data *mob = new_opponent();

  SET_SKILL(ch, SKILL_TAUNT, 101);
  set_fighting(mob, friend);
  set_fighting(friend, mob);
  mob->char_specials.slowed = 2;
  do_taunt(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_PTR(ch, FIGHTING(mob));
  TEST_ASSERT_EQUAL_PTR(mob, FIGHTING(ch));
  TEST_ASSERT_EQUAL_PTR(mob, FIGHTING(friend));
  TEST_ASSERT_EQUAL_INT(2, mob->char_specials.slowed);
  end_fight(ch, mob);
  stop_fighting(friend);
}

static void test_a_dirty_trick_blinds_for_two_rounds(void)
{
  char nobody[] = "";
  struct char_data *ch = new_fighter(30);
  struct char_data *mob = new_opponent();
  int armor, bonus, i;

  GET_AC(mob) = 200;
  armor = compute_armor_class(mob);
  bonus = attack_bonus(mob);
  SET_SKILL(ch, SKILL_DIRTY_TRICK, 101);
  set_fighting(ch, mob);

  GET_SAVE(mob, SAVING_REFLEX) = -100;
  for (i = 0; i < 20 && !mob->char_specials.blinded; i++)
    do_trick(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(armor - 4, compute_armor_class(mob));
  TEST_ASSERT_EQUAL_INT(bonus - 4, attack_bonus(mob));
  perform_violence();
  TEST_ASSERT_EQUAL_INT(armor - 4, compute_armor_class(mob));
  perform_violence();
  TEST_ASSERT_EQUAL_INT(armor, compute_armor_class(mob));
  TEST_ASSERT_EQUAL_INT(bonus, attack_bonus(mob));

  SET_BIT_AR(MOB_FLAGS(mob), MOB_NOBLIND);
  for (i = 0; i < 20; i++)
    do_trick(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(0, mob->char_specials.blinded);
  end_fight(ch, mob);
}

static void test_a_crippling_strike_weakens_for_three_rounds(void)
{
  struct char_data *ch = new_stabber();
  struct char_data *mob = new_opponent();
  int i, type, count, before, dealt;

  SET_SKILL(ch, SKILL_CRIPPLING_STRIKE, 80);
  for (type = 0; type < 2; type++) {
    for (i = count = 0; i < 2000; i++) {
      GET_HIT(mob) = 20000;
      mob->char_specials.crippled = 0;
      hit(ch, mob, type ? SKILL_CIRCLE : SKILL_BACKSTAB);
      count += mob->char_specials.crippled > 0;
      /* Only a stab that landed cripples. */
      TEST_ASSERT_TRUE(!mob->char_specials.crippled || GET_HIT(mob) < 20000);
    }
    /* About 75% and 38%: a natural 1 misses. */
    TEST_ASSERT_TRUE(type ? count > 650 && count < 870 : count > 1420 && count < 1600);
  }
  end_fight(ch, mob);

  mob->char_specials.crippled = 3;
  arm(mob, TYPE_SLASH, CRIT_20_X2);
  GET_HITROLL(mob) = 100;
  for (i = 0; i < 4; i++) {
    do {
      GET_HIT(ch) = before = 20000;
      hit(mob, ch, TYPE_UNDEFINED);
      dealt = before - GET_HIT(ch);
    } while (!dealt);
    /* What its weapon does, or twice that. */
    if (i < 3)
      TEST_ASSERT_TRUE(dealt == (10 + damage_bonus(mob)) * 3 / 4 || dealt == 2 * (10 + damage_bonus(mob)) * 3 / 4);
    else
      TEST_ASSERT_TRUE(dealt == 10 + damage_bonus(mob) || dealt == 2 * (10 + damage_bonus(mob)));
    end_fight(ch, mob);
    perform_violence();
  }
  unequip_char(ch, WEAR_WIELD);
  unequip_char(mob, WEAR_WIELD);
}

static void test_vanish_ends_the_fight_and_hides(void)
{
  char nobody[] = "";
  struct char_data *ch = new_fighter(35);
  struct char_data *mob = new_opponent(), *other = new_opponent();

  SET_SKILL(ch, SKILL_VANISH, 101);
  do_vanish(ch, nobody, 0, 0);
  TEST_ASSERT_FALSE(AFF_FLAGGED(ch, AFF_HIDE));

  set_fighting(ch, mob);
  set_fighting(mob, ch);
  set_fighting(other, ch);
  do_vanish(ch, nobody, 0, 0);
  TEST_ASSERT_NULL(FIGHTING(ch));
  TEST_ASSERT_NULL(FIGHTING(mob));
  TEST_ASSERT_NULL(FIGHTING(other));
  TEST_ASSERT_TRUE(AFF_FLAGGED(ch, AFF_HIDE));

  /* Not again for 3 minutes. */
  REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_HIDE);
  set_fighting(ch, mob);
  do_vanish(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_PTR(mob, FIGHTING(ch));
  GET_LAST_VANISH(ch) = time(0) - 181;
  do_vanish(ch, nobody, 0, 0);
  TEST_ASSERT_NULL(FIGHTING(ch));
}

static void test_a_second_weapon_attacks_at_minus_ten(void)
{
  struct char_data *ch = new_fighter(40);
  struct char_data *mob = new_opponent();
  struct obj_data *weapon;
  int round, main_hand = 0, off_hand = 0;

  /* arm() wields, so move the first weapon to the other hand. */
  weapon = arm(ch, TYPE_PIERCE, CRIT_20_X2);
  SET_BIT_AR(GET_OBJ_WEAR(weapon), ITEM_WEAR_WIELD);
  GET_OBJ_VAL(weapon, 1) = 7;
  GET_OBJ_WEIGHT(weapon) = LIGHT_WEAPON_WEIGHT;
  equip_char(ch, unequip_char(ch, WEAR_WIELD), WEAR_HOLD);
  arm(ch, TYPE_SLASH, CRIT_20_X2);
  GET_HITROLL(ch) = 50;
  set_fighting(ch, mob);

  read_debug_text(ch, NRM);
  perform_violence();
  stop_reading_debug_text();
  TEST_ASSERT_EQUAL_INT(1, times_in_debug_text("[You roll "));

  SET_SKILL(ch, SKILL_TWO_WEAPON, 101);
  read_debug_text(ch, NRM);
  perform_violence();
  stop_reading_debug_text();
  TEST_ASSERT_EQUAL_INT(2, times_in_debug_text("[You roll "));
  TEST_ASSERT_EQUAL_INT(1, times_in_debug_text("+40 = "));

  /* Each attack has the dice of its own weapon. One in 20 misses. */
  for (round = 0; round < 20; round++) {
    GET_HIT(mob) = 20000;
    read_debug_text(ch, NRM);
    perform_violence();
    stop_reading_debug_text();
    main_hand += times_in_debug_text("[Damage 10d");
    off_hand += times_in_debug_text("[Damage 7d");
  }
  TEST_ASSERT_TRUE(main_hand > 10 && main_hand <= 20);
  TEST_ASSERT_TRUE(off_hand > 10 && off_hand <= 20);

  /* Too heavy for the other hand. */
  GET_OBJ_WEIGHT(weapon) = LIGHT_WEAPON_WEIGHT + 1;
  read_debug_text(ch, NRM);
  perform_violence();
  stop_reading_debug_text();
  TEST_ASSERT_EQUAL_INT(1, times_in_debug_text("[You roll "));
  end_fight(ch, mob);
  unequip_char(ch, WEAR_WIELD);
  unequip_char(ch, WEAR_HOLD);
}

static void test_no_second_backstab_on_the_dead(void)
{
  char target[] = "guard";
  struct char_data *ch = new_stabber();
  struct char_data *mob = new_opponent();

  /* Someone asleep is always hit. */
  GET_POS(mob) = POS_SLEEPING;
  GET_HIT(mob) = 1;
  SET_SKILL(ch, SKILL_SECOND_BACKSTAB, 101);
  read_debug_text(ch, NRM);
  do_backstab(ch, target, 0, 0);
  stop_reading_debug_text();
  TEST_ASSERT_TRUE(DEAD(mob));
  TEST_ASSERT_EQUAL_INT(1, times_in_debug_text("[You roll "));
  unequip_char(ch, WEAR_WIELD);
}

static void test_circle_does_double_damage_in_a_fight(void)
{
  char nobody[] = "";
  struct char_data *ch = new_stabber();
  struct char_data *mob = new_opponent();
  int i, before, dealt, landed = 0;

  set_fighting(ch, mob);
  for (i = 0; i < 100; i++) {
    before = GET_HIT(mob);
    do_circle(ch, nobody, 0, 0);
    dealt = before - GET_HIT(mob);
    TEST_ASSERT_TRUE(dealt == 0 || dealt == 20);
    landed += dealt > 0;
  }
  TEST_ASSERT_TRUE(landed > 50);
  unequip_char(ch, WEAR_WIELD);
}

static void test_circle_needs_a_fight_and_a_piercing_weapon(void)
{
  char target[] = "guard", nobody[] = "";
  struct char_data *ch = new_stabber();
  struct char_data *mob = new_opponent();
  struct char_data *friend = new_player(CELL);
  int i;

  do_circle(ch, target, 0, 0);
  TEST_ASSERT_NULL(FIGHTING(ch));

  /* Someone fighting a friend will do, and brings the thief into the fight. */
  set_fighting(mob, friend);
  do_circle(ch, target, 0, 0);
  TEST_ASSERT_EQUAL_PTR(mob, FIGHTING(ch));

  GET_OBJ_VAL(GET_EQ(ch, WEAR_WIELD), 3) = TYPE_SLASH - TYPE_HIT;
  GET_HIT(mob) = 30000;
  for (i = 0; i < 20; i++)
    do_circle(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(0, hurt(mob));
  unequip_char(ch, WEAR_WIELD);
}

/* How much damage 2000 blows from a monster that always does 10 add up to, with
 * a skill at 100%. */
static int damage_taken_with(struct char_data *ch, struct char_data *mob, int skill)
{
  int i, total = 0;

  SET_SKILL(ch, skill, 100);
  for (i = 0; i < 2000; i++) {
    GET_HIT(ch) = 30000;
    hit(mob, ch, TYPE_UNDEFINED);
    total += 30000 - GET_HIT(ch);
  }
  SET_SKILL(ch, skill, 0);
  return total;
}

static struct char_data *new_attacker(void)
{
  struct char_data *mob = new_opponent();

  GET_HITROLL(mob) = 100;
  mob->real_abils.str = mob->aff_abils.str = 10;
  mob->mob_specials.damnodice = 10;
  mob->mob_specials.damsizedice = 1;
  return mob;
}

static void test_defenses_stop_or_halve_blows(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_attacker();
  struct obj_data *shield = create_obj();
  int plain, dodged, evaded, blocked, parried;

  IN_ROOM(shield) = NOWHERE;
  equip_char(ch, shield, WEAR_SHIELD);
  arm(ch, TYPE_SLASH, CRIT_20_X2);
  plain = damage_taken_with(ch, mob, SKILL_KICK);
  dodged = damage_taken_with(ch, mob, SKILL_DODGE);
  evaded = damage_taken_with(ch, mob, SKILL_EVADE);
  blocked = damage_taken_with(ch, mob, SKILL_SHIELD_BLOCK);
  parried = damage_taken_with(ch, mob, SKILL_PARRY);
  unequip_char(ch, WEAR_WIELD);
  unequip_char(ch, WEAR_SHIELD);

  /* Evade and shield block stop a fifth, and parry halves a quarter. */
  TEST_ASSERT_TRUE(plain > 17000);
  /* Dodge stops a fifth and halves another three tenths. */
  TEST_ASSERT_INT_WITHIN(1000, plain * 13 / 20, dodged);
  TEST_ASSERT_INT_WITHIN(1000, plain * 4 / 5, evaded);
  TEST_ASSERT_INT_WITHIN(1000, plain * 4 / 5, blocked);
  TEST_ASSERT_INT_WITHIN(1000, plain * 7 / 8, parried);
}

static void test_defenses_need_the_right_gear_and_footing(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_attacker();
  int i;

  SET_SKILL(ch, SKILL_SHIELD_BLOCK, 100);
  SET_SKILL(ch, SKILL_PARRY, 100);
  read_debug_text(ch, NRM);
  for (i = 0; i < 5; i++)
    hit(mob, ch, TYPE_UNDEFINED);
  TEST_ASSERT_NULL(strstr(debug_text, " for "));

  SET_SKILL(ch, SKILL_EVADE, 100);
  end_fight(ch, mob);
  GET_POS(ch) = POS_SLEEPING;
  hit(mob, ch, TYPE_UNDEFINED);
  stop_reading_debug_text();
  TEST_ASSERT_NULL(strstr(debug_text, " for "));
}

static void test_a_sharpened_blade_does_more_damage_for_fifty_hits(void)
{
  static const int bonuses[][2] = { { 14, 1 }, { 15, 2 }, { 24, 2 }, { 25, 3 } };
  char nobody[] = "";
  struct char_data *ch, *mob;
  struct obj_data *weapon;
  int i, j, before, hits;

  for (i = 0; i < 4; i++) {
    ch = new_fighter(bonuses[i][0]);
    mob = new_opponent();
    weapon = arm(ch, TYPE_BLUDGEON, CRIT_20_X2);
    SET_SKILL(ch, SKILL_SHARPEN_BLADE, 101);
    do_sharpen(ch, nobody, 0, 0);
    TEST_ASSERT_EQUAL_INT(0, weapon->sharp_hits);

    GET_OBJ_VAL(weapon, 3) = TYPE_SLASH - TYPE_HIT;
    do_sharpen(ch, nobody, 0, 0);
    TEST_ASSERT_EQUAL_INT(50, weapon->sharp_hits);
    TEST_ASSERT_EQUAL_INT(bonuses[i][1], weapon->sharp_bonus);

    /* 10d1, twice that for a critical hit, and the edge only once. */
    for (j = hits = 0; j < 2000 && hits < 50; j++) {
      before = GET_HIT(mob);
      hit(ch, mob, TYPE_UNDEFINED);
      if (GET_HIT(mob) == before)
        continue;
      hits++;
      TEST_ASSERT_EQUAL_INT(bonuses[i][1], (before - GET_HIT(mob)) % 10);
      TEST_ASSERT_EQUAL_INT(50 - hits, weapon->sharp_hits);
    }
    TEST_ASSERT_EQUAL_INT(50, hits);
    do
      before = GET_HIT(mob), hit(ch, mob, TYPE_UNDEFINED);
    while (GET_HIT(mob) == before);
    TEST_ASSERT_EQUAL_INT(0, (before - GET_HIT(mob)) % 10);
    end_fight(ch, mob);
    unequip_char(ch, WEAR_WIELD);
  }
}

static void test_a_better_edge_is_not_replaced_by_a_worse_one(void)
{
  char nobody[] = "";
  struct char_data *ch = new_fighter(10);
  struct obj_data *weapon = arm(ch, TYPE_STAB, CRIT_20_X2);

  SET_SKILL(ch, SKILL_SHARPEN_BLADE, 101);
  weapon->sharp_hits = 7;
  weapon->sharp_bonus = 2;
  do_sharpen(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(7, weapon->sharp_hits);
  TEST_ASSERT_EQUAL_INT(2, weapon->sharp_bonus);
  weapon->sharp_bonus = 1;
  do_sharpen(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(50, weapon->sharp_hits);
  unequip_char(ch, WEAR_WIELD);
}

/* Someone with scores that poison can lower, and who never makes a save. */
static struct char_data *poison_target(int hit)
{
  struct char_data *mob = earthquake_target(GUARD, hit);

  GET_POS(mob) = POS_STANDING;
  mob->real_abils.str = mob->aff_abils.str = 12;
  mob->real_abils.dex = mob->aff_abils.dex = 12;
  return mob;
}

/* A difficulty nobody reaches, except with a natural 20. */
#define NO_SAVE 100

static void poison_for_sure(struct char_data *ch, struct char_data *victim, int level)
{
  int tries;

  for (tries = 0; tries < 1000; tries++)
    if (poison_char(ch, victim, level, NO_SAVE) != POISON_RESISTED)
      return;
  TEST_FAIL_MESSAGE("the poison was always resisted");
}

static void test_poison_strength_depends_on_level(void)
{
  static const int levels[][2] = {
    { 1, POISON_WEAK }, { 9, POISON_WEAK }, { 10, POISON_MODERATE }, { 17, POISON_MODERATE },
    { 18, POISON_STRONG }, { 24, POISON_STRONG }, { 25, POISON_DEADLY }, { 30, POISON_DEADLY }
  };
  size_t i;

  for (i = 0; i < sizeof(levels) / sizeof(levels[0]); i++)
    TEST_ASSERT_EQUAL_INT(levels[i][1], poison_strength(levels[i][0]));
}

static void test_each_poison_does_what_it_should(void)
{
  static const struct { int level, num, size, rounds, str, dex, hitroll; } expected[] = {
    { 5, 1, 4, 5, 10, 12, -2 }, { 10, 1, 6, 6, 10, 12, -3 },
    { 20, 2, 6, 7, 8, 6, -4 }, { 25, 2, 8, 8, 6, 4, -5 }
  };
  size_t i;
  int round, before, lost;

  for (i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
    struct char_data *ch = new_fighter(20);
    struct char_data *mob = poison_target(30000);

    poison_for_sure(ch, mob, expected[i].level);
    TEST_ASSERT_TRUE(AFF_FLAGGED(mob, AFF_POISON));
    TEST_ASSERT_EQUAL_INT((int) i + 1, poison_level(mob));
    TEST_ASSERT_EQUAL_INT(expected[i].str, GET_STR(mob));
    TEST_ASSERT_EQUAL_INT(expected[i].dex, GET_DEX(mob));
    TEST_ASSERT_EQUAL_INT(expected[i].hitroll, GET_HITROLL(mob));

    for (round = 1; round <= expected[i].rounds + 1; round++) {
      before = GET_HIT(mob);
      perform_violence();
      lost = before - GET_HIT(mob);
      if (round > expected[i].rounds)
        TEST_ASSERT_EQUAL_INT(0, lost);
      else
        TEST_ASSERT_TRUE(lost >= expected[i].num && lost <= expected[i].num * expected[i].size);
    }
    /* The damage is over, but the penalties last, and nobody is fighting. */
    TEST_ASSERT_TRUE(AFF_FLAGGED(mob, AFF_POISON));
    TEST_ASSERT_NULL(FIGHTING(ch));
    TEST_ASSERT_NULL(FIGHTING(mob));

    TEST_ASSERT_TRUE(cure_poison(mob));
    TEST_ASSERT_FALSE(AFF_FLAGGED(mob, AFF_POISON));
    TEST_ASSERT_EQUAL_INT(12, GET_STR(mob));
    TEST_ASSERT_EQUAL_INT(12, GET_DEX(mob));
    TEST_ASSERT_EQUAL_INT(0, GET_HITROLL(mob));
  }
}

static void test_poison_takes_no_score_below_three(void)
{
  struct char_data *mob = poison_target(1000);

  mob->real_abils.str = mob->aff_abils.str = 5;
  mob->real_abils.dex = mob->aff_abils.dex = 2;
  poison_for_sure(mob, mob, 30);
  TEST_ASSERT_EQUAL_INT(3, GET_STR(mob));
  TEST_ASSERT_EQUAL_INT(2, GET_DEX(mob));
}

static void test_only_a_stronger_poison_replaces_one_at_work(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = poison_target(1000);

  poison_for_sure(ch, mob, 10);
  perform_violence();
  TEST_ASSERT_EQUAL_INT(5, mob->char_specials.poison_rounds);
  TEST_ASSERT_EQUAL_INT(POISON_NO_EFFECT, poison_char(ch, mob, 17, NO_SAVE));
  TEST_ASSERT_EQUAL_INT(POISON_NO_EFFECT, poison_char(ch, mob, 1, NO_SAVE));
  TEST_ASSERT_EQUAL_INT(5, mob->char_specials.poison_rounds);

  poison_for_sure(ch, mob, 18);
  TEST_ASSERT_EQUAL_INT(POISON_STRONG, poison_level(mob));
  TEST_ASSERT_EQUAL_INT(8, GET_STR(mob));

  /* The same strength works again once the first has done its damage. */
  while (mob->char_specials.poison_rounds)
    perform_violence();
  poison_for_sure(ch, mob, 18);
  TEST_ASSERT_EQUAL_INT(7, mob->char_specials.poison_rounds);
  TEST_ASSERT_EQUAL_INT(8, GET_STR(mob));
}

static void test_a_fortitude_save_stops_poison(void)
{
  struct char_data *mob = poison_target(1000);
  int i, resisted = 0;

  for (i = 0; i < 100; i++)
    if (poison_char(mob, mob, 25, -100) == POISON_RESISTED)
      resisted++;
    else
      cure_poison(mob);
  /* Only a natural 1 fails. */
  TEST_ASSERT_TRUE(resisted > 70);
  TEST_ASSERT_EQUAL_INT(POISON_NONE, poison_level(mob));
}

static void test_a_poison_kill_goes_to_the_poisoner(void)
{
  int room;

  /* In the room, and after leaving it. */
  for (room = CELL; room <= HALL; room++) {
    struct char_data *ch = new_fighter(20);
    struct char_data *mob = poison_target(1);

    GET_EXP(mob) = 3000;
    exp_gainer = NULL;
    CONFIG_MAX_EXP_GAIN = 100000;
    poison_for_sure(ch, mob, 25);
    GET_HIT(mob) = -8;
    update_pos(mob);
    if (room != CELL) {
      char_from_room(ch);
      char_to_room(ch, room);
    }
    while (!DEAD(mob) && mob->char_specials.poison_rounds)
      perform_violence();
    TEST_ASSERT_TRUE(DEAD(mob));
    /* The last thing gained is the share for the kill. */
    TEST_ASSERT_EQUAL_PTR(ch, exp_gainer);
    TEST_ASSERT_TRUE(exp_gained >= 1000);
    CONFIG_MAX_EXP_GAIN = 0;
    TEST_ASSERT_NULL(FIGHTING(ch));
  }
}

static void test_the_poison_spell_makes_a_monster_fight_back(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = poison_target(1000);

  mag_affects(20, ch, mob, SPELL_POISON, SAVING_FORT);
  TEST_ASSERT_EQUAL_PTR(ch, FIGHTING(mob));
  end_fight(ch, mob);
}

static void test_a_poisoned_blade_lasts_five_hits(void)
{
  char nobody[] = "";
  struct char_data *ch = new_fighter(16);
  struct char_data *mob = poison_target(30000);
  struct obj_data *weapon = arm(ch, TYPE_BLUDGEON, CRIT_20_X2);
  int i, before, hits;

  SET_SKILL(ch, SKILL_POISON_BLADE, 101);
  do_poison(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(0, weapon->poison_hits);

  GET_OBJ_VAL(weapon, 3) = TYPE_PIERCE - TYPE_HIT;
  set_fighting(ch, mob);
  do_poison(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(0, weapon->poison_hits);
  stop_fighting(ch);

  do_poison(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(5, weapon->poison_hits);
  TEST_ASSERT_EQUAL_INT(16, weapon->poison_level);

  GET_SAVE(mob, SAVING_FORT) = -100;
  for (i = hits = 0; i < 1000 && hits < 5; i++) {
    before = GET_HIT(mob);
    hit(ch, mob, TYPE_UNDEFINED);
    if (GET_HIT(mob) < before)
      hits++;
    TEST_ASSERT_EQUAL_INT(5 - hits, weapon->poison_hits);
  }
  TEST_ASSERT_EQUAL_INT(5, hits);
  TEST_ASSERT_EQUAL_INT(POISON_MODERATE, poison_level(mob));
  hit(ch, mob, TYPE_UNDEFINED);
  TEST_ASSERT_EQUAL_INT(0, weapon->poison_hits);
  end_fight(ch, mob);
  unequip_char(ch, WEAR_WIELD);
}

static void test_treating_poison_works_once(void)
{
  char nobody[] = "";
  static const int after[] = { 0, POISON_WEAK, POISON_WEAK, POISON_WEAK, POISON_MODERATE };
  static const int levels[] = { 0, 1, 10, 18, 25 };
  int strength, tries;

  for (strength = POISON_WEAK; strength <= POISON_DEADLY; strength++) {
    struct char_data *ch = new_fighter(20);

    ch->real_abils.dex = ch->aff_abils.dex = 12;
    ch->real_abils.str = ch->aff_abils.str = 12;
    /* A natural 20 on the save ends the poison: poison them again. */
    for (tries = 0; tries < 1000 && !poison_was_treated(ch); tries++) {
      cure_poison(ch);
      poison_for_sure(ch, ch, levels[strength]);
      SET_SKILL(ch, SKILL_TREAT_POISON, 101);
      do_treat(ch, nobody, 0, 0);
    }
    TEST_ASSERT_EQUAL_INT(after[strength], poison_level(ch));
    TEST_ASSERT_EQUAL_INT(NO_SAVE, poison_dc(ch));
    TEST_ASSERT_EQUAL_INT(10, GET_STR(ch));
    TEST_ASSERT_EQUAL_INT(12, GET_DEX(ch));
    TEST_ASSERT_TRUE(ch->char_specials.poison_rounds <= (after[strength] == POISON_WEAK ? 5 : 6));

    /* The second time does nothing, not even a save. */
    for (tries = 0; tries < 100; tries++)
      do_treat(ch, nobody, 0, 0);
    TEST_ASSERT_EQUAL_INT(after[strength], poison_level(ch));
  }
}

static void test_treating_poison_can_end_it_but_not_in_a_fight(void)
{
  char nobody[] = "";
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = poison_target(1000);

  SET_SKILL(ch, SKILL_TREAT_POISON, 101);
  poison_for_sure(ch, ch, 25);
  GET_SAVE(ch, SAVING_FORT) = 120;

  set_fighting(ch, mob);
  do_treat(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(POISON_DEADLY, poison_level(ch));
  TEST_ASSERT_FALSE(poison_was_treated(ch));
  stop_fighting(ch);

  /* A natural 1 fails even so. */
  while (poison_level(ch)) {
    cure_poison(ch);
    poison_for_sure(ch, ch, 25);
    do_treat(ch, nobody, 0, 0);
  }
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.poison_rounds);
}

static void test_antidotes(void)
{
  static const int levels[] = { 0, 1, 10, 18, 25 };
  static const int after[] = { 0, 0, 0, POISON_WEAK, POISON_MODERATE };
  int strength;

  for (strength = POISON_WEAK; strength <= POISON_DEADLY; strength++) {
    struct char_data *mob = poison_target(1000);

    poison_for_sure(mob, mob, levels[strength]);
    mag_unaffects(10, mob, mob, SPELL_LESSER_ANTIDOTE, 0);
    TEST_ASSERT_EQUAL_INT(after[strength], poison_level(mob));

    poison_for_sure(mob, mob, 25);
    mag_unaffects(10, mob, mob, SPELL_REMOVE_POISON, 0);
    TEST_ASSERT_EQUAL_INT(POISON_NONE, poison_level(mob));
    TEST_ASSERT_EQUAL_INT(0, mob->char_specials.poison_rounds);
  }
}

static void test_deadly_poison_costs_a_quarter_of_the_attacks(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = poison_target(30000);
  int i, lost = 0;

  poison_for_sure(ch, ch, 25);
  GET_HITROLL(ch) = 100;
  set_fighting(ch, mob);
  read_debug_text(ch, NRM);
  for (i = 0; i < 2000; i++) {
    *debug_text = '\0';
    perform_violence();
    if (strstr(debug_text, "doubles you over"))
      lost++;
  }
  stop_reading_debug_text();
  TEST_ASSERT_TRUE(lost > 400 && lost < 600);
  end_fight(ch, mob);
}

/* Losing a weapon costs a monster the difference in dice, and no more. */
static void test_a_disarmed_monster_keeps_its_level_damage(void)
{
  struct char_data *mob = new_attacker();
  int before;

  GET_LEVEL(mob) = 20;
  arm(mob, TYPE_SLASH, CRIT_20_X2);
  before = damage_bonus(mob);
  TEST_ASSERT_EQUAL_INT(6, before);
  TEST_ASSERT_TRUE(disarm(mob));
  TEST_ASSERT_EQUAL_INT(before, damage_bonus(mob));
}

static void test_a_disarmed_monster_gets_its_weapon_back(void)
{
  char nobody[] = "";
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_attacker();
  struct obj_data *weapon = arm(mob, TYPE_SLASH, CRIT_20_X2);
  int round, num, size;

  SET_SKILL(ch, SKILL_DISARM, 101);
  do_disarm(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_PTR(weapon, GET_EQ(mob, WEAR_WIELD));

  set_fighting(ch, mob);
  set_fighting(mob, ch);
  do_disarm(ch, nobody, 0, 0);
  for (round = 1; round <= 3; round++) {
    perform_violence();
    TEST_ASSERT_NULL(GET_EQ(mob, WEAR_WIELD));
    TEST_ASSERT_EQUAL_PTR(mob, weapon->carried_by);
    damage_dice(mob, &num, &size);
    TEST_ASSERT_EQUAL_INT(1, num);
    TEST_ASSERT_EQUAL_INT(3, size);
  }
  perform_violence();
  TEST_ASSERT_EQUAL_PTR(weapon, GET_EQ(mob, WEAR_WIELD));
  TEST_ASSERT_NULL(mob->carrying);
  unequip_char(mob, WEAR_WIELD);
}

static void test_a_monster_cannot_pick_up_a_weapon_it_lost(void)
{
  struct char_data *mob = new_attacker();
  struct obj_data *weapon = arm(mob, TYPE_SLASH, CRIT_20_X2);
  int round;

  TEST_ASSERT_TRUE(disarm(mob));
  TEST_ASSERT_FALSE(disarm(mob));
  obj_from_char(weapon);
  for (round = 1; round <= 5; round++)
    perform_violence();
  TEST_ASSERT_NULL(GET_EQ(mob, WEAR_WIELD));
  TEST_ASSERT_EQUAL_INT(0, mob->char_specials.disarmed);
}

static void test_a_kick_ignores_most_armor(void)
{
  char argument[] = "";
  struct char_data *ch = new_fighter(30);
  struct char_data *mob = new_opponent();
  int i, landed = 0;

  /* Armor class 30 is worth 8% against a kick, down from 40%. */
  GET_AC(mob) = 300;
  mob->aff_abils.dex = 10;
  SET_SKILL(ch, SKILL_KICK, 80);
  set_fighting(ch, mob);
  for (i = 0; i < 1500; i++) {
    GET_HIT(mob) = 30000;
    do_kick(ch, argument, 0, 0);
    landed += GET_HIT(mob) < 30000;
  }
  TEST_ASSERT_INT_WITHIN(90, 1070, landed);
}

static void test_meditating_lasts_until_the_rest_ends(void)
{
  struct char_data *thinker = new_player(CELL);

  SET_SKILL(thinker, SKILL_MEDITATION, 101);
  do_meditate(thinker, "", 0, 0);
  TEST_ASSERT_TRUE(IS_MEDITATING(thinker));
  TEST_ASSERT_EQUAL_INT(POS_RESTING, GET_POS(thinker));

  /* Getting up ends it, and plain rest does not bring it back. */
  do_stand(thinker, "", 0, 0);
  TEST_ASSERT_FALSE(IS_MEDITATING(thinker));
  do_rest(thinker, "", 0, 0);
  TEST_ASSERT_FALSE(IS_MEDITATING(thinker));
}

static void test_an_attack_ends_meditation(void)
{
  struct char_data *thinker = new_player(CELL);
  struct char_data *guard = new_mob(GUARD, CELL);

  SET_SKILL(thinker, SKILL_MEDITATION, 101);
  do_meditate(thinker, "", 0, 0);
  set_fighting(thinker, guard);
  TEST_ASSERT_FALSE(IS_MEDITATING(thinker));

  do_meditate(thinker, "", 0, 0);
  TEST_ASSERT_FALSE(IS_MEDITATING(thinker));
  stop_fighting(thinker);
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
  /* One heal restores 100 + 3d8 HP. */
  TEST_ASSERT_GREATER_OR_EQUAL_INT(-4 + 103, GET_HIT(pet));
  TEST_ASSERT_LESS_OR_EQUAL_INT(-4 + 124, GET_HIT(pet));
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

  /* Down attacker_pet to POS_INCAP mid-action: pet must stay marked through
   * the rest of the area action, so killing pet next grants no rescue credit. */
  begin_rescue_action();
  TEST_ASSERT_EQUAL_INT(14, damage(holder, attacker_pet, 14, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(POS_INCAP, GET_POS(attacker_pet));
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
  TEST_ASSERT_EQUAL_INT(POS_INCAP, GET_POS(pet));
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

  raw_kill(guard, members[4]);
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

static void test_mirror_images_take_blows_and_burst(void)
{
  struct char_data *ch = new_fighter(42);
  struct char_data *mob = new_opponent();
  int i, blow, struck[4] = { 0 };

  TEST_ASSERT_EQUAL_INT(2, mirror_image_count(18));
  TEST_ASSERT_EQUAL_INT(3, mirror_image_count(30));
  TEST_ASSERT_EQUAL_INT(4, mirror_image_count(42));

  for (i = 0; i < 2000; i++) {
    affect_from_char(ch, SPELL_MIRROR_IMAGE);
    mag_affects(30, ch, ch, SPELL_MIRROR_IMAGE, SAVING_WILL);
    TEST_ASSERT_EQUAL_INT(3, mirror_images(ch));
    for (blow = 0; blow < 3 && image_takes_blow(ch); blow++)
      TEST_ASSERT_EQUAL_INT(2 - blow, mirror_images(ch));
    struck[blow]++;
  }
  /* 3 of 4 blows, then 2 of 3, then 1 of 2. */
  TEST_ASSERT_TRUE(struck[0] > 400 && struck[0] < 600);
  TEST_ASSERT_TRUE(struck[3] > 400 && struck[3] < 600);

  /* A blow that strikes an image does no damage, and one that does not, does. */
  GET_HITROLL(mob) = 100;
  arm(mob, TYPE_SLASH, CRIT_20_X2);
  for (i = 0; i < 200; i++) {
    int images, before = GET_HIT(ch) = 30000;

    if (!mirror_images(ch))
      mag_affects(42, ch, ch, SPELL_MIRROR_IMAGE, SAVING_WILL);
    images = mirror_images(ch);
    hit(mob, ch, TYPE_UNDEFINED);
    if (mirror_images(ch) < images)
      TEST_ASSERT_EQUAL_INT(before, GET_HIT(ch));
  }
  end_fight(ch, mob);

  /* Spells are not fooled. */
  affect_from_char(ch, SPELL_MIRROR_IMAGE);
  mag_affects(42, ch, ch, SPELL_MIRROR_IMAGE, SAVING_WILL);
  TEST_ASSERT_EQUAL_INT(0, shield_points(ch));
  TEST_ASSERT_EQUAL_INT(50, damage(mob, ch, 50, SPELL_FIREBALL));
  TEST_ASSERT_EQUAL_INT(4, mirror_images(ch));
  end_fight(ch, mob);
  affect_from_char(ch, SPELL_MIRROR_IMAGE);
  unequip_char(mob, WEAR_WIELD);
}

static void test_mirror_images_and_shields_replace_each_other(void)
{
  struct char_data *ch = new_fighter(42);

  mag_affects(42, ch, ch, SPELL_FIRE_SHIELD, SAVING_WILL);
  mag_affects(42, ch, ch, SPELL_MIRROR_IMAGE, SAVING_WILL);
  TEST_ASSERT_FALSE(affected_by_spell(ch, SPELL_FIRE_SHIELD));
  TEST_ASSERT_EQUAL_INT(4, mirror_images(ch));
  mag_affects(42, ch, ch, SPELL_MANA_SHIELD, SAVING_WILL);
  TEST_ASSERT_EQUAL_INT(0, mirror_images(ch));
  TEST_ASSERT_GREATER_THAN_INT(0, shield_points(ch));
  affect_from_char(ch, SPELL_MANA_SHIELD);
}

static void test_slow_stops_extra_attacks_for_five_rounds(void)
{
  struct char_data *ch = new_fighter(26);
  struct char_data *mob = new_opponent();
  int round;

  GET_LEVEL(mob) = 20;
  GET_SAVE(mob, SAVING_WILL) = 100;
  do
    mag_affects(26, ch, mob, SPELL_SLOW, SAVING_WILL);
  while (mob->char_specials.slowed);
  /* Even a spell that failed starts the fight. */
  TEST_ASSERT_EQUAL_PTR(ch, FIGHTING(mob));

  GET_SAVE(mob, SAVING_WILL) = -100;
  while (!mob->char_specials.slowed)
    mag_affects(26, ch, mob, SPELL_SLOW, SAVING_WILL);
  for (round = 1; round <= 6; round++) {
    read_debug_text(mob, NRM);
    perform_violence();
    stop_reading_debug_text();
    TEST_ASSERT_EQUAL_INT(round <= 5 ? 1 : 2, times_in_debug_text("[You roll "));
  }
  end_fight(ch, mob);
}

static void test_haste_adds_an_attack_at_minus_five(void)
{
  struct char_data *ch = new_fighter(34);
  struct char_data *mob = new_opponent();

  GET_HITROLL(ch) = 50;
  mag_affects(34, ch, ch, SPELL_HASTE, SAVING_WILL);
  TEST_ASSERT_TRUE(affected_by_spell(ch, SPELL_HASTE));
  set_fighting(ch, mob);
  read_debug_text(ch, NRM);
  perform_violence();
  stop_reading_debug_text();
  TEST_ASSERT_EQUAL_INT(2, times_in_debug_text("[You roll "));
  {
    int first = attack_bonus(ch);
    char wanted[32];

    snprintf(wanted, sizeof(wanted), "%+d = ", first - 5);
    TEST_ASSERT_NOT_NULL(strstr(debug_text, wanted));
  }

  /* Slowness takes it away. */
  ch->char_specials.slowed = 1;
  read_debug_text(ch, NRM);
  perform_violence();
  stop_reading_debug_text();
  TEST_ASSERT_EQUAL_INT(1, times_in_debug_text("[You roll "));
  end_fight(ch, mob);
  affect_from_char(ch, SPELL_HASTE);
}

static void test_arcane_focus_recovers_mana_in_a_fight(void)
{
  struct char_data *ch = new_fighter(50);
  struct char_data *mob = new_opponent();

  GET_MAX_MANA(ch) = 100;
  GET_MANA(ch) = 0;
  SET_SKILL(ch, SKILL_ARCANE_FOCUS, 101);
  perform_violence();
  TEST_ASSERT_EQUAL_INT(0, GET_MANA(ch));
  set_fighting(ch, mob);
  perform_violence();
  TEST_ASSERT_EQUAL_INT(10, GET_MANA(ch));
  GET_MANA(ch) = 95;
  perform_violence();
  perform_violence();
  TEST_ASSERT_EQUAL_INT(100, GET_MANA(ch));
  end_fight(ch, mob);
}

static void test_disintegrate_does_at_most_100(void)
{
  struct char_data *ch = new_fighter(50);
  struct char_data *mob = new_opponent();
  int i, dam, most = 0;

  GET_CLASS(ch) = CLASS_MAGIC_USER;
  for (i = 0; i < 300; i++) {
    dam = mag_damage(50, ch, mob, SPELL_DISINTEGRATE, SAVING_NONE);
    TEST_ASSERT_TRUE(dam >= 34 && dam <= 100);
    most = MAX(most, dam);
  }
  TEST_ASSERT_EQUAL_INT(100, most);
  end_fight(ch, mob);
}

static void test_holy_word_dazes_weaker_monsters(void)
{
  struct char_data *ch = new_fighter(44);
  struct char_data *weak = new_opponent(), *strong = new_opponent();

  GET_LEVEL(weak) = 39;
  GET_LEVEL(strong) = 40;
  mag_areas(44, ch, SPELL_HOLY_WORD, SAVING_WILL);
  TEST_ASSERT_TRUE(hurt(weak) > 0 && hurt(strong) > 0);
  TEST_ASSERT_TRUE(weak->char_specials.dazed);
  TEST_ASSERT_FALSE(strong->char_specials.dazed);
  end_fight(ch, weak);
  end_fight(ch, strong);
}

static void test_smite_spares_only_the_same_side(void)
{
  static const int sides[] = { -1000, 0, 1000 };
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();
  int i, j, dam;

  for (i = 0; i < 3; i++)
    for (j = 0; j < 3; j++) {
      GET_ALIGNMENT(ch) = sides[i];
      GET_ALIGNMENT(mob) = sides[j];
      dam = mag_damage(20, ch, mob, SPELL_SMITE, SAVING_NONE);
      if (i == j && sides[i])
        TEST_ASSERT_EQUAL_INT(0, dam);
      else
        TEST_ASSERT_TRUE(dam >= 12 && dam <= 54);
      TEST_ASSERT_EQUAL_INT(0, hurt(ch));
    }
  end_fight(ch, mob);

  /* A potion works on anyone. */
  TEST_ASSERT_TRUE(mag_damage(20, ch, ch, SPELL_SMITE, SAVING_NONE) >= 12);
}

static void test_power_word_pain_hurts_for_five_rounds(void)
{
  struct char_data *ch = new_fighter(50);
  struct char_data *mob = new_opponent();
  int round, dam;

  mag_affects(50, ch, mob, SPELL_POWER_WORD_PAIN, SAVING_NONE);
  TEST_ASSERT_EQUAL_PTR(ch, FIGHTING(mob));
  dam = mob->char_specials.pain_damage;
  TEST_ASSERT_TRUE(dam >= 7 && dam <= 17);
  end_fight(ch, mob);
  for (round = 1; round <= 7; round++) {
    perform_violence();
    TEST_ASSERT_EQUAL_INT(dam * MIN(round, 5), hurt(mob));
  }

  /* The caster gets the experience of a kill. */
  mag_affects(50, ch, mob, SPELL_POWER_WORD_PAIN, SAVING_NONE);
  end_fight(ch, mob);
  GET_HIT(mob) = 1;
  mob->char_specials.pain_damage = 17;
  exp_gainer = NULL;
  perform_violence();
  TEST_ASSERT_TRUE(DEAD(mob));
  TEST_ASSERT_EQUAL_PTR(ch, exp_gainer);
}

static void test_power_word_stun_takes_two_rounds_and_waits_ten(void)
{
  struct char_data *ch = new_fighter(41);
  struct char_data *mob = new_opponent();
  int round;

  GET_LEVEL(mob) = 10;
  mag_affects(41, ch, mob, SPELL_POWER_WORD_STUN, SAVING_NONE);
  for (round = 1; round <= 12; round++) {
    TEST_ASSERT_TRUE(power_word_fails(ch, mob, SPELL_POWER_WORD_STUN, 41));
    mag_affects(41, ch, mob, SPELL_POWER_WORD_STUN, SAVING_NONE);
    read_debug_text(mob, NRM);
    perform_violence();
    stop_reading_debug_text();
    TEST_ASSERT_EQUAL_INT(round > 2 ? 1 : 0, times_in_debug_text("[You roll "));
  }
  TEST_ASSERT_FALSE(power_word_fails(ch, mob, SPELL_POWER_WORD_STUN, 41));
  mag_affects(41, ch, mob, SPELL_POWER_WORD_STUN, SAVING_NONE);
  TEST_ASSERT_EQUAL_INT(2, mob->char_specials.stunned);
  end_fight(ch, mob);
}

static void test_power_word_kill_needs_a_weak_victim(void)
{
  struct char_data *ch = new_fighter(50);
  struct char_data *mob = new_opponent();

  TEST_ASSERT_EQUAL_INT(150, power_word_kill_limit(50));
  GET_HIT(mob) = 151;
  TEST_ASSERT_TRUE(power_word_fails(ch, mob, SPELL_POWER_WORD_KILL, 50));
  TEST_ASSERT_EQUAL_INT(0, mag_damage(50, ch, mob, SPELL_POWER_WORD_KILL, SAVING_NONE));
  TEST_ASSERT_EQUAL_INT(151, GET_HIT(mob));

  /* More than the usual limit of 100, and in spite of any protection. */
  GET_HIT(mob) = 150;
  mag_affects(50, mob, mob, SPELL_GREATER_SANCTUARY, SAVING_NONE);
  mag_affects(50, mob, mob, SPELL_GREATER_MANA_SHIELD, SAVING_NONE);
  TEST_ASSERT_EQUAL_INT(-1, mag_damage(50, ch, mob, SPELL_POWER_WORD_KILL, SAVING_NONE));
  TEST_ASSERT_TRUE(DEAD(mob));
}

static void test_turned_undead_flee_or_are_hurt(void)
{
  char nobody[] = "";
  struct char_data *ch = new_fighter(28);
  struct char_data *mob = new_opponent();
  struct room_direction_data exit_to_hall = {0};
  int i;

  SET_SKILL(ch, SKILL_TURN_UNDEAD, 101);
  set_fighting(ch, mob);
  set_fighting(mob, ch);
  do_turn(ch, nobody, 0, 0);
  TEST_ASSERT_EQUAL_INT(0, hurt(mob));

  SET_BIT_AR(MOB_FLAGS(mob), MOB_UNDEAD);
  /* Only a natural 1 fails this, and then it has nowhere to go. */
  GET_SAVE(mob, SAVING_WILL) = 100;
  for (i = 0; i < 100; i++) {
    int before = GET_HIT(mob);

    do_turn(ch, nobody, 0, 0);
    TEST_ASSERT_TRUE(before - GET_HIT(mob) >= 30 && before - GET_HIT(mob) <= 44);
  }

  fleeing_mob = mob;
  exit_to_hall.to_room = HALL;
  rooms[CELL].dir_option[NORTH] = &exit_to_hall;
  GET_SAVE(mob, SAVING_WILL) = -100;
  for (i = 0; i < 50 && IN_ROOM(mob) == CELL; i++) {
    if (!FIGHTING(ch))
      set_fighting(ch, mob);
    do_turn(ch, nobody, 0, 0);
  }
  rooms[CELL].dir_option[NORTH] = NULL;
  TEST_ASSERT_EQUAL_INT(HALL, IN_ROOM(mob));
  TEST_ASSERT_NULL(FIGHTING(ch));
  TEST_ASSERT_NULL(FIGHTING(mob));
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
  TEST_ASSERT_TRUE(DEAD(holder));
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

/* Poison remembers who did it by script id, from dg_scripts.c. */
static long last_script_id = 0;

long char_script_id(struct char_data *ch)
{
  if (!ch->script_id)
    ch->script_id = ++last_script_id;
  return ch->script_id;
}

struct char_data *find_char(long n)
{
  struct char_data *ch;

  for (ch = character_list; ch && ch->script_id != n; ch = ch->next)
    ;
  return ch;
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
    script_damage(guard_killed_by_cast_trigger, 100, DAMAGE_NONE);
    guard_killed_by_cast_trigger = NULL;
  }
  return 1;
}

int cast_otrigger(char_data *caster, obj_data *obj, int spellnum) { return 1; }
int cast_mtrigger(char_data *caster, char_data *vict, int spellnum) { return 1; }

int consume_otrigger(obj_data *obj, char_data *actor, int cmd)
{
  if (guard_killed_by_consume_trigger) {
    script_damage(guard_killed_by_consume_trigger, 100, DAMAGE_NONE);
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

/* Stands in for race.c: the damage type that everyone resists. */
static int resisted_type = DAMAGE_NONE;
bool race_resists(const struct char_data *ch, int damage_type)
{
  (void)ch;
  return damage_type != DAMAGE_NONE && damage_type == resisted_type;
}

/* Whom a script means by a character id. */
static struct char_data *script_target;
struct char_data *get_char(char *name) { (void)name; return script_target; }

static void script_hurts(struct char_data *mob, struct char_data *victim, const char *rest)
{
  char line[MAX_INPUT_LENGTH];

  script_target = victim;
  snprintf(line, sizeof(line), " %c1 %s", UID_CHAR, rest);
  do_mdamage(mob, line, 0, 0);
}

static void test_a_resisted_type_does_half_damage(void)
{
  struct char_data *holder = sturdy_player(), *mob = new_opponent();

  GET_HIT(mob) = GET_MAX_HIT(mob) = 1000;
  GET_HIT(holder) = GET_MAX_HIT(holder) = 1000;
  resisted_type = DAMAGE_FIRE;
  TEST_ASSERT_EQUAL_INT(20, damage(holder, mob, 40, SPELL_FIREBALL));
  TEST_ASSERT_EQUAL_INT(40, damage(holder, mob, 40, SPELL_ICE_STORM));
  TEST_ASSERT_EQUAL_INT(40, damage(holder, mob, 40, TYPE_HIT));
  /* Halved first, and then held to the limit of 100. */
  TEST_ASSERT_EQUAL_INT(80, damage(holder, mob, 160, SPELL_FIREBALL));
  /* A monster made of fire. */
  mob->mob_specials.damage_type = DAMAGE_FIRE;
  TEST_ASSERT_EQUAL_INT(20, damage(mob, holder, 40, TYPE_HIT));

  /* Scripts name the type at the end. */
  GET_HIT(holder) = 1000;
  script_hurts(mob, holder, "40 fire");
  TEST_ASSERT_EQUAL_INT(980, GET_HIT(holder));
  script_hurts(mob, holder, "40 cold");
  TEST_ASSERT_EQUAL_INT(940, GET_HIT(holder));
  script_hurts(mob, holder, "40");
  TEST_ASSERT_EQUAL_INT(900, GET_HIT(holder));
  script_hurts(mob, holder, "-40 fire");
  TEST_ASSERT_EQUAL_INT(940, GET_HIT(holder));
  resisted_type = DAMAGE_NONE;
}

/* Stand in for race.c: everyone breathes this, with ten dice, when not waiting. */
static int breath_weapon = 0;
int race_breath(const struct char_data *ch) { return IS_NPC(ch) ? 0 : breath_weapon; }
int breath_dice(int level) { (void)level; return 10; }
int breath_wait(const struct char_data *ch) { return GET_LAST_BREATH(ch) ? 60 : 0; }

static void breathe(struct char_data *ch, const char *target)
{
  char line[MAX_INPUT_LENGTH];

  snprintf(line, sizeof(line), " %s", target);
  do_breath(ch, line, 0, 0);
}

static void test_fire_breath_hits_every_monster_and_then_rests(void)
{
  struct char_data *holder = sturdy_player(), *bystander = sturdy_player();
  struct char_data *one = new_opponent(), *two = new_opponent();
  int hit;

  GET_HIT(one) = GET_MAX_HIT(one) = GET_HIT(two) = GET_MAX_HIT(two) = 1000;
  hit = GET_HIT(bystander);
  breathe(holder, "");
  TEST_ASSERT_EQUAL_INT(1000, GET_HIT(one)); /* No breath weapon. */

  breath_weapon = SPELL_FIRE_BREATH;
  breathe(holder, "");
  TEST_ASSERT_INT_WITHIN(28, 1000 - 32, GET_HIT(one)); /* 5 to 60 */
  TEST_ASSERT_INT_WITHIN(28, 1000 - 32, GET_HIT(two));
  TEST_ASSERT_EQUAL_INT(hit, GET_HIT(bystander));
  TEST_ASSERT_EQUAL_PTR(holder, FIGHTING(one));

  hit = GET_HIT(one);
  breathe(holder, "");
  TEST_ASSERT_EQUAL_INT(hit, GET_HIT(one));
  breath_weapon = 0;
}

static void test_lightning_breath_hits_one_monster(void)
{
  struct char_data *holder = sturdy_player(), *bystander = sturdy_player();
  struct char_data *one = new_opponent(), *two = new_opponent();
  int hit = GET_HIT(bystander);

  GET_HIT(one) = GET_MAX_HIT(one) = GET_HIT(two) = GET_MAX_HIT(two) = 1000;
  breath_weapon = SPELL_LIGHTNING_BREATH;
  breathe(holder, ""); /* At nobody, which uses nothing up. */
  TEST_ASSERT_EQUAL_INT(0, GET_LAST_BREATH(holder));

  set_fighting(holder, bystander); /* Never a player. */
  breathe(holder, "");
  TEST_ASSERT_EQUAL_INT(hit, GET_HIT(bystander));
  TEST_ASSERT_EQUAL_INT(0, GET_LAST_BREATH(holder));
  stop_fighting(holder);

  set_fighting(holder, one);
  breathe(holder, "");
  TEST_ASSERT_LESS_THAN_INT(1000, GET_HIT(one));
  TEST_ASSERT_EQUAL_INT(1000, GET_HIT(two));
  TEST_ASSERT_NOT_EQUAL(0, GET_LAST_BREATH(holder));
  breath_weapon = 0;
}

#define SET_BONUS(ch, apply, value)  ((ch)->points.bonuses[(apply) - FIRST_BONUS_APPLY] = (value))

static void test_spell_power_adds_to_the_power_of_one_kind(void)
{
  struct char_data *ch = new_fighter(20);

  TEST_ASSERT_EQUAL_INT(0, spell_power(ch, SPELL_FIREBALL));
  SET_BONUS(ch, APPLY_SPELL_POWER, 10);
  SET_BONUS(ch, APPLY_FIRE_POWER, 15);
  TEST_ASSERT_EQUAL_INT(25, spell_power(ch, SPELL_FIREBALL));
  TEST_ASSERT_EQUAL_INT(10, spell_power(ch, SPELL_ICE_STORM));
  TEST_ASSERT_EQUAL_INT(10, spell_power(ch, SPELL_MAGIC_MISSILE));
  TEST_ASSERT_EQUAL_INT(0, spell_power(ch, SPELL_FIRE_BREATH));
  TEST_ASSERT_EQUAL_INT(0, spell_power(ch, TYPE_HIT));
  SET_BONUS(ch, APPLY_SPELL_POWER, 20);
  SET_BONUS(ch, APPLY_FIRE_POWER, 30);
  TEST_ASSERT_EQUAL_INT(40, spell_power(ch, SPELL_FIREBALL));
}

static void test_spell_power_raises_the_most_a_spell_does(void)
{
  struct char_data *ch = new_fighter(50);
  struct char_data *mob = new_opponent();

  TEST_ASSERT_EQUAL_INT(100, damage(ch, mob, 200, SPELL_HARM));
  SET_BONUS(ch, APPLY_SPELL_POWER, 20);
  TEST_ASSERT_EQUAL_INT(120, damage(ch, mob, 200, SPELL_HARM));
  TEST_ASSERT_EQUAL_INT(100, damage(ch, mob, 200, SKILL_KICK));
  stop_fighting(ch);
  stop_fighting(mob);
}

static void test_spell_power_raises_spell_damage(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();
  int i, dam;

  /* Earthquake rolls 2d8 + 20: 22 to 36, and 26 to 43 with 20% more. */
  SET_BONUS(ch, APPLY_SPELL_POWER, 20);
  for (i = 0; i < 200; i++) {
    dam = mag_damage(20, ch, mob, SPELL_EARTHQUAKE, SAVING_NONE);
    TEST_ASSERT_TRUE(dam >= 26 && dam <= 43);
  }
  stop_fighting(ch);
  stop_fighting(mob);
}

static void test_healing_power_raises_healing(void)
{
  struct char_data *ch = new_fighter(50);

  SET_BONUS(ch, APPLY_HEALING_POWER, 30);
  TEST_ASSERT_EQUAL_INT(130, add_healing_power(ch, 100));

  GET_HIT(ch) = 100;
  mag_points(50, ch, ch, SPELL_HEAL, SAVING_NONE);
  TEST_ASSERT_TRUE(GET_HIT(ch) >= 100 + 133 && GET_HIT(ch) <= 100 + 161);

  /* A greater regeneration heals 16 a round at level 50. */
  GET_HIT(ch) = 100;
  mag_affects(50, ch, ch, SPELL_GREATER_REGENERATION, SAVING_WILL);
  perform_violence();
  TEST_ASSERT_EQUAL_INT(120, GET_HIT(ch));
}

static void test_items_resist_damage_but_do_not_add_to_a_half(void)
{
  struct char_data *ch = new_fighter(50);

  SET_BONUS(ch, APPLY_RESIST_COLD, 25);
  TEST_ASSERT_EQUAL_INT(75, resisted_damage(ch, 100, DAMAGE_COLD));
  TEST_ASSERT_EQUAL_INT(100, resisted_damage(ch, 100, DAMAGE_FIRE));
  TEST_ASSERT_EQUAL_INT(1, resisted_damage(ch, 1, DAMAGE_COLD));
  TEST_ASSERT_EQUAL_INT(-10, resisted_damage(ch, -10, DAMAGE_COLD));
  SET_BONUS(ch, APPLY_RESIST_COLD, 80);
  TEST_ASSERT_EQUAL_INT(50, resisted_damage(ch, 100, DAMAGE_COLD));
  mag_affects(50, ch, ch, SPELL_PROT_FROM_ELEMENTS, SAVING_WILL);
  TEST_ASSERT_EQUAL_INT(50, resisted_damage(ch, 100, DAMAGE_COLD));
  TEST_ASSERT_EQUAL_INT(50, resisted_damage(ch, 100, DAMAGE_FIRE));
}

static void test_toughness_takes_points_off_weapon_hits(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();

  SET_BONUS(mob, APPLY_TOUGHNESS, 3);
  TEST_ASSERT_EQUAL_INT(47, damage(ch, mob, 50, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(47, damage(ch, mob, 50, SKILL_KICK));
  TEST_ASSERT_EQUAL_INT(1, damage(ch, mob, 2, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(0, damage(ch, mob, 0, TYPE_HIT));
  TEST_ASSERT_EQUAL_INT(50, damage(ch, mob, 50, SPELL_HARM));
  stop_fighting(ch);
  stop_fighting(mob);
}

/* Hit someone who guards against critical hits, and count both kinds. The weapon
 * does exactly 10, and 20 with a critical hit. */
static void test_critical_guard_turns_critical_hits_into_normal_ones(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();
  int guard, i, before, criticals[2] = { 0, 0 };

  arm(ch, TYPE_SLASH, CRIT_18_X2);
  for (guard = 0; guard < 2; guard++) {
    SET_BONUS(mob, APPLY_CRIT_GUARD, guard ? 75 : 0);
    for (i = 0; i < 2000; i++) {
      GET_HIT(mob) = 30000;
      before = GET_HIT(mob);
      hit(ch, mob, TYPE_UNDEFINED);
      if (before - GET_HIT(mob) >= 20)
        criticals[guard]++;
    }
  }
  TEST_ASSERT_TRUE(criticals[0] > 200);
  TEST_ASSERT_INT_WITHIN(criticals[0] / 8, criticals[0] / 4, criticals[1]);
  stop_fighting(ch);
  stop_fighting(mob);
}

/* The bonus helps a defense that ch knows, and gives none to anyone else. */
static void test_defense_bonus_needs_the_skill(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();
  int skilled, i, stopped[2] = { 0, 0 };

  GET_HITROLL(mob) = 100;
  SET_BONUS(ch, APPLY_DEFENSE, 10);
  for (skilled = 0; skilled < 2; skilled++) {
    SET_SKILL(ch, SKILL_EVADE, skilled ? 50 : 0);
    for (i = 0; i < 2000; i++) {
      GET_HIT(ch) = 30000;
      hit(mob, ch, TYPE_UNDEFINED);
      if (GET_HIT(ch) == 30000)
        stopped[skilled]++;
    }
  }
  /* One hit in 20 misses anyway. Evade works 10% of the time, and 20% with it. */
  TEST_ASSERT_INT_WITHIN(50, 100, stopped[0]);
  TEST_ASSERT_INT_WITHIN(90, 480, stopped[1]);
  stop_fighting(ch);
  stop_fighting(mob);
}

/* A weapon's element adds 1 to 6 to its 10, and a critical hit does not double it. */
static void test_elemental_weapons_add_a_die_that_can_be_resisted(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();
  struct obj_data *weapon = arm(ch, TYPE_SLASH, CRIT_20_X2);
  int i, dealt, resist, base, most[2] = { 0, 0 };

  SET_BIT_AR(GET_OBJ_EXTRA(weapon), ITEM_FROST);
  for (resist = 0; resist < 2; resist++) {
    SET_BONUS(mob, APPLY_RESIST_COLD, resist ? 50 : 0);
    for (i = 0; i < 500; i++) {
      GET_HIT(mob) = 30000;
      hit(ch, mob, TYPE_UNDEFINED);
      if (!(dealt = 30000 - GET_HIT(mob)))
        continue;
      base = dealt >= 20 ? 20 : 10;
      TEST_ASSERT_TRUE(dealt >= base + 1 && dealt <= base + 6);
      most[resist] = MAX(most[resist], dealt - base);
    }
  }
  TEST_ASSERT_EQUAL_INT(6, most[0]);
  TEST_ASSERT_EQUAL_INT(3, most[1]);
  unequip_char(ch, WEAR_WIELD);
}

static void test_keen_weapons_threaten_on_one_more_number(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();
  int i, roll, seen = 0;

  SET_BIT_AR(GET_OBJ_EXTRA(arm(ch, TYPE_SLASH, CRIT_19_X2)), ITEM_KEEN);
  for (i = 0; i < 600; i++) {
    GET_HIT(mob) = 30000;
    read_debug_text(ch, NRM);
    hit(ch, mob, TYPE_UNDEFINED);
    stop_reading_debug_text();
    TEST_ASSERT_EQUAL_INT(1, sscanf(strstr(debug_text, "You roll "), "You roll %d", &roll));
    TEST_ASSERT_EQUAL_INT(roll >= 18, strstr(debug_text, "To confirm") != NULL);
    seen += roll == 18;
  }
  TEST_ASSERT_TRUE(seen > 0);
  unequip_char(ch, WEAR_WIELD);
}

static void test_undead_bane_works_only_on_the_undead(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *mob = new_opponent();
  int i, dealt, undead, base, roll, bonus, plain = 0;

  SET_BIT_AR(GET_OBJ_EXTRA(arm(ch, TYPE_SLASH, CRIT_20_X2)), ITEM_UNDEAD_BANE);
  for (undead = 0; undead < 2; undead++) {
    if (undead)
      SET_BIT_AR(MOB_FLAGS(mob), MOB_UNDEAD);
    for (i = 0; i < 300; i++) {
      GET_HIT(mob) = 30000;
      read_debug_text(ch, NRM);
      hit(ch, mob, TYPE_UNDEFINED);
      stop_reading_debug_text();
      TEST_ASSERT_EQUAL_INT(2, sscanf(strstr(debug_text, "You roll "), "You roll %d%d", &roll, &bonus));
      if (!undead)
        plain = bonus;
      TEST_ASSERT_EQUAL_INT(plain + (undead ? 2 : 0), bonus);
      if (!(dealt = 30000 - GET_HIT(mob)))
        continue;
      if (undead)
        TEST_ASSERT_TRUE(dealt >= 12 && dealt <= 32);
      else {
        base = dealt >= 20 ? 20 : 10;
        TEST_ASSERT_EQUAL_INT(base, dealt);
      }
    }
  }
  unequip_char(ch, WEAR_WIELD);
}

/* ---- The hybrid classes ---- */

static struct char_data *new_hybrid(int chclass, int level)
{
  struct char_data *ch = new_fighter(level);
  int spellnum;

  mag_assign_spells();
  for (spellnum = 1; spellnum <= NUM_SPELLS; spellnum++) {
    spell_info[spellnum].min_level[chclass] = 1;
    SET_SKILL(ch, spellnum, 100);
  }
  SET_SKILL(ch, SKILL_DISCHARGE, 101);
  SET_SKILL(ch, SKILL_SHATTER, 101);
  GET_CLASS(ch) = chclass;
  GET_MAX_MANA(ch) = 1000;
  GET_MANA(ch) = 1000;
  return ch;
}

static void carry_shield(struct char_data *ch)
{
  struct obj_data *shield = create_obj();

  IN_ROOM(shield) = NOWHERE;
  GET_OBJ_TYPE(shield) = ITEM_ARMOR;
  equip_char(ch, shield, WEAR_SHIELD);
}

/* Command functions change their argument. */
static void run(void (*command)(struct char_data *, char *, int, int), struct char_data *ch, const char *text)
{
  char argument[MAX_INPUT_LENGTH];

  strlcpy(argument, text, sizeof(argument));
  command(ch, argument, 0, 0);
}

static void test_imbued_hits_add_elemental_damage_and_run_out(void)
{
  struct char_data *ch = new_hybrid(CLASS_SPELLBLADE, 10);
  struct char_data *mob = new_opponent();
  int elements, i, dam, mana = GET_MANA(ch);

  /* Nothing happens, for free, without a weapon or with a shield. */
  run(do_imbue, ch, "fire");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.imbued_hits);
  arm(ch, TYPE_SLASH, 0);
  carry_shield(ch);
  run(do_imbue, ch, "fire");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.imbued_hits);
  TEST_ASSERT_EQUAL_INT(mana, GET_MANA(ch));

  unequip_char(ch, WEAR_SHIELD);
  run(do_imbue, ch, "fire");
  TEST_ASSERT_EQUAL_INT(3, ch->char_specials.imbued_hits);
  TEST_ASSERT_EQUAL_INT(mana - 10, GET_MANA(ch));
  for (i = 0; i < 3; i++) {
    dam = hybrid_blow_damage(ch, mob, &elements);
    TEST_ASSERT_TRUE(dam >= 2 && dam <= 9);
    TEST_ASSERT_EQUAL_INT(IMBUED_FIRE, elements);
  }
  TEST_ASSERT_EQUAL_INT(0, hybrid_blow_damage(ch, mob, &elements));
  TEST_ASSERT_EQUAL_INT(0, elements);
}

static void test_twin_imbue_holds_two_elements_from_level_46(void)
{
  struct char_data *ch = new_hybrid(CLASS_SPELLBLADE, 45);

  arm(ch, TYPE_SLASH, 0);
  run(do_imbue, ch, "ice lightning");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.imbued);
  GET_LEVEL(ch) = 46;
  run(do_imbue, ch, "ice lightning");
  TEST_ASSERT_EQUAL_INT(IMBUED_ICE | IMBUED_LIGHTNING, ch->char_specials.imbued);
  TEST_ASSERT_EQUAL_INT(5, ch->char_specials.imbued_hits);
  TEST_ASSERT_EQUAL_INT(1000 - 2 * 28, GET_MANA(ch));
}

static void test_discharge_spends_every_imbued_hit(void)
{
  struct char_data *ch = new_hybrid(CLASS_SPELLBLADE, 30);
  struct char_data *mob = new_opponent();

  arm(ch, TYPE_SLASH, 0);
  set_fighting(ch, mob);
  run(do_discharge, ch, "");
  TEST_ASSERT_EQUAL_INT(0, hurt(mob));
  run(do_imbue, ch, "fire");
  run(do_discharge, ch, "");
  /* 4 hits of 1d8 + 3, twice. */
  TEST_ASSERT_TRUE(hurt(mob) >= 32 && hurt(mob) <= 88);
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.imbued_hits);

  /* The next one has to wait for three rounds. */
  GET_HIT(mob) = GET_MAX_HIT(mob);
  run(do_imbue, ch, "fire");
  run(do_discharge, ch, "");
  TEST_ASSERT_EQUAL_INT(4, ch->char_specials.imbued_hits);
  end_hybrid_rounds(ch);
  end_hybrid_rounds(ch);
  end_hybrid_rounds(ch);
  run(do_discharge, ch, "");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.imbued_hits);
  end_fight(ch, mob);
}

static void test_runes_need_a_shield_and_keep_to_a_limit(void)
{
  struct char_data *ch = new_hybrid(CLASS_RUNEGUARD, 30);

  run(do_rune, ch, "warding");
  TEST_ASSERT_NULL(ch->affected);
  carry_shield(ch);
  run(do_rune, ch, "warding");
  TEST_ASSERT_EQUAL_INT(RUNE_BIT_WARDING, active_runes(ch));
  TEST_ASSERT_EQUAL_INT((10 + 30) * 125 / 100, shield_points(ch));
  TEST_ASSERT_EQUAL_INT(1000 - 40, GET_MANA(ch));
  run(do_rune, ch, "spite");
  TEST_ASSERT_EQUAL_INT(RUNE_BIT_WARDING | RUNE_BIT_SPITE, active_runes(ch));
  /* Two at level 30, so the oldest goes. */
  run(do_rune, ch, "haven");
  TEST_ASSERT_EQUAL_INT(RUNE_BIT_SPITE | RUNE_BIT_HAVEN, active_runes(ch));
  GET_LEVEL(ch) = 45;
  run(do_rune, ch, "warding");
  TEST_ASSERT_EQUAL_INT(RUNE_BIT_WARDING | RUNE_BIT_SPITE | RUNE_BIT_HAVEN, active_runes(ch));

  /* They sleep while the shield is off. */
  unequip_char(ch, WEAR_SHIELD);
  TEST_ASSERT_EQUAL_INT(0, active_runes(ch));
  TEST_ASSERT_EQUAL_INT(0, shield_points(ch));
  TEST_ASSERT_EQUAL_INT(20, shield_absorb(ch, 20));
  carry_shield(ch);
  TEST_ASSERT_EQUAL_INT((10 + 45) * 150 / 100, shield_points(ch));
}

static void test_another_shield_and_runes_replace_each_other(void)
{
  struct char_data *ch = new_hybrid(CLASS_RUNEGUARD, 30);

  carry_shield(ch);
  run(do_rune, ch, "spite");
  mag_affects(30, ch, ch, SPELL_FIRE_SHIELD, SAVING_NONE);
  TEST_ASSERT_EQUAL_INT(0, active_runes(ch));
  TEST_ASSERT_TRUE(affected_by_spell(ch, SPELL_FIRE_SHIELD));
  run(do_rune, ch, "haven");
  TEST_ASSERT_FALSE(affected_by_spell(ch, SPELL_FIRE_SHIELD));
  TEST_ASSERT_EQUAL_INT(RUNE_BIT_HAVEN, active_runes(ch));
}

static void test_a_rune_of_haven_protects_the_group_in_the_room(void)
{
  struct char_data *ch = new_hybrid(CLASS_RUNEGUARD, 30);
  struct char_data *friend = new_fighter(30);
  struct char_data *mob = new_opponent();

  carry_shield(ch);
  run(do_rune, ch, "haven");
  damage(mob, friend, 50, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(50, hurt(friend));
  join_group(friend, create_group(ch));
  damage(mob, friend, 50, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(50 + 45, hurt(friend));
  char_from_room(friend);
  char_to_room(friend, HALL);
  TEST_ASSERT_FALSE(in_haven(friend));
  TEST_ASSERT_TRUE(in_haven(ch));
  end_fight(ch, mob);
}

static void test_a_rune_of_spite_answers_a_blow(void)
{
  struct char_data *ch = new_hybrid(CLASS_RUNEGUARD, 30);
  struct char_data *mob = new_opponent();

  carry_shield(ch);
  run(do_rune, ch, "spite");
  set_fighting(ch, mob);
  answer_blow(ch, mob);
  TEST_ASSERT_TRUE(hurt(mob) >= 4 && hurt(mob) <= 7);
  end_fight(ch, mob);
}

static void test_shatter_hits_every_enemy_and_draws_them(void)
{
  struct char_data *ch = new_hybrid(CLASS_RUNEGUARD, 40);
  struct char_data *friend = new_fighter(40);
  struct char_data *one = new_opponent(), *two = new_opponent(), *idle = new_opponent();

  join_group(friend, create_group(ch));
  carry_shield(ch);
  set_fighting(one, ch);
  set_fighting(two, friend);
  run(do_shatter, ch, "");
  TEST_ASSERT_EQUAL_INT(0, hurt(one));
  run(do_rune, ch, "spite");
  run(do_rune, ch, "haven");
  run(do_shatter, ch, "");
  /* Two runes of 3d6 + 20. */
  TEST_ASSERT_TRUE(hurt(one) >= 46 && hurt(one) <= 76);
  TEST_ASSERT_TRUE(hurt(two) >= 46 && hurt(two) <= 76);
  TEST_ASSERT_EQUAL_INT(0, hurt(idle));
  TEST_ASSERT_EQUAL_PTR(ch, FIGHTING(two));
  TEST_ASSERT_EQUAL_INT(0, active_runes(ch));
  end_fight(ch, one);
  end_fight(friend, two);
}

static void test_the_last_rune_holds_once(void)
{
  struct char_data *ch = new_hybrid(CLASS_RUNEGUARD, 48);
  struct char_data *mob = new_opponent();

  GET_HIT(ch) = 20;
  damage(mob, ch, 50, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(1, GET_HIT(ch));
  TEST_ASSERT_TRUE(timed_power_wait(ch, TIMED_LAST_RUNE) > 29 * 60);
  damage(mob, ch, 5, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(-4, GET_HIT(ch));
  end_fight(ch, mob);
}

static void test_holy_strike_adds_to_one_blow_unless_evil(void)
{
  struct char_data *ch = new_hybrid(CLASS_PALADIN, 20);
  struct char_data *mob = new_opponent();
  int dam, elements;

  GET_ALIGNMENT(ch) = -1000;
  run(do_strike, ch, "");
  TEST_ASSERT_FALSE(ch->char_specials.holy_strike);
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(ch));
  GET_ALIGNMENT(ch) = 0;
  run(do_strike, ch, "");
  TEST_ASSERT_TRUE(ch->char_specials.holy_strike);
  TEST_ASSERT_EQUAL_INT(1000 - 15, GET_MANA(ch));
  dam = hybrid_blow_damage(ch, mob, &elements);
  TEST_ASSERT_TRUE(dam >= 6 && dam <= 13);
  TEST_ASSERT_EQUAL_INT(0, hybrid_blow_damage(ch, mob, &elements));

  /* Radiance comes at level 35, and does more to the undead. */
  GET_LEVEL(ch) = 35;
  dam = hybrid_blow_damage(ch, mob, &elements);
  TEST_ASSERT_TRUE(dam >= 1 && dam <= 4);
  SET_BIT_AR(MOB_FLAGS(mob), MOB_UNDEAD);
  dam = hybrid_blow_damage(ch, mob, &elements);
  TEST_ASSERT_TRUE(dam >= 2 && dam <= 8);
}

static void test_lay_on_hands_heals_every_five_minutes(void)
{
  struct char_data *ch = new_hybrid(CLASS_PALADIN, 20);
  struct char_data *mob = new_opponent();

  run(do_lay, ch, "");
  TEST_ASSERT_EQUAL_INT(0, timed_power_wait(ch, TIMED_LAY_ON_HANDS));
  GET_HIT(ch) -= 100;
  run(do_lay, ch, "");
  TEST_ASSERT_EQUAL_INT(30, hurt(ch));
  run(do_lay, ch, "");
  TEST_ASSERT_EQUAL_INT(30, hurt(ch));
  GET_LAST_POWER(ch, TIMED_LAY_ON_HANDS) -= 5 * 60;
  run(do_lay, ch, "");
  TEST_ASSERT_EQUAL_INT(0, hurt(ch));
  TEST_ASSERT_EQUAL_INT(0, hurt(mob));
}

static void test_the_aura_helps_the_group_to_resist(void)
{
  struct char_data *ch = new_hybrid(CLASS_PALADIN, 16);
  struct char_data *friend = new_fighter(20);
  int before = save_bonus(friend, SAVING_WILL);

  join_group(friend, create_group(ch));
  TEST_ASSERT_EQUAL_INT(before, save_bonus(friend, SAVING_WILL));
  GET_LEVEL(ch) = 17;
  TEST_ASSERT_EQUAL_INT(before + 2, save_bonus(friend, SAVING_WILL));
  GET_LEVEL(ch) = 40;
  TEST_ASSERT_EQUAL_INT(before + 3, save_bonus(friend, SAVING_WILL));
}

static void test_the_aegis_takes_half_but_never_kills_the_paladin(void)
{
  struct char_data *ch = new_hybrid(CLASS_PALADIN, 46);
  struct char_data *friend = new_fighter(40);
  struct char_data *mob = new_opponent();

  friend->char_specials.aegis_rounds = 3;
  friend->char_specials.aegis_by = char_script_id(ch);
  damage(mob, friend, 50, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(25, hurt(friend));
  TEST_ASSERT_EQUAL_INT(25, hurt(ch));
  GET_HIT(ch) = 6;
  damage(mob, friend, 50, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(25 + 45, hurt(friend));
  TEST_ASSERT_EQUAL_INT(1, GET_HIT(ch));
  end_hybrid_rounds(friend);
  end_hybrid_rounds(friend);
  end_hybrid_rounds(friend);
  damage(mob, friend, 50, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(25 + 45 + 50, hurt(friend));
  end_fight(friend, mob);
}

static void test_confluence_rewards_going_back_and_forth(void)
{
  struct char_data *ch = new_hybrid(CLASS_THEURGE, 20);
  int heal = mag_manacost(ch, SPELL_HEAL), bolt = mag_manacost(ch, SPELL_LIGHTNING_BOLT);

  cast_rounds(ch, SPELL_LIGHTNING_BOLT);
  TEST_ASSERT_EQUAL_INT(heal * 2 / 3, mag_manacost(ch, SPELL_HEAL));
  TEST_ASSERT_EQUAL_INT(bolt, mag_manacost(ch, SPELL_LIGHTNING_BOLT));
  TEST_ASSERT_EQUAL_INT(100, confluence_damage(ch, SPELL_LIGHTNING_BOLT, 100));
  cast_rounds(ch, SPELL_HEAL);
  TEST_ASSERT_EQUAL_INT(heal, mag_manacost(ch, SPELL_HEAL));
  TEST_ASSERT_EQUAL_INT(135, confluence_damage(ch, SPELL_LIGHTNING_BOLT, 100));
  TEST_ASSERT_EQUAL_INT(100, confluence_damage(ch, SPELL_SMITE, 100));
  end_hybrid_rounds(ch);
  end_hybrid_rounds(ch);
  TEST_ASSERT_EQUAL_INT(135, confluence_damage(ch, SPELL_LIGHTNING_BOLT, 100));
  end_hybrid_rounds(ch);
  TEST_ASSERT_EQUAL_INT(100, confluence_damage(ch, SPELL_LIGHTNING_BOLT, 100));
}

static void test_twincast_needs_one_spell_of_each_kind(void)
{
  struct char_data *ch = new_hybrid(CLASS_THEURGE, 45);

  TEST_ASSERT_EQUAL_INT(1, cast_rounds(ch, SPELL_HEAL));
  run(do_twincast, ch, "");
  TEST_ASSERT_EQUAL_INT(0, cast_rounds(ch, SPELL_HEAL));
  TEST_ASSERT_EQUAL_INT(1, cast_rounds(ch, SPELL_LIGHTNING_BOLT));
  TEST_ASSERT_EQUAL_INT(1, cast_rounds(ch, SPELL_HEAL));

  /* It takes three minutes to get ready again. */
  run(do_twincast, ch, "");
  TEST_ASSERT_EQUAL_INT(1, cast_rounds(ch, SPELL_HEAL));
  GET_LAST_POWER(ch, TIMED_TWINCAST) -= 3 * 60;
  run(do_twincast, ch, "");
  TEST_ASSERT_EQUAL_INT(0, cast_rounds(ch, SPELL_LIGHTNING_BOLT));
  TEST_ASSERT_EQUAL_INT(2, cast_rounds(ch, SPELL_LIGHTNING_BOLT));
}

static void test_two_manaburns_silence_a_monster(void)
{
  struct char_data *ch = new_hybrid(CLASS_THEURGE, 40);
  struct char_data *mob = new_opponent();
  int mana;

  GET_LEVEL(mob) = 45;
  GET_MAX_MANA(mob) = GET_MANA(mob) = 45 * MOB_MANA_PER_LEVEL;
  GET_SAVE(mob, SAVING_WILL) = -100;
  TEST_ASSERT_TRUE(cast_known_spell(ch, mob, NULL, SPELL_MANABURN));
  TEST_ASSERT_EQUAL_INT(90 - 60, GET_MANA(mob));
  TEST_ASSERT_TRUE(hurt(mob) >= 60 && hurt(mob) <= 100);
  TEST_ASSERT_FALSE(out_of_mana(mob));
  TEST_ASSERT_TRUE(cast_known_spell(ch, mob, NULL, SPELL_MANABURN));
  TEST_ASSERT_EQUAL_INT(0, GET_MANA(mob));
  TEST_ASSERT_TRUE(out_of_mana(mob));

  /* A silenced monster casts nothing, and there is nothing left to burn. */
  TEST_ASSERT_EQUAL_INT(0, cast_spell(mob, ch, NULL, SPELL_MAGIC_MISSILE));
  TEST_ASSERT_EQUAL_INT(0, hurt(ch));
  mana = GET_MANA(ch);
  TEST_ASSERT_FALSE(cast_known_spell(ch, mob, NULL, SPELL_MANABURN));
  TEST_ASSERT_EQUAL_INT(mana, GET_MANA(ch));
  end_fight(ch, mob);
}

static void test_unravel_ends_a_sanctuary_that_a_monster_was_made_with(void)
{
  struct char_data *ch = new_hybrid(CLASS_THEURGE, 40);
  struct char_data *mob = new_opponent();

  SET_BIT_AR(GET_INNATE_AFF(mob), AFF_SANCTUARY);
  SET_BIT_AR(AFF_FLAGS(mob), AFF_SANCTUARY);
  GET_SAVE(mob, SAVING_WILL) = -100;
  while (AFF_FLAGGED(mob, AFF_SANCTUARY) && hurt(mob) < 5000)
    mag_damage(40, ch, mob, SPELL_UNRAVEL, SAVING_WILL);
  TEST_ASSERT_FALSE(AFF_FLAGGED(mob, AFF_SANCTUARY));
  end_fight(ch, mob);
}

/* ---- The two paths, the reaver and the gravewarden ---- */

static struct char_data *new_remort(int path, int chclass, int level)
{
  struct char_data *ch = new_fighter(level);

  GET_PATH(ch) = path;
  GET_REMORTS(ch) = 1;
  GET_CLASS(ch) = chclass;
  GET_MAX_MANA(ch) = GET_MANA(ch) = 1000;
  return ch;
}

static struct char_data *new_undead(int level)
{
  struct char_data *mob = new_opponent();

  SET_BIT_AR(MOB_FLAGS(mob), MOB_UNDEAD);
  GET_LEVEL(mob) = level;
  return mob;
}

static void test_the_undead_know_who_yielded_and_who_ascended(void)
{
  struct char_data *plain = new_fighter(20);
  struct char_data *yielded = new_remort(PATH_YIELDED, CLASS_REAVER, 20);
  struct char_data *ascended = new_remort(PATH_ASCENDED, CLASS_GRAVEWARDEN, 20);
  struct char_data *living = new_opponent();
  struct char_data *undead = new_undead(25);

  TEST_ASSERT_EQUAL_INT(0, undead_attitude(living, yielded));
  TEST_ASSERT_EQUAL_INT(0, undead_attitude(living, ascended));
  TEST_ASSERT_EQUAL_INT(0, undead_attitude(undead, plain));
  TEST_ASSERT_EQUAL_INT(-1, undead_attitude(undead, yielded));
  TEST_ASSERT_EQUAL_INT(1, undead_attitude(undead, ascended));
  GET_LEVEL(undead) = 26;
  TEST_ASSERT_EQUAL_INT(0, undead_attitude(undead, ascended));
}

static void test_the_ascended_are_stronger_below_half_health(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_GRAVEWARDEN, 20);
  struct char_data *yielded = new_remort(PATH_YIELDED, CLASS_REAVER, 20);
  struct char_data *mob = new_opponent();

  TEST_ASSERT_EQUAL_INT(100, darklight_damage(ch, mob, 100));
  TEST_ASSERT_EQUAL_INT(100, darklight_damage(mob, ch, 100));
  GET_HIT(ch) = GET_MAX_HIT(ch) / 2 - 1;
  GET_HIT(yielded) = 1;
  TEST_ASSERT_EQUAL_INT(120, darklight_damage(ch, mob, 100));
  TEST_ASSERT_EQUAL_INT(80, darklight_damage(mob, ch, 100));
  TEST_ASSERT_EQUAL_INT(100, darklight_damage(yielded, mob, 100));
  TEST_ASSERT_EQUAL_INT(1, darklight_damage(mob, ch, 1));
  /* Healing scripts pass a negative number. */
  TEST_ASSERT_EQUAL_INT(-50, darklight_damage(mob, ch, -50));
}

static void test_the_yielded_feed_on_their_own_kills(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_REAVER, 20);
  struct char_data *plain = new_fighter(20);
  struct char_data *mob = new_opponent();

  GET_LEVEL(mob) = 15;
  GET_HIT(ch) = GET_HIT(plain) = 1000;
  GET_MANA(ch) = 100;
  darklight_kill(ch, mob);
  TEST_ASSERT_EQUAL_INT(1000 + 6000, GET_HIT(ch));
  TEST_ASSERT_EQUAL_INT(100 + 200, GET_MANA(ch));
  darklight_kill(plain, mob);
  TEST_ASSERT_EQUAL_INT(1000, GET_HIT(plain));

  /* Nothing more than five levels below is worth it. */
  GET_LEVEL(mob) = 14;
  darklight_kill(ch, mob);
  TEST_ASSERT_EQUAL_INT(7000, GET_HIT(ch));

  /* Never past the most. */
  GET_LEVEL(mob) = 20;
  GET_HIT(ch) = GET_MAX_HIT(ch) - 5;
  GET_MANA(ch) = GET_MAX_MANA(ch) - 5;
  darklight_kill(ch, mob);
  TEST_ASSERT_EQUAL_INT(GET_MAX_HIT(ch), GET_HIT(ch));
  TEST_ASSERT_EQUAL_INT(GET_MAX_MANA(ch), GET_MANA(ch));
}

static void test_a_killing_blow_feeds_the_yielded(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_REAVER, 1);
  struct char_data *mob = earthquake_target(GUARD, 10);

  GET_LEVEL(mob) = 1;
  GET_HIT(ch) = 1000;
  TEST_ASSERT_EQUAL_INT(-1, damage(ch, mob, 100, SPELL_FIREBALL));
  TEST_ASSERT_EQUAL_INT(7000, GET_HIT(ch));
}

static void test_bandages_only_keep_the_yielded_from_dying(void)
{
  struct char_data *ch = new_fighter(20);
  struct char_data *yielded = new_remort(PATH_YIELDED, CLASS_REAVER, 20);

  yielded->player.name = "yielded";
  SET_SKILL(ch, SKILL_BANDAGE, 101);
  GET_HIT(yielded) = 100;
  run(do_bandage, ch, "yielded");
  TEST_ASSERT_EQUAL_INT(100, GET_HIT(yielded));

  GET_HIT(yielded) = -5;
  GET_POS(yielded) = POS_INCAP;
  run(do_bandage, ch, "yielded");
  TEST_ASSERT_TRUE(GET_HIT(yielded) >= 0 && GET_HIT(yielded) <= 1);
}

static void test_siphon_heals_part_of_each_blow(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_REAVER, 1);
  struct char_data *mob = new_opponent();

  TEST_ASSERT_EQUAL_INT(10, blood_percent(ch));
  GET_LEVEL(ch) = 25;
  TEST_ASSERT_EQUAL_INT(12, blood_percent(ch));
  GET_LEVEL(ch) = 40;
  TEST_ASSERT_EQUAL_INT(15, blood_percent(ch));

  /* Twice as much below half health or for a blood price, but not both, and three
   * times as much while glutting. */
  GET_HIT(ch) = 100;
  TEST_ASSERT_EQUAL_INT(30, blood_percent(ch));
  ch->char_specials.blood_price = 1;
  TEST_ASSERT_EQUAL_INT(30, blood_percent(ch));
  GET_HIT(ch) = GET_MAX_HIT(ch);
  TEST_ASSERT_EQUAL_INT(30, blood_percent(ch));
  ch->char_specials.glut_rounds = 1;
  TEST_ASSERT_EQUAL_INT(45, blood_percent(ch));
  ch->char_specials.blood_price = ch->char_specials.glut_rounds = 0;

  GET_HIT(ch) = 20000;
  GET_MANA(ch) = 10;
  damage(ch, mob, 100, TYPE_SLASH);
  TEST_ASSERT_EQUAL_INT(20015, GET_HIT(ch));
  TEST_ASSERT_EQUAL_INT(11, GET_MANA(ch));
  /* A spell is not a blow. */
  damage(ch, mob, 100, SPELL_FIREBALL);
  TEST_ASSERT_EQUAL_INT(20015, GET_HIT(ch));
  end_fight(ch, mob);

  GET_CLASS(ch) = CLASS_WARRIOR;
  TEST_ASSERT_EQUAL_INT(0, blood_percent(ch));
}

static void test_glut_heals_past_the_most_health(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_REAVER, 45);
  int i;

  GET_HIT(ch) = GET_MAX_HIT(ch) = 10000;
  draw_blood(ch, 1000);
  TEST_ASSERT_EQUAL_INT(10000, GET_HIT(ch));
  run(do_glut, ch, "");
  TEST_ASSERT_EQUAL_INT(5, ch->char_specials.glut_rounds);
  draw_blood(ch, 1000);
  TEST_ASSERT_EQUAL_INT(10450, GET_HIT(ch));
  for (i = 0; i < 30; i++)
    draw_blood(ch, 1000);
  TEST_ASSERT_EQUAL_INT(12000, GET_HIT(ch));

  /* It ends after five rounds, and has to wait. */
  for (i = 0; i < 5; i++)
    end_darklight_rounds(ch);
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.glut_rounds);
  run(do_glut, ch, "");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.glut_rounds);
}

static void test_a_blood_price_buys_three_rounds(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_REAVER, 8);
  int i;

  run(do_bloodprice, ch, "");
  TEST_ASSERT_EQUAL_INT(0, hurt(ch));
  GET_LEVEL(ch) = 9;
  run(do_bloodprice, ch, "");
  TEST_ASSERT_EQUAL_INT(1500, hurt(ch));
  TEST_ASSERT_EQUAL_INT(25, blood_price_damage(ch, 100));
  /* Once at a time. */
  run(do_bloodprice, ch, "");
  TEST_ASSERT_EQUAL_INT(1500, hurt(ch));
  for (i = 0; i < 3; i++)
    end_darklight_rounds(ch);
  TEST_ASSERT_EQUAL_INT(0, blood_price_damage(ch, 100));

  /* It never kills. */
  GET_HIT(ch) = 1500;
  run(do_bloodprice, ch, "");
  TEST_ASSERT_EQUAL_INT(1500, GET_HIT(ch));
}

static void test_harrow_keeps_part_of_what_it_takes(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_REAVER, 30);
  struct char_data *mob = new_opponent();
  int i, dam;

  GET_HIT(ch) = 20000;
  run(do_harrow, ch, "guard");
  dam = hurt(mob);
  TEST_ASSERT_TRUE(dam >= 33 && dam <= 54);
  TEST_ASSERT_EQUAL_INT(20000 + dam / 2, GET_HIT(ch));
  TEST_ASSERT_EQUAL_INT(985, GET_MANA(ch));

  /* Not again for three rounds. */
  run(do_harrow, ch, "");
  TEST_ASSERT_EQUAL_INT(dam, hurt(mob));
  for (i = 0; i < 3; i++)
    end_darklight_rounds(ch);

  /* All of it from level 40. */
  GET_LEVEL(ch) = 40;
  GET_HIT(ch) = 20000;
  GET_HIT(mob) = GET_MAX_HIT(mob);
  run(do_harrow, ch, "");
  TEST_ASSERT_TRUE(hurt(mob) > 0);
  TEST_ASSERT_EQUAL_INT(20000 + hurt(mob), GET_HIT(ch));
  end_fight(ch, mob);
}

static void test_a_killing_harrow_heals_only_what_was_left(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_REAVER, 40);
  struct char_data *mob = earthquake_target(GUARD, 7);

  GET_POS(mob) = POS_STANDING;
  GET_HIT(ch) = 20000;
  run(do_harrow, ch, "guard");
  TEST_ASSERT_TRUE(DEAD(mob));
  /* Level 0 is too far below for a feed. */
  TEST_ASSERT_EQUAL_INT(20007, GET_HIT(ch));
}

static void test_hallowed_ground_burns_enemies_and_the_undead_more(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_GRAVEWARDEN, 20);
  struct char_data *mob = new_opponent();
  struct char_data *undead = new_undead(20);
  struct char_data *bystander = new_opponent();
  int i;

  set_fighting(ch, mob);
  set_fighting(mob, ch);
  set_fighting(undead, ch);
  burn_on_hallowed_ground();
  TEST_ASSERT_EQUAL_INT(0, hurt(mob));
  run(do_hallow, ch, "");
  TEST_ASSERT_EQUAL_INT(991, GET_MANA(ch));
  burn_on_hallowed_ground();
  TEST_ASSERT_TRUE(hurt(mob) >= 6 && hurt(mob) <= 13);
  TEST_ASSERT_TRUE(hurt(undead) >= 9 && hurt(undead) <= 19);
  TEST_ASSERT_EQUAL_INT(0, hurt(bystander));

  /* Only where it was hallowed, and for ten rounds. */
  GET_HIT(mob) = GET_MAX_HIT(mob);
  ch->char_specials.hallow_room = 3002;
  burn_on_hallowed_ground();
  TEST_ASSERT_EQUAL_INT(0, hurt(mob));
  ch->char_specials.hallow_room = 3001;
  for (i = 0; i < 10; i++)
    end_darklight_rounds(ch);
  burn_on_hallowed_ground();
  TEST_ASSERT_EQUAL_INT(0, hurt(mob));
  end_fight(undead, mob);
  end_fight(ch, mob);
}

static void test_final_rest_ends_lesser_undead(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_GRAVEWARDEN, 45);
  struct char_data *lesser = new_undead(35);
  struct char_data *equal = new_undead(36);
  struct char_data *living = new_opponent();

  GET_LEVEL(living) = 10;
  set_fighting(lesser, ch);
  set_fighting(equal, ch);
  set_fighting(living, ch);
  run(do_hallow, ch, "");
  burn_on_hallowed_ground();
  TEST_ASSERT_TRUE(DEAD(lesser));
  TEST_ASSERT_TRUE(hurt(equal) > 0 && hurt(equal) < 50);
  TEST_ASSERT_TRUE(hurt(living) > 0 && hurt(living) < 50);
  end_fight(equal, living);
  end_fight(ch, living);
}

static void test_last_rites_heal_the_group_in_the_room(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_GRAVEWARDEN, 12);
  struct char_data *friend = new_fighter(12);
  struct char_data *away = new_fighter(12);
  struct char_data *mob = new_opponent();

  GET_LEVEL(mob) = 12;
  GET_HIT(ch) = GET_HIT(friend) = GET_HIT(away) = 1000;
  join_group(friend, create_group(ch));
  join_group(away, GROUP(ch));
  char_from_room(away);
  char_to_room(away, HALL);
  darklight_kill(friend, mob);
  TEST_ASSERT_EQUAL_INT(1000, GET_HIT(friend));

  run(do_hallow, ch, "");
  darklight_kill(friend, mob);
  TEST_ASSERT_EQUAL_INT(1000 + 4500, GET_HIT(friend));
  TEST_ASSERT_EQUAL_INT(1000 + 4500, GET_HIT(ch));
  TEST_ASSERT_EQUAL_INT(1000, GET_HIT(away));

  GET_LEVEL(ch) = 35;
  darklight_kill(friend, mob);
  TEST_ASSERT_EQUAL_INT(5500, GET_HIT(friend));
  GET_LEVEL(mob) = 30;
  darklight_kill(friend, mob);
  TEST_ASSERT_EQUAL_INT(5500 + 6000, GET_HIT(friend));
}

static void test_a_sanctum_shelters_the_group(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_GRAVEWARDEN, 39);
  struct char_data *friend = new_fighter(39);
  struct char_data *mob = new_opponent();

  run(do_hallow, ch, "");
  join_group(friend, create_group(ch));
  damage(mob, friend, 100, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(100, hurt(friend));
  GET_LEVEL(ch) = 40;
  GET_HIT(friend) = GET_MAX_HIT(friend);
  damage(mob, friend, 100, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(80, hurt(friend));

  /* Nothing on top of a sanctuary. */
  GET_HIT(friend) = GET_MAX_HIT(friend);
  ch->char_specials.hallow_rounds = 0;
  SET_BIT_AR(AFF_FLAGS(friend), AFF_SANCTUARY);
  damage(mob, friend, 100, TYPE_HIT);
  {
    int alone = hurt(friend);

    GET_HIT(friend) = GET_MAX_HIT(friend);
    ch->char_specials.hallow_rounds = 5;
    damage(mob, friend, 100, TYPE_HIT);
    TEST_ASSERT_EQUAL_INT(alone, hurt(friend));
  }
  end_fight(friend, mob);
}

static void test_a_vigil_draws_the_groups_enemies(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_GRAVEWARDEN, 25);
  struct char_data *friend = new_fighter(25);
  struct char_data *mob = new_opponent();
  struct char_data *other = new_opponent();

  /* No use, and no wait, without an enemy. */
  run(do_vigil, ch, "");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.vigil_rounds);

  join_group(friend, create_group(ch));
  set_fighting(mob, friend);
  set_fighting(friend, mob);
  run(do_vigil, ch, "");
  TEST_ASSERT_EQUAL_INT(5, ch->char_specials.vigil_rounds);
  TEST_ASSERT_EQUAL_PTR(ch, FIGHTING(mob));
  TEST_ASSERT_NULL(FIGHTING(other));
  damage(mob, ch, 100, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(75, hurt(ch));
  end_darklight(ch);
  run(do_vigil, ch, "");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.vigil_rounds);
  end_fight(ch, mob);
  end_fight(friend, other);
}

/* ---- The nightblade and the inquisitor ---- */

static struct char_data *marked_opponent(struct char_data *ch, int level)
{
  struct char_data *mob = new_opponent();

  GET_LEVEL(mob) = level;
  mob->script_id = 7000 + level;
  ch->char_specials.mark = mob->script_id;
  return mob;
}

static void test_a_shadowstep_stabs_in_the_middle_of_a_fight(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_NIGHTBLADE, 20);
  struct char_data *mob = new_opponent();
  int i;

  arm(ch, TYPE_PIERCE, CRIT_20_X2);
  GET_HITROLL(ch) = 100;
  GET_POS(mob) = POS_SLEEPING;  /* Always hit. */
  run(do_shadowstep, ch, "guard");
  TEST_ASSERT_EQUAL_INT(0, hurt(mob));
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(ch));

  set_fighting(ch, mob);
  run(do_shadowstep, ch, "");
  TEST_ASSERT_TRUE(hurt(mob) >= 20);
  TEST_ASSERT_EQUAL_INT(991, GET_MANA(ch));
  /* Every four rounds. */
  for (i = 0; i < 3; i++)
    end_darklight_rounds(ch);
  run(do_shadowstep, ch, "");
  TEST_ASSERT_EQUAL_INT(991, GET_MANA(ch));
  end_darklight_rounds(ch);
  run(do_shadowstep, ch, "");
  TEST_ASSERT_EQUAL_INT(982, GET_MANA(ch));

  GET_LEVEL(ch) = 40;
  ch->char_specials.shadowstep_wait = 0;
  run(do_shadowstep, ch, "");
  TEST_ASSERT_EQUAL_INT(3, ch->char_specials.shadowstep_wait);
  end_fight(ch, mob);
  unequip_char(ch, WEAR_WIELD);
}

static void test_a_shadowstep_needs_a_piercing_weapon(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_NIGHTBLADE, 20);
  struct char_data *mob = new_opponent();

  arm(ch, TYPE_SLASH, CRIT_20_X2);
  set_fighting(ch, mob);
  run(do_shadowstep, ch, "");
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(ch));
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.shadowstep_wait);
  end_fight(ch, mob);
  unequip_char(ch, WEAR_WIELD);
}

static void test_a_shroud_hides_from_a_quarter_of_the_blows(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_NIGHTBLADE, 15);
  int i, hidden = 0;

  TEST_ASSERT_FALSE(shroud_hides(ch));
  run(do_shroud, ch, "");
  TEST_ASSERT_EQUAL_INT(985, GET_MANA(ch));
  for (i = 0; i < 4000; i++)
    hidden += shroud_hides(ch);
  TEST_ASSERT_INT_WITHIN(150, 1000, hidden);
  for (i = 0; i < 3; i++)
    end_darklight_rounds(ch);
  TEST_ASSERT_FALSE(shroud_hides(ch));
  /* Once every two minutes. */
  run(do_shroud, ch, "");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.shroud_rounds);
}

static void test_an_eclipse_blinds_enemies_and_readies_every_shadowstep(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_NIGHTBLADE, 45);
  struct char_data *mob = new_opponent();
  int i;

  arm(ch, TYPE_PIERCE, CRIT_20_X2);
  set_fighting(ch, mob);
  ch->char_specials.shadowstep_wait = 3;
  TEST_ASSERT_EQUAL_INT(0, eclipse_penalty(mob, ch));
  run(do_eclipse, ch, "");
  TEST_ASSERT_EQUAL_INT(970, GET_MANA(ch));
  TEST_ASSERT_EQUAL_INT(4, eclipse_penalty(mob, ch));
  TEST_ASSERT_EQUAL_INT(0, eclipse_penalty(ch, mob));
  run(do_shadowstep, ch, "");
  run(do_shadowstep, ch, "");
  TEST_ASSERT_EQUAL_INT(970 - 2 * 14, GET_MANA(ch));

  /* Only in that room, and for four rounds. */
  ch->char_specials.eclipse_room = 3002;
  TEST_ASSERT_EQUAL_INT(0, eclipse_penalty(mob, ch));
  ch->char_specials.eclipse_room = 3001;
  for (i = 0; i < 4; i++)
    end_darklight_rounds(ch);
  TEST_ASSERT_EQUAL_INT(0, eclipse_penalty(mob, ch));
  end_fight(ch, mob);
  unequip_char(ch, WEAR_WIELD);
}

static void test_the_umbral_edge_and_the_mark_add_to_blows(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_NIGHTBLADE, 24);
  struct char_data *mob = new_opponent();
  int i, dam;

  TEST_ASSERT_EQUAL_INT(0, hunter_blow_damage(ch, mob));
  GET_LEVEL(ch) = 25;
  for (i = 0; i < 100; i++) {
    dam = hunter_blow_damage(ch, mob);
    TEST_ASSERT_TRUE(dam >= 1 && dam <= 6);
  }

  ch = new_remort(PATH_ASCENDED, CLASS_INQUISITOR, 39);
  TEST_ASSERT_EQUAL_INT(0, hunter_blow_damage(ch, mob));
  mob = marked_opponent(ch, 30);
  for (i = 0; i < 100; i++) {
    dam = hunter_blow_damage(ch, mob);
    TEST_ASSERT_TRUE(dam >= 1 + 3 && dam <= 6 + 3);
  }
  GET_LEVEL(ch) = 40;
  for (i = 0; i < 100; i++) {
    dam = hunter_blow_damage(ch, mob);
    TEST_ASSERT_TRUE(dam >= 2 + 4 && dam <= 12 + 4);
  }
}

static void test_a_mark_starts_a_fight_and_ends_hiding(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_INQUISITOR, 10);
  struct char_data *mob = new_opponent(), *other = new_opponent();

  mob->script_id = 7001;
  other->script_id = 7002;
  SET_BIT_AR(AFF_FLAGS(mob), AFF_HIDE);
  SET_BIT_AR(AFF_FLAGS(ch), AFF_SENSE_LIFE);
  TEST_ASSERT_FALSE(is_marked(mob));
  ch->char_specials.mark = other->script_id;
  TEST_ASSERT_TRUE(is_marked(other));
  /* The guard at the front of the room is the last one made. */
  run(do_mark, ch, "2.guard");
  TEST_ASSERT_EQUAL_INT(7001, ch->char_specials.mark);
  TEST_ASSERT_FALSE(is_marked(other));
  TEST_ASSERT_FALSE(AFF_FLAGGED(mob, AFF_HIDE));
  TEST_ASSERT_EQUAL_INT(993, GET_MANA(ch));
  TEST_ASSERT_TRUE(FIGHTING(ch) == mob);
  end_fight(ch, mob);
}

static void test_reveal_shows_what_hides(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_INQUISITOR, 10);
  struct char_data *mob = new_opponent();

  SET_BIT_AR(AFF_FLAGS(mob), AFF_HIDE);
  SET_BIT_AR(AFF_FLAGS(mob), AFF_INVISIBLE);
  run(do_reveal, ch, "");
  TEST_ASSERT_FALSE(AFF_FLAGGED(mob, AFF_HIDE));
  TEST_ASSERT_FALSE(AFF_FLAGGED(mob, AFF_INVISIBLE));
  TEST_ASSERT_EQUAL_INT(990, GET_MANA(ch));
}

static void test_a_censure_stops_spells_for_two_rounds(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_INQUISITOR, 22);
  struct char_data *mob = new_opponent();

  /* Only for the one with the mark. */
  set_fighting(ch, mob);
  run(do_censure, ch, "");
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(ch));
  end_fight(ch, mob);
  mob = marked_opponent(ch, 20);
  GET_SAVE(mob, SAVING_WILL) = -100;
  while (!mob->char_specials.censured) {
    ch->char_specials.censure_wait = 0;
    run(do_censure, ch, "");
  }
  TEST_ASSERT_EQUAL_INT(4, ch->char_specials.censure_wait);
  TEST_ASSERT_TRUE(censure_stops(mob));
  TEST_ASSERT_EQUAL_INT(0, cast_spell(mob, ch, NULL, SPELL_MAGIC_MISSILE));
  TEST_ASSERT_EQUAL_INT(0, hurt(ch));
  end_darklight_rounds(mob);
  TEST_ASSERT_TRUE(censure_stops(mob));
  end_darklight_rounds(mob);
  TEST_ASSERT_FALSE(censure_stops(mob));
  end_fight(ch, mob);
}

static void test_a_verdict_waits_for_a_weak_marked_enemy(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_INQUISITOR, 32);
  struct char_data *mob = marked_opponent(ch, 30);
  int before;

  arm(ch, TYPE_PIERCE, CRIT_20_X2);
  GET_POS(mob) = POS_SLEEPING;
  GET_HIT(mob) = GET_MAX_HIT(mob) / 4;
  run(do_verdict, ch, "");
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(ch));
  before = --GET_HIT(mob);
  run(do_verdict, ch, "");
  TEST_ASSERT_EQUAL_INT(985, GET_MANA(ch));
  /* Ten, twice for a sleeper, five times, and the mark. */
  TEST_ASSERT_TRUE(before - GET_HIT(mob) >= 100 + 1 + 3 && before - GET_HIT(mob) <= 100 + 6 + 3);
  run(do_verdict, ch, "");
  TEST_ASSERT_EQUAL_INT(985, GET_MANA(ch));
  TEST_ASSERT_EQUAL_INT(3, ch->char_specials.verdict_wait);
  end_fight(ch, mob);
  unequip_char(ch, WEAR_WIELD);
}

static void test_the_death_of_the_marked_gives_solace(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_INQUISITOR, 20);
  struct char_data *friend = new_fighter(20);
  struct char_data *mob = marked_opponent(ch, 15);

  /* Whoever in the room kills it. */
  GET_HIT(ch) = 1000;
  darklight_kill(friend, mob);
  TEST_ASSERT_EQUAL_INT(1000 + GET_MAX_HIT(ch) / 10, GET_HIT(ch));
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.mark);
  /* Once, and not for a mark that was never there. */
  darklight_kill(ch, mob);
  TEST_ASSERT_EQUAL_INT(1000 + GET_MAX_HIT(ch) / 10, GET_HIT(ch));

  /* Nothing for an enemy far below. */
  GET_HIT(ch) = 1000;
  ch->char_specials.mark = mob->script_id;
  GET_LEVEL(mob) = 14;
  darklight_kill(ch, mob);
  TEST_ASSERT_EQUAL_INT(1000, GET_HIT(ch));
}

static void test_a_relentless_mark_moves_on_with_a_free_attack(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_INQUISITOR, 45);
  struct char_data *bystander = new_opponent();
  struct char_data *next = new_opponent();
  struct char_data *mob = marked_opponent(ch, 45);

  arm(ch, TYPE_PIERCE, CRIT_20_X2);
  bystander->script_id = 7002;
  next->script_id = 7001;
  GET_POS(next) = POS_SLEEPING;  /* Always hit. */
  next->char_specials.fighting = ch;
  darklight_kill(ch, mob);
  TEST_ASSERT_EQUAL_INT(7001, ch->char_specials.mark);
  TEST_ASSERT_EQUAL_INT(0, hurt(next));
  relentless_strikes();
  TEST_ASSERT_TRUE(hurt(next) > 0);
  TEST_ASSERT_EQUAL_INT(0, hurt(bystander));
  /* One attack. */
  GET_HIT(next) = GET_MAX_HIT(next);
  relentless_strikes();
  TEST_ASSERT_EQUAL_INT(0, hurt(next));
  next->char_specials.fighting = NULL;
  end_fight(ch, bystander);
  unequip_char(ch, WEAR_WIELD);
}

static void test_the_end_of_a_life_ends_what_hunters_do(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_INQUISITOR, 45);

  ch->char_specials.mark = 7001;
  ch->char_specials.relentless = TRUE;
  ch->char_specials.censured = ch->char_specials.shroud_rounds = ch->char_specials.eclipse_rounds = 2;
  end_darklight(ch);
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.mark);
  TEST_ASSERT_FALSE(ch->char_specials.relentless);
  TEST_ASSERT_FALSE(censure_stops(ch));
  TEST_ASSERT_FALSE(shroud_hides(ch));
}

/* ---- The warlock and the dawncaller ---- */

static struct char_data *new_caster(int path, int chclass, int level)
{
  struct char_data *ch = new_remort(path, chclass, level);

  mag_assign_spells();
  spell_info[SPELL_DARKFIRE].min_level[CLASS_WARLOCK] = 1;
  spell_info[SPELL_SUNLANCE].min_level[CLASS_DAWNCALLER] = 1;
  spell_info[SPELL_FIRST_LIGHT].min_level[CLASS_DAWNCALLER] = 1;
  SET_SKILL(ch, SPELL_DARKFIRE, 100);
  SET_SKILL(ch, SPELL_SUNLANCE, 100);
  SET_SKILL(ch, SPELL_FIRST_LIGHT, 100);
  return ch;
}

static void test_the_casters_spells_grow_with_the_level(void)
{
  struct char_data *ch = new_caster(PATH_YIELDED, CLASS_WARLOCK, 20);
  struct char_data *mob = new_opponent(), *undead = new_undead(20);
  int i, dam;

  for (i = 0; i < 100; i++) {
    GET_HIT(mob) = GET_MAX_HIT(mob);
    dam = mag_damage(20, ch, mob, SPELL_DARKFIRE, SAVING_NONE);
    TEST_ASSERT_TRUE(dam >= 7 + 10 && dam <= 42 + 10);
  }
  end_fight(ch, mob);
  TEST_ASSERT_EQUAL_INT(10, mag_manacost(ch, SPELL_DARKFIRE));
  GET_LEVEL(ch) = 50;
  TEST_ASSERT_EQUAL_INT(20 * 100 / 150, mag_manacost(ch, SPELL_DARKFIRE));

  ch = new_caster(PATH_ASCENDED, CLASS_DAWNCALLER, 20);
  TEST_ASSERT_EQUAL_INT(15, mag_manacost(ch, SPELL_SUNLANCE));
  TEST_ASSERT_EQUAL_INT(20, mag_manacost(ch, SPELL_FIRST_LIGHT));
  for (i = 0; i < 100; i++) {
    GET_HIT(mob) = GET_HIT(undead) = 30000;
    dam = mag_damage(20, ch, mob, SPELL_SUNLANCE, SAVING_NONE);
    TEST_ASSERT_TRUE(dam >= 7 + 10 && dam <= 42 + 10);
    dam = mag_damage(20, ch, undead, SPELL_SUNLANCE, SAVING_NONE);
    TEST_ASSERT_TRUE(dam >= 17 * 3 / 2 && dam <= 52 * 3 / 2);
  }
  /* A first light does not get cheaper. */
  GET_LEVEL(ch) = 50;
  TEST_ASSERT_EQUAL_INT(38, mag_manacost(ch, SPELL_FIRST_LIGHT));
  end_fight(ch, mob);
  end_fight(ch, undead);
}

static void test_darkfire_burns_as_what_is_resisted_less(void)
{
  struct char_data *mob = new_opponent();

  TEST_ASSERT_EQUAL_INT(DAMAGE_FIRE, darkfire_damage_type(mob));
  resisted_type = DAMAGE_FIRE;
  TEST_ASSERT_EQUAL_INT(DAMAGE_DEATH, darkfire_damage_type(mob));
  resisted_type = DAMAGE_DEATH;
  TEST_ASSERT_EQUAL_INT(DAMAGE_FIRE, darkfire_damage_type(mob));
  resisted_type = DAMAGE_NONE;
}

static void test_a_bargain_pays_for_spells_in_blood(void)
{
  struct char_data *ch = new_caster(PATH_YIELDED, CLASS_WARLOCK, 7);
  struct char_data *mob = new_opponent();

  /* Darkfire costs 6 at levels 7 and 8. */
  GET_MANA(ch) = 1;
  TEST_ASSERT_FALSE(cast_known_spell(ch, mob, NULL, SPELL_DARKFIRE));
  GET_LEVEL(ch) = 8;
  TEST_ASSERT_TRUE(cast_known_spell(ch, mob, NULL, SPELL_DARKFIRE));
  TEST_ASSERT_EQUAL_INT(0, GET_MANA(ch));
  TEST_ASSERT_EQUAL_INT(3, hurt(ch));
  /* Mana first, if there is enough. */
  GET_MANA(ch) = 7;
  TEST_ASSERT_TRUE(cast_known_spell(ch, mob, NULL, SPELL_DARKFIRE));
  TEST_ASSERT_EQUAL_INT(1, GET_MANA(ch));
  TEST_ASSERT_EQUAL_INT(3, hurt(ch));
  /* It never takes the last hit point. */
  GET_MANA(ch) = 0;
  GET_HIT(ch) = 3;
  TEST_ASSERT_FALSE(cast_known_spell(ch, mob, NULL, SPELL_DARKFIRE));
  TEST_ASSERT_EQUAL_INT(3, GET_HIT(ch));
  GET_HIT(ch) = 4;
  TEST_ASSERT_TRUE(cast_known_spell(ch, mob, NULL, SPELL_DARKFIRE));
  TEST_ASSERT_EQUAL_INT(1, GET_HIT(ch));
  end_fight(ch, mob);
}

static void test_a_pact_is_sworn_once(void)
{
  struct char_data *ch = new_caster(PATH_YIELDED, CLASS_WARLOCK, 19);

  run(do_pact, ch, "ruin forever");
  TEST_ASSERT_EQUAL_INT(PACT_NONE, GET_PACT(ch));
  GET_LEVEL(ch) = 20;
  run(do_pact, ch, "");
  run(do_pact, ch, "ruin");
  run(do_pact, ch, "nonsense forever");
  TEST_ASSERT_EQUAL_INT(PACT_NONE, GET_PACT(ch));
  run(do_pact, ch, "ruin forever");
  TEST_ASSERT_EQUAL_INT(PACT_RUIN, GET_PACT(ch));
  run(do_pact, ch, "hunger forever");
  TEST_ASSERT_EQUAL_INT(PACT_RUIN, GET_PACT(ch));
}

static void test_what_each_pact_does_to_darkfire(void)
{
  struct char_data *ch = new_caster(PATH_YIELDED, CLASS_WARLOCK, 20);
  struct char_data *mob = new_opponent();
  int i, dam, doubled = 0, slowed = 0;

  /* Hunger, and the deeper darkfire of level 30 on top. */
  GET_PACT(ch) = PACT_HUNGER;
  GET_HIT(ch) = 1000;
  dam = mag_damage(20, ch, mob, SPELL_DARKFIRE, SAVING_NONE);
  TEST_ASSERT_EQUAL_INT(1000 + dam * 15 / 100, GET_HIT(ch));
  GET_LEVEL(ch) = 30;
  GET_HIT(ch) = 1000;
  dam = mag_damage(30, ch, mob, SPELL_DARKFIRE, SAVING_NONE);
  TEST_ASSERT_EQUAL_INT(1000 + dam * 30 / 100, GET_HIT(ch));

  GET_PACT(ch) = PACT_CHAINS;
  for (i = 0; i < 1000; i++) {
    GET_HIT(mob) = GET_MAX_HIT(mob);
    mob->char_specials.slowed = 0;
    mag_damage(30, ch, mob, SPELL_DARKFIRE, SAVING_NONE);
    slowed += mob->char_specials.slowed > 0;
  }
  TEST_ASSERT_INT_WITHIN(70, 330, slowed);

  /* Ruin doubles the limit too. Nothing but a doubled one is above 100. */
  GET_PACT(ch) = PACT_RUIN;
  GET_LEVEL(ch) = 50;
  for (i = 0; i < 1000; i++) {
    GET_HIT(mob) = GET_MAX_HIT(mob);
    dam = mag_damage(50, ch, mob, SPELL_DARKFIRE, SAVING_NONE);
    TEST_ASSERT_TRUE(dam <= 200);
    doubled += dam > 100;
  }
  TEST_ASSERT_INT_WITHIN(60, 200, doubled);
  end_fight(ch, mob);
}

static void test_a_debt_collects_a_quarter_of_the_damage(void)
{
  struct char_data *ch = new_caster(PATH_YIELDED, CLASS_WARLOCK, 35);
  struct char_data *friend = new_fighter(35);
  struct char_data *mob = new_opponent();
  int i, before;

  ch->script_id = 7001;
  run(do_debt, ch, "guard");
  TEST_ASSERT_EQUAL_INT(980, GET_MANA(ch));
  TEST_ASSERT_TRUE(FIGHTING(ch) == mob);
  /* Anyone's blows count, and the limit for spells does not. */
  for (i = 0; i < 10; i++)
    damage(friend, mob, 100, TYPE_HIT);
  before = hurt(mob);
  TEST_ASSERT_EQUAL_INT(1000, before);
  SET_BIT_AR(AFF_FLAGS(mob), AFF_SANCTUARY);
  for (i = 0; i < 4; i++)
    collect_debts();
  TEST_ASSERT_EQUAL_INT(before, hurt(mob));
  collect_debts();
  TEST_ASSERT_EQUAL_INT(before + 250, hurt(mob));
  collect_debts();
  TEST_ASSERT_EQUAL_INT(before + 250, hurt(mob));
  /* Once every ten rounds. */
  run(do_debt, ch, "");
  TEST_ASSERT_EQUAL_INT(980, GET_MANA(ch));
  for (i = 0; i < 10; i++)
    end_darklight_rounds(ch);
  run(do_debt, ch, "");
  TEST_ASSERT_EQUAL_INT(960, GET_MANA(ch));
  end_fight(ch, mob);
  if (FIGHTING(friend))
    stop_fighting(friend);
}

static void test_a_last_bargain_is_free_and_costs_half(void)
{
  struct char_data *ch = new_caster(PATH_YIELDED, CLASS_WARLOCK, 47);
  struct char_data *mob = new_opponent();

  GET_PACT(ch) = PACT_RUIN;  /* Which must not double it again. */
  run(do_lastbargain, ch, "");
  TEST_ASSERT_EQUAL_INT(0, hurt(ch));
  TEST_ASSERT_TRUE(cast_known_spell(ch, mob, NULL, SPELL_DARKFIRE));
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(ch));
  TEST_ASSERT_EQUAL_INT(GET_MAX_HIT(ch) / 2, GET_HIT(ch));
  TEST_ASSERT_TRUE(hurt(mob) > 100 && hurt(mob) <= 200);
  GET_PACT(ch) = PACT_NONE;
  TEST_ASSERT_TRUE(cast_known_spell(ch, mob, NULL, SPELL_DARKFIRE));
  TEST_ASSERT_TRUE(GET_MANA(ch) < 1000);
  /* Once every half hour. */
  run(do_lastbargain, ch, "");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.last_bargain);
  end_fight(ch, mob);
}

static void test_first_light_heals_one_and_the_group_a_little(void)
{
  struct char_data *ch = new_caster(PATH_ASCENDED, CLASS_DAWNCALLER, 19);
  struct char_data *friend = new_fighter(20), *other = new_fighter(20), *stranger = new_fighter(20);

  join_group(friend, create_group(ch));
  join_group(other, GROUP(ch));
  GET_HIT(ch) = GET_HIT(friend) = GET_HIT(other) = GET_HIT(stranger) = 1000;
  TEST_ASSERT_TRUE(cast_known_spell(ch, friend, NULL, SPELL_FIRST_LIGHT));
  TEST_ASSERT_TRUE(GET_HIT(friend) >= 1040 && GET_HIT(friend) <= 1054);
  TEST_ASSERT_TRUE(GET_HIT(other) >= 1010 && GET_HIT(other) <= 1013);
  TEST_ASSERT_EQUAL_INT(GET_HIT(other), GET_HIT(ch));
  TEST_ASSERT_EQUAL_INT(1000, GET_HIT(stranger));
  leave_group(other);
  leave_group(friend);
  leave_group(ch);
}

static void test_every_fifth_spell_brings_the_dawn(void)
{
  struct char_data *ch = new_caster(PATH_ASCENDED, CLASS_DAWNCALLER, 20);
  struct char_data *mob = new_opponent(), *second = new_opponent(), *bystander = new_opponent();
  int i, before;

  /* A friendly spell outside a fight does not count. */
  TEST_ASSERT_TRUE(cast_known_spell(ch, ch, NULL, SPELL_FIRST_LIGHT));
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.dawn);
  set_fighting(ch, mob);
  set_fighting(mob, ch);
  set_fighting(second, ch);
  GET_MANA(ch) = 1000;
  for (i = 0; i < 4; i++)
    TEST_ASSERT_TRUE(cast_known_spell(ch, ch, NULL, SPELL_FIRST_LIGHT));
  TEST_ASSERT_EQUAL_INT(920, GET_MANA(ch));
  TEST_ASSERT_EQUAL_INT(0, hurt(second));
  GET_HIT(ch) = 1000;
  TEST_ASSERT_TRUE(cast_known_spell(ch, mob, NULL, SPELL_SUNLANCE));
  TEST_ASSERT_EQUAL_INT(920, GET_MANA(ch));
  TEST_ASSERT_EQUAL_INT(1000 + GET_MAX_HIT(ch) / 10, GET_HIT(ch));
  before = hurt(second);
  TEST_ASSERT_TRUE(before >= 6 && before <= 36);
  TEST_ASSERT_TRUE(hurt(mob) >= 17 + 6);
  TEST_ASSERT_EQUAL_INT(0, hurt(bystander));
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.dawn);
  stop_fighting(second);
  end_fight(ch, mob);
}

static void test_high_noon_blinds_enemies_and_heals_friends(void)
{
  struct char_data *ch = new_caster(PATH_ASCENDED, CLASS_DAWNCALLER, 35);
  struct char_data *friend = new_fighter(20);
  struct char_data *mob = new_opponent();
  int i;

  join_group(friend, create_group(ch));
  TEST_ASSERT_EQUAL_INT(0, noon_penalty(mob, friend));
  run(do_noon, ch, "");
  TEST_ASSERT_EQUAL_INT(970, GET_MANA(ch));
  TEST_ASSERT_EQUAL_INT(2, noon_penalty(mob, ch));
  TEST_ASSERT_EQUAL_INT(2, noon_penalty(mob, friend));
  TEST_ASSERT_EQUAL_INT(0, noon_penalty(ch, mob));
  GET_HIT(friend) = 1000;
  for (i = 0; i < 5; i++) {
    shine_at_noon();
    end_darklight_rounds(ch);
  }
  TEST_ASSERT_EQUAL_INT(1000 + 3 * (GET_MAX_HIT(friend) / 20), GET_HIT(friend));
  TEST_ASSERT_EQUAL_INT(0, noon_penalty(mob, ch));
  run(do_noon, ch, "");
  TEST_ASSERT_EQUAL_INT(970, GET_MANA(ch));
  leave_group(friend);
  leave_group(ch);
}

static void test_morning_brings_back_a_friend_and_what_they_lost(void)
{
  struct char_data *ch = new_caster(PATH_ASCENDED, CLASS_DAWNCALLER, 47);
  struct char_data *friend = new_fighter(20);

  GET_PC_NAME(ch) = strdup("Aurora");
  GET_PC_NAME(friend) = strdup("Bram");
  GET_IDNUM(ch) = 901;
  GET_IDNUM(friend) = 902;
  GET_EXP(friend) = 5000;

  /* Nobody has died. */
  run(do_morning, ch, "bram");
  run(do_morning, friend, "");
  TEST_ASSERT_EQUAL_INT(0, GET_LAST_POWER(ch, TIMED_MORNING));

  remember_death(friend, 5000);
  char_from_room(friend);
  char_to_room(friend, IN_ROOM(ch) == CELL ? HALL : CELL);
  GET_HIT(friend) = 1;
  /* Not without being called. */
  run(do_morning, friend, "");
  TEST_ASSERT_TRUE(IN_ROOM(friend) != IN_ROOM(ch));
  run(do_morning, ch, "bram");
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(ch));
  TEST_ASSERT_TRUE(IN_ROOM(friend) != IN_ROOM(ch));
  run(do_morning, friend, "");
  TEST_ASSERT_TRUE(IN_ROOM(friend) == IN_ROOM(ch));
  TEST_ASSERT_EQUAL_INT(10000, GET_EXP(friend));
  TEST_ASSERT_EQUAL_INT(GET_MAX_HIT(friend) / 2, GET_HIT(friend));
  TEST_ASSERT_EQUAL_INT(950, GET_MANA(ch));
  TEST_ASSERT_TRUE(GET_LAST_POWER(ch, TIMED_MORNING) > 0);
  /* Once for each death. */
  run(do_morning, friend, "");
  TEST_ASSERT_EQUAL_INT(10000, GET_EXP(friend));
}

static void test_the_end_of_a_life_ends_what_casters_do(void)
{
  struct char_data *ch = new_caster(PATH_ASCENDED, CLASS_DAWNCALLER, 47);

  ch->char_specials.dawn = ch->char_specials.noon_rounds = ch->char_specials.debt_rounds = 2;
  ch->char_specials.last_bargain = 1;
  end_darklight(ch);
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.dawn);
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.noon_rounds);
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.debt_rounds);
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.last_bargain);
}

/* ---- The monk and the psion ---- */

static void test_the_balance_has_half_of_each_path(void)
{
  static const int paths[] = { PATH_YIELDED, PATH_ASCENDED };
  struct char_data *ch, *mob = new_undead(20), *above = new_undead(21);
  int i;

  for (i = 0; i < 2; i++) {
    ch = new_remort(paths[i], CLASS_MONK, 20);
    GET_HIT(ch) = 1000;
    GET_MANA(ch) = 100;
    TEST_ASSERT_EQUAL_INT(110, darklight_damage(ch, mob, 100));
    TEST_ASSERT_EQUAL_INT(90, darklight_damage(mob, ch, 100));
    darklight_kill(ch, mob);
    TEST_ASSERT_EQUAL_INT(1000 + GET_MAX_HIT(ch) / 10, GET_HIT(ch));
    TEST_ASSERT_EQUAL_INT(200, GET_MANA(ch));
    GET_HIT(ch) = GET_MAX_HIT(ch) / 2;
    TEST_ASSERT_EQUAL_INT(100, darklight_damage(ch, mob, 100));
  }
  /* Half of the price of their own path. */
  TEST_ASSERT_EQUAL_INT(1, undead_attitude(mob, ch));
  TEST_ASSERT_EQUAL_INT(0, undead_attitude(above, ch));
  TEST_ASSERT_EQUAL_INT(100, yielded_gain(ch, 100));
  ch = new_remort(PATH_YIELDED, CLASS_PSION, 20);
  TEST_ASSERT_EQUAL_INT(-1, undead_attitude(mob, ch));
  TEST_ASSERT_EQUAL_INT(90, yielded_gain(ch, 100));
  GET_CLASS(ch) = CLASS_WARLOCK;
  TEST_ASSERT_EQUAL_INT(50, yielded_gain(ch, 100));
}

static void test_the_open_hand_grows(void)
{
  static const int levels[] = { 1, 9, 10, 18, 25, 33, 40, 50 };
  static const int dice[][2] = { { 1, 6 }, { 1, 6 }, { 1, 8 }, { 1, 10 }, { 2, 6 }, { 2, 7 }, { 2, 8 }, { 2, 8 } };
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_MONK, 1);
  int i, num, size;

  for (i = 0; i < 8; i++) {
    GET_LEVEL(ch) = levels[i];
    damage_dice(ch, &num, &size);
    TEST_ASSERT_EQUAL_INT(dice[i][0], num);
    TEST_ASSERT_EQUAL_INT(dice[i][1], size);
  }
  /* The better of Strength and Dexterity. */
  ch->aff_abils.str = 10;
  ch->aff_abils.dex = 18;
  TEST_ASSERT_EQUAL_INT(str_app[18].todam, damage_bonus(ch));
  ch->aff_abils.str = 20;
  TEST_ASSERT_EQUAL_INT(str_app[20].todam, damage_bonus(ch));
  GET_CLASS(ch) = CLASS_REAVER;
  ch->aff_abils.str = 10;
  TEST_ASSERT_EQUAL_INT(str_app[10].todam, damage_bonus(ch));
  damage_dice(ch, &num, &size);
  TEST_ASSERT_EQUAL_INT(3, size);
}

static void test_the_two_palms(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_MONK, 4);
  struct char_data *mob = new_opponent();
  int base = attack_bonus(mob);

  run(do_palm, ch, "dark guard");
  TEST_ASSERT_EQUAL_INT(0, hurt(mob));
  GET_LEVEL(ch) = 24;
  run(do_palm, ch, "guard");
  TEST_ASSERT_EQUAL_INT(0, hurt(mob));
  GET_HIT(ch) = 20000;
  run(do_palm, ch, "dark guard");
  TEST_ASSERT_TRUE(hurt(mob) >= 3 && hurt(mob) <= 18);
  TEST_ASSERT_EQUAL_INT(20000 + hurt(mob) / 2, GET_HIT(ch));
  TEST_ASSERT_EQUAL_INT(1000 - 16, GET_MANA(ch));
  TEST_ASSERT_TRUE(FIGHTING(ch) == mob);
  /* Every other round, whichever palm it is. */
  run(do_palm, ch, "light");
  TEST_ASSERT_EQUAL_INT(1000 - 16, GET_MANA(ch));
  end_darklight_rounds(ch);
  end_darklight_rounds(ch);
  run(do_palm, ch, "light");
  TEST_ASSERT_EQUAL_INT(1000 - 32, GET_MANA(ch));
  TEST_ASSERT_EQUAL_INT(base - 2, attack_bonus(mob));
  end_darklight_rounds(mob);
  end_darklight_rounds(mob);
  TEST_ASSERT_EQUAL_INT(base, attack_bonus(mob));
  end_fight(ch, mob);
}

static void wait_for_palm(struct char_data *ch, const char *palm)
{
  while (ch->char_specials.palm_wait)
    end_darklight_rounds(ch);
  run(do_palm, ch, palm);
}

static void test_one_palm_after_the_other_makes_a_stillness(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_MONK, 14);
  struct char_data *mob = new_opponent();
  int i, turned = 0;

  wait_for_palm(ch, "dark guard");
  wait_for_palm(ch, "light");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.stillness);
  end_balance(ch);
  GET_LEVEL(ch) = 15;
  /* The same one twice does nothing. */
  wait_for_palm(ch, "dark");
  wait_for_palm(ch, "dark");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.stillness);
  wait_for_palm(ch, "light");
  TEST_ASSERT_EQUAL_INT(3, ch->char_specials.stillness);
  for (i = 0; i < 1000; i++)
    turned += stillness_turns_blow(ch);
  TEST_ASSERT_INT_WITHIN(60, 250, turned);
  for (i = 0; i < 3; i++)
    end_darklight_rounds(ch);
  TEST_ASSERT_FALSE(stillness_turns_blow(ch));
  /* The next one takes both again. */
  wait_for_palm(ch, "dark");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.stillness);
  wait_for_palm(ch, "light");
  TEST_ASSERT_EQUAL_INT(3, ch->char_specials.stillness);
  end_fight(ch, mob);
}

static void test_stillness_adds_an_attack_and_turns_blows(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_MONK, 15);
  struct char_data *mob = new_opponent();
  int i, landed = 0, before;

  GET_HITROLL(mob) = 100;
  GET_DAMROLL(mob) = 10;
  ch->char_specials.stillness = 3;
  for (i = 0; i < 1000; i++) {
    before = GET_HIT(ch) = GET_MAX_HIT(ch);
    hit(mob, ch, TYPE_UNDEFINED);
    landed += GET_HIT(ch) < before;
  }
  /* One in twenty misses anyway. */
  TEST_ASSERT_INT_WITHIN(60, 712, landed);
  end_fight(ch, mob);
}

static void test_a_quiet_heart_ends_one_thing_at_a_time(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_MONK, 30);
  struct char_data *mob = new_opponent();
  struct affected_type af;

  new_affect(&af);
  af.spell = SPELL_CURSE;
  af.duration = 10;
  affect_to_char(ch, &af);
  af.spell = SPELL_BLINDNESS;
  affect_to_char(ch, &af);
  wait_for_palm(ch, "dark guard");
  TEST_ASSERT_TRUE(affected_by_spell(ch, SPELL_CURSE));
  wait_for_palm(ch, "light");
  TEST_ASSERT_FALSE(affected_by_spell(ch, SPELL_CURSE));
  TEST_ASSERT_TRUE(affected_by_spell(ch, SPELL_BLINDNESS));
  wait_for_palm(ch, "light");
  wait_for_palm(ch, "dark");
  TEST_ASSERT_FALSE(affected_by_spell(ch, SPELL_BLINDNESS));
  end_fight(ch, mob);
}

static void test_an_empty_step_cannot_be_slowed(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_MONK, 21);

  TEST_ASSERT_FALSE(cant_be_slowed(ch));
  GET_LEVEL(ch) = 22;
  TEST_ASSERT_TRUE(cant_be_slowed(ch));
}

static void test_nothing_touches_the_still_point(void)
{
  struct char_data *ch = new_remort(PATH_YIELDED, CLASS_MONK, 47);
  struct char_data *mob = new_opponent();
  int i, before;

  GET_HITROLL(mob) = 100;
  GET_HITROLL(ch) = -100;
  run(do_stillpoint, ch, "");
  for (i = 0; i < 50; i++) {
    hit(mob, ch, TYPE_UNDEFINED);
    damage(mob, ch, 50, SPELL_FIREBALL);
    before = GET_HIT(mob);
    hit(ch, mob, TYPE_UNDEFINED);
    TEST_ASSERT_TRUE(GET_HIT(mob) < before);
  }
  TEST_ASSERT_EQUAL_INT(0, hurt(ch));
  for (i = 0; i < 3; i++)
    end_darklight_rounds(ch);
  damage(mob, ch, 50, SPELL_FIREBALL);
  TEST_ASSERT_EQUAL_INT(50, hurt(ch));
  /* Once every ten minutes. */
  run(do_stillpoint, ch, "");
  TEST_ASSERT_FALSE(is_untouchable(ch));
  end_fight(ch, mob);
}

static struct char_data *new_psion(int path, int level)
{
  struct char_data *ch = new_remort(path, CLASS_PSION, level);

  mag_assign_spells();
  spell_info[SPELL_MIND_THRUST].min_level[CLASS_PSION] = 1;
  spell_info[SPELL_FORCE_WALL].min_level[CLASS_PSION] = 1;
  SET_SKILL(ch, SPELL_MIND_THRUST, 100);
  SET_SKILL(ch, SPELL_FORCE_WALL, 100);
  return ch;
}

static void test_mind_thrust_and_the_two_thoughts(void)
{
  struct char_data *ch = new_psion(PATH_ASCENDED, 19);
  struct char_data *mob = new_opponent();
  int i, dam;

  GET_SAVE(mob, SAVING_WILL) = -200;  /* Never but for a natural 20. */
  TEST_ASSERT_EQUAL_INT(11, mag_manacost(ch, SPELL_MIND_THRUST));
  for (i = 0; i < 100; i++) {
    GET_HIT(mob) = GET_MAX_HIT(mob);
    dam = mag_damage(19, ch, mob, SPELL_MIND_THRUST, spell_save_type(SPELL_MIND_THRUST));
    TEST_ASSERT_TRUE(dam >= (7 + 9) / 2 && dam <= 42 + 9);
  }
  TEST_ASSERT_EQUAL_INT(SAVING_WILL, spell_save_type(SPELL_MIND_THRUST));
  run(do_thought, ch, "light");
  TEST_ASSERT_EQUAL_INT(9, mag_manacost(ch, SPELL_MIND_THRUST));
  TEST_ASSERT_EQUAL_INT(100, thought_damage(ch, SPELL_MIND_THRUST, 100));
  run(do_thought, ch, "dark");
  TEST_ASSERT_EQUAL_INT(11, mag_manacost(ch, SPELL_MIND_THRUST));
  TEST_ASSERT_EQUAL_INT(115, thought_damage(ch, SPELL_MIND_THRUST, 100));
  /* Nothing below level 5. */
  GET_LEVEL(ch) = 4;
  TEST_ASSERT_EQUAL_INT(100, thought_damage(ch, SPELL_MIND_THRUST, 100));
  end_fight(ch, mob);
}

static void test_a_third_thought_takes_two_powers_on_one_side(void)
{
  struct char_data *ch = new_psion(PATH_YIELDED, 20);
  struct char_data *mob = new_opponent();
  int mana;

  GET_SAVE(mob, SAVING_WILL) = 200;
  run(do_thought, ch, "dark");
  TEST_ASSERT_TRUE(cast_known_spell(ch, mob, NULL, SPELL_MIND_THRUST));
  /* One is too few, and turning starts over. */
  run(do_thought, ch, "light");
  TEST_ASSERT_FALSE(ch->char_specials.third_thought);
  run(do_thought, ch, "dark");
  TEST_ASSERT_TRUE(cast_known_spell(ch, mob, NULL, SPELL_MIND_THRUST));
  TEST_ASSERT_TRUE(cast_known_spell(ch, mob, NULL, SPELL_MIND_THRUST));
  TEST_ASSERT_EQUAL_INT(2, ch->char_specials.same_side);
  run(do_thought, ch, "light");
  TEST_ASSERT_TRUE(ch->char_specials.third_thought);

  /* A spell for a friend does not use it up. */
  TEST_ASSERT_TRUE(cast_known_spell(ch, ch, NULL, SPELL_FORCE_WALL));
  TEST_ASSERT_TRUE(ch->char_specials.third_thought);

  /* Both at once: it is cheap, and no save helps. */
  GET_HIT(mob) = GET_MAX_HIT(mob);
  mana = GET_MANA(ch);
  TEST_ASSERT_TRUE(cast_known_spell(ch, mob, NULL, SPELL_MIND_THRUST));
  TEST_ASSERT_EQUAL_INT(mana - 9, GET_MANA(ch));
  TEST_ASSERT_TRUE(hurt(mob) >= 18 * 115 / 100);
  TEST_ASSERT_FALSE(ch->char_specials.third_thought);
  TEST_ASSERT_FALSE(ch->char_specials.sure_thought);
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.same_side);
  end_fight(ch, mob);
}

static void test_a_third_thought_lets_nobody_resist(void)
{
  struct char_data *ch = new_psion(PATH_YIELDED, 47);
  struct char_data *mob = new_opponent();
  int i;

  GET_SAVE(mob, SAVING_WILL) = 200;
  run(do_clearmind, ch, "");
  for (i = 0; i < 3; i++) {
    begin_psion_spell(ch, SPELL_MIND_THRUST);
    TEST_ASSERT_FALSE(mag_savingthrow(ch, mob, SAVING_WILL, 47));
    end_psion_spell(ch, SPELL_MIND_THRUST, TRUE);
    end_darklight_rounds(ch);
  }
  begin_psion_spell(ch, SPELL_MIND_THRUST);
  TEST_ASSERT_FALSE(ch->char_specials.sure_thought);
  end_psion_spell(ch, SPELL_MIND_THRUST, TRUE);
  /* Once every ten minutes. */
  run(do_clearmind, ch, "");
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.clear_mind);
}

static void test_a_force_wall_is_half_as_strong_for_a_friend(void)
{
  struct char_data *ch = new_psion(PATH_ASCENDED, 20);
  struct char_data *friend = new_fighter(20), *mob = new_opponent();

  TEST_ASSERT_TRUE(cast_known_spell(ch, ch, NULL, SPELL_FORCE_WALL));
  TEST_ASSERT_EQUAL_INT(970, GET_MANA(ch));
  TEST_ASSERT_EQUAL_INT(125, shield_points(ch));
  TEST_ASSERT_TRUE(cast_known_spell(ch, friend, NULL, SPELL_FORCE_WALL));
  TEST_ASSERT_EQUAL_INT(62, shield_points(friend));
  damage(mob, friend, 50, TYPE_HIT);
  TEST_ASSERT_EQUAL_INT(0, hurt(friend));
  TEST_ASSERT_EQUAL_INT(12, shield_points(friend));
  end_fight(friend, mob);
}

static void test_foresight_helps_the_group_in_the_room(void)
{
  struct char_data *ch = new_psion(PATH_ASCENDED, 27);
  struct char_data *friend = new_fighter(20);
  int attack = attack_bonus(friend), reflex = save_bonus(friend, SAVING_REFLEX), will = save_bonus(friend, SAVING_WILL);

  join_group(friend, create_group(ch));
  TEST_ASSERT_EQUAL_INT(attack, attack_bonus(friend));
  GET_LEVEL(ch) = 28;
  TEST_ASSERT_EQUAL_INT(attack + 2, attack_bonus(friend));
  TEST_ASSERT_EQUAL_INT(reflex + 2, save_bonus(friend, SAVING_REFLEX));
  TEST_ASSERT_EQUAL_INT(will, save_bonus(friend, SAVING_WILL));
  leave_group(friend);
  leave_group(ch);
}

static void test_a_puppet_turns_on_its_own_side(void)
{
  struct char_data *ch = new_psion(PATH_YIELDED, 36);
  struct char_data *mob = new_opponent(), *other = new_opponent();
  int i;

  ch->script_id = 7001;
  GET_SAVE(mob, SAVING_WILL) = -200;
  set_fighting(ch, mob);
  set_fighting(mob, ch);
  /* It takes two. */
  run(do_puppet, ch, "");
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(ch));
  set_fighting(other, ch);
  SET_BIT_AR(MOB_FLAGS(mob), MOB_NOCHARM);
  run(do_puppet, ch, "");
  TEST_ASSERT_EQUAL_INT(1000, GET_MANA(ch));
  REMOVE_BIT_AR(MOB_FLAGS(mob), MOB_NOCHARM);

  ch->char_specials.third_thought = TRUE;  /* So that it can't resist. */
  run(do_puppet, ch, "");
  TEST_ASSERT_EQUAL_INT(970, GET_MANA(ch));
  TEST_ASSERT_TRUE(FIGHTING(mob) == other);
  TEST_ASSERT_TRUE(FIGHTING(ch) == mob);
  for (i = 0; i < 2; i++)
    end_darklight_rounds(mob);
  TEST_ASSERT_TRUE(FIGHTING(mob) == other);
  end_darklight_rounds(mob);
  TEST_ASSERT_TRUE(FIGHTING(mob) == ch);
  /* Once every ten rounds. */
  run(do_puppet, ch, "");
  TEST_ASSERT_EQUAL_INT(970, GET_MANA(ch));
  stop_fighting(other);
  end_fight(ch, mob);
}

static void test_the_end_of_a_life_ends_the_balance(void)
{
  struct char_data *ch = new_remort(PATH_ASCENDED, CLASS_MONK, 50);

  ch->char_specials.stillness = ch->char_specials.still_point = ch->char_specials.dazzled = 3;
  ch->char_specials.clear_mind = ch->char_specials.puppet_rounds = 3;
  ch->char_specials.third_thought = TRUE;
  end_darklight(ch);
  TEST_ASSERT_FALSE(is_untouchable(ch));
  TEST_ASSERT_FALSE(stillness_turns_blow(ch));
  TEST_ASSERT_EQUAL_INT(0, dazzle_penalty(ch));
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.clear_mind);
  TEST_ASSERT_EQUAL_INT(0, ch->char_specials.puppet_rounds);
  TEST_ASSERT_FALSE(ch->char_specials.third_thought);
}

int main(void)
{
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
  RUN_TEST(test_returning_to_finish_an_incapacitated_pet_does_not_count);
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
  RUN_TEST(test_a_bandage_heals_once_a_minute);
  RUN_TEST(test_a_bandage_heals_the_dying_from_zero);
  RUN_TEST(test_a_bandage_never_heals_past_the_maximum);
  RUN_TEST(test_a_failed_bandage_only_hurts_the_dying);
  RUN_TEST(test_wounds_hurt_players_where_player_killing_is_off);
  RUN_TEST(test_extra_attacks_get_harder_to_land);
  RUN_TEST(test_without_the_skills_there_is_one_attack);
  RUN_TEST(test_monsters_attack_twice_from_level_fifteen);
  RUN_TEST(test_extra_attacks_stop_when_the_victim_dies);
  RUN_TEST(test_mastery_adds_to_its_own_weapons_only);
  RUN_TEST(test_mastery_damage_grows_every_ten_levels);
  RUN_TEST(test_a_slashing_critical_bleeds_for_three_rounds);
  RUN_TEST(test_a_bludgeoning_critical_costs_a_round_of_attacks);
  RUN_TEST(test_a_landed_blow_is_answered);
  RUN_TEST(test_an_answered_blow_can_kill_the_attacker);
  RUN_TEST(test_an_ice_shield_slows_for_two_rounds);
  RUN_TEST(test_a_storm_shield_dazes_those_who_fail_a_save);
  RUN_TEST(test_sanctuaries_block_30_and_50_percent);
  RUN_TEST(test_regeneration_heals_for_ten_rounds);
  RUN_TEST(test_piercing_mastery_widens_the_critical_range);
  RUN_TEST(test_sitting_victims_take_half_as_much_again);
  RUN_TEST(test_whirlwind_strikes_each_monster_once);
  RUN_TEST(test_a_second_backstab_follows_the_first);
  RUN_TEST(test_enhanced_damage_adds_one_and_then_two);
  RUN_TEST(test_a_feint_lowers_armor_class_for_two_rounds);
  RUN_TEST(test_a_counter_attack_answers_even_a_miss);
  RUN_TEST(test_cleave_strikes_the_next_monster_once);
  RUN_TEST(test_execute_needs_a_weak_enemy);
  RUN_TEST(test_second_wind_heals_a_quarter_every_ten_minutes);
  RUN_TEST(test_taunt_pulls_a_monster_off_a_friend);
  RUN_TEST(test_a_dirty_trick_blinds_for_two_rounds);
  RUN_TEST(test_a_crippling_strike_weakens_for_three_rounds);
  RUN_TEST(test_vanish_ends_the_fight_and_hides);
  RUN_TEST(test_a_second_weapon_attacks_at_minus_ten);
  RUN_TEST(test_mirror_images_take_blows_and_burst);
  RUN_TEST(test_mirror_images_and_shields_replace_each_other);
  RUN_TEST(test_slow_stops_extra_attacks_for_five_rounds);
  RUN_TEST(test_haste_adds_an_attack_at_minus_five);
  RUN_TEST(test_arcane_focus_recovers_mana_in_a_fight);
  RUN_TEST(test_disintegrate_does_at_most_100);
  RUN_TEST(test_holy_word_dazes_weaker_monsters);
  RUN_TEST(test_turned_undead_flee_or_are_hurt);
  RUN_TEST(test_smite_spares_only_the_same_side);
  RUN_TEST(test_power_word_pain_hurts_for_five_rounds);
  RUN_TEST(test_power_word_stun_takes_two_rounds_and_waits_ten);
  RUN_TEST(test_power_word_kill_needs_a_weak_victim);
  RUN_TEST(test_no_second_backstab_on_the_dead);
  RUN_TEST(test_circle_does_double_damage_in_a_fight);
  RUN_TEST(test_circle_needs_a_fight_and_a_piercing_weapon);
  RUN_TEST(test_defenses_stop_or_halve_blows);
  RUN_TEST(test_defenses_need_the_right_gear_and_footing);
  RUN_TEST(test_a_disarmed_monster_keeps_its_level_damage);
  RUN_TEST(test_a_disarmed_monster_gets_its_weapon_back);
  RUN_TEST(test_a_sharpened_blade_does_more_damage_for_fifty_hits);
  RUN_TEST(test_a_better_edge_is_not_replaced_by_a_worse_one);
  RUN_TEST(test_poison_strength_depends_on_level);
  RUN_TEST(test_each_poison_does_what_it_should);
  RUN_TEST(test_poison_takes_no_score_below_three);
  RUN_TEST(test_only_a_stronger_poison_replaces_one_at_work);
  RUN_TEST(test_a_fortitude_save_stops_poison);
  RUN_TEST(test_a_poison_kill_goes_to_the_poisoner);
  RUN_TEST(test_the_poison_spell_makes_a_monster_fight_back);
  RUN_TEST(test_a_poisoned_blade_lasts_five_hits);
  RUN_TEST(test_treating_poison_works_once);
  RUN_TEST(test_treating_poison_can_end_it_but_not_in_a_fight);
  RUN_TEST(test_antidotes);
  RUN_TEST(test_deadly_poison_costs_a_quarter_of_the_attacks);
  RUN_TEST(test_a_monster_cannot_pick_up_a_weapon_it_lost);
  RUN_TEST(test_a_kick_ignores_most_armor);
  RUN_TEST(test_meditating_lasts_until_the_rest_ends);
  RUN_TEST(test_an_attack_ends_meditation);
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
  RUN_TEST(test_a_players_fireball_hits_every_monster_and_nobody_else);
  RUN_TEST(test_a_monsters_fireball_hits_only_players);
  RUN_TEST(test_a_pets_fireball_is_on_the_players_side);
  RUN_TEST(test_fireball_damage_stops_growing_at_level_ten);
  RUN_TEST(test_a_staff_casts_an_area_spell_once);
  RUN_TEST(test_color_spray_hits_a_lone_monster_three_times);
  RUN_TEST(test_color_spray_gives_the_extra_hit_to_the_target);
  RUN_TEST(test_color_spray_spares_everyone_outside_the_fight);
  RUN_TEST(test_color_spray_reaches_monsters_fighting_the_group);
  RUN_TEST(test_color_spray_moves_on_when_the_target_dies);
  RUN_TEST(test_a_monsters_color_spray_hits_only_players_fighting_it);
  RUN_TEST(test_a_staff_casts_a_multitarget_spell_once);
  RUN_TEST(test_scorching_ray_and_chain_lightning_do_their_damage);
  RUN_TEST(test_ice_storm_does_its_damage);
  RUN_TEST(test_flame_strike_does_its_damage);
  RUN_TEST(test_holy_word_does_its_damage);
  RUN_TEST(test_the_new_spells_have_the_right_saves);
  RUN_TEST(test_chain_lightning_spreads_over_five_enemies);
  RUN_TEST(test_a_multitarget_scroll_never_hits_its_reader);
  RUN_TEST(test_missiles_and_shocking_grasp_cannot_be_resisted);
  RUN_TEST(test_magic_missile_gains_a_missile_every_five_levels);
  RUN_TEST(test_debug_mode_shows_every_missile);
  RUN_TEST(test_debug_mode_shows_the_save_against_a_spell);
  RUN_TEST(test_mage_spells_grow_above_level_30);
  RUN_TEST(test_monsters_can_shrug_off_spell_damage);
  RUN_TEST(test_tough_hides_stop_blows_but_not_spells);
  RUN_TEST(test_shield_takes_damage_before_hit_points);
  RUN_TEST(test_debug_mode_numbers_the_hits_of_a_multitarget_spell);
  RUN_TEST(test_a_spell_attack_is_rolled_and_shown);
  RUN_TEST(test_brief_debug_mode_hides_spell_rolls);
  RUN_TEST(test_energy_drain_heals_the_caster_for_half);
  RUN_TEST(test_a_killing_energy_drain_heals_only_what_was_left);
  RUN_TEST(test_multi_target_mob_find_stops_before_the_next_quest_stage);
  RUN_TEST(test_multi_target_mob_find_counts_available_copies_in_room);
  RUN_TEST(test_unchained_mob_find_completes_once_with_multiple_copies);
  RUN_TEST(test_a_resisted_type_does_half_damage);
  RUN_TEST(test_fire_breath_hits_every_monster_and_then_rests);
  RUN_TEST(test_lightning_breath_hits_one_monster);
  RUN_TEST(test_spell_power_adds_to_the_power_of_one_kind);
  RUN_TEST(test_spell_power_raises_the_most_a_spell_does);
  RUN_TEST(test_spell_power_raises_spell_damage);
  RUN_TEST(test_healing_power_raises_healing);
  RUN_TEST(test_items_resist_damage_but_do_not_add_to_a_half);
  RUN_TEST(test_toughness_takes_points_off_weapon_hits);
  RUN_TEST(test_critical_guard_turns_critical_hits_into_normal_ones);
  RUN_TEST(test_defense_bonus_needs_the_skill);
  RUN_TEST(test_elemental_weapons_add_a_die_that_can_be_resisted);
  RUN_TEST(test_keen_weapons_threaten_on_one_more_number);
  RUN_TEST(test_undead_bane_works_only_on_the_undead);
  RUN_TEST(test_imbued_hits_add_elemental_damage_and_run_out);
  RUN_TEST(test_twin_imbue_holds_two_elements_from_level_46);
  RUN_TEST(test_discharge_spends_every_imbued_hit);
  RUN_TEST(test_runes_need_a_shield_and_keep_to_a_limit);
  RUN_TEST(test_another_shield_and_runes_replace_each_other);
  RUN_TEST(test_a_rune_of_haven_protects_the_group_in_the_room);
  RUN_TEST(test_a_rune_of_spite_answers_a_blow);
  RUN_TEST(test_shatter_hits_every_enemy_and_draws_them);
  RUN_TEST(test_the_last_rune_holds_once);
  RUN_TEST(test_holy_strike_adds_to_one_blow_unless_evil);
  RUN_TEST(test_lay_on_hands_heals_every_five_minutes);
  RUN_TEST(test_the_aura_helps_the_group_to_resist);
  RUN_TEST(test_the_aegis_takes_half_but_never_kills_the_paladin);
  RUN_TEST(test_confluence_rewards_going_back_and_forth);
  RUN_TEST(test_twincast_needs_one_spell_of_each_kind);
  RUN_TEST(test_two_manaburns_silence_a_monster);
  RUN_TEST(test_unravel_ends_a_sanctuary_that_a_monster_was_made_with);
  RUN_TEST(test_the_undead_know_who_yielded_and_who_ascended);
  RUN_TEST(test_the_ascended_are_stronger_below_half_health);
  RUN_TEST(test_the_yielded_feed_on_their_own_kills);
  RUN_TEST(test_a_killing_blow_feeds_the_yielded);
  RUN_TEST(test_bandages_only_keep_the_yielded_from_dying);
  RUN_TEST(test_siphon_heals_part_of_each_blow);
  RUN_TEST(test_glut_heals_past_the_most_health);
  RUN_TEST(test_a_blood_price_buys_three_rounds);
  RUN_TEST(test_harrow_keeps_part_of_what_it_takes);
  RUN_TEST(test_a_killing_harrow_heals_only_what_was_left);
  RUN_TEST(test_hallowed_ground_burns_enemies_and_the_undead_more);
  RUN_TEST(test_final_rest_ends_lesser_undead);
  RUN_TEST(test_last_rites_heal_the_group_in_the_room);
  RUN_TEST(test_a_sanctum_shelters_the_group);
  RUN_TEST(test_a_vigil_draws_the_groups_enemies);
  RUN_TEST(test_a_shadowstep_stabs_in_the_middle_of_a_fight);
  RUN_TEST(test_a_shadowstep_needs_a_piercing_weapon);
  RUN_TEST(test_a_shroud_hides_from_a_quarter_of_the_blows);
  RUN_TEST(test_an_eclipse_blinds_enemies_and_readies_every_shadowstep);
  RUN_TEST(test_the_umbral_edge_and_the_mark_add_to_blows);
  RUN_TEST(test_a_mark_starts_a_fight_and_ends_hiding);
  RUN_TEST(test_reveal_shows_what_hides);
  RUN_TEST(test_a_censure_stops_spells_for_two_rounds);
  RUN_TEST(test_a_verdict_waits_for_a_weak_marked_enemy);
  RUN_TEST(test_the_death_of_the_marked_gives_solace);
  RUN_TEST(test_a_relentless_mark_moves_on_with_a_free_attack);
  RUN_TEST(test_the_end_of_a_life_ends_what_hunters_do);
  RUN_TEST(test_the_casters_spells_grow_with_the_level);
  RUN_TEST(test_darkfire_burns_as_what_is_resisted_less);
  RUN_TEST(test_a_bargain_pays_for_spells_in_blood);
  RUN_TEST(test_a_pact_is_sworn_once);
  RUN_TEST(test_what_each_pact_does_to_darkfire);
  RUN_TEST(test_a_debt_collects_a_quarter_of_the_damage);
  RUN_TEST(test_a_last_bargain_is_free_and_costs_half);
  RUN_TEST(test_first_light_heals_one_and_the_group_a_little);
  RUN_TEST(test_every_fifth_spell_brings_the_dawn);
  RUN_TEST(test_high_noon_blinds_enemies_and_heals_friends);
  RUN_TEST(test_morning_brings_back_a_friend_and_what_they_lost);
  RUN_TEST(test_the_end_of_a_life_ends_what_casters_do);
  RUN_TEST(test_the_balance_has_half_of_each_path);
  RUN_TEST(test_the_open_hand_grows);
  RUN_TEST(test_the_two_palms);
  RUN_TEST(test_one_palm_after_the_other_makes_a_stillness);
  RUN_TEST(test_stillness_adds_an_attack_and_turns_blows);
  RUN_TEST(test_a_quiet_heart_ends_one_thing_at_a_time);
  RUN_TEST(test_an_empty_step_cannot_be_slowed);
  RUN_TEST(test_nothing_touches_the_still_point);
  RUN_TEST(test_mind_thrust_and_the_two_thoughts);
  RUN_TEST(test_a_third_thought_takes_two_powers_on_one_side);
  RUN_TEST(test_a_third_thought_lets_nobody_resist);
  RUN_TEST(test_a_force_wall_is_half_as_strong_for_a_friend);
  RUN_TEST(test_foresight_helps_the_group_in_the_room);
  RUN_TEST(test_a_puppet_turns_on_its_own_side);
  RUN_TEST(test_the_end_of_a_life_ends_the_balance);
  return UNITY_END();
}

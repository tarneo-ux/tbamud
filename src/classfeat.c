/**************************************************************************
*  File: classfeat.c                                       Part of tbaMUD *
*  Usage: What monks, paladins and rangers do that other classes cannot.  *
*                                                                         *
*  The abilities are from the 3.5 SRD. Which class has each, and from     *
*  what level, is in feats.c. Those that work without being asked are     *
*  where the rule they change is: most are in d20.c.                      *
*                                                                         *
*  The dragon's breath and the daylight of two remort races are here      *
*  too, because they are limited in the same way.                         *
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
#include "fight.h"
#include "quest.h"
#include "d20.h"
#include "feats.h"
#include "psionics.h"
#include "race.h"
#include "classfeat.h"

const char *creature_kind_names[] = {
  "animal", "beast", "construct", "dragon", "elemental", "fey", "giant",
  "goblinoid", "humanoid", "outsider", "plant", "undead", "vermin", "\n"
};

/* The stock world does not say what kind of creature anything is, but nearly
 * always names it. The first row with a word from a creature's name decides,
 * so a zombie dragon is undead and a giant spider is vermin. A builder can put
 * the name of any kind in a monster's keywords to settle it. */
static const struct { int kind; const char *words; } kind_words[] = {
  { KIND_UNDEAD, "undead zombie skeleton skeletal ghost ghostly ghoul ghast vampire wight "
    "wraith spectre specter mummy lich dracolich banshee apparition poltergeist deathknight "
    "phantom shade revenant" },
  { KIND_CONSTRUCT, "construct golem statue gargoyle android robot machine automaton mimic "
    "scarecrow doll" },
  { KIND_ELEMENTAL, "elemental genie djinn djinni efreeti efreet salamander mephit" },
  { KIND_OUTSIDER, "outsider demon devil daemon archangel angel imp quasit balrog balor "
    "succubus incubus archdevil nightmare titan" },
  { KIND_DRAGON, "dragon wyvern wyv drake hatchling pseudodragon dragonne" },
  { KIND_PLANT, "plant tree treant ent vine fungus mold mushroom shrieker myconid slime ooze "
    "jelly blob pudding" },
  { KIND_VERMIN, "vermin spider spiderling ant beetle scorpion centipede roach cockroach wasp "
    "bee hornet mosquito moth butterfly dragonfly fly bug cricket worm tarantula tick leech "
    "swarm crawler" },
  { KIND_FEY, "fey pixie sprite brownie grig atomie nymph dryad satyr leprechaun fairy faerie "
    "faery" },
  { KIND_BEAST, "beast monster minotaur centaur harpy sphinx griffon gryphon basilisk "
    "cockatrice manticore chimera chimaera hydra medusa naga lamia drider mindflayer beholder "
    "spectator kraken leviathan warg worg unicorn pegasus wererat werewolf gibberling" },
  { KIND_ANIMAL, "animal bird cat kitten bobcat snake rattlesnake asp serpent python cobra "
    "viper adder horse pony mare stallion mule donkey rat mouse bat dog puppy hound beagle "
    "rottweiler fish shark trout squid rabbit bunny wolf bear crab fox cow bull calf ox "
    "squirrel chipmunk lion lioness tiger panther leopard cougar lynx sabertooth lizard frog "
    "toad turtle tortoise penguin crow raven sparrow hawk eagle owl falcon vulture seagull gull "
    "parrot blackbird duck duckling goose swan chicken rooster turkey pig boar hog sheep lamb "
    "goat ram deer stag doe buck elk moose ape gorilla monkey chimp chimpanzee coyote jackal "
    "hyena badger weasel ferret raccoon groundhog rodent walrus seal whale dolphin camel "
    "elephant alligator crocodile reptile fido" },
  { KIND_GOBLINOID, "goblinoid goblin hobgoblin bugbear orc half-orc kobold gnoll bullywug "
    "lizardman troglodyte gremlin" },
  { KIND_GIANT, "giant ogre ogress troll ettin cyclops halfogre hulk firbolg" },
};

/* The kind of creature that a list of keywords suggests. */
int name_kind(const char *namelist)
{
  char word[MAX_INPUT_LENGTH], known[MAX_INPUT_LENGTH];
  const char *words;
  char *names, *rest;
  size_t i, best = sizeof(kind_words) / sizeof(*kind_words);
  char buf[MAX_STRING_LENGTH];

  strlcpy(buf, namelist ? namelist : "", sizeof(buf));
  for (names = buf; ; names = rest) {
    rest = any_one_arg(names, word);
    if (!*word)
      break;
    for (i = 0; i < best; i++)
      for (words = kind_words[i].words; *words; ) {
        size_t len = strcspn(words, " ");

        snprintf(known, sizeof(known), "%.*s", (int)len, words);
        if (!str_cmp(word, known)) {
          best = i;
          break;
        }
        words += len;
        while (*words == ' ')
          words++;
      }
  }

  return best < sizeof(kind_words) / sizeof(*kind_words) ? kind_words[best].kind : KIND_HUMANOID;
}

int creature_kind(struct char_data *ch)
{
  if (IS_NPC(ch))
    return name_kind(ch->player.name);

  switch (GET_RACE(ch)) {
  case RACE_AASIMAR:     return KIND_OUTSIDER;
  case RACE_VAMPIRE:     return KIND_UNDEAD;
  case RACE_HALF_DRAGON: return KIND_DRAGON;
  case RACE_HALF_TROLL:  return KIND_GIANT;
  default:               return KIND_HUMANOID;
  }
}

/* Things without a body that can be hurt in the right place. */
bool has_vitals(struct char_data *ch)
{
  int kind = creature_kind(ch);

  return kind != KIND_UNDEAD && kind != KIND_CONSTRUCT && kind != KIND_PLANT &&
         kind != KIND_ELEMENTAL;
}

/* What a ranger's knowledge of an enemy adds to every hit. */
int favored_enemy_damage(struct char_data *ch, struct char_data *victim)
{
  if (!IS_RANGER(ch))
    return 0;

  return 2 * feat_rank(ch, FEAT_FAVORED_ENEMY + creature_kind(victim));
}

/* ------------------------------------------------------------------------
 * Abilities with a number of uses. How much of them is spent is kept in an
 * affect, which is saved, wears off by itself, and means nothing to spells.
 * Each use adds the time it takes for one to come back.
 * ------------------------------------------------------------------------ */

/* Uses in an ABILITY_DAY, or 0 for someone without the ability. */
int ability_uses(struct char_data *ch, int ability)
{
  switch (ability) {
  case SKILL_SMITE_EVIL:
    return has_feat(ch, FEAT_SMITE_EVIL) ? favored_enemy_step(GET_LEVEL(ch)) : 0;
  case SKILL_STUNNING_FIST:
    return has_feat(ch, FEAT_STUNNING_FIST) ? effective_level(GET_LEVEL(ch)) : 0;
  case SKILL_QUIVERING_PALM:
    return has_feat(ch, FEAT_QUIVERING_PALM);
  case SKILL_WHOLENESS:
    return has_feat(ch, FEAT_WHOLENESS);
  case SKILL_ABUNDANT_STEP:
    return has_feat(ch, FEAT_ABUNDANT_STEP);
  case SKILL_LAY_ON_HANDS:
    return has_feat(ch, FEAT_LAY_ON_HANDS);
  case SKILL_TURN_UNDEAD:
    return has_feat(ch, FEAT_TURN_UNDEAD) ? MAX(1, 3 + ability_mod(GET_CHA(ch))) : 0;
  case SKILL_BREATHE_FIRE:
    return is_race(ch, RACE_HALF_DRAGON) ? 1 + MIN(GET_LEVEL(ch), LVL_IMMORT - 1) / 20 : 0;
  case SKILL_DAYLIGHT:
    return is_race(ch, RACE_AASIMAR) ? 1 + MIN(GET_LEVEL(ch), LVL_IMMORT - 1) / 20 : 0;
  default:
    return 0;
  }
}

/* Game hours for one use to come back. */
static int ability_interval(struct char_data *ch, int ability)
{
  return MAX(1, ABILITY_DAY / MAX(1, ability_uses(ch, ability)));
}

static struct affected_type *ability_spent(struct char_data *ch, int ability)
{
  struct affected_type *af;

  for (af = ch->affected; af; af = af->next)
    if (af->spell == ability)
      return af;

  return NULL;
}

int ability_uses_left(struct char_data *ch, int ability)
{
  struct affected_type *af = ability_spent(ch, ability);
  int interval = ability_interval(ch, ability), uses = ability_uses(ch, ability);

  return af ? MAX(0, uses - (af->duration + interval - 1) / interval) : uses;
}

void spend_ability(struct char_data *ch, int ability)
{
  struct affected_type *spent = ability_spent(ch, ability), af;

  if (spent) {
    spent->duration += ability_interval(ch, ability);
    return;
  }

  new_affect(&af);
  af.spell = ability;
  af.duration = ability_interval(ch, ability);
  affect_to_char(ch, &af);
}

/* Is ch able to use an ability now? If not, they are told why. */
static bool can_use_ability(struct char_data *ch, int ability)
{
  if (!ability_uses(ch, ability)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return FALSE;
  }
  /* What someone was born with stays with them. */
  if (paladin_fallen(ch) && ability != SKILL_BREATHE_FIRE && ability != SKILL_DAYLIGHT) {
    send_to_char(ch, "You reach for the light, and nothing answers. You have strayed too far from good.\r\n");
    return FALSE;
  }
  if (ability_uses_left(ch, ability) < 1) {
    send_to_char(ch, "You have spent yourself, and must wait before you can do that again.\r\n");
    return FALSE;
  }

  return TRUE;
}

/* Tell ch what class feats the level they have just gained brings. */
void show_new_class_feats(struct char_data *ch)
{
  int i;

  for (i = 1; i < NUM_FEATS; i++) {
    /* The number of attacks is announced on its own, and sneak attack grows. */
    if (i == FEAT_EXTRA_ATTACK || i == FEAT_SNEAK_ATTACK)
      continue;
    if (class_feat_rank(ch, i, GET_LEVEL(ch)) && !class_feat_rank(ch, i, GET_LEVEL(ch) - 1))
      send_to_char(ch, "You gain the %s feat: %s.\r\n", feat_table[i].name, feat_table[i].summary);
  }
}

/* ------------------------------------------------------------------------
 * Strikes: a monk or a paladin puts more into one blow. The command readies
 * it, and the next attack that can be one is.
 * ------------------------------------------------------------------------ */

static const struct { int ability; const char *ready; } strikes[] = {
  { 0, NULL },
  { SKILL_SMITE_EVIL,
    "You call on the light. Your next blow against someone evil will be a smiting one.\r\n" },
  { SKILL_STUNNING_FIST,
    "You gather your strength into one hand. Your next blow will try to stun.\r\n" },
  { SKILL_QUIVERING_PALM,
    "You still your breath. Your next blow will try to stop a heart.\r\n" },
};

/* smite, stun or palm [target] */
ACMD(do_strike)
{
  char arg[MAX_INPUT_LENGTH];

  if (IS_NPC(ch) || !can_use_ability(ch, strikes[subcmd].ability))
    return;
  if (subcmd != STRIKE_SMITE && !fights_bare_handed(ch)) {
    send_to_char(ch, "You need your bare hands for that.\r\n");
    return;
  }

  one_argument(argument, arg);
  if (*arg && !FIGHTING(ch) && !get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM)) {
    send_to_char(ch, "%s", CONFIG_NOPERSON);
    return;
  }

  ch->char_specials.strike = subcmd;
  send_to_char(ch, "%s", strikes[subcmd].ready);
  if (*arg && !FIGHTING(ch))
    do_hit(ch, arg, 0, SCMD_HIT);
}

/* The strike that ch's attack on victim will be, which is then used up. One
 * that would be wasted on this victim is kept, or given up if it never will do. */
int take_strike(struct char_data *ch, struct char_data *victim, bool off_hand)
{
  int strike = IS_NPC(ch) ? STRIKE_NONE : ch->char_specials.strike;

  if (strike == STRIKE_NONE || off_hand || !AWAKE(victim))
    return STRIKE_NONE;

  if (strike == STRIKE_SMITE) {
    if (!IS_EVIL(victim) || paladin_fallen(ch))
      return STRIKE_NONE;
  } else {
    if (!fights_bare_handed(ch))
      return STRIKE_NONE;
    if (!has_vitals(victim)) {
      act("There is nothing in $N that you could strike at like that.", FALSE, ch, 0, victim, TO_CHAR);
      ch->char_specials.strike = STRIKE_NONE;
      return STRIKE_NONE;
    }
    if (strike == STRIKE_PALM && (!IS_NPC(victim) || GET_LEVEL(victim) > GET_LEVEL(ch))) {
      act("You sense that $N is too strong for that.", FALSE, ch, 0, victim, TO_CHAR);
      ch->char_specials.strike = STRIKE_NONE;
      return STRIKE_NONE;
    }
  }

  ch->char_specials.strike = STRIKE_NONE;
  if (ability_uses_left(ch, strikes[strike].ability) < 1)
    return STRIKE_NONE;
  spend_ability(ch, strikes[strike].ability);

  return strike;
}

/* The blow has landed, and victim is still standing. */
void land_strike(struct char_data *ch, struct char_data *victim, int strike)
{
  int dc = 10 + effective_level(GET_LEVEL(ch)) / 2 + ability_mod(GET_WIS(ch));

  if (strike != STRIKE_STUN && strike != STRIKE_PALM)
    return;

  if (saving_throw(victim, SAVE_FORT, dc)) {
    act("$N shudders, but shakes it off.", FALSE, ch, 0, victim, TO_CHAR);
    act("A shudder runs through you, but you shake it off.", FALSE, ch, 0, victim, TO_VICT);
    return;
  }

  if (strike == STRIKE_STUN) {
    act("Your blow leaves $N reeling, unable to act!", FALSE, ch, 0, victim, TO_CHAR);
    act("$n's blow leaves you reeling, unable to act!", FALSE, ch, 0, victim, TO_VICT);
    act("$n's blow leaves $N reeling.", FALSE, ch, 0, victim, TO_NOTVICT);
    stun_char(victim, 1);
  } else
    damage(ch, victim, GET_HIT(victim) - DEATH_HP, SKILL_QUIVERING_PALM);
}

/* ------------------------------------------------------------------------
 * Healing
 * ------------------------------------------------------------------------ */

static void heal_by_touch(struct char_data *ch, struct char_data *victim, int amount)
{
  int old_position = GET_POS(victim);

  GET_HIT(victim) = MAX(GET_HIT(victim), MIN(GET_MAX_HIT(victim), GET_HIT(victim) + amount));
  update_pos(victim);
  stabilize(victim);
  check_rescue_on_recovery(ch, victim, old_position);
}

/* lay [on] [target] */
ACMD(do_lay)
{
  char arg[MAX_INPUT_LENGTH];
  struct char_data *vict = ch;

  if (IS_NPC(ch) || !can_use_ability(ch, SKILL_LAY_ON_HANDS))
    return;

  argument = one_argument(argument, arg);
  if (!str_cmp(arg, "hands") || !str_cmp(arg, "on"))
    one_argument(argument, arg);
  if (*arg && !(vict = get_char_vis(ch, arg, NULL, FIND_CHAR_ROOM))) {
    send_to_char(ch, "%s", CONFIG_NOPERSON);
    return;
  }
  if (IS_NPC(vict) && creature_kind(vict) == KIND_UNDEAD) {
    send_to_char(ch, "There is no life there for you to mend.\r\n");
    return;
  }
  if (GET_HIT(vict) >= GET_MAX_HIT(vict)) {
    send_to_char(ch, "There is nothing to heal.\r\n");
    return;
  }

  spend_ability(ch, SKILL_LAY_ON_HANDS);
  use_action(ch);
  WAIT_STATE(ch, PULSE_VIOLENCE);
  if (vict == ch) {
    send_to_char(ch, "You lay a hand on your wounds, and they close.\r\n");
    act("$n lays a hand on $s wounds, and they close.", TRUE, ch, 0, 0, TO_ROOM);
  } else {
    act("You lay your hands on $N, whose wounds close.", FALSE, ch, 0, vict, TO_CHAR);
    act("$n lays $s hands on you, and your wounds close.", FALSE, ch, 0, vict, TO_VICT | TO_SLEEP);
    act("$n lays $s hands on $N, whose wounds close.", TRUE, ch, 0, vict, TO_NOTVICT);
  }
  heal_by_touch(ch, vict, GET_LEVEL(ch) * MAX(1, ability_mod(GET_CHA(ch))));
}

ACMD(do_wholeness)
{
  if (IS_NPC(ch) || !can_use_ability(ch, SKILL_WHOLENESS))
    return;
  if (GET_HIT(ch) >= GET_MAX_HIT(ch)) {
    send_to_char(ch, "You are whole already.\r\n");
    return;
  }

  spend_ability(ch, SKILL_WHOLENESS);
  use_action(ch);
  WAIT_STATE(ch, PULSE_VIOLENCE);
  send_to_char(ch, "You turn your mind inward, and your wounds close.\r\n");
  act("$n breathes slowly, and $s wounds close.", TRUE, ch, 0, 0, TO_ROOM);
  heal_by_touch(ch, ch, 2 * GET_LEVEL(ch));
}

/* Sink into a trance. hit_gain() heals whoever is in one, and apply_damage()
 * makes them pay for it. Getting up in any way ends it. */
ACMD(do_meditate)
{
  if (IS_NPC(ch) || !has_feat(ch, FEAT_MEDITATE)) {
    send_to_char(ch, "You have no idea how.\r\n");
    return;
  }
  if (FIGHTING(ch)) {
    send_to_char(ch, "There is no peace to be found here.\r\n");
    return;
  }
  if (IS_MEDITATING(ch)) {
    send_to_char(ch, "You are deep in meditation already.\r\n");
    return;
  }

  GET_POS(ch) = POS_RESTING;
  ch->char_specials.meditating = TRUE;
  send_to_char(ch, "You sit, slow your breathing, and sink into a trance.\r\n");
  act("$n sits, breathes slowly, and sinks into a trance.", TRUE, ch, 0, 0, TO_ROOM);
}

/* ------------------------------------------------------------------------
 * Abundant step
 * ------------------------------------------------------------------------ */

/* step [direction] */
ACMD(do_step)
{
  if (IS_NPC(ch) || !can_use_ability(ch, SKILL_ABUNDANT_STEP))
    return;
  if (ROOM_FLAGGED(IN_ROOM(ch), ROOM_NOMAGIC)) {
    send_to_char(ch, "Something here holds you in place.\r\n");
    return;
  }

  if (dimension_door(ch, argument)) {
    spend_ability(ch, SKILL_ABUNDANT_STEP);
    WAIT_STATE(ch, PULSE_VIOLENCE);
  }
}

/* ------------------------------------------------------------------------
 * Turning undead
 * ------------------------------------------------------------------------ */

/* The most powerful undead that a check can turn, from the SRD's table: four
 * levels either side of the turner's own. */
static int turning_limit(int level, int check)
{
  return level + MAX(-4, MIN(4, (check + 2) / 3 - 4));
}

static void turn_away(struct char_data *ch, struct char_data *victim)
{
  room_rnum room = IN_ROOM(victim);

  act("$N recoils from the light!", FALSE, ch, 0, victim, TO_CHAR);
  act("$N recoils from $n's light!", FALSE, ch, 0, victim, TO_NOTVICT);
  if (!MOB_FLAGGED(victim, MOB_SENTINEL))
    do_flee(victim, NULL, 0, 0);
  /* With nowhere to run to, it cowers. */
  if (!DEAD(victim) && IN_ROOM(victim) == room) {
    act("$N cowers.", FALSE, ch, 0, victim, TO_CHAR);
    act("$N cowers.", FALSE, ch, 0, victim, TO_NOTVICT);
    engage(ch, victim);
    stun_char(victim, dice(1, 4));
  }
}

#define MAX_TURNED 20

ACMD(do_turn)
{
  struct char_data *foes[MAX_TURNED], *foe;
  int count = 0, level, limit, pool, hd, i, turned = 0;

  if (IS_NPC(ch) || !can_use_ability(ch, SKILL_TURN_UNDEAD))
    return;
  if (ROOM_FLAGGED(IN_ROOM(ch), ROOM_PEACEFUL)) {
    send_to_char(ch, "This room just has such a peaceful, easy feeling...\r\n");
    return;
  }

  for (foe = world[IN_ROOM(ch)].people; foe && count < MAX_TURNED; foe = foe->next_in_room)
    if (IS_NPC(foe) && creature_kind(foe) == KIND_UNDEAD && area_target(ch, foe) &&
        !MOB_FLAGGED(foe, MOB_NOKILL))
      foes[count++] = foe;
  if (!count) {
    send_to_char(ch, "There are no undead here to turn.\r\n");
    return;
  }

  spend_ability(ch, SKILL_TURN_UNDEAD);
  use_action(ch);
  WAIT_STATE(ch, PULSE_VIOLENCE);
  send_to_char(ch, "You hold up your holy symbol, and light pours from it!\r\n");
  act("$n holds up a holy symbol, and light pours from it!", FALSE, ch, 0, 0, TO_ROOM);

  /* A paladin turns as a cleric three levels lower would. */
  level = MAX(1, effective_level(GET_LEVEL(ch)) - 3);
  limit = turning_limit(level, roll_d20() + ability_mod(GET_CHA(ch)));
  pool = dice(2, 6) + level + ability_mod(GET_CHA(ch));

  begin_rescue_action();
  for (i = 0; i < count; i++) {
    foe = foes[i];
    if (DEAD(ch) || IN_ROOM(foe) != IN_ROOM(ch) || DEAD(foe))
      continue;
    hd = effective_level(GET_LEVEL(foe));
    if (hd > limit || hd > pool) {
      engage(ch, foe);
      continue;
    }
    pool -= hd;
    turned++;
    if (level >= 2 * hd)
      damage(ch, foe, GET_HIT(foe) - DEATH_HP, SKILL_TURN_UNDEAD);
    else
      turn_away(ch, foe);
  }
  end_rescue_action();
  if (!turned)
    send_to_char(ch, "It is not enough. They come on.\r\n");
}

/* ------------------------------------------------------------------------
 * What a half-dragon and an aasimar can do to a whole room
 * ------------------------------------------------------------------------ */

/* Would daylight burn victim? */
static bool fears_daylight(struct char_data *victim)
{
  return IS_EVIL(victim) || creature_kind(victim) == KIND_UNDEAD;
}

/* firebreath, or daylight */
ACMD(do_burst)
{
  struct char_data *foe, *next;
  bool fire = (subcmd == SCMD_BREATHE);
  int ability = fire ? SKILL_BREATHE_FIRE : SKILL_DAYLIGHT, e, dc, dam;

  if (IS_NPC(ch) || !can_use_ability(ch, ability))
    return;
  if (ROOM_FLAGGED(IN_ROOM(ch), ROOM_PEACEFUL)) {
    send_to_char(ch, "This room just has such a peaceful, easy feeling...\r\n");
    return;
  }

  for (foe = world[IN_ROOM(ch)].people; foe; foe = foe->next_in_room)
    if (area_target(ch, foe) && !MOB_FLAGGED(foe, MOB_NOKILL) && (fire || fears_daylight(foe)))
      break;
  if (!foe) {
    send_to_char(ch, fire ? "There is nobody here to burn.\r\n" :
        "There is nothing here that daylight would hurt.\r\n");
    return;
  }

  spend_ability(ch, ability);
  use_action(ch);
  WAIT_STATE(ch, PULSE_VIOLENCE);
  if (fire) {
    send_to_char(ch, "You draw a deep breath, and let out fire!\r\n");
    act("$n draws a deep breath, and lets out fire!", FALSE, ch, 0, 0, TO_ROOM);
  } else {
    send_to_char(ch, "You raise your hand, and it is noon!\r\n");
    act("$n raises a hand, and it is noon!", FALSE, ch, 0, 0, TO_ROOM);
  }

  e = effective_level(GET_LEVEL(ch));
  dc = 10 + e / 2 + ability_mod(fire ? GET_CON(ch) : GET_CHA(ch));
  dam = dice(1 + e, fire ? 6 : 8);

  begin_rescue_action();
  for (foe = world[IN_ROOM(ch)].people; foe; foe = next) {
    next = foe->next_in_room;
    if (!area_target(ch, foe) || MOB_FLAGGED(foe, MOB_NOKILL) || (!fire && !fears_daylight(foe)))
      continue;
    damage(ch, foe, save_for_damage(foe, dam, SAVE_REF, dc, ability, TRUE), ability);
    if (DEAD(ch))
      break;
  }
  end_rescue_action();
}

/**
 * @file test_combat.c
 * Unit tests for the attack roll and damage in src/fight.c and the saving
 * throws in src/magic.c.
 */

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "class.h"
#include "fight.h"
#include "constants.h"
#include "db.h"
#include "race.h"
#include "spells.h"

extern FILE *logfile;

static struct char_data ch;
static struct player_special_data specials;
static struct obj_data weapon;
static int resists;   /* The DAMAGE_ type everyone resists. */

void setUp(void)
{
    logfile = stderr;
    memset(&ch, 0, sizeof(ch));
    resists = DAMAGE_NONE;
    memset(&specials, 0, sizeof(specials));
    memset(&weapon, 0, sizeof(weapon));
    GET_OBJ_TYPE(&weapon) = ITEM_WEAPON;
    GET_OBJ_VAL(&weapon, 0) = CRIT_20_X3;
    GET_OBJ_VAL(&weapon, 1) = 2;
    GET_OBJ_VAL(&weapon, 2) = 6;
    ch.player_specials = &specials;
    ch.aff_abils.str = 11;
    ch.aff_abils.dex = 11;
    GET_POS(&ch) = POS_STANDING;
    GET_CLASS(&ch) = CLASS_WARRIOR;
    GET_LEVEL(&ch) = 1;
    GET_AC(&ch) = 100;
}

void tearDown(void) { logfile = NULL; }

void test_unarmored_is_ten(void)
{
    TEST_ASSERT_EQUAL_INT(10, compute_armor_class(&ch));
}

void test_ten_armor_points_are_one_armor_class(void)
{
    GET_AC(&ch) = 109;
    TEST_ASSERT_EQUAL_INT(10, compute_armor_class(&ch));
    GET_AC(&ch) = 110;
    TEST_ASSERT_EQUAL_INT(11, compute_armor_class(&ch));
}

void test_dexterity_raises_armor_class_while_awake(void)
{
    ch.aff_abils.dex = 18;
    TEST_ASSERT_EQUAL_INT(14, compute_armor_class(&ch));
    ch.aff_abils.dex = 3;
    TEST_ASSERT_EQUAL_INT(6, compute_armor_class(&ch));
    ch.aff_abils.dex = 18;
    GET_POS(&ch) = POS_SLEEPING;
    TEST_ASSERT_EQUAL_INT(10, compute_armor_class(&ch));
}

void test_player_attack_bonus(void)
{
    GET_LEVEL(&ch) = 30;
    ch.aff_abils.str = 17;
    GET_HITROLL(&ch) = 2;
    TEST_ASSERT_EQUAL_INT(21 + 1 + 2, attack_bonus(&ch));
}

/* Intelligence and Wisdom used to count. */
void test_mental_abilities_do_not_help_attacks(void)
{
    ch.aff_abils.intel = 18;
    ch.aff_abils.wis = 18;
    TEST_ASSERT_EQUAL_INT(1, attack_bonus(&ch));
}

void test_monster_attack_bonus_is_its_hitroll(void)
{
    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
    GET_LEVEL(&ch) = 30;
    GET_HITROLL(&ch) = 10;
    TEST_ASSERT_EQUAL_INT(10, attack_bonus(&ch));
}

void test_attack_hits_on_reaching_armor_class(void)
{
    TEST_ASSERT_FALSE(attack_roll_hits(9, 5, 15));
    TEST_ASSERT_TRUE(attack_roll_hits(10, 5, 15));
    TEST_ASSERT_TRUE(attack_roll_hits(11, 5, 15));
}

void test_natural_one_misses_and_twenty_hits(void)
{
    TEST_ASSERT_FALSE(attack_roll_hits(1, 100, 10));
    TEST_ASSERT_TRUE(attack_roll_hits(20, 0, 100));
}

/* The 3.5 modifier. */
void test_strength_damage(void)
{
    ch.aff_abils.str = 9;
    TEST_ASSERT_EQUAL_INT(-1, damage_bonus(&ch));
    ch.aff_abils.str = 11;
    TEST_ASSERT_EQUAL_INT(0, damage_bonus(&ch));
    ch.aff_abils.str = 14;
    TEST_ASSERT_EQUAL_INT(2, damage_bonus(&ch));
    ch.aff_abils.str = 18;
    TEST_ASSERT_EQUAL_INT(4, damage_bonus(&ch));
    ch.aff_abils.str = 19;
    TEST_ASSERT_EQUAL_INT(4, damage_bonus(&ch));
    ch.aff_abils.str = 25;
    TEST_ASSERT_EQUAL_INT(7, damage_bonus(&ch));
    ch.aff_abils.str = 40;
    TEST_ASSERT_EQUAL_INT(15, damage_bonus(&ch));
}

/* One row for every score up to the highest, and no score is worse than the
 * one below it. */
void test_score_tables_reach_the_highest_score(void)
{
    int i;

    for (i = 1; i <= MAX_SCORE; i++) {
        TEST_ASSERT_TRUE(str_app[i].tohit >= str_app[i - 1].tohit);
        TEST_ASSERT_TRUE(str_app[i].todam >= str_app[i - 1].todam);
        TEST_ASSERT_TRUE(str_app[i].carry_w >= str_app[i - 1].carry_w);
        TEST_ASSERT_TRUE(str_app[i].wield_w >= str_app[i - 1].wield_w);
        TEST_ASSERT_TRUE(dex_app[i].defensive >= dex_app[i - 1].defensive);
        TEST_ASSERT_TRUE(dex_app_skill[i].hide >= dex_app_skill[i - 1].hide);
        TEST_ASSERT_TRUE(con_app[i].hitp >= con_app[i - 1].hitp);
        TEST_ASSERT_TRUE(int_app[i].learn >= int_app[i - 1].learn);
        TEST_ASSERT_TRUE(wis_app[i].bonus >= wis_app[i - 1].bonus);
    }
    TEST_ASSERT_EQUAL_INT(15, str_app[MAX_SCORE].tohit);
    TEST_ASSERT_EQUAL_INT(14, dex_app[MAX_SCORE].defensive);
    TEST_ASSERT_EQUAL_INT(50, dex_app_skill[MAX_SCORE].hide);
    TEST_ASSERT_EQUAL_INT(14, con_app[MAX_SCORE].hitp);
    TEST_ASSERT_EQUAL_INT(75, int_app[MAX_SCORE].learn);
    TEST_ASSERT_EQUAL_INT(12, wis_app[MAX_SCORE].bonus);
}

void test_damroll_adds_to_damage(void)
{
    ch.aff_abils.str = 16;
    GET_DAMROLL(&ch) = 2;
    TEST_ASSERT_EQUAL_INT(5, damage_bonus(&ch));
}

/* A monster's level brings its average hit up to 0.8 times the level, or 16. */
void test_level_damage(void)
{
    static const int expected[][2] = { { 1, 0 }, { 5, 1 }, { 10, 5 }, { 20, 13 }, { 50, 13 } };
    struct affected_type curse;
    int i;

    ch.real_abils.str = ch.aff_abils.str = 11;
    GET_LEVEL(&ch) = 20;
    TEST_ASSERT_EQUAL_INT(0, level_damage(&ch));

    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
    ch.mob_specials.damnodice = 1;
    ch.mob_specials.damsizedice = 5;
    for (i = 0; i < 5; i++) {
        GET_LEVEL(&ch) = expected[i][0];
        TEST_ASSERT_EQUAL_INT(expected[i][1], level_damage(&ch));
        TEST_ASSERT_EQUAL_INT(expected[i][1], damage_bonus(&ch));
    }

    /* What a monster has already counts, but a curse or weakness still hurts. */
    GET_DAMROLL(&ch) = 3;
    TEST_ASSERT_EQUAL_INT(10, level_damage(&ch));
    memset(&curse, 0, sizeof(curse));
    curse.location = APPLY_DAMROLL;
    curse.modifier = -1;
    ch.affected = &curse;
    GET_DAMROLL(&ch) = 2;
    ch.aff_abils.str = 9;
    TEST_ASSERT_EQUAL_INT(10, level_damage(&ch));
    TEST_ASSERT_EQUAL_INT(11, damage_bonus(&ch));
    ch.affected = NULL;

    GET_DAMROLL(&ch) = 30;
    TEST_ASSERT_EQUAL_INT(0, level_damage(&ch));

    GET_DAMROLL(&ch) = 0;
    SET_BIT_AR(AFF_FLAGS(&ch), AFF_CHARM);
    TEST_ASSERT_EQUAL_INT(0, level_damage(&ch));
}

void test_damage_dice(void)
{
    int num, size;

    damage_dice(&ch, &num, &size);
    TEST_ASSERT_EQUAL_INT(1, num);
    TEST_ASSERT_EQUAL_INT(3, size);
    GET_EQ(&ch, WEAR_WIELD) = &weapon;
    damage_dice(&ch, &num, &size);
    TEST_ASSERT_EQUAL_INT(2, num);
    TEST_ASSERT_EQUAL_INT(6, size);
}

void test_critical_type_comes_from_the_weapon(void)
{
    TEST_ASSERT_EQUAL_STRING("20/x2", char_crit_type(&ch)->name);
    GET_EQ(&ch, WEAR_WIELD) = &weapon;
    TEST_ASSERT_EQUAL_INT(20, char_crit_type(&ch)->threat);
    TEST_ASSERT_EQUAL_INT(3, char_crit_type(&ch)->multiplier);
}

/* Objects saved by the stock game can hold anything in value 0. */
void test_unknown_critical_type_is_the_plain_one(void)
{
    GET_OBJ_VAL(&weapon, 0) = 50;
    TEST_ASSERT_EQUAL_STRING("20/x2", weapon_crit_type(&weapon)->name);
    GET_OBJ_VAL(&weapon, 0) = -3;
    TEST_ASSERT_EQUAL_STRING("20/x2", weapon_crit_type(&weapon)->name);
}

void test_player_save_bonus(void)
{
    GET_LEVEL(&ch) = 10;
    ch.aff_abils.con = 14;
    ch.aff_abils.dex = 9;
    ch.aff_abils.wis = 11;
    GET_SAVE(&ch, SAVING_WILL) = 2;
    TEST_ASSERT_EQUAL_INT(7 + 2, save_bonus(&ch, SAVING_FORT));
    TEST_ASSERT_EQUAL_INT(4 - 1, save_bonus(&ch, SAVING_REFLEX));
    TEST_ASSERT_EQUAL_INT(4 + 2, save_bonus(&ch, SAVING_WILL));
}

void test_monster_saves_are_half_its_level(void)
{
    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
    GET_LEVEL(&ch) = 30;
    ch.aff_abils.con = ch.aff_abils.wis = 11;
    TEST_ASSERT_EQUAL_INT(15, save_bonus(&ch, SAVING_FORT));
    TEST_ASSERT_EQUAL_INT(15, save_bonus(&ch, SAVING_REFLEX));
    TEST_ASSERT_EQUAL_INT(15, save_bonus(&ch, SAVING_WILL));
}

void test_spell_difficulty_uses_the_casting_ability(void)
{
    ch.aff_abils.intel = 16;
    ch.aff_abils.wis = 12;
    GET_CLASS(&ch) = CLASS_MAGIC_USER;
    TEST_ASSERT_EQUAL_INT(10 + 5 + 3, spell_save_dc(&ch, 10));
    GET_CLASS(&ch) = CLASS_CLERIC;
    TEST_ASSERT_EQUAL_INT(10 + 5 + 1, spell_save_dc(&ch, 10));
    GET_CLASS(&ch) = CLASS_WARRIOR;
    TEST_ASSERT_EQUAL_INT(10 + 5 + 3, spell_save_dc(&ch, 10));
}

void test_save_succeeds_on_reaching_the_difficulty(void)
{
    TEST_ASSERT_FALSE(save_roll_succeeds(9, 5, 15));
    TEST_ASSERT_TRUE(save_roll_succeeds(10, 5, 15));
    TEST_ASSERT_FALSE(save_roll_succeeds(1, 100, 10));
    TEST_ASSERT_TRUE(save_roll_succeeds(20, 0, 100));
}

/* World and player files keep the five stock saves, where lower is better. */
void test_file_applies_convert_to_the_three_saves(void)
{
    int loc;

    TEST_ASSERT_EQUAL_INT(APPLY_SAVING_FORT, APPLY_FROM_FILE(20));
    TEST_ASSERT_EQUAL_INT(APPLY_SAVING_WILL, APPLY_FROM_FILE(21));
    TEST_ASSERT_EQUAL_INT(APPLY_SAVING_FORT, APPLY_FROM_FILE(22));
    TEST_ASSERT_EQUAL_INT(APPLY_SAVING_REFLEX, APPLY_FROM_FILE(23));
    TEST_ASSERT_EQUAL_INT(APPLY_SAVING_WILL, APPLY_FROM_FILE(24));
    for (loc = 0; loc < NUM_APPLIES; loc++)
        TEST_ASSERT_EQUAL_INT(loc, APPLY_FROM_FILE(APPLY_TO_FILE(loc)));
    TEST_ASSERT_EQUAL_INT(2, FILE_APPLY_MODIFIER(24, -2));

    /* The bonuses come after the stock numbers, and nothing comes after them. */
    TEST_ASSERT_EQUAL_INT(APPLY_SPELL_POWER, APPLY_FROM_FILE(25));
    TEST_ASSERT_EQUAL_INT(APPLY_CRIT_GUARD, APPLY_FROM_FILE(38));
    TEST_ASSERT_EQUAL_INT(APPLY_NONE, APPLY_FROM_FILE(39));
    TEST_ASSERT_EQUAL_INT(APPLY_NONE, APPLY_FROM_FILE(-1));
    TEST_ASSERT_EQUAL_INT(5, FILE_APPLY_MODIFIER(25, 5));
    TEST_ASSERT_EQUAL_INT(2, FILE_APPLY_MODIFIER(APPLY_DAMROLL, 2));
}

/* Stands in for race.c, where no race resists anything yet. */
bool race_resists(const struct char_data *who, int damage_type)
{
    (void)who;
    return damage_type != DAMAGE_NONE && damage_type == resists;
}

void test_spells_have_damage_types(void)
{
    TEST_ASSERT_EQUAL_INT(DAMAGE_FIRE, spell_damage_type(SPELL_BURNING_HANDS));
    TEST_ASSERT_EQUAL_INT(DAMAGE_FIRE, spell_damage_type(SPELL_FIREBALL));
    TEST_ASSERT_EQUAL_INT(DAMAGE_FIRE, spell_damage_type(SPELL_SCORCHING_RAY));
    TEST_ASSERT_EQUAL_INT(DAMAGE_FIRE, spell_damage_type(SPELL_FLAME_STRIKE));
    TEST_ASSERT_EQUAL_INT(DAMAGE_FIRE, spell_damage_type(SPELL_FIRE_SHIELD));
    TEST_ASSERT_EQUAL_INT(DAMAGE_COLD, spell_damage_type(SPELL_ICE_SHIELD));
    TEST_ASSERT_EQUAL_INT(DAMAGE_LIGHTNING, spell_damage_type(SPELL_STORM_SHIELD));
    TEST_ASSERT_EQUAL_INT(DAMAGE_HOLY, spell_damage_type(SPELL_SPIRIT_GUARDIANS));
    TEST_ASSERT_EQUAL_INT(DAMAGE_HOLY, spell_damage_type(SPELL_HOLY_WORD));
    TEST_ASSERT_EQUAL_INT(DAMAGE_HOLY, spell_damage_type(SKILL_TURN_UNDEAD));
    TEST_ASSERT_EQUAL_INT(DAMAGE_NONE, spell_damage_type(SPELL_DISINTEGRATE));
    TEST_ASSERT_EQUAL_INT(DAMAGE_COLD, spell_damage_type(SPELL_CHILL_TOUCH));
    TEST_ASSERT_EQUAL_INT(DAMAGE_COLD, spell_damage_type(SPELL_ICE_STORM));
    TEST_ASSERT_EQUAL_INT(DAMAGE_LIGHTNING, spell_damage_type(SPELL_SHOCKING_GRASP));
    TEST_ASSERT_EQUAL_INT(DAMAGE_LIGHTNING, spell_damage_type(SPELL_LIGHTNING_BOLT));
    TEST_ASSERT_EQUAL_INT(DAMAGE_LIGHTNING, spell_damage_type(SPELL_CALL_LIGHTNING));
    TEST_ASSERT_EQUAL_INT(DAMAGE_LIGHTNING, spell_damage_type(SPELL_CHAIN_LIGHTNING));
    TEST_ASSERT_EQUAL_INT(DAMAGE_POISON, spell_damage_type(SPELL_POISON));
    TEST_ASSERT_EQUAL_INT(DAMAGE_DEATH, spell_damage_type(SPELL_ENERGY_DRAIN));
    TEST_ASSERT_EQUAL_INT(DAMAGE_DEATH, spell_damage_type(SPELL_HARM));
    TEST_ASSERT_EQUAL_INT(DAMAGE_NONE, spell_damage_type(SPELL_MAGIC_MISSILE));
    TEST_ASSERT_EQUAL_INT(DAMAGE_NONE, spell_damage_type(SPELL_COLOR_SPRAY));
    TEST_ASSERT_EQUAL_INT(DAMAGE_NONE, spell_damage_type(SPELL_EARTHQUAKE));
    TEST_ASSERT_EQUAL_INT(DAMAGE_NONE, spell_damage_type(SPELL_SMITE));
    TEST_ASSERT_EQUAL_INT(DAMAGE_DEATH, spell_damage_type(SPELL_POWER_WORD_KILL));
}

void test_a_monsters_type_counts_only_without_a_weapon(void)
{
    ch.mob_specials.damage_type = DAMAGE_FIRE;
    TEST_ASSERT_EQUAL_INT(DAMAGE_NONE, attack_damage_type(&ch, TYPE_HIT)); /* A player. */

    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
    TEST_ASSERT_EQUAL_INT(DAMAGE_FIRE, attack_damage_type(&ch, TYPE_HIT));
    TEST_ASSERT_EQUAL_INT(DAMAGE_FIRE, attack_damage_type(&ch, TYPE_CLAW));
    TEST_ASSERT_EQUAL_INT(DAMAGE_NONE, attack_damage_type(&ch, SKILL_KICK));
    TEST_ASSERT_EQUAL_INT(DAMAGE_NONE, attack_damage_type(&ch, TYPE_BLEEDING));
    TEST_ASSERT_EQUAL_INT(DAMAGE_COLD, attack_damage_type(&ch, SPELL_CHILL_TOUCH));

    GET_EQ(&ch, WEAR_WIELD) = &weapon;
    TEST_ASSERT_EQUAL_INT(DAMAGE_NONE, attack_damage_type(&ch, TYPE_SLASH));
}

void test_resisting_a_type_halves_it(void)
{
    resists = DAMAGE_FIRE;
    TEST_ASSERT_EQUAL_INT(10, resisted_damage(&ch, 21, DAMAGE_FIRE));
    TEST_ASSERT_EQUAL_INT(21, resisted_damage(&ch, 21, DAMAGE_COLD));
    TEST_ASSERT_EQUAL_INT(21, resisted_damage(&ch, 21, DAMAGE_NONE));
    TEST_ASSERT_EQUAL_INT(1, resisted_damage(&ch, 1, DAMAGE_FIRE));
    TEST_ASSERT_EQUAL_INT(0, resisted_damage(&ch, 0, DAMAGE_FIRE));
    TEST_ASSERT_EQUAL_INT(-20, resisted_damage(&ch, -20, DAMAGE_FIRE)); /* Healing. */
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_unarmored_is_ten);
    RUN_TEST(test_ten_armor_points_are_one_armor_class);
    RUN_TEST(test_dexterity_raises_armor_class_while_awake);
    RUN_TEST(test_player_attack_bonus);
    RUN_TEST(test_mental_abilities_do_not_help_attacks);
    RUN_TEST(test_monster_attack_bonus_is_its_hitroll);
    RUN_TEST(test_attack_hits_on_reaching_armor_class);
    RUN_TEST(test_natural_one_misses_and_twenty_hits);
    RUN_TEST(test_strength_damage);
    RUN_TEST(test_score_tables_reach_the_highest_score);
    RUN_TEST(test_damroll_adds_to_damage);
    RUN_TEST(test_level_damage);
    RUN_TEST(test_damage_dice);
    RUN_TEST(test_critical_type_comes_from_the_weapon);
    RUN_TEST(test_unknown_critical_type_is_the_plain_one);
    RUN_TEST(test_player_save_bonus);
    RUN_TEST(test_monster_saves_are_half_its_level);
    RUN_TEST(test_spell_difficulty_uses_the_casting_ability);
    RUN_TEST(test_save_succeeds_on_reaching_the_difficulty);
    RUN_TEST(test_file_applies_convert_to_the_three_saves);
    RUN_TEST(test_spells_have_damage_types);
    RUN_TEST(test_a_monsters_type_counts_only_without_a_weapon);
    RUN_TEST(test_resisting_a_type_halves_it);
    return UNITY_END();
}

/**
 * @file test_handler.c
 * Unit tests for innate-affect handling in src/handler.c.
 *
 * A mob's own AFF flags are a source of those flags, like a spell or a worn
 * item, and unlike those two they do not go away while the mob lives.  The
 * bookkeeping in affect_modify_ar() has to leave them alone when some other
 * source is withdrawn, without ever handing back a flag the game took off on
 * purpose.  These tests pin both halves of that.
 */

#include "unity.h"

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "constants.h"
#include "db.h"
#include "handler.h"
#include "spells.h"

#include <string.h>

extern FILE *logfile;

static struct char_data ch;

void setUp(void)
{
    logfile = stderr;

    memset(&ch, 0, sizeof(ch));
    IN_ROOM(&ch) = NOWHERE;
    GET_POS(&ch) = POS_STANDING;
    GET_MOB_RNUM(&ch) = NOBODY;
}

void tearDown(void)
{
    while (ch.affected)
        affect_remove(&ch, ch.affected);

    logfile = NULL;
}

/* Make ch a mob carrying `flag` both in its live flags and in the set it was
 * created with -- i.e. a mob whose mob file sets that flag. */
static void make_innate_mob(int flag)
{
    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
    SET_BIT_AR(AFF_FLAGS(&ch), flag);
    SET_BIT_AR(GET_INNATE_AFF(&ch), flag);
}

/* Land a spell on ch whose bitvector carries `flag`, then let it expire. */
static void apply_and_expire_spell(int flag)
{
    struct affected_type af;

    new_affect(&af);
    af.spell = SPELL_SANCTUARY;
    af.duration = 4;
    SET_BIT_AR(af.bitvector, flag);

    affect_to_char(&ch, &af);
    TEST_ASSERT_TRUE(AFF_FLAGGED(&ch, flag));

    affect_from_char(&ch, SPELL_SANCTUARY);
}

/* An expiring spell must not take an innate flag with it.  This is the
 * reported bug: sanctuary a mob that already has sanctuary from its mob file,
 * wait for the spell to fade, and the mob used to be left without it. */
static void test_innate_flag_survives_expiring_spell(void)
{
    make_innate_mob(AFF_SANCTUARY);
    apply_and_expire_spell(AFF_SANCTUARY);

    TEST_ASSERT_TRUE(AFF_FLAGGED(&ch, AFF_SANCTUARY));
}

/* Same shape, via equipment rather than a spell. */
static void test_innate_flag_survives_removed_equipment(void)
{
    struct obj_data obj;
    int j;

    make_innate_mob(AFF_SANCTUARY);

    memset(&obj, 0, sizeof(obj));
    IN_ROOM(&obj) = NOWHERE;
    obj.worn_on = NOWHERE;
    for (j = 0; j < MAX_OBJ_AFFECT; j++)
        obj.affected[j].location = APPLY_NONE;
    SET_BIT_AR(GET_OBJ_AFFECT(&obj), AFF_SANCTUARY);

    /* equip_char() bails out quietly on a badly built object, which would
     * leave the rest of this test asserting nothing. */
    equip_char(&ch, &obj, WEAR_BODY);
    TEST_ASSERT_EQUAL_PTR(&obj, GET_EQ(&ch, WEAR_BODY));
    TEST_ASSERT_TRUE(AFF_FLAGGED(&ch, AFF_SANCTUARY));

    TEST_ASSERT_EQUAL_PTR(&obj, unequip_char(&ch, WEAR_BODY));

    TEST_ASSERT_TRUE(AFF_FLAGGED(&ch, AFF_SANCTUARY));
}

/* A flag the mob was not created with is ordinary bookkeeping and still goes
 * away when its source does. */
static void test_non_innate_flag_is_removed(void)
{
    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);

    apply_and_expire_spell(AFF_SANCTUARY);

    TEST_ASSERT_FALSE(AFF_FLAGGED(&ch, AFF_SANCTUARY));
}

/* The regression the snapshot exists to prevent.  %transform% leaves a mob
 * wearing another prototype's flags while GET_MOB_RNUM() still names the one
 * it was loaded from; reading innateness back out of the prototype would call
 * a flag innate that this mob never had, and an expiring spell would then
 * leave it set for good.  The set the mob was created with is what counts. */
static void test_flag_absent_from_creation_set_is_removed(void)
{
    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
    GET_MOB_RNUM(&ch) = 0;              /* a real rnum, wrong prototype */

    apply_and_expire_spell(AFF_SANCTUARY);

    TEST_ASSERT_FALSE(AFF_FLAGGED(&ch, AFF_SANCTUARY));
}

/* AFF_INVISIBLE and AFF_HIDE are the exception: the game reveals a mob by
 * taking them off, so a revealed mob has to stay revealed even though its mob
 * file sets the bit. */
static void test_innate_invisibility_is_still_removed(void)
{
    make_innate_mob(AFF_INVISIBLE);
    apply_and_expire_spell(AFF_INVISIBLE);

    TEST_ASSERT_FALSE(AFF_FLAGGED(&ch, AFF_INVISIBLE));
}

static void test_innate_hide_is_still_removed(void)
{
    make_innate_mob(AFF_HIDE);
    apply_and_expire_spell(AFF_HIDE);

    TEST_ASSERT_FALSE(AFF_FLAGGED(&ch, AFF_HIDE));
}

/* Players have no creation set to be innate from. */
static void test_player_flags_are_never_innate(void)
{
    SET_BIT_AR(AFF_FLAGS(&ch), AFF_SANCTUARY);
    SET_BIT_AR(GET_INNATE_AFF(&ch), AFF_SANCTUARY);   /* must be ignored */

    apply_and_expire_spell(AFF_SANCTUARY);

    TEST_ASSERT_FALSE(AFF_FLAGGED(&ch, AFF_SANCTUARY));
}

/* Declining to drop a flag must not disturb the rest of the affect, and an
 * unrelated flag riding the same affect still goes away. */
static void test_other_flags_on_the_same_affect_still_drop(void)
{
    struct affected_type af;

    make_innate_mob(AFF_SANCTUARY);

    new_affect(&af);
    af.spell = SPELL_SANCTUARY;
    af.duration = 4;
    SET_BIT_AR(af.bitvector, AFF_SANCTUARY);
    SET_BIT_AR(af.bitvector, AFF_DETECT_INVIS);

    affect_to_char(&ch, &af);
    TEST_ASSERT_TRUE(AFF_FLAGGED(&ch, AFF_DETECT_INVIS));

    affect_from_char(&ch, SPELL_SANCTUARY);

    TEST_ASSERT_TRUE(AFF_FLAGGED(&ch, AFF_SANCTUARY));
    TEST_ASSERT_FALSE(AFF_FLAGGED(&ch, AFF_DETECT_INVIS));
}

/* Bonuses from items add up, count to a limit, and go away with the item. */
static void test_item_bonuses_add_up_to_a_limit(void)
{
    struct obj_data one, two;

    memset(&one, 0, sizeof(one));
    IN_ROOM(&one) = NOWHERE;
    one.worn_on = NOWHERE;
    one.affected[0].location = APPLY_SPELL_POWER;
    one.affected[0].modifier = 12;
    one.affected[1].location = APPLY_CRIT_GUARD;
    one.affected[1].modifier = -25;
    two = one;

    equip_char(&ch, &one, WEAR_BODY);
    TEST_ASSERT_EQUAL_INT(12, apply_bonus(&ch, APPLY_SPELL_POWER));
    TEST_ASSERT_EQUAL_INT(0, apply_bonus(&ch, APPLY_CRIT_GUARD));
    TEST_ASSERT_EQUAL_INT(0, apply_bonus(&ch, APPLY_FIRE_POWER));

    equip_char(&ch, &two, WEAR_HEAD);
    TEST_ASSERT_EQUAL_INT(20, apply_bonus(&ch, APPLY_SPELL_POWER));

    /* What was above the limit is not lost. */
    unequip_char(&ch, WEAR_BODY);
    TEST_ASSERT_EQUAL_INT(12, apply_bonus(&ch, APPLY_SPELL_POWER));
    unequip_char(&ch, WEAR_HEAD);
    TEST_ASSERT_EQUAL_INT(0, apply_bonus(&ch, APPLY_SPELL_POWER));

    TEST_ASSERT_EQUAL_STRING("%", apply_unit(APPLY_SPELL_POWER));
    TEST_ASSERT_EQUAL_STRING("", apply_unit(APPLY_TOUGHNESS));
    TEST_ASSERT_EQUAL_STRING("", apply_unit(APPLY_STR));
}

static struct obj_data *new_item(bool newbie)
{
    struct obj_data *obj;

    CREATE(obj, struct obj_data, 1);
    obj->item_number = NOTHING;
    IN_ROOM(obj) = NOWHERE;
    obj->worn_on = NOWHERE;
    obj->short_description = "a test item";
    GET_OBJ_TYPE(obj) = ITEM_CONTAINER;
    if (newbie)
        SET_BIT_AR(GET_OBJ_EXTRA(obj), ITEM_NEWBIE);
    obj->next = object_list;
    object_list = obj;
    return obj;
}

/* Newbie-only items go at the limit, wherever they are, and nothing else does. */
static void test_newbie_items_dissolve_at_the_limit(void)
{
    struct obj_data *worn = new_item(TRUE), *bag = new_item(FALSE);
    struct obj_data *newbie_bag = new_item(TRUE), *kept = new_item(FALSE);

    worn->affected[0].location = APPLY_HITROLL;
    worn->affected[0].modifier = 3;
    GET_LEVEL(&ch) = NEWBIE_LEVEL_LIMIT - 1;
    equip_char(&ch, worn, WEAR_BODY);
    TEST_ASSERT_EQUAL_PTR(worn, GET_EQ(&ch, WEAR_BODY));
    TEST_ASSERT_EQUAL_INT(3, GET_HITROLL(&ch));
    obj_to_char(bag, &ch);
    obj_to_obj(newbie_bag, bag);
    obj_to_obj(kept, newbie_bag);

    dissolve_newbie_items(&ch);
    TEST_ASSERT_EQUAL_PTR(worn, GET_EQ(&ch, WEAR_BODY));
    TEST_ASSERT_EQUAL_PTR(newbie_bag, bag->contains);

    GET_LEVEL(&ch) = NEWBIE_LEVEL_LIMIT;
    dissolve_newbie_items(&ch);
    TEST_ASSERT_NULL(GET_EQ(&ch, WEAR_BODY));
    TEST_ASSERT_EQUAL_INT(0, GET_HITROLL(&ch));
    TEST_ASSERT_NULL(bag->contains);
    /* What was in the newbie-only bag is saved. */
    TEST_ASSERT_EQUAL_PTR(kept, ch.carrying);
    TEST_ASSERT_EQUAL_PTR(bag, kept->next_content);

    extract_obj(kept);
    extract_obj(bag);
}

/* Staff and monsters keep them, whatever their level. */
static void test_staff_and_monsters_keep_newbie_items(void)
{
    struct obj_data *obj = new_item(TRUE);

    equip_char(&ch, obj, WEAR_BODY);
    GET_LEVEL(&ch) = LVL_IMMORT;
    dissolve_newbie_items(&ch);
    TEST_ASSERT_EQUAL_PTR(obj, GET_EQ(&ch, WEAR_BODY));

    GET_LEVEL(&ch) = NEWBIE_LEVEL_LIMIT;
    SET_BIT_AR(MOB_FLAGS(&ch), MOB_ISNPC);
    dissolve_newbie_items(&ch);
    TEST_ASSERT_EQUAL_PTR(obj, GET_EQ(&ch, WEAR_BODY));

    extract_obj(obj);
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_innate_flag_survives_expiring_spell);
    RUN_TEST(test_innate_flag_survives_removed_equipment);
    RUN_TEST(test_non_innate_flag_is_removed);
    RUN_TEST(test_flag_absent_from_creation_set_is_removed);
    RUN_TEST(test_innate_invisibility_is_still_removed);
    RUN_TEST(test_innate_hide_is_still_removed);
    RUN_TEST(test_player_flags_are_never_innate);
    RUN_TEST(test_other_flags_on_the_same_affect_still_drop);
    RUN_TEST(test_item_bonuses_add_up_to_a_limit);
    RUN_TEST(test_newbie_items_dissolve_at_the_limit);
    RUN_TEST(test_staff_and_monsters_keep_newbie_items);

    return UNITY_END();
}

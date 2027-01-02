/**
 * @file test_stubs.c
 * Stub definitions used by unit-test binaries.
 *
 * Every function here is declared __attribute__((weak)) so that a real
 * definition provided by a compiled source file (e.g. class.c providing
 * parse_class(), interpreter.c providing is_abbrev()) automatically wins
 * over the stub at link time.
 *
 * Global-variable stubs are plain definitions (zero-initialised by the
 * C standard for translation-unit scope).  They satisfy the extern
 * declarations in mud headers without conflicting with any source file
 * that is deliberately excluded from the test build.
 */

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "db.h"
#include "handler.h"
#include "interpreter.h"
#include "class.h"
#include "dg_scripts.h"
#include "dg_event.h"
#include "fight.h"
#include "protocol.h"
#include "teleport.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* =========================================================
 * Global variable stubs
 * ========================================================= */

/* comm.c */
FILE                      *logfile          = NULL;  /* tests init to stderr in setUp */
struct descriptor_data    *descriptor_list  = NULL;
int                        no_specials      = 0;
int                        circle_restrict  = 0;
unsigned long              pulse            = 0;

/* db.c */
struct room_data          *world            = NULL;
room_rnum                  top_of_world     = 0;
struct weather_data        weather_info;          /* zero-init */
struct char_data          *character_list   = NULL;
struct index_data         *mob_index        = NULL;
struct index_data         *obj_index        = NULL;
mob_rnum                   top_of_mobt      = 0;
obj_rnum                   top_of_objt      = 0;
char                      *motd             = NULL;
char                      *imotd            = NULL;
char                      *GREETINGS        = NULL;
char                      *background       = NULL;
struct happyhour           happy_data;             /* zero-init */
struct player_index_element *player_table   = NULL;
struct player_special_data dummy_mob;              /* zero-init */
struct config_data         config_info;            /* zero-init */
time_t                     motdmod          = 0;
time_t                     newsmod          = 0;

/* interpreter needs some start-room rnum stubs */
room_rnum r_mortal_start_room = 0;
room_rnum r_immort_start_room = 0;
room_rnum r_frozen_start_room = 0;

/* config.c */
int selfdelete_fastwipe = 0;

/* constants.c – only needed when class.c is NOT in the build */
__attribute__((weak)) const struct con_app_type con_app[MAX_SCORE + 1];
__attribute__((weak)) const struct wis_app_type wis_app[MAX_SCORE + 1];

/* class.c – only needed when class.c is NOT in the build */
__attribute__((weak)) const char *class_menu = "";
__attribute__((weak)) const char *pc_class_types[] = { "\n" };

/* =========================================================
 * Function stubs  (all weak so the real implementation wins)
 * ========================================================= */

/* ---------- comm.c ---------- */
__attribute__((weak))
size_t send_to_char(struct char_data *ch, const char *messg, ...)
{ (void)ch; (void)messg; return 0; }

__attribute__((weak))
void send_to_room(room_rnum room, const char *messg, ...)
{ (void)room; (void)messg; }

__attribute__((weak))
char *act(const char *str, int hide_invisible, struct char_data *ch,
          struct obj_data *obj, void *vict_obj, int type)
{ (void)str; (void)hide_invisible; (void)ch;
  (void)obj; (void)vict_obj; (void)type; return NULL; }

__attribute__((weak))
void write_to_q(const char *txt, struct txt_q *queue, int aliased)
{ (void)txt; (void)queue; (void)aliased; }

__attribute__((weak))
size_t write_to_output(struct descriptor_data *d, const char *txt, ...)
{ (void)d; (void)txt; return 0; }

__attribute__((weak))
size_t vwrite_to_output(struct descriptor_data *d, const char *fmt, va_list args)
{ (void)d; (void)fmt; (void)args; return 0; }

__attribute__((weak))
void echo_off(struct descriptor_data *d) { (void)d; }

__attribute__((weak))
void echo_on(struct descriptor_data *d) { (void)d; }

/* ---------- modify.c ---------- */
__attribute__((weak))
void page_string(struct descriptor_data *d, char *str, int keep_internal)
{ (void)d; (void)str; (void)keep_internal; }

__attribute__((weak))
void parse_tab(char *str) { (void)str; }

__attribute__((weak))
void string_abort(struct descriptor_data *d) { (void)d; }

__attribute__((weak))
void clear_pager(struct descriptor_data *d) { (void)d; }

__attribute__((weak))
void close_descriptor_editors(struct descriptor_data *d) { (void)d; }

/* ---------- oasis.c ---------- */
__attribute__((weak))
void cleanup_olc(struct descriptor_data *d, byte cleanup_type)
{ (void)d; (void)cleanup_type; }

/* ---------- handler.c ---------- */
__attribute__((weak))
bool affected_by_spell(struct char_data *ch, int spell)
{ (void)ch; (void)spell; return FALSE; }

__attribute__((weak))
void affect_from_char(struct char_data *ch, int type)
{ (void)ch; (void)type; }

__attribute__((weak))
void extract_char(struct char_data *ch) { (void)ch; }

__attribute__((weak))
void extract_char_final(struct char_data *ch) { (void)ch; }

__attribute__((weak))
void char_from_room(struct char_data *ch) { (void)ch; }

__attribute__((weak))
void char_to_room(struct char_data *ch, room_rnum room)
{ (void)ch; (void)room; }

__attribute__((weak))
void free_char(struct char_data *ch) { (void)ch; }

/* ---------- interpreter.c ---------- */
__attribute__((weak))
int is_abbrev(const char *arg1, const char *arg2)
{ (void)arg1; (void)arg2; return 0; }

__attribute__((weak))
int parse_class(char arg)
{ (void)arg; return CLASS_UNDEFINED; }

/* Referenced as a mud_event_index[] callback in mud_event.c. */
__attribute__((weak))
EVENTFUNC(get_protocols)
{ (void)event_obj; return 0; }

/* ---------- class.c ---------- */
__attribute__((weak))
void set_title(struct char_data *ch, char *title) { (void)ch; (void)title; }

__attribute__((weak))
void spell_level(int spell, int chclass, int level)
{ (void)spell; (void)chclass; (void)level; }

/* ---------- players.c ---------- */
__attribute__((weak))
void save_char(struct char_data *ch) { (void)ch; }

__attribute__((weak))
int create_entry(char *name) { (void)name; return 0; }

__attribute__((weak))
int load_char(const char *name, struct char_data *ch)
{ (void)name; (void)ch; return -1; }

__attribute__((weak))
void save_player_index(void) {}

__attribute__((weak))
void remove_player(int pfilepos) { (void)pfilepos; }

__attribute__((weak))
long get_ptable_by_name(const char *name) { (void)name; return -1; }

/* ---------- act.wizard.c ---------- */
__attribute__((weak))
void snoop_check(struct char_data *ch) { (void)ch; }

__attribute__((weak))
void add_llog_entry(struct char_data *ch, int type) { (void)ch; (void)type; }

/* ---------- db.c ---------- */
__attribute__((weak))
room_rnum real_room(room_vnum vnum) { (void)vnum; return NOWHERE; }

__attribute__((weak))
void clear_char(struct char_data *ch) { (void)ch; if (ch) memset(ch, 0, sizeof(*ch)); }

__attribute__((weak))
void reset_char(struct char_data *ch) { (void)ch; }

__attribute__((weak))
void init_char(struct char_data *ch) { (void)ch; }

__attribute__((weak))
void new_mobile_data(struct char_data *ch) { (void)ch; }

__attribute__((weak))
void free_char_from_db(struct char_data *ch) { (void)ch; }

__attribute__((weak))
int Crash_crashsave(struct char_data *ch) { (void)ch; return 1; }

__attribute__((weak))
int Crash_load(struct char_data *ch) { (void)ch; return 0; }

__attribute__((weak))
int Crash_delete_file(char *name) { (void)name; return 0; }

/* ---------- ban.c ---------- */
__attribute__((weak))
int isbanned(char *hostname) { (void)hostname; return 0; }

__attribute__((weak))
int valid_name(char *newname) { (void)newname; return 1; }

/* ---------- mail.c ---------- */
__attribute__((weak))
int has_mail(long recipient) { (void)recipient; return 0; }

/* ---------- improved-edit.c ---------- */
__attribute__((weak))
void send_editor_help(struct descriptor_data *d) { (void)d; }

/* ---------- dg_scripts.c ---------- */
__attribute__((weak))
void add_to_lookup_table(long uid, void *c) { (void)uid; (void)c; }

__attribute__((weak))
void delete_variables(const char *charname) { (void)charname; }

__attribute__((weak))
void read_saved_vars(struct char_data *ch) { (void)ch; }

/* ---------- dg_triggers.c ---------- */
__attribute__((weak))
int greet_mtrigger(struct char_data *actor, int dir)
{ (void)actor; (void)dir; return 1; }

__attribute__((weak))
void greet_memory_mtrigger(struct char_data *actor) { (void)actor; }

__attribute__((weak))
int login_wtrigger(struct room_data *room, struct char_data *actor)
{ (void)room; (void)actor; return 1; }

__attribute__((weak))
int command_mtrigger(struct char_data *actor, char *cmd, char *argument)
{ (void)actor; (void)cmd; (void)argument; return 0; }

__attribute__((weak))
int command_otrigger(struct char_data *actor, char *cmd, char *argument)
{ (void)actor; (void)cmd; (void)argument; return 0; }

__attribute__((weak))
int command_wtrigger(struct char_data *actor, char *cmd, char *argument)
{ (void)actor; (void)cmd; (void)argument; return 0; }

/* ---------- act.informative.c ---------- */
__attribute__((weak))
void look_at_room(struct char_data *ch, int ignore_brief)
{ (void)ch; (void)ignore_brief; }

__attribute__((weak))
void score_line(struct char_data *ch, const char *label, const char *format, ...)
{ (void)ch; (void)label; (void)format; }
__attribute__((weak))
void score_ready(struct char_data *ch, const char *label, int seconds)
{ (void)ch; (void)label; (void)seconds; }

/* ---------- protocol.c ---------- */
__attribute__((weak))
void MXPSendTag(descriptor_t *apDescriptor, const char *apTag)
{ (void)apDescriptor; (void)apTag; }

__attribute__((weak))
void AddRecentPlayer(char *charname, char *host, bool newplr, bool cpover)
{ (void)charname; (void)host; (void)newplr; (void)cpover; }

/* ---------- OLC parse functions ---------- */
__attribute__((weak))
void aedit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak))
void cedit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak))
void hedit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak))
void ibtedit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak))
void medit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak))
void msgedit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak))
void oedit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak))
void prefedit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak))
void qedit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak))
void redit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak))
void sedit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak))
void trigedit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak))
void zedit_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }

/* ---------- ACMD stubs for all do_* functions ----------
 * These are function-pointer entries in the cmd_info[] table in interpreter.c.
 * The table is DATA (not called at test time), but the linker still requires
 * every symbol to resolve.  Weak stubs satisfy the linker; the real do_*
 * implementations would override them if act*.c were compiled. */

#define STUB_ACMD(name) \
  __attribute__((weak)) ACMD(name) { (void)ch; (void)argument; (void)cmd; (void)subcmd; }

STUB_ACMD(do_action)
STUB_ACMD(do_advance)
STUB_ACMD(do_areas)
STUB_ACMD(do_assist)
STUB_ACMD(do_astat)
STUB_ACMD(do_at)
STUB_ACMD(do_attach)
STUB_ACMD(do_backstab)
STUB_ACMD(do_circle)
STUB_ACMD(do_disarm)
STUB_ACMD(do_execute)
STUB_ACMD(do_feint)
STUB_ACMD(do_second_wind)
STUB_ACMD(do_taunt)
STUB_ACMD(do_trick)
STUB_ACMD(do_turn)
STUB_ACMD(do_vanish)
STUB_ACMD(do_poison)
STUB_ACMD(do_sharpen)
STUB_ACMD(do_treat)
STUB_ACMD(do_ban)
STUB_ACMD(do_bandage)
STUB_ACMD(do_bash)
STUB_ACMD(do_bloodprice)
STUB_ACMD(do_cast)
STUB_ACMD(do_changelog)
STUB_ACMD(do_checkloadstatus)
STUB_ACMD(do_commands)
STUB_ACMD(do_consider)
STUB_ACMD(do_copyover)
STUB_ACMD(do_date)
STUB_ACMD(do_dc)
STUB_ACMD(do_detach)
STUB_ACMD(do_diagnose)
STUB_ACMD(do_dig)
STUB_ACMD(do_display)
STUB_ACMD(do_improve)
STUB_ACMD(do_drink)
STUB_ACMD(do_drop)
STUB_ACMD(do_eat)
STUB_ACMD(do_echo)
STUB_ACMD(do_enter)
STUB_ACMD(do_equipment)
STUB_ACMD(do_examine)
STUB_ACMD(do_exits)
STUB_ACMD(do_export_zone)
STUB_ACMD(do_file)
STUB_ACMD(do_flee)
STUB_ACMD(do_follow)
STUB_ACMD(do_force)
STUB_ACMD(do_gecho)
STUB_ACMD(do_gen_comm)
STUB_ACMD(do_gen_door)
STUB_ACMD(do_gen_ps)
STUB_ACMD(do_gen_tog)
STUB_ACMD(do_get)
STUB_ACMD(do_give)
STUB_ACMD(do_glut)
STUB_ACMD(do_gold)
STUB_ACMD(do_goto)
STUB_ACMD(do_grab)
STUB_ACMD(do_group)
STUB_ACMD(do_gsay)
STUB_ACMD(do_hallow)
STUB_ACMD(do_happyhour)
STUB_ACMD(do_harrow)
STUB_ACMD(do_shadowstep)
STUB_ACMD(do_shroud)
STUB_ACMD(do_eclipse)
STUB_ACMD(do_mark)
STUB_ACMD(do_reveal)
STUB_ACMD(do_censure)
STUB_ACMD(do_verdict)
STUB_ACMD(do_pact)
STUB_ACMD(do_debt)
STUB_ACMD(do_lastbargain)
STUB_ACMD(do_noon)
STUB_ACMD(do_morning)
STUB_ACMD(do_palm)
STUB_ACMD(do_stillpoint)
STUB_ACMD(do_thought)
STUB_ACMD(do_puppet)
STUB_ACMD(do_clearmind)
STUB_ACMD(do_hcontrol)
STUB_ACMD(do_help)
STUB_ACMD(do_helpcheck)
STUB_ACMD(do_hide)
STUB_ACMD(do_hindex)
STUB_ACMD(do_history)
STUB_ACMD(do_hit)
STUB_ACMD(do_house)
STUB_ACMD(do_ibt)
STUB_ACMD(do_inventory)
STUB_ACMD(do_invis)
STUB_ACMD(do_kick)
STUB_ACMD(do_kill)
STUB_ACMD(do_last)
STUB_ACMD(do_leave)
STUB_ACMD(do_levels)
STUB_ACMD(do_links)
STUB_ACMD(do_load)
STUB_ACMD(do_look)
STUB_ACMD(do_map)
STUB_ACMD(do_masound)
STUB_ACMD(do_mat)
STUB_ACMD(do_mdamage)
STUB_ACMD(do_mdoor)
STUB_ACMD(do_mecho)
STUB_ACMD(do_mechoaround)
STUB_ACMD(do_mfollow)
STUB_ACMD(do_mforce)
STUB_ACMD(do_mforget)
STUB_ACMD(do_mgoto)
STUB_ACMD(do_mhunt)
STUB_ACMD(do_mjunk)
STUB_ACMD(do_mkill)
STUB_ACMD(do_mload)
STUB_ACMD(do_mlog)
STUB_ACMD(do_move)
STUB_ACMD(do_mpurge)
STUB_ACMD(do_mrecho)
STUB_ACMD(do_mremember)
STUB_ACMD(do_msend)
STUB_ACMD(do_msgedit)
STUB_ACMD(do_mteleport)
STUB_ACMD(do_mtransform)
STUB_ACMD(do_mzoneecho)
STUB_ACMD(do_not_here)
STUB_ACMD(do_oasis_aedit)
STUB_ACMD(do_oasis_cedit)
STUB_ACMD(do_oasis_copy)
STUB_ACMD(do_oasis_hedit)
STUB_ACMD(do_oasis_list)
STUB_ACMD(do_oasis_medit)
STUB_ACMD(do_oasis_oedit)
STUB_ACMD(do_oasis_prefedit)
STUB_ACMD(do_oasis_qedit)
STUB_ACMD(do_oasis_redit)
STUB_ACMD(do_oasis_sedit)
STUB_ACMD(do_oasis_trigedit)
STUB_ACMD(do_oasis_zedit)
STUB_ACMD(do_order)
STUB_ACMD(do_oset)
STUB_ACMD(do_page)
STUB_ACMD(do_peace)
STUB_ACMD(do_plist)
STUB_ACMD(do_pour)
STUB_ACMD(do_practice)
STUB_ACMD(do_purge)
STUB_ACMD(do_put)
STUB_ACMD(do_qcomm)
STUB_ACMD(do_quest)
STUB_ACMD(do_quit)
STUB_ACMD(do_reboot)
STUB_ACMD(do_recent)
STUB_ACMD(do_remort)
STUB_ACMD(do_remove)
STUB_ACMD(do_reply)
STUB_ACMD(do_report)
STUB_ACMD(do_rescue)
STUB_ACMD(do_rest)
STUB_ACMD(do_meditate)
STUB_ACMD(do_restore)
STUB_ACMD(do_return)
STUB_ACMD(do_sac)
STUB_ACMD(do_save)
STUB_ACMD(do_saveall)
STUB_ACMD(do_say)
STUB_ACMD(do_scan)
STUB_ACMD(do_scout)
STUB_ACMD(do_lore)
STUB_ACMD(do_score)
STUB_ACMD(do_send)
STUB_ACMD(do_set)
STUB_ACMD(do_show)
STUB_ACMD(do_show_save_list)
STUB_ACMD(do_shutdown)
STUB_ACMD(do_sit)
STUB_ACMD(do_skillset)
STUB_ACMD(do_sleep)
STUB_ACMD(do_sneak)
STUB_ACMD(do_snoop)
STUB_ACMD(do_spec_comm)
STUB_ACMD(do_split)
STUB_ACMD(do_stand)
/* do_start has a different prototype than ACMD — it's called directly */
__attribute__((weak))
void do_start(struct char_data *ch) { (void)ch; }

STUB_ACMD(do_stat)
STUB_ACMD(do_steal)
STUB_ACMD(do_study)
STUB_ACMD(do_scribe)
STUB_ACMD(do_switch)
STUB_ACMD(do_tedit)
STUB_ACMD(do_teleport)
STUB_ACMD(do_tell)
STUB_ACMD(do_time)
STUB_ACMD(do_title)
STUB_ACMD(do_toggle)
STUB_ACMD(do_track)
STUB_ACMD(do_trans)
STUB_ACMD(do_tstat)
STUB_ACMD(do_unban)
STUB_ACMD(do_unfollow)
STUB_ACMD(do_use)
STUB_ACMD(do_users)
STUB_ACMD(do_vdelete)
STUB_ACMD(do_vigil)
STUB_ACMD(do_visible)
STUB_ACMD(do_vnum)
STUB_ACMD(do_vstat)
STUB_ACMD(do_wake)
STUB_ACMD(do_wear)
STUB_ACMD(do_weather)
STUB_ACMD(do_where)
STUB_ACMD(do_whirlwind)
STUB_ACMD(do_breath)
STUB_ACMD(do_daylight)
STUB_ACMD(do_who)
STUB_ACMD(do_whois)
STUB_ACMD(do_wield)
STUB_ACMD(do_wizhelp)
STUB_ACMD(do_wizlock)
STUB_ACMD(do_wiznet)
STUB_ACMD(do_wizupdate)
STUB_ACMD(do_wizutil)
STUB_ACMD(do_write)
STUB_ACMD(do_zcheck)
STUB_ACMD(do_zdelete)
STUB_ACMD(do_zlock)
STUB_ACMD(do_zpurge)
STUB_ACMD(do_zreset)
STUB_ACMD(do_zunlock)

/* hybrid.c */
STUB_ACMD(do_imbue)
STUB_ACMD(do_discharge)
STUB_ACMD(do_rune)
STUB_ACMD(do_shatter)
STUB_ACMD(do_strike)
STUB_ACMD(do_lay)
STUB_ACMD(do_aegis)
STUB_ACMD(do_twincast)

#undef STUB_ACMD

/* =========================================================
 * Stubs needed when handler.c is in the build
 *
 * handler.c reaches into fight.c, quest.c, mobact.c, objsave.c, dg_scripts.c
 * and mud_event.c.  None of that is under test here, so it is stubbed; link
 * lists.c alongside handler.c for the group list, which is exercised.
 * ========================================================= */

/* ---------- db.c ---------- */
struct obj_data           *object_list      = NULL;
struct obj_data           *obj_proto        = NULL;

/* ---------- fight.c ---------- */
__attribute__((weak))
struct char_data          *combat_list      = NULL;

__attribute__((weak))
void stop_fighting(struct char_data *ch) { (void)ch; }

/* ---------- quest.c ---------- */
__attribute__((weak))
void autoquest_trigger_check(struct char_data *ch, struct char_data *vict,
                             struct obj_data *object, int type)
{ (void)ch; (void)vict; (void)object; (void)type; }

/* ---------- mobact.c ---------- */
__attribute__((weak))
void forget(struct char_data *ch, struct char_data *victim)
{ (void)ch; (void)victim; }

__attribute__((weak))
void clearMemory(struct char_data *ch) { (void)ch; }

/* ---------- objsave.c ---------- */
__attribute__((weak))
int Crash_delete_crashfile(struct char_data *ch) { (void)ch; return 0; }

/* ---------- dg_scripts.c ---------- */
__attribute__((weak))
void extract_script(void *thing, int type) { (void)thing; (void)type; }

__attribute__((weak))
void clear_script_waits(struct script_data *sc) { (void)sc; }

__attribute__((weak))
void extract_script_mem(struct script_memory *sc) { (void)sc; }

__attribute__((weak))
void free_proto_script(void *thing, int type) { (void)thing; (void)type; }

/* ---------- mud_event.c ---------- */
__attribute__((weak))
void event_cancel(struct event *event) { (void)event; }

__attribute__((weak))
void clear_char_event_list(struct char_data *ch) { (void)ch; }

/* ---------- db.c (object allocation) ---------- */
__attribute__((weak))
struct obj_data *create_obj(void) { return NULL; }

__attribute__((weak))
void free_obj(struct obj_data *obj) { (void)obj; }

/* ---------- class.c ---------- */
__attribute__((weak))
int invalid_class(struct char_data *ch, struct obj_data *obj)
{ (void)ch; (void)obj; return 0; }

/* ---------- interpreter.c ---------- */
__attribute__((weak))
char *one_argument(char *argument, char *first_arg)
{ if (first_arg) *first_arg = '\0'; return argument; }

/* ---------- comm.c (group messaging) ---------- */
__attribute__((weak))
void send_to_group(struct char_data *ch, struct group_data *group,
                   const char *msg, ...)
{ (void)ch; (void)group; (void)msg; }

/* =========================================================
 * Stubs needed when improved-edit.c is in the build
 *
 * parse_edit_action() dispatches to these three; format_text() and
 * replace_str(), which is what test_improved_edit covers, reach none of them.
 * ========================================================= */

__attribute__((weak))
void parse_at(char *str) { (void)str; }

__attribute__((weak))
int format_script(struct descriptor_data *d) { (void)d; return 0; }

__attribute__((weak))
void half_chop(char *string, char *arg1, char *arg2)
{ (void)string; if (arg1) *arg1 = 0; if (arg2) *arg2 = 0; }

/* fight.c */
__attribute__((weak)) int damage_bonus(struct char_data *ch) { (void)ch; return 0; }

__attribute__((weak)) int save_bonus(struct char_data *ch, int type)
{ (void)ch; (void)type; return 0; }

/* shop.c */
__attribute__((weak)) bool shopkeeper_is_protected(struct char_data *victim)
{ (void)victim; return FALSE; }

__attribute__((weak)) int spell_save_type(int spellnum)
{ (void)spellnum; return 0; }
__attribute__((weak)) const struct crit_type *weapon_crit_type(struct obj_data *weapon)
{
  static const struct crit_type plain = { "20/x2", 20, 2 };

  (void)weapon;
  return &plain;
}

/* handler.c. The real one also adds race, gear and spells. */
__attribute__((weak)) void affect_total(struct char_data *ch)
{ ch->aff_abils = ch->real_abils; }

__attribute__((weak)) const char *skill_name(int num) { (void)num; return "a spell"; }

__attribute__((weak)) const char *damage_types[] = { "none", "\n" };
__attribute__((weak)) int apply_bonus(const struct char_data *ch, int apply)
{ (void)ch; (void)apply; return 0; }
__attribute__((weak)) const char *apply_unit(int apply) { (void)apply; return ""; }
__attribute__((weak)) int spell_damage_type(int spellnum) { (void)spellnum; return 0; }
__attribute__((weak)) int attack_damage_type(struct char_data *ch, int attacktype)
{ (void)ch; (void)attacktype; return 0; }
__attribute__((weak)) int resisted_damage(struct char_data *victim, int dam, int damage_type)
{ (void)victim; (void)damage_type; return dam; }

/* race.c: a race that changes nothing. test_race links the real ones. */
__attribute__((weak)) void show_race_menu(struct descriptor_data *d) { (void)d; }
__attribute__((weak)) void show_race_kind_menu(struct descriptor_data *d, int family)
{ (void)d; (void)family; }
__attribute__((weak)) void show_human_score_menu(struct descriptor_data *d) { (void)d; }
__attribute__((weak)) int parse_race_family(const char *arg) { (void)arg; return -1; }
__attribute__((weak)) int parse_race_kind(int family, const char *arg)
{ (void)family; (void)arg; return RACE_NONE; }
__attribute__((weak)) int parse_human_score(const char *arg) { (void)arg; return APPLY_NONE; }
__attribute__((weak)) int race_family(int race) { (void)race; return -1; }
__attribute__((weak)) const char *race_name(int race) { (void)race; return "None"; }
__attribute__((weak)) bool needs_human_score(const struct char_data *ch) { (void)ch; return FALSE; }
__attribute__((weak)) int race_score_bonus(const struct char_data *ch, int apply)
{ (void)ch; (void)apply; return 0; }
__attribute__((weak)) int base_score(const struct char_data *ch, int apply)
{ (void)ch; (void)apply; return 10; }
__attribute__((weak)) const char *score_name(int apply) { (void)apply; return ""; }
__attribute__((weak)) void apply_race_scores(struct char_data *ch) { (void)ch; }
__attribute__((weak)) bool race_sees_in_dark(const struct char_data *ch, room_rnum room)
{ (void)ch; (void)room; return FALSE; }
__attribute__((weak)) int race_exp_bonus(const struct char_data *ch) { (void)ch; return 0; }
__attribute__((weak)) int race_save_bonus(const struct char_data *ch, int type)
{ (void)ch; (void)type; return 0; }
__attribute__((weak)) bool weakened_by_daylight(const struct char_data *ch) { (void)ch; return FALSE; }
__attribute__((weak)) int race_attack_bonus(const struct char_data *ch) { (void)ch; return 0; }
__attribute__((weak)) bool is_shield_spell(int spellnum)
{
    (void)spellnum;
    return FALSE;
}

__attribute__((weak)) bool is_light_weapon(struct obj_data *obj) { (void)obj; return FALSE; }

__attribute__((weak)) bool is_elemental_shield(int spellnum)
{
    (void)spellnum;
    return FALSE;
}

__attribute__((weak)) struct affected_type *shield_affect(struct char_data *ch)
{
    (void)ch;
    return NULL;
}

__attribute__((weak)) int shield_mana(int spellnum, int level)
{
    (void)spellnum; (void)level;
    return 0;
}

__attribute__((weak)) int shield_points(struct char_data *ch)
{
    (void)ch;
    return 0;
}

__attribute__((weak)) bool power_word_fails(struct char_data *ch, struct char_data *victim, int spellnum, int level)
{ (void)ch; (void)victim; (void)spellnum; (void)level; return FALSE; }
__attribute__((weak)) int mirror_images(struct char_data *ch) { (void)ch; return 0; }
__attribute__((weak)) bool image_takes_blow(struct char_data *ch) { (void)ch; return FALSE; }

__attribute__((weak)) int shield_absorb(struct char_data *ch, int dam)
{
    (void)ch;
    return dam;
}

__attribute__((weak)) int race_mana_cost(const struct char_data *ch, int mana)
{ (void)ch; return mana; }
__attribute__((weak)) int race_movement_loss(const struct char_data *ch, int sector)
{ (void)ch; (void)sector; return 2; }
__attribute__((weak)) int race_armor_bonus(const struct char_data *ch) { (void)ch; return 0; }
__attribute__((weak)) int race_level_hit_points(const struct char_data *ch) { (void)ch; return 0; }
__attribute__((weak)) int race_level_practices(const struct char_data *ch, int level)
{ (void)ch; (void)level; return 0; }
__attribute__((weak)) int race_skill_bonus(const struct char_data *ch, int skill)
{ (void)ch; (void)skill; return 0; }
__attribute__((weak)) int race_hit_gain(const struct char_data *ch, int gain)
{ (void)ch; return gain; }
__attribute__((weak)) int race_bash_chance(const struct char_data *vict, int chance)
{ (void)vict; return chance; }
__attribute__((weak)) int race_shop_price(const struct char_data *ch, int price)
{ (void)ch; return price; }
__attribute__((weak)) int race_spell(const struct char_data *ch, int num)
{ (void)ch; (void)num; return 0; }
__attribute__((weak)) int race_spell_level(const struct char_data *ch, int spellnum)
{ (void)ch; (void)spellnum; return 0; }
__attribute__((weak)) bool race_knows_spell(const struct char_data *ch, int spellnum)
{ (void)ch; (void)spellnum; return FALSE; }
__attribute__((weak)) void announce_race_spells(struct char_data *ch, int level)
{ (void)ch; (void)level; }
__attribute__((weak)) bool race_resists(const struct char_data *ch, int damage_type)
{ (void)ch; (void)damage_type; return FALSE; }
__attribute__((weak)) bool race_resists_sleep(const struct char_data *ch) { (void)ch; return FALSE; }
__attribute__((weak)) int race_last_stand(struct char_data *ch, int dam)
{ (void)ch; (void)dam; return 0; }
__attribute__((weak)) bool race_has_daylight(const struct char_data *ch) { (void)ch; return FALSE; }
__attribute__((weak)) int race_healing(const struct char_data *ch, int healing) { (void)ch; return healing; }

/* dg_scripts.c */
__attribute__((weak)) long char_script_id(struct char_data *ch) { return ch->script_id; }
__attribute__((weak)) int race_breath(const struct char_data *ch) { (void)ch; return 0; }
__attribute__((weak)) int breath_dice(int level) { (void)level; return 0; }
__attribute__((weak)) int race_breath_dice(const struct char_data *ch) { return breath_dice(GET_LEVEL(ch)); }
__attribute__((weak)) int breath_wait(const struct char_data *ch) { (void)ch; return 0; }

/* teleport.c */
__attribute__((weak)) void visit_zone(struct char_data *ch) { (void)ch; }
__attribute__((weak)) bool has_visited_zone(const struct char_data *ch, zone_vnum zone)
{ (void)ch; (void)zone; return FALSE; }
__attribute__((weak)) void save_visited_zones(FILE *fl, const struct char_data *ch)
{ (void)fl; (void)ch; }
__attribute__((weak)) void load_visited_zones(FILE *fl, struct char_data *ch)
{ (void)fl; (void)ch; }
__attribute__((weak)) bool use_teleporter(struct char_data *ch, char *argument)
{ (void)ch; (void)argument; return FALSE; }

__attribute__((weak))
void warn_newbie_items(struct char_data *ch) { (void)ch; }

/* hybrid.c */
__attribute__((weak)) void recall_abilities(struct char_data *ch, int level) { (void)ch; (void)level; }
__attribute__((weak)) void remort_cancel(struct descriptor_data *d) { (void)d; }
__attribute__((weak)) void remort_parse(struct descriptor_data *d, char *arg) { (void)d; (void)arg; }
__attribute__((weak)) bool is_remort_class(int chclass) { return chclass >= CLASS_REAVER; }
__attribute__((weak)) bool race_is_unbound(const struct char_data *ch) { (void)ch; return FALSE; }
__attribute__((weak)) bool race_needs_no_food(const struct char_data *ch) { (void)ch; return FALSE; }
__attribute__((weak)) bool race_needs_no_drink(const struct char_data *ch) { (void)ch; return FALSE; }
__attribute__((weak)) bool race_is_immune(const struct char_data *ch, int type) { (void)ch; (void)type; return FALSE; }
__attribute__((weak)) bool race_is_weak_to(const struct char_data *ch, int type) { (void)ch; (void)type; return FALSE; }
__attribute__((weak)) bool race_closes_wounds(struct char_data *ch) { (void)ch; return FALSE; }
__attribute__((weak)) void race_feels_fire(struct char_data *ch) { (void)ch; }
__attribute__((weak)) bool race_lets_blow_through(struct char_data *ch) { (void)ch; return FALSE; }
__attribute__((weak)) int race_level_mana(const struct char_data *ch, int mana) { (void)ch; return mana; }
__attribute__((weak)) int race_blood_percent(const struct char_data *ch) { (void)ch; return 0; }
__attribute__((weak)) int race_spell_hours(const struct char_data *ch, int hours) { (void)ch; return hours; }
__attribute__((weak)) void announce_class_powers(struct char_data *ch, int level) { (void)ch; (void)level; }
__attribute__((weak)) size_t list_class_powers(struct char_data *ch, char *buf, size_t len, size_t size)
{ (void)ch; (void)buf; (void)size; return len; }
__attribute__((weak)) void end_hybrid_rounds(struct char_data *ch) { (void)ch; }
__attribute__((weak)) int hybrid_spell_mana(int spellnum, int level) { (void)spellnum; (void)level; return 0; }
__attribute__((weak)) bool hybrid_spell_fails(struct char_data *ch, struct char_data *victim, int spellnum)
{ (void)ch; (void)victim; (void)spellnum; return FALSE; }
__attribute__((weak)) void hybrid_spell(struct char_data *ch, int spellnum, int level)
{ (void)ch; (void)spellnum; (void)level; }
__attribute__((weak)) int hybrid_blow_damage(struct char_data *ch, struct char_data *victim, int *elements)
{ (void)ch; (void)victim; *elements = 0; return 0; }
__attribute__((weak)) void hybrid_blow_effects(struct char_data *ch, struct char_data *victim, int elements)
{ (void)ch; (void)victim; (void)elements; }
__attribute__((weak)) bool is_rune(int spellnum) { (void)spellnum; return FALSE; }
__attribute__((weak)) void remove_runes(struct char_data *ch) { (void)ch; }
__attribute__((weak)) int warding_percent(int level) { (void)level; return 100; }
__attribute__((weak)) void answer_with_runes(struct char_data *victim, struct char_data *attacker)
{ (void)victim; (void)attacker; }
__attribute__((weak)) bool in_haven(struct char_data *ch) { (void)ch; return FALSE; }
/* hunter.c */
__attribute__((weak)) bool censure_stops(struct char_data *ch) { (void)ch; return FALSE; }
__attribute__((weak)) bool is_marked(struct char_data *vict) { (void)vict; return FALSE; }
/* caster.c */
__attribute__((weak)) int caster_spell_mana(int spellnum, int level) { (void)spellnum; (void)level; return 0; }
__attribute__((weak)) bool caster_spell_is_free(struct char_data *ch, int spellnum) { (void)ch; (void)spellnum; return FALSE; }
__attribute__((weak)) bool can_afford(struct char_data *ch, int mana) { return GET_MANA(ch) >= mana; }
__attribute__((weak)) void pay_for_power(struct char_data *ch, int mana) { GET_MANA(ch) -= mana; }
__attribute__((weak)) bool begin_caster_spell(struct char_data *ch, int spellnum) { (void)ch; (void)spellnum; return FALSE; }
__attribute__((weak)) void end_caster_spell(struct char_data *ch, bool cast, bool counts) { (void)ch; (void)cast; (void)counts; }
__attribute__((weak)) void first_light(struct char_data *ch, struct char_data *victim, int level)
{ (void)ch; (void)victim; (void)level; }
__attribute__((weak)) int darkfire_damage_type(struct char_data *victim) { (void)victim; return 0; }
/* balance.c */
__attribute__((weak)) int mind_mana(int spellnum, int level) { (void)spellnum; (void)level; return 0; }
__attribute__((weak)) int thought_mana(struct char_data *ch, int spellnum, int mana) { (void)ch; (void)spellnum; return mana; }
__attribute__((weak)) int thought_damage(struct char_data *ch, int spellnum, int dam) { (void)ch; (void)spellnum; return dam; }
__attribute__((weak)) void begin_psion_spell(struct char_data *ch, int spellnum) { (void)ch; (void)spellnum; }
__attribute__((weak)) void end_psion_spell(struct char_data *ch, int spellnum, bool cast) { (void)ch; (void)spellnum; (void)cast; }
__attribute__((weak)) int dazzle_penalty(struct char_data *ch) { (void)ch; return 0; }
__attribute__((weak)) void open_hand_dice(int level, int *num, int *size) { (void)level; *num = 1; *size = 2; }
__attribute__((weak)) int foresight_bonus(struct char_data *ch) { (void)ch; return 0; }
__attribute__((weak)) bool cant_be_slowed(struct char_data *ch) { (void)ch; return FALSE; }

__attribute__((weak)) bool last_rune_holds(struct char_data *ch, int dam) { (void)ch; (void)dam; return FALSE; }
__attribute__((weak)) int aura_save_bonus(struct char_data *ch) { (void)ch; return 0; }
__attribute__((weak)) int aegis_share(struct char_data *victim, int dam) { (void)victim; return dam; }
__attribute__((weak)) bool is_divine_spell(int spellnum) { (void)spellnum; return FALSE; }
__attribute__((weak)) int confluence_mana(struct char_data *ch, int spellnum, int mana)
{ (void)ch; (void)spellnum; return mana; }
__attribute__((weak)) int confluence_damage(struct char_data *ch, int spellnum, int dam)
{ (void)ch; (void)spellnum; return dam; }
__attribute__((weak)) int cast_rounds(struct char_data *ch, int spellnum) { (void)ch; (void)spellnum; return 1; }
__attribute__((weak)) int burn_mana(struct char_data *ch, struct char_data *victim, int level)
{ (void)ch; (void)victim; (void)level; return 0; }
__attribute__((weak)) bool out_of_mana(struct char_data *ch) { (void)ch; return FALSE; }
__attribute__((weak)) void end_sanctuary(struct char_data *ch, struct char_data *victim) { (void)ch; (void)victim; }

/* darklight.c */
__attribute__((weak)) int yielded_gain(struct char_data *ch, int gain) { (void)ch; return gain; }

/* comm.c */
__attribute__((weak)) void perform_act(const char *orig, struct char_data *ch, struct obj_data *obj,
    void *vict_obj, struct char_data *to)
{ (void)orig; (void)ch; (void)obj; (void)vict_obj; (void)to; }

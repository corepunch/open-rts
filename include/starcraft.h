#ifndef __STARCRAFT__
#define __STARCRAFT__
#include "engine.h"
/* Native indexed GRP decoder; retains every original image and its pivot. */
bool sc_decode_grp(const blob_t *file, const uint32_t *palette, bool turns, spritesheet_t *out);
/* Compiled native missile IScript death and trail visuals; zero when absent. */
int sc_projectile_death_state(int weapon);
int sc_projectile_trail_state(int weapon);
bool sc_projectile_trail_repeats(int weapon);
bool sc_movie(const char *path, spritesheet_t *out, unsigned *frame_ms, uint32_t **palettes);
#define SC_DIALOG_CONTROLS 96
#define SC_CONTROL_MOVIES 4
typedef struct { char path[128]; ivec2_t offset; unsigned flags; } sc_movie_ref_t;
typedef struct {
    int id, type; unsigned flags;
    irect_t rect, hitbox; ivec2_t text_offset;
    char text[128]; int hotkey, mark_at, mark_len;
    sc_movie_ref_t movies[SC_CONTROL_MOVIES]; int movie_count;
} sc_control_t;
typedef struct { irect_t rect; sc_control_t controls[SC_DIALOG_CONTROLS]; int count; } sc_dialog_t;
bool sc_decode_dialog(const blob_t *file, sc_dialog_t *out);
/* 0 while the mission is open, 1 victory, 2 defeat, 3 draw. */
int sc_mission_result(void);
/* One pending Center View, in map cells. */
bool sc_take_camera(fvec2_t *cell);
/* Next numbered campaign CHK relative to the data root, or false on the last map. */
bool sc_campaign_next(const char *map_path, char *out, size_t size);
/* Zerg buildings stand on creep, Protoss ones in a pylon's psi field
 * (units.dat flags 0x20000 and 0x80000). */
bool sc_ground_ok(uint16_t type, ivec2_t cell, int owner);
/* Hatcheries grow larvae, larvae and mutalisks with an order turn into
 * an egg or cocoon, and larvae die with their hatchery. */
void sc_zerg_ticker(int elapsed_ms);
/* A techdata.dat ability (SC_TECH_* in sc_local.h) on target or at a point
 * in cells. The caster walks into range first; energy is paid when it casts.
 * Cloaks and siege mode toggle at once. False when it cannot cast. */
bool sc_cast(mobj_t *caster, int tech, mobj_t *target, fixed2_t at);
/* A player's ability order (TC_SPELL, TC_DEPLOY for siege mode, TC_BOARD,
 * TC_UNLOAD, or TC_ORDER on an own Bunker) for units. An aimed spell is
 * cast by one able caster; Archon Warp pairs High Templar. False when the
 * units take no such order, so the engine carries on with it. */
bool sc_order(ticorder_t order, mobj_t *const *units, int count, int tech, mobj_t *target, fixed2_t at);
/* A new order cancels a pending cast, boarding or merge. */
void sc_interrupt(mobj_t *unit);
/* Current shields and energy in whole points, for the HUD and tests. */
int sc_shields(const mobj_t *mo);
int sc_energy(const mobj_t *mo);
/* OpenBW stops a self-destructing unit on a pixel distance rather than a
 * cell gap: order_ScarabAttack fires at half the weapon's inner splash
 * radius, order_SuicideUnit at contact. Their bullet is left on the unit
 * itself, so stopping a cell short would land the splash in the medium
 * ring instead of the inner one. Returns half the inner splash radius in
 * pixels for the self-destructing types, or 0 for a unit that keeps the
 * shared range rule. */
int sc_suicide_range(const mobj_t *attacker);
/* Box-to-box distance in pixels, OpenBW's units_distance. */
int sc_unit_distance(const mobj_t *a, const mobj_t *b);
/* Door cells guide the planner. Ground movement tests the actual pixel boxes. */
enum { SC_SOLID_BUILDING = 2, SC_SOLID_DOOR = 4 };
/* A linked SCV may traverse the exact foundation it is working on. This
 * movement API retains terrain and door collision and is only for that order. */
bool P_CheckPositionSCVWork(const mobj_t *worker, fixed2_t at, const mobj_t *site);
bool P_TryMoveSCVWork(mobj_t *worker, fixed3_t at, const mobj_t *site);
bool sc_scv_work_cell_allowed(const mobj_t *worker, const mobj_t *site, int x, int y);
bool sc_scv_working(const mobj_t *worker, const mobj_t *site);
const mobj_t *sc_scv_work_exit_site(const mobj_t *worker);
bool sc_scv_work_exit_position(const mobj_t *worker, fixed2_t *position);
static inline bool sc_door_type(unsigned row) { return row >= 205 && row <= 208; }
void sc_mark_door(const mobj_t *door);
bool sc_door_clear(const mobj_t *unit, fixed2_t at, bool moving);
/* True if the unit is an incomplete building (a foundation being constructed). */
bool sc_foundation(const mobj_t *unit);
#endif

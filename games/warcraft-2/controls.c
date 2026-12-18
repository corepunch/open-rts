#include "w2_local.h"

/* camera state is local and survives a network rewind. Hold IDs because
 * the units themselves can be replaced when a checkpoint is restored. */
static struct {
    uint32_t tracked;
    uint32_t worker;
    int      alert_tic;
    fvec2_t  event;
    fvec2_t  bookmarks[3];
    unsigned marked;
    bool     has_event;
} view;

void        W2_ControlsReset(void) {
    memset(&view, 0, sizeof(view));
}

static void notify(const mobj_t *unit, bool ready) {
    if (!unit || unit->owner != consoleplayer || net_replaying || W2_Legacy()) {
        return;
    }
    view.event     = fixed3_xy_to_fvec2(unit->core.position);
    view.has_event = true;
    if (hudview.messages) {
        char        prefix[48];
        char        name[64];
        const char *label = mobjinfo[unit->type_id].label;
        G_EncodeText(prefix, sizeof(prefix), W2_Russian() ? (ready ? "Обучение завершено" : "Под атакой") : (ready ? "Training complete" : "Under attack"));
        if (!w2_label_copy(1, unit->type_id, name, sizeof(name))) {
            snprintf(name, sizeof(name), "%s", label ? label : "Unit");
        }
        HU_PushMessage(&chat_text, M_va("%s - %s", prefix, name), 5000);
    }
}

void        w2_ready_event(const mobj_t *unit) {
    notify(unit, true);
}

void        W2_LastEvent(const mobj_t *unit) {
    /* Stratagus HitUnit_LastAttack suppresses repeated alerts for two seconds */
    if (!net_replaying && unit && unit->owner == consoleplayer && leveltime >= view.alert_tic) {
        view.alert_tic = leveltime + 2 * RTS_TICRATE;
        notify(unit, false);
    }
}

void        W2_UpdateTracking(app_t *app) {
    if (view.tracked) {
        mobj_t *unit = P_MobjById(view.tracked);
        if (!unit || !P_MobjIsSelected(unit) || !P_VisibleToPlayer(unit) || app->panning) {
            view.tracked = 0;
        } else {
            M_CentreView(app, fixed3_xy_to_fvec2(unit->core.position));
        }
    }
}

static bool selectable(const mobj_t *unit) {
    return unit && unit->owner == consoleplayer && unit->hp > 0 && !unit->remove && (unit->traits & MF_SELECTABLE) && P_VisibleToPlayer(unit);
}

void        w2_select_type(app_t *app, mobj_t *const *units, int count, const mobj_t *picked, bool toggle) {
    irect_t screen = G_WorldViewport(app);
    bool    add    = !toggle || !P_MobjIsSelected(picked);
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        if (!toggle) {
            P_MobjSetSelected(unit, false);
        }
        if (unit->type_id != picked->type_id || !selectable(unit)) {
            continue;
        }
        fvec2_t pos;
        R_MapPositionToScreen(app, &level, unit->core.position, &pos.x, &pos.y);
        if (unit == picked || irect_contains(screen, (ivec2_t){(int)pos.x, (int)pos.y})) {
            P_MobjSetSelected(unit, add);
        }
    }
}

bool        w2_control_key(app_t *app, mobj_t *const *units, int count, const SDL_KeyboardEvent *key) {
    SDL_Keycode code  = key->keysym.sym;
    unsigned    mods  = key->keysym.mod;
    bool        shift = (mods & KMOD_SHIFT) != 0;
    bool        ctrl  = (mods & KMOD_CTRL) != 0;
    bool        alt   = (mods & KMOD_ALT) != 0;
    if (shift && !alt && code >= SDLK_0 && code <= SDLK_9) {
        controlgroup_t *group = &app->groups[code - SDLK_0];
        for (int i = 0; i < count && group->count < MAXCOMMANDUNITS; ++i) {
            mobj_t *unit = units[i];
            if (!selectable(unit) || !P_MobjIsSelected(unit)) {
                continue;
            }
            int j = 0;
            while (j < group->count && group->ids[j] != unit->id) {
                ++j;
            }
            if (j == group->count) {
                group->ids[group->count++] = unit->id;
            }
        }
        return true;
    }
    if (code >= SDLK_F2 && code <= SDLK_F4) {
        int slot = code - SDLK_F2;
        if (shift) {
            view.marked          |= 1u << slot;
            view.bookmarks[slot]  = app->cam;
        } else if (view.marked & (1u << slot)) {
            view.tracked = 0;
            app->cam     = view.bookmarks[slot];
        }
        return true;
    }
    if (code == SDLK_SPACE && view.has_event) {
        view.tracked = 0;
        M_CentreView(app, view.event);
        return true;
    }
    if (code == SDLK_i && alt) {
        mobj_t *next = NULL;
        for (int i = 0; i < count; ++i) {
            mobj_t *unit = units[i];
            if (!selectable(unit) || !(unit->traits & MF_HARVESTER) || !w2_idle(unit)) {
                continue;
            }
            if (!next || unit->id > view.worker) {
                next = unit;
            }
            if (unit->id > view.worker) {
                break;
            }
        }
        if (next) {
            view.worker  = next->id;
            view.tracked = 0;
            for (int i = 0; i < count; ++i) {
                P_MobjSetSelected(units[i], units[i] == next);
            }
            M_CentreView(app, fixed3_xy_to_fvec2(next->core.position));
            S_Bark(units, count, SE_SELECT, true);
        }
        return true;
    }
    if ((ctrl && code == SDLK_t) || (alt && code == SDLK_c)) {
        fvec2_t  centre = {0};
        int      total  = 0;
        uint32_t first  = 0;
        for (int i = 0; i < count; ++i) {
            mobj_t *unit = units[i];
            if (P_MobjIsSelected(unit) && selectable(unit)) {
                centre = fvec2_add(centre, fixed3_xy_to_fvec2(unit->core.position));
                if (!total++) {
                    first = unit->id;
                }
            }
        }
        if (code == SDLK_t) {
            view.tracked = first == view.tracked ? 0 : first;
            W2_UpdateTracking(app);
        } else if (total) {
            view.tracked = 0;
            M_CentreView(app, fvec2_scale(centre, 1.0f / total));
        }
        return true;
    }
    return false;
}

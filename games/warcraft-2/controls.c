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
    unsigned scroll;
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

/* Wargus permits the two barracks types to be selected by rectangle.
 * Each can be grouped with its own type, never with soldiers or workers. */
static bool groupable(const mobj_t *unit) {
    return unit->owner == consoleplayer && unit->type_id <= W2_TYPE_COUNT && (mobjinfo[unit->type_id].w2.attributes & W2_RECT_SELECT);
}

static bool compatible(const mobj_t *base, const mobj_t *unit) {
    return groupable(base) && groupable(unit) && (base->type_id == unit->type_id || (base->traits & unit->traits & MF_MOBILE));
}

mobj_t     *w2_selection_base(mobj_t *const *units, int count) {
    mobj_t *first = NULL;
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        if (!P_MobjIsSelected(unit)) {
            continue;
        }
        if (unit->traits & MF_MOBILE) {
            return unit;
        }
        if (!first) {
            first = unit;
        }
    }
    return first;
}

/* a new box prefers troops in either hit order. Shift keeps the old
 * selection's category even when only the other kind is inside the box. */
void        w2_filter_selection(mobj_t *const *units, int count, const mobj_t *base) {
    if (!base) {
        base = w2_selection_base(units, count);
    }
    for (int i = 0; base && i < count; ++i) {
        mobj_t *unit = units[i];
        if (unit != base && P_MobjIsSelected(unit) && !compatible(base, unit)) {
            P_MobjSetSelected(unit, false);
        }
    }
}

void        w2_select_all(mobj_t *const *units, int count) {
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        P_MobjSetSelected(unit, (unit->traits & MF_MOBILE) && selectable(unit));
    }
}

bool        w2_additive_click(mobj_t *const *units, int count, const mobj_t *picked) {
    const mobj_t *base = w2_selection_base(units, count);
    return !base || ((picked->traits & MF_MOBILE) && compatible(base, picked));
}

void        w2_select_type(app_t *app, mobj_t *const *units, int count, const mobj_t *picked, bool toggle) {
    const mobj_t *base = toggle ? w2_selection_base(units, count) : NULL;
    if (toggle && (!groupable(picked) || (base && !compatible(base, picked)))) {
        return;
    }
    irect_t screen = G_WorldViewport(app);
    bool    add    = !toggle || !P_MobjIsSelected(picked);
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        if (!toggle) {
            P_MobjSetSelected(unit, false);
        }
        if (unit->type_id != picked->type_id || !selectable(unit) || (unit != picked && !groupable(unit))) {
            continue;
        }
        fvec2_t pos;
        R_MapPositionToScreen(app, &level, unit->core.position, &pos.x, &pos.y);
        if (unit == picked || irect_contains(screen, (ivec2_t){(int)pos.x, (int)pos.y})) {
            P_MobjSetSelected(unit, add);
        }
    }
}

/* Only key presses that pass the chat, menus and command card may pan.
 * Retain that decision until release, even if the command card changes. */
static unsigned letter_bit(SDL_Scancode code) {
    return code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z ? 1u << (code - SDL_SCANCODE_A) : 0;
}

void            w2_camera_event(const SDL_Event *event) {
    if (event->type == SDL_KEYUP || (event->type == SDL_KEYDOWN && !event->key.repeat)) {
        view.scroll &= ~letter_bit(event->key.keysym.scancode);
    } else if (event->type == SDL_WINDOWEVENT && event->window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
        view.scroll = 0;
    }
}

void            w2_camera_move(app_t *app, float dt, const Uint8 *keys) {
    float speed = 600.0f * dt * W2_ScrollSpeed(false);
    bool  left  = keys[SDL_SCANCODE_LEFT]  || (keys[SDL_SCANCODE_A] && (view.scroll & letter_bit(SDL_SCANCODE_A)));
    bool  right = keys[SDL_SCANCODE_RIGHT] || (keys[SDL_SCANCODE_D] && (view.scroll & letter_bit(SDL_SCANCODE_D)));
    bool  up    = keys[SDL_SCANCODE_UP]    || (keys[SDL_SCANCODE_W] && (view.scroll & letter_bit(SDL_SCANCODE_W)));
    bool  down  = keys[SDL_SCANCODE_DOWN]  || (keys[SDL_SCANCODE_S] && (view.scroll & letter_bit(SDL_SCANCODE_S)));
    app->cam.x += speed * (left - right);
    app->cam.y += speed * (up - down);
}

bool            w2_control_key(app_t *app, mobj_t *const *units, int count, const SDL_KeyboardEvent *key) {
    SDL_Keycode code  = key->keysym.sym;
    unsigned    mods  = key->keysym.mod;
    bool        shift = (mods & KMOD_SHIFT) != 0;
    bool        ctrl  = (mods & KMOD_CTRL) != 0;
    bool        alt   = (mods & KMOD_ALT) != 0;
    if (!(mods & (KMOD_CTRL | KMOD_ALT | KMOD_GUI))) {
        view.scroll |= letter_bit(key->keysym.scancode);
    }
    if (shift && !alt && code >= SDLK_0 && code <= SDLK_9) {
        controlgroup_t *group = &app->groups[code - SDLK_0];
        const mobj_t   *base  = NULL;
        for (int i = 0; !base && i < group->count; ++i) {
            base = P_MobjById(group->ids[i]);
        }
        for (int i = 0; i < count && group->count < MAXCOMMANDUNITS; ++i) {
            mobj_t *unit = units[i];
            if (!P_MobjIsSelected(unit) || !selectable(unit) || (base && !compatible(base, unit))) {
                continue;
            }
            int j = 0;
            while (j < group->count && group->ids[j] != unit->id) {
                ++j;
            }
            if (j == group->count) {
                group->ids[group->count++] = unit->id;
                base                       = unit;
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

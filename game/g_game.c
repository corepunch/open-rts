#define _DEFAULT_SOURCE
#include "engine.h"
#ifdef RTS_MODULE_WARCRAFT_2
#include "w2_local.h"
#endif

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

struct RtsGameModel {
    mobjlist_t objects;
    hudtext_t hud;
    bool loaded;
    char error[256];
    RtsGameEvent events[256];
    int event_head;
    int event_count;
    AiContext ai;
};

static RtsGameModel *active_model;

__attribute__((weak)) bool G_ModelPlaceConstruction(RtsGameModel *model, mobj_t *builder,
        const StaticProductDefinition *product, ivec2_t cell, bool *handled) {
    (void)model; (void)builder; (void)product; (void)cell;
    *handled=false;
    return false;
}
__attribute__((weak)) bool G_ModelStartConstruction(RtsGameModel *model, mobj_t *builder,
        const StaticProductDefinition *product, bool *handled) {
    (void)model; (void)builder; (void)product;
    *handled=false;
    return false;
}
__attribute__((weak)) bool G_ModelCompleteConstruction(RtsGameModel *model, mobj_t *site,
        const StaticProductDefinition *product, bool *handled) {
    (void)model; (void)site; (void)product;
    *handled=false;
    return false;
}
__attribute__((weak)) void G_ModelUpdateConstruction(RtsGameModel *model, mobj_t *site,
        const StaticProductDefinition *product) {
    (void)model; (void)site; (void)product;
}
__attribute__((weak)) bool G_ModelIsConstructionSite(const mobj_t *unit,
        const StaticProductDefinition *product) {
    (void)unit; (void)product;
    return false;
}
__attribute__((weak)) bool G_ModelConstructionNeedsWorker(const mobj_t *unit,
        const StaticProductDefinition *product) {
    (void)unit; (void)product;
    return false;
}
__attribute__((weak)) bool G_ModelCanProgressConstruction(mobj_t *site,
        const StaticProductDefinition *product) {
    (void)site; (void)product;
    return true;
}

static void refresh_objects(mobjlist_t *objects) {
    P_FreeMobjList(objects);
    *objects = P_ListMobjs();
}

static void refresh_model_objects(RtsGameModel *model) {
    refresh_objects(&model->objects);
}

/* Both the driver and the headless model use the same order. Missions can
 * unfreeze the world, so their clock keeps running through a scripted pause. */
tickresult_t G_SimulationTick(mobjlist_t *objects, AiContext *ai, hudtext_t *hud,
                              int dt_ms, bool cinematic) {
    tickresult_t result = {0};
    bool frozen = !cinematic && G_WorldFrozen();
    bool after = ai->game->after_production;
    thinker_t *before_late = frozen ? NULL : P_BeginWorldTic();
    refresh_objects(objects);
    if (!frozen && !cinematic && !after)
        P_AiTick(ai, &level, objects->items, objects->count, gameinfo, dt_ms);
    if (!frozen) P_FinishWorldTic(before_late);
    if (!cinematic) {
        int before = objects->count;
        G_MissionTicker(&level, objects->items, &objects->count, hud, dt_ms);
        refresh_objects(objects);
        result.mission_changed = before != objects->count;
        G_OutcomeTicker(objects->items, objects->count);
    }
    if (!frozen) {
        int before = objects->count;
        result.production_changed = G_ProductionTicker(dt_ms);
        refresh_objects(objects);
        if (!cinematic && after) {
            P_AiTick(ai, &level, objects->items, objects->count, gameinfo, dt_ms);
            refresh_objects(objects);
        }
        result.production_changed |= before != objects->count;
    }
    return result;
}

static void model_set_error(RtsGameModel *model, const char *fmt, ...) {
    if (!model) return;
    va_list args;
    va_start(args, fmt);
    vsnprintf(model->error, sizeof(model->error), fmt, args);
    va_end(args);
}

static void model_emit_event(void *user, int type, const mobj_t *subject,
                             const mobj_t *target, int product_class, int product_type) {
    RtsGameModel *model = user;
    if (!model || model->event_count >= (int)(sizeof(model->events) / sizeof(model->events[0]))) return;
    int slot = (model->event_head + model->event_count) %
        (int)(sizeof(model->events) / sizeof(model->events[0]));
    RtsGameEvent *event = &model->events[slot];
    memset(event, 0, sizeof(*event));
    event->type = (RtsGameEventType)type;
    event->tick = (uint64_t)leveltime;
    event->subject_id = subject ? subject->id : 0;
    event->target_id = target ? target->id : 0;
    event->subject_type_id = subject ? subject->type_id : 0;
    event->target_type_id = target ? target->type_id : 0;
    event->subject_owner = subject ? subject->owner : 0;
    event->target_owner = target ? target->owner : 0;
    event->product_class = product_class;
    event->product_type = product_type;
    event->position = subject ? fixed3_xy(subject->core.position) : (fixed2_t){ 0, 0 };
    model->event_count++;
}

static void model_emit_build_completion(RtsGameModel *model, const mobj_t *unit,
                                        const mobj_t *producer,
                                        const StaticProductDefinition *product) {
    if (!model || !unit || !product) return;
    model_emit_event(model, RTS_GAME_EVENT_BUILD_FINISHED, unit, producer,
                     product->product_class, product->product_type);
    model_emit_event(model,
                     product->product_class == RTS_PRODUCT_UNIT ?
                         RTS_GAME_EVENT_UNIT_BUILT : RTS_GAME_EVENT_BUILDING_BUILT,
                     unit, producer, product->product_class, product->product_type);
}

static const mobjtype_t *plugin_actor_type_for_unit(const mobj_t *unit) {
    const mobjtype_t *type = P_ActorType(unit ? unit->type_id : 0);
    if (type) return type;
    if (!unit) return NULL;
    for (int i = 0; i < num_actor_types; ++i) {
        const char *sprite = actor_types[i].sprite_name;
        if (sprite && sprite[0] != '\0' && strcasecmp(sprite, unit->core.sprite_name) == 0)
            return (const mobjtype_t *)&actor_types[i];
    }
    return num_actor_types > 0 ? (const mobjtype_t *)&actor_types[0] : NULL;
}

static void apply_plugin_actor_defaults(RtsGameModel *model) {
    if (!model) return;
    mobj_t *const *units = model->objects.items;
    int unit_count = model->objects.count;
    for (int i = 0; i < unit_count; ++i) {
        P_ApplyActorTypeDefaults(units[i], plugin_actor_type_for_unit(units[i]));
        P_InitMobj(gameinfo, units[i]);
    }
}

static bool model_unit_is_ready(const mobj_t *unit) {
    if (!unit || unit->remove || unit->hp <= 0) return false;
    if (unit->production && unit->production->placed &&
        unit->production->product_class == RTS_PRODUCT_BUILDING &&
        unit->production->actor_id == unit->type_id) return false;
    if (gameinfo && gameinfo->states && unit->core.state_id >= 0 &&
        unit->core.state_id < gameinfo->state_count &&
        gameinfo->states[unit->core.state_id].group == 6) return false;
    return true;
}

bool G_ModelUnitReady(const mobj_t *unit) {
    return model_unit_is_ready(unit);
}

bool G_ModelHasActorType(const RtsGameModel *model, int owner, uint16_t actor_id) {
    (void)model;
    if (actor_id == 0) return false;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *unit = (mobj_t *)th;
        if (unit->owner == owner && unit->type_id == actor_id && model_unit_is_ready(unit))
            return true;
    }
    return false;
}

int G_CountPlannedActors(int owner, uint16_t actor_id) {
    int count = 0;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *unit = (mobj_t *)th;
        if (unit->owner != owner || unit->remove || unit->hp <= 0) continue;
        if (unit->type_id == actor_id) count++;
        if (unit->production)for(int i=0;i<unit->production->queue_count;i++)
            count += P_ProductionItem(unit->production,i).actor_id==actor_id;
    }
    return count;
}

bool G_QueueAllowsProduct(const production_t *queue,const StaticProductDefinition *product) {
    if(!product)return false;
    if(!queue||queue->queue_count<=0)return true;
    /* An unlocked non-unit never enters the queue (Dark Colony pods). */
    if(product->product_class!=RTS_PRODUCT_UNIT&&!G_QueueLocksProduct(product))return true;
    if(queue->placed||queue->queue_count>=RTS_MAX_PRODUCTION_QUEUE)return false;
    if(queue->product_class==product->product_class&&queue->product_type==product->product_type)return true;
    return queue->product_class==RTS_PRODUCT_UNIT&&product->product_class==RTS_PRODUCT_UNIT&&
           !G_QueueLocksProduct(product);
}

static bool producer_accepts(const mobj_t *unit, int owner,
                             const StaticProductDefinition *product) {
    if (!unit || !product || unit->owner != owner || !model_unit_is_ready(unit))
        return false;
    if (!G_ModelProducerHasTech(unit, product)) return false;
    const production_t *queue = unit->production;
    if (!G_QueueAllowsProduct(queue,product)) return false;
    for (int i = 0; i < product->maker_count; ++i)
        if (unit->type_id == product->makers[i]) return true;
    return false;
}

mobj_t *G_FindProducer(int owner, const StaticProductDefinition *product) {
    return G_FindProducerBelow(owner, product, RTS_MAX_PRODUCTION_QUEUE);
}

mobj_t *G_FindProducerBelow(int owner, const StaticProductDefinition *product, int depth) {
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *unit = (mobj_t *)th;
        if (producer_accepts(unit, owner, product) &&
            (!unit->production || unit->production->queue_count < depth)) return unit;
    }
    return NULL;
}

int G_ModelFindProducerIndex(const RtsGameModel *model, int owner,
                             const StaticProductDefinition *product) {
    if (!model || !product) return -1;
    const mobj_t *producer = G_FindProducer(owner, product);
    for (int j = 0; j < model->objects.count; ++j)
        if (model->objects.items[j] == producer) return j;
    return -1;
}

#if !defined(RTS_MODULE_WARCRAFT_2) && !defined(RTS_AUTHORED_EXIT)
static bool model_position_available(const mobj_t *spawned, fixed2_t at, fixed_t radius) {
    if (radius < FIXED_LIT(0.32)) radius = FIXED_LIT(0.32);
    if (at.x - radius < 0 || at.y - radius < 0 ||
        at.x + radius > FIXED_FROM_INT(level.width) || at.y + radius > FIXED_FROM_INT(level.height)) {
        return false;
    }

    int min_x = fixed_floor_int(at.x - radius);
    int max_x = fixed_floor_int(at.x + radius);
    int min_y = fixed_floor_int(at.y - radius);
    int max_y = fixed_floor_int(at.y + radius);
    for (int y = min_y; y <= max_y; ++y) {
        for (int x = min_x; x <= max_x; ++x) {
            if (L_MoveSpeed(&level, P_MobjMoveClass(spawned), x, y) <= 0) return false;
        }
    }

    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *other = (mobj_t *)th;
        if (other == spawned || other->remove || other->hp <= 0) continue;
        fixed_t other_radius = other->radius > FIXED_LIT(0.05) ? other->radius : FIXED_LIT(0.42);
        fixed_t min_dist = radius + other_radius;
        if (fixed2_distance_squared64(fixed3_xy(other->core.position), at) <
            fixed_sq64(min_dist)) return false;
    }
    return true;
}

static bool find_spawn_position_near(const mobj_t *spawned, const mobj_t *producer,
                                     fixed_t radius, fixed2_t *out) {
    if (!producer || !out) return false;
    /* Exits are nav nodes, so a ship wider than a cell leaves on a cell corner. */
    int cls = P_MobjMoveClass(spawned);
    ivec2_t origin = P_NavNodeAt(&level, cls, fixed3_xy(producer->core.position));
    static const int preferred[][2] = {
        { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 },
        { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 },
    };
    int preferred_count = (int)(sizeof(preferred) / sizeof(preferred[0]));
    for (int dist = 1; dist <= 8; ++dist) {
        for (int i = 0; i < preferred_count; ++i) {
            fixed2_t candidate = P_NavNodePoint(&level, cls, (ivec2_t){ origin.x + preferred[i][0] * dist,
                                                                        origin.y + preferred[i][1] * dist });
            if (!model_position_available(spawned, candidate, radius)) continue;
            *out = candidate;
            return true;
        }
        for (int dy = -dist; dy <= dist; ++dy) {
            for (int dx = -dist; dx <= dist; ++dx) {
                if (dx != -dist && dx != dist && dy != -dist && dy != dist) continue;
                fixed2_t candidate = P_NavNodePoint(&level, cls, (ivec2_t){ origin.x + dx, origin.y + dy });
                if (!model_position_available(spawned, candidate, radius)) continue;
                *out = candidate;
                return true;
            }
        }
    }
    return false;
}

static void order_barracks_exit_spacing(mobj_t *spawned, const mobj_t *producer, fixed2_t exit) {
    fixed2_t delta = fixed2_sub(exit, fixed3_xy(producer->core.position));
    fixed_t len = fixed2_length(delta);
    if (len < FIXED_LIT(0.01)) {
        delta = (fixed2_t){ 0, -FIXED_ONE };
        len = FIXED_ONE;
    }
    fixed2_t goal = fixed2_add(exit, fixed2_scale(delta, fixed_div32(FIXED_LIT(1.5), len)));
    fixed_t crowd_radius = FIXED_LIT(2.75);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *unit = (mobj_t *)th;
        if (unit->remove || unit->hp <= 0 || unit->owner != producer->owner ||
            !(unit->traits & MF_MOBILE)) continue;
        if (unit == spawned || fixed2_distance_squared64(
                fixed3_xy(unit->core.position), exit) <= fixed_sq64(crowd_radius))
            P_MoveUnitTo(&level, unit, goal);
    }
}

#endif

static bool spawn_finished_product(const StaticProductDefinition *product,
                                    mobj_t *producer) {
    if (!product || !producer) return false;

    uint16_t actor_id = G_ModelActorIdForProduct(product);
    const mobjtype_t *actor_type = P_ActorType(actor_id);
    if (actor_id == 0 || !actor_type) return false;

    bool building = product->product_class == RTS_PRODUCT_BUILDING && actor_type->footprint.w > 0;
    ivec2_t site = {0};
    if (building) {
        if (producer->production && producer->production->placed) {
            site = producer->production->cell;
            if (!P_CanPlaceBuilding(actor_id, site, producer)) return false;
        } else {
            /* Computer production uses the same foundation rules as a click. */
            ivec2_t origin = fixed2_cell(fixed3_xy(producer->core.position));
            bool found = false;
            int limit = level.width > level.height ? level.width : level.height;
            for (int r = 1; r <= limit && !found; ++r)
                for (int y = -r; y <= r && !found; ++y)
                    for (int x = -r; x <= r && !found; ++x) {
                        if (abs(x) != r && abs(y) != r) continue;
                        site = ivec2_add(origin, (ivec2_t){x, y});
                        found = P_CanPlaceBuilding(actor_id, site, producer);
                    }
            if (!found) return false;
        }
    }

    mobj_t *new_unit = P_SpawnMobj(fixed3_zero(), actor_id);
    if (!new_unit) return false;
    new_unit->owner = producer->owner;
    new_unit->team = producer->team;
    new_unit->allegiance = producer->allegiance;
    new_unit->core.angle = ANG90;
    new_unit->harvest.target = -1;
    if (new_unit->core.state_id <= 0)
        new_unit->core.frame = G_ModelBuildingFrameForProduct(product);
    int state_id = 0;
    if (product->product_class == RTS_PRODUCT_BUILDING) {
        state_id = G_ModelBuildingStateForProduct(gameinfo, product);
        if ((actor_type->traits & MF_MOBILE) == 0)
            new_unit->radius = FIXED_LIT(1.2);
    }
    fixed2_t spot = {0, 0};
#if !defined(RTS_MODULE_WARCRAFT_2) && !defined(RTS_AUTHORED_EXIT)
    fixed_t radius = new_unit->radius > FIXED_LIT(0.05) ? new_unit->radius : FIXED_LIT(0.42);
    bool use_special_release = false;
#endif
    if (building) {
        spot = P_BuildingPosition(actor_id, site);
#if defined(RTS_MODULE_WARCRAFT_2) || defined(RTS_AUTHORED_EXIT)
    } else if (!G_ModelSpecialReleaseSpawnPoint(active_model, producer, product, new_unit, &spot)) {
#else
    } else if (G_ModelSpecialReleaseSpawnPoint(active_model, producer, product, new_unit, &spot)) {
        /* The FIN release has already placed the actor at this authored
         * point. Adjacent foundation cells must not reject the handoff. */
        if (!L_IsWalkable(&level, fixed_floor_int(spot.x), fixed_floor_int(spot.y))) {
            P_RemoveMobj(new_unit);
            return false;
        }
        use_special_release = true;
    } else if (!find_spawn_position_near(new_unit, producer, radius, &spot)) {
#endif
        P_RemoveMobj(new_unit);
        return false;
    }

    new_unit->core.position = fixed3_with_xy(new_unit->core.position, spot);
    if (building && actor_type->build_on_type) {
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            if (th->function != P_MobjThinker) continue;
            mobj_t *source = (mobj_t *)th;
            if (source->remove || source->type_id != actor_type->build_on_type) continue;
            irect_t bounds = P_MobjCells(source);
            if (!ivec2_equal((ivec2_t){bounds.x, bounds.y}, site)) continue;
            for (int v = 0; v < level.resource_vent_count; ++v) {
                resourcevent_t *vent = &level.resource_vents[v];
                if (vent->source_id != source->id) continue;
                vent->source_id = new_unit->id;
                vent->active = vent->amount > 0 || vent->depleted;
            }
            P_RemoveMobj(source);
            break;
        }
    }
    if (state_id > 0 && !P_SetMobjState(new_unit, state_id)) return false;
    if (product->product_class == RTS_PRODUCT_BUILDING) P_SyncBuildingBlocking();
    model_emit_build_completion(active_model, new_unit, producer, product);
#if !defined(RTS_MODULE_WARCRAFT_2) && !defined(RTS_AUTHORED_EXIT)
    if (use_special_release) {
        order_barracks_exit_spacing(new_unit, producer, spot);
    }
#endif
    G_UnitProduced(new_unit, producer);
    S_Bark(&new_unit, 1, SE_READY, false);
    return true;
}

static bool enqueue_product(mobj_t *producer,
                                       const StaticProductDefinition *product,
                                       uint16_t actor_id) {
    production_t *production = P_EnsureMobjProduction(producer);
    if (!production) return false;
    if (production->queue_count > 0) {
        if (!G_QueueAllowsProduct(production,product)) return false;
        production->pending[production->queue_count-1]=(productionitem_t){
            actor_id,(uint8_t)product->product_class,product->product_type,
            G_ModelProductTrainingTimeMs(product)};
        production->queue_count++;
        model_emit_event(active_model, RTS_GAME_EVENT_BUILD_QUEUED, producer, NULL,
                         product->product_class, product->product_type);
        return true;
    }

    production->actor_id = actor_id;
    production->product_class = (uint8_t)product->product_class;
    production->product_type = product->product_type;
    production->queue_count = 1;
    production->time_ms = G_ModelProductTrainingTimeMs(product);
    production->time_left_ms = production->time_ms;
    production->release_active = false;
    production->release_ready = false;
    production->blocked = false;
    model_emit_event(active_model, RTS_GAME_EVENT_BUILD_QUEUED, producer, NULL,
                     product->product_class, product->product_type);
    model_emit_event(active_model, RTS_GAME_EVENT_BUILD_STARTED, producer, NULL,
                     product->product_class, product->product_type);
    return true;
}

static void clear_model_production(mobj_t *producer) {
    P_FreeMobjProduction(producer);
}

void G_RemoveProductionAt(mobj_t *producer,int slot) {
    if (!producer || !producer->production || slot<0 ||
        slot>=producer->production->queue_count) return;
    production_t *production = producer->production;
    if(slot>0) {
        memmove(&production->pending[slot-1],&production->pending[slot],
                (size_t)(production->queue_count-slot-1)*sizeof(*production->pending));
        production->queue_count--;
        production->pending[production->queue_count-1]=(productionitem_t){0};
        return;
    }
    production->queue_count--;
    if (production->queue_count > 0) {
        productionitem_t next=production->pending[0];
        memmove(production->pending,production->pending+1,
                (size_t)(production->queue_count-1)*sizeof(*production->pending));
        production->pending[production->queue_count-1]=(productionitem_t){0};
        production->actor_id=next.actor_id;
        production->product_class=next.product_class;
        production->product_type=next.product_type;
        production->time_ms=next.time_ms;
        production->time_left_ms = production->time_ms;
    } else {
        clear_model_production(producer);
        return;
    }
    production->release_active=production->release_ready=production->blocked=false;
}

static bool afford_product(int owner, const StaticProductDefinition *product) {
    if (product->cost < 0 || level.player_resources[owner][0] < product->cost) return false;
    for (int r = 1; r < RTS_MAX_RESOURCES; ++r)
        if (product->extra_costs[r-1] < 0 || level.player_resources[owner][r] < product->extra_costs[r-1]) return false;
    return true;
}

static void pay_product(int owner, const StaticProductDefinition *product) {
    level.player_resources[owner][0] -= product->cost;
    for (int r = 1; r < RTS_MAX_RESOURCES; ++r)
        level.player_resources[owner][r] -= product->extra_costs[r-1];
}

bool G_QueueProduct(mobj_t *producer, const StaticProductDefinition *product) {
    if (!producer || producer->owner >= RTS_MODEL_MAX_PLAYERS || !product || product->cost < 0)
        return false;
    int owner = producer->owner;
    if (!producer_accepts(producer, owner, product) ||
        !G_ModelProductAvailable(active_model, owner, product)) return false;
    if (!afford_product(owner, product)) return false;

    uint16_t actor_id = G_ModelActorIdForProduct(product);
    if (actor_id == 0 || !P_ActorType(actor_id)) return false;

#ifdef RTS_AUTHORED_EXIT
    if (product->product_class != RTS_PRODUCT_UNIT) {
        return G_PlayerBuildProduct(producer, product);
    }
#endif
    if (G_ModelProductTrainingTimeMs(product) > 0) {
        if (!enqueue_product(producer, product, actor_id)) return false;
        pay_product(owner, product);
        return true;
    }

    model_emit_event(active_model, RTS_GAME_EVENT_BUILD_QUEUED, producer, NULL,
                     product->product_class, product->product_type);
    /* A deployment consumes its producer even when it has no build timer. */
    if (producer->info && producer->info->deploy.type == actor_id) {
        if (!G_ModelStartProductionRelease(active_model, producer, product, actor_id)) return false;
        model_emit_build_completion(active_model, producer, producer, product);
    } else if (!spawn_finished_product(product, producer)) return false;
    pay_product(owner, product);
    return true;
}

bool G_PlaceProduct(mobj_t *producer, const StaticProductDefinition *product, ivec2_t cell) {
    if (!producer || producer->owner < 0 || producer->owner >= MAXPLAYERS ||
        !product || product->product_class != RTS_PRODUCT_BUILDING ||
        (producer->info && producer->info->deploy.type == G_ModelActorIdForProduct(product)) ||
        (producer->production && producer->production->queue_count) ||
        !P_CanPlaceBuilding(G_ModelActorIdForProduct(product), cell, producer) ||
        !producer_accepts(producer, producer->owner, product) ||
        !G_ModelProductAvailable(active_model, producer->owner, product) ||
        !afford_product(producer->owner, product))
        return false;
    bool handled = false;
    bool placed = G_ModelPlaceConstruction(active_model, producer, product, cell, &handled);
    if (handled) return placed;
    if (product->worker_build) {
        const mobjtype_t *type = P_ActorType(G_ModelActorIdForProduct(product));
        fixed2_t bay;
        if (!type || !P_ApproachFootprint(producer, cell, type->footprint, &bay) ||
            !P_MoveUnitTo(&level, producer, bay)) return false;
        producer->attack.target = NULL;
        producer->harvest.phase = HARVEST_PHASE_NONE;
        producer->harvest.target = -1;
    }
    if (!enqueue_product(producer, product, G_ModelActorIdForProduct(product))) return false;
    producer->production->placed = true;
    producer->production->cell = cell;
    pay_product(producer->owner, product);
    return true;
}

// complete a paid release on the game's object clock, preserving
// the same retry, event and queue semantics as the default ticker
bool G_ReleaseProduct(mobj_t *producer)  {
    production_t *production = producer ? producer->production : NULL;
    if (!production || !production->release_active || !production->queue_count || producer->remove || producer->hp <= 0) {
        return false;
    }
    const StaticProductDefinition *product = G_ModelProductByClassType(active_model, production->product_class, production->product_type);
    if (!product || !spawn_finished_product(product, producer)) {
        if (!production->blocked) {
            model_emit_event(active_model, RTS_GAME_EVENT_BUILD_BLOCKED, producer, NULL, production->product_class, production->product_type);
        }
        production->blocked = true;
        return false;
    }
    G_RemoveProductionAt(producer, 0);
    return true;
}

bool G_ProductionTicker(int elapsed_ms) {
    if (elapsed_ms <= 0) return false;
    G_ProductionBegin(elapsed_ms);
    bool spawned = false;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *producer = (mobj_t *)th;
        production_t *production = producer->production;
        if (!production || production->queue_count <= 0) continue;
        if (producer->remove || producer->hp <= 0) {
            if (!production->blocked)
                model_emit_event(active_model, RTS_GAME_EVENT_BUILD_BLOCKED, producer, NULL,
                                 production->product_class,
                                 production->product_type);
            production->blocked = true;
            production->queue_count = 0;
            clear_model_production(producer);
            continue;
        }
        if (production->release_active) {
            if (production->release_ready && G_ReleaseProduct(producer)) {
                spawned = true;
            }
            continue;
        }
        const StaticProductDefinition *pending = G_ModelProductByClassType(active_model,
            production->product_class, production->product_type);
        bool is_site = production->placed && pending && G_ModelIsConstructionSite(producer,pending);
        bool needs_builder = production->placed && pending && pending->product_class == RTS_PRODUCT_BUILDING &&
            (pending->worker_build || G_ModelConstructionNeedsWorker(producer,pending));
        if (needs_builder && !is_site) {
            fixed2_t bay;
            const mobjtype_t *type = P_ActorType(production->actor_id);
            if (!type || P_HasMoveOrder(producer) ||
                !P_ApproachFootprint(producer, production->cell, type->footprint, &bay)) continue;
            /* A builder that stopped short (its bay was taken) walks on. */
            if (!fixed2_near(fixed3_xy(producer->core.position), bay, FIXED_LIT(0.001))) {
                P_MoveUnitTo(&level, producer, bay);
                continue;
            }
            bool handled = false;
            bool started=G_ModelStartConstruction(active_model,producer,pending,&handled);
            if(handled) {
                if(started)spawned=true;
                continue;
            }
        }
        if (is_site) {
            if (!G_ModelCanProgressConstruction(producer,pending)) continue;
            production->time_left_ms -= elapsed_ms;
            G_ModelUpdateConstruction(active_model, producer, pending);
            if (production->time_left_ms <= 0) {
                bool handled = false;
                bool completed = G_ModelCompleteConstruction(active_model, producer, pending, &handled);
                if (handled && !completed) {
                    production->blocked = true;
                    continue;
                }
                if (!handled) {
                    producer->hp = producer->max_hp;
                    G_UnitProduced(producer, NULL);
                }
                G_RemoveProductionAt(producer, 0);
                spawned = true;
            }
            continue;
        }
        production->time_left_ms -= elapsed_ms;
        while (production->queue_count > 0 && production->time_left_ms <= 0) {
            const StaticProductDefinition *product = G_ModelProductByClassType(
                active_model, production->product_class, production->product_type);
            if (!product) {
                production->time_left_ms = 250;
                break;
            }
            if (G_ModelStartProductionRelease(active_model, producer, product,
                                              production->actor_id)) {
                break;
            }
            if (!spawn_finished_product(product, producer)) {
                if (!production->blocked)
                    model_emit_event(active_model, RTS_GAME_EVENT_BUILD_BLOCKED, producer, NULL,
                                     production->product_class,
                                     production->product_type);
                production->blocked = true;
                production->time_left_ms = 250;
                break;
            }
            spawned = true;
            G_RemoveProductionAt(producer,0);
            production = producer->production;
            if (!production) break;
        }
    }
    return spawned;
}

void G_ProductionGoals(const productiongoal_t *goals, int count) {
    for (int owner = 1; owner < RTS_MODEL_MAX_PLAYERS; ++owner) {
        if (D_PlayerIsHuman(owner)) continue;
        for (int i = 0; i < count; ++i) {
            const StaticProductDefinition *product =
                G_ModelProductByUIId(active_model, goals[i].ui_id);
            if (!product || G_CountPlannedActors(owner, G_ModelActorIdForProduct(product)) >=
                            goals[i].count) continue;
            if (G_QueueProduct(G_FindProducer(owner, product), product)) break;
        }
    }
}

static bool build_map_path(char *out, size_t out_size, const char *data_root, const char *map_path) {
    if (!out || out_size == 0 || !data_root || !map_path) return false;
    if (map_path[0] == '/') {
        snprintf(out, out_size, "%s", map_path);
    } else {
        M_PathJoin(out, out_size, data_root, map_path);
    }
    return true;
}

RtsGameModel *rts_game_model_create(void) {
    return calloc(1, sizeof(RtsGameModel));
}

void rts_game_model_destroy(RtsGameModel *model) {
    if (!model) return;
    P_FreeMobjList(&model->objects);
    if (active_model == model) {
        P_FreeLevel(&level);
        active_model = NULL;
    }
    free(model);
}

bool rts_game_model_load(RtsGameModel *model, const RtsGameModelConfig *config) {
    if (!model || !config) return false;
    W_InitLumps();
    G_InitGame();
    const char *data_root = config->data_root && config->data_root[0] ?
        config->data_root : g_game_default_root;
    const char *map_rel_or_abs = config->map_path && config->map_path[0] ?
        config->map_path : g_game_default_map;

    char map_path[1024];
    if (!build_map_path(map_path, sizeof(map_path), data_root, map_rel_or_abs)) {
        model_set_error(model, "invalid data root or map path");
        return false;
    }

    if (active_model) {
        active_model->loaded = false;
        P_FreeMobjList(&active_model->objects);
        active_model = NULL;
    }
    P_FreeLevel(&level);
    memset(&model->hud, 0, sizeof(model->hud));
    model->event_head = 0;
    model->event_count = 0;
    model->loaded = false;

    P_InitThinkers();
    if (!G_DoLoadLevel(map_path, &level) || !G_LoadLevelData(data_root, &level) || !P_InitSight()) {
        P_FreeLevel(&level);
        model_set_error(model, "failed to load map '%s'", map_path);
        return false;
    }
    P_LoadThings(map_path);
    refresh_model_objects(model);
    apply_plugin_actor_defaults(model);
    P_UpdateSight();
    P_AiInit(&model->ai);
    P_AiAttachGame(&model->ai, G_AiInterface());
    model->loaded = true;
    active_model = model;
    model->error[0] = '\0';
    return true;
}

/* A model in a network game repairs a desync from the authority's save. */
static app_t model_app;
static bool model_resync_save(void **data, size_t *length) {
    return active_model && G_ResyncSave(data, length, &model_app, &active_model->ai, &active_model->hud);
}
static bool model_resync_load(const void *data, size_t length) {
    if (!active_model || !G_ResyncLoad(data, length, &model_app, &active_model->ai, &active_model->hud))
        return false;
    refresh_model_objects(active_model);
    return true;
}
static const netresync_t model_resync = { model_resync_save, model_resync_load };

bool rts_game_model_tick(RtsGameModel *model, int dt_ms) {
    if (!model || !model->loaded) return false;
    if (dt_ms <= 0) return true;
    if (netactive) {
        D_SetNetResync(&model_resync);
        NetUpdate();
        if (neterror[0]) { model_set_error(model, "%s", neterror); return false; }
        if (!netready || !D_RunTiccmds()) {
            if (neterror[0]) model_set_error(model, "%s", neterror);
            return !neterror[0];
        }
        dt_ms = RTS_TICK_MS;
        refresh_model_objects(model);
    }
    if (paused) return true;
    uint32_t old_ids[model->objects.count ? model->objects.count : 1];
    uint16_t old_types[model->objects.count ? model->objects.count : 1];
    uint8_t old_owners[model->objects.count ? model->objects.count : 1];
    int old_hp[model->objects.count ? model->objects.count : 1];
    int old_state[model->objects.count ? model->objects.count : 1];
    bool old_arrived[model->objects.count ? model->objects.count : 1];
    int old_count = model->objects.count;
    for (int i = 0; i < old_count; ++i) {
        // a projectile or a fading impact is never a unit casualty
        const mobj_t *unit = model->objects.items[i];
        old_ids[i]     = unit->id;
        old_types[i]   = unit->type_id;
        old_owners[i]  = unit->owner;
        old_hp[i]      = gameinfo && gameinfo->is_effect && gameinfo->is_effect(unit) ? 0 : unit->hp;
        old_state[i]   = unit->core.state_id;
        old_arrived[i] = unit->movement.order_arrived;
    }
    G_SimulationTick(&model->objects, &model->ai, &model->hud, dt_ms, false);
    HU_Ticker(&model->hud, (float)dt_ms / 1000.0f);
    HU_Ticker(&chat_text, (float)dt_ms / 1000.0f);
    for (int i = 0; i < old_count; ++i) {
        int now = -1;
        for (int j = 0; j < model->objects.count; ++j)
            if (model->objects.items[j]->id == old_ids[i]) { now = j; break; }
        if (now < 0 && old_hp[i] > 0) {
            RtsGameEvent event = { .type = RTS_GAME_EVENT_UNIT_DIED,
                                   .tick = (uint64_t)leveltime, .subject_id = old_ids[i],
                                   .subject_type_id = old_types[i],
                                   .subject_owner = old_owners[i] };
            if (model->event_count < (int)(sizeof(model->events) / sizeof(model->events[0]))) {
                int slot = (model->event_head + model->event_count) %
                    (int)(sizeof(model->events) / sizeof(model->events[0]));
                model->events[slot] = event;
                model->event_count++;
            }
            continue;
        }
        if (now < 0) continue;
        mobj_t *unit = model->objects.items[now];
        if (old_hp[i] > 0 && unit->hp <= 0)
            model_emit_event(model, RTS_GAME_EVENT_UNIT_DIED, unit, NULL, 0, 0);
        if (!old_arrived[i] && unit->movement.order_arrived)
            model_emit_event(model, RTS_GAME_EVENT_UNIT_ARRIVED, unit, NULL, 0, 0);
        const state_t *old_s = (gameinfo && gameinfo->states && old_state[i] >= 0 && old_state[i] < gameinfo->state_count) ?
            &gameinfo->states[old_state[i]] : NULL;
        const state_t *new_s = (gameinfo && gameinfo->states && unit->core.state_id >= 0 && unit->core.state_id < gameinfo->state_count) ?
            &gameinfo->states[unit->core.state_id] : NULL;
        if ((!old_s || old_s->group != 3) && new_s && new_s->group == 3) {
            const mobj_t *target = NULL;
            target = unit->attack.target;
            model_emit_event(model, RTS_GAME_EVENT_ATTACK_STARTED, unit, target, 0, 0);
        }
    }
    if (netactive) ++gametic;
    return true;
}

bool rts_game_model_command(RtsGameModel *model, const RtsGameCommand *command) {
    if (!model || !model->loaded || !command) return false;
    refresh_model_objects(model);
    switch (command->kind) {
    case RTS_GAME_COMMAND_NONE:
        return true;
    case RTS_GAME_COMMAND_SELECT_ALL_PLAYER_UNITS:
#ifdef RTS_MODULE_WARCRAFT_2
        w2_select_all(model->objects.items, model->objects.count);
#else
        for (int i = 0; i < model->objects.count; ++i) {
            mobj_t *unit = model->objects.items[i];
            P_MobjSetSelected(unit, unit->owner == consoleplayer && unit->hp > 0 &&
                (unit->traits & MF_SELECTABLE) != 0 && P_VisibleToPlayer(unit));
        }
#endif
        return true;
    case RTS_GAME_COMMAND_SELECT_UNIT_INDEX:
        if (command->data.select_unit_index.unit_index < 0 ||
            command->data.select_unit_index.unit_index >= model->objects.count ||
            !P_VisibleToPlayer(model->objects.items[command->data.select_unit_index.unit_index])) {
            return false;
        }
#ifdef RTS_MODULE_WARCRAFT_2
        if (!command->data.select_unit_index.additive || !w2_additive_click(model->objects.items, model->objects.count, model->objects.items[command->data.select_unit_index.unit_index])) {
#else
        if (!command->data.select_unit_index.additive) {
#endif
            for (int i = 0; i < model->objects.count; ++i)
                P_MobjSetSelected(model->objects.items[i], false);
        }
        P_MobjSetSelected(model->objects.items[command->data.select_unit_index.unit_index], true);
        return true;
    case RTS_GAME_COMMAND_MOVE_SELECTED: {
        if (!G_SelectedTiccmd(TC_MOVE, model->objects.items, model->objects.count,
                             command->data.move_selected.target, 0)) return false;
        if (netactive) return true;
        for (int i = 0; i < model->objects.count; ++i)
            if (P_MobjIsSelected(model->objects.items[i]) && model->objects.items[i]->movement.order_arrived)
                model_emit_event(model, RTS_GAME_EVENT_UNIT_ARRIVED, model->objects.items[i], NULL, 0, 0);
        return true;
    }
    case RTS_GAME_COMMAND_DEPLOY_SELECTED:
        return G_SelectedTiccmd(TC_DEPLOY, model->objects.items, model->objects.count,
                               (fixed2_t){0}, 0);
    case RTS_GAME_COMMAND_PATH_SELECTED:
        return G_PathOrder(model->objects.items, model->objects.count, &command->data.path_selected);
    case RTS_GAME_COMMAND_STOP_SELECTED:
        return G_SelectedTiccmd(TC_STOP, model->objects.items, model->objects.count, (fixed2_t){0}, 0);
    case RTS_GAME_COMMAND_HARVEST_SELECTED:
        return G_SelectedTiccmd(TC_HARVEST, model->objects.items, model->objects.count,
                               command->data.harvest_selected.target, 0);
    case RTS_GAME_COMMAND_ATTACK_UNIT: {
        int target = command->data.attack_unit.target_index;
        if (command->data.attack_unit.target_id != 0) {
            target = -1;
            for (int i = 0; i < model->objects.count; ++i)
                if (model->objects.items[i]->id == command->data.attack_unit.target_id) { target = i; break; }
        }
        if (target < 0 || target >= model->objects.count || model->objects.items[target]->hp <= 0 ||
            !P_VisibleToPlayer(model->objects.items[target])) return false;
        return G_SelectedTiccmd(TC_ATTACK, model->objects.items, model->objects.count,
                               (fixed2_t){0}, model->objects.items[target]->id);
    }
    case RTS_GAME_COMMAND_BUILD_PRODUCT: {
        int producer = command->data.build_product.producer_index;
        if (command->data.build_product.producer_id != 0) {
            producer = -1;
            for (int i = 0; i < model->objects.count; ++i)
                if (model->objects.items[i]->id == command->data.build_product.producer_id) { producer = i; break; }
        }
        if (producer < 0 || producer >= model->objects.count) return false;
        const StaticProductDefinition *product = G_ModelProductByUIId(model, command->data.build_product.ui_id);
        if (model->objects.items[producer]->owner != consoleplayer) return false;
        if (netactive) return G_BuildOrder(model->objects.items[producer], command->data.build_product.ui_id);
        bool ok = G_QueueProduct(model->objects.items[producer], product);
        refresh_model_objects(model);
        return ok;
    }
    case RTS_GAME_COMMAND_ACTIVATE_UI_BUTTON: {
        const StaticProductDefinition *product =
            G_ModelProductByUIId(model, command->data.activate_ui_button.ui_id);
        if (netactive)
            return G_BuildOrder(G_FindProducer(consoleplayer, product), command->data.activate_ui_button.ui_id);
        mobj_t *producer = G_FindProducer(consoleplayer, product);
#ifdef RTS_MODULE_DARK_COLONY
        /* the first city module can be commissioned without a live producer */
        bool ok = product && product->product_class == RTS_PRODUCT_BUILDING ? G_PlayerBuildProduct(producer, product) : G_QueueProduct(producer, product);
#else
        bool ok = G_QueueProduct(producer, product);
#endif
        refresh_model_objects(model);
        return ok;
    }
    default:
        return false;
    }
}

bool rts_game_model_poll_event(RtsGameModel *model, RtsGameEvent *out) {
    if (!model || !out || model->event_count <= 0) return false;
    *out = model->events[model->event_head];
    model->event_head = (model->event_head + 1) %
        (int)(sizeof(model->events) / sizeof(model->events[0]));
    model->event_count--;
    return true;
}

bool rts_game_model_snapshot(const RtsGameModel *model, RtsRenderSnapshot *out) {
    if (!model || !model->loaded || !out) return false;
    memset(out, 0, sizeof(*out));
    out->map_width = level.width;
    out->map_height = level.height;
    out->decoration_count = level.decoration_count;
    if (out->decoration_count > RTS_MODEL_MAX_SNAPSHOT_DECORATIONS)
        out->decoration_count = RTS_MODEL_MAX_SNAPSHOT_DECORATIONS;
    out->resource_vent_count = level.resource_vent_count;
    for (int i = 0; i < RTS_MODEL_MAX_PLAYERS; ++i) {
        for (int r = 0; r < RTS_MODEL_MAX_RESOURCES; ++r)
            out->player_resources[i][r] = level.player_resources[i][r];
    }
    out->unit_count = model->objects.count;
    if (out->unit_count > RTS_MODEL_MAX_SNAPSHOT_UNITS)
        out->unit_count = RTS_MODEL_MAX_SNAPSHOT_UNITS;
    for (int i = 0; i < out->unit_count; ++i) {
        const mobj_t *src = model->objects.items[i];
        RtsRenderUnit *dst = &out->units[i];
        dst->position = fvec2_from_fixed2(fixed3_xy(src->core.position));
        dst->move_goal = fvec2_from_fixed2(gameinfo && gameinfo->active_goal ? gameinfo->active_goal(src) : src->movement.goal);
        dst->type_id = src->type_id;
        dst->owner = src->owner;
        dst->traits = src->traits;
        dst->hp = src->hp;
        dst->max_hp = src->max_hp;
        dst->frame = src->core.frame;
        dst->facing_code = angle_to_direction(src->core.angle, 32, ANG90, true);
        dst->state_id = src->core.state_id;
        dst->id = src->id;
        dst->render_flags = src->core.render_flags;
        dst->render_remap = src->core.render_remap;
        dst->render_intensity = src->core.render_intensity;
        dst->render_offset = src->core.render_offset;
        dst->selected = P_MobjIsSelected(src);
        dst->has_move_order = src->movement.order_id != 0;
        dst->harvest_target = src->harvest.target;
        dst->hidden = !P_VisibleToPlayer(src);
        snprintf(dst->sprite_name, sizeof(dst->sprite_name), "%s", src->core.sprite_name);
        snprintf(dst->shadow_name, sizeof(dst->shadow_name), "%s",
             src->info && src->info->shadow_name ? src->info->shadow_name : "");
    }
    for (int i = 0; i < out->decoration_count; ++i) {
        const mapdecoration_t *src = &level.decorations[i];
        RtsRenderDecoration *dst = &out->decorations[i];
        dst->cell = src->cell;
        dst->footprint = src->footprint;
        dst->hidden = src->hidden;
        dst->center_anchor = src->center_anchor;
        dst->has_sprite_pivot = src->has_sprite_pivot;
        dst->sprite_pivot = src->sprite_pivot;
        dst->frame_interval_ms = src->frame_interval_ms;
        dst->frame_index = src->frame_index;
        dst->frame2_index = src->frame2_index;
        dst->frame3_index = src->frame3_index;
        dst->facing_code = angle_to_direction(src->angle, 32, ANG90, true);
        dst->render_remap = src->render_remap;
        dst->render_flags = src->render_flags;
        dst->render_selector = src->render_selector;
        dst->render2_flags = src->render2_flags;
        dst->render2_selector = src->render2_selector;
        dst->render3_flags = src->render3_flags;
        dst->render3_selector = src->render3_selector;
        snprintf(dst->sprite_name, sizeof(dst->sprite_name), "%s", src->sprite_name);
        snprintf(dst->sprite2_name, sizeof(dst->sprite2_name), "%s", src->sprite2_name);
        snprintf(dst->sprite3_name, sizeof(dst->sprite3_name), "%s", src->sprite3_name);
        snprintf(dst->shadow_name, sizeof(dst->shadow_name), "%s", src->shadow_name);
    }
    G_ModelBuildUIScript(model, out, out->ui_script, sizeof(out->ui_script));
    return true;
}

const char *rts_game_model_last_error(const RtsGameModel *model) {
    return model && model->error[0] ? model->error : "";
}

struct AiContext *rts_game_model_ai(RtsGameModel *model) {
    return model ? &model->ai : NULL;
}

int rts_game_model_player_resources(const RtsGameModel *model, int player, int resource_type) {
    if (!model || !model->loaded || player < 0 || player >= 8 || resource_type < 0 || resource_type >= RTS_MAX_RESOURCES)
        return 0;
    return level.player_resources[player][resource_type];
}

int rts_game_model_products(const RtsGameModel *model, RtsProductDefinition *out, int max_products) {
    if (!model || !out || max_products <= 0) return 0;
    StaticProductDefinition static_defs[64];
    int static_count = G_ModelGetProducts(model, consoleplayer, static_defs, 64);
    int count = static_count < max_products ? static_count : max_products;
    for (int i = 0; i < count; ++i) {
        const StaticProductDefinition *src = &static_defs[i];
        RtsProductDefinition *dst = &out[i];
        memset(dst, 0, sizeof(*dst));
        dst->ui_id = src->ui_id;
        snprintf(dst->label, sizeof(dst->label), "%s", src->label);
        dst->cost = src->cost;
        dst->icon_frame = src->icon_frame;
        dst->product_class = src->product_class;
        dst->product_type = src->product_type;
        dst->faction = src->faction;
        dst->prerequisite_count = src->prerequisite_count;
        for (int j = 0; j < src->prerequisite_count && j < RTS_MODEL_MAX_PRODUCT_PREREQUISITES; ++j) {
            dst->prerequisites[j] = src->prerequisites[j];
        }
        dst->available = G_ModelProductAvailable(model, consoleplayer, src);
    }
    return count;
}

/* The width the camera keeps the world inside. */
int G_WorldViewportWidth(const app_t *app) {
    return G_WorldViewport(app).w;
}

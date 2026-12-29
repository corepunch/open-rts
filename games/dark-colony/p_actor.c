#include "engine.h"
#include "dark-colony.h"
#include "info.h"
#include "dc_local.h"

static void init_actor(mobj_t *unit) {
    unit->ability_charge = DC_INITIAL_CHARGE; /* DC.EXE +0x0a */
}

static bool begin_actor(mobj_t *unit) {
    /* The FIN clock releases the extractor at the end of its folding strip. */
    return unit->hp > 0 && unit->harvest.phase == HARVEST_PHASE_RETRACTING;
}

static int weapon_damage(const mobj_t *unit, const weapondef_t *weapon) {
    int tier = DC_WeaponLevel(unit);
    if (tier && weapon->upgrade_damage[tier - 1]) return weapon->upgrade_damage[tier - 1];
    return weapon->damage;
}

static bool can_damage(const mobj_t *unit, const mobj_t *victim, const weapondef_t *weapon) {
    return !weapon || weapon->projectile_type || DC_DirectFactor(unit, victim);
}

static bool attack_without_pose(const mobj_t *unit) {
    return unit->type_id >= MT_VATO;
}

static int direct_hit(const mobj_t *attacker, const weapondef_t *weapon,
                      mobj_t *victim, int damage, int divisor) {
    (void)weapon;
    damage /= divisor;
    /* DC.EXE 0x43df4c applies class, impact and armor in sequence */
    damage = (int)(((int64_t)damage * DC_DirectFactor(attacker, victim)) >> 8);
    damage = DC_DefendedDamage(victim, DC_ImpactDamage(attacker, damage));
    if (damage > 0) damage = DC_DaylightDamage(attacker, damage);
    return damage;
}

static void init_missile(mobj_t *missile, const mobj_t *source) {
    uint16_t type = missile->type_id;
    if (source->info && type == source->info->attack.projectile_type) {
        missile->missile.damage = weapon_damage(source, &source->info->attack);
    }
    if (type == MT_SCOUT_BOMB && DC_WeaponLevel(source)) {
        missile->traits |= MF_RENDERABLE;
        P_SetMobjState(missile, S_SPIKE_BULLET1);
    }
}

static int missile_impact(mobj_t *missile, mobj_t *hit, int damage) {
    damage = DC_DefendedDamage(hit, DC_ImpactDamage(missile->target, damage));
    missile->core.position = hit->core.position;
    return DC_DaylightDamage(missile->target, damage);
}

static void blast_cells(mobj_t *actor) {
    const blastdef_t *blast = &actor->info->blast;
    ivec2_t center = fixed2_cell(fixed3_xy(actor->core.position));
    for (int x = 0; x < blast->size; ++x) {
        for (int y = 0; y < blast->size; ++y) {
            ivec2_t cell = ivec2_add(center, (ivec2_t){x - blast->size/2, y - blast->size/2});
            mobj_t *victim = DC_Occupant(cell, false, false);
            if (!victim) victim = DC_Occupant(cell, false, true);
            if (!victim) continue;
            int weight = blast->weights[y * blast->size + x] * 256 / 100;
            if (victim->team == actor->team) {
                weight /= 4;
            }
            int damage = P_MissileDamage(actor, victim) * weight >> 8;
            DC_BlastHit(victim, actor, damage);
        }
    }
}

extern const uint32_t dc_random_table[256];
const gameinfo_t game_info = {
    sprnames,
    NUMSPRITES,
    states,
    NUM_DC_STATES,
    mobjinfo,
    NUMMOBJTYPES,
    S_NULL,
    RTS_STATE_COORDS_FIN_TOP_LEFT,
    { .style = SELECTION_STYLE_SPRITE, .image = "INTRFACE/CLIENT.SPR" },
    .draw_overlays = DC_DrawUnitOverlays,
    .missile_hit   = DC_MissileHit,
    .missile_steps = DC_MISSILE_STEPS,
    .is_effect     = DC_IsEffect,
    .can_look      = DC_CanLook,
    .shadow_detail_min = 2, /* DC.EXE 0x432ac0 -> 0x45c7e3/0x45cc34 */
    .blend_detail_min = 1,  /* DC.EXE 0x432ac0 -> 0x45d0c0 */
    .random_table = dc_random_table,
    .game_speed = 100, /* Retail Options default: 66 ms per tick, range 10..200. */
    .record_income = DC_RecordIncome,
    .init_actor = init_actor,
    .begin_actor = begin_actor,
    .can_damage = can_damage,
    .attack_without_pose = attack_without_pose,
    .weapon_damage = weapon_damage,
    .hit_damage = direct_hit,
    .use_ability = DC_UseAbility,
    .can_deploy = DC_CanDeploy,
    .init_missile = init_missile,
    .aim_missile = DC_AimMissile,
    .fire_missiles = DC_FireMissiles,
    .secondary_impact = DC_SecondaryImpact,
    .missile_impact = missile_impact,
    .missile_height_unit = 256, /* 0x43ec31 truncates arc height to 8.8 */
    .blast = blast_cells,
};

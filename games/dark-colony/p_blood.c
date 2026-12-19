#include "dc_local.h"
#include "engine.h"
#include "info.h"
#include "gamestat.h"
#include <stdio.h>
#include <string.h>


static const struct { const char *name; int state; } blood_labels[] = {
    { "BIOHIVBLOODA0", S_BIOHIVBLOODA0_26 },
    { "BIOHIVBLOODB0", S_BIOHIVBLOODB0_35 },
    { "BIOHIVBLOODC", S_BIOHIVBLOODC_43 },
    { "BIOHIVBLOODD0", S_BIOHIVBLOODD0_50 },
    { "BIOHIVBLOODE0", S_BIOHIVBLOODE0_59 },
    { "BIOHIVBLOODF0", S_BIOHIVBLOODF0_69 },
    { "BIOHIVBLOODG0", S_BIOHIVBLOODG0_78 },
    { "WARHIVEBLOODA0", S_WARHIVEBLOODA0_87 },
    { "WARHIVEBLOODB0", S_WARHIVEBLOODB0_96 },
    { "WARHIVEBLOODC0", S_WARHIVEBLOODC0_104 },
    { "WARHIVEBLOODE0", S_WARHIVEBLOODE0_111 },
    { "WARHIVEBLOODD0", S_WARHIVEBLOODD0_120 },
    { "WARHIVEBLOODF0", S_WARHIVEBLOODF0_130 },
    { "WARHIVEBLOODG0", S_WARHIVEBLOODG0_139 },
    { "BRDRHIVBLOODA0", S_BRDRHIVBLOODA0_148 },
    { "BRDRHIVBLOODB0", S_BRDRHIVBLOODB0_157 },
    { "BRDRHIVBLOODD0", S_BRDRHIVBLOODD0_165 },
    { "BRDRHIVBLOODE0", S_BRDRHIVBLOODE0_172 },
    { "BRDRHIVBLOODF0", S_BRDRHIVBLOODF0_181 },
    { "BRDRHIVBLOODG0", S_BRDRHIVBLOODG0_191 },
    { "BRDRHIVBLOODC0", S_BRDRHIVBLOODC0_200 },
    { "MINDHIVBLOODA0", S_MINDHIVBLOODA0_209 },
    { "MINDHIVBLOODB0", S_MINDHIVBLOODB0_218 },
    { "MINDHIVBLOODC0", S_MINDHIVBLOODC0_226 },
    { "MINDHIVBLOODD0", S_MINDHIVBLOODD0_233 },
    { "MINDHIVBLOODE0", S_MINDHIVBLOODE0_242 },
    { "MINDHIVBLOODF0", S_MINDHIVBLOODF0_252 },
    { "MINDHIVBLOODG0", S_MINDHIVBLOODG0_261 },
    { "ATRILBLOODA0", S_ATRILBLOODA0_223 },
    { "ATRILBLOODB0", S_ATRILBLOODB0_233 },
    { "ATRILBLOODC0", S_ATRILBLOODC0_241 },
    { "ATRILBLOODD0", S_ATRILBLOODD0_248 },
    { "ATRILBLOODE0", S_ATRILBLOODE0_257 },
    { "ATRILBLOODF0", S_ATRILBLOODF0_268 },
    { "ATRILBLOODG0", S_ATRILBLOODG0_277 },
    { "BARRBLOODA0", S_BARRBLOODA0_155 },
    { "BARRBLOODB0", S_BARRBLOODB0_159 },
    { "BARRBLOODC0", S_BARRBLOODC0_163 },
    { "BARRBLOODD0", S_BARRBLOODD0_167 },
    { "BARRBLOODE0", S_BARRBLOODE0_172 },
    { "MNDHIV2BLOODA0", S_MNDHIV2BLOODA0_0 },
    { "MNDHIV2BLOODB0", S_MNDHIV2BLOODB0_10 },
    { "MNDHIV2BLOODC0", S_MNDHIV2BLOODC0_19 },
    { "MNDHIV2BLOODD0", S_MNDHIV2BLOODD0_27 },
    { "MNDHIV2BLOODE0", S_MNDHIV2BLOODE0_36 },
    { "MNDHIV2BLOODF0", S_MNDHIV2BLOODF0_47 },
    { "MNDHIVBLOODG0", S_MNDHIVBLOODG0_57 },
    { "BRDRHIV2BLOODA0", S_BRDRHIV2BLOODA0_68 },
    { "BRDRHIV2BLOODB0", S_BRDRHIV2BLOODB0_78 },
    { "BRDRHIV2BLOODC0", S_BRDRHIV2BLOODC0_87 },
    { "BRDRHIV2BLOODD0", S_BRDRHIV2BLOODD0_95 },
    { "BRDRHIV2BLOODE0", S_BRDRHIV2BLOODE0_104 },
    { "BRDRHIV2BLOODF0", S_BRDRHIV2BLOODF0_115 },
    { "BRDRHIV2BLOODG0", S_BRDRHIV2BLOODG0_125 },
    { "DISHBLOODA0", S_DISHBLOODA0_44 },
    { "DISHBLOODB0", S_DISHBLOODB0_48 },
    { "DISHBLOODC0", S_DISHBLOODC0_52 },
    { "DISHBLOODD0", S_DISHBLOODD0_56 },
    { "DROABLOODA0", S_DROABLOODA0_48 },
    { "DROABLOODB0", S_DROABLOODB0_55 },
    { "EXPLBLOODA0", S_EXPLBLOODA0_84 },
    { "EXPLBLOODB0", S_EXPLBLOODB0_88 },
    { "EXPLBLOODC0", S_EXPLBLOODC0_92 },
    { "EXPLBLOODD0", S_EXPLBLOODD0_97 },
    { "EDPLYBLOODA0", S_EDPLYBLOODA0_129 },
    { "EDPLYBLOODB0", S_EDPLYBLOODB0_133 },
    { "EDPLYBLOODD0", S_EDPLYBLOODD0_137 },
    { "EDPLYBLOODC0", S_EDPLYBLOODC0_142 },
    { "FILLBLOODA0", S_FILLBLOODA0_48 },
    { "FUELBLOODA0", S_FUELBLOODA0_28 },
    { "FUELBLOODB0", S_FUELBLOODB0_40 },
    { "FUELBLOODC0", S_FUELBLOODC0_43 },
    { "GRAYBLOODA0", S_GRAYBLOODA0_357 },
    { "GRAYBLOODB0", S_GRAYBLOODB0_367 },
    { "GRAYBLOODC0", S_GRAYBLOODC0_375 },
    { "GRAYBLOODD0", S_GRAYBLOODD0_383 },
    { "GRAYBLOODE0", S_GRAYBLOODE0_392 },
    { "GRAYBLOODG0", S_GRAYBLOODG0_402 },
    { "GRAYBLOODH0", S_GRAYBLOODH0_412 },
    { "EXCOPODBLOODA0", S_EXCOPODBLOODA0_87 },
    { "EXCOPODBLOODB0", S_EXCOPODBLOODB0_91 },
    { "EXCOPODBLOODC0", S_EXCOPODBLOODC0_95 },
    { "EXCOPODBLOODD0", S_EXCOPODBLOODD0_99 },
    { "EXCOPODBLOODE0", S_EXCOPODBLOODE0_104 },
    { "RSCHPODBLOODA0", S_RSCHPODBLOODA0_108 },
    { "RSCHPODBLOODB0", S_RSCHPODBLOODB0_112 },
    { "RSCHPODBLOODC0", S_RSCHPODBLOODC0_116 },
    { "RSCHPODBLOODD0", S_RSCHPODBLOODD0_120 },
    { "RSCHPODBLOODE0", S_RSCHPODBLOODE0_125 },
    { "ROBOPODBLOODA0", S_ROBOPODBLOODA0_129 },
    { "ROBOPODBLOODB0", S_ROBOPODBLOODB0_133 },
    { "ROBOPODBLOODC0", S_ROBOPODBLOODC0_137 },
    { "ROBOPODBLOODD0", S_ROBOPODBLOODD0_141 },
    { "ROBOPODBLOODE0", S_ROBOPODBLOODE0_146 },
    { "SCNCPODBLOODA0", S_SCNCPODBLOODA0_150 },
    { "SCNCPODBLOODB0", S_SCNCPODBLOODB0_154 },
    { "SCNCPODBLOODC0", S_SCNCPODBLOODC0_158 },
    { "SCNCPODBLOODD0", S_SCNCPODBLOODD0_162 },
    { "SCNCPODBLOODF0", S_SCNCPODBLOODF0_165 },
    { "BRRKPODBLOODA0", S_BRRKPODBLOODA0_169 },
    { "BRRKPODBLOODB0", S_BRRKPODBLOODB0_173 },
    { "BRRKPODBLOODC0", S_BRRKPODBLOODC0_177 },
    { "BRRKPODBLOODD0", S_BRRKPODBLOODD0_181 },
    { "BRRKPODBLOODE0", S_BRRKPODBLOODE0_186 },
    { "SCNCPOD2BLOODA0", S_SCNCPOD2BLOODA0_424 },
    { "SCNCPOD2BLOODB0", S_SCNCPOD2BLOODB0_428 },
    { "SCNCPOD2BLOODC0", S_SCNCPOD2BLOODC0_432 },
    { "SCNCPOD2BLOODD0", S_SCNCPOD2BLOODD0_436 },
    { "SCNCPOD2BLOODE0", S_SCNCPOD2BLOODE0_441 },
    { "ROBOPOD2BLOODA0", S_ROBOPOD2BLOODA0_445 },
    { "ROBOPOD2BLOODB0", S_ROBOPOD2BLOODB0_449 },
    { "ROBOPOD2BLOODE0", S_ROBOPOD2BLOODE0_453 },
    { "ROBOPOD2BLOODC0", S_ROBOPOD2BLOODC0_457 },
    { "ROBOPOD2BLOODD0", S_ROBOPOD2BLOODD0_462 },
    { "HYYKBLOODA0", S_HYYKBLOODA0_51 },
    { "HYYKBLOODB0", S_HYYKBLOODB0_55 },
    { "HYYKBLOODC0", S_HYYKBLOODC0_59 },
    { "REAPBLOODA0", S_REAPBLOODA0_207 },
    { "REAPBLOODB0", S_REAPBLOODB0_211 },
    { "REAPBLOODC0", S_REAPBLOODC0_215 },
    { "REAPBLOODD0", S_REAPBLOODD0_219 },
    { "REAPBLOODE0", S_REAPBLOODE0_224 },
    { "SALABLOODA0", S_SALABLOODA0_76 },
    { "SALABLOODB0", S_SALABLOODB0_80 },
    { "SALABLOODC0", S_SALABLOODC0_84 },
    { "SALABLOODD0", S_SALABLOODD0_88 },
    { "SARGBLOODA0", S_SARGBLOODA0_338 },
    { "SARGBLOODC0", S_SARGBLOODC0_356 },
    { "SARGBLOODD0", S_SARGBLOODD0_364 },
    { "SARGBLOODE0", S_SARGBLOODE0_373 },
    { "SARGBLOODG0", S_SARGBLOODG0_383 },
    { "SCGMBLOODA", S_SCGMBLOODA_106 },
    { "SCYTBLOODA0", S_SCYTBLOODA0_207 },
    { "SCYTBLOODB0", S_SCYTBLOODB0_214 },
    { "SCYTBLOODC0", S_SCYTBLOODC0_224 },
    { "SHRIBLOODA0", S_SHRIBLOODA0_71 },
    { "SHRIBLOODB0", S_SHRIBLOODB0_81 },
    { "SHRIBLOODC0", S_SHRIBLOODC0_88 },
    { "SLUGBLOODA0", S_SLUGBLOODA0_175 },
    { "SLUGBLOODB0", S_SLUGBLOODB0_185 },
    { "SLUGBLOODC0", S_SLUGBLOODC0_193 },
    { "SLUGBLOODD0", S_SLUGBLOODD0_200 },
    { "SLUGBLOODE0", S_SLUGBLOODE0_209 },
    { "SLUGBLOODF0", S_SLUGBLOODF0_218 },
    { "SLUGBLOODG0", S_SLUGBLOODG0_227 },
    { "SDPLBLOODA0", S_SDPLBLOODA0_236 },
    { "SDPLBLOODB0", S_SDPLBLOODB0_246 },
    { "SDPLBLOODC0", S_SDPLBLOODC0_254 },
    { "SDPLBLOODD0", S_SDPLBLOODD0_261 },
    { "TRSCBLOODA0", S_TRSCBLOODA0_313 },
    { "TRSCBLOODB0", S_TRSCBLOODB0_323 },
    { "TRSCBLOODC0", S_TRSCBLOODC0_331 },
    { "TRSCBLOODD0", S_TRSCBLOODD0_338 },
    { "TRSCBLOODE0", S_TRSCBLOODE0_347 },
    { "TRSCBLOODF0", S_TRSCBLOODF0_357 },
    { "TRSCBLOODG0", S_TRSCBLOODG0_366 },
    { "TURRBLOODA0", S_TURRBLOODA0_192 },
    { "TURRBLOODB0", S_TURRBLOODB0_196 },
    { "TURRBLOODC0", S_TURRBLOODC0_200 },
    { "TURRBLOODD0", S_TURRBLOODD0_203 },
    { "TURRBLOODE0", S_TURRBLOODE0_208 },
    { "TURRBLOODF0", S_TURRBLOODF0_212 },
    { "TBLOODA0", S_TBLOODA0_217 },
    { "TBLOODB0", S_TBLOODB0_221 },
    { "TBLOODC0", S_TBLOODC0_225 },
    { "TBLOODD0", S_TBLOODD0_228 },
    { "TBLOODE0", S_TBLOODE0_233 },
    { "TBLOODF0", S_TBLOODF0_237 },
    { "TONGBLOODA0", S_TONGBLOODA0_92 },
    { "TONGBLOODB0", S_TONGBLOODB0_101 },
    { "TONGBLOODC0", S_TONGBLOODC0_109 },
    { "TONGBLOODD0", S_TONGBLOODD0_116 },
    { "TONGBLOODE0", S_TONGBLOODE0_125 },
    { "TONGBLOODF0", S_TONGBLOODF0_133 },
    { "WATCBLOODA0", S_WATCBLOODA0_142 },
    { "WATCBLOODB0", S_WATCBLOODB0_151 },
    { "WATCBLOODD0", S_WATCBLOODD0_159 },
    { "WATCBLOODC0", S_WATCBLOODC0_166 },
    { "WATCBLOODE0", S_WATCBLOODE0_175 },
    { "WATCBLOODF0", S_WATCBLOODF0_184 },
    { "TORTBLOODA0", S_TORTBLOODA0_192 },
    { "TORTBLOODB0", S_TORTBLOODB0_201 },
    { "TORTBLOODC0", S_TORTBLOODC0_209 },
    { "TORTBLOODD0", S_TORTBLOODD0_216 },
    { "TORTBLOODE0", S_TORTBLOODE0_225 },
    { "TORTBLOODF0", S_TORTBLOODF0_233 },
    { "FETUBLOODA0", S_FETUBLOODA0_242 },
    { "FETUBLOODB0", S_FETUBLOODB0_251 },
    { "FETUBLOODC0", S_FETUBLOODC0_259 },
    { "FETUBLOODD0", S_FETUBLOODD0_266 },
    { "FETUBLOODF0", S_FETUBLOODF0_275 },
    { "FETUBLOODG0", S_FETUBLOODG0_283 },
    { "CENTBLOODA0", S_CENTBLOODA0_292 },
    { "CENTBLOODB0", S_CENTBLOODB0_301 },
    { "CENTBLOODC0", S_CENTBLOODC0_309 },
    { "CENTBLOODD0", S_CENTBLOODD0_316 },
    { "CENTBLOODE0", S_CENTBLOODE0_325 },
    { "CENTBLOODF0", S_CENTBLOODF0_333 },
    { "XENOBLOODA0", S_XENOBLOODA0_224 },
    { "XENOBLOODB0", S_XENOBLOODB0_234 },
    { "XENOBLOODC0", S_XENOBLOODC0_242 },
    { "XENOBLOODD0", S_XENOBLOODD0_249 },
    { "XENOBLOODE0", S_XENOBLOODE0_258 },
    { "XDEPLOYBLOODA0", S_XDEPLOYBLOODA0_268 },
    { "XDEPLOYBLOODB0", S_XDEPLOYBLOODB0_278 },
    { "XDPLOYBLOODC0", S_XDPLOYBLOODC0_286 },
    { "XDEPLOYBLOODD0", S_XDEPLOYBLOODD0_293 },
    { "XDEPLOYBLOODE0", S_XDEPLOYBLOODE0_302 },
};

/* 0x4385a8 / 0x438df2: exact type-prefix lookup in the common FIN label
 * namespace, probing even numeric facings and packing only families A-G. */
int  P_DC_BloodStates(uint16_t native_type, int out[7]) {
    if (native_type >= GAMESTAT_UNIT_COUNT) {
        if (!DC_CouncilActor(native_type)) {
            return 0;
        }
        static const struct {
            uint16_t first;
            uint16_t count;
        } groups[DC_TYPE_COUNCIL_COUNT - DC_TYPE_VATO] = {
            [DC_TYPE_VATO        - DC_TYPE_VATO] = {S_VATO_BLOOD, 5},
            [DC_TYPE_URUR        - DC_TYPE_VATO] = {S_URUR_BLOOD, 1},
            [DC_TYPE_PIMP        - DC_TYPE_VATO] = {S_PIMP_BLOOD, 7},
            [DC_TYPE_SCID        - DC_TYPE_VATO] = {S_SCID_BLOOD, 1},
            [DC_TYPE_SNAKE       - DC_TYPE_VATO] = {S_SNAK_BLOOD, 7},
            [DC_TYPE_PROTOTYPE_A - DC_TYPE_VATO] = {S_CARA_BLOOD, 4},
            [DC_TYPE_PROTOTYPE_B - DC_TYPE_VATO] = {S_CARB_BLOOD, 4},
            [DC_TYPE_PROTOTYPE_C - DC_TYPE_VATO] = {S_CARC_BLOOD, 4},
            [DC_TYPE_PROTOTYPE_D - DC_TYPE_VATO] = {S_CARD_BLOOD, 4},
            [DC_TYPE_TRANSMITTER - DC_TYPE_VATO] = {S_SCID_BLOOD, 1},
        };
        unsigned slot = native_type - DC_TYPE_VATO;
        for (int i = 0; i < groups[slot].count; ++i) {
            out[i] = groups[slot].first + i;
        }
        return groups[slot].count;
    }
    int count = 0;
    for (char family = 'A'; family <= 'G'; ++family) {
        int state = S_NULL;
        for (int facing = 0; facing < 32 && !state; facing += 2) {
            char name[64];
            snprintf(name, sizeof(name), "%sBLOOD%c%d",
                     dc_gamestat_units[native_type].sprite, family, facing);
            for (size_t i = 0; i < sizeof(blood_labels) / sizeof(*blood_labels); ++i)
                if (!strcmp(name, blood_labels[i].name)) { state = blood_labels[i].state; break; }
        }
        if (state) out[count++] = state;
    }
    return count;
}

// EXP do_unit 0x422a6b keeps one pending hit at +0xc7. Draw the
// next variant only when the previous overlay's last frame has ended.
void DC_TickBlood(mobj_t *target)                       {
    dc_special_t *s = &target->special;
    if (s->blood_wait) {
        --s->blood_wait;
        return;
    }
    if (!s->blood_pending) {
        return;
    }
    s->blood_pending = 0;
    int variants[7];
    int count = P_DC_BloodStates(target->native_type_id, variants);
    if (!count || P_MobjIsHidden(target)) {
        return;
    }
    int first = variants[P_DC_Random() % count];
    int delay = 0;
    for (int i = 1; i < P_StateFrames(&states[first]); ++i) {
        delay += P_StateTics(&states[first], i);
    }
    s->blood_wait = (delay * 1000 + WORLD_CLOCK_MS * RTS_TICRATE / 2) / (WORLD_CLOCK_MS * RTS_TICRATE);
    mobj_t *blood = P_SpawnMobj(target->core.position, MT_BLOOD);
    if (!blood) return;
    blood->core.angle = target->core.angle;
    blood->team = target->team;
    blood->core.render_offset = target->core.render_offset;
    /* 0x423c34 resets frame/timer to zero; 0x423dd0 advances to +1
     * before loading the first delay. A one-frame label ends immediately. */
    P_SetMobjStateFrame(blood, first, 1);
}

void A_DC_Damage(mobj_t *target)                        {
    A_DC_BuildingStand(target);
    if (P_MobjIsHidden(target) || DC_DROP_FLIGHT(target) || DC_IsEffect(target)) {
        return;
    }
    // EXP missile_do_damage 0x45ab18 uses the signed post-hit HP.
    // A fatal hit ending at -256 can therefore leave this byte zero.
    int pending = target->special.blood_pending;
    target->special.blood_pending = level.native_data && target->hp < UINT8_MAX - pending ? (uint8_t)(pending - (uint8_t)target->hp) : UINT8_MAX;
    if (!level.native_data) {
        DC_TickBlood(target);
    }
}

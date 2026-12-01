#include "engine.h"
#include "info.h"

/* Dune 2000 has no production system yet — all stubs return empty/false. */

bool G_QueueLocksProduct(const StaticProductDefinition *p) { (void)p; return false; }

int G_ModelGetProducts(const RtsGameModel *m, int owner,
                       StaticProductDefinition *out, int max) {
    (void)m; (void)owner; (void)out; (void)max;
    return 0;
}

const StaticProductDefinition *G_ModelProductByUIId(const RtsGameModel *m, int ui_id) {
    (void)m; (void)ui_id;
    return NULL;
}

const StaticProductDefinition *G_ModelProductByClassType(const RtsGameModel *m,
                                                          int product_class,
                                                          int product_type) {
    (void)m; (void)product_class; (void)product_type;
    return NULL;
}

bool G_ModelProductAvailable(const RtsGameModel *m, int owner,
                              const StaticProductDefinition *p) {
    (void)m; (void)owner; (void)p;
    return false;
}

uint16_t G_ModelActorIdForProduct(const StaticProductDefinition *p) {
    (void)p;
    return 0;
}

int G_ModelBuildingFrameForProduct(const StaticProductDefinition *p) {
    (void)p;
    return 0;
}

int G_ModelBuildingStateForProduct(const gameinfo_t *g,
                                   const StaticProductDefinition *p) {
    (void)g; (void)p;
    return -1;
}

int G_ModelProductTrainingTimeMs(const StaticProductDefinition *p) {
    (void)p;
    return 0;
}

bool G_ModelStartProductionRelease(RtsGameModel *m, mobj_t *producer,
                                   const StaticProductDefinition *p,
                                   uint16_t actor_id) {
    (void)m; (void)producer; (void)p; (void)actor_id;
    return false;
}

bool G_ModelSpecialReleaseSpawnPoint(const RtsGameModel *m, const mobj_t *producer,
                                     const StaticProductDefinition *p,
                                     const mobj_t *new_unit, fixed2_t *out) {
    (void)m; (void)producer; (void)p; (void)new_unit; (void)out;
    return false;
}

void G_ModelBuildUIScript(const RtsGameModel *m, const RtsRenderSnapshot *snap,
                          char *dst, size_t dst_size) {
    (void)m; (void)snap;
    if (dst && dst_size) dst[0] = '\0';
}

bool G_PlayerBuildProduct(mobj_t *producer, const StaticProductDefinition *p) {
    (void)producer; (void)p;
    return false;
}

bool G_ModelProducerHasTech(const mobj_t *producer, const StaticProductDefinition *p) {
    (void)producer; (void)p;
    return false;
}

const AiGameInterface *G_AiInterface(void) { return NULL; }

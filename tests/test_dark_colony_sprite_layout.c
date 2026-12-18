#include "../games/dark-colony/info.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


typedef struct {
    char name[17];
    int start;
    int end;
} FinLabel;

typedef struct {
    char sprite[9];
    int frame;
    int x;
    int y;
    int remap;
    int intensity;
    int layer;
    int flags;
} FinCommand;

typedef struct {
    int part_count;
    int ticks;
    int command_start;
} FinFrame;

typedef struct {
    char stem_lower[9];
    FinLabel labels[512];
    int label_count;
    FinFrame frames[4096];
    int frame_count;
    FinCommand commands[4096];
    int command_count;
} FinInfo;

typedef struct {
    int width;
    int height;
    int dis_x;
    int dis_y;
} SprFrameInfo;

static int fail(const char *message) {
    fprintf(stderr, "FAIL: %s\n", message);
    return 1;
}

static uint16_t layout_read_u16_le(const unsigned char *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static int16_t layout_read_i16_le(const unsigned char *p) {
    return (int16_t)layout_read_u16_le(p);
}

static unsigned char *read_file(const char *path, size_t *size_out) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long size = ftell(f);
    if (size < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    unsigned char *data = malloc((size_t)size);
    if (!data) {
        fclose(f);
        return NULL;
    }
    if (size > 0 && fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *size_out = (size_t)size;
    return data;
}

static void copy_padded_name(char *out, size_t out_size, const unsigned char *src, size_t src_size) {
    size_t n = 0;
    while (n + 1 < out_size && n < src_size && src[n] != '\0') {
        out[n] = (char)src[n];
        n++;
    }
    out[n] = '\0';
}

static bool load_fin_info(const char *path, const char *stem, FinInfo *out) {
    size_t size = 0;
    unsigned char *data = read_file(path, &size);
    if (!data) return false;
    if (size < 8) {
        free(data);
        return false;
    }
    memset(out, 0, sizeof(*out));
    for (size_t i = 0; stem[i] && i < sizeof(out->stem_lower) - 1; ++i) {
        out->stem_lower[i] = (char)tolower((unsigned char)stem[i]);
    }
    int default_tics = layout_read_u16_le(data + 0);
    int aux_count = layout_read_u16_le(data + 2);
    int label_count = layout_read_u16_le(data + 4);
    int deps = layout_read_u16_le(data + 6);
    size_t label_off = 8 + (size_t)deps * 8;
    (void)default_tics;
    int frame_count = aux_count;
    if (frame_count > 4096) {
        free(data);
        return false;
    }
    if (label_count < 0 || label_count > 512 ||
        label_off + (size_t)label_count * 20 > size) {
        free(data);
        return false;
    }
    out->label_count = label_count;
    for (int i = 0; i < label_count; ++i) {
        size_t off = label_off + (size_t)i * 20;
        copy_padded_name(out->labels[i].name, sizeof(out->labels[i].name), data + off, 16);
        out->labels[i].start = layout_read_u16_le(data + off + 16);
        out->labels[i].end = layout_read_u16_le(data + off + 18);
    }
    size_t frame_off = label_off + (size_t)label_count * 20;
    size_t command_off = frame_off + (size_t)aux_count * 164;
    if (command_off > size || (size - command_off) % 22 != 0) {
        free(data);
        return false;
    }
    int command_count = (int)((size - command_off) / 22);
    if (command_count > 4096) {
        free(data);
        return false;
    }
    out->command_count = command_count;
    out->frame_count = frame_count;
    int command_start = 0;
    for (int i = 0; i < frame_count; ++i) {
        size_t off = frame_off + (size_t)i * 164;
        int part_count = layout_read_u16_le(data + off);
        if (part_count > 100) {
            free(data);
            return false;
        }
        out->frames[i].part_count = part_count;
        out->frames[i].ticks = layout_read_u16_le(data + off + 2);
        out->frames[i].command_start = command_start;
        command_start += part_count;
    }
    if (command_start > command_count) {
        free(data);
        return false;
    }
    for (int i = 0; i < command_count; ++i) {
        size_t off = command_off + (size_t)i * 22;
        FinCommand *cmd = &out->commands[i];
        copy_padded_name(cmd->sprite, sizeof(cmd->sprite), data + off, 8);
        cmd->frame = layout_read_i16_le(data + off + 8);
        cmd->x = layout_read_i16_le(data + off + 10);
        cmd->y = layout_read_i16_le(data + off + 12);
        cmd->remap = layout_read_i16_le(data + off + 14);
        cmd->intensity = layout_read_i16_le(data + off + 16);
        cmd->layer = layout_read_i16_le(data + off + 18);
        cmd->flags = layout_read_i16_le(data + off + 20);
    }
    free(data);
    return true;
}

static const FinLabel *fin_label(const FinInfo *fin, const char *label) {
    for (int i = 0; i < fin->label_count; ++i) {
        if (strcmp(fin->labels[i].name, label) == 0) return &fin->labels[i];
    }
    return NULL;
}

static const FinCommand *fin_command(const FinInfo *fin, const char *label,
                                     const char *sprite, int layer, int frame) {
    const FinLabel *range = fin_label(fin, label);
    if (!range) return NULL;
    if (range->start < 0 || range->end < range->start || range->end >= fin->frame_count)
        return NULL;
    for (int frame_index = range->start; frame_index <= range->end; ++frame_index) {
        const FinFrame *fin_frame = &fin->frames[frame_index];
        for (int part = 0; part < fin_frame->part_count; ++part) {
            int command_index = fin_frame->command_start + part;
            if (command_index < 0 || command_index >= fin->command_count) return NULL;
            const FinCommand *cmd = &fin->commands[command_index];
            if (strcmp(cmd->sprite, sprite) == 0 && cmd->layer == layer &&
                cmd->frame == frame) {
                return cmd;
            }
        }
    }
    return NULL;
}

static const FinCommand *fin_layer_command_at(const FinInfo *fin, const char *label,
                                               const char *sprite, int layer, int index) {
    const FinLabel *range = fin_label(fin, label);
    if (!range || index < 0 || range->start < 0 || range->end < range->start ||
        range->end >= fin->frame_count) {
        return NULL;
    }
    int match = 0;
    const FinCommand *last = NULL;
    for (int frame_index = range->start; frame_index <= range->end; ++frame_index) {
        const FinFrame *fin_frame = &fin->frames[frame_index];
        for (int part = 0; part < fin_frame->part_count; ++part) {
            const FinCommand *cmd = &fin->commands[fin_frame->command_start + part];
            if (strcmp(cmd->sprite, sprite) != 0 || cmd->layer != layer) continue;
            last = cmd;
            if (match++ == index) return cmd;
        }
    }
    return last;
}

static const FinCommand *fin_frame_command(const FinInfo *fin, int frame_index,
                                           const char *sprite, int layer) {
    if (!fin || !sprite || frame_index < 0 || frame_index >= fin->frame_count) return NULL;
    const FinFrame *frame = &fin->frames[frame_index];
    for (int part = 0; part < frame->part_count; ++part) {
        const FinCommand *cmd = &fin->commands[frame->command_start + part];
        if (strcmp(cmd->sprite, sprite) == 0 && cmd->layer == layer) return cmd;
    }
    return NULL;
}

static bool load_spr_frame_info(const char *path, int frame, SprFrameInfo *out) {
    size_t size = 0;
    unsigned char *data = read_file(path, &size);
    if (!data) return false;
    int frame_count = size >= 4 ? layout_read_u16_le(data + 2) : 0;
    size_t desc_off = 8 + 256 * 3;
    if (frame < 0 || frame >= frame_count || desc_off + (size_t)(frame + 1) * 8 > size) {
        free(data);
        return false;
    }
    const unsigned char *desc = data + desc_off + (size_t)frame * 8;
    out->width = layout_read_u16_le(desc + 0);
    out->height = layout_read_u16_le(desc + 2);
    out->dis_x = layout_read_u16_le(desc + 4);
    out->dis_y = layout_read_u16_le(desc + 6);
    free(data);
    return true;
}

static int assert_dark_colony_city_fin_alignment(void) {
    FinInfo hubu_fin, towr_fin, expl_fin, vent_fin, drop_fin;
    if (!load_fin_info("data/DCOLONY/ANIMATE/HUBU.FIN", "HUBU", &hubu_fin) ||
        !load_fin_info("data/DCOLONY/ANIMATE/TOWR.FIN", "TOWR", &towr_fin) ||
        !load_fin_info("data/DCOLONY/ANIMATE/EXPL.FIN", "EXPL", &expl_fin) ||
        !load_fin_info("data/DCOLONY/ANIMATE/VENT.FIN", "VENT", &vent_fin) ||
        !load_fin_info("data/DCOLONY/ANIMATE/DROP.FIN", "DROP", &drop_fin)) {
        return fail("load Dark Colony FIN files");
    }
    const FinCommand *exco = fin_command(&hubu_fin, "EXCOPODSTAND0", "hubu", 1, 0);
    const FinCommand *barracks = fin_command(&hubu_fin, "BRRKPODSTAND0", "hubu", 1, 4);
    const FinCommand *tower = fin_command(&towr_fin, "TOWRSTAND0", "towr", 1, 0);
    if (!exco || !barracks || !tower) return fail("resolve Dark Colony city FIN commands");

    /* Logical FIN frames follow HUBU's 19 and TOWR's one raw SPR cells. */
    if (states[S_EXCOPOD_STND].frame != 19 + fin_label(&hubu_fin, "EXCOPODSTAND0")->start ||
        states[S_BRRKPOD_STND].frame != 19 + fin_label(&hubu_fin, "BRRKPODSTAND0")->start ||
        states[S_TOWR_STND].frame != 1 + fin_label(&towr_fin, "TOWRSTAND0")->start) {
        return fail("city building states use complete FIN frames");
    }
    if (barracks->x != -36 || barracks->y != 37) {
        return fail("Barracks state uses raw BRRKPODSTAND0 FIN placement");
    }

    SprFrameInfo trsc0, trsc16, trsc80, trsc128;
    SprFrameInfo expl0, expl6, expl14, expl15, expl34, hubu4, towr0, vent0, beac0, beac1;
    if (!load_spr_frame_info("data/DCOLONY/SPRITES/TRSC.SPR", 0, &trsc0) ||
        !load_spr_frame_info("data/DCOLONY/SPRITES/TRSC.SPR", 16, &trsc16) ||
        !load_spr_frame_info("data/DCOLONY/SPRITES/TRSC.SPR", 80, &trsc80) ||
        !load_spr_frame_info("data/DCOLONY/SPRITES/TRSC.SPR", 128, &trsc128)) {
        return fail("load native Trooper SPR pivot descriptors");
    }
    if (trsc0.dis_x != 147 || trsc0.dis_y != 99 ||
        trsc16.dis_x != 148 || trsc16.dis_y != 101 ||
        trsc80.dis_x != 147 || trsc80.dis_y != 99 ||
        trsc128.dis_x != 145 || trsc128.dis_y != 81) {
        return fail("Trooper standing, walking, attack, and death frames preserve pivot descriptors");
    }
    if (!load_spr_frame_info("data/DCOLONY/SPRITES/EXPL.SPR", 0, &expl0) ||
        !load_spr_frame_info("data/DCOLONY/SPRITES/EXPL.SPR", 6, &expl6) ||
        !load_spr_frame_info("data/DCOLONY/SPRITES/EXPL.SPR", 14, &expl14) ||
        !load_spr_frame_info("data/DCOLONY/SPRITES/EXPL.SPR", 15, &expl15) ||
        !load_spr_frame_info("data/DCOLONY/SPRITES/EXPL.SPR", 34, &expl34) ||
        !load_spr_frame_info("data/DCOLONY/SPRITES/HUBU.SPR", 4, &hubu4) ||
        !load_spr_frame_info("data/DCOLONY/SPRITES/TOWR.SPR", 0, &towr0) ||
        !load_spr_frame_info("data/DCOLONY/SPRITES/VENT2.SPR", 0, &vent0) ||
        !load_spr_frame_info("data/DCOLONY/SPRITES/BEAC.SPR", 0, &beac0) ||
        !load_spr_frame_info("data/DCOLONY/SPRITES/BEAC.SPR", 1, &beac1)) {
        return fail("load raw Dark Colony SPR frame descriptors");
    }
    if (expl0.width != 46 || expl0.height != 49 || expl0.dis_x != 137 || expl0.dis_y != 104) {
        return fail("EXPL frame 0 keeps raw SPR descriptor values");
    }
    if (expl6.width != 61 || expl6.height != 60 || expl6.dis_x != 129 || expl6.dis_y != 102) {
        return fail("EXPL frame 6 keeps raw SPR descriptor values");
    }
    if (expl14.width != 61 || expl14.height != 53 || expl14.dis_x != 130 || expl14.dis_y != 106 ||
        expl15.width != 28 || expl15.height != 17 || expl15.dis_x != 149 || expl15.dis_y != 117) {
        return fail("EXPL deploy frames keep raw SPR descriptor values");
    }
    if (expl34.width != 62 || expl34.height != 79 ||
        expl34.dis_x != 130 || expl34.dis_y != 80) {
        return fail("EXPL deployed body keeps raw SPR descriptor values");
    }
    if (hubu4.width != 72 || hubu4.height != 105 || hubu4.dis_x != 4 || hubu4.dis_y != 2) {
        return fail("HUBU frame 4 keeps raw SPR descriptor values");
    }
    if (towr0.width != 77 || towr0.height != 257 || towr0.dis_x != 0 || towr0.dis_y != 0) {
        return fail("TOWR frame 0 keeps raw SPR descriptor values");
    }
    if (barracks->x + hubu4.dis_x != -32 || barracks->y - hubu4.height != -68 ||
        tower->x + towr0.dis_x != -36 || tower->y - towr0.height != -266) {
        return fail("city FIN parts use queued-world displacement and height placement");
    }
    if (beac0.width != 38 || beac0.height != 91 || beac0.dis_x != 39 || beac0.dis_y != 30 ||
        beac1.width != 20 || beac1.height != 40 || beac1.dis_x != 42 || beac1.dis_y != 27 ||
        beac1.dis_x - beac0.dis_x != 3 || beac1.dis_y - beac0.dis_y != -3) {
        return fail("BEAC glow frame stays anchored in frame 0 SPR canvas");
    }
    const FinCommand *expl_right = fin_command(&expl_fin, "EXPLSTAND0", "expl", 1, 0);
    const FinCommand *expl_left = fin_command(&expl_fin, "EXPLSTAND6", "expl", 1, 6);
    const FinCommand *expl_deploy_body = fin_command(&expl_fin, "EXPLDEPLOY14", "expl", 1, 14);
    const FinCommand *expl_deploy_top = fin_command(&expl_fin, "EXPLDEPLOY14", "expl", 0, 15);
    const FinCommand *expl_deployed_body = fin_command(&expl_fin, "EDPLYSTAND14", "expl", 1, 34);
    if (!expl_right || !expl_left || !expl_deploy_body || !expl_deploy_top ||
        !expl_deployed_body)
        return fail("resolve Exploiter FIN commands");
    int right_draw_x = expl_right->x + expl0.dis_x;
    int right_draw_y = expl_right->y - expl0.height;
    int left_draw_x = expl_left->x;
    int left_draw_y = expl_left->y - expl6.height;
    int body_draw_y = expl_deploy_body->y - expl14.height;
    int top_draw_x = expl_deploy_top->x + expl15.dis_x;
    int top_draw_y = expl_deploy_top->y - expl15.height;
    if (right_draw_x != -22 || right_draw_y != -30 ||
        left_draw_x != -30 || left_draw_y != -32 ||
        body_draw_y != -28 || top_draw_x != -10 || top_draw_y != -17) {
        return fail("Exploiter FIN/SPR placement matches the native draw pipeline");
    }
    if (expl_deployed_body->x != -159 || expl_deployed_body->y != 25) {
        return fail("Exploiter deployed body preserves its raw FIN placement");
    }
    const FinCommand *vent = fin_command(&vent_fin, "VENTSTAND0", "vent2", 0, 0);
    if (!vent || vent0.width != 23 || vent0.height != 16 ||
        vent0.dis_x != 31 || vent0.dis_y != 37 ||
        vent->remap != 1 || vent->intensity != 16 || vent->layer != 0 || vent->flags != 0 ||
        vent->x + vent0.dis_x != -9 || -vent->y + vent0.dis_y != 25) {
        return fail("Petra-7 glow preserves its complete FIN/SPR placement metadata");
    }

    static const int expected_cells[] = {
        0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18,
    };
    static const int expected_left[] = {
        -5, -5, -6, -7, -8, -10, -11, -13, -13, -15,
        -14, -15, -15, -17, -17, -18, -17, -18, -17, -18,
    };
    static const int expected_top[] = {
        19, 19, 20, 17, 16, 17, 14, 11, 12, 14,
        15, 15, 15, 15, 16, 17, 18, 24, 26, 28,
    };
    const FinLabel *vent_stand = fin_label(&vent_fin, "VENTSTAND0");
    if (!vent_stand || vent_stand->start != 19 || vent_stand->end != 38)
        return fail("Petra-7 smoke uses the expected VENTSTAND0 frame range");
    for (int i = 0; i < 20; ++i) {
        const FinCommand *puff = fin_frame_command(&vent_fin, vent_stand->start + i, "puff", 5);
        SprFrameInfo puff_frame;
        if (!puff || puff->frame != expected_cells[i] ||
            !load_spr_frame_info("data/DCOLONY/SPRITES/PUFF.SPR", puff->frame, &puff_frame) ||
            puff->x + puff_frame.dis_x != expected_left[i] ||
            -puff->y + puff_frame.dis_y != expected_top[i] ||
            puff->remap != (i < 2 ? 0 : 2) || puff->intensity != 16 ||
            puff->layer != 5 || puff->flags != 0) {
            return fail("Petra-7 smoke uses the remapped VENT.FIN placement");
        }
        int expected_ticks = i < 2 ? 26 : 15;
        int raw_ticks = vent_fin.frames[vent_stand->start + i].ticks;
        if ((raw_ticks == 0 ? 15 : raw_ticks) != expected_ticks)
            return fail("Petra-7 smoke preserves its authored FIN timing");
    }

    const FinLabel *drop_stand = fin_label(&drop_fin, "DROPSTAND0");
    const FinLabel *drop_move = fin_label(&drop_fin, "DROPMOVE0");
    if (!drop_stand || drop_stand->start != 72 || drop_stand->end != 81 ||
        !drop_move || drop_move->start != 84 || drop_move->end != 93) {
        return fail("dropship exposes native standing and movement timelines");
    }
    if (drop_fin.frames[drop_stand->start].part_count != 8 ||
        drop_fin.frames[drop_move->start].part_count != 9 ||
        !fin_frame_command(&drop_fin, drop_stand->start, "drop", 0) ||
        fin_frame_command(&drop_fin, drop_stand->start, "duts", 5) ||
        fin_frame_command(&drop_fin, drop_stand->start, "clod", 5) ||
        !fin_frame_command(&drop_fin, drop_move->start, "drop", 0) ||
        !fin_frame_command(&drop_fin, drop_move->start, "duts", 5) ||
        !fin_frame_command(&drop_fin, drop_move->start, "clod", 5)) {
        return fail("dropship FIN phases preserve their authored ground-effect commands");
    }

    const FinLabel *drop_two = fin_label(&drop_fin, "DROPTWO");
    if (!drop_two || drop_two->start != 0 || drop_two->end != 9 ||
        drop_fin.frames[drop_two->start].ticks != 0) {
        return fail("dropship reinforcement uses the native DROPTWO timeline");
    }
    const FinFrame *drop_frame = &drop_fin.frames[drop_two->start];
    const FinCommand *dust = fin_frame_command(&drop_fin, drop_two->start, "duts", 5);
    const FinCommand *hull_top = fin_frame_command(&drop_fin, drop_two->start, "drop", 1);
    const FinCommand *hull_bottom = fin_frame_command(&drop_fin, drop_two->start, "drop", 0);
    const FinCommand *cloud = fin_frame_command(&drop_fin, drop_two->start, "clod", 5);
    const FinCommand *ordered = &drop_fin.commands[drop_frame->command_start];
    if (drop_fin.frames[drop_two->start].part_count != 12 || !dust || !hull_top ||
        !hull_bottom || !cloud || dust->frame != 0 || dust->x != -112 || dust->y != 85 ||
        hull_top->frame != 0 || hull_top->x != -64 || hull_top->y != 69 ||
        hull_bottom->frame != 1 || hull_bottom->x != -64 || hull_bottom->y != 34 ||
        drop_frame->part_count != 12 || strcmp(ordered[0].sprite, "clod") != 0 ||
        strcmp(ordered[1].sprite, "clod") != 0 || strcmp(ordered[2].sprite, "duts") != 0 ||
        strcmp(ordered[3].sprite, "glit") != 0 || strcmp(ordered[4].sprite, "drop") != 0 ||
        ordered[0].layer != 5 || ordered[4].layer != 1 || ordered[5].layer != 0) {
        return fail("dropship frame preserves native hull, fumes, and dust commands");
    }
    return 0;
}

static int assert_trooper_animation_pivots(void) {
    FinInfo trsc_fin;
    if (!load_fin_info("data/DCOLONY/ANIMATE/TRSC.FIN", "TRSC", &trsc_fin))
        return fail("load TRSC.FIN for pivot validation");

    int body_frames = 0;
    bool has_pivot[512] = {false};
    ivec2_t pivots[512] = {{0}};
    for (int i = 0; i < trsc_fin.command_count; ++i) {
        const FinCommand *command = &trsc_fin.commands[i];
        if (strcmp(command->sprite, "trsc") != 0 || command->layer != 1)
            continue;
        SprFrameInfo frame;
        if (!load_spr_frame_info("data/DCOLONY/SPRITES/TRSC.SPR", command->frame, &frame))
            return fail("load TRSC.SPR frame used by TRSC.FIN");
        ivec2_t pivot = {
            (command->flags & 1) ? frame.width + command->x :
                                   -command->x - frame.dis_x,
            frame.height - command->y,
        };
        if (pivot.x < 0 || pivot.x > frame.width)
            return fail("every Trooper animation frame straddles its native horizontal pivot");
        if (has_pivot[command->frame] && !ivec2_equal(pivots[command->frame], pivot))
            return fail("reused Trooper frames resolve to one stable native pivot");
        has_pivot[command->frame] = true;
        pivots[command->frame] = pivot;
        body_frames++;
    }
    if (body_frames == 0) return fail("TRSC.FIN contains Trooper body frames");
    if (!ivec2_equal(pivots[0], (ivec2_t){ 12, 41 }) ||
        !ivec2_equal(pivots[16], (ivec2_t){ 11, 39 }) ||
        !ivec2_equal(pivots[80], (ivec2_t){ 12, 41 }) ||
        !ivec2_equal(pivots[128], (ivec2_t){ 14, 59 })) {
        return fail("Trooper standing, walking, attack, and death pivots match native data");
    }
    return 0;
}

static int assert_trooper_sequence_frame_layout(void) {
    FinInfo trsc_fin;
    if (!load_fin_info("data/DCOLONY/ANIMATE/TRSC.FIN", "TRSC", &trsc_fin))
        return fail("load TRSC.FIN for sequence validation");

    static const int directions[] = { 0, 14, 12, 10, 8, 6, 4, 2 };
    for (int facing = 0; facing < 8; ++facing) {
        char label[17];
        snprintf(label, sizeof(label), "TRSCMOVE%d", directions[facing]);
        for (int animation_frame = 0; animation_frame < 8; ++animation_frame) {
            const FinCommand *command = fin_layer_command_at(
                &trsc_fin, label, "trsc", 1, animation_frame);
            if (!command || command->frame != 16 + facing + animation_frame * 8)
                return fail("Trooper movement frames advance by animation, not facing");
        }
    }

    static const int attack_frames[] = { 80, 88, 96 };
    for (int i = 0; i < (int)(sizeof(attack_frames) / sizeof(attack_frames[0])); ++i) {
        const FinCommand *command = fin_layer_command_at(
            &trsc_fin, "TRSCFIREA0", "trsc", 1, i);
        if (!command || command->frame != attack_frames[i]) {
            fprintf(stderr, "TRSCFIREA0 frame %d is %d, expected %d\n", i,
                    command ? command->frame : -1, attack_frames[i]);
            return fail("Trooper attack preserves its native frame order");
        }
    }
    return 0;
}

void A_Look(mobj_t *unit) { (void)unit; }
void A_Chase(mobj_t *unit) { (void)unit; }
void A_DC_MuzzleFlash(mobj_t *unit) { (void)unit; }
void A_Attack(mobj_t *unit) { (void)unit; }
const uint32_t dc_random_table[256] = {0};
void A_Explode(mobj_t *unit) { (void)unit; }
void A_Deploy(mobj_t *unit) { (void)unit; }
void A_DC_ArtilleryExplode(mobj_t *unit) { (void)unit; }
void A_DC_Artifact(mobj_t *unit)         { (void)unit; }
void A_DC_ReaperDeath(mobj_t *unit) { (void)unit; }
void A_DC_Arrive(mobj_t *unit) { (void)unit; }
void A_DC_BuildingStand(mobj_t *unit) { (void)unit; }
void A_DC_ProductionReady(mobj_t *unit) { (void)unit; }
void A_DC_Vent(mobj_t *unit) { (void)unit; }
void A_DC_Drop(mobj_t *unit) { (void)unit; }
void DC_DrawUnitOverlays(const unitoverlaycontext_t *ctx) { (void)ctx; }

static int assert_reaper_move_timing(void) {
    static const int expected_tics[] = {4, 3, 3, 4, 1, 3, 3, 1};
    const state_t *run = &states[S_REAP_RUN1];
    if (P_StateFrames(run) != 8 || run->nextstate != S_REAP_RUN1)
        return fail("Reaper movement is one looping eight-frame run");
    for (int i = 0; i < 8; ++i) {
        if (P_StateTics(run, i) != expected_tics[i]) {
            fprintf(stderr, "Reaper run frame %d has %d tics, expected %d\n",
                    i + 1, P_StateTics(run, i), expected_tics[i]);
            return fail("Reaper movement preserves native FIN timing");
        }
    }
    return 0;
}

static int assert_barracks_trooper_release_timing(void) {
    int total_tics = 0;
    const state_t *release = &states[S_BRRKPOD_BUILD_TRSC1];
    if (P_StateFrames(release) != 22 || release->group != 6)
        return fail("Barracks Trooper release is one 22-frame run");
    for (int frame = 0; frame < 22; ++frame) {
        int tics = P_StateTics(release, frame);
        if (tics < 1 || tics > 2)
            return fail("Barracks Trooper release uses native FIN runtime timing");
        total_tics += tics;
    }
    int state_id = release->nextstate;
    if (total_tics != 44 || state_id != S_PRODUCTION_READY ||
        states[state_id].tics != 0 || states[state_id].action != A_DC_ProductionReady ||
        states[state_id].nextstate != S_NULL)
        return fail("Barracks Trooper release preserves native time and terminates after notifying its producer");
    return 0;
}

static int assert_exploiter_16_direction_states(void) {
    FinInfo expl_fin;
    if (!load_fin_info("data/DCOLONY/ANIMATE/EXPL.FIN", "EXPL", &expl_fin))
        return fail("load EXPL.FIN for direction validation");
    for (int code = 0; code < 16; ++code) {
        char stand_label[32];
        char move_label[32];
        int suffix = (16 - code) & 15;
        snprintf(stand_label, sizeof(stand_label), "EXPLSTAND%d", suffix);
        snprintf(move_label, sizeof(move_label), "EXPLMOVE%d", suffix);
        const FinCommand *stand = fin_layer_command_at(&expl_fin, stand_label, "expl", 1, 0);
        const FinCommand *move1 = fin_layer_command_at(&expl_fin, move_label, "expl", 1, 0);
        const FinCommand *move2 = fin_layer_command_at(&expl_fin, move_label, "expl", 1, 1);
        if ((!(code & 1) && !stand) || ((code & 1) && stand) || !move1 || !move2) {
            return fail("Exploiter FIN has eight STAND and sixteen MOVE directions");
        }
    }
    return 0;
}

static int assert_generated_mobj_table_coverage(void) {
    /* the saved type ranges include two groups of expansion-only objects */
    if (game_info.mobjinfo != mobjinfo || MT_SCOUT_BOMB + 1 != MT_VATO || game_info.mobj_type_count != NUMMOBJTYPES || game_info.sprite_count != NUMSPRITES || game_info.state_count != NUM_DC_STATES) {
        return fail("base game object, sprite and state boundaries");
    }
    for (int type = MT_HUMAN_COMMANDER; type < MT_SNAK; ++type) {
        int state = mobjinfo[type].spawnstate;
        if (state <= S_NULL || state >= NUM_DC_STATES || states[state].sprite >= NUMSPRITES) {
            return fail("scenario actor without a base sprite");
        }
    }
    for (int type = MT_VATO; type < NUMMOBJTYPES; ++type) {
        if (type >= MT_HUMAN_COMMANDER && type < MT_SNAK) {
            continue;
        }
        int state = mobjinfo[type].spawnstate;
        if (type < MT_HUMAN_COMMANDER ? state < NUMSTATES || state >= NUM_COUNCIL_STATES : state < NUM_DC_V2_STATES || state >= NUM_DC_STATES) {
            return fail("Council Wars object without expansion spawn state");
        }
        int sprite = states[state].sprite;
        if (sprite < NUMSPRITES || sprite >= NUM_COUNCIL_SPRITES || !sprnames[sprite] || !sprnames[sprite][0]) {
            return fail("Council Wars spawn state without expansion sprite");
        }
    }
    return 0;
}

static int assert_dropship_state_chain(void) {
    if (mobjinfo[MT_DROPSHIP].spawnstate != S_DROP_UNLOAD1 ||
        mobjinfo[MT_DROPSHIP].seestate != S_DROP_MOVE1 ||
        states[S_DROP_UNLOAD1].action != A_DC_Arrive ||
        P_StateFrames(&states[S_DROP_MOVE1]) != 10 ||
        states[S_DROP_MOVE1].nextstate != S_DROP_MOVE1 ||
        states[S_DROP_UNLOAD1].nextstate != S_DROP_UNLOAD2 ||
        P_StateFrames(&states[S_DROP_UNLOAD2]) != 9 ||
        states[S_DROP_UNLOAD2].nextstate != S_DROP_RELEASE ||
        states[S_DROP_RELEASE].action != A_DC_Drop ||
        states[S_DROP_RELEASE].tics != 0) {
        return fail("Dropship uses native frame chains and a payload-release action");
    }
    return 0;
}

int main(void) {
    if (assert_dark_colony_city_fin_alignment() != 0) return 1;
    if (assert_trooper_animation_pivots() != 0) return 1;
    if (assert_trooper_sequence_frame_layout() != 0) return 1;
    if (assert_reaper_move_timing() != 0) return 1;
    if (assert_barracks_trooper_release_timing() != 0) return 1;
    if (assert_exploiter_16_direction_states() != 0) return 1;
    if (assert_generated_mobj_table_coverage() != 0) return 1;
    if (assert_dropship_state_chain() != 0) return 1;
    printf("PASS: Dark Colony SPR/FIN layout alignment is data-consistent\n");
    return 0;
}

#include "d2k_local.h"
#include "w_aud.h"
#include <strings.h>

/* SOUND.RS starts with the byte length of its directory. Each NUL-terminated
 * file name is followed by an absolute offset and size, both little-endian. */
static void load_click(const char *root, int id) {
    blob_t bank;
    char path[1024];
    M_PathJoin(path, sizeof(path), root, "Data/GAMESFX/SOUND.RS");
    if (!D2K_ResolvePath(path, false) || !W_ReadFile(path, &bank)) return;
    if (bank.size >= 4 && read_u32_le(bank.bytes) <= bank.size - 4) {
        const uint8_t *p = bank.bytes + 4, *end = p + read_u32_le(bank.bytes);
        while (p < end) {
            const uint8_t *zero = memchr(p, 0, (size_t)(end - p));
            if (!zero || end - zero < 9) break;
            if (!strcasecmp((const char *)p, "BUTTON1.WAV")) {
                uint32_t offset = read_u32_le(zero + 1), size = read_u32_le(zero + 5);
                if (offset <= bank.size && size <= bank.size - offset)
                    S_LoadSound(id, bank.bytes + offset, size);
                break;
            }
            p = zero + 9;
        }
    }
    W_FreeFile(&bank);
}

/* samples.uib maps REP (selection) and CON (order) to the short voice
 * samples below. Keep only the current house's voices in memory. */
enum { INFANTRY, VEHICLE, ENGINEER, FREMEN, SABOTEUR, SARDAUKAR, VOICES };
static int voice[VOICES][2];
static bool have_house;
static int lost_unit, lost_building, ready, low_money;

static bool load_voice(const char *root, const char *name, int id) {
    S_UnloadSound(id);
    d2k_aud_t stream;
    if (!D2K_OpenAUD(&stream, root, M_va("Data/GAMESFX/%s.AUD", name))) return false;
    bool ok = false;
    if (stream.decoded && stream.decoded <= 1024 * 1024) {
        size_t bytes = stream.decoded, pos = 0;
        uint8_t *data = malloc(bytes);
        if (data) {
            int16_t block[D2K_AUD_SAMPLES];
            int frames;
            while ((frames = D2K_ReadAUD(&stream, block)) > 0) {
                for (int i = 0; i < frames; ++i) {
                    uint16_t value = (uint16_t)block[i];
                    data[pos++] = (uint8_t)value;
                    data[pos++] = (uint8_t)(value >> 8);
                }
            }
            if (!frames && pos) ok = S_LoadPCM(id, data, pos, 22050, 1, 16);
            free(data);
        }
    }
    fclose(stream.file);
    return ok;
}

static void load_group(const char *root, int role, char house, char category, int variants) {
    for (int action = 0; action < 2; ++action) {
        sfxinfo_t *group = S_Sfx(voice[role][action]);
        if (!group) continue;
        group->numlinks = group->next = 0;
        for (int n = 1; n <= variants; ++n) {
            const char *name = M_va("%c_%c%s%d", house, category, action ? "CONF" : "SEL", n);
            int id = group->links[n - 1];
            if (load_voice(root, name, id)) {
                group->links[n - 1] = group->links[group->numlinks];
                group->links[group->numlinks++] = id;
            }
        }
    }
}

static bool init(const char *root) {
    int click = S_AddSfx(&(sfxinfo_t){0});
    if (click != 1) return false;
    load_click(root, click);
    for (int role = 0; role < VOICES; ++role) {
        for (int event = 0; event < 2; ++event) {
            int id = S_AddSfx(&(sfxinfo_t){.norepeat = true});
            voice[role][event] = id;
            sfxinfo_t *group = S_Sfx(id);
            if (!group) return false;
            for (int i = 0; i < 4; ++i) group->links[i] = S_AddSfx(&(sfxinfo_t){0});
        }
    }
    lost_unit = S_AddSfx(&(sfxinfo_t){.instances = 1});
    lost_building = S_AddSfx(&(sfxinfo_t){.instances = 1});
    low_money = S_AddSfx(&(sfxinfo_t){.instances = 1});
    ready = S_AddSfx(&(sfxinfo_t){.instances = 1});
    have_house = false;
    D2K_MusicStart(root, NULL);
    return true;
}

static void start_level(const level_t *map, const char *root) {
    have_house = false;
    D2K_MusicStart(root, map);
    if (!map || (unsigned)consoleplayer >= 8) return;
    unsigned side = map->player_colors[consoleplayer];
    if (side >= 3) return;
    have_house = true;
    char house = "AHO"[side];
    load_group(root, INFANTRY, house, 'I', 3);
    load_group(root, VEHICLE, house, 'V', 3);
    load_group(root, ENGINEER, house, 'E', 3);
    load_group(root, FREMEN, 'A', 'F', 4);
    load_group(root, SABOTEUR, 'O', 'S', 3);
    load_group(root, SARDAUKAR, 'G', 'S', 2);
    load_voice(root, M_va("%cI_ULOST", house), lost_unit);
    load_voice(root, M_va("%cI_BLOST", house), lost_building);
    load_voice(root, M_va("%cI_MONEY", house), low_money);
    load_voice(root, M_va("%cI_UNRDY", house), ready);
}

static int actor_sound(const mobj_t *actor, soundevent_t event) {
    if (!have_house || !actor->info || actor->owner != consoleplayer) return 0;
    if (event == SE_DEATH) return actor->type_id > D2K_UNIT_TYPES ? lost_building : lost_unit;
    if (event == SE_READY) return ready;
    if (event == SE_NO_FUNDS) return low_money;
    if (event != SE_ACK && event != SE_SELECT) return 0;
    if (!(actor->traits & MF_MOBILE)) return 0;
    int role = actor->info->move_class == D2K_WALK ? INFANTRY : VEHICLE;
    switch (actor->type_id) {
    case 3: role = ENGINEER; break;
    case 5: case 30: role = SARDAUKAR; break;
    case 22: role = FREMEN; break;
    case 24: role = SABOTEUR; break;
    }
    return voice[role][event == SE_ACK];
}

const soundinfo_t d2k_soundinfo = {
    .init = init,
    .level_start = start_level,
    .actor_sound = actor_sound,
    .ui = {[UI_SOUND_CLICK] = 1},
};

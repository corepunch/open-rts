#include "w2_local.h"
#include "i_platform.h"

/* the CD font and text fields use one byte per character */
void G_EncodeText(char *out, size_t size, const char *utf8) {
    if (!size) {
        return;
    }
    const unsigned char *p = (const unsigned char *)utf8;
    size_t               n = 0;
    while (*p && n + 1 < size) {
        unsigned c = *p++;
        if (c >= 32 && c < 127) {
            out[n++] = (char)c;
        } else if ((c == 0xd0 || c == 0xd1) && (*p & 0xc0) == 0x80) {
            c = ((c & 31) << 6) | (*p++ & 63);
            if (c >= 0x410 && c <= 0x44f) {
                out[n++] = (char)(c < 0x440 ? c - 0x410 + 0x80 : c - 0x440 + 0xe0);
            } else if (c == 0x401 || c == 0x451) {
                out[n++] = c == 0x401 ? (char)0xf0 : (char)0xf1;
            }
        }
    }
    out[n] = 0;
}

static struct {
    char text[128];
    bool typing, team;
} chat;

bool W2_Typing(void) {
    return chat.typing;
}

void W2_ResetSession(void) {
    if (chat.typing) {
        I_StopTextInput();
    }
    memset(&chat, 0, sizeof(chat));
}

bool W2_SessionEvent(const SDL_Event *event) {
    w2_camera_event(event);
    if (!netgame || event->type == SDL_QUIT || event->type == SDL_WINDOWEVENT) {
        return false;
    }
    bool        key   = event->type == SDL_KEYDOWN;
    SDL_Keycode code  = key ? event->key.keysym.sym : SDLK_UNKNOWN;
    bool        enter = code == SDLK_RETURN || code == SDLK_KP_ENTER;
    if (!chat.typing) {
        if (menuactive || !key || event->key.repeat || W2_Playback()) {
            return false;
        }
        if (code == SDLK_F9) {
            W2_OpenDiplomacy();
            return true;
        }
        if (!enter || (event->key.keysym.mod & KMOD_ALT)) {
            return false;
        }
        chat.team   = (event->key.keysym.mod & KMOD_SHIFT) != 0;
        chat.typing = true;
        I_StartTextInput();
        return true;
    }
    size_t length = strlen(chat.text);
    if (event->type == SDL_TEXTINPUT) {
        G_EncodeText(chat.text + length, sizeof(chat.text) - length, event->text.text);
    } else if (code == SDLK_BACKSPACE && length) {
        chat.text[length - 1] = 0;
    } else if (code == SDLK_ESCAPE) {
        W2_ResetSession();
    } else if (enter && !event->key.repeat) {
        if (length) {
            ticcmd_t cmd = {.order = TC_CHAT, .target = 1u << consoleplayer};
            for (int i = 0; i < doomcom->numplayers; ++i) {
                if (!chat.team || (G_AllianceMasks(&level)[consoleplayer] & (UINT32_C(0x40000000) >> i))) {
                    cmd.target |= 1u << i;
                }
            }
            memcpy(cmd.text, chat.text, length + 1);
            if (!G_QueueTiccmd(&cmd)) {
                return true;
            }
        }
        W2_ResetSession();
    }
    return true;
}

void W2_DrawSession(app_t *app) {
    if (menuactive || (!chat_text.count && !chat.typing)) {
        return;
    }
    const bitmapfont_t *font = W2_SessionFont();
    if (!font) {
        return;
    }
    const uint8_t *ink      = V_RemapPalette(font->sprite.source_palette);
    int            previous = V_GetDrawScale();
    int            scale    = R_UIScale(app);
    irect_t        area     = G_WorldViewport(app);
    int            width    = area.w / scale - 12;
    int            y        = (area.y + area.h) / scale - 20;
    int            x        = area.x / scale + 6;
    V_SetDrawScale(scale);
    for (int i = chat_text.count - !chat.typing; i >= 0 && y > area.y / scale + 4; --i) {
        char line[272];
        bool editing = i == chat_text.count;
        if (editing) {
            char prefix[24];
            G_EncodeText(prefix, sizeof(prefix), W2_Russian() ? (chat.team ? "Союзники" : "Все") : (chat.team ? "Allies" : "All"));
            const char *start = chat.text;
            do {
                snprintf(line, sizeof(line), "%s: %s_", prefix, start);
            } while (*start++ && V_TextWidth(font, line) > width);
        } else {
            snprintf(line, sizeof(line), "%s", chat_text.messages[i].text);
        }
        int end = (int)strlen(line);
        while (end && V_TextWidth(font, line) > width) {
            line[--end] = 0;
        }
        V_FillRect((irect_t){x - 3, y - 2, editing ? width + 6 : V_TextWidth(font, line) + 6, 16}, V_NearestIndex(0xff101010u));
        V_DrawText((ivec2_t){x, y}, font, line, ink);
        y -= 18;
    }
    V_SetDrawScale(previous);
}

const char *W2_OptionText(int option, int row) {
    static const char *const labels[][2] = {
        {"Map stock", "По карте"}, {"Low", "Мало"}, {"Medium", "Средне"}, {"High", "Много"},
        {"Map army", "Армия карты"}, {"Worker", "Рабочий"},
        {"Fog on", "Туман вкл"}, {"Fog off", "Туман выкл"},
        {"Hidden", "Скрыта"}, {"Known", "Изучена"}, {"Revealed", "Открыта"},
        {"Easy", "Легко"}, {"Normal", "Норма"}, {"Hard", "Сложно"}, {"Nightmare", "Кошмар"}, {"Hell", "Ад"},
        {"Map AI", "ИИ карты"}, {"No AI", "Без ИИ"}, {"Solo", "Один"},
        {"Enemy", "Враг"}, {"Ally", "Союзник"}, {"Neutral", "Нейтрал"}, {"Ally + enemy", "Союз и бой"},
        {"No vision", "Нет обзора"}, {"Share vision", "Дать обзор"},
        {"Map plan", "По карте"}, {"Land AI", "Суша"}, {"Sea AI", "Море"}, {"Air AI", "Воздух"}, {"Passive", "Пассивный"}
    };
    static const uint8_t offsets[] = {0, 4, 6, 8, 11, 16, 19, 23, 25};
    static char          text[40];
    bool                 ru = W2_Russian();
    if (option < -1 || option > 8 || row < 0 || row > 8) {
        return "";
    }
    if (option == -1 && row) {
        G_EncodeText(text, sizeof(text), M_va(ru ? "Группа %d" : "Team %d", row));
    } else if (option == 5 && row && row < 8) {
        G_EncodeText(text, sizeof(text), M_va(ru ? "ИИ: %d" : "AI: %d", row));
    } else {
        unsigned index = option == -1 ? 18 : option == 5 && row == 8 ? 17 : offsets[option] + row;
        if (index >= sizeof(labels) / sizeof(*labels)) {
            return "";
        }
        G_EncodeText(text, sizeof(text), labels[index][ru]);
    }
    return text;
}

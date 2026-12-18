#include "engine.h"
#include "i_platform.h"
#include <stddef.h>

/* A linked game already owns a single world. Bind its platform for the
 * duration of D_RunGame, including network and input cleanup. */
const RtsHost *rts_host;
const RtsConfig *rts_config;

static struct {
    Uint8 keys[SDL_NUM_SCANCODES];
    SDL_Keymod mods;
    Uint32 buttons;
    SDL_MouseButtonEvent last_press;
    SDL_Event pending;
    bool typing;
    uint64_t previous, fraction;
    bool clock_started;
} state;

void I_LoadingProgress(uint32_t stage, uint32_t percent) {
    if (rts_host && rts_host->size >= offsetof(RtsHost, loading_progress) + sizeof(rts_host->loading_progress) && rts_host->loading_progress) {
        rts_host->loading_progress(rts_host->userdata, stage, percent);
    }
}

void I_DriverLog(const char *format, ...) {
    va_list args;
    va_start(args, format);
    if (rts_host->log) {
        char message[1024];
        vsnprintf(message, sizeof(message), format, args);
        rts_host->log(rts_host->userdata, message);
    } else {
        vfprintf(stderr, format, args);
    }
    va_end(args);
}

int rts_run(const RtsHost *host, const RtsConfig *config) {
    if (rts_host || !host || host->version != RTS_HOST_VERSION || host->size < offsetof(RtsHost, video_rgba) ||
        !host->video || !host->poll_event || !host->time_us || !host->sleep_ms ||
        !config || !config->data_directory || !config->data_directory[0] ||
        !config->user_directory || !config->user_directory[0]) return 1;

    const RtsNetwork *net = host->network;
    if (net && (!net->open || !net->close || !net->send || !net->receive || !net->resolve)) return 1;
    if ((config->width || config->height) &&
        (config->width < 320 || config->width > 8192 || config->height < 240 || config->height > 8192)) return 1;

    /* The network option parser compacts argv in place. Keep the host's array intact. */
    if (config->argc < 0 || config->argc > INT_MAX - 2 || (config->argc && !config->argv)) return 1;
    char **args = calloc((size_t)config->argc + 2, sizeof(*args));
    if (!args) return 1;
    args[0] = (char *)g_game_id;
    for (int i = 0; i < config->argc; ++i) {
        if (!config->argv[i]) { free(args); return 1; }
        args[i + 1] = (char *)config->argv[i];
    }

    memset(&state, 0, sizeof(state));
    rts_host = host;
    rts_config = config;
    /* Reset the process defaults before the game and profile override them. */
    nosound = paused = false;
    menuactive = menuerror = menuleave = menuinlevel = false;
    game_speed = 100;
    int status = D_RunGame(config->argc + 1, args);
    D_QuitNetGame();
    I_StopTextInput();
    rts_config = NULL;
    rts_host = NULL;
    free(args);
    return status;
}

static void text_input(bool enable) {
    if (enable == state.typing) return;
    state.typing = enable;
    if (rts_host->text_input) rts_host->text_input(rts_host->userdata, enable);
}

void I_StartTextInput(void) { text_input(true); }
void I_StopTextInput(void) { text_input(false); }
SDL_bool I_IsTextInputActive(void) { return state.typing ? SDL_TRUE : SDL_FALSE; }
SDL_Keymod I_GetModState(void) { return state.mods; }

const Uint8 *I_GetKeyboardState(int *count) {
    if (count) *count = SDL_NUM_SCANCODES;
    return state.keys;
}

/* Physical shortcuts use the unshifted USB keyboard layout. Typed text
 * arrives separately, so a host's SDL keyboard layout is never modified. */
static SDL_Keycode key_symbol(uint32_t code) {
    static const char ascii[] = "abcdefghijklmnopqrstuvwxyz1234567890\r\033\b\t -=[]\\#;'`,./";
    _Static_assert(sizeof(ascii) - 1 == SDL_SCANCODE_SLASH - SDL_SCANCODE_A + 1,
                   "USB keyboard range must match the key map");
    if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_SLASH)
        return ascii[code - SDL_SCANCODE_A];
    if (code == SDL_SCANCODE_DELETE) return SDLK_DELETE;
    return SDL_SCANCODE_TO_KEYCODE(code);
}

/* The joining dialog can return a quit event to the outer loop. */
int I_PushEvent(SDL_Event *event) {
    if (!event || state.pending.type) return -1;
    state.pending = *event;
    return 1;
}

int I_PollEvent(SDL_Event *event) {
    if (state.pending.type) {
        *event = state.pending;
        state.pending.type = 0;
        return 1;
    }

    RtsEvent input;
    while (rts_host->poll_event(rts_host->userdata, &input)) {
        *event = (SDL_Event){0};
        event->common.timestamp = I_GetTicks();
        switch (input.type) {
        case RTS_EVENT_KEY: {
            uint32_t code = input.key.scancode, mods = input.key.modifiers;
            if (!code || code >= SDL_NUM_SCANCODES) continue;
            state.keys[code] = input.key.down ? SDL_PRESSED : SDL_RELEASED;
            state.mods = (SDL_Keymod)(((mods & RTS_MOD_SHIFT) ? KMOD_SHIFT : 0) |
                                      ((mods & RTS_MOD_CTRL) ? KMOD_CTRL : 0) |
                                      ((mods & RTS_MOD_ALT) ? KMOD_ALT : 0) |
                                      ((mods & RTS_MOD_GUI) ? KMOD_GUI : 0));
            event->type = input.key.down ? SDL_KEYDOWN : SDL_KEYUP;
            event->key.state = state.keys[code];
            event->key.repeat = input.key.repeat;
            event->key.keysym.scancode = (SDL_Scancode)code;
            event->key.keysym.sym = key_symbol(code);
            event->key.keysym.mod = (Uint16)state.mods;
            break;
        }
        case RTS_EVENT_TEXT:
            if (!state.typing) continue;
            event->type = SDL_TEXTINPUT;
            memcpy(event->text.text, input.text, sizeof(event->text.text) - 1);
            break;
        case RTS_EVENT_MOTION:
            event->type = SDL_MOUSEMOTION;
            event->motion.x = input.motion.x;
            event->motion.y = input.motion.y;
            event->motion.xrel = input.motion.dx;
            event->motion.yrel = input.motion.dy;
            event->motion.state = state.buttons;
            break;
        case RTS_EVENT_BUTTON: {
            uint32_t button = input.button.button;
            if (!button || button > SDL_BUTTON_X2) continue;
            event->type = input.button.down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
            event->button.state = input.button.down ? SDL_PRESSED : SDL_RELEASED;
            event->button.button = (Uint8)button;
            event->button.x = input.button.x;
            event->button.y = input.button.y;
            if (input.button.down) {
                state.buttons |= SDL_BUTTON(button);
                const SDL_MouseButtonEvent *last = &state.last_press;
                bool twice = last->button == button && event->button.timestamp - last->timestamp <= 500 &&
                             llabs((int64_t)event->button.x - last->x) <= 4 && llabs((int64_t)event->button.y - last->y) <= 4;
                event->button.clicks = twice ? 2 : 1;
                state.last_press = event->button;
            } else {
                state.buttons &= ~SDL_BUTTON(button);
                event->button.clicks = state.last_press.clicks;
            }
            break;
        }
        case RTS_EVENT_WHEEL:
            event->type = SDL_MOUSEWHEEL;
            event->wheel.x = input.wheel.x;
            event->wheel.y = input.wheel.y;
            break;
        case RTS_EVENT_QUIT:
            event->type = SDL_QUIT;
            break;
        default:
            continue;
        }
        return 1;
    }
    return 0;
}

void I_PresentFrame(void) {
    if (!screens[0].pixels || screens[0].w <= 0 || screens[0].h <= 0) return;
    uint32_t palette[256];
    for (int i = 0; i < 256; ++i) palette[i] = vpalette[i] | 0xff000000u;
    RtsFrame frame = { screens[0].pixels, palette, screens[0].w, screens[0].h, screens[0].w };
    rts_host->video(rts_host->userdata, &frame);

    /* Frame pacing belongs to the host. Carry fractional samples and bound
     * the backlog after a loading screen or a suspended window. */
    int rate = I_SoundSampleRate();
    if (!rts_host->audio || rate <= 0) return;
    uint64_t now = I_GetPerformanceCounter();
    uint64_t elapsed = state.clock_started && now >= state.previous ? now - state.previous : 0;
    state.clock_started = true;
    state.previous = now;
    state.fraction += (elapsed < 100000 ? elapsed : 100000) * rate;
    int16_t pcm[2048];
    while (state.fraction >= 1000000) {
        uint32_t frames = (uint32_t)(state.fraction / 1000000);
        if (frames > 1024) frames = 1024;
        if (I_CaptureSound(pcm, (int)frames)) {
            RtsAudio audio = { pcm, frames, (uint32_t)rate };
            rts_host->audio(rts_host->userdata, &audio);
        }
        state.fraction -= (uint64_t)frames * 1000000;
    }
}

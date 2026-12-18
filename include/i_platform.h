#ifndef OPEN_RTS_INCLUDE_I_PLATFORM_H
#define OPEN_RTS_INCLUDE_I_PLATFORM_H

#include <SDL.h>
#include <stdio.h>

#ifdef RTS_EMBEDDED
#include "rts_embed.h"

extern const RtsHost *rts_host;
extern const RtsConfig *rts_config;

int D_RunGame(int argc, char **argv);
void I_PresentFrame(void);
void I_LoadingProgress(uint32_t stage, uint32_t percent);
void I_DriverLog(const char *format, ...);
int I_PollEvent(SDL_Event *event);
int I_PushEvent(SDL_Event *event);
const Uint8 *I_GetKeyboardState(int *count);
SDL_Keymod I_GetModState(void);
void I_StartTextInput(void);
void I_StopTextInput(void);
SDL_bool I_IsTextInputActive(void);

static inline Uint64 I_GetPerformanceCounter(void) { return rts_host->time_us(rts_host->userdata); }
static inline Uint64 I_GetPerformanceFrequency(void) { return 1000000; }
static inline Uint64 I_GetTicks64(void) { return I_GetPerformanceCounter() / 1000; }
static inline Uint32 I_GetTicks(void) { return (Uint32)I_GetTicks64(); }
static inline void I_Delay(Uint32 ms) { rts_host->sleep_ms(rts_host->userdata, ms); }
static inline void I_SetWindowTitle(SDL_Window *window, const char *title) {
    (void)window;
    (void)title;
}

#else
#define I_LoadingProgress(stage, percent) ((void)0)
#define I_DriverLog(...) fprintf(stderr, __VA_ARGS__)
#define I_SetWindowTitle SDL_SetWindowTitle
#define I_PollEvent SDL_PollEvent
#define I_PushEvent SDL_PushEvent
#define I_GetKeyboardState SDL_GetKeyboardState
#define I_GetModState SDL_GetModState
#define I_StartTextInput SDL_StartTextInput
#define I_StopTextInput SDL_StopTextInput
#define I_IsTextInputActive SDL_IsTextInputActive
#define I_GetPerformanceCounter SDL_GetPerformanceCounter
#define I_GetPerformanceFrequency SDL_GetPerformanceFrequency
#define I_GetTicks64 SDL_GetTicks64
#define I_GetTicks SDL_GetTicks
#define I_Delay SDL_Delay
#endif
#endif /* OPEN_RTS_INCLUDE_I_PLATFORM_H */

/*
 * reelcore can play sound through SDL2's audio (REELCORE_AUDIO=sdl); on
 * RISC OS it plays through SharedSoundBuffer, and MiniBrowser has no SDL2.
 * These stand in for the SDL2 calls reelcore makes and say there is no SDL,
 * so reelcore keeps to SharedSoundBuffer.
 *
 * Copyright (c) 2026 Andrew Youll. BSD-2-Clause.
 */
#include <stdlib.h>
#include <stdint.h>

int SDL_InitSubSystem(uint32_t flags) { (void)flags; return -1; }
uint32_t SDL_WasInit(uint32_t flags) { (void)flags; return 0; }
const char *SDL_GetError(void) { return "SDL isn't in this program"; }
const char *SDL_GetCurrentAudioDriver(void) { return NULL; }
uint32_t SDL_OpenAudioDevice(const char *device, int iscapture, const void *desired, void *obtained, int allowed)
{ (void)device; (void)iscapture; (void)desired; (void)obtained; (void)allowed; return 0; }
void SDL_PauseAudioDevice(uint32_t dev, int pause) { (void)dev; (void)pause; }
void SDL_CloseAudioDevice(uint32_t dev) { (void)dev; }
int SDL_QueueAudio(uint32_t dev, const void *data, uint32_t len) { (void)dev; (void)data; (void)len; return -1; }
uint32_t SDL_GetQueuedAudioSize(uint32_t dev) { (void)dev; return 0; }
void SDL_ClearQueuedAudio(uint32_t dev) { (void)dev; }
void SDL_MixAudioFormat(uint8_t *dst, const uint8_t *src, uint16_t format, uint32_t len, int volume)
{ (void)dst; (void)src; (void)format; (void)len; (void)volume; }
char *SDL_getenv(const char *name) { return getenv(name); }
int SDL_setenv(const char *name, const char *value, int overwrite) { return setenv(name, value, overwrite); }

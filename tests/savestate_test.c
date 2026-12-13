/* Savestate regression test for snes9x2002.
 *
 * Loads the core with a synthetic LoROM, then checks:
 *  - two serializes of the same state are byte-identical even when the
 *    heap hands back differently-poisoned memory (no uninitialised bytes
 *    leak into the state),
 *  - loading a state lands in the same state every time,
 *  - a truncated buffer is rejected instead of being overrun,
 *  - with -DCOUNT_ALLOCS, serialize/unserialize perform no heap
 *    allocations once the game is running.
 *
 * usage: savestate_test <path to snes9x2002_libretro.so> */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <dlfcn.h>
#include <malloc.h>

#include "libretro.h"

#ifdef COUNT_ALLOCS
extern void *__libc_malloc(size_t);
extern void *__libc_calloc(size_t, size_t);
extern void *__libc_realloc(void *, size_t);
extern void  __libc_free(void *);

static volatile int counting    = 0;
static volatile long alloc_calls = 0;

void *malloc(size_t n)
{
   if (counting)
      alloc_calls++;
   return __libc_malloc(n);
}

void *calloc(size_t a, size_t b)
{
   if (counting)
      alloc_calls++;
   return __libc_calloc(a, b);
}

void *realloc(void *p, size_t n)
{
   if (counting)
      alloc_calls++;
   return __libc_realloc(p, n);
}

void free(void *p)
{
   __libc_free(p);
}
#endif

static void (*p_init)(void);
static void (*p_deinit)(void);
static void (*p_set_environment)(retro_environment_t);
static void (*p_set_video_refresh)(retro_video_refresh_t);
static void (*p_set_audio_sample)(retro_audio_sample_t);
static void (*p_set_audio_sample_batch)(retro_audio_sample_batch_t);
static void (*p_set_input_poll)(retro_input_poll_t);
static void (*p_set_input_state)(retro_input_state_t);
static bool (*p_load_game)(const struct retro_game_info *);
static void (*p_unload_game)(void);
static void (*p_run)(void);
static size_t (*p_serialize_size)(void);
static bool (*p_serialize)(void *, size_t);
static bool (*p_unserialize)(const void *, size_t);

static int failures = 0;

static void check(int cond, const char *what)
{
   printf("%s: %s\n", cond ? "PASS" : "FAIL", what);
   if (!cond)
      failures++;
}

static void log_cb(enum retro_log_level level, const char *fmt, ...)
{
   (void)level;
   (void)fmt;
}

static bool env_cb(unsigned cmd, void *data)
{
   switch (cmd)
   {
      case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
         return true;
      case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
         ((struct retro_log_callback *)data)->log = log_cb;
         return true;
      default:
         break;
   }
   return false;
}

static void video_cb(const void *d, unsigned w, unsigned h, size_t p)
{
   (void)d; (void)w; (void)h; (void)p;
}

static void audio_cb(int16_t l, int16_t r) { (void)l; (void)r; }

static size_t audio_batch_cb(const int16_t *d, size_t frames)
{
   (void)d;
   return frames;
}

static void poll_cb(void) { }

static int16_t input_cb(unsigned port, unsigned dev, unsigned idx, unsigned id)
{
   (void)port; (void)dev; (void)idx; (void)id;
   return 0;
}

/* 64 KiB LoROM: talk to the APU ports in a loop so the SPC700 and the
 * DSP state are live when the state is taken. The second bank is zero
 * apart from plausible size bytes where the header probes look (HiROM,
 * and LoROM behind a copier header), so they read defined, in-range
 * data. */
static void build_rom(unsigned char *rom)
{
   static const unsigned char code[] =
   {
      0x78,             /* sei            */
      0x18,             /* clc            */
      0xFB,             /* xce            */
      0xA9, 0x00,       /* lda #$00       */
      0x8F, 0x00, 0x42, 0x00, /* sta $004200 */
      /* loop: */
      0xAD, 0x40, 0x21, /* lda $2140      */
      0x8D, 0x41, 0x21, /* sta $2141      */
      0x1A,             /* inc a          */
      0x8D, 0x40, 0x21, /* sta $2140      */
      0x80, 0xF4        /* bra loop       */
   };
   unsigned sum = 0;
   unsigned i;

   memset(rom, 0xEA, 0x8000);
   memset(rom + 0x8000, 0x00, 0x8000);
   rom[0xFFD7] = 0x08;
   rom[0x81D7] = 0x08;
   memcpy(rom, code, sizeof(code));

   memcpy(rom + 0x7FC0, "SAVESTATE TEST       ", 21);
   rom[0x7FD5] = 0x20; /* LoROM, slow */
   rom[0x7FD6] = 0x00; /* ROM only    */
   rom[0x7FD7] = 0x08; /* 256 KiB     */
   rom[0x7FD8] = 0x00; /* no SRAM     */
   rom[0x7FD9] = 0x01;
   rom[0x7FDA] = 0x33;
   rom[0x7FDB] = 0x00;
   rom[0x7FFC] = 0x00; /* reset -> $8000 */
   rom[0x7FFD] = 0x80;
   rom[0x7FEA] = 0x00; /* NMI   -> $8000 */
   rom[0x7FEB] = 0x80;

   rom[0x7FDC] = 0xFF;
   rom[0x7FDD] = 0xFF;
   rom[0x7FDE] = 0x00;
   rom[0x7FDF] = 0x00;
   for (i = 0; i < 0x10000; i++)
      sum += rom[i];
   sum &= 0xFFFF;
   rom[0x7FDE] = sum & 0xFF;
   rom[0x7FDF] = sum >> 8;
   rom[0x7FDC] = (~sum) & 0xFF;
   rom[0x7FDD] = ((~sum) >> 8) & 0xFF;
}

#define LOAD(sym, name) \
   do { \
      *(void **)(&sym) = dlsym(core, name); \
      if (!sym) { fprintf(stderr, "missing %s\n", name); return 2; } \
   } while (0)

int main(int argc, char **argv)
{
   static unsigned char rom[0x10000];
   struct retro_game_info info;
   unsigned char *a, *b, *c;
   void *core;
   size_t size;
   int i;

   if (argc < 2)
   {
      fprintf(stderr, "usage: %s core.so\n", argv[0]);
      return 2;
   }

   core = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!core)
   {
      fprintf(stderr, "dlopen: %s\n", dlerror());
      return 2;
   }

   LOAD(p_init, "retro_init");
   LOAD(p_deinit, "retro_deinit");
   LOAD(p_set_environment, "retro_set_environment");
   LOAD(p_set_video_refresh, "retro_set_video_refresh");
   LOAD(p_set_audio_sample, "retro_set_audio_sample");
   LOAD(p_set_audio_sample_batch, "retro_set_audio_sample_batch");
   LOAD(p_set_input_poll, "retro_set_input_poll");
   LOAD(p_set_input_state, "retro_set_input_state");
   LOAD(p_load_game, "retro_load_game");
   LOAD(p_unload_game, "retro_unload_game");
   LOAD(p_run, "retro_run");
   LOAD(p_serialize_size, "retro_serialize_size");
   LOAD(p_serialize, "retro_serialize");
   LOAD(p_unserialize, "retro_unserialize");

   p_set_environment(env_cb);
   p_init();
   p_set_video_refresh(video_cb);
   p_set_audio_sample(audio_cb);
   p_set_audio_sample_batch(audio_batch_cb);
   p_set_input_poll(poll_cb);
   p_set_input_state(input_cb);

   build_rom(rom);
   memset(&info, 0, sizeof(info));
   info.path = "savestate_test.sfc";
   info.data = rom;
   info.size = sizeof(rom);

   if (!p_load_game(&info))
   {
      fprintf(stderr, "load_game failed\n");
      return 2;
   }

   for (i = 0; i < 30; i++)
      p_run();

   size = p_serialize_size();
   check(size > 0, "serialize_size is non-zero");

   a = (unsigned char *)malloc(size);
   b = (unsigned char *)malloc(size);
   c = (unsigned char *)malloc(size);
   memset(a, 0x00, size);
   memset(b, 0xFF, size);

#ifndef COUNT_ALLOCS
   mallopt(M_PERTURB, 0x5A);
#endif
   check(p_serialize(a, size), "serialize #1");
#ifndef COUNT_ALLOCS
   mallopt(M_PERTURB, 0xA5);
#endif
   check(p_serialize(b, size), "serialize #2");
#ifndef COUNT_ALLOCS
   mallopt(M_PERTURB, 0);
#endif
   check(memcmp(a, b, size) == 0,
         "back-to-back states are byte-identical");

   /* Loading the same state must always land in the same state. */
   check(p_unserialize(a, size), "unserialize");
   check(p_serialize(b, size), "serialize after unserialize");
   for (i = 0; i < 3; i++)
      p_run();
   check(p_unserialize(a, size), "unserialize after running on");
   check(p_serialize(c, size), "serialize after rewind");
   check(memcmp(b, c, size) == 0, "rewinding lands in the same state");

   check(!p_serialize(c, size / 2), "short buffer rejected on save");
   check(!p_unserialize(a, size / 2), "short buffer rejected on load");
   check(p_unserialize(a, size), "state still loads after rejections");

#ifdef COUNT_ALLOCS
   alloc_calls = 0;
   counting    = 1;
   for (i = 0; i < 8; i++)
   {
      p_serialize(c, size);
      p_unserialize(c, size);
      p_run();
   }
   counting = 0;
   printf("heap allocations in 8 serialize/unserialize/run cycles: %ld\n",
         alloc_calls);
   check(alloc_calls == 0, "no heap allocation per serialize/unserialize");
#endif

   free(a);
   free(b);
   free(c);
   p_unload_game();
   p_deinit();
   dlclose(core);

   printf("%s\n", failures ? "FAILED" : "ALL PASSED");
   return failures ? 1 : 0;
}

/* Renderer consistency test for snes9x2002.
 *
 * Runs the test ROMs through two builds of the core and requires every
 * frame to be identical. tests/rom/render.s covers BG modes 0-3 and 5-7,
 * colour math, windows, mosaic and mode 7; tests/rom/sound.s draws colour
 * math on the backdrop in multi-line spans. CI compares the ARM_ASM build
 * at -O0 and -O3: the renderer's inline asm must not depend on how the
 * compiler allocates registers around it.
 *
 * usage: render_test <core A> <core B> */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <dlfcn.h>
#include <unistd.h>

#include "libretro.h"
#include "rom/render_rom.h"
#include "rom/sound_rom.h"

#define FRAMES 480

static unsigned long  hashes[FRAMES];
static unsigned       frames;
static unsigned       varied;
static int            failures = 0;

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

static void video_cb(const void *data, unsigned w, unsigned h, size_t pitch)
{
   unsigned long hash = 2166136261UL;
   unsigned x, y;
   unsigned distinct = 0;
   uint16_t first;

   if (frames >= FRAMES)
      return;

   if (data)
   {
      first = *(const uint16_t *)data;
      for (y = 0; y < h; y++)
      {
         const uint16_t *row = (const uint16_t *)((const char *)data + y * pitch);
         for (x = 0; x < w; x++)
         {
            hash = (hash ^ row[x]) * 16777619UL;
            if (row[x] != first)
               distinct = 1;
         }
      }
      varied += distinct;
   }
   else
      hash = 0;

   hashes[frames++] = hash;
}

static void audio_cb(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t audio_batch_cb(const int16_t *d, size_t n) { (void)d; return n; }
static void poll_cb(void) { }
static int16_t input_cb(unsigned p, unsigned d, unsigned i, unsigned id)
{
   (void)p; (void)d; (void)i; (void)id;
   return 0;
}

#define SYM(type, name) ((type)dlsym(core, name))

/* Copies the library so each run gets fresh globals. */
static int render(const char *path, const unsigned char *rom, size_t rom_size,
      unsigned long *out, unsigned *n_varied)
{
   char tmp[256];
   char buf[65536];
   FILE *in, *o;
   size_t n;
   void *core;
   unsigned f;
   struct retro_game_info info;

   snprintf(tmp, sizeof(tmp), "/tmp/snes9x2002_render_%ld.so", (long)getpid());
   in = fopen(path, "rb");
   o  = fopen(tmp, "wb");
   if (!in || !o)
      return 0;
   while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
      fwrite(buf, 1, n, o);
   fclose(in);
   fclose(o);
   core = dlopen(tmp, RTLD_NOW | RTLD_LOCAL);
   unlink(tmp);
   if (!core)
   {
      fprintf(stderr, "dlopen: %s\n", dlerror());
      return 0;
   }

   SYM(void (*)(retro_environment_t), "retro_set_environment")(env_cb);
   SYM(void (*)(void), "retro_init")();
   SYM(void (*)(retro_video_refresh_t), "retro_set_video_refresh")(video_cb);
   SYM(void (*)(retro_audio_sample_t), "retro_set_audio_sample")(audio_cb);
   SYM(void (*)(retro_audio_sample_batch_t),
         "retro_set_audio_sample_batch")(audio_batch_cb);
   SYM(void (*)(retro_input_poll_t), "retro_set_input_poll")(poll_cb);
   SYM(void (*)(retro_input_state_t), "retro_set_input_state")(input_cb);

   memset(&info, 0, sizeof(info));
   info.path = "render_test.sfc";
   info.data = rom;
   info.size = rom_size;
   if (!SYM(bool (*)(const struct retro_game_info *), "retro_load_game")(&info))
      return 0;

   frames = 0;
   varied = 0;
   for (f = 0; f < FRAMES; f++)
      SYM(void (*)(void), "retro_run")();

   memcpy(out, hashes, sizeof(hashes));
   *n_varied = varied;

   SYM(void (*)(void), "retro_unload_game")();
   SYM(void (*)(void), "retro_deinit")();
   dlclose(core);
   return 1;
}

static void compare(const char *name, const unsigned char *rom,
      size_t rom_size, const char *core_a, const char *core_b,
      unsigned min_distinct)
{
   static unsigned long a[FRAMES], b[FRAMES];
   unsigned va, vb, f, distinct = 0;
   long first = -1;
   char what[160];

   if (!render(core_a, rom, rom_size, a, &va) ||
       !render(core_b, rom, rom_size, b, &vb))
   {
      fprintf(stderr, "could not run the cores\n");
      exit(2);
   }

   for (f = 0; f < FRAMES; f++)
   {
      if (first < 0 && a[f] != b[f])
         first = (long)f;
      if (f == 0 || a[f] != a[f - 1])
         distinct++;
   }

   sprintf(what, "%s ROM draws pictures (%u of %u frames not flat, %u "
         "distinct)", name, va, FRAMES, distinct);
   check(va >= FRAMES / 2 && distinct >= min_distinct, what);
   sprintf(what, "%s ROM frames match (first mismatch frame %ld)", name,
         first);
   check(first < 0, what);
}

int main(int argc, char **argv)
{
   if (argc < 3)
   {
      fprintf(stderr, "usage: %s coreA.so coreB.so\n", argv[0]);
      return 2;
   }

   compare("render", render_rom, sizeof(render_rom), argv[1], argv[2],
         FRAMES / 2);
   compare("sound", sound_rom, sizeof(sound_rom), argv[1], argv[2], 2);

   printf("%s\n", failures ? "FAILED" : "ALL PASSED");
   return failures ? 1 : 0;
}

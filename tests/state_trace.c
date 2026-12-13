/* Savestate trace for snes9x2002, for comparing builds.
 *
 * Runs the sound, render, DSP-1, DSP-2 and SuperFX test ROMs and prints a hash of the
 * serialized state after every frame. States are a portable format, so
 * every build (x86 or ARM_ASM renderer, 32- or 64-bit, either byte
 * order) must print the same trace. CI diffs the traces of different
 * builds against each other.
 *
 * With "save <dir>" it also writes the state taken after frame
 * LOAD_FRAME of each ROM; with "load <dir>" it loads those states at
 * that frame instead of its own, so a state made by one build must
 * carry on identically in another.
 *
 * usage: state_trace <core.so> [save <dir> | load <dir>] */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>

#include "libretro.h"
#include "rom/sound_rom.h"
#include "rom/render_rom.h"
#include "rom/dsp_rom.h"
#include "rom/dsp2_rom.h"
#include "rom/gsu_rom.h"
#include "rom/gsu_sliced_rom.h"

#define LOAD_FRAME 100

typedef struct
{
   const char *name;
   const unsigned char *data;
   size_t size;
   unsigned frames;
} rom_t;

static const rom_t roms[] = {
   { "sound",  sound_rom,  sizeof(sound_rom),  240 },
   { "render", render_rom, sizeof(render_rom), 480 },
   { "dsp",    dsp_rom,    sizeof(dsp_rom),    480 },
   { "dsp2",   dsp2_rom,   sizeof(dsp2_rom),   240 },
   { "gsu",    gsu_rom,    sizeof(gsu_rom),    240 },
   { "gsu-sliced", gsu_sliced_rom, sizeof(gsu_sliced_rom), 240 },
};

static bool env_cb(unsigned cmd, void *data)
{
   (void)data;
   return cmd == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT;
}
static void video_cb(const void *d, unsigned w, unsigned h, size_t p)
{
   (void)d; (void)w; (void)h; (void)p;
}
static void audio_cb(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t audio_batch_cb(const int16_t *d, size_t n)
{
   (void)d;
   return n;
}
static void poll_cb(void) { }
static int16_t input_cb(unsigned p, unsigned d, unsigned i, unsigned id)
{
   (void)p; (void)d; (void)i; (void)id;
   return 0;
}

#define SYM(type, name) ((type)dlsym(core, name))

static unsigned long fnv(const unsigned char *p, size_t n)
{
   unsigned long h = 2166136261UL;
   size_t i;
   for (i = 0; i < n; i++)
      h = ((h ^ p[i]) * 16777619UL) & 0xffffffffUL;
   return h;
}

static int trace(const char *path, const rom_t *rom, const char *mode,
      const char *dir)
{
   void *core = dlopen(path, RTLD_NOW | RTLD_LOCAL);
   struct retro_game_info info;
   unsigned char *state;
   size_t size;
   unsigned f;
   char file[512];
   FILE *fp;
   int ok = 1;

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
   info.path = "state_trace.sfc";
   info.data = rom->data;
   info.size = rom->size;
   if (!SYM(bool (*)(const struct retro_game_info *), "retro_load_game")(&info))
      return 0;

   size  = SYM(size_t (*)(void), "retro_serialize_size")();
   state = (unsigned char *)calloc(1, size);
   printf("%s size %lu\n", rom->name, (unsigned long)size);
   snprintf(file, sizeof(file), "%s/%s.state", dir ? dir : ".", rom->name);

   for (f = 0; f < rom->frames && ok; f++)
   {
      SYM(void (*)(void), "retro_run")();

      if (f == LOAD_FRAME && mode && !strcmp(mode, "load"))
      {
         if (!(fp = fopen(file, "rb")) || fread(state, 1, size, fp) != size
               || !SYM(bool (*)(const void *, size_t),
                  "retro_unserialize")(state, size))
         {
            fprintf(stderr, "could not load %s\n", file);
            ok = 0;
         }
         if (fp)
            fclose(fp);
      }

      SYM(bool (*)(void *, size_t), "retro_serialize")(state, size);
      printf("%s %u %08lx\n", rom->name, f, fnv(state, size));

      if (f == LOAD_FRAME && mode && !strcmp(mode, "save"))
      {
         if (!(fp = fopen(file, "wb")) || fwrite(state, 1, size, fp) != size)
         {
            fprintf(stderr, "could not write %s\n", file);
            ok = 0;
         }
         if (fp)
            fclose(fp);
      }
   }

   SYM(void (*)(void), "retro_unload_game")();
   SYM(void (*)(void), "retro_deinit")();
   free(state);
   dlclose(core);
   return ok;
}

int main(int argc, char **argv)
{
   unsigned r;

   if (argc != 2 && argc != 4)
   {
      fprintf(stderr, "usage: %s core.so [save <dir> | load <dir>]\n",
            argv[0]);
      return 2;
   }
   for (r = 0; r < sizeof(roms) / sizeof(roms[0]); r++)
      if (!trace(argv[1], &roms[r], argc == 4 ? argv[2] : NULL,
               argc == 4 ? argv[3] : NULL))
         return 1;
   return 0;
}

/* Runahead equivalence test for snes9x2002.
 *
 * Two independent copies of the core run the same ROM (the sound ROM,
 * then the render ROM): one straight through, the other the way a
 * frontend runs ahead (serialize, run frames that are thrown away,
 * unserialize, run the real frame). Loading a state must restore
 * everything that affects emulation, so both must produce identical
 * video, audio and state after every frame.
 *
 * usage: runahead_test <path to snes9x2002_libretro.so> */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <dlfcn.h>
#include <unistd.h>

#include "libretro.h"
#include "rom/sound_rom.h"
#include "rom/render_rom.h"
#include "rom/dsp_rom.h"
#include "rom/dsp2_rom.h"
#include "rom/gsu_rom.h"
#include "rom/gsu_sliced_rom.h"

#define FRAMES       480
#define MAX_SAMPLES  (FRAMES * 2 * 2048)

typedef struct
{
   void *handle;
   void (*init)(void);
   void (*deinit)(void);
   void (*set_environment)(retro_environment_t);
   void (*set_video_refresh)(retro_video_refresh_t);
   void (*set_audio_sample)(retro_audio_sample_t);
   void (*set_audio_sample_batch)(retro_audio_sample_batch_t);
   void (*set_input_poll)(retro_input_poll_t);
   void (*set_input_state)(retro_input_state_t);
   bool (*load_game)(const struct retro_game_info *);
   void (*unload_game)(void);
   void (*run)(void);
   size_t (*serialize_size)(void);
   bool (*serialize)(void *, size_t);
   bool (*unserialize)(const void *, size_t);
} core_t;

typedef struct
{
   unsigned long video[FRAMES];
   unsigned frames;
   int16_t *audio;
   size_t samples;
   size_t frame_samples[FRAMES];
} record_t;

static record_t *sink   = NULL;
static unsigned  last_w = 0;
static int failures     = 0;
static int low_pass     = 0;

/* The sound ROM covers the APU and timing; the render ROM cycles through
 * every BG mode, colour math, windows and HDMA, so stale PPU or renderer
 * latches after a load show up as a video mismatch; the DSP ROMs save
 * with DSP-1 and DSP-2 commands half done; the GSU ROM's runs depend on what the
 * previous run left in the GSU. */
typedef struct
{
   const char *name;
   const unsigned char *data;
   size_t size;
   unsigned frames;
   int audio;
} rom_t;

static const rom_t roms[] = {
   { "sound",  sound_rom,  sizeof(sound_rom),  240, 1 },
   { "render", render_rom, sizeof(render_rom), 480, 0 },
   { "dsp",    dsp_rom,    sizeof(dsp_rom),    480, 0 },
   { "dsp2",   dsp2_rom,   sizeof(dsp2_rom),   240, 0 },
   { "gsu",    gsu_rom,    sizeof(gsu_rom),    240, 0 },
   { "gsu-sliced", gsu_sliced_rom, sizeof(gsu_sliced_rom), 240, 0 },
};
static const rom_t *rom = &roms[0];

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
      case RETRO_ENVIRONMENT_GET_VARIABLE:
      {
         struct retro_variable *var = (struct retro_variable *)data;
         if (low_pass && !strcmp(var->key, "snes9x2002_low_pass_filter"))
         {
            var->value = "enabled";
            return true;
         }
         return false;
      }
      default:
         break;
   }
   return false;
}

static unsigned long hash_bytes(unsigned long h, const unsigned char *p,
      size_t n)
{
   size_t i;
   for (i = 0; i < n; i++)
      h = (h ^ p[i]) * 16777619UL;
   return h;
}

static void video_cb(const void *data, unsigned w, unsigned h, size_t pitch)
{
   unsigned long hash = 2166136261UL;
   unsigned y;

   if (!sink || sink->frames >= FRAMES)
      return;

   if (data)
      for (y = 0; y < h; y++)
         hash = hash_bytes(hash, (const unsigned char *)data + y * pitch,
               w * 2);
   else
      hash = 0;

   last_w = w;
   sink->video[sink->frames++] = hash;
}

static void audio_cb(int16_t l, int16_t r) { (void)l; (void)r; }

static size_t audio_batch_cb(const int16_t *data, size_t frames)
{
   if (sink && sink->samples + frames * 2 <= MAX_SAMPLES)
   {
      memcpy(sink->audio + sink->samples, data, frames * 2 * sizeof(int16_t));
      sink->samples += frames * 2;
      if (sink->frames > 0)
         sink->frame_samples[sink->frames - 1] += frames * 2;
   }
   return frames;
}

static void poll_cb(void) { }

static int16_t input_cb(unsigned port, unsigned dev, unsigned idx, unsigned id)
{
   (void)port; (void)dev; (void)idx; (void)id;
   return 0;
}

#define LOAD(sym, name) \
   do { \
      *(void **)(&c->sym) = dlsym(c->handle, name); \
      if (!c->sym) { fprintf(stderr, "missing %s\n", name); return 0; } \
   } while (0)

/* Each copy of the library gets its own globals. */
static int open_core(core_t *c, const char *path, const char *tag)
{
   char tmp[256];
   FILE *in, *out;
   char buf[65536];
   size_t n;
   struct retro_game_info info;

   snprintf(tmp, sizeof(tmp), "/tmp/snes9x2002_%s_%ld.so", tag, (long)getpid());
   in  = fopen(path, "rb");
   out = fopen(tmp, "wb");
   if (!in || !out)
      return 0;
   while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
      fwrite(buf, 1, n, out);
   fclose(in);
   fclose(out);

   c->handle = dlopen(tmp, RTLD_NOW | RTLD_LOCAL);
   unlink(tmp);
   if (!c->handle)
   {
      fprintf(stderr, "dlopen: %s\n", dlerror());
      return 0;
   }

   LOAD(init, "retro_init");
   LOAD(deinit, "retro_deinit");
   LOAD(set_environment, "retro_set_environment");
   LOAD(set_video_refresh, "retro_set_video_refresh");
   LOAD(set_audio_sample, "retro_set_audio_sample");
   LOAD(set_audio_sample_batch, "retro_set_audio_sample_batch");
   LOAD(set_input_poll, "retro_set_input_poll");
   LOAD(set_input_state, "retro_set_input_state");
   LOAD(load_game, "retro_load_game");
   LOAD(unload_game, "retro_unload_game");
   LOAD(run, "retro_run");
   LOAD(serialize_size, "retro_serialize_size");
   LOAD(serialize, "retro_serialize");
   LOAD(unserialize, "retro_unserialize");

   c->set_environment(env_cb);
   c->init();
   c->set_video_refresh(video_cb);
   c->set_audio_sample(audio_cb);
   c->set_audio_sample_batch(audio_batch_cb);
   c->set_input_poll(poll_cb);
   c->set_input_state(input_cb);

   memset(&info, 0, sizeof(info));
   info.path = "runahead_test.sfc";
   info.data = rom->data;
   info.size = rom->size;
   return c->load_game(&info);
}

static void close_core(core_t *c)
{
   c->unload_game();
   c->deinit();
   dlclose(c->handle);
}

static long first_video_mismatch(const record_t *a, const record_t *b)
{
   unsigned i;
   for (i = 0; i < a->frames && i < b->frames; i++)
      if (a->video[i] != b->video[i])
         return i;
   return a->frames == b->frames ? -1 : (long)i;
}

static long first_audio_mismatch(const record_t *a, const record_t *b)
{
   size_t i;
   for (i = 0; i < a->samples && i < b->samples; i++)
      if (a->audio[i] != b->audio[i])
         return (long)i;
   return a->samples == b->samples ? -1 : (long)i;
}

static int compare_runs(core_t *ref, int ahead)
{
   core_t ra;
   record_t *want = (record_t *)calloc(1, sizeof(record_t));
   record_t *got  = (record_t *)calloc(1, sizeof(record_t));
   unsigned char *state, *s1, *s2;
   size_t size;
   unsigned f;
   int j;
   long v, a;
   long s_diverged = -1;
   char what[160];
   double energy = 0.0;
   size_t i;

   want->audio = (int16_t *)malloc(MAX_SAMPLES * sizeof(int16_t));
   got->audio  = (int16_t *)malloc(MAX_SAMPLES * sizeof(int16_t));

   if (!open_core(ref, getenv("CORE"), "ref") ||
       !open_core(&ra, getenv("CORE"), "ra"))
   {
      fprintf(stderr, "could not load the core twice\n");
      exit(2);
   }

   size  = ref->serialize_size();
   state = (unsigned char *)malloc(size);
   s1    = (unsigned char *)malloc(size);
   s2    = (unsigned char *)malloc(size);

   for (f = 0; f < rom->frames; f++)
   {
      sink = want;
      ref->run();

      sink = NULL;
      ra.serialize(state, size);
      for (j = 0; j < ahead; j++)
         ra.run();
      ra.unserialize(state, size);
      sink = got;
      ra.run();
      sink = NULL;

      if (s_diverged < 0)
      {
         ref->serialize(s1, size);
         ra.serialize(s2, size);
         if (memcmp(s1, s2, size) != 0)
            s_diverged = (long)f;
      }
   }

   for (i = 0; i < want->samples; i++)
      energy += (double)want->audio[i] * want->audio[i];

   if (ahead == 1 && !low_pass)
   {
      if (rom->audio)
         check(energy > 0.0, "test ROM produces audio");
      check(want->frames == rom->frames && last_w > 0,
            "test ROM produces video");
   }

   v = first_video_mismatch(want, got);
   a = first_audio_mismatch(want, got);

   sprintf(what, "%s runahead %d%s: video matches (first mismatch frame "
         "%ld)", rom->name, ahead, low_pass ? " low-pass" : "", v);
   check(v < 0, what);

   if (a >= 0)
   {
      size_t at = 0;
      unsigned fr = 0;
      while (fr < rom->frames && at + want->frame_samples[fr] <= (size_t)a)
         at += want->frame_samples[fr++];
      sprintf(what, "%s runahead %d%s: audio matches (first mismatch "
            "sample %ld, frame %u)", rom->name, ahead,
            low_pass ? " low-pass" : "", a, fr);
   }
   else
      sprintf(what, "%s runahead %d%s: audio matches", rom->name, ahead,
            low_pass ? " low-pass" : "");
   check(a < 0, what);

   sprintf(what, "%s runahead %d%s: states match every frame (first "
         "mismatch after frame %ld)", rom->name, ahead,
         low_pass ? " low-pass" : "", s_diverged);
   check(s_diverged < 0, what);

   close_core(&ra);
   close_core(ref);
   free(state); free(s1); free(s2);
   free(want->audio); free(got->audio);
   free(want); free(got);
   return 0;
}

int main(int argc, char **argv)
{
   core_t ref;
   int ahead;
   unsigned r;

   if (argc < 2)
   {
      fprintf(stderr, "usage: %s core.so\n", argv[0]);
      return 2;
   }
   setenv("CORE", argv[1], 1);

   for (r = 0; r < sizeof(roms) / sizeof(roms[0]); r++)
   {
      rom      = &roms[r];
      low_pass = 0;
      for (ahead = 1; ahead <= 2; ahead++)
         compare_runs(&ref, ahead);
      low_pass = 1;
      compare_runs(&ref, 1);
   }

   printf("%s\n", failures ? "FAILED" : "ALL PASSED");
   return failures ? 1 : 0;
}

/* ROM mapping detection test for snes9x2002.
 *
 * A 32 KiB LoROM with a weak header (common for homebrew and hacks) must
 * be detected the same way whatever was loaded before it: the header
 * probes past its end must not see a previous ROM or uninitialised memory.
 * Loading it first also runs the probes over its short image under the
 * sanitizers.
 *
 * A ROM whose header says interleaved but which turns out not to be takes
 * LoadROM's retry path; it must keep its real size, and the retry must not
 * stop a later, genuinely interleaved ROM from being converted.
 *
 * usage: rom_detect_test <path to snes9x2002_libretro.so> */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <dlfcn.h>

#include "libretro.h"

static void *core;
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
static size_t audio_batch_cb(const int16_t *d, size_t n) { (void)d; return n; }
static void poll_cb(void) { }
static int16_t input_cb(unsigned p, unsigned d, unsigned i, unsigned id)
{
   (void)p; (void)d; (void)i; (void)id;
   return 0;
}

#define SYM(type, name) ((type)dlsym(core, name))

static void header(unsigned char *h, const char *title, unsigned char map)
{
   memset(h, ' ', 21);
   memcpy(h, title, strlen(title));
   h[0x15] = map;
   h[0x16] = 0x00;
   h[0x17] = 0x08;
   h[0x18] = 0x00;
   h[0x19] = 0x01;
   h[0x1A] = 0x33;
   h[0x1B] = 0x00;
}

static void fix_checksum(unsigned char *rom, size_t size, size_t at)
{
   unsigned sum = 0;
   size_t i;

   rom[at] = 0xFF; rom[at + 1] = 0xFF; rom[at + 2] = 0; rom[at + 3] = 0;
   for (i = 0; i < size; i++)
      sum += rom[i];
   sum &= 0xFFFF;
   rom[at]     = (~sum) & 0xFF;
   rom[at + 1] = ((~sum) >> 8) & 0xFF;
   rom[at + 2] = sum & 0xFF;
   rom[at + 3] = sum >> 8;
}

/* 64 KiB with a perfect HiROM header. */
static void build_decoy(unsigned char *rom)
{
   memset(rom, 0x00, 0x10000);
   header(rom + 0xFFC0, "DECOY HIROM", 0x21);
   rom[0xFFFC] = 0x00;
   rom[0xFFFD] = 0x80;
   fix_checksum(rom, 0x10000, 0xFFDC);
}

/* 32 KiB LoROM whose program writes $5A to WRAM $0000; like much
 * homebrew, its checksum is wrong and it has no $33 licensee marker. */
static void build_small(unsigned char *rom)
{
   static const unsigned char code[] =
   {
      0x78, 0x18, 0xFB,             /* sei; clc; xce   */
      0xE2, 0x20,                   /* sep #$20        */
      0xA9, 0x5A,                   /* lda #$5A        */
      0x8F, 0x00, 0x00, 0x7E,       /* sta $7E0000     */
      0x80, 0xFE                    /* bra *           */
   };

   memset(rom, 0xEA, 0x8000);
   memcpy(rom, code, sizeof(code));
   header(rom + 0x7FC0, "SMALL LOROM", 0x20);
   rom[0x7FDA] = 0x00;                 /* no $33 licensee marker */
   rom[0x7FDC] = 0x12; rom[0x7FDD] = 0x34;
   rom[0x7FDE] = 0x56; rom[0x7FDF] = 0x78;
   rom[0x7FFC] = 0x00;
   rom[0x7FFD] = 0x80;
}

/* 64 KiB whose halves are the same LoROM image with an interleaved map
 * byte ($21): converting it swaps two identical halves, so the scores
 * still say LoROM and LoadROM retries without converting. The program
 * stores the byte at $02:8000, which mirrors $00:8000 ($78) in a 64 KiB
 * LoROM, to WRAM $0000. */
static void build_liar(unsigned char *rom)
{
   static const unsigned char code[] =
   {
      0x78, 0x18, 0xFB,             /* sei; clc; xce   */
      0xE2, 0x20,                   /* sep #$20        */
      0xAF, 0x00, 0x80, 0x02,       /* lda $028000     */
      0x8F, 0x00, 0x00, 0x7E,       /* sta $7E0000     */
      0x80, 0xFE                    /* bra *           */
   };
   unsigned sum = 0;
   int i;

   memset(rom, 0xEA, 0x8000);
   memcpy(rom, code, sizeof(code));
   header(rom + 0x7FC0, "LIAR LOROM", 0x21);
   rom[0x7FFC] = 0x00;
   rom[0x7FFD] = 0x80;
   rom[0x7FDC] = 0xFF; rom[0x7FDD] = 0xFF; rom[0x7FDE] = 0; rom[0x7FDF] = 0;
   for (i = 0; i < 0x8000; i++)
      sum += rom[i];
   sum = (sum * 2) & 0xFFFF;
   rom[0x7FDC] = (~sum) & 0xFF;
   rom[0x7FDD] = ((~sum) >> 8) & 0xFF;
   rom[0x7FDE] = sum & 0xFF;
   rom[0x7FDF] = sum >> 8;
   memcpy(rom + 0x8000, rom, 0x8000);
}

/* A 64 KiB HiROM stored interleaved (its halves swapped). Its first half
 * is filled with $11; the program stores the byte at $C0:0000, which is
 * $11 only once the image is converted, to WRAM $0001. */
static void build_interleaved(unsigned char *file)
{
   static const unsigned char code[] =
   {
      0x78, 0x18, 0xFB,             /* sei; clc; xce   */
      0xE2, 0x20,                   /* sep #$20        */
      0xAF, 0x00, 0x00, 0xC0,       /* lda $C00000     */
      0x8F, 0x01, 0x00, 0x7E,       /* sta $7E0001     */
      0x80, 0xFE                    /* bra *           */
   };
   static unsigned char rom[0x10000];

   memset(rom, 0x11, 0x8000);
   memset(rom + 0x8000, 0xEA, 0x8000);
   memcpy(rom + 0x8000, code, sizeof(code));
   header(rom + 0xFFC0, "INTERLEAVED HIROM", 0x21);
   rom[0xFFFC] = 0x00;
   rom[0xFFFD] = 0x80;
   fix_checksum(rom, 0x10000, 0xFFDC);
   memcpy(file, rom + 0x8000, 0x8000);
   memcpy(file + 0x8000, rom, 0x8000);
}

static int run_rom(const unsigned char *rom, size_t size, unsigned at)
{
   struct retro_game_info info;
   unsigned char *ram;
   int i;

   memset(&info, 0, sizeof(info));
   info.path = "test.sfc";
   info.data = rom;
   info.size = size;
   if (!SYM(bool (*)(const struct retro_game_info *), "retro_load_game")(&info))
      return -1;
   for (i = 0; i < 4; i++)
      SYM(void (*)(void), "retro_run")();
   ram = SYM(void *(*)(unsigned), "retro_get_memory_data")
         (RETRO_MEMORY_SYSTEM_RAM);
   return ram[at];
}

static int run_small(const unsigned char *rom, size_t size)
{
   struct retro_game_info info;
   unsigned char *ram;
   int i;

   memset(&info, 0, sizeof(info));
   info.path = "small.sfc";
   info.data = rom;
   info.size = size;
   if (!SYM(bool (*)(const struct retro_game_info *), "retro_load_game")(&info))
      return -1;
   for (i = 0; i < 4; i++)
      SYM(void (*)(void), "retro_run")();
   ram = SYM(void *(*)(unsigned), "retro_get_memory_data")
         (RETRO_MEMORY_SYSTEM_RAM);
   return ram[0];
}

int main(int argc, char **argv)
{
   static unsigned char decoy[0x10000], small[0x8000];
   static unsigned char liar[0x10000], interleaved[0x10000];
   struct retro_game_info info;
   int marker;
   char what[96];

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

   SYM(void (*)(retro_environment_t), "retro_set_environment")(env_cb);
   SYM(void (*)(void), "retro_init")();
   SYM(void (*)(retro_video_refresh_t), "retro_set_video_refresh")(video_cb);
   SYM(void (*)(retro_audio_sample_t), "retro_set_audio_sample")(audio_cb);
   SYM(void (*)(retro_audio_sample_batch_t),
         "retro_set_audio_sample_batch")(audio_batch_cb);
   SYM(void (*)(retro_input_poll_t), "retro_set_input_poll")(poll_cb);
   SYM(void (*)(retro_input_state_t), "retro_set_input_state")(input_cb);

   build_decoy(decoy);
   build_small(small);

   marker = run_small(small, sizeof(small));
   sprintf(what, "small LoROM runs when loaded first (WRAM $0000 = %02X)",
         marker & 0xFF);
   check(marker == 0x5A, what);
   SYM(void (*)(void), "retro_unload_game")();

   memset(&info, 0, sizeof(info));
   info.path = "decoy.sfc";
   info.data = decoy;
   info.size = sizeof(decoy);
   check(SYM(bool (*)(const struct retro_game_info *), "retro_load_game")(&info),
         "decoy HiROM loads");
   SYM(void (*)(void), "retro_unload_game")();

   marker = run_small(small, sizeof(small));
   sprintf(what, "small LoROM runs after a HiROM was loaded (WRAM $0000 = "
         "%02X)", marker & 0xFF);
   check(marker == 0x5A, what);

   SYM(void (*)(void), "retro_unload_game")();

   build_liar(liar);
   build_interleaved(interleaved);

   marker = run_rom(liar, sizeof(liar), 0);
   sprintf(what, "ROM taking the retry path keeps its size ($02:8000 = "
         "%02X)", marker & 0xFF);
   check(marker == 0x78, what);
   SYM(void (*)(void), "retro_unload_game")();

   marker = run_rom(interleaved, sizeof(interleaved), 1);
   sprintf(what, "interleaved HiROM is converted after a retry ($C0:0000 = "
         "%02X)", marker & 0xFF);
   check(marker == 0x11, what);
   SYM(void (*)(void), "retro_unload_game")();

   SYM(void (*)(void), "retro_deinit")();
   dlclose(core);

   printf("%s\n", failures ? "FAILED" : "ALL PASSED");
   return failures ? 1 : 0;
}

/*
 * Snes9x - Portable Super Nintendo Entertainment System (TM) emulator.
 *
 * (c) Copyright 1996 - 2001 Gary Henderson (gary.henderson@ntlworld.com) and
 *                           Jerremy Koot (jkoot@snes9x.com)
 *
 * Super FX C emulator code
 * (c) Copyright 1997 - 1999 Ivar (ivar@snes9x.com) and
 *                           Gary Henderson.
 * Super FX assembler emulator code (c) Copyright 1998 zsKnight and _Demo_.
 *
 * DSP1 emulator code (c) Copyright 1998 Ivar, _Demo_ and Gary Henderson.
 * C4 asm and some C emulation code (c) Copyright 2000 zsKnight and _Demo_.
 * C4 C code (c) Copyright 2001 Gary Henderson (gary.henderson@ntlworld.com).
 *
 * (c) Copyright 2014 - 2016 Daniel De Matteis. (UNDER NO CIRCUMSTANCE 
 * WILL COMMERCIAL RIGHTS EVER BE APPROPRIATED TO ANY PARTY)
 *
 * DOS port code contains the works of other authors. See headers in
 * individual files.
 *
 * Snes9x homepage: http://www.snes9x.com
 *
 * Permission to use, copy, modify and distribute Snes9x in both binary and
 * source form, for non-commercial purposes, is hereby granted without fee,
 * providing that this license information and copyright notice appear with
 * all copies and any derived work.
 *
 * This software is provided 'as-is', without any express or implied
 * warranty. In no event shall the authors be held liable for any damages
 * arising from the use of this software.
 *
 * Snes9x is freeware for PERSONAL USE only. Commercial users should
 * seek permission of the copyright holders first. Commercial use includes
 * charging money for Snes9x or software derived from Snes9x.
 *
 * The copyright holders request that bug fixes and improvements to the code
 * should be forwarded to them so everyone can benefit from the modifications
 * in future versions.
 *
 * Super NES and Super Nintendo Entertainment System are trademarks of
 * Nintendo Co., Limited and its subsidiary companies.
 */

#include <stdio.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif

#if defined(__unix) || defined(__linux) || defined(__sun) || defined(__DJGPP)
#include <sys/types.h>
#include <sys/stat.h>
#endif

#include "snapshot.h"
#include "memmap.h"
#include "snes9x.h"
#include "65c816.h"
#include "ppu.h"
#include "cpuexec.h"
#include "display.h"
#include "apu.h"
#include "soundux.h"
#ifdef USE_SA1
#include "sa1.h"
#endif
#include "srtc.h"
#include "sdd1.h"
#include "dsp1.h"
#include "fxemu.h"


// notaz: file i/o function pointers for states,
// changing funcs will allow to enable/disable gzipped saves
extern int (*statef_open)(const char* fname, const char* mode);
extern int (*statef_read)(void* p, int l);
extern int (*statef_write)(void* p, int l);
extern void* (*statef_lend)(int l);
extern void* (*statef_peek)(int l);
extern void (*statef_close)();

/* Cleared when a save runs out of buffer. */
static bool8 freeze_ok;

extern uint8* SRAM;

typedef struct
{
   int offset;
   int size;
   int type;
} FreezeData;

enum
{
   INT_V, uint8_ARRAY_V, uint16_ARRAY_V, uint32_ARRAY_V
};

#define Offset(field,structure) \
   ((int) (((char *) (&(((structure)NULL)->field))) - ((char *) NULL)))

#define COUNT(ARRAY) (sizeof (ARRAY) / sizeof (ARRAY[0]))

#undef OFFSET
#define OFFSET(f) Offset(f, SCPUState *)

static FreezeData SnapCPU [] =
{
   {OFFSET(Flags), 4, INT_V},
   {OFFSET(BranchSkip), 1, INT_V},
   {OFFSET(NMIActive), 1, INT_V},
   {OFFSET(IRQActive), 1, INT_V},
   {OFFSET(WaitingForInterrupt), 1, INT_V},
   {OFFSET(WhichEvent), 1, INT_V},
   {OFFSET(Cycles), 4, INT_V},
   {OFFSET(NextEvent), 4, INT_V},
   {OFFSET(V_Counter), 4, INT_V},
   {OFFSET(MemSpeed), 4, INT_V},
   {OFFSET(MemSpeedx2), 4, INT_V},
   {OFFSET(FastROMSpeed), 4, INT_V}
};

#undef OFFSET
#define OFFSET(f) Offset(f, SRegisters *)

static FreezeData SnapRegisters [] =
{
   {OFFSET(PB),  1, INT_V},
   {OFFSET(DB),  1, INT_V},
   {OFFSET(P.W), 2, INT_V},
   {OFFSET(A.W), 2, INT_V},
   {OFFSET(D.W), 2, INT_V},
   {OFFSET(S.W), 2, INT_V},
   {OFFSET(X.W), 2, INT_V},
   {OFFSET(Y.W), 2, INT_V},
   {OFFSET(PC),  2, INT_V}
};

#undef OFFSET
#define OFFSET(f) Offset(f, SPPU *)

static FreezeData SnapPPU [] =
{
   {OFFSET(BGMode), 1, INT_V},
   {OFFSET(BG3Priority), 1, INT_V},
   {OFFSET(Brightness), 1, INT_V},
   {OFFSET(VMA.High), 1, INT_V},
   {OFFSET(VMA.Increment), 1, INT_V},
   {OFFSET(VMA.Address), 2, INT_V},
   {OFFSET(VMA.Mask1), 2, INT_V},
   {OFFSET(VMA.FullGraphicCount), 2, INT_V},
   {OFFSET(VMA.Shift), 2, INT_V},
   {OFFSET(BG[0].SCBase), 2, INT_V},
   {OFFSET(BG[0].VOffset), 2, INT_V},
   {OFFSET(BG[0].HOffset), 2, INT_V},
   {OFFSET(BG[0].BGSize), 1, INT_V},
   {OFFSET(BG[0].NameBase), 2, INT_V},
   {OFFSET(BG[0].SCSize), 2, INT_V},

   {OFFSET(BG[1].SCBase), 2, INT_V},
   {OFFSET(BG[1].VOffset), 2, INT_V},
   {OFFSET(BG[1].HOffset), 2, INT_V},
   {OFFSET(BG[1].BGSize), 1, INT_V},
   {OFFSET(BG[1].NameBase), 2, INT_V},
   {OFFSET(BG[1].SCSize), 2, INT_V},

   {OFFSET(BG[2].SCBase), 2, INT_V},
   {OFFSET(BG[2].VOffset), 2, INT_V},
   {OFFSET(BG[2].HOffset), 2, INT_V},
   {OFFSET(BG[2].BGSize), 1, INT_V},
   {OFFSET(BG[2].NameBase), 2, INT_V},
   {OFFSET(BG[2].SCSize), 2, INT_V},

   {OFFSET(BG[3].SCBase), 2, INT_V},
   {OFFSET(BG[3].VOffset), 2, INT_V},
   {OFFSET(BG[3].HOffset), 2, INT_V},
   {OFFSET(BG[3].BGSize), 1, INT_V},
   {OFFSET(BG[3].NameBase), 2, INT_V},
   {OFFSET(BG[3].SCSize), 2, INT_V},

   {OFFSET(CGFLIP), 1, INT_V},
   {OFFSET(CGDATA), 256, uint16_ARRAY_V},
   {OFFSET(FirstSprite), 1, INT_V},
#define O(N) \
    {OFFSET (OBJ[N].HPos), 2, INT_V}, \
    {OFFSET (OBJ[N].VPos), 2, INT_V}, \
    {OFFSET (OBJ[N].Name), 2, INT_V}, \
    {OFFSET (OBJ[N].VFlip), 1, INT_V}, \
    {OFFSET (OBJ[N].HFlip), 1, INT_V}, \
    {OFFSET (OBJ[N].Priority), 1, INT_V}, \
    {OFFSET (OBJ[N].Palette), 1, INT_V}, \
    {OFFSET (OBJ[N].Size), 1, INT_V}

   O(0), O(1), O(2), O(3), O(4), O(5), O(6), O(7),
   O(8), O(9), O(10), O(11), O(12), O(13), O(14), O(15),
   O(16), O(17), O(18), O(19), O(20), O(21), O(22), O(23),
   O(24), O(25), O(26), O(27), O(28), O(29), O(30), O(31),
   O(32), O(33), O(34), O(35), O(36), O(37), O(38), O(39),
   O(40), O(41), O(42), O(43), O(44), O(45), O(46), O(47),
   O(48), O(49), O(50), O(51), O(52), O(53), O(54), O(55),
   O(56), O(57), O(58), O(59), O(60), O(61), O(62), O(63),
   O(64), O(65), O(66), O(67), O(68), O(69), O(70), O(71),
   O(72), O(73), O(74), O(75), O(76), O(77), O(78), O(79),
   O(80), O(81), O(82), O(83), O(84), O(85), O(86), O(87),
   O(88), O(89), O(90), O(91), O(92), O(93), O(94), O(95),
   O(96), O(97), O(98), O(99), O(100), O(101), O(102), O(103),
   O(104), O(105), O(106), O(107), O(108), O(109), O(110), O(111),
   O(112), O(113), O(114), O(115), O(116), O(117), O(118), O(119),
   O(120), O(121), O(122), O(123), O(124), O(125), O(126), O(127),
#undef O
   {OFFSET(OAMPriorityRotation), 1, INT_V},
   {OFFSET(OAMAddr), 2, INT_V},
   {OFFSET(OAMFlip), 1, INT_V},
   {OFFSET(OAMTileAddress), 2, INT_V},
   {OFFSET(IRQVBeamPos), 2, INT_V},
   {OFFSET(IRQHBeamPos), 2, INT_V},
   {OFFSET(VBeamPosLatched), 2, INT_V},
   {OFFSET(HBeamPosLatched), 2, INT_V},
   {OFFSET(HBeamFlip), 1, INT_V},
   {OFFSET(VBeamFlip), 1, INT_V},
   {OFFSET(HVBeamCounterLatched), 1, INT_V},
   {OFFSET(MatrixA), 2, INT_V},
   {OFFSET(MatrixB), 2, INT_V},
   {OFFSET(MatrixC), 2, INT_V},
   {OFFSET(MatrixD), 2, INT_V},
   {OFFSET(CentreX), 2, INT_V},
   {OFFSET(CentreY), 2, INT_V},
   {OFFSET(Joypad1ButtonReadPos), 1, INT_V},
   {OFFSET(Joypad2ButtonReadPos), 1, INT_V},
   {OFFSET(Joypad3ButtonReadPos), 1, INT_V},
   {OFFSET(CGADD), 1, INT_V},
   {OFFSET(FixedColourRed), 1, INT_V},
   {OFFSET(FixedColourGreen), 1, INT_V},
   {OFFSET(FixedColourBlue), 1, INT_V},
   {OFFSET(SavedOAMAddr), 2, INT_V},
   {OFFSET(ScreenHeight), 2, INT_V},
   {OFFSET(WRAM), 4, INT_V},
   {OFFSET(ForcedBlanking), 1, INT_V},
   {OFFSET(OBJNameSelect), 2, INT_V},
   {OFFSET(OBJSizeSelect), 1, INT_V},
   {OFFSET(OBJNameBase), 2, INT_V},
   {OFFSET(OAMReadFlip), 1, INT_V},
   {OFFSET(VTimerEnabled), 1, INT_V},
   {OFFSET(HTimerEnabled), 1, INT_V},
   {OFFSET(HTimerPosition), 2, INT_V},
   {OFFSET(Mosaic), 1, INT_V},
   {OFFSET(Mode7HFlip), 1, INT_V},
   {OFFSET(Mode7VFlip), 1, INT_V},
   {OFFSET(Mode7Repeat), 1, INT_V},
   {OFFSET(Window1Left), 1, INT_V},
   {OFFSET(Window1Right), 1, INT_V},
   {OFFSET(Window2Left), 1, INT_V},
   {OFFSET(Window2Right), 1, INT_V},
#define O(N) \
    {OFFSET (ClipWindowOverlapLogic[N]), 1, INT_V}, \
    {OFFSET (ClipWindow1Enable[N]), 1, INT_V}, \
    {OFFSET (ClipWindow2Enable[N]), 1, INT_V}, \
    {OFFSET (ClipWindow1Inside[N]), 1, INT_V}, \
    {OFFSET (ClipWindow2Inside[N]), 1, INT_V}

   O(0), O(1), O(2), O(3), O(4), O(5),

#undef O

   {OFFSET(CGFLIPRead), 1, INT_V},
   {OFFSET(Need16x8Mulitply), 1, INT_V},
   {OFFSET(BGMosaic), 4, uint8_ARRAY_V},
   {OFFSET(OAMData), 512 + 32, uint8_ARRAY_V},
   {OFFSET(Need16x8Mulitply), 1, INT_V},
   {OFFSET(MouseSpeed), 2, uint8_ARRAY_V}
};

#undef OFFSET
#define OFFSET(f) Offset(f, SDMA *)

static FreezeData SnapDMA [] =
{
#define O(N) \
    {OFFSET (TransferDirection) + N * sizeof ( SDMA), 1, INT_V}, \
    {OFFSET (AAddressFixed) + N * sizeof ( SDMA), 1, INT_V}, \
    {OFFSET (AAddressDecrement) + N * sizeof ( SDMA), 1, INT_V}, \
    {OFFSET (TransferMode) + N * sizeof ( SDMA), 1, INT_V}, \
    {OFFSET (ABank) + N * sizeof ( SDMA), 1, INT_V}, \
    {OFFSET (AAddress) + N * sizeof ( SDMA), 2, INT_V}, \
    {OFFSET (Address) + N * sizeof ( SDMA), 2, INT_V}, \
    {OFFSET (BAddress) + N * sizeof ( SDMA), 1, INT_V}, \
    {OFFSET (TransferBytes) + N * sizeof ( SDMA), 2, INT_V}, \
    {OFFSET (HDMAIndirectAddressing) + N * sizeof ( SDMA), 1, INT_V}, \
    {OFFSET (IndirectAddress) + N * sizeof ( SDMA), 2, INT_V}, \
    {OFFSET (IndirectBank) + N * sizeof ( SDMA), 1, INT_V}, \
    {OFFSET (Repeat) + N * sizeof ( SDMA), 1, INT_V}, \
    {OFFSET (LineCount) + N * sizeof ( SDMA), 1, INT_V}, \
    {OFFSET (FirstLine) + N * sizeof ( SDMA), 1, INT_V}

   O(0), O(1), O(2), O(3), O(4), O(5), O(6), O(7)
#undef O
};

#undef OFFSET
#define OFFSET(f) Offset(f, SAPU *)

static FreezeData SnapAPU [] =
{
   {OFFSET(Cycles), 4, INT_V},
   {OFFSET(ShowROM), 1, INT_V},
   {OFFSET(Flags), 1, INT_V},
   {OFFSET(KeyedChannels), 1, INT_V},
   {OFFSET(OutPorts), 4, uint8_ARRAY_V},
   {OFFSET(DSP), 0x80, uint8_ARRAY_V},
   {OFFSET(ExtraRAM), 64, uint8_ARRAY_V},
   {OFFSET(Timer), 3, uint16_ARRAY_V},
   {OFFSET(TimerTarget), 3, uint16_ARRAY_V},
   {OFFSET(TimerEnabled), 3, uint8_ARRAY_V},
   {OFFSET(TimerValueWritten), 3, uint8_ARRAY_V}
};

#undef OFFSET
#define OFFSET(f) Offset(f, SAPURegisters *)

static FreezeData SnapAPURegisters [] =
{
   {OFFSET(P)   , 1, INT_V},
   {OFFSET(YA.W), 2, INT_V},
   {OFFSET(X)   , 1, INT_V},
   {OFFSET(S)   , 1, INT_V},
   {OFFSET(PC)  , 2, INT_V}
};

#undef OFFSET
#undef OFFSET1
#define OFFSET(f) Offset(f,SSoundData *)

/* loop is a bool32 saved as one byte: the byte that holds its value. */
#ifdef MSB_FIRST
#define LOOP_VALUE_BYTE (sizeof(bool32) - 1)
#else
#define LOOP_VALUE_BYTE 0
#endif

static FreezeData SnapSoundData [] =
{
   {OFFSET(master_volume_left), 2, INT_V},
   {OFFSET(master_volume_right), 2, INT_V},
   {OFFSET(echo_volume_left), 2, INT_V},
   {OFFSET(echo_volume_right), 2, INT_V},
   {OFFSET(echo_enable), 4, INT_V},
   {OFFSET(echo_feedback), 4, INT_V},
   {OFFSET(echo_ptr), 4, INT_V},
   {OFFSET(echo_buffer_size), 4, INT_V},
   {OFFSET(echo_write_enabled), 4, INT_V},
   {OFFSET(echo_channel_enable), 4, INT_V},
   {OFFSET(pitch_mod), 4, INT_V},
   {OFFSET(dummy), 3, uint32_ARRAY_V},
#define O(N) \
    {OFFSET (channels [N].state), 4, INT_V}, \
    {OFFSET (channels [N].type), 4, INT_V}, \
    {OFFSET (channels [N].volume_left), 2, INT_V}, \
    {OFFSET (channels [N].volume_right), 2, INT_V}, \
    {OFFSET (channels [N].hertz), 4, INT_V}, \
    {OFFSET (channels [N].count), 4, INT_V}, \
    {OFFSET (channels [N].loop) + LOOP_VALUE_BYTE, 1, INT_V}, \
    {OFFSET (channels [N].envx), 4, INT_V}, \
    {OFFSET (channels [N].left_vol_level), 2, INT_V}, \
    {OFFSET (channels [N].right_vol_level), 2, INT_V}, \
    {OFFSET (channels [N].envx_target), 2, INT_V}, \
    {OFFSET (channels [N].env_error), 4, INT_V}, \
    {OFFSET (channels [N].erate), 4, INT_V}, \
    {OFFSET (channels [N].direction), 4, INT_V}, \
    {OFFSET (channels [N].attack_rate), 4, INT_V}, \
    {OFFSET (channels [N].decay_rate), 4, INT_V}, \
    {OFFSET (channels [N].sustain_rate), 4, INT_V}, \
    {OFFSET (channels [N].release_rate), 4, INT_V}, \
    {OFFSET (channels [N].sustain_level), 4, INT_V}, \
    {OFFSET (channels [N].sample), 2, INT_V}, \
    {OFFSET (channels [N].decoded), 16, uint16_ARRAY_V}, \
    {OFFSET (channels [N].previous16), 2, uint16_ARRAY_V}, \
    {OFFSET (channels [N].sample_number), 2, INT_V}, \
    {OFFSET (channels [N].last_block), 1, INT_V}, \
    {OFFSET (channels [N].needs_decode), 1, INT_V}, \
    {OFFSET (channels [N].block_pointer), 4, INT_V}, \
    {OFFSET (channels [N].sample_pointer), 4, INT_V}, \
    {OFFSET (channels [N].mode), 4, INT_V}

   O(0), O(1), O(2), O(3), O(4), O(5), O(6), O(7)
#undef O
};

#ifdef USE_SA1

#undef OFFSET
#define OFFSET(f) Offset(f, SSA1Registers *)

static FreezeData SnapSA1Registers [] =
{
   {OFFSET(PB),  1, INT_V},
   {OFFSET(DB),  1, INT_V},
   {OFFSET(P.W), 2, INT_V},
   {OFFSET(A.W), 2, INT_V},
   {OFFSET(D.W), 2, INT_V},
   {OFFSET(S.W), 2, INT_V},
   {OFFSET(X.W), 2, INT_V},
   {OFFSET(Y.W), 2, INT_V},
   {OFFSET(PC),  2, INT_V}
};

#undef OFFSET
#define OFFSET(f) Offset(f, SSA1 *)

static FreezeData SnapSA1 [] =
{
   {OFFSET(Flags), 4, INT_V},
   {OFFSET(NMIActive), 1, INT_V},
   {OFFSET(IRQActive), 1, INT_V},
   {OFFSET(WaitingForInterrupt), 1, INT_V},
   {OFFSET(op1), 2, INT_V},
   {OFFSET(op2), 2, INT_V},
   {OFFSET(arithmetic_op), 4, INT_V},
   {OFFSET(sum), 8, INT_V},
   {OFFSET(overflow), 1, INT_V}
};
#endif

#undef OFFSET
#define OFFSET(f) Offset(f, SDSP1 *)

/* As snes9x2010 saves it, so DSP-1 games keep their state across a load. */
static FreezeData SnapDSP1 [] =
{
   {OFFSET(waiting4command), 1, INT_V},
   {OFFSET(first_parameter), 1, INT_V},
   {OFFSET(command), 1, INT_V},
   {OFFSET(in_count), 4, INT_V},
   {OFFSET(in_index), 4, INT_V},
   {OFFSET(out_count), 4, INT_V},
   {OFFSET(out_index), 4, INT_V},
   {OFFSET(parameters), 512, uint8_ARRAY_V},
   {OFFSET(output), 512, uint8_ARRAY_V},
   {OFFSET(CentreX), 2, INT_V},
   {OFFSET(CentreY), 2, INT_V},
   {OFFSET(VOffset), 2, INT_V},
   {OFFSET(VPlane_C), 2, INT_V},
   {OFFSET(VPlane_E), 2, INT_V},
   {OFFSET(SinAas), 2, INT_V},
   {OFFSET(CosAas), 2, INT_V},
   {OFFSET(SinAzs), 2, INT_V},
   {OFFSET(CosAzs), 2, INT_V},
   {OFFSET(SinAZS), 2, INT_V},
   {OFFSET(CosAZS), 2, INT_V},
   {OFFSET(SecAZS_C1), 2, INT_V},
   {OFFSET(SecAZS_E1), 2, INT_V},
   {OFFSET(SecAZS_C2), 2, INT_V},
   {OFFSET(SecAZS_E2), 2, INT_V},
   {OFFSET(Nx), 2, INT_V},
   {OFFSET(Ny), 2, INT_V},
   {OFFSET(Nz), 2, INT_V},
   {OFFSET(Gx), 2, INT_V},
   {OFFSET(Gy), 2, INT_V},
   {OFFSET(Gz), 2, INT_V},
   {OFFSET(C_Les), 2, INT_V},
   {OFFSET(E_Les), 2, INT_V},
   {OFFSET(G_Les), 2, INT_V},
   {OFFSET(Op00Multiplicand), 2, INT_V},
   {OFFSET(Op00Multiplier), 2, INT_V},
   {OFFSET(Op00Result), 2, INT_V},
   {OFFSET(Op20Multiplicand), 2, INT_V},
   {OFFSET(Op20Multiplier), 2, INT_V},
   {OFFSET(Op20Result), 2, INT_V},
   {OFFSET(Op10Coefficient), 2, INT_V},
   {OFFSET(Op10Exponent), 2, INT_V},
   {OFFSET(Op10CoefficientR), 2, INT_V},
   {OFFSET(Op10ExponentR), 2, INT_V},
   {OFFSET(Op04Angle), 2, INT_V},
   {OFFSET(Op04Radius), 2, INT_V},
   {OFFSET(Op04Sin), 2, INT_V},
   {OFFSET(Op04Cos), 2, INT_V},
   {OFFSET(Op0CA), 2, INT_V},
   {OFFSET(Op0CX1), 2, INT_V},
   {OFFSET(Op0CY1), 2, INT_V},
   {OFFSET(Op0CX2), 2, INT_V},
   {OFFSET(Op0CY2), 2, INT_V},
   {OFFSET(Op02FX), 2, INT_V},
   {OFFSET(Op02FY), 2, INT_V},
   {OFFSET(Op02FZ), 2, INT_V},
   {OFFSET(Op02LFE), 2, INT_V},
   {OFFSET(Op02LES), 2, INT_V},
   {OFFSET(Op02AAS), 2, INT_V},
   {OFFSET(Op02AZS), 2, INT_V},
   {OFFSET(Op02VOF), 2, INT_V},
   {OFFSET(Op02VVA), 2, INT_V},
   {OFFSET(Op02CX), 2, INT_V},
   {OFFSET(Op02CY), 2, INT_V},
   {OFFSET(Op0AVS), 2, INT_V},
   {OFFSET(Op0AA), 2, INT_V},
   {OFFSET(Op0AB), 2, INT_V},
   {OFFSET(Op0AC), 2, INT_V},
   {OFFSET(Op0AD), 2, INT_V},
   {OFFSET(Op06X), 2, INT_V},
   {OFFSET(Op06Y), 2, INT_V},
   {OFFSET(Op06Z), 2, INT_V},
   {OFFSET(Op06H), 2, INT_V},
   {OFFSET(Op06V), 2, INT_V},
   {OFFSET(Op06M), 2, INT_V},
   {OFFSET(Op01m), 2, INT_V},
   {OFFSET(Op01Zr), 2, INT_V},
   {OFFSET(Op01Xr), 2, INT_V},
   {OFFSET(Op01Yr), 2, INT_V},
   {OFFSET(Op11m), 2, INT_V},
   {OFFSET(Op11Zr), 2, INT_V},
   {OFFSET(Op11Xr), 2, INT_V},
   {OFFSET(Op11Yr), 2, INT_V},
   {OFFSET(Op21m), 2, INT_V},
   {OFFSET(Op21Zr), 2, INT_V},
   {OFFSET(Op21Xr), 2, INT_V},
   {OFFSET(Op21Yr), 2, INT_V},
   {OFFSET(Op0DX), 2, INT_V},
   {OFFSET(Op0DY), 2, INT_V},
   {OFFSET(Op0DZ), 2, INT_V},
   {OFFSET(Op0DF), 2, INT_V},
   {OFFSET(Op0DL), 2, INT_V},
   {OFFSET(Op0DU), 2, INT_V},
   {OFFSET(Op1DX), 2, INT_V},
   {OFFSET(Op1DY), 2, INT_V},
   {OFFSET(Op1DZ), 2, INT_V},
   {OFFSET(Op1DF), 2, INT_V},
   {OFFSET(Op1DL), 2, INT_V},
   {OFFSET(Op1DU), 2, INT_V},
   {OFFSET(Op2DX), 2, INT_V},
   {OFFSET(Op2DY), 2, INT_V},
   {OFFSET(Op2DZ), 2, INT_V},
   {OFFSET(Op2DF), 2, INT_V},
   {OFFSET(Op2DL), 2, INT_V},
   {OFFSET(Op2DU), 2, INT_V},
   {OFFSET(Op03F), 2, INT_V},
   {OFFSET(Op03L), 2, INT_V},
   {OFFSET(Op03U), 2, INT_V},
   {OFFSET(Op03X), 2, INT_V},
   {OFFSET(Op03Y), 2, INT_V},
   {OFFSET(Op03Z), 2, INT_V},
   {OFFSET(Op13F), 2, INT_V},
   {OFFSET(Op13L), 2, INT_V},
   {OFFSET(Op13U), 2, INT_V},
   {OFFSET(Op13X), 2, INT_V},
   {OFFSET(Op13Y), 2, INT_V},
   {OFFSET(Op13Z), 2, INT_V},
   {OFFSET(Op23F), 2, INT_V},
   {OFFSET(Op23L), 2, INT_V},
   {OFFSET(Op23U), 2, INT_V},
   {OFFSET(Op23X), 2, INT_V},
   {OFFSET(Op23Y), 2, INT_V},
   {OFFSET(Op23Z), 2, INT_V},
   {OFFSET(Op14Zr), 2, INT_V},
   {OFFSET(Op14Xr), 2, INT_V},
   {OFFSET(Op14Yr), 2, INT_V},
   {OFFSET(Op14U), 2, INT_V},
   {OFFSET(Op14F), 2, INT_V},
   {OFFSET(Op14L), 2, INT_V},
   {OFFSET(Op14Zrr), 2, INT_V},
   {OFFSET(Op14Xrr), 2, INT_V},
   {OFFSET(Op14Yrr), 2, INT_V},
   {OFFSET(Op0EH), 2, INT_V},
   {OFFSET(Op0EV), 2, INT_V},
   {OFFSET(Op0EX), 2, INT_V},
   {OFFSET(Op0EY), 2, INT_V},
   {OFFSET(Op0BX), 2, INT_V},
   {OFFSET(Op0BY), 2, INT_V},
   {OFFSET(Op0BZ), 2, INT_V},
   {OFFSET(Op0BS), 2, INT_V},
   {OFFSET(Op1BX), 2, INT_V},
   {OFFSET(Op1BY), 2, INT_V},
   {OFFSET(Op1BZ), 2, INT_V},
   {OFFSET(Op1BS), 2, INT_V},
   {OFFSET(Op2BX), 2, INT_V},
   {OFFSET(Op2BY), 2, INT_V},
   {OFFSET(Op2BZ), 2, INT_V},
   {OFFSET(Op2BS), 2, INT_V},
   {OFFSET(Op28X), 2, INT_V},
   {OFFSET(Op28Y), 2, INT_V},
   {OFFSET(Op28Z), 2, INT_V},
   {OFFSET(Op28R), 2, INT_V},
   {OFFSET(Op1CX), 2, INT_V},
   {OFFSET(Op1CY), 2, INT_V},
   {OFFSET(Op1CZ), 2, INT_V},
   {OFFSET(Op1CXBR), 2, INT_V},
   {OFFSET(Op1CYBR), 2, INT_V},
   {OFFSET(Op1CZBR), 2, INT_V},
   {OFFSET(Op1CXAR), 2, INT_V},
   {OFFSET(Op1CYAR), 2, INT_V},
   {OFFSET(Op1CZAR), 2, INT_V},
   {OFFSET(Op1CX1), 2, INT_V},
   {OFFSET(Op1CY1), 2, INT_V},
   {OFFSET(Op1CZ1), 2, INT_V},
   {OFFSET(Op1CX2), 2, INT_V},
   {OFFSET(Op1CY2), 2, INT_V},
   {OFFSET(Op1CZ2), 2, INT_V},
   {OFFSET(Op0FRamsize), 2, INT_V},
   {OFFSET(Op0FPass), 2, INT_V},
   {OFFSET(Op2FUnknown), 2, INT_V},
   {OFFSET(Op2FSize), 2, INT_V},
   {OFFSET(Op08X), 2, INT_V},
   {OFFSET(Op08Y), 2, INT_V},
   {OFFSET(Op08Z), 2, INT_V},
   {OFFSET(Op08Ll), 2, INT_V},
   {OFFSET(Op08Lh), 2, INT_V},
   {OFFSET(Op18X), 2, INT_V},
   {OFFSET(Op18Y), 2, INT_V},
   {OFFSET(Op18Z), 2, INT_V},
   {OFFSET(Op18R), 2, INT_V},
   {OFFSET(Op18D), 2, INT_V},
   {OFFSET(Op38X), 2, INT_V},
   {OFFSET(Op38Y), 2, INT_V},
   {OFFSET(Op38Z), 2, INT_V},
   {OFFSET(Op38R), 2, INT_V},
   {OFFSET(matrixA), 9, uint16_ARRAY_V},
   {OFFSET(matrixB), 9, uint16_ARRAY_V},
   {OFFSET(matrixC), 9, uint16_ARRAY_V}
};

#undef OFFSET
#define OFFSET(f) Offset(f, SDSP2 *)

/* As snes9x2010 saves it */
static FreezeData SnapDSP2 [] =
{
   {OFFSET(waiting4command), 1, INT_V},
   {OFFSET(command), 1, INT_V},
   {OFFSET(in_count), 4, INT_V},
   {OFFSET(in_index), 4, INT_V},
   {OFFSET(out_count), 4, INT_V},
   {OFFSET(out_index), 4, INT_V},
   {OFFSET(parameters), 512, uint8_ARRAY_V},
   {OFFSET(output), 512, uint8_ARRAY_V},
   {OFFSET(Op05HasLen), 1, INT_V},
   {OFFSET(Op05Len), 4, INT_V},
   {OFFSET(Op05Transparent), 1, INT_V},
   {OFFSET(Op06HasLen), 1, INT_V},
   {OFFSET(Op06Len), 4, INT_V},
   {OFFSET(Op09Word1), 2, INT_V},
   {OFFSET(Op09Word2), 2, INT_V},
   {OFFSET(Op0DHasLen), 1, INT_V},
   {OFFSET(Op0DOutLen), 4, INT_V},
   {OFFSET(Op0DInLen), 4, INT_V}
};

#undef OFFSET
#define OFFSET(f) Offset(f, FxState_s *)

/* What a SuperFX run leaves for the next one, beyond its registers */
static FreezeData SnapFX [] =
{
   {OFFSET(vColorReg), 4, INT_V},
   {OFFSET(vPlotOptionReg), 4, INT_V},
   {OFFSET(vCacheFlags), 4, INT_V},
   {OFFSET(vLastRamAdr), 4, INT_V},
   {OFFSET(vSreg), 1, INT_V},
   {OFFSET(vDreg), 1, INT_V},
   {OFFSET(vPipe), 1, INT_V},
   {OFFSET(bCacheActive), 1, INT_V}
};

/* Runtime state the original blocks leave out. Optional and last in the
 * stream, so older cores ignore it and older states load without it. */
typedef struct
{
   int32  apu_cycles;
   int32  cpu_nmi_cycle_count;
   int32  cpu_irq_cycle_count;
   uint32 cpu_wait_counter;
   int32  cpu_wait_offset;     /* from PCBase, -1 for none */
   uint32 audio_phase;
   uint32 noise_gen;
   uint32 filter_z;
   int32  filter_loop [16];
   int32  lowpass_prev [2];
   int32  envxx [NUM_CHANNELS];
   int32  interpolate [NUM_CHANNELS];
   int32  previous [NUM_CHANNELS * 2];
   uint16 next_sample [NUM_CHANNELS];
   uint8  env_ind [NUM_CHANNELS * 3];
   uint8  first_vram_read;     /* EXTRA_UNSET in older states */
} SExtraState;

#define EXTRA_UNSET 0xff

#undef OFFSET
#define OFFSET(f) Offset(f, SExtraState *)

static FreezeData SnapExtra [] =
{
   {OFFSET(apu_cycles), 4, INT_V},
   {OFFSET(cpu_nmi_cycle_count), 4, INT_V},
   {OFFSET(cpu_irq_cycle_count), 4, INT_V},
   {OFFSET(cpu_wait_counter), 4, INT_V},
   {OFFSET(cpu_wait_offset), 4, INT_V},
   {OFFSET(audio_phase), 4, INT_V},
   {OFFSET(noise_gen), 4, INT_V},
   {OFFSET(filter_z), 4, INT_V},
   {OFFSET(filter_loop), 16, uint32_ARRAY_V},
   {OFFSET(lowpass_prev), 2, uint32_ARRAY_V},
   {OFFSET(envxx), NUM_CHANNELS, uint32_ARRAY_V},
   {OFFSET(interpolate), NUM_CHANNELS, uint32_ARRAY_V},
   {OFFSET(previous), NUM_CHANNELS * 2, uint32_ARRAY_V},
   {OFFSET(next_sample), NUM_CHANNELS, uint16_ARRAY_V},
   {OFFSET(env_ind), NUM_CHANNELS * 3, uint8_ARRAY_V},
   {OFFSET(first_vram_read), 1, INT_V}
};

/* The echo ring, packed straight from and into Echo []. */
static FreezeData SnapEcho [] =
{
   {0, sizeof(Echo) / sizeof(Echo [0]), uint32_ARRAY_V}
};

static SExtraState extra;

extern unsigned long Z;
extern uint8* HDMAMemPointers [8];
extern uint8* HDMABasePointers [8];
extern int Loop [16];
extern int MixOutputPrev [2];
uint32 S9xGetAudioPhase(void);
void S9xSetAudioPhase(uint32 v);

static void ExtraCapture(void)
{
   int i;

   extra.apu_cycles          = CPU.APU_Cycles;
   extra.cpu_nmi_cycle_count = CPU.NMICycleCount;
   extra.cpu_irq_cycle_count = CPU.IRQCycleCount;
   extra.cpu_wait_counter    = CPU.WaitCounter;
   extra.cpu_wait_offset     = CPU.WaitAddress ?
         (int32)(CPU.WaitAddress - CPU.PCBase) : -1;
   extra.audio_phase         = S9xGetAudioPhase();
   extra.noise_gen           = so.noise_gen;
   extra.filter_z            = Z;
   memcpy(extra.filter_loop, Loop, sizeof(extra.filter_loop));
   memcpy(extra.lowpass_prev, MixOutputPrev, sizeof(extra.lowpass_prev));
   for (i = 0; i < NUM_CHANNELS; i++)
   {
      Channel* ch = &SoundData.channels [i];
      extra.envxx [i]            = ch->envxx;
      extra.interpolate [i]      = ch->interpolate;
      extra.previous [i * 2]     = ch->previous [0];
      extra.previous [i * 2 + 1] = ch->previous [1];
      extra.next_sample [i]      = (uint16) ch->next_sample;
      extra.env_ind [i * 3]      = ch->env_ind_attack;
      extra.env_ind [i * 3 + 1]  = ch->env_ind_decay;
      extra.env_ind [i * 3 + 2]  = ch->env_ind_sustain;
   }
   extra.first_vram_read     = IPPU.FirstVRAMRead ? 1 : 0;
}

/* States are taken at the start of vblank with HDMA idle, but a state
 * taken before the first frame can have HDMA enabled mid-frame; host
 * pointers into HDMA tables are re-derived from the DMA registers. */
static void ResetHDMAPointers(void)
{
   int i;
   for (i = 0; i < 8; i++)
      HDMAMemPointers [i] = HDMABasePointers [i] = NULL;
}

/* Runs after the regular fix-ups, which can only approximate this. */
static void ExtraApply(const bool8* needs_decode)
{
   int i;

   CPU.APU_Cycles     = extra.apu_cycles;
   CPU.NMICycleCount  = extra.cpu_nmi_cycle_count;
   CPU.IRQCycleCount  = extra.cpu_irq_cycle_count;
   CPU.WaitCounter    = extra.cpu_wait_counter;
   CPU.WaitAddress    = (extra.cpu_wait_offset >= 0 && CPU.PCBase) ?
         CPU.PCBase + extra.cpu_wait_offset : NULL;
   S9xSetAudioPhase(extra.audio_phase);
   so.noise_gen       = extra.noise_gen;
   Z                  = extra.filter_z;
   memcpy(Loop, extra.filter_loop, sizeof(extra.filter_loop));
   memcpy(MixOutputPrev, extra.lowpass_prev, sizeof(extra.lowpass_prev));
   for (i = 0; i < NUM_CHANNELS; i++)
   {
      Channel* ch = &SoundData.channels [i];
      ch->envxx        = extra.envxx [i];
      ch->interpolate  = extra.interpolate [i];
      ch->previous [0] = extra.previous [i * 2];
      ch->previous [1] = extra.previous [i * 2 + 1];
      ch->next_sample  = (int16) extra.next_sample [i];
      ch->needs_decode = needs_decode [i];
      ch->block        = ch->decoded;
      ch->env_ind_attack  = extra.env_ind [i * 3] & 0xf;
      ch->env_ind_decay   = extra.env_ind [i * 3 + 1] & 0x7;
      ch->env_ind_sustain = extra.env_ind [i * 3 + 2] & 0x1f;
   }
   if (extra.first_vram_read != EXTRA_UNSET)
      IPPU.FirstVRAMRead = extra.first_vram_read != 0;
}

static void Freeze(void);
static int Unfreeze(void);
void FreezeStruct(char* name, void* base, FreezeData* fields,
                  int num_fields);
void FreezeBlock(char* name, uint8* block, int size);

int UnfreezeStruct(char* name, void* base, FreezeData* fields,
                   int num_fields);
int UnfreezeBlock(char* name, uint8* block, int size);

static void FreezeWrite(void* p, int l)
{
   if (statef_write(p, l) != l)
      freeze_ok = FALSE;
}

bool8 Snapshot(const char* filename)
{
   return (S9xFreezeGame(filename));
}

bool8 S9xFreezeGame(const char* filename)
{
   if (statef_open(filename, "wb"))
   {
      freeze_ok = TRUE;
      Freeze();
      statef_close();
      return (freeze_ok);
   }
   return (FALSE);
}


bool8 S9xUnfreezeGame(const char* filename)
{
   if (statef_open(filename, "rb"))
   {
      int result;
      if ((result = Unfreeze()) != SUCCESS)
      {
         switch (result)
         {
         case WRONG_FORMAT:
            S9xMessage(S9X_ERROR, S9X_WRONG_FORMAT,
                       "File not in Snes9x freeze format");
            S9xReset();
            break;
         case WRONG_VERSION:
            S9xMessage(S9X_ERROR, S9X_WRONG_VERSION,
                       "Incompatable Snes9x freeze file format version");
            S9xReset();
            break;
         default:
            // should never happen
            break;
         }
         statef_close();
         return (FALSE);
      }
      statef_close();
      return (TRUE);
   }


   return (FALSE);
}

static void Freeze()
{
   char buffer[1024];
   int i;

   S9xSetSoundMute(TRUE);

   S9xSRTCPreSaveState();

   for (i = 0; i < 8; i++)
   {
      SoundData.channels [i].previous16 [0] = (int16) SoundData.channels [i].previous [0];
      SoundData.channels [i].previous16 [1] = (int16) SoundData.channels [i].previous [1];
   }
   sprintf(buffer, "%s:%04d\n", SNAPSHOT_MAGIC, SNAPSHOT_VERSION);
   FreezeWrite(buffer, strlen(buffer));
	strcpy(buffer, "NAM:000001:");
   FreezeWrite(buffer, strlen(buffer) + 1);
   FreezeStruct("CPU", &CPU, SnapCPU, COUNT(SnapCPU));
   FreezeStruct("REG", &Registers, SnapRegisters, COUNT(SnapRegisters));
   FreezeStruct("PPU", &PPU, SnapPPU, COUNT(SnapPPU));
   FreezeStruct("DMA", DMA, SnapDMA, COUNT(SnapDMA));

   // RAM and VRAM
   FreezeBlock("VRA", Memory.VRAM, 0x10000);
   FreezeBlock("RAM", Memory.RAM, 0x20000);
   FreezeBlock("SRA", SRAM, 0x20000);
   FreezeBlock("FIL", Memory.FillRAM, 0x8000);
   if (Settings.APUEnabled)
   {
      SAPURegisters spcregs;

      // APU
      FreezeStruct("APU", &APU, SnapAPU, COUNT(SnapAPU));
      // copy all SPC700 regs to savestate compatible struct
      spcregs.P  = IAPU.P;
      spcregs.YA.W = IAPU.YA.W;
      spcregs.X  = IAPU.X;
      spcregs.S  = IAPU.S;
      spcregs.PC = IAPU.PC - IAPU.RAM;
      FreezeStruct("ARE", &spcregs, SnapAPURegisters,
                   COUNT(SnapAPURegisters));

      FreezeBlock("ARA", IAPU.RAM, 0x10000);
      FreezeStruct("SOU", &SoundData, SnapSoundData,
                   COUNT(SnapSoundData));
   }
#ifdef USE_SA1
   if (Settings.SA1)
   {
      SA1Registers.PC = SA1.PC - SA1.PCBase;
      S9xSA1PackStatus();
      FreezeStruct("SA1", &SA1, SnapSA1, COUNT(SnapSA1));
      FreezeStruct("SAR", &SA1Registers, SnapSA1Registers,
                   COUNT(SnapSA1Registers));
   }
#endif
   ExtraCapture();
   FreezeStruct("EXT", &extra, SnapExtra, COUNT(SnapExtra));
   FreezeStruct("ECH", Echo, SnapEcho, COUNT(SnapEcho));
   if (Settings.DSP1Master)
      FreezeStruct("DP1", &DSP1, SnapDSP1, COUNT(SnapDSP1));
   /* version 1 is the DSP-2 (Dungeon Master) */
   if (Settings.DSP1Master && DSP1.version == 1)
      FreezeStruct("DP2", &DSP2, SnapDSP2, COUNT(SnapDSP2));
   if (Settings.SuperFX)
   {
      FxState_s fx;
      FxSaveState(&fx);
      FreezeStruct("SFX", &fx, SnapFX, COUNT(SnapFX));
   }
   S9xSetSoundMute(FALSE);
}

static int Unfreeze(void)
{
   uint32 old_flags;
   uint32 sa1_old_flags;
   // notaz: overflowing the damn Symbian stack again
   char buffer [16];
   char rom_filename [512];
   int result;
   int version;
   unsigned int i;
   bool8 has_extra;
   bool8 needs_decode [NUM_CHANNELS];

   unsigned int len = strlen(SNAPSHOT_MAGIC) + 1 + 4 + 1;
   if (statef_read(buffer, len) != (int)len)
      return (WRONG_FORMAT);
   if (strncmp(buffer, SNAPSHOT_MAGIC, strlen(SNAPSHOT_MAGIC)) != 0)
      return (WRONG_FORMAT);
   if ((version = atoi(&buffer [strlen(SNAPSHOT_MAGIC) + 1])) > SNAPSHOT_VERSION)
      return (WRONG_VERSION);

   if ((result = UnfreezeBlock("NAM", (uint8*) rom_filename, 512)) != SUCCESS)
      return (result);

   old_flags     = CPU.Flags;
#ifdef USE_SA1
   sa1_old_flags = SA1.Flags;
#endif
   S9xReset();
   S9xSetSoundMute(TRUE);

   if ((result = UnfreezeStruct("CPU", &CPU, SnapCPU,
                                COUNT(SnapCPU))) != SUCCESS)
      return (result);


   FixROMSpeed();
   CPU.Flags |= old_flags & (DEBUG_MODE_FLAG | TRACE_FLAG |
                             SINGLE_STEP_FLAG | FRAME_ADVANCE_FLAG);
   if ((result = UnfreezeStruct("REG", &Registers, SnapRegisters, COUNT(SnapRegisters))) != SUCCESS)
      return (result);
   if ((result = UnfreezeStruct("PPU", &PPU, SnapPPU, COUNT(SnapPPU))) != SUCCESS)
      return (result);


   IPPU.ColorsChanged = TRUE;
   IPPU.OBJChanged = TRUE;
   CPU.InDMA = FALSE;
   // Restore colors from PPU
   for (i = 0; i < 256; i++)
   {
      IPPU.Red[i] = PPU.CGDATA[i] & 0x1f;
      IPPU.Green[i] = (PPU.CGDATA[i] >> 5) & 0x1f;
      IPPU.Blue[i] = (PPU.CGDATA[i] >> 10) & 0x1f;
   }

   S9xFixColourBrightness();
   IPPU.RenderThisFrame = FALSE;

   if ((result = UnfreezeStruct("DMA", DMA, SnapDMA,
                                COUNT(SnapDMA))) != SUCCESS)
      return (result);

   if ((result = UnfreezeBlock("VRA", Memory.VRAM, 0x10000)) != SUCCESS)
      return (result);

   if ((result = UnfreezeBlock("RAM", Memory.RAM, 0x20000)) != SUCCESS)
      return (result);

   if ((result = UnfreezeBlock("SRA", SRAM, 0x20000)) != SUCCESS)
      return (result);

   if ((result = UnfreezeBlock("FIL", Memory.FillRAM, 0x8000)) != SUCCESS)
      return (result);

   // Restore graphics shadow registers
   GFX.r212c_s = Memory.FillRAM[0x212c];
   GFX.r212d_s = Memory.FillRAM[0x212d];
   GFX.r212e_s = Memory.FillRAM[0x212e];
   GFX.r212f_s = Memory.FillRAM[0x212f];
   GFX.r2130_s = Memory.FillRAM[0x2130];
   GFX.r2131_s = Memory.FillRAM[0x2131];

   if (UnfreezeStruct("APU", &APU, SnapAPU, COUNT(SnapAPU)) == SUCCESS)
   {
      int u;
      SAPURegisters spcregs;

      if ((result = UnfreezeStruct("ARE", &spcregs, SnapAPURegisters,
                                   COUNT(SnapAPURegisters))) != SUCCESS)
         return (result);
      // reload all SPC700 regs from savestate compatible struct
      IAPU.P = spcregs.P;
      IAPU.YA.W = spcregs.YA.W;
      IAPU.X = spcregs.X;
      IAPU.S = spcregs.S;
      IAPU.PC = IAPU.RAM + spcregs.PC;

      if ((result = UnfreezeBlock("ARA", IAPU.RAM, 0x10000)) != SUCCESS)
         return (result);

      if ((result = UnfreezeStruct("SOU", &SoundData, SnapSoundData,
                                   COUNT(SnapSoundData))) != SUCCESS)
         return (result);

      /* Rate table indices aren't in SOU; take them from the ADSR
       * registers (EXT, when present, has the exact values). */
      for (u = 0; u < 8; u++)
      {
         uint8 adsr1 = APU.DSP [(u << 4) + APU_ADSR1];
         uint8 adsr2 = APU.DSP [(u << 4) + APU_ADSR2];
         SoundData.channels[u].env_ind_attack  = adsr1 & 0xf;
         SoundData.channels[u].env_ind_decay   = (adsr1 >> 4) & 0x7;
         SoundData.channels[u].env_ind_sustain = adsr2 & 0x1f;
      }

      S9xSetSoundMute(FALSE);
      S9xAPUUnpackStatus();
      if (APUCheckDirectPage())
         IAPU.DirectPage = IAPU.RAM + 0x100;
      else
         IAPU.DirectPage = IAPU.RAM;
      Settings.APUEnabled = TRUE;
      /*IAPU.APUExecuting*/CPU.APU_APUExecuting = TRUE;
   }
   else
   {
      Settings.APUEnabled = FALSE;
      /*IAPU.APUExecuting*/CPU.APU_APUExecuting = FALSE;
      S9xSetSoundMute(TRUE);
   }
#ifdef USE_SA1
   if ((result = UnfreezeStruct("SA1", &SA1, SnapSA1,
                                COUNT(SnapSA1))) == SUCCESS)
   {
      if ((result = UnfreezeStruct("SAR", &SA1Registers,
                                   SnapSA1Registers, COUNT(SnapSA1Registers))) != SUCCESS)
         return (result);

      S9xFixSA1AfterSnapshotLoad();
      SA1.Flags |= sa1_old_flags & (TRACE_FLAG);
   }
#endif
   extra.first_vram_read = EXTRA_UNSET;
   has_extra = UnfreezeStruct("EXT", &extra, SnapExtra,
                              COUNT(SnapExtra)) == SUCCESS &&
               UnfreezeStruct("ECH", Echo, SnapEcho,
                              COUNT(SnapEcho)) == SUCCESS;
   if (has_extra && Settings.DSP1Master)
      UnfreezeStruct("DP1", &DSP1, SnapDSP1, COUNT(SnapDSP1));
   if (has_extra && Settings.DSP1Master && DSP1.version == 1)
      UnfreezeStruct("DP2", &DSP2, SnapDSP2, COUNT(SnapDSP2));
   if (has_extra && Settings.SuperFX)
   {
      FxState_s fx;
      FxSaveState(&fx);
      if (UnfreezeStruct("SFX", &fx, SnapFX, COUNT(SnapFX)) == SUCCESS)
         FxLoadState(&fx);
   }
   for (i = 0; i < NUM_CHANNELS; i++)
      needs_decode [i] = SoundData.channels [i].needs_decode;
   S9xFixSoundAfterSnapshotLoad();
   ICPU.ShiftedPB = Registers.PB << 16;
   ICPU.ShiftedDB = Registers.DB << 16;
   S9xSetPCBase(ICPU.ShiftedPB + Registers.PC);

#ifndef ASMCPU
   S9xUnpackStatus();  // not needed
   S9xFixCycles();  // also not needed?
#endif
   /* WhichEvent/NextEvent come from the state; rescheduling here
    * would skip the pending event. */
   ResetHDMAPointers();
   if (has_extra)
      ExtraApply(needs_decode);

   S9xSRTCPostLoadState();
   if (Settings.SDD1)  S9xSDD1PostLoadState();

   return (SUCCESS);
}

int FreezeSize(int size, int type)
{
   switch (type)
   {
   case uint16_ARRAY_V:
      return (size * 2);
   case uint32_ARRAY_V:
      return (size * 4);
   default:
      return (size);
   }
}

/* Packed length, so the block is the same on every host whatever the
 * struct layout. Older states sized by struct offsets are longer; the
 * loader skips the excess. */
static int StructLen(FreezeData* fields, int num_fields)
{
   int len = 0;
   int i;

   for (i = 0; i < num_fields; i++)
      len += FreezeSize(fields [i].size, fields [i].type);

   return len;
}

/* Writes the block header and lends the block's bytes in the stream. */
static uint8* FreezeLend(char* name, int len)
{
   char header [32];
   int hlen;
   uint8* p;

   sprintf(header, "%s:%06d:", name, len);
   hlen = strlen(header);

   if (!(p = (uint8*) statef_lend(hlen + len)))
   {
      freeze_ok = FALSE;
      return NULL;
   }

   memcpy(p, header, hlen);
   return p + hlen;
}

void FreezeStruct(char* name, void* base, FreezeData* fields,
                  int num_fields)
{
   int len = StructLen(fields, num_fields);
   int i;
   int j;
   uint8 *block;
   uint8 *ptr;
   uint16 word;
   uint32 dword;
   int64  qword;

   if (!(block = FreezeLend(name, len)))
      return;
   ptr = block;

   /* Pack straight into the frontend's buffer */
   for (i = 0; i < num_fields; i++)
   {
      switch (fields [i].type)
      {
         case INT_V:
            switch (fields [i].size)
            {
               case 1:
                  *ptr++ = *((uint8*) base + fields [i].offset);
                  break;
               case 2:
                  word = *((uint16*)((uint8*) base + fields [i].offset));
                  *ptr++ = (uint8)(word >> 8);
                  *ptr++ = (uint8) word;
                  break;
               case 4:
                  dword = *((uint32*)((uint8*) base + fields [i].offset));
                  *ptr++ = (uint8)(dword >> 24);
                  *ptr++ = (uint8)(dword >> 16);
                  *ptr++ = (uint8)(dword >> 8);
                  *ptr++ = (uint8) dword;
                  break;
               case 8:
                  qword = *((int64*)((uint8*) base + fields [i].offset));
                  *ptr++ = (uint8)(qword >> 56);
                  *ptr++ = (uint8)(qword >> 48);
                  *ptr++ = (uint8)(qword >> 40);
                  *ptr++ = (uint8)(qword >> 32);
                  *ptr++ = (uint8)(qword >> 24);
                  *ptr++ = (uint8)(qword >> 16);
                  *ptr++ = (uint8)(qword >> 8);
                  *ptr++ = (uint8) qword;
                  break;
            }
            break;
         case uint8_ARRAY_V:
            memcpy(ptr, (uint8*) base + fields [i].offset, fields [i].size);
            ptr += fields [i].size;
            break;
         case uint16_ARRAY_V:
            for (j = 0; j < fields [i].size; j++)
            {
               word = *((uint16*)((uint8*) base + fields [i].offset + j * 2));
               *ptr++ = (uint8)(word >> 8);
               *ptr++ = (uint8) word;
            }
            break;
         case uint32_ARRAY_V:
            for (j = 0; j < fields [i].size; j++)
            {
               dword = *((uint32*)((uint8*) base + fields [i].offset + j * 4));
               *ptr++ = (uint8)(dword >> 24);
               *ptr++ = (uint8)(dword >> 16);
               *ptr++ = (uint8)(dword >> 8);
               *ptr++ = (uint8) dword;
            }
            break;
      }
   }

   /* The block is sized by struct offsets; zero the unpacked tail */
   memset(ptr, 0, (block + len) - ptr);
}

void FreezeBlock(char* name, uint8* block, int size)
{
   uint8* p = FreezeLend(name, size);
   if (p)
      memcpy(p, block, size);
}

/* Validates a block header and returns the stored block length. A
 * header for another block is left in the stream, so optional blocks
 * can be probed for. */
static int UnfreezeHeader(char* name, int* len)
{
   const char* header = (const char*) statef_peek(11);

   if (!header || strncmp(header, name, 3) != 0 || header [3] != ':' ||
         header [10] != ':' || (*len = atoi(&header [4])) <= 0)
      return (WRONG_FORMAT);

   statef_lend(11);
   return (SUCCESS);
}

int UnfreezeStruct(char* name, void* base, FreezeData* fields,
                   int num_fields)
{
   int len;
   int i;
   int j;
   int result;
   uint16 word;
   uint32 dword;
   int64  qword;
   const uint8 *ptr;
   const uint8 *end;

   if ((result = UnfreezeHeader(name, &len)) != SUCCESS)
      return (result);

   /* Unpack straight from the frontend's buffer */
   if (!(ptr = (const uint8*) statef_lend(len)))
      return (WRONG_FORMAT);
   end = ptr + len;

   for (i = 0; i < num_fields; i++)
   {
      /* A shorter block from an older state leaves later fields alone */
      if (FreezeSize(fields [i].size, fields [i].type) > end - ptr)
         break;

      switch (fields [i].type)
      {
      case INT_V:
         switch (fields [i].size)
         {
         case 1:
            *((uint8*) base + fields [i].offset) = *ptr++;
            break;
         case 2:
            word  = *ptr++ << 8;
            word |= *ptr++;
            *((uint16*)((uint8*) base + fields [i].offset)) = word;
            break;
         case 4:
            dword  = (uint32) *ptr++ << 24;
            dword |= (uint32) *ptr++ << 16;
            dword |= (uint32) *ptr++ << 8;
            dword |= *ptr++;
            *((uint32*)((uint8*) base + fields [i].offset)) = dword;
            break;
         case 8:
            qword  = (int64) * ptr++ << 56;
            qword |= (int64) * ptr++ << 48;
            qword |= (int64) * ptr++ << 40;
            qword |= (int64) * ptr++ << 32;
            qword |= (int64) * ptr++ << 24;
            qword |= (int64) * ptr++ << 16;
            qword |= (int64) * ptr++ << 8;
            qword |= (int64) * ptr++;
            *((int64*)((uint8*) base + fields [i].offset)) = qword;
            break;
         }
         break;
      case uint8_ARRAY_V:
         memcpy((uint8*) base + fields [i].offset, ptr, fields [i].size);
         ptr += fields [i].size;
         break;
      case uint16_ARRAY_V:
         for (j = 0; j < fields [i].size; j++)
         {
            word  = *ptr++ << 8;
            word |= *ptr++;
            *((uint16*)((uint8*) base + fields [i].offset + j * 2)) = word;
         }
         break;
      case uint32_ARRAY_V:
         for (j = 0; j < fields [i].size; j++)
         {
            dword  = (uint32) *ptr++ << 24;
            dword |= (uint32) *ptr++ << 16;
            dword |= (uint32) *ptr++ << 8;
            dword |= *ptr++;
            *((uint32*)((uint8*) base + fields [i].offset + j * 4)) = dword;
         }
         break;
      }
   }

   return (SUCCESS);
}

int UnfreezeBlock(char* name, uint8* block, int size)
{
   int len;
   int result;
   const uint8* p;

   if ((result = UnfreezeHeader(name, &len)) != SUCCESS)
      return (result);

   /* Oversized blocks are skipped past, not read into scratch */
   if (!(p = (const uint8*) statef_lend(len)))
      return (WRONG_FORMAT);

   memcpy(block, p, len < size ? len : size);
   return (SUCCESS);
}

static int32 BlockSize(char *name, int data_size)
{
   char buffer [512];
   sprintf(buffer, "%s:%06d:", name, data_size);
   return strlen(buffer) + data_size;
}

static int32 StructSize(char* name, FreezeData* fields,
                      int num_fields)
{
   return BlockSize(name, StructLen(fields, num_fields));
}

int32 SnapshotSize(void)
{
   char buffer[1024];
   int32 len = 0;

   sprintf(buffer, "%s:%04d\n", SNAPSHOT_MAGIC, SNAPSHOT_VERSION);
   len += strlen(buffer);
   strcpy(buffer, "NAM:000001:");
   len += strlen(buffer) + 1;

   len += StructSize("CPU", SnapCPU, COUNT(SnapCPU));
   len += StructSize("REG", SnapRegisters, COUNT(SnapRegisters));
   len += StructSize("PPU", SnapPPU, COUNT(SnapPPU));
   len += StructSize("DMA", SnapDMA, COUNT(SnapDMA));

   // RAM and VRAM
   len += BlockSize("VRA", 0x10000);
   len += BlockSize("RAM", 0x20000);
   len += BlockSize("SRA", 0x20000);
   len += BlockSize("FIL", 0x8000);
   if (Settings.APUEnabled)
   {
      // APU
      len += StructSize("APU", SnapAPU, COUNT(SnapAPU));
      len += StructSize("ARE", SnapAPURegisters, COUNT(SnapAPURegisters));

      len += BlockSize("ARA", 0x10000);
      len += StructSize("SOU", SnapSoundData, COUNT(SnapSoundData));
   }
#ifdef USE_SA1
   if (Settings.SA1)
   {
      len += StructSize("SA1", SnapSA1, COUNT(SnapSA1));
      len += StructSize("SAR", SnapSA1Registers, COUNT(SnapSA1Registers));
   }
#endif
   len += StructSize("EXT", SnapExtra, COUNT(SnapExtra));
   len += StructSize("ECH", SnapEcho, COUNT(SnapEcho));
   if (Settings.DSP1Master)
      len += StructSize("DP1", SnapDSP1, COUNT(SnapDSP1));
   if (Settings.DSP1Master && DSP1.version == 1)
      len += StructSize("DP2", SnapDSP2, COUNT(SnapDSP2));
   if (Settings.SuperFX)
      len += StructSize("SFX", SnapFX, COUNT(SnapFX));

   return len;
}

/*******************************************************************************
  Snes9x - Portable Super Nintendo Entertainment System (TM) emulator.

  (c) Copyright 1996 - 2002 Gary Henderson (gary.henderson@ntlworld.com) and
                            Jerremy Koot (jkoot@snes9x.com)

  (c) Copyright 2001 - 2004 John Weidman (jweidman@slip.net)

  (c) Copyright 2002 - 2004 Brad Jorsch (anomie@users.sourceforge.net),
                            funkyass (funkyass@spam.shaw.ca),
                            Joel Yliluoma (http://iki.fi/bisqwit/)
                            Kris Bleakley (codeviolation@hotmail.com),
                            Matthew Kendora,
                            Nach (n-a-c-h@users.sourceforge.net),
                            Peter Bortas (peter@bortas.org) and
                            zones (kasumitokoduck@yahoo.com)

  C4 x86 assembler and some C emulation code
  (c) Copyright 2000 - 2003 zsKnight (zsknight@zsnes.com),
                            _Demo_ (_demo_@zsnes.com), and Nach

  C4 C++ code
  (c) Copyright 2003 Brad Jorsch

  DSP-1 emulator code
  (c) Copyright 1998 - 2004 Ivar (ivar@snes9x.com), _Demo_, Gary Henderson,
                            John Weidman, neviksti (neviksti@hotmail.com),
                            Kris Bleakley, Andreas Naive

  DSP-2 emulator code
  (c) Copyright 2003 Kris Bleakley, John Weidman, neviksti, Matthew Kendora, and
                     Lord Nightmare (lord_nightmare@users.sourceforge.net

  OBC1 emulator code
  (c) Copyright 2001 - 2004 zsKnight, pagefault (pagefault@zsnes.com) and
                            Kris Bleakley
  Ported from x86 assembler to C by sanmaiwashi

  SPC7110 and RTC C++ emulator code
  (c) Copyright 2002 Matthew Kendora with research by
                     zsKnight, John Weidman, and Dark Force

  S-DD1 C emulator code
  (c) Copyright 2003 Brad Jorsch with research by
                     Andreas Naive and John Weidman

  S-RTC C emulator code
  (c) Copyright 2001 John Weidman

  ST010 C++ emulator code
  (c) Copyright 2003 Feather, Kris Bleakley, John Weidman and Matthew Kendora

  Super FX x86 assembler emulator code
  (c) Copyright 1998 - 2003 zsKnight, _Demo_, and pagefault

  Super FX C emulator code
  (c) Copyright 1997 - 1999 Ivar, Gary Henderson and John Weidman


  SH assembler code partly based on x86 assembler code
  (c) Copyright 2002 - 2004 Marcus Comstedt (marcus@mc.pp.se)


  Specific ports contains the works of other authors. See headers in
  individual files.

  Snes9x homepage: http://www.snes9x.com

  Permission to use, copy, modify and distribute Snes9x in both binary and
  source form, for non-commercial purposes, is hereby granted without fee,
  providing that this license information and copyright notice appear with
  all copies and any derived work.

  This software is provided 'as-is', without any express or implied
  warranty. In no event shall the authors be held liable for any damages
  arising from the use of this software.

  Snes9x is freeware for PERSONAL USE only. Commercial users should
  seek permission of the copyright holders first. Commercial use includes
  charging money for Snes9x or software derived from Snes9x.

  The copyright holders request that bug fixes and improvements to the code
  should be forwarded to them so everyone can benefit from the modifications
  in future versions.

  Super NES and Super Nintendo Entertainment System are trademarks of
  Nintendo Co., Limited and its subsidiary companies.
*******************************************************************************/

#ifndef _DSP1_H_
#define _DSP1_H_

extern void (*SetDSP)(uint8, uint16);
extern uint8(*GetDSP)(uint16);

void  DSP1SetByte(uint8 byte, uint16 address);
uint8 DSP1GetByte(uint16 address);

void  DSP2SetByte(uint8 byte, uint16 address);
uint8 DSP2GetByte(uint16 address);

void  DSP3SetByte(uint8 byte, uint16 address);
uint8 DSP3GetByte(uint16 address);
void  DSP3_Reset();

void  DSP4SetByte(uint8 byte, uint16 address);
uint8 DSP4GetByte(uint16 address);

typedef struct
{
	uint8_t	version;	/* not saved: set from the ROM */
	uint8_t	waiting4command;
	uint8_t	first_parameter;
	uint8_t	command;
	uint32_t	in_count;
	uint32_t	in_index;
	uint32_t	out_count;
	uint32_t	out_index;
	uint8_t	parameters[512];
	uint8_t	output[512];

	int16_t	CentreX;
	int16_t	CentreY;
	int16_t	VOffset;

	int16_t	VPlane_C;
	int16_t	VPlane_E;

	/* Azimuth and Zenith angles */
	int16_t	SinAas;
	int16_t	CosAas;
	int16_t	SinAzs;
	int16_t	CosAzs;

	/* Clipped Zenith angle */
	int16_t	SinAZS;
	int16_t	CosAZS;
	int16_t	SecAZS_C1;
	int16_t	SecAZS_E1;
	int16_t	SecAZS_C2;
	int16_t	SecAZS_E2;

	int16_t	Nx;
	int16_t	Ny;
	int16_t	Nz;
	int16_t	Gx;
	int16_t	Gy;
	int16_t	Gz;
	int16_t	C_Les;
	int16_t	E_Les;
	int16_t	G_Les;

	int16_t	matrixA[3][3];
	int16_t	matrixB[3][3];
	int16_t	matrixC[3][3];

	int16_t	Op00Multiplicand;
	int16_t	Op00Multiplier;
	int16_t	Op00Result;

	int16_t	Op20Multiplicand;
	int16_t	Op20Multiplier;
	int16_t	Op20Result;

	int16_t	Op10Coefficient;
	int16_t	Op10Exponent;
	int16_t	Op10CoefficientR;
	int16_t	Op10ExponentR;

	int16_t	Op04Angle;
	int16_t	Op04Radius;
	int16_t	Op04Sin;
	int16_t	Op04Cos;

	int16_t	Op0CA;
	int16_t	Op0CX1;
	int16_t	Op0CY1;
	int16_t	Op0CX2;
	int16_t	Op0CY2;

	int16_t	Op02FX;
	int16_t	Op02FY;
	int16_t	Op02FZ;
	int16_t	Op02LFE;
	int16_t	Op02LES;
	int16_t	Op02AAS;
	int16_t	Op02AZS;
	int16_t	Op02VOF;
	int16_t	Op02VVA;
	int16_t	Op02CX;
	int16_t	Op02CY;

	int16_t	Op0AVS;
	int16_t	Op0AA;
	int16_t	Op0AB;
	int16_t	Op0AC;
	int16_t	Op0AD;

	int16_t	Op06X;
	int16_t	Op06Y;
	int16_t	Op06Z;
	int16_t	Op06H;
	int16_t	Op06V;
	int16_t	Op06M;

	int16_t	Op01m;
	int16_t	Op01Zr;
	int16_t	Op01Xr;
	int16_t	Op01Yr;

	int16_t	Op11m;
	int16_t	Op11Zr;
	int16_t	Op11Xr;
	int16_t	Op11Yr;

	int16_t	Op21m;
	int16_t	Op21Zr;
	int16_t	Op21Xr;
	int16_t	Op21Yr;

	int16_t	Op0DX;
	int16_t	Op0DY;
	int16_t	Op0DZ;
	int16_t	Op0DF;
	int16_t	Op0DL;
	int16_t	Op0DU;

	int16_t	Op1DX;
	int16_t	Op1DY;
	int16_t	Op1DZ;
	int16_t	Op1DF;
	int16_t	Op1DL;
	int16_t	Op1DU;

	int16_t	Op2DX;
	int16_t	Op2DY;
	int16_t	Op2DZ;
	int16_t	Op2DF;
	int16_t	Op2DL;
	int16_t	Op2DU;

	int16_t	Op03F;
	int16_t	Op03L;
	int16_t	Op03U;
	int16_t	Op03X;
	int16_t	Op03Y;
	int16_t	Op03Z;

	int16_t	Op13F;
	int16_t	Op13L;
	int16_t	Op13U;
	int16_t	Op13X;
	int16_t	Op13Y;
	int16_t	Op13Z;

	int16_t	Op23F;
	int16_t	Op23L;
	int16_t	Op23U;
	int16_t	Op23X;
	int16_t	Op23Y;
	int16_t	Op23Z;

	int16_t	Op14Zr;
	int16_t	Op14Xr;
	int16_t	Op14Yr;
	int16_t	Op14U;
	int16_t	Op14F;
	int16_t	Op14L;
	int16_t	Op14Zrr;
	int16_t	Op14Xrr;
	int16_t	Op14Yrr;

	int16_t	Op0EH;
	int16_t	Op0EV;
	int16_t	Op0EX;
	int16_t	Op0EY;

	int16_t	Op0BX;
	int16_t	Op0BY;
	int16_t	Op0BZ;
	int16_t	Op0BS;

	int16_t	Op1BX;
	int16_t	Op1BY;
	int16_t	Op1BZ;
	int16_t	Op1BS;

	int16_t	Op2BX;
	int16_t	Op2BY;
	int16_t	Op2BZ;
	int16_t	Op2BS;

	int16_t	Op28X;
	int16_t	Op28Y;
	int16_t	Op28Z;
	int16_t	Op28R;

	int16_t	Op1CX;
	int16_t	Op1CY;
	int16_t	Op1CZ;
	int16_t	Op1CXBR;
	int16_t	Op1CYBR;
	int16_t	Op1CZBR;
	int16_t	Op1CXAR;
	int16_t	Op1CYAR;
	int16_t	Op1CZAR;
	int16_t	Op1CX1;
	int16_t	Op1CY1;
	int16_t	Op1CZ1;
	int16_t	Op1CX2;
	int16_t	Op1CY2;
	int16_t	Op1CZ2;

	uint16_t	Op0FRamsize;
	uint16_t	Op0FPass;

	int16_t	Op2FUnknown;
	int16_t	Op2FSize;

	int16_t	Op08X;
	int16_t	Op08Y;
	int16_t	Op08Z;
	int16_t	Op08Ll;
	int16_t	Op08Lh;

	int16_t	Op18X;
	int16_t	Op18Y;
	int16_t	Op18Z;
	int16_t	Op18R;
	int16_t	Op18D;

	int16_t	Op38X;
	int16_t	Op38Y;
	int16_t	Op38Z;
	int16_t	Op38R;
	int16_t	Op38D;
} SDSP1;

void S9xResetDSP1(void);
uint8 S9xGetDSP(uint16 Address);
void S9xSetDSP(uint8 Byte, uint16 Address);

extern SDSP1 DSP1;

typedef struct
{
	uint8_t	waiting4command;
	uint8_t	command;
	uint32_t	in_count;
	uint32_t	in_index;
	uint32_t	out_count;
	uint32_t	out_index;
	uint8_t	parameters[512];
	uint8_t	output[512];

	uint8_t	Op05HasLen;
	int32_t	Op05Len;
	uint8_t	Op05Transparent;

	uint8_t	Op06HasLen;
	int32_t	Op06Len;

	uint16_t	Op09Word1;
	uint16_t	Op09Word2;

	uint8_t	Op0DHasLen;
	int32_t	Op0DOutLen;
	int32_t	Op0DInLen;
} SDSP2;

extern SDSP2 DSP2;

#endif

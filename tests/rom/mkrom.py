#!/usr/bin/env python3
"""Builds sound_rom.h, render_rom.h, dsp_rom.h, dsp2_rom.h, gsu_rom.h and
gsu_sliced_rom.h from sound.s, render.s, dsp.s and gsu.s (needs ca65/ld65
from cc65); the tables for render.s and the command scripts for dsp.s are
generated here.

usage: python3 -I tests/rom/mkrom.py   (from the repository root)
"""
import os
import subprocess
import sys
import tempfile

here = os.path.dirname(os.path.abspath(__file__))

import math


def render_tables():
    """Scene, sine and HDMA tables for render.s, as ca65 source."""
    # (register low byte, value); each scene ends with $FF, display on last.
    common = [(0x07, 0x40), (0x08, 0x44), (0x09, 0x48), (0x0A, 0x4C),
              (0x0B, 0x00), (0x0C, 0x00), (0x01, 0x02)]
    def scene(*regs):
        return common + list(regs) + [(0x00, 0x0F)]
    off = [(0x23, 0), (0x24, 0), (0x25, 0), (0x2E, 0), (0x2F, 0),
           (0x30, 0), (0x31, 0), (0x06, 0), (0x33, 0), (0x1A, 0),
           (0xFE, 0x06)]
    # without the window HDMA, lines are drawn in multi-line spans
    span = (0xFE, 0x02)
    scenes = [
        scene(*off, (0x05, 0x01), (0x2C, 0x17), (0x2D, 0x00)),
        scene(*off, (0x05, 0x01), (0x2C, 0x11), (0x2D, 0x06),
              (0x30, 0x02), (0x31, 0x21)),
        scene(*off, (0x05, 0x01), (0x2C, 0x11), (0x2D, 0x06),
              (0x30, 0x02), (0x31, 0x61)),
        scene(*off, (0x05, 0x01), (0x2C, 0x13), (0x2D, 0x04),
              (0x30, 0x02), (0x31, 0xA3)),
        scene(*off, (0x05, 0x01), (0x2C, 0x13), (0x2D, 0x04),
              (0x30, 0x02), (0x31, 0xE3)),
        scene(*off, (0x05, 0x01), (0x2C, 0x17), (0x2D, 0x00),
              (0x30, 0x00), (0x31, 0x3F)),
        scene(*off, (0x05, 0x01), (0x2C, 0x17), (0x2D, 0x00),
              (0x30, 0x00), (0x31, 0xBF)),
        scene(*off, (0x05, 0x01), (0x2C, 0x17), (0x2D, 0x02),
              (0x23, 0x22), (0x25, 0x02), (0x2E, 0x13), (0x30, 0x12),
              (0x31, 0x21)),
        scene(*off, (0x05, 0x01), (0x2C, 0x13), (0x2D, 0x04),
              (0x23, 0x33), (0x2E, 0x01), (0x2F, 0x04), (0x30, 0x22),
              (0x31, 0x61)),
        scene(*off, (0x05, 0x00), (0x2C, 0x1F), (0x2D, 0x00)),
        scene(*off, (0x05, 0x00), (0x2C, 0x13), (0x2D, 0x0C),
              (0x30, 0x02), (0x31, 0x23)),
        scene(*off, (0x05, 0x02), (0x2C, 0x13), (0x2D, 0x00)),
        scene(*off, (0x05, 0x03), (0x2C, 0x13), (0x2D, 0x00)),
        scene(*off, (0x05, 0x07), (0x2C, 0x11), (0x2D, 0x00)),
        scene(*off, (0x05, 0x07), (0x2C, 0x11), (0x2D, 0x00),
              (0x1A, 0x80)),
        scene(*off, (0x05, 0x07), (0x2C, 0x11), (0x2D, 0x00),
              (0x1A, 0xC3)),
        scene(*off, (0x05, 0x07), (0x2C, 0x01), (0x2D, 0x10),
              (0x30, 0x02), (0x31, 0x61)),
        scene(*off, (0x05, 0x07), (0x2C, 0x13), (0x2D, 0x00),
              (0x33, 0x40)),
        scene(*off, (0x05, 0x01), (0x2C, 0x17), (0x2D, 0x00),
              (0x06, 0xF7)),
        scene(*off, (0x05, 0x09), (0x2C, 0x17), (0x2D, 0x00)),
        # hi-res modes 5 and 6
        scene(*off, (0x05, 0x05), (0x2C, 0x13), (0x2D, 0x02),
              (0x30, 0x02), (0x31, 0x21)),
        scene(*off, (0x05, 0x06), (0x2C, 0x11), (0x2D, 0x00),
              (0x23, 0x02), (0x2E, 0x01)),
        # colour math on the backdrop alone, against fixed colour or the
        # sub screen
        scene(*off, span, (0x05, 0x00), (0x2C, 0x00), (0x2D, 0x00), (0x31, 0x20)),
        scene(*off, span, (0x05, 0x00), (0x2C, 0x00), (0x2D, 0x00), (0x31, 0x60)),
        scene(*off, span, (0x05, 0x00), (0x2C, 0x00), (0x2D, 0x00), (0x31, 0xA0)),
        scene(*off, span, (0x05, 0x00), (0x2C, 0x00), (0x2D, 0x00), (0x31, 0xE0)),
        scene(*off, span, (0x05, 0x01), (0x2C, 0x00), (0x2D, 0x03),
              (0x30, 0x02), (0x31, 0x20)),
        scene(*off, span, (0x05, 0x01), (0x2C, 0x01), (0x2D, 0x02),
              (0x23, 0x02), (0x30, 0x22), (0x31, 0x20)),
        # and with a black backdrop (CGRAM 0 = 0 from here on)
        scene(*off, span, (0x21, 0x00), (0x22, 0x00), (0x22, 0x00),
              (0x05, 0x01), (0x2C, 0x01), (0x2D, 0x02), (0x31, 0x01)),
        scene(*off, span, (0x05, 0x00), (0x2C, 0x00), (0x2D, 0x00), (0x31, 0x20)),
    ]
    flat = []
    for sc in scenes:
        for r, v in sc:
            flat += [r, v]
        flat.append(0xFF)
    sine = [int(round(127 * math.sin(2 * math.pi * i / 256))) & 0xFF
            for i in range(256 + 64)]
    col = []
    for half in range(2):
        col.append(0x80 | 112)
        col += [(0x20 << (half + (i // 37) % 2)) & 0xE0 | (i * 3 + half * 7) % 32
                for i in range(112)]
    col.append(0)
    win = []
    for half in range(2):
        win.append(0x80 | 112)
        for i in range(112):
            left = int(64 + 48 * math.sin((i + half * 112) / 20.0))
            win += [left & 0xFF, (left + 96) & 0xFF]
    win.append(0)

    def rows(label, data):
        out = ["%s:" % label]
        for i in range(0, len(data), 16):
            out.append("   .byte " + ", ".join("$%02X" % b for b in data[i:i + 16]))
        return out
    lines = ['.export scenes, scene_count, sine, hdma_coldata, hdma_window',
             'scene_count = %d' % len(flat), '.segment "RODATA"']
    lines += rows("scenes", flat) + rows("sine", sine)
    lines += rows("hdma_coldata", col) + rows("hdma_window", win)
    return "\n".join(lines) + "\n"


def dsp_script():
    """Command script for dsp.s: (kind, byte) pairs, kind 0 writes the
    byte, 1 writes it plus the frame count, 2 reads a result; $FF ends."""
    # (command, parameter words, result bytes); words marked by a tuple
    # (w,) get the frame count added to their low byte.
    cmds = [
        (0x00, [0x4000, (0x1234,)], 2),            # multiply
        (0x10, [(0x2000,), 0x0003], 4),            # inverse
        (0x04, [(0x1000,), 0x0800], 4),            # sin/cos
        (0x08, [(0x0100,), 0x0200, 0x0300], 4),    # radius
        (0x18, [0x0100, 0x0200, (0x0300,), 0x0400], 2),  # range
        (0x28, [(0x0123,), 0x0456, 0x0789], 2),    # distance
        (0x0C, [(0x2000,), 0x0100, 0x0200], 4),    # 2D rotate
        (0x1C, [(0x1000,), 0x2000, 0x3000, 0x0100, 0x0200, 0x0300], 6),
        (0x01, [0x4000, (0x1000,), 0x2000, 0x3000], 0),  # attitude A
        (0x11, [0x3000, 0x0800, (0x1800,), 0x2800], 0),  # attitude B
        (0x21, [0x2000, 0x0400, 0x1400, (0x2400,)], 0),  # attitude C
        (0x0D, [(0x0100,), 0x0200, 0x0300], 6),    # objective A
        (0x1D, [0x0300, (0x0200,), 0x0100], 6),    # objective B
        (0x2D, [0x0200, 0x0100, (0x0300,)], 6),    # objective C
        (0x03, [(0x0100,), 0x0200, 0x0300], 6),    # subjective A
        (0x13, [0x0300, (0x0200,), 0x0100], 6),    # subjective B
        (0x23, [0x0200, 0x0100, (0x0300,)], 6),    # subjective C
        (0x0B, [(0x0100,), 0x0200, 0x0300], 2),    # scalar A
        (0x1B, [0x0300, (0x0200,), 0x0100], 2),    # scalar B
        (0x2B, [0x0200, 0x0100, (0x0300,)], 2),    # scalar C
        (0x14, [(0x1000,), 0x0800, 0x0400, 0x0100, 0x0200, 0x0300], 6),
        # projection parameters, then commands that use them
        (0x02, [(0x0400,), 0x0300, 0x0080, 0x0040, 0x0100, 0x2000, 0x1000], 8),
        (0x06, [(0x0100,), 0x0200, 0x0040], 6),    # project object
        (0x0E, [(0x0010,), 0x0020], 4),            # target
    ]
    out = []
    for cmd, words, nread in cmds:
        out += [0, cmd]
        for w in words:
            vary = isinstance(w, tuple)
            w = w[0] if vary else w
            out += [1 if vary else 0, w & 0xFF, 0, w >> 8]
        out += [2, 0] * nread
    # raster: two rows of mode 7 matrix data, then writes end the command
    out += [0, 0x0A, 1, 0x40, 0, 0x00] + [2, 0] * 16 + [0, 0x00] * 8
    out += [0xFF, 0]
    lines = ['.export script', '.segment "RODATA"', "script:"]
    for i in range(0, len(out), 16):
        lines.append("   .byte " + ", ".join("$%02X" % b for b in out[i:i + 16]))
    return "\n".join(lines) + "\n"


def dsp2_script():
    """Command script for dsp.s built with -D DSP2, in the same format."""
    out = []
    def wr(b, vary=False):
        out.extend([1 if vary else 0, b & 0xFF])
    def rd(n):
        out.extend([2, 0] * n)
    # multiply
    wr(0x09); wr(0x34, True); wr(0x12); wr(0x78); wr(0x56); rd(4)
    # bitmap to bitplanes, 32 bytes each way
    wr(0x01)
    for i in range(32):
        wr((i * 37 + 11) & 0xFF, i == 0)
    rd(32)
    # transparent colour, then replace with it
    wr(0x03); wr(0x05)
    wr(0x05); wr(8)
    for i in range(16):
        wr((i * 0x13 + 0x50) & 0xFF, i == 3)
    rd(8)
    # reverse
    wr(0x06); wr(8)
    for i in range(8):
        wr((i * 0x29 + 0x17) & 0xFF, i == 1)
    rd(8)
    # scale 8 pixels to 16
    wr(0x0D); wr(8); wr(16)
    for i in range(4):
        wr((i * 0x31 + 0x0F) & 0xFF, i == 2)
    rd(16)
    out += [0xFF, 0]
    lines = ['.export script', '.segment "RODATA"', "script:"]
    for i in range(0, len(out), 16):
        lines.append("   .byte " + ", ".join("$%02X" % b for b in out[i:i + 16]))
    return "\n".join(lines) + "\n"


def assemble(name, cfg, extra=None, defines=()):
    with tempfile.TemporaryDirectory() as tmp:
        objs = []
        sources = [os.path.join(here, name + ".s")]
        if extra:
            gen = os.path.join(tmp, name + "_data.s")
            open(gen, "w").write(extra)
            sources.append(gen)
        for src in sources:
            obj = os.path.join(tmp, os.path.basename(src) + ".o")
            subprocess.check_call(["ca65"] + ["-D" + d for d in defines]
                                  + [src, "-o", obj])
            objs.append(obj)
        out = os.path.join(tmp, name + ".bin")
        subprocess.check_call(["ld65", "-C", os.path.join(here, cfg)] + objs
                              + ["-o", out])
        return bytearray(open(out, "rb").read())


def finish(rom, name, src=None):
    """Pads to 64 KiB, fixes the checksum and writes <name>_rom.h."""
    # Second bank: zero, with plausible size bytes where the header probes
    # look (HiROM, and LoROM behind a copier header).
    rom += bytearray(0x8000)
    rom[0xFFD7] = 0x08
    rom[0x81D7] = 0x08

    rom[0x7FDC:0x7FE0] = b"\xff\xff\x00\x00"
    s = sum(rom) & 0xFFFF
    rom[0x7FDC] = (~s) & 0xFF
    rom[0x7FDD] = ((~s) >> 8) & 0xFF
    rom[0x7FDE] = s & 0xFF
    rom[0x7FDF] = s >> 8

    lines = ["/* Generated by tests/rom/mkrom.py from tests/rom/%s.s. */" % (src or name),
             "static const unsigned char %s_rom[%d] = {" % (name, len(rom))]
    for i in range(0, len(rom), 16):
        lines.append("   " + ",".join("0x%02X" % b for b in rom[i:i + 16]) + ",")
    lines.append("};")
    open(os.path.join(here, name + "_rom.h"), "w").write("\n".join(lines) + "\n")
    print("%s_rom.h: %d bytes, checksum %04X" % (name, len(rom), s))


finish(assemble("sound", "lorom.cfg"), "sound")
finish(assemble("render", "render.cfg", render_tables()), "render")
finish(assemble("dsp", "render.cfg", dsp_script()), "dsp")
finish(assemble("dsp", "render.cfg", dsp2_script(), ["DSP2"]), "dsp2", "dsp")
finish(assemble("gsu", "lorom.cfg"), "gsu")
finish(assemble("gsu", "lorom.cfg", defines=["SLICED"]), "gsu_sliced", "gsu")

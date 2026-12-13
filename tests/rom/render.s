; Render coverage ROM for tests/render_test.c (built by tests/rom/mkrom.py,
; which also generates the scene, sine and HDMA tables). Every 16 frames
; the NMI handler loads the next scene's PPU registers: BG modes 0-3 and 7,
; main/sub screen layers, colour math (add, subtract, half, fixed colour),
; windows, mosaic and which HDMA channels run. Every frame it scrolls the
; layers and rotates the mode 7 matrix; HDMA changes the fixed colour and
; window 1 per line.

.p816
.smart -

.import scenes, scene_count, sine
.import hdma_coldata, hdma_window

FRAME  = $0000                  ; 16-bit frame counter
SCENE  = $0002                  ; 16-bit pointer into scenes

.segment "CODE"

reset:
   sei
   clc
   xce
   rep #$10
   sep #$20
   .a8
   .i16
   ldx #$1FFF
   txs
   stz $4200
   lda #$80
   sta $2100                    ; force blank while loading

   ; VRAM, CGRAM and OAM from a 16-bit LFSR: random tiles, maps, flips,
   ; priorities, palettes and sprites
   lda #$80
   sta $2115
   stz $2116
   stz $2117
   stz $2121
   stz $2102
   stz $2103
   rep #$20
   .a16
   lda #$ACE1
   ldx #$8000
@vram:
   jsr lfsr
   sta $2118
   dex
   bne @vram
   ldx #$0100
@cgram:
   jsr lfsr
   sep #$20
   .a8
   sta $2122
   xba
   sta $2122
   xba
   rep #$20
   .a16
   dex
   bne @cgram
   ldx #$0220
@oam:
   jsr lfsr
   sep #$20
   .a8
   sta $2104
   rep #$20
   .a16
   dex
   bne @oam
   sep #$20
   .a8

   ; HDMA: channel 1 one byte per line to COLDATA, channel 2 two bytes
   ; per line to the window 1 edges
   stz $4310
   lda #$32
   sta $4311
   ldx #.loword(hdma_coldata)
   stx $4312
   lda #^hdma_coldata
   sta $4314
   lda #$01
   sta $4320
   lda #$26
   sta $4321
   ldx #.loword(hdma_window)
   stx $4322
   lda #^hdma_window
   sta $4324

   ldx #$0000
   stx FRAME
   ldx #.loword(scenes)
   stx SCENE
   jsr load_scene

   lda #$06
   sta $420C
   lda #$80
   sta $4200
   cli
forever:
   wai
   bra forever

; Galois LFSR step on the 16-bit A.
lfsr:
   .a16
   lsr a
   bcc @done
   eor #$B400
@done:
   rts
   .a8

; Loads the scene at SCENE: (register, value) byte pairs ending in $FF;
; register $FE means $420C, the HDMA channels.
load_scene:
   ldy SCENE
@next:
   lda a:0,y
   cmp #$FF
   beq @done
   cmp #$FE
   bne @ppu
   lda a:1,y
   sta $420C
   bra @step
@ppu:
   tax
   lda a:1,y
   sta $2100,x
@step:
   iny
   iny
   bra @next
@done:
   iny
   cpy #.loword(scenes) + scene_count
   bcc @keep
   ldy #.loword(scenes)
@keep:
   sty SCENE
   rts

nmi:
   rep #$30
   pha
   phx
   phy
   sep #$20
   lda $4210

   rep #$20
   .a16
   lda FRAME
   inc a
   sta FRAME
   and #$000F
   sep #$20
   .a8
   bne @scroll
   lda #$80
   sta $2100
   jsr load_scene
@scroll:
   ; scroll BG1-BG4 at different speeds
   lda FRAME
   sta $210D
   stz $210D
   lsr a
   sta $210E
   stz $210E
   lda FRAME
   asl a
   sta $210F
   stz $210F
   sta $2110
   stz $2110
   lda FRAME
   eor #$FF
   sta $2111
   stz $2111
   sta $2112
   stz $2112

   ; mode 7: rotate by FRAME, centre at (128,112)
   rep #$20
   .a16
   lda FRAME
   and #$00FF
   tax
   sep #$20
   .a8
   lda sine + 64,x              ; cos
   sta $211B
   stz $211B
   sta $211E
   stz $211E
   lda sine,x                   ; sin
   sta $211C
   stz $211C
   eor #$FF
   inc a
   sta $211D
   lda #$FF
   sta $211D
   lda #128
   sta $211F
   stz $211F
   lda #112
   sta $2120
   stz $2120

   rep #$30
   .a16
   ply
   plx
   pla
   rti
   .a8

.segment "HEADER"
   .byte "RENDER COVERAGE TEST "
   .byte $20                  ; LoROM
   .byte $00                  ; ROM only
   .byte $08                  ; 256 KiB
   .byte $00                  ; no SRAM
   .byte $01, $33, $00
   .word $FFFF, $0000         ; checksum complement / checksum (patched)

.segment "VECTORS"
   .word 0, 0, 0, 0, 0, .loword(nmi), 0, 0
   .word 0, 0, 0, 0, 0, 0, .loword(reset), 0

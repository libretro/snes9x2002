; Test ROM for tests/runahead_test.c (assemble with ca65, link with
; tests/rom/lorom.cfg). The CPU uploads an SPC700 program through the
; IPL handshake, then waits for vblank in a loop while HDMA changes the
; backdrop colour every line, with an NMI and a line IRQ counting in WRAM.
; The SPC700 plays a looping BRR voice and a noise voice through echo
; and the FIR filter, keying voice 0 off and on periodically so states
; are taken in every envelope phase. Every other frame the CPU sets the
; VRAM address and the frame after reads VRAM back, so states are taken
; with the first-read prefetch pending.

.p816
.smart -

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

   ; force blank; VRAM words 0-1 = $2211, $4433 for the read-back
   lda #$80
   sta $2100
   sta $2115
   stz $2116
   stz $2117
   ldx #$2211
   stx $2118
   ldx #$4433
   stx $2118
   stz $2115                    ; reads step on the low byte

   ; display on, backdrop colour math with COLDATA
   lda #$0F
   sta $2100
   stz $2130
   lda #$20
   sta $2131

   ; HDMA channel 0: one byte per line to COLDATA
   stz $4300
   lda #$32
   sta $4301
   ldx #.loword(hdma_table)
   stx $4302
   stz $4304
   lda #$01
   sta $420C

   ; wait for the IPL
@ready:
   lda $2140
   cmp #$AA
   bne @ready
   lda $2141
   cmp #$BB
   bne @ready

   ; upload to $0200
   stz $2142
   lda #$02
   sta $2143
   lda #$01
   sta $2141
   lda #$CC
   sta $2140
@ack:
   cmp $2140
   bne @ack

   ldx #$0000
@byte:
   lda spc_image,x
   sta $2141
   txa
   sta $2140
@echo:
   cmp $2140
   bne @echo
   inx
   cpx #spc_image_end - spc_image
   bne @byte

   ; run from $0200
   stz $2142
   lda #$02
   sta $2143
   stz $2141
   txa
   clc
   adc #$02
   sta $2140

   ; NMI, and an IRQ at line 225 (vblank start, where states are taken)
   lda #225
   sta $4209
   stz $420A
   lda #$A0
   sta $4200
   cli

   ; Wait for vblank and back by polling $4212, the loop shape the idle
   ; loop detector arms on; counting iterations makes its cycle skipping
   ; visible. $420C reads back the active HDMA mask in this core; count the
   ; reads that see it clear. Interrupts are switched off for every other
   ; 64 frames, so states are taken both with and without one pending.
forever:
@vblank:
   lda $4212
   php
   inc $0105
   plp
   bpl @vblank
   lda $420C
   bne @active
   inc $0100
@active:
   lda $4212
   bmi @active
   inc $0104
   lda $0104
   lsr a
   bcc @vram_address
   lda $2139
   sta $0106
   lda $213A
   sta $0107
   bra @vram_done
@vram_address:
   lda #$01
   sta $2116
   stz $2117
@vram_done:
   lda $0104
   and #$40
   beq @irqs_on
   stz $4200
   bra forever
@irqs_on:
   lda #$A0
   sta $4200
   bra forever

nmi:
   pha
   lda $4210
   inc $0102
   pla
   rti

irq:
   pha
   lda $4211
   inc $0103
   pla
   rti

hdma_table:
   .byte $FF
   .repeat 127, i
      .byte $20 | (i & $1F)
   .endrepeat
   ; runs past line 224, so the channel is still active at vblank
   .byte $FF
   .repeat 127, i
      .byte $40 | ((i * 3) & $1F)
   .endrepeat
   .byte $00

; SPC700 image, loaded at $0200 -------------------------------------------

SPC_BASE = $0200

.macro dsp reg, val
   .byte $8F, reg, $F2    ; mov $F2, #reg
   .byte $8F, val, $F3    ; mov $F3, #val
.endmacro

spc_image:
spc_code:
   ; DSP setup (each "dsp" sets $F2 then writes $F3)
   dsp $6C, $1A           ; FLG: unmuted, echo writes on, noise clock
   dsp $0C, $7F           ; MVOLL
   dsp $1C, $7F           ; MVOLR
   dsp $2C, $30           ; EVOLL
   dsp $3C, $30           ; EVOLR
   dsp $5D, $03           ; DIR = $0300
   dsp $6D, $60           ; ESA = $6000
   dsp $7D, $02           ; EDL
   dsp $0D, $50           ; EFB
   dsp $0F, $40           ; FIR C0
   dsp $1F, $20           ; FIR C1
   dsp $4D, $03           ; EON voices 0-1
   dsp $3D, $02           ; NON voice 1
   dsp $2D, $00           ; PMON

   dsp $00, $60           ; voice 0
   dsp $01, $60
   dsp $02, $00
   dsp $03, $10
   dsp $04, $00
   dsp $05, $8F           ; ADSR: fast attack
   dsp $06, $4A           ; low sustain level, exponential decay

   dsp $10, $30           ; voice 1 (noise)
   dsp $11, $30
   dsp $12, $00
   dsp $13, $08
   dsp $14, $00
   dsp $15, $8A
   dsp $16, $E8

   dsp $4C, $03           ; KON voices 0-1

main:
   .byte $3F
   .word SPC_BASE + (delay - spc_code)   ; call delay
   dsp $5C, $01                          ; KOF voice 0
   .byte $3F
   .word SPC_BASE + (delay - spc_code)
   dsp $5C, $00
   dsp $4C, $01                          ; KON voice 0
   .byte $2F, <(main - (* + 2))          ; bra main

delay:
   .byte $CD, $00                        ; mov x, #0
delay_outer:
   .byte $8D, $00                        ; mov y, #0
delay_inner:
   .byte $FE, <(delay_inner - (* + 2))   ; dbnz y, delay_inner
   .byte $1D                             ; dec x
   .byte $D0, <(delay_outer - (* + 2))   ; bne delay_outer
   .byte $6F                             ; ret

   .res $0300 - SPC_BASE - (* - spc_code), $00

   ; sample directory at $0300: source 0 starts and loops at $0400
   .word $0400, $0400
   .res $0100 - 4, $00

   ; BRR at $0400, mixing filters 0-3 so the decoder history matters
   .byte $B0, $13, $57, $9B, $DF, $FD, $B9, $75, $31
   .byte $A4, $02, $46, $8A, $CE, $EC, $A8, $64, $20
   .byte $98, $F1, $E3, $D5, $C7, $B9, $AB, $9D, $8F
   .byte $9F, $11, $22, $33, $44, $CC, $DD, $EE, $FF
spc_image_end:

.segment "HEADER"
   .byte "RUNAHEAD SOUND TEST  "
   .byte $20                  ; LoROM
   .byte $00                  ; ROM only
   .byte $08                  ; 256 KiB
   .byte $00                  ; no SRAM
   .byte $01, $33, $00
   .word $FFFF, $0000         ; checksum complement / checksum (patched)

.segment "VECTORS"
   .word 0, 0, 0, 0, 0, .loword(nmi), 0, .loword(irq)
   .word 0, 0, 0, 0, 0, 0, .loword(reset), 0

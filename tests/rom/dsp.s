; DSP-1 and DSP-2 test ROM for tests/runahead_test.c and
; tests/state_trace.c (assemble with ca65, link with
; tests/rom/render.cfg). Once per frame, after vblank, the CPU runs the
; next few steps of a script that drives the DSP through its commands:
; write a command byte, write parameter bytes (some offset by the frame
; count), read the results into WRAM. A command takes several frames,
; so states are taken with commands half written or half read, and, on
; the DSP-1, with the attitude matrices and projection parameters of
; earlier commands in force. Built with -D DSP2 it carries Dungeon
; Master's title and drives the DSP-2 instead.

.p816
.smart -

.import script

.ifdef DSP2
DSP_DR = $206000                ; DSP-2 data register
.else
DSP_DR = $308000                ; data register
.endif
FRAME  = $0000                  ; 8-bit frame counter
STEP   = $0002                  ; 16-bit index into script
OUT    = $0004                  ; 8-bit index into RESULTS
RESULTS = $0100                 ; 256 bytes of DSP-1 output

STEPS_PER_FRAME = 5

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
   sta $2100
   stz FRAME
   stz OUT
   ldx #$0000
   stx STEP
   lda #$80
   sta $4200                    ; NMI on

forever:
@vblank:
   lda $4212
   bpl @vblank
@active:
   lda $4212
   bmi @active
   inc FRAME
   ldy #STEPS_PER_FRAME
@step:
   ldx STEP
   lda script,x                 ; kind: 0 write, 1 write + frame, 2 read
   cmp #$FF
   bne @run
   ldx #$0000                   ; end of script: start over
   stx STEP
   bra @step
@run:
   cmp #$02
   beq @read
   cmp #$01
   lda script+1,x
   bcc @write
   clc
   adc FRAME
@write:
   sta f:DSP_DR
   bra @next
@read:
   lda f:DSP_DR
   phx
   ldx #$0000
   pha
   lda OUT
   tax
   pla
   sta RESULTS,x
   inc OUT
   plx
@next:
   inx
   inx
   stx STEP
   dey
   bne @step
   bra forever

nmi:
   pha
   lda $4210
   pla
   rti

.segment "HEADER"
.ifdef DSP2
   .byte "DUNGEON MASTER       "  ; the title the core keys the DSP-2 on
   .byte $20                  ; LoROM
   .byte $05                  ; ROM + RAM + battery + DSP
.else
   .byte "RUNAHEAD DSP-1 TEST  "
   .byte $20                  ; LoROM
   .byte $03                  ; ROM + DSP
.endif
   .byte $08                  ; 256 KiB
   .byte $00                  ; no SRAM
   .byte $01, $33, $00
   .word $FFFF, $0000         ; checksum complement / checksum (patched)

.segment "VECTORS"
   .word 0, 0, 0, 0, 0, .loword(nmi), 0, 0
   .word 0, 0, 0, 0, 0, 0, .loword(reset), 0

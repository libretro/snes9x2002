; SuperFX test ROM for tests/runahead_test.c and tests/state_trace.c
; (assemble with ca65, link with tests/rom/lorom.cfg). Once per frame,
; after vblank, the CPU starts the GSU and waits for it to stop. The GSU
; plots with the colour the previous run left, writes back with SBK to
; the RAM address the previous run read last, then runs a 10000-pass
; loop of prefixed ALU, COLOR, PLOT and STW. Built with -D SLICED the
; ROM carries Winter Gold's title, which makes the core run the GSU in
; slices of a scanline, so the loop spans frames and states are taken
; mid-run, with operands, plot mode and pipeline in flight.

.p816
.smart -

FRAME = $0000                   ; 8-bit frame counter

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

   lda #$19                     ; SCMR: ROM and RAM to the GSU, 4bpp
   sta $303A
   lda #$08                     ; SCBR: screen at $2000
   sta $3038
   stz $3034                    ; PBR
   lda FRAME                    ; R3 = frame count
   sta $3006
   stz $3007
   stz $301E                    ; R15 = $A000, starts the GSU
   lda #>gsu_code
   sta $301F
@wait:
   lda $3030                    ; until the GO flag drops
   and #$20
   bne @wait
   bra forever

nmi:
   pha
   lda $4210
   pla
   rti

; GSU code, at $A000
.res $2000 - (* - reset), $00
gsu_code:
   .byte $F5, $34, $12          ; IWT R5, #$1234
   .byte $B5, $90               ; FROM R5 : SBK
   .byte $A1, $00               ; IBT R1, #0
   .byte $A2, $40               ; IBT R2, #$40
   .byte $4C                    ; PLOT, in the previous run's colour
   .byte $F4, $00, $02          ; IWT R4, #$0200
   .byte $FC, $10, $27          ; IWT R12, #10000
   .byte $B3, $3D, $4E          ; FROM R3 : CMODE
   .byte $FD, <gsu_loop, >gsu_loop ; IWT R13, #gsu_loop
gsu_loop:
   .byte $B3, $17, $5C          ; FROM R3 : TO R7 : ADD R12
   .byte $B7, $4E               ; FROM R7 : COLOR
   .byte $4C                    ; PLOT
   .byte $B7, $34               ; FROM R7 : STW (R4)
   .byte $D4, $D4               ; INC R4 : INC R4
   .byte $3C                    ; LOOP
   .byte $01                    ; NOP
   .byte $B3, $4E               ; FROM R3 : COLOR, for the next run
   .byte $F6, $10, $01          ; IWT R6, #$0110
   .byte $46                    ; LDW (R6)
   .byte $00                    ; STOP
   .byte $01                    ; NOP

.segment "HEADER"
.ifdef SLICED
   .byte "FX SKIING NINTENDO 96"
.else
   .byte "RUNAHEAD GSU TEST    "
.endif
   .byte $20                  ; LoROM
   .byte $13                  ; ROM + SuperFX + RAM
   .byte $08                  ; 256 KiB
   .byte $00                  ; no SRAM
   .byte $01, $33, $00
   .word $FFFF, $0000         ; checksum complement / checksum (patched)

.segment "VECTORS"
   .word 0, 0, 0, 0, 0, .loword(nmi), 0, 0
   .word 0, 0, 0, 0, 0, 0, .loword(reset), 0

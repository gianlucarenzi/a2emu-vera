; test_mouse_fw.s - the calls into the AppleMouse card's firmware and its interrupt hook, for test_mouse.c
;
; mfw(): the firmware routine whose offset is mf_entry ($12 SETMOUSE ... $19 INITMOUSE), of the card in slot mf_slot, with A = mf_a;
; the entry is X = $Cn, Y = $n0 (Apple's technical note); returns 1 if the routine came back with carry set (an error), else 0.
; mirq_install(slot): the interrupt handler.  The program is booted by sdk/boot.s with the language card RAM read, so the 6502 takes
; its IRQ vector from $FFFE in the card's RAM (as in examples/vera/vera_irq.s): written with $C081 $C081 (ROM read, RAM write), then
; $C080.  The handler calls SERVEMOUSE ($13): carry clear = this card's interrupt, counted in mirq_count, its causes (status bits
; 1-3, in the hole $0778 + slot) added into mirq_seen.

    .setcpu "6502"
    .importzp ptr1

    .export _mfw, _mf_slot, _mf_entry, _mf_a
    .export _mirq_install, _mirq_count, _mirq_seen
    .export _irq_on, _irq_off, _wait_frame

    .segment "BSS"
_mf_slot:   .res 1
_mf_entry:  .res 1
_mf_a:      .res 1
_mirq_count: .res 1
_mirq_seen: .res 1
pg:         .res 1
hslot:      .res 1
hpg:        .res 1
hys:        .res 1

    .segment "CODE"

_irq_on:
    cli
    rts
_irq_off:
    sei
    rts

; about one video frame of the CPU (17,000 cycles), interrupts as they are
_wait_frame:
    ldy #13
@o: ldx #0
@i: dex
    bne @i
    dey
    bne @o
    ldx #66
@j: dex
    bne @j
    rts

_mfw:
    php
    sei
    lda _mf_slot
    ora #$C0
    sta call+2
    sta rd+2
    sta pg
    ldy _mf_entry
rd: lda $C000,y                 ; the low byte of the routine, from the table of the card
    sta call+1
    lda _mf_slot
    asl a
    asl a
    asl a
    asl a
    tay
    ldx pg
    lda _mf_a
call: jsr $0000
    lda #0
    rol a                       ; carry -> 0 / 1
    plp
    ldx #0
    rts

_mirq_install:                  ; unsigned char slot (fastcall)
    sei
    sta hslot
    ora #$C0
    sta hpg
    sta hrd+2
    sta hcall+2
    lda hslot                   ; $n0 for Y
    asl a
    asl a
    asl a
    asl a
    sta hys
hrd: lda $C013                  ; SERVEMOUSE
    sta hcall+1
    lda #0
    sta _mirq_count
    sta _mirq_seen
    lda $C081
    lda $C081
    lda #<handler
    sta $FFFE
    lda #>handler
    sta $FFFF
    lda $C080
    rts

handler:
    pha
    txa
    pha
    tya
    pha
    ldx hpg
    ldy hys
    lda #0
hcall: jsr $0000
    bcs notours
    inc _mirq_count
    ldx hslot
    lda $0778,x
    and #$0E
    ora _mirq_seen
    sta _mirq_seen
notours:
    pla
    tay
    pla
    tax
    pla
    rti

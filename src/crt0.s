; Startup code, interrupt vectors and the time-critical part of the serial interrupt
	.module crt0
	.globl _main, _on_byte, _rx, _next_reply
	.globl _fill_p, _fill_v, _fill_n
	.area _HEADER (ABS)
	.org 0x40
	reti
	.org 0x48
	reti
	.org 0x50
	reti
	.org 0x58
	jp isr_serial
	.org 0x60
	reti
	.org 0x100
	nop
	jp 0x150
	.org 0x150
start:
	di
	ld sp, #0xE000
	xor a
	ld hl, #0xC000
	ld bc, #0x1FF0
1$:	xor a
	ld (hl+), a
	dec bc
	ld a, b
	or c
	jr nz, 1$
	call _main
2$:	jr 2$

; Load the reply for the next byte FIRST, do the work afterwards.
isr_serial:
	push af
	ldh a, (0x01)
	ld (_rx), a
	ld a, (_next_reply)
	ldh (0x01), a
	ld a, #0x80
	ldh (0x02), a
	push bc
	push de
	push hl
	call _on_byte
	pop hl
	pop de
	pop bc
	pop af
	reti

; write fill_v to fill_p, fill_n (2..129) times, unrolled by 8
_fill_asm::
	ld hl, #_fill_p
	ld a, (hl+)
	ld h, (hl)
	ld l, a
	ld a, (_fill_n)
	ld b, a
	srl b
	srl b
	srl b
	and a, #7
	ld c, a
	ld a, (_fill_v)
	inc b
	jr 2$
1$:
	ld (hl+), a
	ld (hl+), a
	ld (hl+), a
	ld (hl+), a
	ld (hl+), a
	ld (hl+), a
	ld (hl+), a
	ld (hl+), a
2$:	dec b
	jr nz, 1$
	inc c
	jr 4$
3$:	ld (hl+), a
4$:	dec c
	jr nz, 3$
	ret

	.area _HOME
	.area _CODE
	.area _INITIALIZER
	.area _GSINIT
	.area _GSFINAL
	.area _DATA
	.area _INITIALIZED
	.area _BSS

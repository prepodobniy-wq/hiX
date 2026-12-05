; SPDX-License-Identifier: GPL-2.0-only
; treeguard: a small ring-3 holiday defense game.
%include "user/elfhdr.inc"

%define SYS_exit       1
%define SYS_read       3
%define SYS_write      4
%define SYS_ioctl      54
%define SYS_sleep      -62
%define TTY_SETRAW     0x7401
%define TTY_SETTIMEOUT 0x7402

%define TOP_ROW        3
%define BOTTOM_ROW     20
%define GUARD_ROW      21
%define LEFT_COL       3
%define RIGHT_COL      76

%define COLOR_RESET    0
%define COLOR_WHITE    1
%define COLOR_RED      2
%define COLOR_GREEN    3
%define COLOR_YELLOW   4
%define COLOR_CYAN     5

_start:
	mov	eax, SYS_ioctl
	xor	ebx, ebx
	mov	ecx, TTY_SETRAW
	mov	edx, 1
	int	0x80
	mov	ecx, TTY_SETTIMEOUT
	mov	edx, 80
	int	0x80

	mov	ecx, screen
	mov	edx, screen_len
	call	write_buf
	mov	dword [guard_x], 39
	mov	dword [goblin_x], 12
	mov	dword [goblin_y], TOP_ROW
	mov	dword [lives], 9
	mov	dword [score], 0
	call	draw_static
	call	draw_status

.loop:
	call	clear_dynamic
	call	draw_static
	mov	eax, SYS_read
	xor	ebx, ebx
	mov	ecx, key
	mov	edx, 1
	int	0x80
	cmp	eax, 1
	jne	.advance
	cmp	byte [key], 'q'
	je	.quit
	cmp	byte [key], 'a'
	jne	.check_right
	cmp	dword [guard_x], LEFT_COL
	jbe	.advance
	dec	dword [guard_x]
	jmp	.advance
.check_right:
	cmp	byte [key], 'd'
	jne	.advance
	cmp	dword [guard_x], RIGHT_COL
	jae	.advance
	inc	dword [guard_x]

.advance:
	inc	dword [goblin_y]
	cmp	dword [goblin_y], GUARD_ROW
	jb	.draw
	mov	eax, [goblin_x]
	sub	eax, [guard_x]
	cmp	eax, -2
	jl	.missed
	cmp	eax, 2
	jg	.missed
	inc	dword [score]
	jmp	.reset_goblin
.missed:
	dec	dword [lives]
	cmp	dword [lives], 0
	je	.game_over
.reset_goblin:
	mov	dword [goblin_y], TOP_ROW
	mov	eax, [goblin_x]
	imul	eax, 13
	add	eax, 17
	xor	edx, edx
	mov	ecx, 71
	div	ecx
	add	edx, LEFT_COL
	mov	[goblin_x], edx
	call	draw_status

.draw:
	call	draw_dynamic
	mov	eax, SYS_sleep
	mov	ebx, 90
	int	0x80
	jmp	.loop

.game_over:
	mov	ecx, over_msg
	mov	edx, over_msg_len
	call	write_buf
	; Do not leave the shell blocked forever if the terminal input has
	; already been consumed during the transition to game-over.
	mov	eax, SYS_ioctl
	xor	ebx, ebx
	mov	ecx, TTY_SETTIMEOUT
	mov	edx, 1000
	int	0x80
	mov	eax, SYS_read
	xor	ebx, ebx
	mov	ecx, key
	mov	edx, 1
	int	0x80

.quit:
	mov	eax, SYS_ioctl
	xor	ebx, ebx
	mov	ecx, TTY_SETTIMEOUT
	xor	edx, edx
	int	0x80
	mov	ecx, TTY_SETRAW
	xor	edx, edx
	int	0x80
	mov	ecx, bye
	mov	edx, bye_len
	call	write_buf
	mov	eax, SYS_exit
	xor	ebx, ebx
	int	0x80

; Draw the fixed tree, gifts and playfield.
draw_static:
	mov	ecx, green
	mov	edx, green_len
	call	write_buf
	mov	eax, 8
	mov	ebx, 36
	mov	cl, '^'
	call	put_at
	mov	eax, 9
	mov	ebx, 35
	mov	cl, '/'
	call	put_at
	mov	ebx, 36
	mov	cl, '|'
	call	put_at
	mov	ebx, 37
	mov	cl, '\'
	call	put_at
	mov	eax, 10
	mov	ebx, 34
	mov	cl, '/'
	call	put_at
	mov	ebx, 35
	mov	cl, '*'
	call	put_at
	mov	ebx, 36
	mov	cl, '*'
	call	put_at
	mov	ebx, 37
	mov	cl, '*'
	call	put_at
	mov	ebx, 38
	mov	cl, '\'
	call	put_at
	mov	eax, 11
	mov	ebx, 33
	mov	cl, '/'
	call	put_at
	mov	ebx, 34
	mov	cl, '*'
	call	put_at
	mov	ebx, 35
	mov	cl, '*'
	call	put_at
	mov	ebx, 36
	mov	cl, '*'
	call	put_at
	mov	ebx, 37
	mov	cl, '*'
	call	put_at
	mov	ebx, 38
	mov	cl, '*'
	call	put_at
	mov	ebx, 39
	mov	cl, '\'
	call	put_at
	mov	eax, 12
	mov	ebx, 32
	mov	cl, '/'
	call	put_at
	mov	ebx, 33
	mov	cl, '*'
	call	put_at
	mov	ebx, 34
	mov	cl, '*'
	call	put_at
	mov	ebx, 35
	mov	cl, '*'
	call	put_at
	mov	ebx, 36
	mov	cl, '*'
	call	put_at
	mov	ebx, 37
	mov	cl, '*'
	call	put_at
	mov	ebx, 38
	mov	cl, '*'
	call	put_at
	mov	ebx, 39
	mov	cl, '*'
	call	put_at
	mov	ebx, 40
	mov	cl, '\'
	call	put_at
	mov	eax, 13
	mov	ebx, 36
	mov	cl, '|'
	call	put_at
	mov	eax, 14
	mov	ebx, 35
	mov	cl, '|'
	call	put_at
	mov	ebx, 37
	mov	cl, '|'
	call	put_at

	mov	ecx, red
	mov	edx, red_len
	call	write_buf
	mov	eax, 18
	mov	ebx, 31
	mov	cl, '['
	call	put_at
	mov	ebx, 32
	mov	cl, '#'
	call	put_at
	mov	ebx, 33
	mov	cl, ']'
	call	put_at
	mov	ecx, yellow
	mov	edx, yellow_len
	call	write_buf
	mov	ebx, 43
	mov	cl, '['
	call	put_at
	mov	ebx, 44
	mov	cl, '#'
	call	put_at
	mov	ebx, 45
	mov	cl, ']'
	call	put_at
	ret

clear_dynamic:
	mov	ecx, white
	mov	edx, white_len
	call	write_buf
	mov	eax, [goblin_y]
	mov	ebx, [goblin_x]
	mov	cl, ' '
	call	put_at
	mov	eax, GUARD_ROW
	mov	ebx, [guard_x]
	mov	cl, ' '
	call	put_at
	ret

draw_dynamic:
	mov	ecx, red
	mov	edx, red_len
	call	write_buf
	mov	eax, [goblin_y]
	mov	ebx, [goblin_x]
	mov	cl, 'G'
	call	put_at
	mov	ecx, white
	mov	edx, white_len
	call	write_buf
	mov	eax, GUARD_ROW
	mov	ebx, [guard_x]
	mov	cl, 'A'
	call	put_at
	ret

draw_status:
	mov	ecx, white
	mov	edx, white_len
	call	write_buf
	mov	ecx, status
	mov	edx, status_len
	call	write_buf
	mov	eax, [lives]
	add	al, '0'
	mov	[char], al
	mov	eax, 23
	mov	ebx, 8
	mov	cl, [char]
	call	put_at
	mov	ecx, score_text
	mov	edx, score_text_len
	call	write_buf
	mov	eax, [score]
	add	al, '0'
	mov	[char], al
	mov	eax, 23
	mov	ebx, 28
	mov	cl, [char]
	call	put_at
	ret

; write_buf: ECX=buffer, EDX=length
write_buf:
	mov	eax, SYS_write
	mov	ebx, 1
	int	0x80
	ret

; put_at: EAX=row, EBX=column, CL=character; coordinates are 1-based.
put_at:
	push	esi
	push	edi
	mov	esi, eax
	mov	edi, ebx
	mov	[char], cl
	mov	edi, outbuf
	mov	byte [edi], 27
	inc	edi
	mov	byte [edi], '['
	inc	edi
	mov	eax, esi
	call	dec2
	mov	byte [edi], ';'
	inc	edi
	mov	eax, ebx
	call	dec2
	mov	byte [edi], 'H'
	inc	edi
	mov	al, [char]
	mov	[edi], al
	inc	edi
	mov	edx, edi
	sub	edx, outbuf
	mov	ecx, outbuf
	call	write_buf
	pop	edi
	pop	esi
	ret

dec2:
	xor	edx, edx
	mov	ecx, 10
	div	ecx
	add	al, '0'
	mov	[edi], al
	inc	edi
	mov	eax, edx
	add	al, '0'
	mov	[edi], al
	inc	edi
	ret

screen:
	db 27, '[2J', 27, '[H'
	db 27, '[1;31mTREEGUARD', 27, '[1;37m - protect the tree and gifts', 27, '[0m', 10
	db 27, '[2;1H+--------------------------------------------------------------------------+', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '|                                                                          |', 10
	db '+--------------------------------------------------------------------------+', 10
status:
	db 27, '[23;1H', 27, '[1;37mLIVES: ', 27, '[0m'
status_len equ $ - status
score_text:
	db 27, '[23;20H', 27, '[1;37mSCORE: ', 27, '[0m'
score_text_len equ $ - score_text
over_msg:
	db 27, '[22;25H', 27, '[1;31mGAME OVER - press any key', 27, '[0m'
over_msg_len equ $ - over_msg
bye:
	db 27, '[2J', 27, '[Htreeguard: bye', 10
bye_len equ $ - bye
screen_len equ $ - screen

red: db 27, '[1;31m'
red_len equ $ - red
green: db 27, '[1;32m'
green_len equ $ - green
yellow: db 27, '[1;33m'
yellow_len equ $ - yellow
white: db 27, '[1;37m'
white_len equ $ - white
key: times 1 db 0
char: times 1 db 0
guard_x: dd 39
goblin_x: dd 12
goblin_y: dd TOP_ROW
lives: dd 3
score: dd 0
outbuf: times 16 db 0
filesize equ $ - $$

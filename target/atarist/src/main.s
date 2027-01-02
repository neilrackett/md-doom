; Firmware loader from cartridge
; (C) 2023-2025 by Diego Parrilla
; Copyright (C) 2026 Neil Rackett
; License: GPL v3

; Some technical info about the header format https://www.atari-forum.com/viewtopic.php?t=14086

; $FA0000 - CA_MAGIC. Magic number, always $abcdef42 for ROM cartridge. There is a special magic number for testing: $fa52235f.
; $FA0004 - CA_NEXT. Address of next program in cartridge, or 0 if no more.
; $FA0008 - CA_INIT. Address of optional init. routine. See below for details.
; $FA000C - CA_RUN. Address of program start. All optional inits are done before. This is required only if program runs under GEMDOS.
; $FA0010 - CA_TIME. File's time stamp. In GEMDOS format.
; $FA0012 - CA_DATE. File's date stamp. In GEMDOS format.
; $FA0014 - CA_SIZE. Lenght of app. in bytes. Not really used.
; $FA0018 - CA_NAME. DOS/TOS filename 8.3 format. Terminated with 0 .

; CA_INIT holds address of optional init. routine. Bits 24-31 aren't used for addressing, and ensure in which moment by system init prg. will be initialized and/or started. Bits have following meanings, 1 means execution:
; bit 24: Init. or start of cartridge SW after succesfull HW init. System variables and vectors are set, screen is set, Interrupts are disabled - level 7.
; bit 25: As by bit 24, but right after enabling interrupts on level 3. Before GEMDOS init.
; bit 26: System init is done until setting screen resolution. Otherwise as bit 24.
; bit 27: After GEMDOS init. Before booting from disks.
; bit 28: -
; bit 29: Program is desktop accessory - ACC .	 
; bit 30: TOS application .
; bit 31: TTP

ROM4_ADDR			equ $FA0000

; Shared 64 KB region layout (must match rp/src/include/cart_shared.h).
;
;   $FA0000  CARTRIDGE			m68k header + code (max 16 KB)
;					The unrolled MOVEM cart->ST copy is
;					emitted inline into userfw.s by the
;					FBDRV_INLINE macro (no separate
;					fbdrv block at $2000 any more).
;   $FA4000  CMD_MAGIC_SENTINEL_ADDR	4 B
;   $FA4004  RANDOM_TOKEN_ADDR		4 B  (legacy; unused since the
;					      TPROTOCOL handshake was removed)
;   $FA4008  RANDOM_TOKEN_SEED_ADDR	4 B  (legacy; as above)
;   $FA400C  FB_FRAME_COUNTER_ADDR	4 B
;   $FA4010  SHARED_VARIABLES		240 B (60 x 4-byte slots. Slots 12..19
;					      hold PALETTE_ADDR below and 20..27
;					      the status bar's; slots 0..7 are
;					      flags (userfw.s); the rest are
;					      app-free.)
;   $FA4040    PALETTE_ADDR		32 B  (slots 12..19; 16 ST colour words
;					      applied to $FFFF8240.. each VBL)
;   $FA4060    HUD_PALETTE_ADDR	32 B  (slots 20..27; the status bar's,
;					      from line 168 when slot 2 says so)
;   $FA4100  AUDIO_BUFFER_ADDR	      1024 B  (Timer-B (vA,vB) YM volume pairs)
;   $FA4500  APP_FREE_ADDR	      15872 B (~15.5 KB arena, ends at FRAMEBUFFER)
;   $FA8300  FRAMEBUFFER_ADDR	      32000 B (320x200 4bpp, flush at top)
;   $FAFFFF  end of region

CARTRIDGE_CODE_SIZE	equ $4000	; 16 KB max for cartridge header + code + fbdrv
SHARED_BLOCK_ADDR	equ (ROM4_ADDR + CARTRIDGE_CODE_SIZE)		; $FA4000
CMD_MAGIC_SENTINEL_ADDR	equ SHARED_BLOCK_ADDR				; $FA4000

; 16-entry ST palette slot. 32 bytes of 16-bit palette
; words published by the RP, applied to $FFFF8240..$FFFF825E by
; userfw_vbl_loop. Slot 12 of SHARED_VARIABLES (offset +$30).
PALETTE_ADDR		equ (SHARED_BLOCK_ADDR + $40)			; $FA4040
PALETTE_SIZE		equ 32						; 16 words

FRAMEBUFFER_SIZE	equ 32000	; 320x200 low-res (4bpp) framebuffer
FRAMEBUFFER_ADDR	equ (ROM4_ADDR + $10000 - FRAMEBUFFER_SIZE)	; $FA8300

; Audio sample buffer. Dual-channel YM PCM: each sample is a (vA, vB)
; pair of volume nibbles, 2 bytes per sample. Read sequentially by the
; m68k Timer-B IRQ handler in userfw.s (~5,585 Hz, ~112 samples/VBL);
; the read cursor A0 is reset to the base every vsync by userfw_vbl,
; and RP-side audio.c rewrites the whole buffer each VBL.
AUDIO_BUFFER_ADDR	equ (SHARED_BLOCK_ADDR + $100)			; $FA4100
AUDIO_BUFFER_SIZE	equ 1024
AUDIO_BUFFER_END	equ (AUDIO_BUFFER_ADDR + AUDIO_BUFFER_SIZE)	; $FA4500

; APP_FREE starts after the audio buffer.
APP_FREE_ADDR		equ AUDIO_BUFFER_END				; $FA4500
; Legacy: the entry point of the old standalone fbdrv.s module. The
; MOVEM cart->ST copy is now inlined into userfw.s by FBDRV_INLINE,
; so nothing references this any more.
FBDRV_ADDR		equ (ROM4_ADDR + $2000)				; $FA2000 (unused)

; Legacy: the original template boot UI filled only the first 8000 bytes
; of the framebuffer with a 1bpp u8g2 image, and the .print_loop_low
; copy loop below expands that mono buffer to fit the 32000-byte ST
; screen. The native 4bpp FBDRV_INLINE copy replaced that loop; this
; constant is unused.
MONO_UI_BUFFER_SIZE	equ 8000

; User firmware entry point. The cartridge image places userfw.s at
; offset $0800 of BOOT.BIN via target/atarist/src/userfw.ld; main.s
; gets the first 2 KB ($0000..$07FF) and userfw.s gets everything from
; $0800 up to the CARTRIDGE_CODE_SIZE = 16 KB cap -- its code plus the
; inline FBDRV_INLINE MOVEM expansion. (fbdrv.s used to be a separate
; module pinned at $2000; it is now emitted inline, so there is no
; fixed split above $0800.)
USERFW			equ (ROM4_ADDR + $800)				; $FA0800

; userfw is copied here and run from ST RAM rather than in place from
; the cartridge, so that the RP can reclaim the cartridge's 16 KB code
; area as ordinary SRAM for the Doom zone. 16 KB immediately below
; screen page A, which userfw already owns; GEMDOS has nothing here at
; CA_INIT time, before any disk boot. KEEP IN STEP with userfw.s.
UFW_RAM_DEST	equ $0006C000
UFW_RAM_SIZE	equ $4000

; Passed to userfw in D7: the top of the ST RAM that nothing owns above
; $80000, where a TT or a Falcon puts its two 256-colour pages if they
; fit (userfw.s, "256 colours"). At autostart, the lower of _memtop and
; TOS's screen (a Falcon's TOS 4.04 leaves _memtop at the top of RAM and
; its screen below it, as md-xt found); from the desktop, the end of the
; program's TPA.
_memtop			equ $436

SCREEN_SIZE			equ (-4096)	; Use the memory before the screen memory to store the copied code
PRE_RESET_WAIT		equ $FFFFF

; If 1, the display will not use the framebuffer and will write directly to the
; display memory. This is useful to reduce the memory usage in the rp2040
; When not using the framebuffer, the endianness swap must be done in the atari ST
DISPLAY_BYPASS_FRAMEBUFFER 	equ 1

CMD_NOP				equ 0		; No operation command
CMD_RESET			equ 1		; Reset command
CMD_BOOT_GEM		equ 2		; Boot GEM command
CMD_TERMINAL		equ 3		; Terminal command
CMD_START			equ 4		; Hand control to the user firmware (USERFW)

_conterm			equ $484	; Conterm device number


; Constants needed for the commands
RANDOM_TOKEN_ADDR:        equ (CMD_MAGIC_SENTINEL_ADDR + 4)  ; $FA4004
RANDOM_TOKEN_SEED_ADDR:   equ (RANDOM_TOKEN_ADDR + 4)        ; $FA4008
; $FA400C: Framebuffer dirty-frame counter. RP increments it after
; every fb_render_frame() (with a memory barrier); userfw.s reads it
; each VBL and skips the cart->ST blit + video flip when unchanged.
FB_FRAME_COUNTER_ADDR:    equ (RANDOM_TOKEN_SEED_ADDR + 4)   ; $FA400C
RANDOM_TOKEN_POST_WAIT:   equ $1                             ; Wait cycles after the RNG is ready
COMMAND_TIMEOUT           equ $0000FFFF                      ; Timeout for the command
COMMAND_WRITE_TIMEOUT     equ COMMAND_TIMEOUT                ; Timeout for write commands

SHARED_VARIABLES:         equ (FB_FRAME_COUNTER_ADDR + 4)    ; $FA4010 (60 indexed 4-byte slots, app-free)
; Slot 0: the RP writes this before the ST reads the cartridge to ask
; for the autostart to be skipped once, after the user has quit a game.
; Mirrored in rp/src/include/cart_shared.h.
SKIP_AUTOSTART_MAGIC:     equ 'SKIP'
; Slot 7: a word that is non-zero when AUTO START is off, in the game's
; settings. Must match CART_NO_AUTOSTART_OFFSET in cart_shared.h.
NO_AUTOSTART_ADDR:        equ (SHARED_VARIABLES + 28)        ; $FA402C

ROMCMD_START_ADDR:        equ $FB0000					  ; We are going to use ROM3 address
CMD_MAGIC_NUMBER    	  equ ($ABCD) 					  ; Magic number header to identify a command
CMD_RETRIES_COUNT	  	  equ 3							  ; Number of retries for the command
CMD_SET_SHARED_VAR		  equ 1							  ; This is a fake command to set the shared variables
														  ; Used to store the system settings
; App commands for the terminal
APP_TERMINAL 				equ $0 ; The terminal app

; App terminal commands
APP_TERMINAL_START   		equ $0 ; Start terminal command
APP_TERMINAL_KEYSTROKE 		equ $1 ; Keystroke command

_dskbufp                equ $4c6                            ; Address of the disk buffer pointer
; _p_cookies ($5a0) lives in inc/sidecart_functions.s (also used by
; that file's detect_hw).


	include inc/sidecart_macros.s
	include inc/tos.s



; Macros
; version.inc is generated by target/atarist/Makefile at build time and defines
; game_name, tos_name (the file the desktop shows on the cartridge's drive) and
; game_version, which are text for a dc.b. Same arrangement as MD/Net.
	include version.inc

; XBIOS Vsync wait
vsync_wait          macro
					move.w #37,-(sp)
					trap #14
					addq.l #2,sp
                    endm    

; XBIOS Setscreen, resolution only: switch to low res and leave both
; screen addresses alone. MD/DOOM's picture is 320x200 in 16 colours,
; which is four bitplanes; in medium res the shifter reads two, so the
; same memory comes out as stripes. Autostart never saw this because
; the cartridge runs before TOS applies the saved desktop resolution,
; so it is always low res there -- but a desktop launch inherits
; whatever the user is in, and a TT or a Falcon starts in the mode saved
; in its NVRAM (in TT medium the picture lands in the top fifth of the
; screen, two rows to a line).
set_lowres			macro
					move.w #0,-(sp)			; rez 0 = low
					move.l #-1,-(sp)		; physical screen unchanged
					move.l #-1,-(sp)		; logical screen unchanged
					move.w #5,-(sp)			; XBIOS Setscreen
					trap #14
					lea 12(sp),sp
					endm

; XBIOS GetRez
; Return the current screen resolution in D0
get_rez				macro
					move.w #4,-(sp)
					trap #14
					addq.l #2,sp
					endm

; Getrez for a machine that may not be an ST. TOS 4 answers Getrez with
; an ST resolution even in a Falcon's own modes (640x480 in 16 colours
; reads as 2, ST high), so on a Falcon (_VDO $0003xxxx) VsetMode(-1) is
; asked first: with STMODES (bit 7) clear the mode is not an ST one, and
; this returns 3, which no ST mode is, so it gets switched to low res.
; Otherwise it is Getrez. Result in D0; uses D0-D2/A0-A2 like any XBIOS
; call. Supervisor mode only: it reads the cookie jar pointer at $5A0.
get_rez_checked		macro
					move.l $5a0.w, d0			; _p_cookies
					beq.s .\@getrez				; no cookie jar: an ST
					move.l d0, a0
.\@find_vdo:
					move.l (a0)+, d0
					beq.s .\@getrez				; end of the jar, no _VDO
					cmp.l #'_VDO', d0
					beq.s .\@found_vdo
					addq.l #4, a0
					bra.s .\@find_vdo
.\@found_vdo:
					cmp.w #3, (a0)				; $0003xxxx: Falcon VIDEL
					bne.s .\@getrez
					move.w #-1, -(sp)
					move.w #88, -(sp)			; XBIOS VsetMode(-1): read the mode
					trap #14
					addq.l #4, sp
					btst #7, d0					; STMODES: an ST mode, Getrez is right
					bne.s .\@getrez
					moveq #3, d0				; a Falcon mode of its own
					bra.s .\@done
.\@getrez:
					get_rez
.\@done:
					endm

; XBIOS Get Screen Base
; Return the screen memory address in D0
get_screen_base		macro
					move.w #2,-(sp)
					trap #14
					addq.l #2,sp
					endm

; Either Shift key held: Z clear if so. "Held", not "pressed": a single
; look at the keys, now.
test_shift_keys		macro
					move.w #-1, -(sp)			; Read all key status
					move.w #$b, -(sp)			; BIOS Get shift key status
					trap #13
					addq.l #4,sp
					andi.w #3, d0				; Right (bit 0) or left (bit 1)
					endm

; Check the keys pressed
check_keys			macro

					gemdos	Cconis,2		; Check if a key is pressed
					tst.l d0
					beq .\@no_key

					gemdos	Cnecin,2		; Read the key pressed

					cmp.b #27, d0		; Check if the key is ESC
					beq .\@esc_key	; If it is, send terminal command

					move.l d0, d3
					send_sync APP_TERMINAL_KEYSTROKE, 4

					bra .\@no_key
.\@esc_key:
					send_sync APP_TERMINAL_START, 0

.\@no_key:

					endm

check_commands		macro
					move.l CMD_MAGIC_SENTINEL_ADDR, d6	; Store in the D6 register the remote command value
					cmp.l #CMD_TERMINAL, d6		; Check if the command is a terminal command
					bne.s .\@check_reset

					; Check the keys for the terminal emulation
					check_keys
					bra .\@bypass
.\@check_reset:
					cmp.l #CMD_RESET, d6		; Check if the command is a reset
					beq .reset					; If it is, reset the computer
					cmp.l #CMD_BOOT_GEM, d6		; Check if the command is to boot GEM
					beq boot_gem				; If it is, boot GEM
					cmp.l #CMD_START, d6		; Check if the command hands over to USERFW
					beq rom_function			; If it is, jump to the user firmware dispatcher

					; If we are here, the command is a NOP
					; If the command is a NOP, check the keys to bypass the command
					check_keys
.\@bypass:
					endm

	section

;Rom cartridge
; The cartridge image (header + code below) MUST fit in
; CARTRIDGE_CODE_SIZE = $4000 (16 KB). The hard limit is enforced by
; target/atarist/build.sh after vlink emits BOOT.BIN; any direct vasm /
; vlink invocation that bypasses the build script is unchecked, so keep
; an eye on BOOT.BIN's size when iterating outside ./build.sh.

	org ROM4_ADDR

; One entry carries both jobs: CA_INIT (bit 27) autostarts it at boot,
; and CA_RUN is what the desktop calls when the icon is double-clicked.
; TOS shows the cartridge as a lower-case "c" drive and lists every
; entry in the CA_NEXT chain by its CA_NAME, so no second entry and no
; filesystem emulation is needed for a launchable MDDOOM.TOS.
;
; CA_RUN must never be 0: the desktop calls it for any entry the user
; clicks, and a 0 here is a jsr to address 0.
	dc.l $abcdef42 					; magic number
	dc.l 0							; CA_NEXT: end of chain
	dc.l $08000000 + pre_auto		; After GEMDOS init (before booting from disks)
	dc.l cart_run					; CA_RUN: double-clicked from the desktop
	dc.w GEMDOS_TIME 				;time
	dc.w GEMDOS_DATE 				;date
	dc.l end_pre_auto - pre_auto
	tos_name
	dc.b 0
    even

pre_auto:
; Relocate the content of the cartridge ROM to the RAM

; Get the screen memory address to display
	get_screen_base
	move.l d0, a2

	lea SCREEN_SIZE(a2), a2		; Move to the work area just after the screen memory
	move.l a2, a3				; Save the relocation destination address in A3
	; Copy the code out of the ROM to avoid unstable behavior
    move.l #end_rom_code - start_rom_code, d6
    lea start_rom_code, a1    ; a1 points to the start of the code in ROM
    addq.l #3, d6			; round up: a size that is not a whole
    						; number of longs must not lose its tail
    lsr.w #2, d6
    subq #1, d6
.copy_rom_code:
    move.l (a1)+, (a2)+
    dbf d6, .copy_rom_code
	jmp (a3)

start_rom_code:
; We assume the screen memory address is in D0 after the get_screen_base call
	move.l d0, a6				; Save the screen memory address in A6

; Enable bconin to return shift key status
	or.b #%1000, _conterm.w

; AUTO START off: say how to start it, and carry on with TOS's boot, in
; the resolution TOS chose, unless Shift is held, which starts it now.
	tst.w NO_AUTOSTART_ADDR
	beq.s .auto_start
	bsr print_banner
	print msg_how_to_start
	test_shift_keys
	beq boot_gem
.auto_start:

; Get the resolution of the screen. Low res and high res (640x400 on a
; mono monitor) both have a picture of their own; userfw sees which it
; is from the shifter and the RP draws that. Anything else is switched
; to low res, except TT high, whose mono monitor cannot show it.
	get_rez_checked
	cmp.w #2, d0
	beq.s .rez_ok
	cmp.w #6, d0				; TT high
	beq.s .rez_ok
	tst.w d0
	beq.s .rez_ok
	set_lowres
.rez_ok:

; Banner first, every other message underneath it. Cconws works at this
; point in the boot: it clears the normal TOS boot console, and the text
; stays above whatever TOS prints next, until the game takes the screen.
	bsr print_banner

; The user firmware puts its two screen pages at $70000 and $78000 and
; keeps its per-VBL state in their tails, so it needs RAM up to $80000.
; That has always been assumed and never checked; check it here, where
; there is still a console to say so on.
	cmp.l #$80000, phystop.w
	blo .not_enough_ram

	tst.w NO_AUTOSTART_ADDR
	bne.s .start				; off: Shift has just started it

; The RP asks for the desktop after the user quits a game: it resets the
; ST to get its memory back, and without this the machine would come
; straight back up in the game the user just left. One boot only -- the
; RP clears the slot once we are past here.
;
; Checked before the hint below, not after: this boot is going to the
; desktop whatever the keyboard says, so telling the user to hold SHIFT
; for something they are already getting reads as a message that was
; ignored. Say how to come back instead.
	cmp.l #SKIP_AUTOSTART_MAGIC, SHARED_VARIABLES
	beq .skip_autostart

; "Hold", not "press": the check below is a single sample taken right
; now, so the key has to be down already. That is the usual ST idiom and
; it keeps the normal path free of any boot delay.
	print msg_shift_hint

; Either shift key held means skip the game and carry on booting to the
; desktop, where an Xpad provider in the AUTO folder gets a chance to
; install itself before MD/DOOM takes the machine over.
	test_shift_keys
	bne boot_gem
.start:

; Relocate the user firmware into ST RAM and run it from there. It used
; to run in place at $FA0800 for the whole session, which kept the
; cartridge's 16 KB code area busy forever; with nothing executing from
; it, the RP can hand that SRAM to the Doom zone instead. userfw is
; already position-independent (linked at $000800, every self-reference
; PC-relative, no writable data), so this is a copy and a jump.
;
; The image describes itself: magic at +4, length at +8, and a branch to
; the entry point at +0. Check it at both ends -- a bad copy here means
; a black screen with nothing to go on.
	cmp.l #'MDOM', USERFW+4
	bne .bad_userfw
	move.l USERFW+8, d6
	beq .bad_userfw
	cmp.l #UFW_RAM_SIZE, d6
	bhi .bad_userfw

	addq.l #3, d6				; round the length up to a longword
	lsr.l #2, d6
	subq.l #1, d6
	lea USERFW, a1
	lea UFW_RAM_DEST, a2
.copy_userfw:
	move.l (a1)+, (a2)+
	dbf d6, .copy_userfw

	cmp.l #'MDOM', UFW_RAM_DEST+4
	bne .bad_userfw
	move.l _memtop.w, d7		; the RAM above $80000 userfw may take
	cmp.l a6, d7				; (A6: TOS's screen, from the start)
	bls.s .top_set
	move.l a6, d7
.top_set:
	jmp UFW_RAM_DEST

.skip_autostart:
	print msg_run_from_c
	bra boot_gem

.not_enough_ram:
	print msg_no_ram
	bra boot_gem

.bad_userfw:
	print msg_bad_image
	bra boot_gem

.reset:
    move.l #PRE_RESET_WAIT, d6
.wait_me:
    subq.l #1, d6           ; Decrement the outer loop
    bne.s .wait_me          ; Wait for the timeout

	clr.l $420.w			; Invalidate memory system variables
	clr.l $43A.w
	clr.l $51A.w
	move.l $4.w, a0			; Now we can safely jump to the reset vector
	jmp (a0)
	nop

boot_gem:
	; If we get here, continue loading GEM
    rts

; Dispatcher for the user firmware module. Reached on CMD_START via the
; sentinel poll in check_commands. The cartridge image places userfw.s
; at offset $0800 (USERFW = $FA0800) through target/atarist/src/userfw.ld;
; main.s simply hands control over with a one-way jmp. Apps that want
; to chain multiple modules can change this to a sequence of jsr / jmp
; the same way md-drives-emulator's rom_function dispatches into
; GEMDRIVE/FLOPPYEMUL/ACSIEMUL/RTCEMUL.
rom_function:
    moveq #0, d7				; no RAM for 256 colours (see _memtop)
    jmp USERFW

; The boot banner, printed above every message either entry path produces,
; and laid out as MD/SideBlaster's is. Its first line is a bar in reverse
; video, right across a cleared screen: more spaces than TT high's 160
; columns, with line wrap off (ESC w), so that anywhere narrower the rest
; land on the last column. They are printed a few at a time because this
; code has to end before USERFW. Clobbers d3.
print_banner:
	print banner_txt
	moveq #7, d3
.bar:
	print bar_txt
	dbf d3, .bar
	print banner_end_txt
	rts

; Shared functions included at the end of the file
; Don't forget to include the macros for the shared functions at the top of file
    include "inc/sidecart_functions.s"


end_rom_code:
end_pre_auto:
	even
	dc.l 0

; CA_RUN: the desktop calls this when MDDOOM.TOS is double-clicked.
; Deliberately outside start_rom_code..end_rom_code so it is not part of
; the block pre_auto copies to RAM -- the desktop jsr's here in the
; cartridge, where this code stays.
;
; Same relocate-and-run as the autostart path, but reached from the
; desktop, which is the point: by then the AUTO folder has run, so an
; Xpad provider installed as a TSR is resident and userfw's cookie walk
; can find it. At CA_INIT time it cannot be.
;
; userfw takes UFW_RAM_DEST..$80000 for its code, stack, state and both
; screen pages, at fixed addresses. At autostart GEMDOS has given none of
; it away; from the desktop it may have, so it is taken only if it is
; ours. TOS starts a cartridge program as it starts any other, as a
; process: (sp) is a return address of 0 and 4(sp) the basepage GEMDOS
; made for it, whose TPA is the largest free block. The window has to
; lie in that TPA, or in the screen memory above it (on a 512 KB
; machine $78000 is TOS's screen, which is never in the free pool).
; Anything else -- a resident program, a ramdisk, a driver's buffers --
; and we stop, rather than overwrite it.
;
; Once the copy starts there is no way back: MD/DOOM owns the machine,
; and quitting the game resets the ST. The error paths before it end the
; process with Pterm0. A plain rts would return to that address 0, which
; is the two bombs md-net documents.
cart_run:
	move.l 4(sp), a4			; our basepage, before Super moves the stack

	; Supervisor: everything below reads low memory or takes over the
	; machine. Keep what Super returns so the error paths can go back.
	clr.l -(sp)
	move.w #$20, -(sp)			; GEMDOS Super
	trap #1
	addq.l #6, sp
	move.l d0, d5				; old stack, for Super-back

	cmp.l #$80000, phystop.w
	blo .cart_run_no_ram

	; Is the window ours? A basepage's p_lowtpa is its own address,
	; which tells a real one from anything else that might be at 4(sp).
	move.l a4, d0
	btst #0, d0
	bne .cart_run_in_use
	cmp.l phystop.w, d0
	bhs .cart_run_in_use
	cmp.l (a4), d0				; p_lowtpa
	bne .cart_run_in_use
	cmp.l #UFW_RAM_DEST, d0
	bhi .cart_run_in_use		; the TPA starts inside the window
	move.l 4(a4), d4			; p_hitpa
	cmp.l #$80000, d4
	bhs.s .cart_run_ours		; the TPA covers all of it
	get_screen_base				; else the rest must be the screen's
	cmp.l d4, d0
	bhi .cart_run_in_use		; something lives between the two
.cart_run_ours:

	; Unlike the autostart path, this one inherits whatever resolution
	; the desktop is in. Low and high (mono) run as they are; anything
	; else is switched to low, except TT high (see the autostart path).
	get_rez_checked
	cmp.w #2, d0
	beq.s .cart_run_rez_ok
	cmp.w #6, d0				; TT high
	beq.s .cart_run_rez_ok
	tst.w d0
	beq.s .cart_run_rez_ok
	set_lowres
.cart_run_rez_ok:

	cmp.l #'MDOM', USERFW+4
	bne .cart_run_bad
	move.l USERFW+8, d6
	beq .cart_run_bad
	cmp.l #UFW_RAM_SIZE, d6
	bhi .cart_run_bad

	; Past this point there is no way back. Mask interrupts first: the
	; copy lands on memory GEM may be using, and nothing of GEM's should
	; run between corrupting it and userfw taking the machine over.
	move.w #$2700, sr

	addq.l #3, d6				; round the length up to a longword
	lsr.l #2, d6
	subq.l #1, d6
	lea USERFW, a1
	lea UFW_RAM_DEST, a2
.cart_run_copy:
	move.l (a1)+, (a2)+
	dbf d6, .cart_run_copy

	cmp.l #'MDOM', UFW_RAM_DEST+4
	bne .cart_run_bad
	move.l d4, d7				; the RAM above $80000 userfw may take
	jmp UFW_RAM_DEST

.cart_run_no_ram:
	bsr print_banner
	print msg_no_ram
	bra .cart_run_return

.cart_run_in_use:
	bsr print_banner
	print msg_in_use
	bra.s .cart_run_return

.cart_run_bad:
	bsr print_banner
	print msg_bad_image

	; The desktop clears the screen for a .TOS program and redraws as
	; soon as it ends, so wait for the user to have read why.
.cart_run_return:
	print msg_press_key
	gemdos Cnecin,2
	move.l d5, -(sp)
	move.w #$20, -(sp)			; GEMDOS Super, back to user mode
	trap #1
	addq.l #6, sp
	Pterm0




; The messages, one copy each, shared by both entry paths. Data only --
; the code that prints them is deliberately NOT shared, see cart_run.
; print's pea takes an absolute address, so the block copied below the
; screen reaches these here in the cartridge, as it already does for the
; banner.
msg_no_ram:
	dc.b "Needs 512 KB of RAM",$d,$a,$d,$a,0
	even
msg_bad_image:
	dc.b "Bad firmware image",$d,$a,$d,$a,0
	even
msg_shift_hint:
	dc.b "Hold SHIFT for the desktop",$d,$a,$d,$a,0
	even
msg_how_to_start:				; AUTO START off
	dc.b "Hold SHIFT at boot or run "
	tos_name
	dc.b $d,$a,"from drive c to play",$d,$a,$d,$a,0
	even
msg_run_from_c:					; after Quit
	dc.b "Run "
	tos_name
	dc.b " from drive c to play",$d,$a,$d,$a,0
	even
msg_in_use:
	dc.b "The RAM it needs is in use.",$d,$a
	dc.b "Reset to start it from the cartridge.",$d,$a,$d,$a,0
	even
msg_press_key:
	dc.b "Press any key",$d,$a,0
	even

; print_banner's. Every line here fits low resolution's 40 columns.
banner_txt:
	dc.b 27,"E",27,"w",27,"p "
	game_name
	dc.b " "
	game_version
	dc.b 0
	even
bar_txt:
	dcb.b 20,32
	dc.b 0
	even
banner_end_txt:
	dc.b 27,"q",$d,$a
	dc.b "GPLv3 (c)2026 Neil Rackett",$d,$a
	dc.b "neilrackett.com/atarist",$d,$a,$d,$a,0
	even

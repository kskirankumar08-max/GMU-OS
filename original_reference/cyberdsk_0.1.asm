; ==================================================================
; CYBERDSK.BIN - Neon cyber desktop launcher for GMU OS (Cyberpunk Edition)
;
; What it does
;   * switches to VGA mode 13h (320x200, 256 colours)
;   * paints a synthwave scene in code: gradient sky, stars, striped sun,
;     mountain skyline, neon horizon and a perspective grid
;   * shows a left dock of 7 icons (arrows move, ENTER opens, Q/ESC exits)
;   * starts your other .BIN programs and comes back to the desktop
;     when they finish (see "chain loader" near the end)
;   * live clock + RAM size; palette cycling animates the grid pulse,
;     the horizon glow, the twinkling stars and the status LED
;
; Palette: Cyberpunk Neon by Roboron (CC BY-SA 4.0) - see cyberneon_palette.inc
;
; To change which programs the icons start, edit the app tables near
; the bottom of this file (names must be 8.3 FAT12 names, upper case).
; ==================================================================
BITS 16
%INCLUDE "mikedev.inc"
ORG 32768

    jmp start
%INCLUDE "cyberneon_palette.inc"

; ---- layout and memory map ---------------------------------------
HORIZON   equ 120            ; y of the horizon line
FONTBUF   equ 0D000h         ; copy of the BIOS 8x8 font (1 KB)
STUB      equ 05000h         ; chain-loader stub is copied here
NAMEBUF   equ 0F180h         ; file name of the app to start
STATE     equ 0F1F0h         ; [0] magic, [1] selected icon
MAGIC     equ 0A5h
NAPPS     equ 7              ; icons in the dock (last one = EXIT)

; ---- extra palette slots (the first 16 come from the .inc) -------
P_SKY     equ 16             ; 16..31  sky gradient
P_GRID    equ 32             ; 32..38  grid lines (pulse sweeps over them)
P_STARA   equ 40             ; twinkling stars
P_STARB   equ 41
P_PULSE   equ 42             ; horizon glow / selection frame (pulses)
P_LED     equ 43             ; status LED
P_SUN     equ 48             ; 48..53  sun gradient

; ---- tiny drawing macros -----------------------------------------
%macro RECT 5                ; x, y, w, h, colour
    mov ax, %1
    mov bx, %2
    mov cx, %3
    mov dx, %4
    mov si, %5
    call fill_rect
%endmacro

%macro TXT 5                 ; x, y, colour, scale, string
    mov word [tx], %1
    mov word [ty], %2
    mov word [tc], %3
    mov word [ts], %4
    mov si, %5
    call draw_text
%endmacro

; ==================================================================
; START
; ==================================================================
start:
    cld
    mov ax, 0013h
    int 10h
    call load_font
    call setup_palette

    mov byte [sel], 0
    cmp byte [STATE], MAGIC          ; coming back from another app?
    jne .fresh
    mov al, [STATE+1]
    cmp al, NAPPS
    jae .fresh
    mov [sel], al
.fresh:
    mov byte [STATE], 0
    mov byte [lastsec], 0FFh

    call draw_scene
    call draw_title
    call draw_panel
    call draw_dock
    call draw_bottom
    call draw_topbar
    call animate

main_loop:
    call update_clock
    mov ax, 1                        ; 1/10 s per frame
    call os_pause
    call animate
    cmp byte [msgtimer], 0
    je .nomsg
    dec byte [msgtimer]
    jnz .nomsg
    call draw_bottom                 ; message time is over
.nomsg:
    call os_check_for_key
    test ax, ax
    jz main_loop
    cmp al, 27
    je quit
    cmp al, 'q'
    je quit
    cmp al, 'Q'
    je quit
    cmp al, 13
    je launch
    cmp ah, 48h                      ; up arrow
    je .up
    cmp ah, 50h                      ; down arrow
    je .down
    cmp al, '1'                      ; keys 1..7 jump to an icon
    jb main_loop
    cmp al, '0'+NAPPS
    ja main_loop
    sub al, '1'
    mov [sel], al
    jmp .changed
.up:
    cmp byte [sel], 0
    je .wrapup
    dec byte [sel]
    jmp .changed
.wrapup:
    mov byte [sel], NAPPS-1
    jmp .changed
.down:
    inc byte [sel]
    cmp byte [sel], NAPPS
    jb .changed
    mov byte [sel], 0
.changed:
    mov byte [msgtimer], 0
    call draw_dock
    call draw_bottom
    jmp main_loop

quit:
    mov ax, 0003h                    ; back to the normal text screen
    int 10h
    ret

; ==================================================================
; LAUNCH: start another .BIN and return to the desktop afterwards
; ==================================================================
launch:
    xor bx, bx
    mov bl, [sel]
    cmp bl, NAPPS-1                  ; last icon = EXIT
    je quit
    shl bx, 1
    mov ax, [app_files+bx]
    mov [fptr], ax
    call os_file_exists              ; carry clear if the file exists
    jc .missing

    mov si, [fptr]                   ; copy the file name next to the stub
    mov di, NAMEBUF
.cp:
    lodsb
    stosb
    test al, al
    jnz .cp

    mov byte [STATE], MAGIC          ; remember the selected icon
    mov al, [sel]
    mov [STATE+1], al
    mov ax, 0003h                    ; clean text screen for the app
    int 10h
    mov si, stub_src                 ; copy the stub out of the way ...
    mov di, STUB
    mov cx, stub_end - stub_src
    rep movsb
    jmp STUB                         ; ... and run it

.missing:
    mov byte [msgtimer], 20          ; 2 seconds
    RECT 0, 188, 320, 12, C_PANEL
    RECT 0, 188, 320, 1, C_ORANGE
    TXT 6, 191, C_ORANGE, 1, s_nf
    mov si, [fptr]
    call draw_text
    jmp main_loop

; ==================================================================
; ANIMATION (palette cycling - no redrawing needed)
; ==================================================================
animate:
    pusha
    inc byte [tick]

    ; intensity: triangle wave 0..4 from tick (0,1,2,3,4,3,2,1)
    mov al, [tick]
    and al, 7
    cmp al, 4
    jbe .t
    mov ah, 8
    sub ah, al
    mov al, ah
.t:
    mov [inten], al

    ; horizon glow / selection frame: pink <-> bright pink
    mov al, [inten]
    mov bl, 5
    mul bl
    add al, 42
    mov dh, al                       ; red   42..62
    mov al, [inten]
    shl al, 1
    mov ch, al                       ; green 0..8
    mov al, [inten]
    shl al, 2
    add al, 40
    mov cl, al                       ; blue  40..56
    mov bx, P_PULSE
    call set_dac

    ; status LED: green breathing
    mov al, [inten]
    mov bl, 7
    mul bl
    add al, 34
    mov ch, al
    xor dh, dh
    mov cl, 8
    mov bx, P_LED
    call set_dac

    ; grid: a bright pulse sweeps from the horizon towards the viewer
    mov al, [tick]
    shr al, 1
    xor ah, ah
    mov bl, 7
    div bl                           ; AH = 0..6
    mov [gcur], ah
    mov byte [gk], 0
.g:
    mov dh, 10                       ; dim
    mov ch, 2
    mov cl, 18
    mov al, [gk]
    cmp al, [gcur]
    jne .notcur
    mov dh, 2                        ; bright cyan
    mov ch, 47
    mov cl, 49
    jmp .setg
.notcur:
    mov ah, [gcur]                   ; previous line = trail
    add ah, 6
    cmp ah, 7
    jb .p
    sub ah, 7
.p:
    cmp al, ah
    jne .setg
    mov dh, 28                       ; violet trail
    mov ch, 7
    mov cl, 36
.setg:
    xor bx, bx
    mov bl, [gk]
    add bx, P_GRID
    call set_dac
    inc byte [gk]
    cmp byte [gk], 7
    jb .g

    ; stars twinkle every 4 frames
    test byte [tick], 3
    jnz .done
    mov al, [tick]
    shr al, 2
    and al, 1
    jz .sa
    mov bx, P_STARA
    mov dh, 18
    mov ch, 18
    mov cl, 28
    call set_dac
    mov bx, P_STARB
    mov dh, 53
    mov ch, 53
    mov cl, 53
    call set_dac
    jmp .done
.sa:
    mov bx, P_STARA
    mov dh, 53
    mov ch, 53
    mov cl, 53
    call set_dac
    mov bx, P_STARB
    mov dh, 18
    mov ch, 18
    mov cl, 28
    call set_dac
.done:
    popa
    ret

; BX = palette index, DH = red, CH = green, CL = blue (0..63)
set_dac:
    push ax
    mov ax, 1010h
    int 10h
    pop ax
    ret

; ==================================================================
; CLOCK
; ==================================================================
update_clock:
    pusha
    mov ah, 02h                      ; BIOS real-time clock
    int 1Ah                          ; CH=hours CL=minutes DH=seconds (BCD)
    jc .done
    cmp dh, [lastsec]
    je .done
    mov [lastsec], dh
    mov di, timebuf
    mov al, ch
    call bcd_out
    mov al, ':'
    stosb
    mov al, cl
    call bcd_out
    mov al, ':'
    stosb
    mov al, dh
    call bcd_out
    mov byte [di], 0
    call draw_time
.done:
    popa
    ret

bcd_out:                             ; AL = BCD byte -> two characters at ES:DI
    push ax
    shr al, 4
    add al, '0'
    stosb
    pop ax
    and al, 0Fh
    add al, '0'
    stosb
    ret

draw_time:
    pusha
    RECT 178, 141, 134, 19, C_PANEL
    TXT 184, 144, C_CYAN, 2, timebuf
    popa
    ret

; ==================================================================
; SCENE (wallpaper)
; ==================================================================
draw_scene:
    pusha

    ; --- sky: 16 bands of 7 rows
    mov byte [gk], 0
.sky:
    xor ax, ax
    mov al, [gk]
    mov bx, 7
    mul bx
    add ax, 12
    mov [sy], ax
    xor ax, ax
    mov al, [gk]
    add ax, P_SKY
    mov [colv], ax
    xor ax, ax
    mov bx, [sy]
    mov cx, 320
    mov dx, 7
    mov si, [colv]
    call fill_rect
    inc byte [gk]
    cmp byte [gk], 16
    jb .sky

    ; --- stars
    mov word [seed], 1337h
    mov word [cnt], 70
.star:
    call rand
    xor dx, dx
    mov bx, 288
    div bx
    add dx, 32
    mov [sx], dx
    call rand
    xor dx, dx
    mov bx, 84
    div bx
    add dx, 14
    mov bx, dx
    mov ax, [sx]
    mov si, P_STARA
    test word [cnt], 1
    jz .sc
    mov si, P_STARB
.sc:
    call plot
    dec word [cnt]
    jnz .star

    call draw_sun
    call draw_mountains

    ; --- ground
    RECT 0, HORIZON, 320, 68, C_NAVY
    call draw_grid

    ; --- neon horizon line
    RECT 0, 118, 320, 1, P_PULSE
    RECT 0, 119, 320, 1, C_WHITE
    RECT 0, 120, 320, 1, P_PULSE
    RECT 0, 121, 320, 1, C_VIOLET
    popa
    ret

; striped synthwave sun (half circle, radius 36, centre x=232)
draw_sun:
    pusha
    mov word [sdy], -36
.row:
    mov ax, [sdy]
    imul ax                          ; DX:AX = dy*dy
    mov bx, 1296                     ; r*r
    sub bx, ax
    xor cx, cx                       ; half width
.sq:
    mov ax, cx
    inc ax
    mul ax
    cmp ax, bx
    ja .gotw
    inc cx
    jmp .sq
.gotw:
    mov ax, 119
    add ax, [sdy]
    mov [sy], ax                     ; y of this row
    cmp ax, 100                      ; slits in the lower part
    jb .draw
    sub ax, 100
    xor dx, dx
    mov bx, 6
    div bx
    cmp dx, 4
    jae .next
.draw:
    mov ax, [sy]
    sub ax, 83
    xor dx, dx
    mov bx, 6
    div bx                           ; 0..5 colour step
    add ax, P_SUN
    mov si, ax
    mov ax, 232
    sub ax, cx
    mov bx, [sy]
    shl cx, 1
    inc cx
    mov dx, 1
    call fill_rect
.next:
    inc word [sdy]
    cmp word [sdy], 0
    jl .row
    popa
    ret

; skyline from control points (x, height); edit mtn_pts to reshape it
draw_mountains:
    pusha
    mov si, mtn_pts
.seg:
    mov ax, [si]
    mov bx, [si+2]
    mov cx, [si+4]
    mov dx, [si+6]
    cmp cx, 0FFFFh
    je .done
    mov [mx0], ax
    mov [mh0], bx
    sub cx, ax
    mov [mw], cx
    sub dx, bx
    mov [mdh], dx
    mov word [mi], 0
.col:
    mov ax, [mdh]
    imul word [mi]                   ; DX:AX = dh * i
    idiv word [mw]                   ; AX = dh * i / w
    add ax, [mh0]
    mov [mh], ax
    mov ax, [mx0]
    add ax, [mi]
    mov [mxx], ax
    call mtn_column
    inc word [mi]
    mov ax, [mi]
    cmp ax, [mw]
    jb .col
    add si, 4
    jmp .seg
.done:
    popa
    ret

mtn_column:                          ; one column: [mxx], height [mh]
    pusha
    push es
    mov ax, 0A000h
    mov es, ax
    mov bx, HORIZON
    sub bx, [mh]
    mov di, bx
    shl di, 6
    shl bx, 8
    add di, bx
    add di, [mxx]
    mov cx, [mh]
    xor bx, bx                       ; row index
    xor dx, dx                       ; contour counter
.r:
    mov al, C_PANEL
    test dl, dl
    jnz .chk
    mov al, C_DBLUE                  ; contour line every 6 rows
.chk:
    test bx, bx
    jnz .put
    mov al, C_VIOLET                 ; rim light on the ridge
.put:
    mov [es:di], al
    add di, 320
    inc bx
    inc dl
    cmp dl, 6
    jb .nw
    xor dl, dl
.nw:
    loop .r
    pop es
    popa
    ret

; perspective grid on the ground
draw_grid:
    pusha
    mov word [vi], 0                 ; horizontal lines (palette-cycled)
.h:
    mov bx, [vi]
    shl bx, 1
    mov bx, [gridy+bx]
    mov ax, [vi]
    add ax, P_GRID
    mov si, ax
    xor ax, ax
    mov cx, 320
    mov dx, 1
    call fill_rect
    inc word [vi]
    cmp word [vi], 7
    jb .h

    mov word [vi], 0                 ; lines running to the vanishing point
.v:
    mov bx, [vi]
    shl bx, 1
    mov ax, [vlines+bx]
    sub ax, 160
    mov [vdx], ax
    mov word [vxp], 160
    mov word [vy], 121
.vr:
    mov ax, [vdx]
    mov bx, [vy]
    sub bx, 120
    imul bx                          ; (xb-160) * (y-120)
    mov bx, 67
    idiv bx
    add ax, 160                      ; x on this row
    mov bx, [vxp]
    mov [vxp], ax
    cmp ax, bx                       ; span between previous and this x
    jge .ord
    xchg ax, bx
.ord:                                ; AX = right end, BX = left end
    cmp ax, 0
    jl .skip
    cmp bx, 319
    jg .skip
    cmp bx, 0
    jge .l
    xor bx, bx
.l:
    cmp ax, 319
    jle .r
    mov ax, 319
.r:
    sub ax, bx
    inc ax
    mov cx, ax                       ; width
    mov ax, bx                       ; x
    mov bx, [vy]
    mov dx, 1
    mov si, C_VIOLET
    call fill_rect
.skip:
    inc word [vy]
    cmp word [vy], 188
    jb .vr
    inc word [vi]
    cmp word [vi], 11
    jb .v
    popa
    ret

rand:                                ; AX = next pseudo-random number
    push dx
    mov ax, [seed]
    mov dx, 25173
    mul dx
    add ax, 13849
    mov [seed], ax
    pop dx
    ret

; ==================================================================
; HUD: title, top bar, clock panel, dock, bottom bar
; ==================================================================
draw_title:
    pusha
    TXT 46, 23, P_PULSE, 3, s_title        ; pink "glitch" copy
    TXT 44, 22, C_CYAN, 3, s_title
    TXT 44, 50, C_CYAN, 1, s_sub1
    TXT 44, 61, C_WHITE, 1, s_sub2
    popa
    ret

draw_topbar:
    pusha
    RECT 0, 0, 320, 11, C_PANEL
    RECT 0, 11, 320, 1, C_CYAN
    TXT 6, 2, C_CYAN, 1, s_top
    RECT 198, 3, 5, 5, P_LED
    TXT 210, 2, C_GREEN, 1, s_secure
    popa
    ret

draw_panel:                          ; static part of the clock panel
    pusha
    RECT 176, 138, 138, 48, C_VIOLET
    RECT 177, 139, 136, 46, C_PANEL
    RECT 184, 161, 120, 1, C_DBLUE
    mov bx, datebuf
    call os_get_date_string
    TXT 184, 165, C_CYAN, 1, datebuf
    TXT 184, 175, C_WHITE, 1, s_ram
    int 12h                          ; AX = conventional memory in KB
    call os_int_to_string
    mov si, ax
    call draw_text
    mov si, s_k
    call draw_text
    popa
    ret

draw_dock:
    pusha
    RECT 0, 12, 32, 176, C_PANEL
    RECT 31, 12, 1, 176, C_VIOLET
    mov byte [gk], 0
.i:
    xor ax, ax
    mov al, [gk]
    mov bx, 24
    mul bx
    add ax, 14
    mov [sy], ax                     ; top of this slot
    mov word [dc1], C_VIOLET         ; shadow colour
    mov word [dc2], C_CYAN           ; icon colour
    mov al, [gk]
    cmp al, [sel]
    jne .icon
    mov ax, 4                        ; selected: pulsing frame
    mov bx, [sy]
    mov cx, 24
    mov dx, 24
    mov si, P_PULSE
    call fill_rect
    mov ax, 5
    mov bx, [sy]
    inc bx
    mov cx, 22
    mov dx, 22
    mov si, C_DBLUE
    call fill_rect
    mov word [dc1], P_PULSE
    mov word [dc2], C_WHITE
.icon:
    xor bx, bx
    mov bl, [gk]
    shl bx, 1
    mov di, [iconptr+bx]
    mov ax, 9                        ; shadow, offset by 1 pixel
    mov bx, [sy]
    add bx, 5
    mov si, [dc1]
    call draw_icon
    mov ax, 8                        ; icon on top
    mov bx, [sy]
    add bx, 4
    mov si, [dc2]
    call draw_icon
    inc byte [gk]
    cmp byte [gk], NAPPS
    jb .i
    popa
    ret

draw_bottom:
    pusha
    RECT 0, 188, 320, 12, C_PANEL
    RECT 0, 188, 320, 1, C_VIOLET
    TXT 6, 191, P_PULSE, 1, s_gt
    mov word [tc], C_CYAN
    xor bx, bx
    mov bl, [sel]
    shl bx, 1
    mov si, [app_names+bx]
    call draw_text
    TXT 178, 191, C_LBLUE, 1, s_hint
    popa
    ret

; ==================================================================
; DRAWING PRIMITIVES (VGA mode 13h, video memory at A000h)
; ==================================================================
; fill_rect: AX = x, BX = y, CX = width, DX = height, SI = colour
fill_rect:
    pusha
    push es
    mov di, bx
    shl di, 6
    shl bx, 8
    add di, bx
    add di, ax                       ; DI = y*320 + x
    mov ax, 0A000h
    mov es, ax
    mov ax, si                       ; AL = colour
    mov bx, cx
    test dx, dx
    jz .done
.row:
    push di
    mov cx, bx
    rep stosb
    pop di
    add di, 320
    dec dx
    jnz .row
.done:
    pop es
    popa
    ret

; plot: AX = x, BX = y, SI = colour
plot:
    pusha
    push es
    mov di, bx
    shl di, 6
    shl bx, 8
    add di, bx
    add di, ax
    mov ax, 0A000h
    mov es, ax
    mov ax, si
    mov [es:di], al
    pop es
    popa
    ret

; copy the BIOS 8x8 ROM font (characters 0-127) into our own memory
load_font:
    pusha
    push ds
    push es
    mov ax, 1130h
    mov bh, 3
    int 10h                          ; ES:BP = ROM 8x8 font
    push es
    pop ds                           ; DS = font segment
    pop es                           ; ES = our segment again
    mov si, bp
    mov di, FONTBUF
    mov cx, 512
    cld
    rep movsw
    pop ds
    popa
    ret

; draw_char: AL = character; uses [tx] [ty] [tc] colour [ts] scale
draw_char:
    pusha
    xor ah, ah
    and al, 7Fh
    shl ax, 3
    add ax, FONTBUF
    mov di, ax
    mov word [crow], 0
.row:
    mov al, [di]
    inc di
    mov [cbits], al
    mov word [ccol], 0
.col:
    shl byte [cbits], 1
    jnc .skip
    mov ax, [ccol]
    mul word [ts]
    add ax, [tx]
    push ax
    mov ax, [crow]
    mul word [ts]
    add ax, [ty]
    mov bx, ax
    pop ax
    mov cx, [ts]
    mov dx, cx
    mov si, [tc]
    call fill_rect
.skip:
    inc word [ccol]
    cmp word [ccol], 8
    jb .col
    inc word [crow]
    cmp word [crow], 8
    jb .row
    mov ax, [ts]
    shl ax, 3
    add [tx], ax                     ; move to the next character cell
    popa
    ret

; draw_text: SI = zero-terminated string, same variables as draw_char
draw_text:
    pusha
.next:
    lodsb
    test al, al
    jz .done
    call draw_char
    jmp .next
.done:
    popa
    ret

; draw_icon: DI = 16x16 one-bit bitmap (32 bytes), AX = x, BX = y, SI = colour
draw_icon:
    pusha
    mov [ix], ax
    mov [iy], bx
    mov [ic], si
    mov word [irow], 0
.row:
    mov dx, [di]
    add di, 2
    mov word [icol], 0
.col:
    shl dx, 1
    jnc .skip
    mov ax, [ix]
    add ax, [icol]
    mov bx, [iy]
    add bx, [irow]
    mov si, [ic]
    call plot
.skip:
    inc word [icol]
    cmp word [icol], 16
    jb .col
    inc word [irow]
    cmp word [irow], 16
    jb .row
    popa
    ret

; ==================================================================
; PALETTE SETUP
; ==================================================================
setup_palette:
    pusha
    mov ax, 1012h                    ; load the 16 neon colours
    xor bx, bx
    mov cx, 16
    mov dx, cyber_pal
    int 10h

    mov byte [gk], 0                 ; sky gradient: navy -> violet-pink
.sky:
    mov al, [gk]
    mov bl, 3
    mul bl
    add al, 2
    mov dh, al
    mov al, [gk]
    shr al, 2
    mov ch, al
    mov al, [gk]
    shl al, 1
    add al, 7
    mov cl, al
    xor bx, bx
    mov bl, [gk]
    add bx, P_SKY
    call set_dac
    inc byte [gk]
    cmp byte [gk], 16
    jb .sky

    mov byte [gk], 0                 ; sun gradient: yellow -> hot pink
.sun:
    mov al, [gk]
    mov bl, 7
    mul bl
    mov ah, 50
    sub ah, al
    mov ch, ah
    mov al, [gk]
    mov bl, 8
    mul bl
    add al, 10
    mov cl, al
    mov dh, 63
    xor bx, bx
    mov bl, [gk]
    add bx, P_SUN
    call set_dac
    inc byte [gk]
    cmp byte [gk], 7
    jb .sun
    popa
    ret

; ==================================================================
; CHAIN LOADER STUB
; Programs are loaded at 32768, exactly where this desktop lives, so
; the desktop cannot load them itself. The stub is copied to STUB
; (F000h), loads and runs the app, and when the app returns it loads
; this desktop (CYBERDSK.BIN) again. It must use absolute addresses
; only, because it runs from a different place than where it was built.
; ==================================================================
stub_src:
    mov ax, NAMEBUF                  ; the app
    mov cx, 32768
    mov bx, os_load_file
    call bx
    jc .back                         ; not loadable: just return
    ; Follow the GMU OS command-line application convention.
    cld
    xor ax, ax
    xor bx, bx
    xor cx, cx
    xor dx, dx
    xor si, si                    ; zero = no parameters; open editor file selector
    xor di, di

    ; Save the desktop launcher's original stack pointer.
    mov word [STUB + (stub_saved_sp - stub_src)], sp

    call word [STUB + (stub_app_entry - stub_src)]

    ; Restore the original stack after the application returns.
    mov sp, [STUB + (stub_saved_sp - stub_src)]
    cld
.back:
    mov ax, STUB + (stub_self - stub_src)
    mov cx, 32768
    mov bx, os_load_file
    call bx                          ; reload the desktop ...
    mov bx, 32768
    jmp bx                           ; ... and start it again
stub_self db 'CYBERDSK.BIN', 0
stub_params db 0
stub_app_entry dw 32768
stub_saved_sp dw 0
stub_end:

; ==================================================================
; APPS - edit these tables to change what the icons start
; ==================================================================
app_names dw n0, n1, n2, n3, n4, n5, n6
app_files dw f0, f1, f2, f3, f4, f5, f6
n0 db 'TERMINAL', 0
n1 db 'GMU INFO', 0
n2 db 'FILE MANAGER', 0
n3 db 'MONITOR', 0
n4 db 'PONG', 0
n5 db 'EDITOR', 0
n6 db 'EXIT TO MENU', 0
f0 db 'TERMINAL.BIN', 0
f1 db 'GMUINFO.BIN', 0
f2 db 'FILEMAN.BIN', 0
f3 db 'MONITOR.BIN', 0
f4 db 'PONG.BIN', 0
f5 db 'EDIT.BIN', 0
f6 db 0

iconptr dw ic_terminal, ic_control, ic_sentinel, ic_corewatch, ic_trace, ic_resq, ic_power

; skyline control points: x, height (the list ends with FFFFh)
mtn_pts dw   0,20,  30,34,  55,18,  90,46, 120,22, 150,30, 180,16
        dw 205,8, 262,8, 290,34, 320,16, 0FFFFh,0

; y of the 7 horizontal grid lines and x (at the bottom edge) of the
; 11 lines that run to the vanishing point at (160,120)
gridy  dw 123, 127, 132, 139, 149, 164, 184
vlines dw -240, -160, -80, 0, 80, 160, 240, 320, 400, 480, 560

; ---- text ---------------------------------------------------------
s_title  db 'GMU OS', 0
s_sub1   db 'CYBERPUNK EDITION', 0
s_sub2   db 'SECURITY OPERATIONS CONSOLE', 0
s_top    db 'GMU OS // CYBERPUNK', 0
s_secure db 'SYSTEM SECURE', 0
s_ram    db 'RAM ', 0
s_k      db 'K', 0
s_gt     db '> ', 0
s_hint   db 'ENTER=OPEN Q=EXIT', 0
s_nf     db 'NOT FOUND: ', 0

; ---- icons: 16x16, one bit per pixel, 1 = lit ---------------------
ic_terminal:
    dw 0000_0000_0000_0000b   ; ................
    dw 0000_0000_0000_0000b   ; ................
    dw 0111_1111_1111_1110b   ; .##############.
    dw 0100_0000_0000_0010b   ; .#............#.
    dw 0111_1111_1111_1110b   ; .##############.
    dw 0100_0000_0000_0010b   ; .#............#.
    dw 0100_0000_0000_0010b   ; .#............#.
    dw 0100_1000_0000_0010b   ; .#..#.........#.
    dw 0100_0100_0000_0010b   ; .#...#........#.
    dw 0100_0010_0000_0010b   ; .#....#.......#.
    dw 0100_0100_0000_0010b   ; .#...#........#.
    dw 0100_1000_1111_0010b   ; .#..#...####..#.
    dw 0100_0000_0000_0010b   ; .#............#.
    dw 0111_1111_1111_1110b   ; .##############.
    dw 0000_0000_0000_0000b   ; ................
    dw 0000_0000_0000_0000b   ; ................
ic_control:
    dw 0000_0000_0000_0000b   ; ................
    dw 0000_0011_1100_0000b   ; ......####......
    dw 0000_1001_1001_0000b   ; ....#..##..#....
    dw 0001_1001_1001_1000b   ; ...##..##..##...
    dw 0011_1111_1111_1100b   ; ..############..
    dw 0000_1100_0011_0000b   ; ....##....##....
    dw 0100_1000_0001_0010b   ; .#..#......#..#.
    dw 0111_1000_0001_1110b   ; .####......####.
    dw 0111_1000_0001_1110b   ; .####......####.
    dw 0100_1000_0001_0010b   ; .#..#......#..#.
    dw 0000_1100_0011_0000b   ; ....##....##....
    dw 0011_1111_1111_1100b   ; ..############..
    dw 0001_1001_1001_1000b   ; ...##..##..##...
    dw 0000_1001_1001_0000b   ; ....#..##..#....
    dw 0000_0011_1100_0000b   ; ......####......
    dw 0000_0000_0000_0000b   ; ................
ic_sentinel:
    dw 0000_0000_0000_0000b   ; ................
    dw 0000_0000_0000_0000b   ; ................
    dw 0011_1111_1111_1100b   ; ..############..
    dw 0010_0000_0000_0100b   ; ..#..........#..
    dw 0010_0000_0000_0100b   ; ..#..........#..
    dw 0010_0000_0010_0100b   ; ..#.......#..#..
    dw 0010_0000_0100_0100b   ; ..#......#...#..
    dw 0010_0100_1000_0100b   ; ..#..#..#....#..
    dw 0010_0010_1000_0100b   ; ..#...#.#....#..
    dw 0001_0001_0000_1000b   ; ...#...#....#...
    dw 0000_1000_0001_0000b   ; ....#......#....
    dw 0000_0100_0010_0000b   ; .....#....#.....
    dw 0000_0010_0100_0000b   ; ......#..#......
    dw 0000_0001_1000_0000b   ; .......##.......
    dw 0000_0000_0000_0000b   ; ................
    dw 0000_0000_0000_0000b   ; ................
ic_corewatch:
    dw 0000_0000_0000_0000b   ; ................
    dw 0000_0000_0000_0000b   ; ................
    dw 0000_0101_1010_0000b   ; .....#.##.#.....
    dw 0000_0101_1010_0000b   ; .....#.##.#.....
    dw 0000_1111_1111_0000b   ; ....########....
    dw 0011_1000_0001_1100b   ; ..###......###..
    dw 0000_1011_1101_0000b   ; ....#.####.#....
    dw 0011_1011_1101_1100b   ; ..###.####.###..
    dw 0011_1011_1101_1100b   ; ..###.####.###..
    dw 0000_1011_1101_0000b   ; ....#.####.#....
    dw 0011_1000_0001_1100b   ; ..###......###..
    dw 0000_1111_1111_0000b   ; ....########....
    dw 0000_0101_1010_0000b   ; .....#.##.#.....
    dw 0000_0101_1010_0000b   ; .....#.##.#.....
    dw 0000_0000_0000_0000b   ; ................
    dw 0000_0000_0000_0000b   ; ................
ic_trace:
    dw 0000_0000_0000_0000b   ; ................
    dw 0000_0111_1110_0000b   ; .....######.....
    dw 0000_1100_0011_0000b   ; ....##....##....
    dw 0001_0001_0000_1000b   ; ...#...#....#...
    dw 0010_0001_0000_0100b   ; ..#....#.....#..
    dw 0110_0001_0000_0110b   ; .##....#.....##.
    dw 0100_0001_0000_0010b   ; .#.....#......#.
    dw 0100_0001_0000_0010b   ; .#.....#......#.
    dw 0100_0000_1111_0010b   ; .#......####..#.
    dw 0100_0000_0000_0010b   ; .#............#.
    dw 0110_0000_0000_0110b   ; .##..........##.
    dw 0010_0000_0000_0100b   ; ..#..........#..
    dw 0001_0000_0000_1000b   ; ...#........#...
    dw 0000_1100_0011_0000b   ; ....##....##....
    dw 0000_0111_1110_0000b   ; .....######.....
    dw 0000_0000_0000_0000b   ; ................
ic_resq:
    dw 0000_0000_0000_0000b   ; ................
    dw 0000_0111_1110_0000b   ; .....######.....
    dw 0001_1100_0011_1000b   ; ...###....###...
    dw 0011_0000_0000_1100b   ; ..##........##..
    dw 0010_0001_1000_0100b   ; ..#....##....#..
    dw 0110_0001_1000_0110b   ; .##....##....##.
    dw 0100_0001_1000_0010b   ; .#.....##.....#.
    dw 0100_1111_1111_0010b   ; .#..########..#.
    dw 0100_1111_1111_0010b   ; .#..########..#.
    dw 0100_0001_1000_0010b   ; .#.....##.....#.
    dw 0110_0001_1000_0110b   ; .##....##....##.
    dw 0010_0001_1000_0100b   ; ..#....##....#..
    dw 0011_0000_0000_1100b   ; ..##........##..
    dw 0001_1100_0011_1000b   ; ...###....###...
    dw 0000_0111_1110_0000b   ; .....######.....
    dw 0000_0000_0000_0000b   ; ................
ic_power:
    dw 0000_0000_0000_0000b   ; ................
    dw 0000_0001_1000_0000b   ; .......##.......
    dw 0000_1101_1011_0000b   ; ....##.##.##....
    dw 0001_1001_1001_1000b   ; ...##..##..##...
    dw 0011_0001_1000_1100b   ; ..##...##...##..
    dw 0010_0001_1000_0100b   ; ..#....##....#..
    dw 0110_0001_1000_0110b   ; .##....##....##.
    dw 0100_0001_1000_0010b   ; .#.....##.....#.
    dw 0100_0000_0000_0010b   ; .#............#.
    dw 0110_0000_0000_0110b   ; .##..........##.
    dw 0010_0000_0000_0100b   ; ..#..........#..
    dw 0011_0000_0000_1100b   ; ..##........##..
    dw 0001_1000_0001_1000b   ; ...##......##...
    dw 0000_1110_0111_0000b   ; ....###..###....
    dw 0000_0011_1100_0000b   ; ......####......
    dw 0000_0000_0000_0000b   ; ................

; ---- variables ----------------------------------------------------
tx dw 0
ty dw 0
tc dw 0
ts dw 1
ix dw 0
iy dw 0
ic dw 0
irow dw 0
icol dw 0
crow dw 0
ccol dw 0
sdy dw 0
sy dw 0
sx dw 0
cnt dw 0
colv dw 0
dc1 dw 0
dc2 dw 0
vi dw 0
vy dw 0
vdx dw 0
vxp dw 0
mx0 dw 0
mh0 dw 0
mw dw 0
mdh dw 0
mi dw 0
mh dw 0
mxx dw 0
fptr dw 0
seed dw 1337h
cbits db 0
sel db 0
tick db 0
inten db 0
gcur db 0
gk db 0
lastsec db 0FFh
msgtimer db 0
timebuf times 10 db 0
datebuf times 12 db 0

%if ($ - $$) > 20000
%error "CYBERDSK is too big - it would overlap the font buffer"
%endif

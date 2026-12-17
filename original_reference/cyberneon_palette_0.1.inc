; ==================================================================
; cyberneon_palette.inc - Cyberpunk Neon colours for VGA mode 13h
; Palette source: Cyberpunk Neon by Roboron (github.com/Roboron3042/Cyberpunk-Neon)
; Licence of the original palette repo: CC BY-SA 4.0 - keep this credit line
; Values are the repo's hex colours scaled from 0-255 to the VGA DAC's 0-63.
; ==================================================================

; palette indexes (use these in your drawing code)
C_NAVY     equ 0     ; #000B1E  background
C_PANEL    equ 1     ; #091833  panels, dock
C_DBLUE    equ 2     ; #123E7C  buttons, tiles
C_LBLUE    equ 3     ; #1C61C2  bright blue accent
C_VIOLET   equ 4     ; #711C91  borders, focus
C_CYAN     equ 5     ; #0ABDC6  main text and icons
C_MAGENTA  equ 6     ; #D300C4  terminal magenta
C_PINK     equ 7     ; #EA00D9  active / selected
C_WHITE    equ 8     ; #D7D7D5  soft white text
C_RED      equ 9     ; #FF0000  THREAT
C_ORANGE   equ 10    ; #F57800  WARNING
C_GREEN    equ 11    ; #00FF00  SAFE / OK
C_GLOW1    equ 12    ; spare slots for glow / gradient steps
C_GLOW2    equ 13
C_GLOW3    equ 14
C_BLACK    equ 15

; load it with: mov ax, 1012h / xor bx, bx / mov cx, 16 / mov dx, cyber_pal / int 10h
cyber_pal:
    db  0,  3,  7      ; 0  navy
    db  2,  6, 13      ; 1  panel
    db  4, 15, 31      ; 2  deep blue
    db  7, 24, 48      ; 3  light blue
    db 28,  7, 36      ; 4  violet
    db  2, 47, 49      ; 5  cyan
    db 52,  0, 48      ; 6  magenta
    db 58,  0, 54      ; 7  hot pink
    db 53, 53, 53      ; 8  soft white
    db 63,  0,  0      ; 9  red
    db 61, 30,  0      ; 10 orange
    db  0, 63,  0      ; 11 green
    db 14,  0, 20      ; 12 glow step 1 (dark violet)
    db 30,  0, 30      ; 13 glow step 2
    db 45,  0, 42      ; 14 glow step 3 (towards pink)
    db  0,  0,  0      ; 15 black

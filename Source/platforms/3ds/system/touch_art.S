.section .rodata
.balign 4
.global touch_art
touch_art:
#ifdef WW_GAMEPAD_HD
.incbin "gamepad.dat"
#else
.incbin "touch.dat"
#endif
#ifdef WW_HD_LIGHT
.balign 4
.global hd_light
hd_light:
.incbin "hd_light.dat"
#endif
#ifdef WW_HD_TINTS
.balign 8
.global hd_tints
hd_tints:
.incbin "hd_tints.dat"
#endif
#ifdef WW_OPENING_PAGE
.balign 4
.global opening_art
opening_art:
.incbin "opening.dat"
#endif

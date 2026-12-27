@ The program for the 3DS's sound chip, as bytes in the program (Source/dsp, built by Tools/dsp/build.sh).
    .section .rodata.ww_chip, "a", %progbits
    .balign 16
    .global ww_chip, ww_chip_end
ww_chip:
    .incbin "game.cdc"
ww_chip_end:
    .balign 4

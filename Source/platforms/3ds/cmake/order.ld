/* What the training saw running often lies together, so that it shares the instruction cache's lines and the few pages
   the processor remembers. What it never saw running is out of the way in front. Added to libctru's 3dsx.ld.
   The console starts every program at its first byte: that has to stay crt0. */
.text : {
    KEEP(*(.crt0))
    *(.text.unlikely .text.unlikely.* .text.startup .text.startup.* .text.exit .text.exit.*)
    *(.text.hot .text.hot.*)
}

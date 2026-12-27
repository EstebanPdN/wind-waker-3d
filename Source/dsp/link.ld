/* SPDX-License-Identifier: BSD-2-Clause */
/* Program at 0, data at 0x10000000 (after OpenDSP's). */
OUTPUT_FORMAT("elf32-teak", "elf32-teak", "elf32-teak")
OUTPUT_ARCH(teak)
ENTRY(_start)
PHDRS { prog PT_LOAD; data PT_LOAD; ydata PT_LOAD; ybss PT_LOAD; }
SECTIONS
{
    . = 0x0;
    .text : { KEEP(*(.text.start)) *(.text*) } :prog

    /* words 0x0000 stack, 0x0800 pipes, 0x0D00 mailboxes, 0x1000 globals */
    . = 0x10000000 + 0x1000 * 2;
    .rodata : ALIGN(4) { *(.rodata*) } :data
    .sleep_data : ALIGN(4) {
        __sleep_start = .;
        mixer.o(.data .bss COMMON)
        . = ALIGN(4);
        __sleep_end = .;
    } :data
    .data   : ALIGN(4) { *(.data*) } :data
    .bss    : ALIGN(4) { *(.bss* COMMON) } :data
    ASSERT(. <= 0x10000000 + 0x6A00 * 2, "X memory overflow: the game's results at 0x6A00, output buffers at 0x7000")

    /* Y memory from word 0xC000; the game's tables and list from 0xDC00 (game_protocol.h) */
    . = 0x10000000 + 0xC000 * 2;
    .ydata  : ALIGN(4) { *(.yrodata*) *(.ydata*) } :ydata
    .ybss (NOLOAD) : ALIGN(4) { *(.ybss*) } :ybss
    ASSERT(. <= 0x10000000 + 0xDC00 * 2, "Y memory overflow")
    ASSERT(SIZEOF(.text) <= 0x40000, "Program RAM overflow")

    /DISCARD/ : { *(.comment) *(.note*) }
}

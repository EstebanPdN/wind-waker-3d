// The inner loops of game.c. A job is a row of words; addresses are words of the data memory. Factors lie in Y, samples
// in X. Interrupts are off while a product is on its way: nobody saves it.
.text

.macro ENTER
    push    r0
    push    r1
    push    r2
    push    r3
    push    r4
    push    r5
    push    y0
    push    cfgi
    push    cfgj
.endm
.macro LEAVE
    pop     cfgj
    pop     cfgi
    pop     y0
    pop     r5
    pop     r4
    pop     r3
    pop     r2
    pop     r1
    pop     r0
    ret     always
.endm

// The two steps of a byte, in the upper four bits of a word each. a0: the two bytes, b0: 0xF000.
.macro LOW
    shfi    a0, a1, +8
    and     b0, a1, a1
    mov     a1l, [r2++]
    shfi    a0, a1, +12
    mov     a1l, [r2++]
.endm
.macro HIGH
    and     b0, a0, a1
    mov     a1l, [r2++]
    shfi    a0, a1, +4
    and     b0, a1, a1
    mov     a1l, [r2++]
.endm

// void game_unpack(const u16 *job): bytes, whether they begin in an upper half, blocks, to, room for 16 steps, room for
// three factors
// Blocks of 9 bytes for 16 samples: a step plus the two samples before it, each weighted. The two are read from where
// the block goes.
.global game_unpack
game_unpack:
    ENTER
    mov     a0l, r0
    mov     [r0++], r3              // bytes
    mov     [r0++], r5              // odd
    mov     [r0++], b1              // blocks
    mov     [r0++], a1              // to
    mov     a1l, r1
    push    r1
    mov     [r0++], r1              // steps
    mov     [r0], r4                // factors
    pop     r0
    push    r6
    mov     r1, r6
    modr    [r0--]
    modr    [r0--]
    mov     0xfffe, cfgj            // [r4++s]: two back
    mov     0xf000, a0
    and     0xffff, a0
    mov     a0, b0
.Lun_block:
    mov     r6, r2
    mov     [r3], a0
    cmpv    0x0, r5
    br      .Lun_odd, neq
    // The head in the lower half
    modr    [r3++]
    push    a0l
    HIGH
    mov     [r3++], a0
    LOW
    HIGH
    mov     [r3++], a0
    LOW
    HIGH
    mov     [r3++], a0
    LOW
    HIGH
    mov     [r3], a0
    LOW
    mov     0x1, r5
    pop     a0l
    br      .Lun_head, always
.Lun_odd:
    modr    [r3++]
    push    a0l
    mov     [r3++], a0
    LOW
    HIGH
    mov     [r3++], a0
    LOW
    HIGH
    mov     [r3++], a0
    LOW
    HIGH
    mov     [r3++], a0
    LOW
    HIGH
    mov     0x0, r5
    pop     a0l
    shfi    a0, a0, -8
.Lun_head:
    // Four bits for the pair of factors, four for how far the steps are shifted
    mov     a0l, a1
    and     0xff, a1
    shfi    a1, a1, -4
    mov     a1l, sv
    clr     a1, always
    sub     0x1, a1
    shfc    a1, a1, always
    and     0xf, a0
    shfi    a0, a0, +1
    add     0xdd00, a0
    mov     a0l, r1
    mov     [r1++], a0l
    mov     a0l, [r4++]
    mov     [r1], a0l
    mov     a0l, [r4++]
    mov     a1l, [r4]
    modr    [r4--]
    modr    [r4--]
    mov     r6, r1
    mov     0xf, r2
    dint
    bkrep   r2, .Lun_end
    clr     a0, always
    mpy     [r4++], [r0++], a1
    msu     [r4++], [r0++], a0
    msu     [r4++s], [r1++], a0
    sub     p*, a0
    shfi    a0, a0, +4
    lim     a0, a0
    mov     a0h, [r0--]
.Lun_end:
    eint
    mov     b1, a1
    sub     0x1, a1
    mov     a1, b1
    br      .Lun_block, neq
    pop     r6
    LEAVE

// void game_resample(const u16 *job): raw, to, fraction, pitch
// Four neighbours, weighted by the curve at 0xDC00.
.global game_resample
game_resample:
    ENTER
    mov     a0l, r2
    mov     [r2++], a1              // raw
    mov     [r2++], r1
    clr     a0, always
    or      [r2++], a0
    shfi    a0, a0, +4
    shfi    a1, a1, +16
    add     a1, a0
    mov     a0, b0                  // address << 16 | fraction
    clr     a0, always
    or      [r2], a0
    shfi    a0, a0, +4
    mov     a0, b1
    mov     0xdc00, r5
    mov     0x4f, r2
    dint
    bkrep   r2, .Lre_end
    mov     b0, a1
    shfi    a1, a1, -8
    and     0xfc, a1
    add     r5, a1
    mov     a1l, r4
    mov     b0h, r0
    clr     a0, always
    mpy     [r4++], [r0++], a1
    mac     [r4++], [r0++], a0
    mac     [r4++], [r0++], a0
    mac     [r4++], [r0++], a0
    add     p*, a0
    shfi    a0, a0, +1
    lim     a0, a0
    mov     a0h, [r1++]
    add     b1, b0
.Lre_end:
    eint
    LEAVE

// void game_nearest(const u16 *job): the same without weights, the place after each step
.global game_nearest
game_nearest:
    ENTER
    mov     a0l, r2
    mov     [r2++], a1
    mov     [r2++], r1
    clr     a0, always
    or      [r2++], a0
    shfi    a0, a0, +4
    shfi    a1, a1, +16
    add     a1, a0
    mov     a0, b0
    clr     a0, always
    or      [r2], a0
    shfi    a0, a0, +4
    mov     a0, b1
    mov     0x4f, r2
    bkrep   r2, .Lne_end
    add     b1, b0
    mov     b0h, r0
    mov     [r0], a0l
    mov     a0l, [r1++]
.Lne_end:
    LEAVE

// void game_filter(const u16 *job): line, factors
// Eight samples and eight factors for each; line[i] = sum of line[i + 1 + k] factors[k].
.global game_filter
game_filter:
    ENTER
    mov     a0l, r2
    mov     [r2++], r1
    mov     [r2], r4
    mov     r1, r0
    modr    [r0++]
    mov     0xfffa, cfgi            // six back
    mov     0xfff9, cfgj            // seven back
    mov     0x4f, r2
    dint
    bkrep   r2, .Lfi_end
    clr     a0, always
    mpy     [r4++], [r0++], a1
    mac     [r4++], [r0++], a0
    mac     [r4++], [r0++], a0
    mac     [r4++], [r0++], a0
    mac     [r4++], [r0++], a0
    mac     [r4++], [r0++], a0
    mac     [r4++], [r0++], a0
    mac     [r4++s], [r0++s], a0
    add     p*, a0
    shfi    a0, a0, +1
    lim     a0, a0
    mov     a0h, [r1++]
.Lfi_end:
    eint
    LEAVE

// void game_second(const u16 *job): samples, factors, state (now, before, result, result before)
.global game_second
game_second:
    ENTER
    mov     a0l, r2
    mov     [r2++], r1
    mov     [r2++], r4
    mov     [r2], r0
    mov     0xfffd, cfgj            // three back
    mov     0x4f, r2
    dint
    bkrep   r2, .Lse_end
    mov     [r1], a1l
    mov     a1l, [r0]
    clr     a0, always
    mpy     [r4++], [r0++], a1
    mac     [r4++], [r0++], a0
    mac     [r4++], [r0++], a0
    mac     [r4++s], [r0--], a0
    add     p*, a0
    shfi    a0, a0, +1
    lim     a0, a0
    mov     [r0++], a1l             // result before = result
    mov     a1l, [r0--]
    mov     a0h, [r0--]
    modr    [r0--]                  // before = now
    mov     [r0++], a1l
    mov     a1l, [r0--]
    mov     a0h, [r1++]
.Lse_end:
    eint
    LEAVE

// void game_add(const u16 *job): to, from, volume.  to += from * volume >> 16
.global game_add
game_add:
    ENTER
    mov     a0l, r2
    mov     [r2++], r0
    mov     [r2++], r1
    mov     [r2], y0
    mov     0x4f, r2
    dint
    mpy     y0, [r1++], a1
    bkrep   r2, .Lad_end
    mov     [r0], a0h
    mac     y0, [r1++], a0
    mov     a0h, [r0++]
.Lad_end:
    eint
    LEAVE

// The same, >> 15
.global game_add_twice
game_add_twice:
    ENTER
    mov     a0l, r2
    mov     [r2++], r0
    mov     [r2++], r1
    mov     [r2], y0
    mov     0x4f, r2
    dint
    set     0x0800, mod0            // products count twice
    mpy     y0, [r1++], a1
    bkrep   r2, .Lat_end
    mov     [r0], a0h
    mac     y0, [r1++], a0
    mov     a0h, [r0++]
.Lat_end:
    rst     0x0800, mod0
    eint
    LEAVE

// to = from * volume >> 15
.global game_scale
game_scale:
    ENTER
    mov     a0l, r2
    mov     [r2++], r0
    mov     [r2++], r1
    mov     [r2], y0
    mov     0x4f, r2
    dint
    set     0x0800, mod0
    mpy     y0, [r1++], a1
    bkrep   r2, .Lsc_end
    clr     a0, always
    mac     y0, [r1++], a0
    mov     a0h, [r0++]
.Lsc_end:
    rst     0x0800, mod0
    eint
    LEAVE

// void game_glide(const u16 *job): to, from, volume, step (low, high)
// to += (now * from >> 16) >> 15 with now = volume << 15, and now += step after each. The lower half of the product
// comes first, without a sign.
.global game_glide
game_glide:
    ENTER
    mov     a0l, r2
    mov     [r2++], r0
    mov     [r2++], r1
    mov     [r2++], a0
    shfi    a0, a0, +15
    mov     a0, b1
    clr     a0, always
    or      [r2++], a0
    mov     [r2], a1
    shfi    a1, a1, +16
    add     a1, a0
    mov     a0, b0
    mov     0x4f, r2
    dint
    bkrep   r2, .Lgl_end
    mov     b1l, y0
    macus   y0, [r1], a0
    clr     a0, always
    mov     b1h, y0
    mac     y0, [r1++], a0
    shfi    a0, a0, -16
    add     p*, a0
    shfi    a0, a0, +1
    addh    [r0], a0
    mov     a0h, [r0++]
    add     b0, b1
.Lgl_end:
    eint
    LEAVE

// void game_surround(const u16 *job): left, right, back left, back right
// back = (back left + back right) / 2, towards zero;  left += back, right -= back
.global game_surround
game_surround:
    ENTER
    mov     a0l, r2
    mov     [r2++], r0
    mov     [r2++], r1
    mov     [r2++], r4
    mov     [r2], r3
    mov     0x4f, r2
    dint
    bkrep   r2, .Lsu_end
    mov     [r4++], a0
    add     [r3++], a0
    shfi    a0, a1, -31             // -1 when below zero
    sub     a1, a0
    shfi    a0, a0, -1
    shfi    a0, a1, +16
    neg     a0, always
    shfi    a0, a0, +16
    addh    [r0], a1
    mov     a1h, [r0++]
    addh    [r1], a0
    mov     a0h, [r1++]
.Lsu_end:
    eint
    LEAVE

// void game_finish(const u16 *job): to, from, level.  to = from * level >> 12, limited
.global game_finish
game_finish:
    ENTER
    mov     a0l, r2
    mov     [r2++], r0
    mov     [r2++], r1
    mov     [r2], y0
    mov     0x4f, r2
    dint
    mpy     y0, [r1++], a1
    bkrep   r2, .Lfn_end
    clr     a0, always
    mac     y0, [r1++], a0
    shfi    a0, a0, +4
    lim     a0, a0
    mov     a0h, [r0++]
.Lfn_end:
    eint
    LEAVE

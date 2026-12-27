// Read the same converted TIMG resources that the game uses in its pause menu.
// The archive stays on the game thread. Only decoded RGB565 leaves this file.
static u16 texel(const native::Image &im, int x, int y) {
    using F = native::PixelFormat;
    unsigned w = 1u << im.widthLog2, h = 1u << im.heightLog2;
    unsigned u = (x * im.width / 64) >> im.halved, v = h - 1 - ((y * im.height / 64) >> im.halved);
    if (u >= w || v >= h)
        return 0;
    auto p = (const unsigned char *)&im + im.data;
    unsigned n = native::texelIndex(u, v, w);
    if ((im.format == F::LA8 && 2 * n + 2 <= im.dataSize) || (im.format == F::LA4 && n < im.dataSize)) {
        unsigned l = im.format == F::LA8 ? p[2 * n + 1] : (p[n] >> 4) * 17;
        unsigned a = im.format == F::LA8 ? p[2 * n] : (p[n] & 15) * 17;
        return a < 80 ? 0 : ((l >> 3) * 2049 + (l >> 2) * 32) | 1;
    }
    if (im.format == F::RGBA8 && n * 4 + 4 <= im.dataSize) {
        p += 4 * n;
        return p[0] < 80 ? 0 : ((p[3] >> 3) << 11) | ((p[2] >> 2) << 5) | (p[1] >> 3) | 1;
    }
    if (im.format == F::ETC1A4 && (n / 16 + 1) * 16 <= im.dataSize) {
        p += n / 16 * 16;
        int bit = 4 * (u % 4) + v % 4;
        if (((p[bit / 2] >> (bit % 2 * 4)) & 15) < 5)
            return 0;
        std::uint64_t block;
        std::memcpy(&block, p + 8, 8);
        int half = ((block >> 32 & 1) ? v : u) % 4 / 2;
        static constexpr int steps[8][4] = {{2, 8, -2, -8},     {5, 17, -5, -17},   {9, 29, -9, -29},     {13, 42, -13, -42},
                                            {18, 60, -18, -60}, {24, 80, -24, -80}, {33, 106, -33, -106}, {47, 183, -47, -183}};
        int delta = steps[(block >> (half ? 34 : 37)) & 7][(block >> bit & 1) | ((block >> (16 + bit) & 1) << 1)];
        auto component = [&](int shift) {
            int b = (block >> shift) & 255;
            int a = (b >> (half ? 0 : 4) & 15) * 17;
            if (block >> 33 & 1) {
                int diff = b & 7;
                int five = (b >> 3) + half * (diff > 3 ? diff - 8 : diff);
                a = five * 8 + (five >> 2);
            }
            return std::clamp(a + delta, 0, 255);
        };
        return (component(56) >> 3) << 11 | (component(48) >> 2) << 5 | (component(40) >> 3) | 1;
    }
    if (n * 2 + 2 > im.dataSize)
        return 0;
    unsigned val = p[n * 2] | p[n * 2 + 1] << 8;
    if (im.format == F::RGBA5551)
        return val & 1 ? (val & 0xffc0) | ((val >> 1) & 31) | 1 : 0;
    if (im.format == F::RGBA4)
        return (val & 15) < 5 ? 0 : (val & 0xf000) | ((val >> 1) & 0x780) | ((val >> 3) & 30) | 1;
    if (im.format == F::RGB565)
        return val;
    return 0;
}
static void icons(State &s) {
    static int cached[22];
    alignas(128) static u8 buffer[PORT_ICON_ROOM];
    auto arc = dComIfGp_getItemIconArchive();
    if (!arc)
        return;
    for (int i = 0; i < 22; i++) {
        int id = i == 21 ? int(dItemNo_GREEN_RUPEE_e) : s.slots[i];
        if (id == 255 || cached[i] == id + 1)
            continue;
        if (id == dItemNo_MAGIC_ARROW_e || id == dItemNo_LIGHT_ARROW_e)
            id = dItemNo_BOW_e;
        const char *name = dItem_data::getTexture(id);
        if (!name || !JKRReadTypeResource(buffer, sizeof buffer, 'TIMG', name, arc))
            continue;
        auto &im = *(const native::Image *)buffer;
        if (im.data < 32 || unsigned(im.data) > sizeof buffer || im.dataSize > sizeof buffer - im.data || im.widthLog2 > 10 ||
            im.heightLog2 > 10 || im.halved > 1)
            continue;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                unsigned red = 0, green = 0, blue = 0, count = 0;
                for (int k = 0; k < 4; k++) {
                    auto c = texel(im, x * 2 + k % 2, y * 2 + k / 2);
                    if (c) {
                        red += c >> 11;
                        green += (c >> 5) & 63;
                        blue += c & 31;
                        count++;
                    }
                }
                if (i == 21) {
                    red = red * 2 / 5;
                    blue = blue * 2 / 5;
                }
                s.icons[i][y * 32 + x] = count < 2 ? 0 : ((red / count) << 11) | ((green / count) << 5) | (blue / count) | 1;
            }
        cached[i] = (i == 21 ? id : s.slots[i]) + 1;
    }
}

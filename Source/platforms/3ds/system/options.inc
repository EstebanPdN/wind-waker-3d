// Included in touch.inc: what the tab OPCIONES offers. Three menus of lines, each with a value to step through like the
// options of Twilight Princess. The two looks of the lower screen (touch.inc, gamepad.inc) draw them and say what was
// touched.
enum Menu { Home, Graphics, Sound, Controls };
constexpr const char *menuNames[] = {"Opciones", "Pantalla", "Sonido", "Controles"};
int optionCount(int menu) { return menu == Home ? 0 : menu == Controls || (menu == Graphics && !os::old3ds()) ? 5 : 4; }
constexpr int mostOptions = 5;
// The second line of the screen's menu is the HD mode, which an Old 3DS does not have.
int optionId(int menu, int line) { return menu * 8 + (menu == Graphics && line && os::old3ds() ? line + 1 : line); }

struct Option {
    const char *label, *value;
    int level;    // 0 to settings::kFull, or -1: one of several words
    bool usable;  // The game's own options lie in the save: without a game there is nothing to change
};
Option option(const View &v, int menu, int line) {
    const auto &s = settings::now;
    const auto word = [](const char *label, const char *value, bool usable = true) { return Option{label, usable ? value : "-", -1, usable}; };
    const auto yes = [&](const char *label, bool on) { return word(label, on ? "S\355" : "No"); };
    const auto way = [&](const char *label, bool mirrored) { return word(label, mirrored ? "Invertida" : "Normal"); };
    constexpr const char *sounds[] = {"Mono", "Est\351reo", "Envolvente"};
    switch (optionId(menu, line)) {
    case Graphics * 8: return word("Formato", s.original ? "Original 4:3" : "Panor\341mica 5:3");
    case Graphics * 8 + 1: return word("Modo HD", s.hd ? "Activado" : "Desactivado");   // From the next step of the game on
    case Graphics * 8 + 2: return yes("Desenfoque lejano", s.focus);
    case Graphics * 8 + 3: return yes("Temblor de c\341mara", s.shake);
    case Graphics * 8 + 4: return yes("Mostrar FPS", s.rate);
    case Sound * 8: return word("Salida", sounds[std::clamp(v.game.sound, 0, 2)], v.game.playing);
    case Sound * 8 + 1: return {"Volumen", "", s.volume, true};
    case Sound * 8 + 2: return {"M\372sica", "", s.music, true};
    case Sound * 8 + 3: return {"Efectos", "", s.effects, true};
    case Controls * 8: return word("Fijar blanco", v.game.toggle ? "Cambiar" : "Mantener", v.game.playing);
    case Controls * 8 + 1: return way("C\341mara horizontal", s.mirrorX);
    case Controls * 8 + 2: return way("C\341mara vertical", s.mirrorY);
    case Controls * 8 + 3: return way("Punter\355a vertical", s.aimMirrorY);
    case Controls * 8 + 4: return yes(os::old3ds() ? "Punter\355a t\341ctil" : "Apuntar con stick C", s.aimRight);
    }
    return {"", "", -1, false};
}

// One step to the left or right, or a level straight away. What the owner has to know about it, or null.
const char *choose(const View &v, int menu, int line, int by, int level = -1) {
    auto &s = settings::now;
    const auto &g = v.game;
    if (!option(v, menu, line).usable)
        return "Carga una partida";
    if (menu == Sound && line == 0)
        return touch::sound((g.sound + by + 3) % 3) ? nullptr : "Ahora no";
    if (menu == Controls && line == 0)
        return touch::targeting(!g.toggle) ? nullptr : "Ahora no";
    const char *notice = nullptr;
    if (menu == Sound) {
        int &value = line == 1 ? s.volume : line == 2 ? s.music : s.effects;
        value = std::clamp(level >= 0 ? level : value + by, 0, settings::kFull);
    } else if (menu == Graphics && line == 0) {
        // The game places hearts and map when it makes them: once a game has begun, the shape waits for the next start.
        static bool begun;
        begun |= g.playing;
        s.original = !s.original;
        const auto shape = s.original ? picture::Shape::Original : picture::Shape::Wide;
        if (!begun)
            picture::setShape(shape);
        else if (shape != picture::shape())
            notice = "Se aplica al reiniciar";
    } else {
        bool *graphics[] = {nullptr, &s.hd, &s.focus, &s.shake, &s.rate};
        bool *controls[] = {nullptr, &s.mirrorX, &s.mirrorY, &s.aimMirrorY, &s.aimRight};
        bool *value = menu == Graphics ? graphics[optionId(menu, line) & 7] : controls[line];
        *value = !*value;
    }
    settings::changed();
    port::log("option %d of menu %d changed\n", line, menu);
    return notice;
}

// The lines share the height between the title and the buttons.
int lineHeight(int menu) { return optionCount(menu) > 4 ? 26 : 32; }
int lineAt(int menu, int line) { return (optionCount(menu) > 4 ? 77 : 82) + line * lineHeight(menu); }
int lineOf(int menu, int y) {
    const int from = y - lineAt(menu, 0) + lineHeight(menu) / 2, line = from / lineHeight(menu);
    return from >= 0 && line < optionCount(menu) ? line : -1;
}

void rateText(char (&text)[16]) {
    if (frame.fps > 0) std::snprintf(text, sizeof text, "%d FPS", frame.fps);
    else std::strcpy(text, "-- FPS");
}

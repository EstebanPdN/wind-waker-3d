// Hardware plans for the forge.test slot only. The normal application never
// reads these. Selection uses ft_frames(), so tests need no SD plan edits.
#include "port/tour.hpp"
#include <cstdio>
#include <cstring>
#include <span>

namespace {
constexpr char kStart[] = "# test-card\n# silent\n# defaults\n# packed\n";
constexpr char kIsland[] = "event 2D01\ntime 12\nstage sea 44 0\nuntil player\nwait 75\n";
constexpr char kGear[] =
    "preset sailing\nitem 25\nitem 2D\nitem 34\nitem 26\nitem 27\nitem 31\nitem 2F\nitem 24\nitem 29\n"
    "item 33\nitem 2C\nitem 30\nitem 2A\nitem 38\nitem 3B\nitem 50\nitem 51\nitem 69\nitem 6A\nitem 61\n"
    "item 66\nitem 6E\nitem 6F\nitem 70\nitem 71\nitem 72\nitem 1F\nitem 46\nitem 47\nitem 82\nitem 83\n"
    "item E5\nitem DD\nitem FD\nitem 07\n";

struct VisualCase {
    const char* scene;
    const char* stage;
    int room, point;
    const char* hour;
    int steps;
    bool storm, sailing;
};
constexpr VisualCase cases[] = {
#define LAND(id, stage, room, point, time, steps, rain) {#id, #stage, room, point, #time, steps, rain, false},
#define BOAT(id, stage, room, point, time, steps, rain) {#id, #stage, room, point, #time, steps, rain, true},
#include "visual_cases.inc"
#undef BOAT
#undef LAND
};

const tour::Stage* stageAt(unsigned i) {
    for (unsigned n = 0; n < tour::kStageCount; ++n) {
        const auto& s = tour::kStages[n];
        if (i >= s.first && i < s.first + s.rooms) return &s;
    }
    return nullptr;
}
}

extern "C" const char* ww_lcd_plan(unsigned test) {
    static char plan[16384];
    std::size_t used = 0;
    bool good = true;
    const auto add = [&](const char* fmt, auto... values) {
        if (!good) return;
        int n;
        if constexpr (sizeof...(values) == 0)
            n = std::snprintf(plan + used, sizeof plan - used, "%s", fmt);
        else n = std::snprintf(plan + used, sizeof plan - used, fmt, values...);
        if (n < 0 || std::size_t(n) >= sizeof plan - used) good = false;
        else used += n;
    };
    add("%s", kStart);
    switch (test) {
    case 8504:
        // The ending has its own layer and needs a fresh scene.
        add("event 2D01\ntime 12\nstage ENDumi 0 0 8\nuntil player\nwait 30\n"
            "lastshot ending30\nbottom ending30\nwait 30\nmeasure ending 270\n"
            "lastshot ending\nbottom ending\n");
        break;
    case 8500:
    case 8501:
    case 8503:
    case 8505:
    case 8506:
    case 8507:
    case 8508:
    case 8509:
    case 8510:
    case 8511:
    case 8512: {
        // The baseline survey's slowest confirmed entrances. Timings are
        // collected only after the standard 90 steps and both screenshots.
        constexpr unsigned diagnosis[] = {59,208,30,192};
        constexpr unsigned costly[] = {30,208,151,1,156,43,62,180,108,198};
        constexpr unsigned slow[] = {59,208,30,192,244,156,284,61,38,151,1,25,18,16,198};
        constexpr unsigned caves[] = {349,331};
        // The six normal spawns whose load tables mention 26 additional
        // background archives. Never force an entry into a spawnless room.
        constexpr unsigned adjacent[] = {116,326,335,336,339,360};
        std::span<const unsigned> entries = adjacent;
        const bool diagnostics = test==8500 || test==8506 || test==8507 || test==8508;
        if (diagnostics) entries = diagnosis;
        if (test==8508) entries = costly;
        if (test==8501 || test==8509 || test==8511) entries = slow;
        if (test==8503 || test==8510 || test==8512) entries = caves;
        if (test==8506 || test==8511 || test==8512) add("video paced\n");
        add("event 2D01\n");
        for (unsigned i : entries) {
            const auto* stage=stageAt(i);
            if (!stage || i>=tour::kRoomCount) return nullptr;
            const auto& r=tour::kRooms[i];
            const auto* name=stage->name;
            const int room=r.room;
            add("time 12\nstage %s %d %d\nuntil player\n",name,room,int(r.point));
            add("tap 160 17\nwait 29\nmeasure %s_%d 90\nlastshot %s_%d\nbottom %s_%d\n",
                name,room,name,room,name,room);
            if (diagnostics)
                add("wait 15\ntimings on\nmeasure cost%u 45\ntimings off\n",i);
            if (test==8505) add("rooms %s_%d\n", name,room);
        }
        break;
    }
    case 8519: {
        // The HD mode with and without fog.
        add("event 2D01\nhd on\n");
        for (unsigned i : {13u, 2u, 16u, 50u, 52u, 53u, 88u, 93u, 104u, 105u, 106u, 111u, 125u, 194u, 207u}) {
            const auto* stage=stageAt(i);
            const auto& r=tour::kRooms[i];
            add("time 12\nstage %s %d %d\nuntil player\ntap 160 17\nwait 100\ntime 12\nhdtry 9\nwait 1\nhdtry 10\nwait 2\nlastshot h%u\nhdtry 12\nwait 3\nlastshot x%u\nhdtry 0\n",stage->name,int(r.room),int(r.point),i,i);
        }
        break;
    }
    case 8518: {
        // Which looks the light of the HD mode does not know.
        add("event 2D01\nhd on\n");
        for (unsigned i : {59u, 11u}) {
            const auto* stage=stageAt(i);
            const auto& r=tour::kRooms[i];
            add("time 12\nstage %s %d %d\nuntil player\ntap 160 17\nwait 50\ntime 12\nhdtry 9\nwait 1\nhdtry 10\nlastshot q%u\nhdtry 11\nwait 3\nlastshot g%u\nhdtry 0\n",stage->name,int(r.room),int(r.point),i,i);
        }
        break;
    }
    case 8516: {
        // What each part of the HD mode costs.
        add("event 2D01\nhd on\n");
        for (unsigned i : {15u, 33u, 36u, 38u, 40u, 13u, 1u}) {
            const auto* stage=stageAt(i);
            const auto& r=tour::kRooms[i];
            add("hd on\nhdtry 0\ntime 12\nstage %s %d %d\nuntil player\n",stage->name,int(r.room),int(r.point));
            add("tap 160 17\nwait 49\n");
            for (int t : {0, 5, 6, 7, 8}) add("hdtry %d\nwait 4\nmeasure t%d_%u 20\n",t,t,i);
            add("hdtry 0\nhd off\nwait 6\nmeasure n%u 20\nlastshot n%u\n",i,i);
        }
        break;
    }
    case 8517: {
        // The HD mode from dawn to night, New 3DS.
        add("event 2D01\nhd on\n");
        for (unsigned i : {11u, 44u}) {
            const auto* stage=stageAt(i);
            const auto& r=tour::kRooms[i];
            add("time 12\nstage %s %d %d\nuntil player\ntap 160 17\nwait 40\n",stage->name,int(r.room),int(r.point));
            for (int t : {5, 7, 15, 17, 19, 23}) add("time %d\nwait 20\nmeasure t%d_%u 20\nlastshot t%d_%u\n",t,t,i,t,i);
        }
        break;
    }
    case 8515:
    case 8514: {
        // The HD mode beside the ordinary picture, New 3DS: outside at noon, houses, caves, the old kingdom.
        constexpr unsigned entries[] = {44, 11, 1, 50, 13, 59, 84, 208};
        add("event 2D01\n");
        for (unsigned i : std::span(entries).first(test==8515 ? 4 : std::size(entries))) {
            const auto* stage=stageAt(i);
            if (!stage || i>=tour::kRoomCount) return nullptr;
            const auto& r=tour::kRooms[i];
            add("hd off\ntime 12\nstage %s %d %d\nuntil player\n",stage->name,int(r.room),int(r.point));
            add("tap 160 17\nwait 59\nmeasure n%u 60\nlastshot n_%s_%d\n",i,stage->name,int(r.room));
            add("hd on\ntime 12\nwait 10\nmeasure h%u 60\ntime 12\nwait 2\nlastshot h_%s_%d\n",i,stage->name,int(r.room));
        }
        break;
    }
    case 8400:
        // Tap the coordinates of each tab during the title/film. None
        // should leak to the hidden HUD. The film ends by itself.
        add("until title\nwait 90\nlastshot title\nbottom title\ntap 260 17\nwait 25\nbottom touched\n"
            "until movie\nwait 120\nlastshot film\nbottom film\ntap 160 17\nwait 40\nmeasure loop 300\n"
            "lastshot movie\nbottom movie\nuntil title-return\nwait 60\nlastshot back\nbottom back\n");
        break;
    case 8401:
        // Follow the ordinary PAL file selector with a new RAM-only memory
        // card. Keep the timing of the verified new-game input sequence.
        add("until title\nwait 150\nlastshot title\nbottom title\npress START 2\nwait 110\npress START 2\n"
            "wait 45\npress START 2\nuntil name\nwait 110\nlastshot create\nbottom create\n"
            "press none 6 -1 0\nwait 14\npress A 2\nwait 130\nlastshot card\nbottom card\n"
            "press A 2\nwait 110\npress A 2\nwait 90\npress A 2\nwait 90\nlastshot name\nbottom name\n"
            "press A 2\nwait 18\npress A 2\nwait 18\npress A 2\nwait 38\npress START 2\nwait 38\npress A 2\n"
            "wait 130\nlastshot story\nbottom story\nwait 450\nlastshot legend\nbottom legend\n"
            "wait 5820\nuntil player\nwait 30\nlastshot arrival\nbottom arrival\n");
        for (int i=0; i<320; ++i) add("press B 2\nwait 7\n");
        add("wait 25\nlastshot control\nbottom control\npress none 50 0.5 0\nwait 20\n"
            "measure firstplay 180\nlastshot walked\nbottom walked\n");
        break;
    case 8402:
        add("%s", kIsland);
        add("lastshot playing\nbottom playing\npress START 2\n");
        for (int i=0;i<8;++i)
            add("wait 4\nlastshot enter%d\nbottom enter%d\n",i,i);
        add("wait 14\nlastshot pause\nbottom pause\npress B 2\n");
        for (int i=0;i<8;++i)
            add("wait 4\nlastshot leave%d\nbottom leave%d\n",i,i);
        add("wait 30\nlastshot resumed\nbottom resumed\n");
        break;
    case 8300: case 8301: case 8302: case 8303: {
        add("event 2D01\n");
        const bool boat = test == 8303;
        if (test != 8300) add("event 2A80\n");
        if (test == 8302) add("item 3E\nitem 3C\n");
        else if (!boat) add("item 38\nitem 3B\n");
        if (boat) add("preset sailing\n");
        for (const auto& c : cases) {
            if (c.sailing != boat) continue;
            if (c.storm) add("event 0A02\n");
            add("time %s\nstage %s %d %d\nuntil player\n", c.hour, c.stage, c.room, c.point);
            add("tap 160 17\nwait %d\nmeasure %s 90\nshot %s\nbottom %s\n",
                c.steps - 91, c.scene, c.scene, c.scene);
        }
        break;
    }
    case 8304:
    case 8502:
    case 8513: {
        // The ordinary survey catches these entries during a restart or
        // after an exit. Keep the same spawns, but observe them at +45.
        // Greatfish (sea 23) is deliberately absent so it cannot start the
        // endless night before the later sea entries.
        constexpr unsigned early[] = {15, 20, 31, 40, 51, 101, 137, 140, 144, 147, 314, 315};
        add("event 2D01\n");
        for (unsigned i : early) {
            const auto* stage = stageAt(i);
            if (!stage || i >= tour::kRoomCount) return nullptr;
            const auto& r = tour::kRooms[i];
            add("time 12\nstage %s %d %d\nuntil player\n", stage->name, int(r.room), int(r.point));
            // Tap advances one step. Bind the short measurement to the
            // existing +45 references, before these entrances redirect Link.
            if (test==8502 || test==8513) {
                add("tap 160 17\nwait 14\nmeasure %s_%d 30\nlastshot %s_%d\nbottom %s_%d\n",
                    stage->name, int(r.room), stage->name, int(r.room), stage->name, int(r.room));
            } else {
                add("note visual only: index %u, %s room %d point %d, +45\n", i, stage->name, int(r.room), int(r.point));
                add("tap 160 17\nwait 44\nshot %s_%d_early\nbottom %s_%d_early\n",
                    stage->name, int(r.room), stage->name, int(r.room));
            }
            // Allow the original transition to proceed before the next warp.
            add("wait 75\n");
        }
        break;
    }
    case 8305:
        add("event 2D01\nevent 2A80\npreset sailing\ntime 12\nstage sea 11 102\nuntil player\n"
            "wait 30\nmeasure deck 90\nshot deck\nbottom deck\n"
            "tap 160 17\nwait 29\nmeasure coast 90\nshot coast\nbottom coast\n"
            "tap 68 149\nwait 29\nmeasure close 90\nshot close\nbottom close\n"
            "tap 68 149\nwait 29\nmeasure wide 90\nshot wide\nbottom wide\n"
            "tap 68 193\nwait 18\nbottom charts\ntap 160 17\nwait 25\nbottom boatback\n");
        break;
    case 8200:
        add("%s", kIsland);
        add("measure island 150\nshot island\nbottom items\n"
            "tap 160 17\nwait 35\nmeasure local 150\nshot local\nbottom local\n"
            "tap 68 148\nwait 15\nbottom zoom\npress none 22 0.7 0.4\nwait 8\nbottom moved\nshot moved\n"
            "tap 68 193\nwait 8\nbottom charts\ntap 160 17\nwait 12\nbottom returnmap\n");
        break;
    case 8201:
        add("%s%s", kGear, kIsland);
        add("bottom items\nshot items\ntap 242 95\nbottom selection\ntap 256 52\nwait 12\n"
            "bottom equip\nshot equip\ntap 60 18\ntap 201 95\nbottom bag\ntap 258 213\n"
            "tap 172 213\nbottom songs\ntap 160 210\ntap 258 213\nbottom gear\ntap 160 210\n"
            "tap 160 18\nwait 10\ntap 68 193\nwait 8\nbottom charts\ntap 108 101\nbottom treasure\n"
            "tap 260 18\nbottom options\ntap 160 172\nwait 8\nbottom controls\nshot controls\n"
            "tap 287 77\ntap 287 103\ntap 287 129\ntap 287 155\ntap 287 181\nwait 12\nbottom controls2\n"
            "tap 160 213\ntap 160 130\nbottom sound\ntap 287 82\ntap 205 114\ntap 228 146\ntap 248 178\n"
            "wait 12\nbottom sound2\ntap 160 213\ntap 160 88\nbottom graphics\n"
            "tap 287 114\ntap 287 146\ntap 287 178\nwait 40\ntap 287 82\nwait 6\nbottom graphics2\n"
            "tap 287 178\ntap 93 213\nbottom returned\n");
        break;
    case 8202:
        add("%s", kIsland);
        add("bottom before\npress START 2\nwait 6\nbottom opening\nshot opening\nwait 42\nbottom green\nshot green\n"
            "press B 2\nwait 60\nbottom after\nshot after\n"
            "tap 160 18\nstage M_NewD2 0 0\nuntil player\nwait 60\nbottom cavern\nshot cavern\n"
            "tap 68 149\nwait 12\nbottom detail\ntap 68 193\nwait 12\nbottom floors\n"
            "tap 68 83\nwait 10\nbottom otherfloor\ntap 160 18\nwait 10\nbottom back\n");
        break;
    case 8600: { // Link's face and body from all sides, ordinary picture and HD mode, in his own clothes and the green ones
        add("%sequip X 2D\nequip Y 31\nevent 2D01\n", kGear);
        for (const char* stage : {"sea 44 0", "LinkRM 0 1", "sea 11 0", "M_NewD2 0 0"}) {
            static unsigned at;
            const unsigned n = at++;
            add("time 12\nstage %s\nuntil player\nwait 60\n", stage);
            for (int hd = 0; hd < 2; ++hd) {
                add("hd %s\nwait 4\n", hd ? "on" : "off");
                for (int side : {0, 40, -40, 90, 180}) add("follow 100 18 %d 76\nwait 14\nshot %c%u_%d\n", side, hd ? 'h' : 'n', n, side + 40);
                add("follow 230 60 20 50\nwait 10\nshot %c%u_body\nfollow off\n", hd ? 'h' : 'n', n);
            }
        }
        break;
    }
    case 8601: case 8602: { // The automatic player: some of everything, ordinary picture and HD mode
        add("%sequip X 2D\nequip Y 31\nequip Z 27\nevent 2D01\nhd %s\n", kGear, test == 8602 ? "on" : "off");
        for (unsigned i : {44u, 11u, 84u}) {
            const auto* stage = stageAt(i);
            const auto& r = tour::kRooms[i];
            add("time 12\nstage %s %d %d\nuntil player\nwait 45\nplay p%u 2700\n", stage->name, int(r.room), int(r.point), i);
        }
        break;
    }
    case 8603: // What the old kingdom costs in the HD mode, part by part and draw by draw
        add("event 2D01\ntime 12\nstage Hyrule 0 0\nuntil player\ntap 160 17\nwait 45\nmeasure n 40\nshot n\nhd on\nwait 6\n");
        for (int t : {0, 5, 6, 7, 8}) add("hdtry %d\nwait 4\nmeasure t%d 40\n", t, t);
        add("hdtry 0\nwait 4\nshot h\ncosts 1\nwait 30\nhd off\nwait 6\ncosts 1\nwait 30\n");
        break;
    case 8604: // Link swims under the pier: neither his eyes nor his brows may show through its planks
        add("%sevent 2D01\ntime 12\nstage sea 44 0\nuntil player\nwait 60\nmove 0 -160 60\nwait 40\nmove 0 0 0\n", kGear);
        for (int hd = 0; hd < 2; ++hd)
            for (int side : {0, 60, 120, 180, 240, 300})
                add("hd %s\nfollow 200 150 %d 20\nwait 10\nshot %c_swim%d\nfollow 200 20 %d 20\nwait 10\nshot %c_low%d\n", hd ? "on" : "off", side, hd ? 'h' : 'n', side, side, hd ? 'h' : 'n', side);
        add("move 0 0 0\n");
        break;
    case 8606: // What it costs to empty the texture units before each new image
        add("%sevent 2D01\ntime 12\ntap 160 17\n", kGear);
        for (const char* stage : {"sea 44 0", "sea 11 0", "Hyrule 0 0", "M_NewD2 1 0"}) {
            static unsigned at;
            const unsigned n = at++;
            add("stage %s\nuntil player\nwait 60\n", stage);
            for (int hd = 0; hd < 2; ++hd) for (int k : {21, 0, 21, 0}) add("hd %s\nhdtry %d\nwait 6\nmeasure s%u%c%c 60\n", hd ? "on" : "off", k, n, hd ? 'h' : 'n', k ? '_' : 'c');
        }
        break;
    case 8607: { // Dark outlines and the sides of the picture: what the corners' shade does near and far, with and without; then views that turn
        add("%sevent 2D01\ntime 12\nhd on\nstage sea 44 0\nuntil player\nwait 60\n", kGear);
        const auto ways = [&](const char* name) {
            for (int k : {0, 6, 24, 11}) add("hdtry %d\nwait 3\nshot %s_%d\n", k, name, k);
            add("hdtry 0\n");
        };
        for (int away : {130, 210, 330}) {
            char name[24];
            std::snprintf(name, sizeof name, "a%d", away);
            add("follow %d 40 20 50\nwait 8\n", away);
            ways(name);
        }
        for (int k : {0, 6, 7, 5}) add("hdtry %d\nwait 4\nmeasure m%d 40\n", k, k);
        add("hdtry 0\ncosts 1\nwait 30\nhd off\nwait 6\nmeasure normal 40\ncosts 1\nwait 30\n");
        for (int hd = 0; hd < 2; ++hd) {
            add("hd %s\nfollow 330 110 0 40 6\nwait 6\n", hd ? "on" : "off");
            for (int i = 0; i < 12; ++i) add("pair t%c%02d\nwait 4\n", hd ? 'h' : 'n', i);
        }
        add("follow off\nstage LinkRM 0 1\nuntil player\nwait 60\nfollow 160 70 0 40 6\nwait 6\n");
        for (int i = 0; i < 6; ++i) add("pair tr%02d\nwait 4\n", i);
        add("follow off\npreset sailing\nstage sea 11 102\nuntil player\nwait 90\n");
        for (int away : {250, 400, 600}) {
            char name[24];
            std::snprintf(name, sizeof name, "b%d", away);
            add("follow %d 120 60 40\nwait 8\n", away);
            ways(name);
        }
        break;
    }
    case 8619: { // Navigation and rain. Do not grant Nayru's Pearl, which ends endless night.
        add("preset sailing\nevent 2D01\ntime 12\nstage sea 11 102\nuntil player\nwait 75\n");
        for (int storm : {0, 1}) {
            if (storm) add("event 0A02\ntime 12\nstage sea 11 102\nuntil player\nwait 240\n");
            add("dialog 480\nwait 15\npress X 2\nwait 40\n");
            for (int hd : {0, 1}) {
                const char c = hd ? 'h' : 'n';
                add("hd %s\nwait 12\nshot trip%d%c_in\nhold none 85 0.25 0.8\nmeasure trip%d%c 60\n"
                    "pair trip%d%c\nshot trip%d%c_out\nwait 20\n", hd ? "on" : "off", storm, c, storm, c, storm, c, storm, c);
            }
        }
        break;
    }
    case 8618: { // Steep unlit faces: same view with the original, offset and sun disabled.
        add("%sevent 2D01\nhd on\n", kGear);
        for (unsigned room : {38u, 46u, 44u, 2u}) {
            add("time 12\nstage sea %u 0\nuntil player\nwait 80\n", room);
            for (int turn : {0, 30, 180}) {
                add("follow 330 110 %d 40\nwait 8\n", turn);
                for (int k : {0, 49, 5})
                    add("hdtry %d\nwait 8\nshot slope%u_%d_%d\n", k, room, turn, k);
            }
            for (int k : {0, 49}) add("hdtry %d\nwait 8\nmeasure slope%u_%d 45\n", k, room, k);
            add("hdtry 49\nfollow 330 110 0 40 1\nwait 8\npair slope%u\nfollow off\nhdtry 0\n", room);
        }
        break;
    }
    case 8617: { // Compare the two occlusion paths in both orders and measure without recording.
        add("%sevent 2D01\ntime 12\nhd on\n", kGear);
        static const char* const places[]{"sea 44 0", "LinkRM 0 1", "sea 38 5", "sea 11 102"};
        for (unsigned i = 0; i < 4; ++i) {
            add("stage %s\nuntil player\nwait 100\nfollow 205 60 35 55\nwait 12\n", places[i]);
            unsigned sample = 0;
            for (int variant : {0, 48, 48, 0}) {
                add("hdtry %d\nwait 10\nmeasure ao%u_%u 60\nshot ao%u_%u\n", variant, i, sample, i, sample);
                ++sample;
            }
            add("follow off\n");
        }
        break;
    }
    case 8616: { // Water drawn from a constant palette colour. Compare both modes at fixed world coordinates.
        // Centres from the model1 water meshes plus the stage MULT offsets.
        struct Water { unsigned room; int x, y, z, dx, dy, dz; };
        static constexpr Water views[]{
            {11,  656,     1, -197304,  280,  85,  100},
            {13, 201225,   1, -198182, -430, 260,  310},
            {33, 121970, 710,  120149, -310, 205,  100},
            {36,-300690, 541,  200458, -155, 320, -310},
            {41, 218520,   1,  200810,  410, 330,  520},
            {44,-201620,   2,  312153,  260,  95,   90}
        };
        add("%sevent 2D01\nhdtry 45\n", kGear);
        for (const auto& v : views) {
            add("hd off\ntime 12\nstage sea %u %d\nuntil player\nwait 120\n",
                v.room, int(tour::kRooms[v.room].point));
            for (int side : {1, -1}) {
                add("camera %d %d %d %d %d %d\n", v.x + side * v.dx, v.y + v.dy, v.z + side * v.dz, v.x, v.y, v.z);
                for (int hd : {0, 1}) {
                    add("hd %s\ntime 12\nwait 12\nshot foam%u_%c%c\n",
                        hd ? "on" : "off", v.room, side > 0 ? 'a' : 'b', hd ? 'h' : 'n');
                }
            }
            add("camera off\n");
        }
        add("hdtry 0\n");
        break;
    }
    case 8615: { // Voyage at different hours, then a storm. Keep the weather event last.
        add("preset sailing\nevent 2D01\ntime 12\nstage sea 11 102\nuntil player\nwait 120\ndialog 480\n");
        for (int hour : {5, 7, 12, 18, 22, -1}) {
            if (hour < 0) add("event 0A02\ntime 12\nstage sea 11 102\nuntil player\nwait 300\ndialog 480\n");
            else add("time %d\nwait 45\n", hour);
            for (int hd : {0, 1}) {
                const char c = hd ? 'h' : 'n';
                const int n = hour < 0 ? 24 : hour;
                add("hd %s\nwait 12\nshot sea%c%d\nmeasure sea%c%d 45\npair wave%c%d\n",
                    hd ? "on" : "off", c, n, c, n, c, n);
            }
        }
        break;
    }
    case 8614: { // The old kingdom: original mask vs skipping a fully transparent drawing.
        add("event 2D01\ntime 12\nstage Hyrule 0 0\nuntil player\nwait 90\n");
        for (int hd : {0, 1}) {
            add("hd %s\nwait 20\n", hd ? "on" : "off");
            unsigned n = 0;
            for (int k : {50, 47, 47, 50}) {
                add("hdtry %d\nwait 8\nshot mask%d_%u\nmeasure mask%d_%u 60\n", k, hd, n, hd, n);
                ++n;
            }
        }
        break;
    }
    case 8613: { // Right-hand prompts changing under load, including a return to the original aspect.
        add("%sevent 2D01\ntime 12\nstage sea 11 0\nuntil player\nwait 70\nhdtry 46\n", kGear);
        for (int hd : {0, 1}) for (int wide : {1, 0}) {
            add("hd %s\nshape %s\nwait 10\nshot ui%d%d_idle\nhold none 60 0.65 0.7\nwait 10\n"
                "pair ui%d%d_run\npress A 3\nwait 4\npair ui%d%d_roll\nwait 28\npress B 3\nwait 5\n"
                "pair ui%d%d_cut\nwait 30\nshot ui%d%d_end\n",
                hd ? "on" : "off", wide ? "wide" : "original", hd, wide, hd, wide, hd, wide, hd, wide, hd, wide);
        }
        add("hdtry 0\nshape wide\n");
        break;
    }
    case 8612: { // Right edge with the 2D lists drawn and omitted, same camera, both aspect ratios.
        add("%sevent 2D01\n", kGear);
        static const char* const scenes[]{"sea 11 0", "M_NewD2 0 0", "sea 11 102"};
        for (unsigned i = 0; i < 3; ++i) {
            add("time 12\nstage %s\nuntil player\nwait 90\n", scenes[i]);
            for (int hd : {0, 1}) for (int wide : {1, 0}) {
                add("hd %s\nshape %s\n", hd ? "on" : "off", wide ? "wide" : "original");
                for (int hud : {1, 0}) {
                    add("hdtry %d\nfollow 310 75 20 45\nwait 10\nshot s%u%d%d%d\n"
                        "follow 310 75 20 45 3\nwait 6\npair r%u%d%d%d\n", hud ? 0 : 45,
                        i, hd, wide, hud, i, hd, wide, hud);
                }
            }
            add("hdtry 0\nshape wide\nfollow off\n");
        }
        break;
    }
    case 8611: { // Matched views, then consecutive frames while turning. Same camera path in both modes.
        add("%sevent 2D01\n", kGear);
        static const char* const places[]{"sea 11 0", "sea 13 0", "A_mori 0 0", "M_NewD2 0 0",
                                          "Cave10 4 0", "Hyrule 0 0", "Hyroom 0 0", "sea 11 102"};
        for (unsigned n = 0; n < sizeof places / sizeof *places; ++n) {
            add("time 12\nstage %s\nuntil player\nwait 90\n", places[n]);
            for (int hd = 0; hd < 2; ++hd) {
                const char c = hd ? 'h' : 'n';
                add("hd %s\ntime 12\nfollow 330 110 0 40\nwait 12\nshot %c%u_a\nmeasure %c%u 60\n",
                    hd ? "on" : "off", c, n, c, n);
                add("follow 330 110 120 40\nwait 6\nshot %c%u_b\nfollow 330 110 180 40 4\nwait 6\n", c, n);
                for (unsigned p = 0; p < 3; ++p) add("pair %c%u_%u\nwait 5\n", c, n, p);
                add("follow off\n");
            }
        }
        break;
    }
    case 8610: { // Link's shadow on himself and the round light of the air: as it is, without the one, without the other; then in motion
        add("%sevent 2D01\ntime 12\nhd on\n", kGear);
        static const char* const places[]{"sea 44 0", "sea 2 0", "sea 38 0", "sea 7 0", "LinkRM 0 1"};
        for (unsigned n = 0; n < 5; ++n) {
            add("stage %s\nuntil player\nwait 60\n", places[n]);
            for (int side = 0; side < 360; side += 60) {
                add("follow 130 30 %d 55\nwait 10\n", side);
                for (int k : {0, 43, 44}) add("hdtry %d\nwait 3\nshot u%u_%03d_%d\n", k, n, side, k);
            }
            for (int k : {0, 43, 44, 0}) {
                static unsigned at;
                add("hdtry %d\nwait 4\nmeasure u%u_%d_%u 40\n", k, n, k, at++);
            }
            add("hdtry 10\nwait 1\nhdtry 0\n");
            // The eye goes around him slowly, then he runs in a circle
            add("follow 130 30 40 55 2\nwait 8\n");
            for (int i = 0; i < 16; ++i) add("shot v%u_%02d\nwait 1\n", n, i);
            add("follow 160 40 40 55 0\nhold none 60 0.7 0.7\nwait 12\n");
            for (int i = 0; i < 12; ++i) add("shot w%u_%02d\nwait 1\n", n, i);
            add("wait 40\nfollow off\n");
        }
        // Others: the grandmother, Tetra, Zelda
        for (const char* stage : {"LinkUG 0 0", "Asoko 0 0", "Hyrule 0 0"}) {
            static unsigned at;
            const unsigned n = at++;
            add("stage %s\nuntil player\nwait 60\nshot x%u_a\nfollow 260 60 0 60\nwait 10\nshot x%u_b\nfollow 260 60 180 60\nwait 10\nshot x%u_c\nfollow off\n", stage, n, n, n);
        }
        break;
    }
    case 8609: // What the parts of the HD mode cost the GPU, and what it saves to throw away early what lies behind something
        add("%sevent 2D01\ntime 12\nhd on\nstage sea 44 0\nuntil player\nwait 60\nfollow 330 40 20 50\nwait 8\n", kGear);
        for (int k : {0, 30, 28, 29, 31, 27, 40, 41, 42}) add("hdtry %d\nwait 4\nmeasure q%d 40\nshot q%d\n", k, k, k);
        add("hdtry 10\nwait 1\nhd off\n");
        for (int k : {0, 40, 41, 42}) add("hdtry %d\nwait 4\nmeasure qn%d 40\nshot qn%d\n", k, k, k);
        add("hd on\nfollow off\n");
        for (const char* stage : {"sea 1 0", "sea 38 0", "sea 4 0", "Hyrule 0 0"}) {
            static unsigned at;
            const unsigned n = at++;
            add("hdtry 0\nstage %s\nuntil player\nwait 60\n", stage);
            for (int k : {0, 30, 28, 40}) add("hdtry %d\nwait 4\nmeasure r%u_%d 40\nshot r%u_%d\n", k, n, k, n, k);
            add("hdtry 10\nwait 1\n");
        }
        break;
    case 8608: // Light along edges and the glow beside bright water: as it is, the edges in red, the glow as it was
        add("%sevent 2D01\ntime 12\nhd on\n", kGear);
        for (const char* stage : {"sea 44 0", "sea 11 0", "sea 6 0", "sea 46 0"}) {
            static unsigned at;
            const unsigned n = at++;
            add("stage %s\nuntil player\nwait 60\n", stage);
            for (int side : {0, 120, 180}) {
                add("follow 170 40 %d 60\nwait 10\n", side);
                for (int k : {0, 25, 26, 7}) add("hdtry %d\nwait 3\nshot e%u_%d_%d\n", k, n, side, k);
                add("hdtry 10\nwait 1\nhdtry 0\n");
            }
            add("follow off\n");
        }
        break;
    case 8605: // Shadows in motion: pictures of steps in a row while the eye goes around, first slowly, then as fast as a player turns it
        add("%sevent 2D01\ntime 12\n", kGear);
        for (int hd = 1; hd >= 0; --hd) {
            const char c = hd ? 'h' : 'n';
            add("hd %s\nstage sea 44 0\nuntil player\nwait 60\nfollow 330 110 30 40 1\nwait 10\n", hd ? "on" : "off");
            for (int i = 0; i < 24; ++i) add("shot %c1_%02d\nwait 1\n", c, i);
            add("follow 330 60 90 40 9\nwait 6\n");
            for (int i = 0; i < 24; ++i) add("shot %c2_%02d\nwait 1\n", c, i);
            // Under the pier and on the rocky slope of Shark Island (entry 0)
            add("follow off\nmove 0 -160 60\nwait 40\nfollow 260 40 20 40 1\nwait 6\n");
            for (int i = 0; i < 24; ++i) add("shot %c3_%02d\nwait 1\n", c, i);
            add("stage sea 38 0\nuntil player\nwait 60\nfollow 330 110 0 40 1\nwait 10\n");
            for (int i = 0; i < 24; ++i) add("shot %c4_%02d\nwait 1\n", c, i);
        }
        break;
    case 8210: // The switch of the HD mode, New 3DS: touched while the game goes on, and what the next pictures show
        add("time 12\nstage sea 11 0\nuntil player\nwait 60\ntap 260 18\nwait 4\nbottom home\ntap 160 88\nwait 6\nbottom off\nmeasure off 60\nshot off\n"
            "tap 287 103\nwait 1\nshot on1\nwait 1\nshot on2\nwait 6\nbottom on\nshot on8\nmeasure on 60\nshot on70\n"
            "tap 287 103\nwait 1\nshot off1\nwait 1\nshot off2\nwait 6\nshot off8\nmeasure again 60\n");
        for (int i = 0; i < 20; ++i) add("tap 287 103\nwait %d\n", 1 + i % 4);   // Quickly, again and again
        add("wait 10\nshot end\nbottom end\n");
        break;
    case 8209: // The logos: the lower screen stays black until the title comes
        for (int i = 0; i < 16; ++i) add("wait 20\nshot logo%d\nbottom logo%d\n", i, i);
        add("until title\n");
        for (int i = 0; i < 12; ++i) add("wait 4\nshot title%d\nbottom title%d\n", i, i);
        break;
    case 8203:
        add("until title\nwait 90\nlastshot title\nbottom title\nuntil movie\nwait 120\nlastshot film\nbottom film\n"
            "wait 40\nmeasure loop 300\nuntil title-return\nwait 60\nlastshot back\nbottom back\n");
        break;
    case 8205:
        add("event 2D01\ntime 12\nstage LinkRM 0 1\nuntil player\nwait 75\n"
            "tap 160 17\nwait 18\nbottom house\nshot house\ntap 68 149\nwait 12\nbottom housezoom\n"
            "stage sea 2 1\nuntil player\nwait 50\nbottom water\nshot water\n"
            "stage Hyrule 0 0\nuntil player\nwait 75\nbottom castle\nshot castle\n");
        break;
    case 8208:
        add("event 2D01\ntime 12\nstage sea 1 0\nuntil player\ntap 160 17\nwait 29\n"
            "measure devil 90\nshot devil\nbottom devil\ntap 68 149\nwait 36\nbottom devilzoom\n"
            "press none 16 0.5 0.45\nwait 35\nbottom devilmoved\ntap 68 149\nwait 30\nbottom devilback\n"
            "stage sea 4 1\nuntil player\nwait 90\nbottom windisle\n"
            "stage M_NewD2 0 0\nuntil player\nwait 300\nbottom dragon\ntap 68 193\nwait 40\nbottom dragonfloor\n");
        break;
    case 8207:
        add("%s", kIsland);
        add("groundaudit on\nprobe 120\nwait 30\npress none 10 0.5 0.4\n"
            "stage M_NewD2 0 0\nuntil player\nwait 70\nprobe 120\nwait 30\ngroundaudit off\n");
        break;
    case 8206:
        add("%s%s", kGear, kIsland);
        add("measure items 120\nbottom fps\nshot shield\ntap 258 213\nbottom shieldgear\ntap 160 210\ntap 160 17\nwait 30\nmeasure map 120\nshot sea\nbottom sea\n"
            "wait 30\ntimings on\nmeasure actors 75\ntimings off\n"
            "stage LinkRM 0 1\nuntil player\nwait 50\nbottom house\nshot house\n"
            "wait 40\nmeasure indoors 120\ntap 68 149\nwait 20\nbottom housezoom\n");
        break;
    case 8204:
        add("%s", kIsland);
        add("measure items 300\ntap 160 18\nwait 60\nmeasure island 300\n"
            "tap 68 149\nwait 60\nhold none 80 0.6 0.4\nmeasure moving 120\n"
            "stage sea 11 0\nuntil player\nwait 60\nmeasure windfall 300\n"
            "stage M_NewD2 0 0\nuntil player\nwait 60\nmeasure dungeon 300\n"
            "stage Hyroom 0 0\nuntil player\nwait 90\nmeasure hyroom 300\n");
        break;
    default: {
        // 100000 + first * 100 + count. Indices are 0-based in places.inc.
        // Boot both fortress towers independently, before the rescue event.
        // 200000 instead: the same rooms with the HD mode on, New 3DS.
        // 300000 and 400000: the same, but he plays there by himself for 50 seconds a room.
        // 500000: survey both modes with a fresh spawn per mode. Record the player
        // before and after input, measure outside capture time, then take three
        // successive refreshes as the camera follows the moving player.
        if (test < 100000 || test > 599999) return nullptr;
        if (test >= 300000) {
            const unsigned from = test % 100000 / 100, rooms = test % 100;
            if (!rooms || from + rooms > tour::kRoomCount) return nullptr;
            bool tower = false;
            for (unsigned i = from; i < from + rooms; ++i) {
                const char* name = stageAt(i)->name;
                if (!std::strcmp(name, "Mjtower") || !std::strcmp(name, "M2tower")) tower = true;
            }
            if (tower && rooms != 1) return nullptr;
            if (!tower) add("%sequip X 2D\nequip Y 31\nequip Z 27\nevent 2D01\n", kGear);
            if (test >= 500000) {
                for (int hd = 0; hd < 2; ++hd) {
                    const char c = hd ? 'h' : 'n';
                    add("hd %s\n", hd ? "on" : "off");
                    for (unsigned i = from; i < from + rooms; ++i) {
                        const auto& r = tour::kRooms[i];
                        add("time 12\nstage %s %d %d\nuntil player\nwait 60\nshot %c%u_in\n",
                            stageAt(i)->name, int(r.room), int(r.point), c, i);
                        add("follow 270 80 120 50 2\nwait 6\nhold none 52 0.7 0.6\nmeasure %c%u 45\npair %c%u\n"
                            "shot %c%u_out\nwait 9\nfollow off\n", c, i, c, i, c, i);
                    }
                }
                break;
            }
            add("hd %s\n", test >= 400000 ? "on" : "off");
            for (unsigned i = from; i < from + rooms; ++i) {
                const auto& r = tour::kRooms[i];
                add("time %d\nstage %s %d %d\nuntil player\nwait 40\nplay r%u 1500 %u\n", 8 + int(i % 4) * 4, stageAt(i)->name, int(r.room), int(r.point), i, i);
            }
            break;
        }
        const bool hd = test >= 200000;
        const unsigned first = test % 100000 / 100, count = test % 100;
        if (!count || first + count > tour::kRoomCount) return nullptr;
        for (unsigned i = first; i < first + count; ++i) {
            const auto* stage = stageAt(i);
            if (!stage) return nullptr;
            const auto& r = tour::kRooms[i];
            const auto* name = stage->name;
            const bool tower = !std::strcmp(name, "Mjtower") || !std::strcmp(name, "M2tower");
            if (tower && count != 1) return nullptr;
            if (i == first && !tower) add("event 2D01\n");
            if (hd) {
                if (i == first) add("hd on\n");
                add("time 12\nstage %s %d %d\nuntil player\n", name, int(r.room), int(r.point));
                add("tap 160 17\nwait 49\nmeasure h%u 40\ntime 12\nwait 2\nlastshot h%u\n", i, i);
                continue;
            }
            add("time 12\nstage %s %d %d\nuntil player\n", name, int(r.room), int(r.point));
            add("tap 160 17\nwait 29\nmeasure %s_%d 90\nshot %s_%d\nbottom %s_%d\n",
                name, int(r.room), name, int(r.room), name, int(r.room));
        }
    }
    }
    add("end\n");
    return good ? plan : nullptr;
}

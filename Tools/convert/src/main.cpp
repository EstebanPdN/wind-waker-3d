// The Mac's converter: reads the owner's disc image and prepares what the New 3DS draws.
#include "disc.hpp"
#include <cstdio>
#include <exception>
#include <string>

namespace ww::convert {
int survey(const Disc& disc, const std::string& programs);
int checkLooks(const Disc& disc, const std::string& report);
int listFiles(const Disc& disc, const std::string& part);
int listImages(const Disc& disc, const std::string& part, const std::string& folder);
int showModel(const Disc& disc, const std::string& path);
int checkModels(const Disc& disc, const std::string& part, bool pixels);
int exportFiles(const Disc& disc, const std::string& part, const std::string& folder);
int checkSwaps(const Disc& disc);
int writeParts(const Disc& disc, const std::string& path);
int pack(const Disc& disc, const std::string& path, bool films, const std::string& part);
}

int main(int argc, char** argv) {
    using namespace ww::convert;
    const std::string command = argc > 1 ? argv[1] : "";
    try {
        if (command == "survey" && argc >= 3) {
            const Disc disc(argv[2]);
            return survey(disc, argc > 3 ? argv[3] : "");
        }
        if (command == "looks" && argc >= 3) {
            const Disc disc(argv[2]);
            return checkLooks(disc, argc > 3 ? argv[3] : "");
        }
        if (command == "list" && argc >= 3) {
            const Disc disc(argv[2]);
            return listFiles(disc, argc > 3 ? argv[3] : "");
        }
        if (command == "images" && argc >= 3) {
            const Disc disc(argv[2]);
            return listImages(disc, argc > 3 ? argv[3] : "", argc > 4 ? argv[4] : "");
        }
        if (command == "check" && argc >= 3) {
            const Disc disc(argv[2]);
            return checkModels(disc, argc > 3 ? argv[3] : "", argc < 5);
        }
        if (command == "export" && argc >= 5) {
            const Disc disc(argv[2]);
            return exportFiles(disc, argv[3], argv[4]);
        }
        if (command == "swaps" && argc >= 3) {
            const Disc disc(argv[2]);
            return checkSwaps(disc);
        }
        if (command == "parts" && argc >= 4) {
            const Disc disc(argv[2]);
            return writeParts(disc, argv[3]);
        }
        if (command == "pack" && argc >= 4) {
            const Disc disc(argv[2]);
            const std::string option = argc > 4 ? argv[4] : "";
            return pack(disc, argv[3], option != "nofilms", argc > 5 ? argv[5] : "");
        }
        if (command == "show" && argc >= 4) {
            const Disc disc(argv[2]);
            return showModel(disc, argv[3]);
        }
        std::fprintf(stderr, "usage: wwconvert pack <disc.iso> <file> [nofilms|all [part of a path]]    write the console's data file\n"
                             "       wwconvert survey <disc.iso> [programs.txt]\n"
                             "       wwconvert looks <disc.iso> [report.txt]    compile every colour program and compare it with the source\n"
                             "       wwconvert check <disc.iso> [part of a path [quick]]    convert every model, table and image in memory and check them;\n"
                             "                                                               quick: without the pixels\n"
                             "       wwconvert export <disc.iso> <part of a path> <folder>    write converted files, for the viewer\n"
                             "       wwconvert swaps <disc.iso>    list the places where images of different kinds follow each other\n"
                             "       wwconvert parts <disc.iso> <file>    write the drawings that lie inside the original's programs\n"
                             "       wwconvert list <disc.iso> [part of a path]\n"
                             "       wwconvert images <disc.iso> [part of a path [folder]]    list the single images (BTI); write them as TGA files\n"
                             "       wwconvert show <disc.iso> <part of a model's path>\n");
        return 2;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "wwconvert: %s\n", e.what());
        return 1;
    }
}

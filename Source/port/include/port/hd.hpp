// The HD mode of the New 3DS: the light of the Wii U version, with what a colour cannot say (render::Hd).
//
// The Wii U file of every scene has the GameCube's palettes of light, sky and fog in the same order, with other colours
// and a strength for each. Tools/3ds/pack_hd_light.py brings them into the disc's layout, so the game's own code mixes
// them by hour, weather and room as it always did. A build without that file, an Old 3DS and a scene the file does not
// know keep the GameCube's light.
#ifndef WW_PORT_HD_HPP
#define WW_PORT_HD_HPP

struct stage_palet_info_class;
struct stage_vrbox_info_class;
namespace native { struct Model; }

namespace hd {

void provide(const void* light, const void* tints); // hd_light.dat and hd_tints.dat (or null), for good
bool on();                           // Chosen, and this console can

// The scene's own palettes and where the game keeps the ones in use; both stay where they are until the next scene.
void scene(const char* name, stage_palet_info_class** palettes, int paletteCount, stage_vrbox_info_class** skies, int skyCount);
void step();                         // Before the light of a step is mixed: puts the right palettes there
// The strengths, mixed like the colours: from a to b by ab, from c to d by ab, between the two by cd.
void mix(const stage_palet_info_class* a, const stage_palet_info_class* b, float ab,
         const stage_palet_info_class* c, const stage_palet_info_class* d, float cd);

void person(float x, float y, float z); // Whom the picture is about: gets the finest shadows. Before begin()
// Before the scene is drawn: from where it is seen, where the sun, the moon or the light of a house stands, and whether
// this is under the open sky.
void begin(const float (&view)[3][4], const float (&sun)[3], bool open);
// A lamp or a fire of the game, before begin(): where it is, how strong, and its colour as the game keeps it.
void lamp(float x, float y, float z, float power, int r, int g, int b);
void sky();                      // This step has a sky
void horizon(unsigned char r, unsigned char g, unsigned char b); // On a sky of this colour: the bright air above the sea
void rooms();                        // A room came or went
bool shadows();                      // The sun's, of everything: the round patches under things are left out
// Persons keep an outline of their own, which is finer than the sun's image: which way it falls, of length 1 (false: as
// the game has it), and what it leaves of a ground lit by a light of this colour, 255: all.
bool sunWay(float (&way)[3]);
void shaded(const int (&light)[3], unsigned char (&left)[3]);
// The shadow colour of plants, out of a room's: leaves keep the light of the air from one another.
void plantShade(int (&colour)[3]);
// The light painted on a scene's vertices: caves and corners are darker in the Wii U version. Called for every model that
// is about to be drawn; does something when the mode has changed since the last time, or the model is new.
void tint(const native::Model& model);
// Whether that light is on this model now. Only materials that mix light by vertex colour use it.
bool painted(const native::Model& model);
void end();                          // Behind it, before what copies the picture and what is flat

} // namespace hd

#endif // WW_PORT_HD_HPP

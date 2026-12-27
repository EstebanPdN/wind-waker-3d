// Scenes for what the game draws by hand: marks, copies of the picture, outlines, questions to the depth, plants, films.
// Most of them know what must come out and say so in the log.
#ifndef WW_VIEWER_HAND_HPP
#define WW_VIEWER_HAND_HPP

#include <string>

namespace viewer::hand {

// Files of the viewer's folder that the scenes need. Without them only those scenes stay empty.
void load(const std::string& folder);
bool known(const std::string& name);
void draw(const std::string& name, unsigned step);
// After the last step has been drawn: compares the picture and the answers with what must be there.
bool check(const std::string& name);

} // namespace viewer::hand

#endif // WW_VIEWER_HAND_HPP

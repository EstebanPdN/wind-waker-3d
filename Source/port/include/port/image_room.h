#pragma once
// The game reads the images of its menus from the archives into places of a fixed size. In the PICA's formats the images
// take more than on the disc: sides that are powers of two, and smaller copies. A place that is too small cuts the upper
// rows off; the archive says so in the log.
// The numbers are the largest file of each kind ("wwconvert images" lists them).
#define PORT_ICON_ROOM 0x5600    // itemicon.arc, acticon.arc and the words and titles of the menus
#define PORT_CHART_ROOM 0x5600   // Fmap.arc: the squares of the sea chart
#define PORT_MESSAGE_ROOM 0x15600 // The frames of the messages

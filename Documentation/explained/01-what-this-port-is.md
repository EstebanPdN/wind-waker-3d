# What this port is

*The Wind Waker* came out for the GameCube in 2002. For years, volunteers have been turning its program back into
readable source code. This is called a decompilation. It is not a copy of Nintendo's source code: it is new code that
produces the same program.

With that code, the game no longer has to be imitated by an emulator. It can be **built again** for another machine.
That is a port. The New 3DS runs the real game logic of The Wind Waker, compiled for its own processor.

The data is another matter. Models, music and texts belong to the game disc. This project contains none of it. A
program on the Mac reads the player's own disc and prepares the files for the 3DS.

## The two machines

| | GameCube | New 3DS |
| --- | --- | --- |
| Processor | One core, 486 MHz | Four cores, 804 MHz |
| Memory | 24 MB + 16 MB | 256 MB, up to 124 MB for a game |
| Graphics chip | Flipper, 162 MHz, 16 colour stages | PICA200, 268 MHz, 6 colour stages |
| Picture | 640×480, 30 per second in this game | 400×240, 60 per second is our target |

The New 3DS has more memory and more cores, but its graphics chip thinks in a different way. That difference is the
main work of this port.

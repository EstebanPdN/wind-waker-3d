# Sixty pictures from thirty steps

The Wind Waker calculates its world thirty times per second. Jumps, enemies, music cues and puzzles all count those
steps. If the game simply ran twice as fast, everything would happen in half the time. If every movement were halved,
hundreds of timers and formulas would have to change, and the game would no longer be the original.

So the steps stay as they are. The engine adds a picture between them.

For every object, the engine remembers where it was one step ago and where it is now. From that it draws two pictures:

1. The world halfway between the last step and this one.
2. The world exactly at this step.

The result is 60 different pictures per second with the original game logic.

## The details that matter

- **The camera is interpolated too**, as a real movement and turn. Otherwise the picture would shrink a little when
  the camera turns quickly.
- **Cuts are recognised.** When the camera jumps to another place, no picture is invented between the two places.
- **New objects appear where they are**, not flying in from the middle of the world.
- **Menus and texts are not interpolated.** They stay sharp.

The price is one step of delay for the halfway picture: about 17 thousandths of a second.

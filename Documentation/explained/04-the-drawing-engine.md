# The drawing engine

The engine takes a list of things to draw and turns it into commands for the PICA200.

## Three workers

- **The game** runs on the first processor core. Thirty times per second it moves the world one step forward and
  notes down what must be drawn: this model, in this place, with this light. Writing the note is quick.
- **The painter** runs on another core. It reads the notes and writes the command list for the graphics chip, sixty
  times per second.
- **The graphics chip** executes the finished list while the painter already writes the next one.

Nobody waits for anybody unless one of them falls behind.

## Toon shading

The Wind Waker looks like a cartoon because light does not fade softly. Every figure has a lit side and a dark side
with a sharp border.

The original does this with a trick, and we use the same one. The strength of the light at each corner of the model
is not used as brightness. It is used as a **position in a small image**. That image is dark on the left and bright
on the right, with a hard step between them. The PICA200 can do exactly this.

## A screen that lies on its side

The upper screen of the 3DS is built in sideways. In memory it is 240 pixels wide and 400 high. The engine turns the
world by a quarter, so that no finished picture has to be turned afterwards.

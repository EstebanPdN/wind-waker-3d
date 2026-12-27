# Shadows with marks

Look at a figure in The Wind Waker: below it lies a shadow that bends over stairs and stones. How does a flat shadow
follow the ground?

## The idea

Imagine the shadow as a solid block that hangs under the figure and is pushed into the ground. The shadow is
wherever the ground is **inside** the block.

- If the ground is behind the front of the block, it could be inside.
- If the ground is also in front of the back of the block, it is inside.

## The original

The GameCube has no place to remember "this pixel is inside". The original game uses the alpha of the picture as a
notepad. That works, but every shadow has to be written, read and cleaned up again, and the picture's alpha is no
longer free for anything else.

## The New 3DS

The graphics chip of the 3DS has something the GameCube did not have: a **stencil buffer**. It is a small number for
each pixel that never appears in the picture. The port uses it as the notepad:

1. The front of the block raises the number where the ground lies behind it.
2. The back of the block paints the shadow, but only where the number is raised, and lowers it again.

The notepad cleans itself, and many shadows can be drawn together.

## The same trick elsewhere

- **The glow around lamps** is a ball. Only what lies inside the ball becomes brighter.
- **The light from a mirror** falls on the ground like a bright shadow.
- **The picto box** gives every important figure a number from 1 to 255. When you take a photo, the game counts the
  numbers and knows who is in it, how large, and whether something stands in the way.

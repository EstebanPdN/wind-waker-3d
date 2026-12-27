# Why nothing is translated

A GameCube game talks to its graphics chip in a language called GX. A 3DS does not understand it.

There are two ways to solve this:

1. **Put a translator in the middle.** The game keeps speaking GX, and a program translates every sentence while the
   game runs.
2. **Teach the game the new language.** Every place that draws is rewritten for the chip of the 3DS.

The first way gives pictures quickly. That is why most ports begin there. The price is paid sixty times per second:
every colour, every matrix and every triangle passes through the translator before anything is drawn.

We know that price. In our Twilight Princess port, drawing Link alone cost 4.3 to 6 ms on the main processor core,
and most of it was translation. A picture at 60 per second only has 16.7 ms for everything.

So this port has a rule number one: **no line of code translates GX.** Not even for a first test, because temporary
solutions stay.

## What it buys

On the real console, the native engine of this port needs 0.34 ms on the main core to draw Link's body.
The two numbers do not measure exactly the same scene, so they are not a fair race. But they show the size of the
difference.

## What it costs

5,710 drawing calls in 86 files of the game had to be rewritten by hand. The first complete picture of the game
arrives later. It arrives only once.

On 2026-12-24 the counter reached zero. All 895 source files of the game compile for the New 3DS, and none of them
calls GX any more. That does not mean that every picture is right: the new drawing still has to be looked at, piece
by piece.

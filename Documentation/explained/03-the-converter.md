# The converter

The disc was made for the GameCube: numbers are stored in the opposite byte order, images are cut into blocks that
only the GameCube understands, and triangles are packed in long strips.

A console could repair all that while the game loads. But then the player waits, and the 3DS works on something that
never changes. So the work is done once, on the Mac.

## What it does with a model

1. It reads the original model completely.
2. It turns the strips into simple triangles and orders them so that the graphics chip can reuse finished corners.
3. It cuts large models into small groups, so that everything behind the camera can be skipped.
4. It converts the images to formats of the PICA200.
5. It writes everything in the exact form the graphics chip reads. On the console, the file goes into memory and is
   used where it lies. Nothing is unpacked or copied.

## What it does with a material

This is the interesting part. On the GameCube, a surface can pass through up to 16 small calculations that mix
light, shadow and images. The PICA200 has six.

The converter treats the original material like a mathematical formula. It simplifies it, removes what has no effect
and looks for a formula with the same result that fits in six stages. In the end it proves its work: it computes
both formulas for many colours and compares them.

Of the 11,553 materials on the disc, 11,461 differ by 2 of 255 brightness steps or less on average. The remaining 92
are on a list, by name.

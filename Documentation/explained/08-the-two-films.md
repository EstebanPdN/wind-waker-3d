# The two films

More than half of the disc is film. Two files hold 17,289 pictures: the demonstration that starts when you wait at
the title, and the staff roll with its bubbles. Together they are 620 MB of 1,086 MB.

Each picture is stored almost like a JPEG photo, 640 pixels wide and 480 high. The upper screen of the 3DS shows a
film of 320 by 240. Exactly half.

## Working half as much

The simple way would be to unpack the whole photo and then shrink it. Three quarters of the work would be thrown
away.

A JPEG does not store pixels. It stores patterns: first the average of a small square, then broad waves, then finer
and finer ones. The finest waves are exactly the details that vanish when the picture is halved. So the decoder of
this port never calculates them. It builds the small picture directly from the broad patterns.

## The chip mixes the colours

A film picture has three layers: brightness, blue and red. Turning them into red, green and blue is the same small
sum for every pixel, 76,800 times per picture. A processor needs time for that. The graphics chip does it on the way
to the screen.

A nice coincidence helps. JPEG works in squares of 8 by 8, and the images of the PICA200 are also stored in squares
of 8 by 8. A finished square goes straight to its place in memory.

## Proof

The decoder was tested on the Mac with every one of the 17,289 pictures, and samples were compared with an ordinary
decoder. On average the brightness is the same. The differences lie on the edges, where our pictures are a little
sharper.

# Testing on a real console

An emulator is good for finding mistakes quickly. It is not good for measuring speed: it does not imitate how the
memory and the graphics chip of the 3DS slow each other down.

So there are three places to test, and each one answers another question.

| Place | Question |
| --- | --- |
| Mac reference | What should the picture look like? |
| Emulator (Azahar) | Does the program do the right thing? |
| Real New 3DS | How fast is it, and does it survive the real machine? |

The console test is automatic. A tool on the Mac sends the program to the New 3DS, starts it, waits for it to end and
collects pictures and a log. The program itself decides what to measure. The first run drew 28 scenes and brought
back 28 pictures and one line of numbers for each of them.

## The rule for numbers

"It runs at 60" is not a result. A result names the scene, the average, the worst picture and the number of late
pictures, and it comes from the console.

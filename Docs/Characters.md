# Characters

[Back to the documentation](README.md)

The characters are the original game's own models. What is new is worked out while the game runs, so nothing of them has to be downloaded.

## Fur

Fur used to be painted on, with a few loose tufts. Now it has depth: hairs that stand off the body, lie the way they would grow and end in points. It bends in the wind and swings when a character moves.

Whatever happens to a character happens to the fur too. Rain and water make it cling together in strands, snow lies on the ends of the hairs, and sand, mud and blood stay in it.

| Race | Fur |
|---|---|
| Rabbits | Soft and dense, of middle length |
| Cats | Short, fine and glossy, lying flat |
| Rats | Very short, coarse and uneven, with thin places |
| Dogs | Coarser, longer round the neck and over the shoulders |
| Wolves | Short, pale underfur with long, coarse hairs over it, in large tufts, and a mane |

You can switch it off in **Settings > Graphics > Character Fur**.

## How it works

- **Where it grows.** Most outfits of the original game have a colour map that says which part is fur and which is cloth. The game reads it from your own copy. `Data/Fur/coats.txt` holds the exceptions.
- **How long it is.** That follows from the skeleton: short on the muzzle, ears, hands and feet, long on the back and the tail.
- **Drawing.** The body is drawn again in 4 to 28 layers, fewer the further away it is. The first pass cuts the hairs out of the layers. The second lights them, once for each pixel. Far away the fur gets shorter and fades into the painted one.
- **Light.** Hairs shine along their length, in the colour of the fur, and the ends let the sun through.

In a test before each race had its own fur, twelve characters filling the screen took 0.8 ms longer to draw (GeForce RTX 5070 Ti, 2560 x 1440, DLSS Quality, ray tracing on).

## For mod authors

A character of yours gets fur by itself if its object file has a colour map (`PaletteMap`) with a channel labelled `Fur`. What kind of fur depends on the path of the body's model: `/cats/`, `/rats/`, `/dogs/` or `wolf` in it give that race's, anything else a rabbit's.

## In the code

`Source/Graphics/fur.h` explains the design; `Data/GLSL/fur.glsl` has the hairs and their light.

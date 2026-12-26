# Generated maps

[Back to the documentation](README.md)

Generated maps are picked in the camp when the host chooses the next game, and can be played alone as well. Each takes a few seconds to make and is gone once it has been played: the next one is always new.

They are made from the game's own trees, plants, stones and buildings, so nothing has to be downloaded.

<table>
<tr>
<td width="50%"><img src="Images/arena.jpg" alt="A generated arena"></td>
<td width="50%"><img src="Images/landscape.jpg" alt="A generated coast"></td>
</tr>
<tr>
<td>An arena</td>
<td>A landscape: the coast</td>
</tr>
</table>

## Arenas

An abandoned field in a dense forest: an old farm's plots behind their fences, and one thing in the middle to remember the map by. That can be a roofless farmhouse, a great old tree, a ruin, a dry pond or a giant fallen trunk. The outline and the forest change too.

Before a match begins, the plan is checked:

- nearly all of the open ground can be reached;
- every start has a way to the middle and stands clear of everything;
- opponents' starts are at least 11.5 metres apart;
- the two starts of a duel are about level.

## Landscapes

About a square kilometre to walk, with a path through it. There are no enemies or goals yet.

There are nine forms: river valley, lake basin, rolling woods, lone mountain, dry canyons, long ridge, joined bowls, fen and coast. They come from a shuffled deck, so you see each of them once before any comes again. What grows there is chosen apart from the form, so the same form can return as another place: a fir wood, a golden broadleaf wood, or a heath under pines.

## How a landscape is made

1. **The land.** The form is laid out on a grid of 1024 x 1024 points, one a metre.
2. **Water and paths.** Rivers, lakes, brooks, ponds and the path are cut into it.
3. **Cover.** Rock, sand and soil follow slope, wetness and wear. Then come the woods, bushes, grass and flowers.
4. **Unevenness.** Mounds, hollows and tussocks are added last, as each kind of ground has them.
5. **The mesh.** The ground is thinned from two million triangles to about 300,000. Trees and stones are then set down on that final surface, so they neither float nor sink.
6. **The check.** A landscape is refused if, for example, the path is too steep, a brook runs uphill or dry, a tree's root is out of the ground, or something blocks the way.

**Trees and plants.** The game's tree prefabs are 6 to 51 objects each, drawn whole at any distance. They are rebuilt once on your PC into a trunk, leaves, and simpler versions for further away. That is why the first generated map takes longer. Their bark, and that of fallen logs and stumps, is laid on at its true size from photo scans by [Poly Haven](https://polyhaven.com).

**Ground.** Grass, leaves, soil, sand, gravel and rock are photo scans from [Poly Haven](https://polyhaven.com), shown at their true size, with their own relief and roughness. The arenas and the camp use them too.

## The same map for everyone

Online, the host sends only a short recipe: the kind of map, the seed and a few settings. Every player's game builds the map from it, then compares a fingerprint with the host's. If one comes out different, the host sends the files themselves.

For this to work, a seed must give the same map on every PC. The generator therefore has its own random numbers and its own sine, cosine and powers, since the system's can differ in the last digits from one processor to the next.

## In the code

`Source/MapGen` holds the generator. `mapgen.h` and `field.h` are the arenas, `land.h` the landscapes, and `generated_arena.cpp` connects it to the game. The files of the current map are written to `_gen` folders in the game's write folder, and removed with the next map or the next start.

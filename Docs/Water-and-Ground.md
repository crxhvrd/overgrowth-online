# Water and ground

[Back to the documentation](README.md)

This is about generated maps and the camp by the lake. The original levels keep the water and ground they had.

All of it was tested on Vulkan. Water, sand and uneven ground don't need the live sky, but they haven't been tested on OpenGL. What comes from the weather, such as snow, ice and puddles, does need it: see [Weather and seasons](Weather-and-Seasons.md).

## Water

There are five kinds of water: lakes, ponds, rivers, fens and the sea. Each has its own colour, waves and shore. Brooks run down to them on most maps.

- **Waves** follow the wind: its strength, and how far it has blown over open water. They use a spectrum measured on real water (JONSWAP) and are computed every frame.
- **At the shore** they steepen, break, and run up the bank and back. They leave foam and wet sand behind.
- **Around characters** there are rings, wakes, splashes and foam. The water near the camera is a small simulation of its own.
- **Rivers and brooks** have a current that follows the slope. It carries leaves and foam.
- **Rain** makes lakes and rivers muddier for a while.

What it does to a character:

- Wading slows you, more the deeper it is. The current pulls a little.
- Water breaks a fall.
- **There is no swimming yet.** Where the water is over your head you sink. You can walk out along the bottom, but you drown after about 10 seconds. Computer characters keep out of deep water.
- You get wet as far up as the water came, and dry again within a few minutes. Water washes off sand and mud.

## Ice

In winter lakes freeze from the banks inwards. Ice stays thin, or doesn't form, where there is a current and in the middle of wide lakes. The sea doesn't freeze.

It carries you and is slippery. It breaks under someone who comes down hard, and the hole freezes over again.

## Sand, mud and snow

- **Sand** lies on beaches, in dunes behind them and on the floor of dry canyons. In dry, deep sand you sink in by about ten centimetres, and next to the water hardly at all. What is pushed out lies beside the print, and dry sand slides back until it is no steeper than real sand. Waves, wind and rain smooth it again.
- **Mud and soil** have a fine relief of a few centimetres: clods, roots and tussocks. Feet and bodies press it flat.
- **Snow** is a layer with real depth that keeps tracks until new snow fills them.
- **Characters** keep the sand, mud or snow on the parts that touched it. Water washes sand and mud off.

## Grass

The grass around the camera behaves like a field of small springs. Legs and bodies push it aside and it swings back. Where someone stood or lay it gets up slowly.

## Online

Every PC works out the waves, tracks and foam for itself, so they are not the same in every detail. What the water does to a character is decided by that character's own PC.

## In the code

`Source/Water` holds the water: `lake.cpp` knows where it is, how deep and which way it runs, `waves.cpp` makes the waves, `near.cpp` the water around characters, and `ice.cpp` the ice. `Data/Scripts/gameplay/water.as` is what it does to a character. The ground is in `Source/Weather`: `sand`, `snow`, `rough`, `meadow` and `onbody`.

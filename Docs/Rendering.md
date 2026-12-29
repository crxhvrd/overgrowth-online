# Rendering compared to the original game

[Back to the README](../README.md)

The renderer is being rebuilt under the original look. Every step is checked against screenshots of the build before it; the look changes in the table are deliberate.

| | Original Overgrowth | Overgrowth Online |
|---|---|---|
| Graphics API | OpenGL 3.2 | Vulkan 1.3 by default, or OpenGL 4.6 (Settings > Screen > Renderer). If Vulkan fails to start, the game uses OpenGL for that session and tries Vulkan again at the next start. After two failures in a row it stays on OpenGL |
| Platforms | Windows, macOS, Linux | Windows |
| Graphics resources | One shared vertex array, filtering stored on each texture, hundreds of loose uniforms looked up by name | Direct state access, immutable textures, sampler objects, vertex layouts, uniform blocks with fixed bindings, per-frame data in one ring buffer |
| Shaders | GLSL compiled by the driver; a variant missed at load time compiled during play | The same GLSL, also built to SPIR-V. On Vulkan the game's shaders ship precompiled, mods' shaders compile once and are cached, and pipelines are prepared during the menus and at level load. Compiled shaders are kept between launches |
| Character skinning | On the CPU. The optional GPU path was slow on NVIDIA GPUs in big battles (10-12 ms a frame with 96 characters on an RTX 5070 Ti) | On the GPU, the bones read from a buffer filled each frame |
| Depth buffer | 24-bit | Reversed-Z with 32-bit float depth: more precision in the distance |
| What is drawn | Every object checked one by one on one processor core | Found by areas of the map on all cores, and shared by the depth, colour and shadow passes |
| Processor cores | Almost everything on one core | Grass, draw lists, the ray-tracing scene, lights and decals, physics positions, particles, faces, the AI's path searches and sight checks, and online snapshots are prepared on all cores |
| Materials | Colour and normal maps with a fixed shine per shader | The same on the game's levels; physically based (roughness, metalness, occlusion) on generated maps, and for any mod that asks for it. Height maps give parallax, with the sun shadowing the bumps. Ground, rock and bark there are photo scans at their true size |
| Highlights | Blinn-Phong | The same on the game's levels. With physically based materials: GGX, with Smith's masking and Schlick's Fresnel |
| Light through things | None in snow and ice | On generated maps and in the camp, light spreads in snow, goes through ice by its thickness, and shines through leaves, grass, moss and waves |
| Characters | Painted fur with a few loose tufts | [Fur with depth](Characters.md), of its own kind for each race |
| Distance | Trees drawn whole at any distance; bare ground where the grass ends | On generated maps and in the camp, trees become simpler and then pictures with depth, without a visible step. Beyond the last grass the ground itself looks like a meadow |
| Anti-aliasing | MSAA (2x to 8x) | MSAA, or TAA on either renderer, with a sharpness slider. Characters and items write their own motion vectors; the rest of the scene is reprojected from the camera |
| Sky and weather | A picture of a sky per level | The same on the game's levels. On generated maps the sky is computed from the sun's height and the air; on Vulkan it has volumetric clouds that drift, change with the weather and shade the land, and a night of real stars. Fronts, rain, fog, lightning, snow and four seasons change the picture as they go |
| Water and soft ground | A flat, still surface | The same on the game's levels. On generated maps: waves, breakers, foam, currents and ripples around characters; snow, sand and mud with real depth that keep the tracks |
| Upscaling | None | On Vulkan: NVIDIA DLSS on GeForce RTX GPUs and AMD FSR 3.1 on any GPU, at native resolution as anti-aliasing (DLAA, FSR Native AA) or in Quality, Balanced, Performance and Ultra Performance modes. They use the same motion vectors as TAA |
| Ray tracing | None | On Vulkan, on graphics cards that support it: sun shadows, lamp and fire shadows, ambient occlusion, reflections and global illumination, each with its own switch. Denoised by NVIDIA NRD, DLSS Ray Reconstruction or a built-in denoiser. On generated maps most reflections are traced in a pass of their own, rough surfaces at a quarter of the pixels. With NVIDIA NRD, bounce light and ambient occlusion are worked out at half size |
| Bounced light without ray tracing | None | On Vulkan, off by default (Settings > Graphics > Bounced light). Light is kept in a grid of points around the camera, in four boxes one inside another, the finest 1 m from point to point. A few of the points send out rays each frame, through a simplified copy of the land, rocks, trees and buildings made of distances. It needs no ray tracing hardware. Characters, items and glowing surfaces are not in it. On an RTX 5070 Ti at 2560 x 1440 with DLSS Quality it takes about 0.5 ms, and 0.9 ms in fast flight. Ray traced global illumination can use the same grid with real rays (Settings > Ray Tracing > GI method) |
| Bloom | Per colour channel: sunsets and backlit ears glowed pure red | Keeps each pixel's colour |
| Noise (dithering, grain) | A sine-based hash that comes out differently on each GPU and driver | An integer hash (PCG2D): the same on every GPU, on OpenGL and Vulkan |
| Errors | OpenGL errors hidden in release builds (an unused display list built for every item) | None on the test levels, checked with an OpenGL debug context and the Vulkan validation layer |

Next: GPU culling with multi-draw indirect and compute particles, then Intel XeSS.

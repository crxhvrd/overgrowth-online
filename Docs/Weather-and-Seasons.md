# Weather and seasons

[Back to the documentation](README.md)

On generated maps and in the camp by the lake, time passes and the weather changes by itself. Every match, walk and visit to the camp begins at another hour, in another season, somewhere in that season's weather.

<table>
<tr>
<td width="50%"><img src="Images/hero.jpg" alt="The camp by the lake in autumn"></td>
<td width="50%"><img src="Images/winter.jpg" alt="The same lake in winter"></td>
</tr>
</table>

## What you need

| | Vulkan, with Clouds on | OpenGL, or Clouds off |
|---|---|---|
| Weather that changes by itself | Yes | No |
| Seasons | Yes | No |
| Volumetric clouds, lightning, fog, rainbows, moon phases | Yes | No |
| Lying snow, puddles, wet and snowy characters | Yes | No |
| Weather and time of day chosen by hand | Yes | A simpler version |

Since 0.60.0 Vulkan is the default, and Clouds are on. If your game runs on OpenGL, choose Vulkan in **Settings > Screen > Renderer** and restart it. It needs a graphics card and driver with Vulkan 1.3.

The original levels keep their own skies on either renderer. They have the simpler weather and no seasons.

## The Weather screen

Pause menu > Weather. Online it is the host's, and everyone sees the same.

- **Season:** the map's own, or one of the four. "The year goes on" lets it advance, 1 to 30 days a season.
- **Weather:** the map's own, or one kind that stays. Only what suits the season is offered: snow falls in winter, rain in the rest of the year.
- **Time of day:** any hour. A day lasts 24 minutes unless you change it (2 to 120).
- **A new day every time you play:** switch it off to keep what you chose.

When the weather changes by itself, the screen says what it is now, what comes next and in about how many minutes.

## The forecast

The weather comes in spells, a few minutes each:

- **Fair,** with more or fewer clouds.
- **A front:** high ice clouds first, then the sky closes, then rain, then broken clouds.
- **A storm:** the clouds grow into towers, the storm comes with cold air, and the sky clears behind it.

Each season has its own odds. Spring has short showers, summer is fair or stormy, autumn has one front after the other, and winter has closed skies and snow.

The forecast is worked out from the map's seed and the minutes gone by. Online, only the clock and the host's choices have to be sent.

## What it does to the world

- **Rain** falls by the wind and is kept off by roofs, rocks and trees. The ground gets wet, puddles fill, and both dry again.
- **Storms** have lightning in the clouds. Thunder comes later the further away it is.
- **Fog** is a volume in front of the camera, so trees and hills cast shadows through it. It forms in cool, still air, mostly after rain.
- **Snow** settles within minutes, less under trees and none under roofs. Feet and bodies press it down, falling snow fills the tracks, and an open fire melts it.
- **Wind** lulls, freshens and comes in squalls. Trees lean, grass waves, and leaves fall, lie on the ground and are blown away again. Now and then a small whirl of air runs over the ground.
- **Characters** get wet in the rain and dry slowly. Snow settles on those who stand still, and is shaken off by running. Who falls into the snow keeps it where they touched it.

## The year

The maps are made in the colours of June, and the seasons are drawn over them. In spring there are flowers and fresh green, in summer drier grass. In autumn the leaves turn and fall. In winter broadleaf trees are bare, grass is straw, and lakes freeze from the banks inwards. Firs and pines stay green.

Days are longer in summer than in winter. Birds, insects, crickets and frogs are heard in their own seasons and hours.

## The night

The stars come from NASA's star maps and turn with the hour. The moon has its phases, 29.5 days from new to new, and its light on the land follows them. An arena match at night always gets a moon that is up and at least about half lit.

## Good to know

- The weather itself changes only what you see and hear. It doesn't change how fighters move, and enemies see and hear as well as before. Water and ice do matter: see [Water and ground](Water-and-Ground.md).
- Drops, leaves, tracks and wetness are worked out on each PC and not sent, so small details differ between players.

## In the code

`Source/Weather` has the forecast (`fronts`), wind (`air`, `gusts`), what falls (`falling`), snow, storms, fog and seasons. The scripts are in `Data/Scripts/gameplay`: `weather.as`, `fronts.as`, `seasons.as`, `sessions.as` and `moon.as`. The clouds are in `Source/Graphics/clouds.h`.

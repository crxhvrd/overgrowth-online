# Mods

[Back to the documentation](README.md)

Mods made for the original Overgrowth work here, from the Steam Workshop or from a folder. This page says what to expect from them, and what an author can do for this version.

## Playing with mods

Subscribe in the Workshop as usual. A new mod turns itself on; the Mods menu turns it off again, and shows what a mod changes when you choose it.

- **Maps, characters, weapons, items, textures and sounds** are used as they are.
- **Mods with their own fighting scripts** (new moves, blood, a different AI) get the complete set of the original game's scripts to work with. While one is on, everyone fights as in the original game, without the new AI and some of the newer features. The main menu tells you once which mods do this.
- **Old menus and old copies of the main shaders** are left out, because they would hide the new ones or draw nothing.
- **A script that doesn't work** no longer stops the game. You get one message with the mod's name, and the game uses its own script.
- **If the game doesn't finish loading** with mods on, the next start offers to leave them off. You can turn them on again one by one in the Mods menu.

Two mods that both bring fighting scripts still replace each other's files, as in the original game. Use one at a time.

## Playing online with mods

Everyone in a game needs the same mods on, in the same version.

- Maps, characters, weapons and other content work online without a word from their author.
- Mods that change the game's own scripts only work alone. The Multiplayer menu names the ones to turn off.
- In **Join a game**, a game with other mods shows what to get, turn on or turn off. **Get mod** opens the missing mod's Workshop page, where you can subscribe.
- In a camp, the host finds the maps of the mods that are on under **Mods' levels**, and they are played together as co-op.

A map with a story of its own may not follow every step for guests, since it was written for one player.

## Tested mods

Tried shortly before version 0.61.0: loading, moving and fighting, not whole playthroughs.

| Mod | Alone | Online |
|---|---|---|
| [Borders of Eren](https://steamcommunity.com/sharedfiles/filedetails/?id=929906806) (map) | Works; needs the Carriage mod for its carriage | Works, tried with two players |
| [Carriage](https://steamcommunity.com/sharedfiles/filedetails/?id=930450266) (item) | Works | Works |
| [David](https://steamcommunity.com/sharedfiles/filedetails/?id=3324657454) (character and map) | Works; one object of its map belongs to Drika Hotspot | Allowed, its map wasn't tried |
| [Bloody Combat](https://steamcommunity.com/sharedfiles/filedetails/?id=1204988136) | Works, original fighting | No |
| [Dynamic AI Aggression](https://steamcommunity.com/sharedfiles/filedetails/?id=1241215386) | Works, original fighting | No |
| [Bow and Arrow](https://steamcommunity.com/sharedfiles/filedetails/?id=855413136) | Works, original fighting | No |
| [Drika Hotspot](https://steamcommunity.com/sharedfiles/filedetails/?id=1710705196) | Its test map loads and plays | No |
| [Weapon Spawner](https://steamcommunity.com/sharedfiles/filedetails/?id=965089923) | Loads without errors | No |

## For authors

A mod for the original game needs no changes. To make one for this version, for example with the new weather or online functions in its scripts, say so in `mod.xml`:

```xml
<OvergrowthOnline>true</OvergrowthOnline>
<SupportsOnline>true</SupportsOnline>
```

- With `<OvergrowthOnline>` the mod's files go over this version's files exactly as they are. Nothing is swapped or left out, so start from the scripts in this repository, not from the original game's.
- `<SupportsOnline>` then says that its scripts work online. Nothing checks this, so test it with two players.
- A mod without `<OvergrowthOnline>` is checked by its files. It may be used online unless it changes the fighting scripts, changes one of the game's scripts that does online work, or runs a script beside every level.
- `<SupportsOnline>false</SupportsOnline>` keeps any mod out of online games.

A character mod can have fur as well: see [Characters](Characters.md#for-mod-authors).

What helps a mod last:

- Give your own scripts, shaders and hotspots their own names instead of replacing the game's files. A copy of `aschar.as` freezes your mod at the version it was copied from.
- Leave out files you didn't change.
- A map, item or character mod shouldn't bring menus.
- Players compare versions by the names and sizes of a mod's files, so an update of yours only splits players until Steam has updated both.

The functions for online play are in the [script API](Markdown/Overgrowth%20Online%20Script%20API.md).

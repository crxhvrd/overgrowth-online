# The Insane difficulty

[Back to the documentation](README.md)

Casual, Hardcore and Expert keep the original AI. Insane adds a new layer of decisions on top of it. The moves are the ones the game always had, and the enemies get no extra health or damage. **It doesn't read your inputs:** it goes by what your character does.

## How it decides

The original AI mostly rolls dice for each move. In the situations that matter most, this one lists what is possible now, works out what would happen, and takes the best option. Chance decides only between options that are about as good.

- **Timing.** It estimates when its blow and yours would land, and strikes when its own lands first.
- **Openings.** A fighter who faces a blow blocks it, unless they are attacking, startled or worn out. It looks for those moments, and wears down a patient blocker.
- **Jumps.** A jump kick needs a reason and an arc that arrives. It doesn't hop at someone who stands still.
- **Condition.** It keeps count of health and shields on both sides. It presses when it is ahead, and may retreat to heal when it is one hit from losing.
- **Weapons.** It fetches weapons it can see when it gets there first. In a blade fight it knows how many more blows each guard can take, and stays out of reach while its own recovers.
- **Getting away.** Rolls, dodges and getting up go where no other enemy is waiting.
- **Teams.** When they outnumber you, one holds your attention, one goes behind you and one cuts off your way out. They attack in turns, hear allies fall, and give ground when their morale breaks.
- **Wolves** are fought differently, because fists and staffs do little against them.

## Not everyone is a master

Each enemy gets a style of its own, such as kicker, boxer or trickster, and a skill. About one in five is a beginner who blocks late and swings too often. Most are average, and about one in ten makes no mistakes. The slider **Skill differences** sets how far apart they are: at 0% everyone is flawless.

## Settings

**Settings > Insane AI** has a switch or slider for nearly every habit in this list, from jump kicks and feints to morale and team roles.

One is off by default: **Learn what you do next** remembers what you do after a block, a miss or a knockdown. It lost more fights than it won against the same AI without it, and it hasn't been measured against people.

## How it was measured

Changes were tested in series of fights between computer characters. In 30 duels against the original AI at Expert, enemies with random skills won about 80%. Fights between computers say little about how hard it is for you, so reports from players are welcome.

## For mod authors

It lives in `Data/Scripts/ai` and is included by `enemycontrol.as`. `brain.as` is the core, and the other files are one subject each. A mod that replaces `enemycontrol.as` replaces all of it.

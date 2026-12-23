# Heroes vs Villains

A destructible toon-city hero brawler for Unreal Engine 5.9. The heroes, villain and city are original.

## First run
1. Install Unreal Engine 5.9 and the Visual Studio workload "Game development with C++" (MSVC 14.50 toolset; Epic does not support 14.51 for 5.9).
2. Right-click `RumbleBorough.uproject`, choose "Generate Visual Studio project files", then open the project and let it build.
3. Create the toon materials once, with the editor closed: `UnrealEditor-Cmd.exe RumbleBorough.uproject -AllowCommandletRendering -run=pythonscript -script="Tools/setup_toon_look.py"`. The game runs without them, just without outlines.
4. Press Play. The city builds itself; no map or imported art is needed.

## Heroes (switch with 1-9)
| Hero | Role | Chain move (Q) |
|---|---|---|
| Bulk | The strong one. Slam grows by 100% for every story fallen; pitches or spin-throws almost anything; charges through walls | Gecko sticks his tongue to someone; hold E to spin it, release to launch |
| Gecko | The grapple hero. Swings by his tongue, crawls on walls, strikes and grabs from far away, blends in | Bulk spins him; Space lets go |
| Captain Eagle (`Hero1`) | Leader and fair fighter. His star shield blocks hits, bounces beams and can be thrown or dived with; he directs the police | Kite fires into the shield; aim the bounce |
| Kite | Flyer. Solar beam | Captain Eagle raises the shield; each bounce adds 35% power |
| Lightning Man | Fights with a long mallet. Shoots lightning from it, calls bolts down with it and swings it to jump high; lightning runs along Gecko's tongue | Knocks Bulk six stories up with the mallet, to slam where you aim |
| Knox | Portal wizard. Blue and orange portals on any surface; hold E for a portal shield | Bulk falls through a portal and out of the sky where you aim |
| Magnet | Pulls in metal, holds it as a shield, fires it | None yet |
| Ice | Freezes, slides and builds walls | None yet |
| Size | Giant or tiny | None yet |

Controls for the current hero are on screen; H hides them. Press C (or click the right stick) to lift what is in front of you, and C again to set it down. While carrying, the left button throws, or swings a street light or sign like a bat, and the right button always throws. Hold F to help people or brace the bus. A gamepad works too.

## Bulk
| Do this | What happens |
|---|---|
| Right button on the ground | Leaps. Hold it up to 0.8 seconds to leap nearly twice as high |
| Right button in the air | Slams down where you aim. Each story of height adds 100%, up to 8 times |
| E or C | Lifts what is in front of him: people, cars, buses, street lights, trees. Teammates and police are left alone. With nothing there, he tears a slab out of the street |
| Left button, holding something | Baseball throw, flat and 30% faster than an ordinary one. A street light or sign is swung instead |
| Hold the right button, holding something | Spins with it at arm's length, hitting everyone around him. Let go and it flies where you aim, up to 2.1 times as fast after 1.6 seconds |
| R | Charges for just over a second through people, cars and walls. Look to steer |

His punches send people 50% further, and heavy ones throw them through walls. Light hits do not make him flinch, and a getaway truck that rams him is the one that gets wrecked. Civilians are thrown gently, never pitched or spun. The numbers are in `Rules/RBBulk.h` and `Rules/RBCarry.h`.

## Gecko
| Do this | What happens |
|---|---|
| Hold the right button | Swings by his tongue. Let go to fly, hold again to catch the next building |
| Jump at a wall and keep pushing | Sticks to it. Forward climbs, back goes down, left and right go along it and round corners. At the top he hops onto the roof |
| Space on a wall | Pushing at the wall, a bound straight up it. Otherwise a leap the way you push or look |
| Shift on a wall | Drops off |
| Tap E, or the left button on a wall | Tongue strike, up to 26 meters away. Stings most at the tip and takes weapons out of hands |
| Hold E | Grabs a person and reels them in. Let go to fling a villain where you aim; civilians are set down gently. Aimed at a wall, a car or someone huge, it pulls him over there instead |
| R | Blends into the background for 6 seconds. Foes only notice him from close by, and the first blow sends them twice as far and hurts more. That blow, or being hit after the first second, ends it |

The numbers are in `Rules/RBCrawl.h` and `Rules/RBLine.h`.

## Lightning Man
| Do this | What happens |
|---|---|
| Left button | Mallet combo, from side to side |
| Right button | Swings the mallet and lightning shoots from it. It jumps on to three more foes nearby, weaker each time. Shields bounce it and portals carry it |
| V, or hold the left button | The large strike: overhead and down, and a bolt comes down from the sky where it lands |
| E | Swings the mallet to jump over four times as high as usual. V on the way calls lightning down on the ground below |

The numbers are in `Rules/RBLightning.h`.

## Leading the police
Captain Eagle gives the six nearest officers their orders with R (Y on a gamepad).

| Do this | What the officers do |
|---|---|
| Tap R at a villain, or at a spot with villains around it | Attack. They share the villains out, clear the area, then guard it for 20 seconds |
| Tap R at quiet ground | Hold that point for a minute, marked with a flag. They fight whoever comes near, but are not lured away |
| Tap R at a civilian, with trapped people nearby | Get trapped people out |
| Hold R | Rally: they fall in behind him. Every 18 seconds the cry also gives officers and heroes nearby some health and 35% harder hits for 10 seconds |

On the ground, E throws the star shield. It spins off to whoever is nearest the crosshair, bounces between up to five villains, chips walls and cars, and flies back to him. He cannot block with it until it is back.

In the air, E is an eagle dive: he comes down shield first where you aim. When you play someone else, he sends officers without orders after nearby villains by himself. The numbers are in `Rules/RBSquad.h`.

## Fighting
| Do this | Button |
|---|---|
| Light combo: jab, cross, hook, kick | tap the left mouse button (R for Kite and Knox) |
| Heavy: haymaker on its own, uppercut after a jab or cross | V, the middle mouse button, or hold the punch button |
| Air kicks and a smash downwards | the same buttons while in the air |
| Block | hold Shift. Raised just before a blow lands, it is a parry and leaves them wide open |
| Dodge | a direction and Shift |

Blocks only cover the front, and enough heavy blows break one. Enemies use the same moves and rules. Only a few attack at once; the rest circle, and those with guns shoot from cover. Two teammates help at a time and leave the last blow to you.

## Hit bubbles
Blows that land burst into a comic book bubble. Light punches say POP, BIFF or SMACK, heavy ones KLAM or WHAM, and a knockout or a slam gets the biggest. Yours are yellow, blue and red; purple ones with green letters are hits on you or by villains. Words, colors, sizes and how long they stay are in `Source/RumbleBorough/Rules/RBBubble.h`. No import is needed.

## Watching it play itself
`UnrealEditor.exe RumbleBorough.uproject -game -Reel` plays a combo, a block, a gang fight, a run of swings, Gecko climbing and striking, the police following orders, Bulk's throws and slam, and Lightning Man's storm, writes the results to the log, and closes. Add `-ReelScene=4` to play only the fifth scene. `-Showcase` knocks buildings down instead.

## Camera
The mouse or right stick turns the view, and the wheel sets how far back it sits. Press minus or plus to change the turning speed, and I to invert up and down; the game remembers all three. Only walls and ceilings bring the camera closer, and people and cars never do.

## Art to import once
With the editor closed, run each script the same way as the toon materials in step 3:
- `Tools/import_debris.py`: the jagged pieces that broken buildings fall into, and the craters and chunks of broken road. Without them, blocks fall as plain cubes and the road stays whole.
- `Tools/import_bodies.py`: the four plain bodies and their moves. Without them, characters are simple shapes in the same colors.
- `Tools/import_designs.py`: finished character designs with their own moves. Without it, thugs, aliens, civilians, police, Captain Eagle, Bulk, Gecko and Lightning Man wear plain bodies.

## Characters
Everyone wears a plain body, colored by role. Only heroes and villains use the oversize one.

| Role | Color | Bodies |
|---|---|---|
| Heroes | Blue, until a design is imported | Bulk in his own design or the oversize body, Gecko in his own design or the small body, Captain Eagle in his own design or the medium body, Lightning Man in his own design or the medium body, Kite, Knox and Ice slim, Magnet and Size medium |
| Villains | Red | The Landlord, oversize and as tall as a five-story building. Gang leaders with powers, oversize or medium |
| Civilians | White, until the civilian design is imported | The finished civilian in seven shirt colors, or small, medium and slim bodies |
| Police | Green, until the officer design is imported | The finished officer, or the medium body |
| Thugs | Orange, until the thug design is imported | The finished thug, or the medium body |

## Stars
Every character has a power rating from 1 to 5 stars. Civilians have none.

| Stars | Who | Lifts |
|---|---|---|
| 0 | Civilians | Nothing |
| 1 | Police, thugs | People, trash cans |
| 2 | Gecko | Also planters and street signs |
| 3 | Captain Eagle, Kite, Magnet, Ice, new gang leaders | Also cars, vans, street lights, traffic lights, trees and oversize characters |
| 4 | Bulk, Lightning Man, Knox, Size, later gang leaders | Also buses |
| 5 | The Landlord | Everything above, and hits hardest |

Stars also set health, punches and all damage to people and buildings. The numbers are in `Source/RumbleBorough/Rules/RBStars.h`. To move someone, add this to `Config/DefaultGame.ini`:

```
[/Script/RumbleBorough.RBHero1]
Stars=5
```

## Powers anyone can have
These work the same for every character, hero or villain, and get stronger with stars.

| Power | What it does |
|---|---|
| `Magnet` | Hold the right button to pull in cars, signs, street lights and trash cans. They circle as a shield, block shots and swat anyone who comes close. The left button fires one. E throws all metal outwards and knocks guns and pipes out of hands. A runaway bus is slowed instead of lifted |
| `Ice` | Hold the left button to spray frost. People slow down, then freeze solid; hitting a frozen one does double damage. Vehicles freeze to the road. Hold the right button to slide on a ramp of ice, up or down as you aim, which others can walk on until it melts. E raises a wall |
| `Size` | The right button grows to 2.4 times normal size: harder hits, one more level of lifting, slams on landing. Indoors, the ceiling breaks first. E shrinks to a third, where foes only notice you from close by |

To give one to someone, add this to `Config/DefaultGame.ini`. It replaces that hero's own power:

```
[/Script/RumbleBorough.RBHero1]
Gift=Ice
```

Every bank crew has a leader with one of these powers. Street gangs get one from the second round on. Teammates you are not playing use theirs gently, and never throw cars.

## Portals
You can see through an open pair: each end shows the live view from the other. This needs `M_Portal`, which `Tools/setup_toon_look.py` makes; without it portals show a plain swirl.

Whatever goes into one portal leaves the other at the same speed and the matching angle, on the exact line you see through it. Slow things get a small push so they clear the opening. That goes for people, thrown cars, rubble and beams, on both sides of the fight. Falling into one counts as height for a slam. Civilians use a nearby portal to get away when its other end is at street level, and trapped ones count as rescued when they come out. A portal closes when the wall or road under it breaks.

## Lifting
What a character can lift depends on their stars. Oversize bodies hold things overhead, and everyone else at the chest.

Civilians are carried in both arms, and setting a trapped one down on the street counts as a rescue. Anyone else you grab breaks free after five seconds. If a villain grabs you, tap jump to break free sooner. The Landlord throws cars.

## Thugs
Each thug carries a baseball bat, a steel pipe or a handgun. Gunmen take aim for about a second before they fire. A raised shield bounces bullets where you aim, and portals carry them through, so both can send a thug's shots back.

About a third of the henchmen in street fights are aliens with ray guns. They are shorter than thugs, and their bolts bounce and go through portals too. Bank crews are always thugs.

## The city
It is laid out like Manhattan: five wide avenues run north and south, five streets cross them, and the blocks between are long and narrow with the buildings side by side. There are brownstones, brick walk-ups with fire escapes, iron-front lofts, limestone towers that step back as they rise, glass offices, a bank with columns and a corner of billboards. A park with a pond and a fountain takes up two blocks. A river runs along each side, and the west one has no bridge.

Every building on the four by four blocks in the middle can be entered and smashed. The city beyond them, up and down the avenues and across the rivers, is scenery: you can stand on it and swing from it, but it does not break. The plan is in `Source/RumbleBorough/Rules/RBCityPlan.h`, and heights and styles change every time you play.

## Inside the buildings
Every building has a front and a back door, furnished rooms on each story, and stairs from the street to the roof. The shop on the ground floor matches the name of the building. The camera moves in close while you are indoors. Floors, stairs and furniture break like the rest of the building: smash a floor and everyone on it falls through.

## Traffic
Cars, taxis, vans, trucks and buses drive the streets with civilians inside. They keep right, stop for the lights and for people, and turn back when the road or bridge ahead is gone. Anyone can stand, ride and fight on top of a moving vehicle. Hit one hard enough and it comes loose, the people inside climb out, and it can be lifted and thrown.

Thugs drive pickups with a gunman in the back, and some of the gunmen are aliens. They ignore the lights, run people down and shove other cars out of the way. Stop one by smashing it, or by holding F to brace against it.

## The bridge
The road east crosses a river on a bridge held up by two stone towers. Break a tower and the part it held falls into the water with everything on it. Vehicles that go in sink. People wash up on the nearer bank.

## Adding your own designs
In the editor's Content Browser, make a folder called `Custom`, import a design into it, and name it after its slot: `Bulk`, `Gecko`, `Hero1`, `Kite`, `Lightning`, `Knox`, `Magnet`, `Frost`, `Giant`, `Boss`, `Villain`, `Civilian`, `Officer`, `Thug` or `Alien`. That character then wears it, scaled to fit.

- **On a plain body's skeleton:** import it with the skeleton from `/Game/Bodies` for its size, and it uses all of that body's moves. Add a clip such as `Bulk_Attack` to `Custom` to replace just that one.
- **On its own skeleton:** bring its own clips, named `<Slot>_Idle`, `_Walk`, `_Run`, `_Panic`, `_Wave`, `_Jump`, `_Fall`, `_Land`, `_Attack`, `_AttackB`, `_Guard`, `_Hit`, `_Lift`, `_Hold`, `_Throw`, `_Lower`, `_Scoop`, `_Cradle`, `_SetDown`, `_Held`, `_Cradled`, `_Rip`, `_Bat`, `_Swing`, `_Aim` and `_Shoot`. Bulk also has `_Pitch` and `_Spin`, Gecko `_Dangle`, `_Lash`, `_Cling` and `_Crawl`, and Lightning Man `_Mallet`, `_MalletB`, `_Smash` and `_Upswing`. Name the lowest spine bone `spine_01` so arms and legs can move separately. Use in-place clips. Missing ones fall back to the closest match.
- **With no skeleton:** it moves as one solid piece.

If a design faces the wrong way, set this for its class in `Config/DefaultGame.ini`:

```
[/Script/RumbleBorough.RBBulk]
CustomBodyYaw=90
```

## Emergencies
Street gang, getaway trucks, runaway bus, bank robbery, rooftop rescue, then the Landlord, a giant who wrecks the city. The Landlord's shell must be cracked with a bounced beam or a hurled body. The sequence then repeats, harder.

## Where things are
- `Source/RumbleBorough/Rules/RBRules.h`: slam, swing, beam and building-collapse rules, with no engine dependency. Tests: `Tests/rules_test.cpp`.
- `Rules/RBMotion.h`: how moves blend and how steps match distance covered. Tests: `Tests/motion_test.cpp`. `RBAnim` plays the result.
- `Rules/RBCarry.h`: who can lift what, and when hands close and open. Tests: `Tests/carry_test.cpp`. `RBGrip` does the lifting.
- `Rules/RBBulk.h`: how high Bulk leaps, how hard he slams and how long he charges. Tests: `Tests/bulk_test.cpp`.
- `Rules/RBTraffic.h` and `Rules/RBSpan.h`: lanes, lights and what holds the bridge up. Tests: `Tests/traffic_test.cpp`. `RBTraffic`, `RBVehicle` and `RBBridge` use them.
- `Rules/RBCombo.h`: which blow follows which, their timings, blocks and parries. Tests: `Tests/combo_test.cpp`. The clips come from `bodies.py`, whose timings must match.
- `Rules/RBBubble.h`: the comic hit bubbles. Tests: `Tests/bubble_test.cpp`. The letters in `RBInkLetters.h` come from the font Bangers through `Tools/bake_lettering.py`; its licence is in `Art/Lettering/OFL.txt`.
- `Rules/RBLine.h`: the grapple swing. Tests: `Tests/line_test.cpp`.
- `Rules/RBCrawl.h`: Gecko's wall crawling, tongue and hiding. Tests: `Tests/crawl_test.cpp`. `RBGecko` uses it.
- `Rules/RBLightning.h`: Lightning Man's mallet jump, shots and bolts. Tests: `Tests/lightning_test.cpp`. `RBLightning` uses it, and `RBWeapon` draws the mallet.
- `Rules/RBMind.h`: how crowds take turns and pick targets. Tests: `Tests/mind_test.cpp`.
- `Rules/RBSquad.h`: what the police do when Captain Eagle points somewhere. Tests: `Tests/squad_test.cpp`.
- `Rules/RBShield.h`: how the thrown shield flies. Tests: `Tests/shield_test.cpp`.
- `Rules/RBView.h`: camera speed, limits and distance. Tests: `Tests/view_test.cpp`.
- `Rules/RBPowers.h`: the numbers behind magnet, ice and size. Tests: `Tests/powers_test.cpp`. `RBPower` holds the powers and `RBIce` the ramps and walls.
- `Rules/RBRooms.h`: where doors, stairs and furniture go.
- `RBBuilding`: block buildings. `RBCity`: streets, blocks and skyline. `RBProp`: trees, lamps, signals and other breakable street furniture. `RBTether`: Gecko's tongue once someone is stuck to it. `RBCombat`: blasts and beams. `RBNpc`: civilians, police, thugs. `RBDirector`: emergencies.

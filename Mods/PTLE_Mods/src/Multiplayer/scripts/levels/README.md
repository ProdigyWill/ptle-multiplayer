# Making a custom level

A level is a text file (what goes in it : the comment at the top of `levels/LevelFile.h`; an
example : `levels/files/puscas-climb.level`). The game reads the ones in
`config\Multiplayer\Levels` each time F1's Custom levels page is opened, so a file can be
changed while it runs. Its `name` and `author` lines are what players see there.

1. Pick pieces from `catalogue.txt` : the ones marked `stand` or `hurt` are known to work. Their
   box is given from the piece's position, so a crate (4.8 above it) at z 3.5 has its top at 8.3.
   `python -I models.py <the game's data folder> <word>` finds others by name.
2. Write the pieces in the order of the route. Mark `aside` the ones that aren't on it.
3. `python -I check.py <file> map.svg` holds every jump against what Harry can do, jumping once
   or twice, checks the flags stand on something, and draws the level from above. It says how
   much of the furthest double jump each one takes : over 80% is hard.
4. In the game, in the background (`tools/suite.sh`, `LEVELS=<folder>`, `DUOS=0`) :
   - `TESTS="route1-<name> route2-<name> route3-<name> route4-<name>"` : a robot makes each jump
     of the route, up to 10 tries each, at different moments. This has the last word. It takes the straight way, so a
     jump that needs a turn or a wait can fail and still be fine.
   - `TESTS="climb1-<name> climb2-<name> ..."` : a better robot plays one section, from its flag to
     the next, with double jumps. It waits for moving, blinking and crumbling pieces and hazards,
     and plans a few jumps ahead. 12 misses at one jump and it's called WRONG. Its log says how
     each jump went (`CLIMB`), and where he was all along (`CLIMBWAY`).
   - `TESTS=moves1-<name>` (`MOVES=<file>`) : given keys at given times, and where they took him.
     For finding out what he can do.
   - `TESTS=run-<name>` : the flags, falls, finish, dying and leaving (two checkpoints needed,
     and nothing over the middle of the floor).
   - `TESTS=level-<name>` : pictures from above and the sides (`VIEWS=<file>` : from other places,
     a line each : name, eye x y z, target x y z).
   - `TESTS=cat-<name>` : the size and a picture of each piece, for new models. Add them to
     `catalogue.txt`.

Good to know : a box doesn't show a hole (the catalogue's stone ring has one). When the robot
fails a jump, the `WAY` lines in its log show where he went. A single jump of 9 to 10 units is comfortable,
12 is hard; a double jump of 18 is comfortable, 25 is hard, and 31 is about as far as he goes. **With the Heroic Dash it's
44, or 49 with the edge grabbed**, from a run-up of 5 units, and the Rising Strike gets him onto what's 20 higher. Everyone has both in
a custom level, so a gap that has to stop him is over 55 across or 22 up. Leave the start of a moving
piece in reach of the piece before. In a tower, give each flag its own fall height, and make sure nothing
one turn higher is within 20 : that's as high as he gets with the Rising Strike. Thin or small tops (under 8) are hard to land on.

## A place of its own

A level can bring its own ground, walls, sky and light instead of the ones of the level it's built on
(`levels/files/the-drowned-sun.level`). Nobody writes that by hand : a Python program does, with
numpy and Visual Studio's compiler (for the light).

- `drowned_sun.py out.level [rays]` makes The Drowned Sun, and its robot's route beside it. It's the example :
  copy what you need from it. Its rooms are in `sun_outside.py`, `sun_inside.py` and `sun_escape.py`, its moving
  pieces in `sun_models.py`, its sky in `sun_sky.py`, and what they share (shaders, torches, falls, fires) in `temple.py`. 32 rays are enough while working on it (a few seconds), 128 for the last one.
- `kit.py` has the walls, floors, rooms, tunnels, columns, cliffs, trees, water and torches, and models for
  moving pieces. `place.py` writes them into the file (`levels/LevelPlace.h` has the format). `bake.cpp` works out
  the light at every corner, shadows and all : the game only draws what it's given.
- The sky is a model too, seen from its middle, 400 away (`dome` lines; up to 12, each drawn over those before it). One can sway
  (clouds), twinkle or fall (a star) : `levels/LevelFile.h` says how. Keep what's in front of something some 8 nearer, or it
  shows through. For what fades there use the shader `17E7BC13` and the corners' alpha : `particle_dot_flare` and `white_light`
  are drawn solid in a sky. All its models together : 60,000 triangles at most.
- Everything is drawn with the game's own shaders, by their CRC : textures can't be added.
- What's solid goes by its shader : `COLLISION` (the default) stops Harry but not the camera, `HARRY_ONLY` is a wall that only
  he bumps into, and what's drawn with the game's own stone stops both. Under stairs and thin floors the camera needs
  something that stops it (`stairs` does it by itself, `box` with `camera = True`).
- Two faces in one plane flicker : end one floor where the next begins. From 200 away, two that are 1 apart do too, and a
  flat curtain of leaves that cuts through a rock at a slant flickers in lines : `creeper` (`temple.py`) drapes one down a
  rock (`Rock` : the batches it's made of) and stays before it. `untangle`, last of all, moves leaves that still lie in one plane.
- A floor that ends over a drop needs a face under its edge, or one sees through between it and the rock, and Harry
  has nothing to hold on to (`plaza` in `sun_outside.py`).
- `kit.grid` lays its picture by its middle row and column. If those aren't like the others (a cliff that's only rounded
  at its ends), the picture is smeared : give it `coords`.
- The shaders in `SHINY` (gold, silver, ice) reflect, and the mod gives them normals. The idols' own gold, `IDOLGOLD`, isn't in the baked
  light : lamps with `harry = True` light it, as they do him. Away from those it's flat.
- Sides are only seen from their front. A quad's corners go counterclockwise as seen from there. When a
  wall isn't there in the game, it's the wrong way round.
- A door, a trap or a treasure is a `piece` with a model of the place's own (`own`, then `piece`), and the words
  `when`, `until`, `gives`, `take`, `treasure`, `deadly`... `zone` boxes make things happen too, and `mood` boxes
  change the fog and the music. All of them are in `levels/LevelFile.h`.
- `mood ... when <signal> called <name>` : a mood that's only there once something has happened, over the one that was there before
  (the way out can have music of its own). Its name is for the music tool, as is that of `music <CRC> called <name>`.
- `lever x y z turn gives <signal>` : one of the game's levers, flipped with the right stick (Turn 0 : he stands south of it).
  It gives its signal while it's over, and he can flip it back until its `until` has happened. `signal <name> when <a> when <b>` :
  a signal that comes by itself once the others are all there. `lever()` in `temple.py`; The Drowned Sun's wheel has three, and a sun
  over the door for each. Leave 3 free on both sides of it along its turn, and nothing to fall off within 5.
- A flag he can pass on his way somewhere else takes him on from there : have it wait (`when <signal>`).
- Give each flag the room it stands in (`room`, a box) : being anywhere in it counts, so nobody who runs past
  the flag is put back a room too far. On a small piece, the box is all of its top (Pusca's climb). `PTLE_MP_NOFLAGS=1` has the robot play with only the boxes.
- `finish ... fall <z>` : once he's finished, falling below that takes him back to the finish. Without it, it's the last flag's.
- `finish ... gives <signal>` : that happens as he reaches it. A `mood` that waits for it has the music for after the level.
- An `@` in what a piece says is how many with the same words have given their signal ("@ of 2 suns").
- `from <signal>` : a piece that isn't there before that, and then does whatever else its line says (crumbles, falls).
  `after` with it, and without a `when` or `until` : that long after.
- `from <signal> flies x y z floor` : thrown that way (units a second), it turns over, falls to that height, lies there
  a moment and sinks away. `burst()` in `temple.py` makes a few of them : what's left of a wall that's blown up, with a
  puff of dust. (Seen from very far they stay in the air : the game lets things that far from Harry rest.)

## Showing things instead of telling them

The Drowned Sun has no texts : its player didn't want them.

- `shot` : a few seconds of camera on what just happened (a gate that opens, a boulder that comes), with black bars,
  once for each player. A line each; the work is finding the view. `then` makes something begin when it's over, so
  nothing chases him while he can't move. What a door uncovers comes once it's open : `when <signal> after <seconds> until <the shot's then> move ... aside`,
  so that it's out of the way for who skips the shot, or has seen it (the boulder in `sun_inside.py`). The button that skips the game's cutscenes skips it. Its fog is that of the place it's filmed from.
- `effect` : the game's own particles (a web on fire, dust, an idol's shine). Their CRCs and looks are in
  `Multiplayer findings.md`. They're made for places of their own size, so take a picture first.
- `closeup` : a box where the camera stays near him, for when something is right behind him.
- What the sling is for stands out of its wall as a button does, and goes in : `medallion` in `sun_models.py`. A piece that
  gives a signal can't also move by it, so it's two : one until the signal, one from it.

## Which music plays where

F1 > Custom levels > Music areas, while a level with music is played in a work-in-progress build (its version has a `-`).
`Shown` draws each area's box and name in the level, a list of them all with their tracks, and which one he's in. `[` and `]`
try another of the game's 68 tracks there, Backspace takes the level's own again, and the choice is kept in
`config\Multiplayer\Music choices.ini` by the areas' names. `Your choices` : they play, without the boxes. `Off` : the level as it is.
Nothing changes for anybody else : what's chosen has to be put in the level's own `mood` lines. `TESTS=music-<name>` tests it.

## Harry's items, skills and hands

Everyone in a custom level has the slingshot, torch, pickaxes, TNT, shield, raft, canteen and gas mask, ten hearts,
the Heroic Dash, Rising Strike, Smash Strike and Breakdance, whatever their save has. They get their own things
back when they leave, and the save never sees the level's.

- `by sling`, `by torch`, `by tnt`, `by smash` : only that sets a piece off. A target for the sling needs a solid that
  weapons hit (what's made with `kit.py` has one), a web is walked into with the torch out, and TNT lands 13 to 18 away.
- `grab` : taken with his hand (the right stick), as the game's idols are. Put it where he can stand 2 away.
- `hurts` : knocks him back and takes a heart, instead of `deadly`, which sends him back to the flag. `freezes` : a heart
  too, and he's in a block of ice for 5 seconds, back where he stood a moment before. `crushes` : only
  when it comes down on him. `shield` : his shield, held up, keeps it off. Held up is with the right stick : the
  shield only in his hand doesn't count.
- `move ... steady gathers <share> <seconds>` : begins at that share of its speed and is only up to it after so many seconds, as what
  begins to roll does. Two pieces can take over from each other at a cut without it being seen : the second begins where the first
  is, at the speed the first has (The Drowned Sun's boulder).
- `move ... steady chases <close> <times> <past>` : what comes after him (rising water) hurries when he's more than `close` ahead of
  it, up to `times` as fast when he's twice that. `past` : how far over where it begins he has to be first, so that it doesn't hurry
  while he's busy on the ledge it begins at.
- `kit.py`'s `CLIMBING` is what he can climb with the pickaxes, and `water` (deadly to swim in, or not) is what the raft goes on.
  The game draws that water itself, with waves and rings : put no face of your own under it, it hides them (`kit.py`'s
  `water` is for ponds nobody gets to). `kind` picks its look, and `lit <level> <water>` gives it the light of one of the game's
  own waters (without it, it's as bright as by day, however dark the room is). The raft's ground begins 0.9 under the box's top.
- Where the raft can land, have ground he can stand on go on under the water round the sides of the steps too, some 4.5 wide
  (`landing()` in `sun_inside.py`) : the raft catches on a corner, he gets off beside it, and over deep water he went under.
- Pictures that are carvings (`kit.carved`) are shown whole, and stones of different colors are brought near each other
  (`COLORS` in `temple.py`) : a slice of a frieze, or an orange stone among grey ones, looks like a patch.
- On a big wall use `ASHLAR` or `MOSS`, which go on without an end : `BLOCK`, `BLOCK2` and `BLOCK3` are pictures of one stone
  with a dark edge, and made straight lines right round a room. Where one stone ends and another begins in `bands`, `kit.course`
  stands out as a moulding by itself.
- **A picture's v goes up.** What an image program shows of the game's textures is upside down : v 0 is the bottom of a wall.
  `kit.quad`'s `coords` are (u0, v0, u1, v1) with v0 at the foot. Of leaves some have their foot at the top all the same
  (`kit.grows`), and what hangs comes from `kit.hanging`, which ends in points instead of a straight cut and never lies in
  one plane with the next one.
- A box or a `column` without a top is seen through from above. `column( under = True )` : only for one whose head is in a ceiling.
- `stonework.py` has what isn't a plain box : cut stones with bevelled edges (`arc_stone` : bent as a round wall is), faces that stand out of a wall, turned
  pedestals, limbs, feathers and friezes. A `limb` can be cut off straight (`sawn`), and he can walk on one with `stands = True`, as round as it is. They cost triangles : a level may have 300000, its models counted each time.
- `thrower` : a coconut or a melon every so often, that really hits his shield. It takes no heart : without the shield it
  throws him back the way he came. `chute` in `stonework.py` is the shaft in the ceiling it falls out of. `uneven 1` : at
  any moment of its time, not like a clock. `when <signal>` : it waits for that (a door that opens).
- So that nobody runs or dashes through without his shield : chutes at most 3.6 apart across the way, and `seeks <high>`,
  how far over the floor they are. Then there's also one at the right time for him who comes without it (the stairs in
  `sun_outside.py`'s `gatehouse`). Try it in every lane, dashing : only a rare one should get through.
- `vine x y z [look 0..2]` : one of the game's vines, 25 long from there down. Its end should be about as high as the ledge
  he jumps from, and 18 to 20 away from it. A leap off one, with a double jump, goes 40 (`proving_ground.py`'s `chasm`).
- `checkpoint ... quiet` : he comes back to it, but there's no flag and no sound, and the menu doesn't count it. For where a
  skip has to be stopped, or for all of them, as in The Drowned Sun.
- `deadly spent` : only deadly until its move is over (a boulder that has rolled out is a big stone in the way). So that it's
  still there after he's brought back, `signal <name> again until <another>` : what it goes by is over at a flag only
  as long as the other hasn't happened, say a `zone` he gets to once he's past it.
- `proving_ground.py out.level` makes a small level with one place for each of these. The robot plays them :
  `TESTS="proving1 proving2 ... proving6"`. Try a new idea there before building a room round it.
- `TESTS="way1-<name> way2-<name> ..."` : a robot goes from place to place as `<name>.way`, beside the
  level, tells it (`tests/test_levelway.cpp` : the format), from one flag to the next.
  `way0-<name>` : the whole level in one go. `<name>.views` beside a level is its `VIEWS`.

## Playing it with others

Players who join someone in your level get the file from them, so it only has to be on your
computer. For that it must be at most 3 MB, be built on Pusca's arena (`CFD2FE10`) or Kaboom
(`E411440A`, brighter and open to the sky : good for something tall), use the game's own
models, shaders and music, and take out only the classes the two levels here do (`WhatsUnsafe` in
`levels/LevelLibrary.cpp`). A place of its own has limits too (`levels/LevelPlace.h`) : 300,000
triangles, counting its own models once for each piece of them, and 60,000 solid ones. About 28 KB
a second go to the players who join : The Drowned Sun (1.7 MB) takes about a minute.

Any change to the file makes it another version : the two are
told apart by the file's CRC, and their players don't see each other.

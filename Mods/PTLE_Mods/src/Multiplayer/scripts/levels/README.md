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
12 is hard; a double jump of 18 is comfortable, 25 is hard, and 31 is about as far as he goes. Leave the start of a moving
piece in reach of the piece before. In a tower, give each flag its own fall height, and make sure nothing
one turn higher is within 16.4 : that's as high as he can jump and grab. Thin or small tops (under 8) are hard to land on.

## A place of its own

A level can bring its own ground, walls, sky and light instead of the ones of the level it's built on
(`levels/files/the-drowned-sun.level`). Nobody writes that by hand : a Python program does, with
numpy and Visual Studio's compiler (for the light).

- `drowned_sun.py out.level [rays]` makes The Drowned Sun, and its robot's route beside it. It's the example :
  copy what you need from it. 32 rays are enough while working on it (a few seconds), 128 for the last one.
- `kit.py` has the walls, floors, rooms, tunnels, columns, cliffs, trees, water and torches, and models for
  moving pieces. `place.py` writes them into the file (`levels/LevelPlace.h` has the format). `bake.cpp` works out
  the light at every corner, shadows and all : the game only draws what it's given.
- Everything is drawn with the game's own shaders, by their CRC : textures can't be added.
- Sides are only seen from their front. A quad's corners go counterclockwise as seen from there. When a
  wall isn't there in the game, it's the wrong way round.
- A door, a trap or a treasure is a `piece` with a model of the place's own (`own`, then `piece`), and the words
  `when`, `until`, `gives`, `take`, `treasure`, `deadly`... `zone` boxes make things happen too, and `mood` boxes
  change the fog and the music. All of them are in `levels/LevelFile.h`.
- A flag he can pass on his way somewhere else takes him on from there : have it wait (`when <signal>`).
- `TESTS="way1-<name> way2-<name> ..."` : a robot goes from place to place as `<name>.way`, beside the
  level, tells it (`tests/test_levelway.cpp` : the format), from one flag to the next.
  `way0-<name>` : the whole level in one go. `<name>.views` beside a level is its `VIEWS`.

## Playing it with others

Players who join someone in your level get the file from them, so it only has to be on your
computer. For that it must be at most 3 MB, be built on Pusca's arena (`CFD2FE10`) or Kaboom
(`E411440A`, brighter and open to the sky : good for something tall), use the game's own
models, shaders and music, and take out only the classes the two levels here do (`WhatsUnsafe` in
`levels/LevelLibrary.cpp`). A place of its own has limits too (`levels/LevelPlace.h`) : 300,000
triangles, counting its own models once for each piece of them, and 60,000 solid ones. About 40 KB
a second go to the players who join : The Drowned Sun takes some 20 seconds.

Any change to the file makes it another version : the two are
told apart by the file's CRC, and their players don't see each other.

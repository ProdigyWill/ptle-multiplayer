# Making a custom level

A level is a text file (what goes in it : the comment at the top of `levels/LevelFile.h`; an
example : `levels/files/puscas-climb.level`). The game reads the ones in
`config\Multiplayer\Levels` each time F1's Custom levels page is opened, so a file can be
changed while it runs.

1. Pick pieces from `catalogue.txt` : the ones marked `stand` or `hurt` are known to work. Their
   box is given from the piece's position, so a crate (4.8 above it) at z 3.5 has its top at 8.3.
   `python -I models.py <the game's data folder> <word>` finds others by name.
2. Write the pieces in the order of the route. Mark `aside` the ones that aren't on it.
3. `python -I check.py <file> map.svg` holds every jump against what Harry can do, checks the
   flags stand on something, and draws the level from above.
4. In the game, in the background (`tools/suite.sh`, `LEVELS=<folder>`, `DUOS=0`) :
   - `TESTS="route1-<name> route2-<name> route3-<name> route4-<name>"` : a robot makes each jump
     of the route, up to 10 tries each, at different moments. This has the last word. It takes the straight way, so a
     jump that needs a turn or a wait can fail and still be fine.
   - `TESTS=run-<name>` : the flags, falls, finish, dying and leaving (two checkpoints needed,
     and nothing over the middle of the floor).
   - `TESTS=level-<name>` : pictures from above and the sides.
   - `TESTS=cat-<name>` : the size and a picture of each piece, for new models. Add them to
     `catalogue.txt`.

Good to know : a box doesn't show a hole (the catalogue's stone ring has one). When the robot
fails a jump, the `WAY` lines in its log show where he went. A jump of 9 to 10 units is comfortable, 12 is hard. Leave the start of a moving
piece in reach of the piece before. Thin or small tops (under 8) are hard to land on. Moving
pieces go by the computer's clock, so players see them in the same place only as closely as
their clocks agree.

# PTLE Multiplayer

Explore **Pitfall: The Lost Expedition** on PC with up to **8 players** per room.
Race your friends to the next level, play hide and seek, or stop for a victory dance.

**[Download the beta](https://github.com/ProdigyWill/ptle-multiplayer/releases)** · [Install and join a room](#install) · [Custom skins](#custom-skins) · [Changelog](Mods/PTLE_Mods/src/Multiplayer/CHANGELOG.md)

<img src="docs/screenshots/gates.webp" width="49%" alt="Two players running toward the Gates of El Dorado, with Milo's name above his character"> <img src="docs/screenshots/emote-wheel.webp" width="49%" alt="The emote wheel in Native Village with Running Man selected">

## What it does

You see friends in real time when you're in the same level. Each player has
their own enemies, pickups and story progress.

- Other players show up in your game with name tags, their animations, items
  (pickaxes, torch, sling, TNT, raft, shield...), rolls, jumps and climbs.
- Outfits and colors so you can tell each other apart, including Retro Harry
  with your own colors.
- An emote wheel with nearly all of Harry's animations. Hold **T** or
  **controller button 9** and pick one. Change bindings in **F1 > Controls**.
- **Hide and seek** and **Prop hunt**. See [Game modes](#game-modes) below.
- **Custom levels** to race through together: an obstacle course in Pusca's arena,
  a very hard tower to climb, and a whole new jungle temple.
- An in-game menu on **F1** for all the settings. On a controller, hold **L1 / LB** and
  press **controller button 9** (or choose one button in **F1 > Controls**, which also
  shows yours if you changed the bindings). The d-pad goes through the pages,
  jump goes into one and selects, run goes back.

## Install

1. Install **Gizmod 0.3.1** first, from
   [DaveUltra/ptle/Mods/PTLE_Mods](https://github.com/DaveUltra/ptle/tree/master/Mods/PTLE_Mods).
   This mod doesn't work with Gizmod 0.2.
2. Download the zip from the [releases](https://github.com/ProdigyWill/ptle-multiplayer/releases)
   and unzip it into the game's `Game` folder (the one with
   `PITFALL The Lost Expedition.exe`). `Multiplayer.asi` goes in `Game\mods`,
   `Multiplayer.ini` in `Game\config\Multiplayer` and the custom levels in
   `Game\config\Multiplayer\Levels`.
3. Start the game. **F1** opens the multiplayer menu. On its **Connection** page,
   type your name and the same room name as your friends, then **Join**. (They're
   also `Name` and `Room` in `Game\config\Multiplayer\Multiplayer.ini`.)

Updating? Replace `mods\Multiplayer.asi` and the files in
`config\Multiplayer\Levels`, and keep your own `Multiplayer.ini` (it has your
name, room and emotes). What changed in each
version is in [CHANGELOG.md](Mods/PTLE_Mods/src/Multiplayer/CHANGELOG.md).

## Custom skins

<img src="docs/screenshots/lineup.png" width="100%" alt="Eight players at the Gates of El Dorado wearing a mix of regular outfits and custom skins">

Copy a trusted PTLE `.skin` file into `Game\config\Multiplayer\Characters`
before starting the game. Create the folder if needed. Each file contains
one fitted model and its texture. To make one, see the
[model tools](Mods/PTLE_Mods/src/Multiplayer/scripts/models/README.md).

Open **F1 > Appearance > Custom skins** and change **Wearing**. Friends with
this version and an identical skin installed see your choice within about a second.
Their copy can have a different filename. They can even leave their own
selection **Off**. Anyone missing the skin sees your regular outfit. Choose
it under **Appearance > Outfits**, where you can also edit Retro Harry's colors.

### Sharing a skin

Stay on **Appearance > Custom skins**. Select
a skin and turn on **Share with room** to let anyone in the room save the
model you are wearing. They see the name it has on your PC (not its folder).
Sharing starts
off and resets when you switch skins (even to a copy of the same one) or rooms. Only offer files you can distribute.
Sharing needs a relay that supports it. On an older one, players who already have
the same file still see it.

Downloads start off each time you join a room. When a friend offers a
missing skin, choose **Review downloads** under **Room skins**. Other players
create these files. They may contain offensive content or cause crashes
despite validation. Saved files remain on your PC after you leave.
Choose **Keep downloads off** to decline. You can review the notice again later.
**I accept the risks** enables the download buttons for this room only.

To request a skin, select **Download** beside your friend's name.
Check the sender and short SHA-256 fingerprint. **Save as** suggests the name
your friend gave it, adding a number if you already have one called that. To
change it, select the field, type a name without the extension and press Enter.
Only letters, digits, spaces, hyphens and underscores of their name are used,
and saving never replaces a file. Choose
**Confirm download** to start.
Use **Cancel** to stop. You can follow progress on Custom skins. The relay and
the sender can see the request. The relay carries the file in plain UDP.
The checksum verifies the file contents. It cannot identify the sender. Only accept
files from people you trust.

The game saves one checked SKN1 file (up to 2,248,584 bytes) in your
Characters folder under the name you chose. Your friend's new look appears
automatically. Your own selection stays the same. If a download fails,
their regular outfit stays visible. Check the error on Custom skins and retry.
Cancelling or turning off sharing leaves previously saved files in place.

### Renaming a skin

Select the skin under **Wearing**, then select **Rename** and type a new name.
Enter renames the local file. Esc cancels the edit. Changing a name
does not change the model, its sharing status or your friends' copies.

Choose **Off** to return to your regular outfit. The game remembers your
choice by filename. Restart after changing files outside the game.

The row appears when the game finds a matching filename. Use up to 64 files
with names like `Space Cat.skin`. Use 1 to 31 English letters, digits,
spaces, underscores or hyphens before the extension. Avoid leading or trailing
spaces, Windows device names and the reserved name `Off`. If a file fails to load, the regular
outfit stays visible.

## Game modes

Choose a mode in **F1 > Game modes**. Hold **L1 / LB** or **Left Shift** and
press **Down** to switch roles. Look under the left tip of the health bar
for your role icon and total time spent hiding.

| Mode | Finding | Hiding |
|---|---|---|
| Hide and seek | Binoculars (seeker) | Leaves (hider) |
| Prop hunt | Target (hunter) | Crate (prop) |

In **Hide and seek**, touch a hider to catch them. In **Prop hunt**, land a
hit on a prop to turn them into a hunter. Hunters can walk through leafy
plants and still hit them.

As a prop, hold **L1 / LB** or **Left Shift** and press **Left** or **Right**
to cycle through the level's disguises and back to Harry. You can still be
hit as Harry. Press **Up** with the same button held to lock or unlock your
position. The timer stays beside the crate icon, followed by the disguise
name and an amber padlock when locked.

Fine-tune where your prop sits:

| | Controller | Keyboard |
|---|---|---|
| Turn it (locked) | D-pad left / right | Left / Right arrow |
| Raise or lower it (locked) | D-pad up / down | Up / Down arrow |
| Move it a little (locked) | L1 / LB + left stick | Left Shift + movement keys |

Tap to turn by about a degree, or hold to turn faster. A locked prop can move
a bit more than Harry's height from where he stands, sideways, up or down.
Nothing stops it, so it can go into the ground or through a wall: agree with the
other players on what's fair. Unlocking puts it back on Harry, facing his way.

Prop hunt can't be played in [custom levels](#custom-levels): it turns off when you
enter one, and you can turn it on again once you're out.

## Custom levels

Open **F1 > Custom levels** and pick one. The first, *Pusca's climb*, is an
obstacle course in Pusca's arena, without the fight. *Tower of the Lost* is
twelve floors of double jumps, Heroic Dashes and Rising Strikes, made for
speedrunners. *The Drowned Sun* is a place of its own: a sunken jungle temple
with traps, puzzles for Harry's items, five hidden idols and a flood at the end.

Touch a flag, and falling or hitting a hazard takes you back to it. *The Drowned
Sun* has no flags on the way: it remembers how far you got by itself. The button
that skips the game's cutscenes skips the ones in a level too. **Start again** and
**Leave** are on the same page. Leaving takes you back to where you were.

In a custom level everyone has all of Harry's items, ten hearts and his skills,
whatever their save has. Your own things come back when you leave, and your save
isn't touched. You may need:

- **Heroic Dash**: mash the run button, then jump. It goes much farther.
- **Rising Strike**: attack, then jump right after. It goes higher.
- **Smash Strike**: jump, jump again, then attack. It breaks cracked floors.
- **His arm**: the right stick (or the arrow keys) grabs idols, shoots the
  slingshot, holds up the shield and climbs with the pickaxes.
- **The raft**: each stick is an oar. Both together go straight.

When you pick a level, the others in your room get an invitation: they open
the menu (**F1**) and choose **Join**, or carry on with what they were doing. The list
shows who's playing what, so you can also join someone later. If you don't have
their level, or have another version of it, joining gets it from them first.
In a custom level you see the players in the same one, and nobody else.

**Race** puts everyone in the level at the start and counts down 3, 2, 1. The
game says who finishes 1st, 2nd and so on. There's no timer.

Levels are `.level` files in `config\Multiplayer\Levels`. The ones you get from
other players go in its `Downloaded` folder and never replace your own. They're
text files that only use the game's own models, textures and music, or shapes
of their own, and the mod checks each one before using it.
[How to make one](Mods/PTLE_Mods/src/Multiplayer/scripts/levels/README.md).

## Privacy and the relay server

- The players don't connect to each other. Everything goes through a relay
  server, which forwards each player's moves to the others in the same room.
  Optional skin packets go only to the addressed player on a compatible relay.
  A custom level's file goes to the whole room when someone in it asks for it.
- The `Server=` in the release's `Multiplayer.ini` is a relay I host. Like any
  server it sees the IP address you connect from, and it logs it with your
  player name and room when you join or leave.
- Other players never get your IP, only the relay does.
- The mod only connects to the server in `Multiplayer.ini`.
- Rooms have no passwords. Anyone who types the same room name ends up with
  you, so pick something unique.
- Your player name is shown to everyone in the room.

To run your own relay, you only need Python 3 (no extra packages):

```
python3 relay.py --port 27777
```

[`relay.py`](Mods/PTLE_Mods/src/Multiplayer/server/relay.py) is in
`Mods/PTLE_Mods/src/Multiplayer/server`. Open UDP port 27777 on that machine,
then put its address in everyone's `Multiplayer.ini`, e.g.
`Server=203.0.113.5:27777`.

## About AI

I used Claude (Anthropic's AI) a lot while writing the code. Eventually I want a
version of the mod where I can stand behind 100% of the code, but right now I
don't fully understand every line the AI wrote.

## Building from source

The mod is in [`Mods/PTLE_Mods/src/Multiplayer`](Mods/PTLE_Mods/src/Multiplayer).
Open `Mods/PTLE_Mods/PTLE_Mods.sln` in Visual Studio 2022 and build the
**Multiplayer** project, **Release | Win32** (toolset v143). The mod loader and
the other mods in that solution are Gizmod's.

Use a Release build to play. Debug builds include the automatic tests, and only
work with a Gizmod that is built in Debug too.

## The rest of this repo

Thanks to DaveUltra for [Gizmod](https://github.com/DaveUltra/ptle/tree/master/Mods/PTLE_Mods),
the mod loader that makes PTLE Multiplayer possible.

The original project comes from
[DaveUltra/ptle](https://github.com/DaveUltra/ptle): his research on the game
(`/Memory Research`: Ghidra project, Cheat Engine table, virtual tables), Gizmod
and his other mods (`/Mods/PTLE_Mods`). Go there for the latest of those.

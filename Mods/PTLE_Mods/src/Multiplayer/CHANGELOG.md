# Multiplayer mod : changes

What's new in each build given to players. The version shows in the F1 menu's
title; players with another version are marked on its Players page.

## Unreleased (0.4.0)

### Changed

- Prop hunt now has 408 disguises across 32 levels. Cycle past the original
  choices to try wells, tents, cages, tiny treasures and more, and now big ones
  too : a tank, a boat, a stone pavilion, spiked pillars, long logs and giant
  ice crystals.
- When your own prop is so big that the camera is inside it, you see Harry
  instead of the inside of a wall. Everyone else still sees the prop.
- The role display under the health bar uses binoculars for seeker, a target
  for hunter, leaves for hider and a crate for prop. The timer stays beside
  the icon. The panel lines up with the left tip of the health bar, and
  the bullseye and binoculars line up with the timer. An amber padlock
  shows when a prop is locked in place.
- Hunters can walk through leafy plants, grass tufts, red-leaf bushes and leaf
  mounds and still hit them. Hits follow the size and position of the disguise.
- Hunters can grab the edge of a solid prop and climb up onto it, as they would
  a real one, so a ledge grab no longer gives a prop away.
- The coconut disguise is now called **Coconut** in all seven levels where it
  was labelled **Rock**.
- When you become a prop, the controls you haven't used yet show under the timer for a few
  seconds : choosing a disguise, locking in place, then turning and moving it.
- The **emote wheel** opens with **button 9** on a controller now (Select or
  Share; on an Xbox controller, clicking the left stick), not L1 : L1 is the
  role swap's. If you had L1 for the wheel (the old default), it moves to button
  9, unless your player list already has that one; a button you chose yourself stays. You can change it in F1, Controls.
- **Custom skins** : a skin you download keeps the name its owner gave it, instead of "From" and
  their name (with a number if you already have one called that). You see the name in the list
  before you download, and can still choose your own.
- **Custom skins** : changing to another copy of the same skin turns sharing off too, as changing
  skins always did.
- **Hide and seek** : swap between hider and seeker with L1 (or Left Shift) +
  **down**, as in prop hunt (it was left or right).

### Added

- **Prop hunt** (F1, Game modes; work in progress) : a third game mode beside
  hide and seek. Each player is a hunter or a prop : hold L1 (or Left Shift)
  and press down to switch. Props' hide time adds up and their name tags are
  hidden, as hiders' are. A prop disguises as one of the level's objects (L1 +
  left or right goes through them, back to Harry past the end) and can lock
  itself in place at once, wherever it is, even mid-jump or mid-animation (L1
  + up; the camera still turns). A disguise follows its prop on vines, ropes
  and ledges. Props can't emote. 32 levels have disguises (posts, plants,
  crates, vases, snowmen...); the F1 page says how many the level you're in
  has. Hunters find props by hitting them with any attack (not torch fire) : a
  hit prop dies and comes back as a hunter, and everyone hears who found whom.
  A prop can't be hit for 3 seconds after arriving. It can't be played in custom levels :
  it turns off when you enter one.
- Prop hunt : place a locked prop precisely. Left and right (the d-pad or the arrows)
  turn it, a tap for about a degree, up and down raise and lower it, and L1 + the left
  stick (or Left Shift + the movement keys) moves it a little. It can go into the ground
  and through walls. Everyone sees it, and hits and ledges follow it.
- Custom levels : F1, Custom levels lists the .level files in config\Multiplayer\Levels and starts
  one. In a level you see the players who are in the same one, and what moves in it is at the same
  place for everyone. Leave takes you back to where you were.
- Pusca's climb : an obstacle course in Pusca's arena, without him or his pillars.
- Tower of the Lost, for the fearless : twelve floors up a column of stone and ice in the stadium of
  Kaboom. Double jumps, Heroic Dashes and Rising Strikes nearly as far as Harry can go, past
  crumbling stones, pistons, a mill, spinning crocodiles, snowballs and porcupines.
- The Drowned Sun : a place of its own, not built inside one of the game's levels. Cross a jungle
  canyon and a gorge between waterfalls to a temple sunk around a well. Open its door with the
  slingshot, burn your way in, get past coconuts, blades, presses and a boulder, cross electric water
  on the raft, take the golden sun and climb out before the water does. Five hidden idols : those you
  found are on show at the top.
- **The F1 menu with a controller** : hold L1 and press Select to open or close it (on an Xbox
  controller, LB and click the left stick), or choose one button for it in F1, Controls. If you
  changed the buttons that swap roles and open the emote wheel, it's those two. The d-pad or the
  left stick goes through the pages, your jump button goes into one and selects, your run button
  goes back, L1 and R1 change pages. Names are still typed on the keyboard.
- The F1 menu's pages are in another order : Connection comes right after Players, then Appearance,
  Game modes, Emotes, Display and Controls. Custom levels are last.
- Invitations : when you pick a level, the others in the room are asked to join you, and nobody is
  taken along. The list shows who made each level and who's playing it. If you don't have a level, or
  have another version of it, joining gets it from the players in it. Your own files are never
  replaced : theirs go in Levels\Downloaded.
- Race : press Race on the same page and everyone in the level is put at the start for 3, 2, 1, Go!
  You see who finishes 1st, 2nd... There's no timer.
- In a custom level everyone has the same things : the slingshot, torch, pickaxes, TNT, shield, raft
  and the rest, ten hearts, and the Heroic Dash, Rising Strike and Smash Strike. Your own come back
  when you leave, and your save isn't touched.
- Touch a flag, and falling or touching a hazard takes you back to it. The Drowned Sun remembers how
  far you got by itself : its only flag is the finish.
- When something opens far off, the camera has a quick look at it. The button that skips the game's
  own cutscenes skips these too.
- For those who make levels : a level is a text file. It can use the game's models, or bring its own
  ground, walls, sky, light, fog and music, with pieces that move, crumble or hurt, levers, vines,
  water, things to shoot, burn, blow up, smash and climb, and treasures to find. How to make one is
  in Mods/PTLE_Mods/src/Multiplayer/scripts/levels/README.md.

### Fixed

- Prop hunt disguises now pick up the light where the player stands, both
  on their own screen and for other players.
- Prop hunt : a big disguise no longer disappears when it reaches the edge of
  the screen, and you can stand on top of a solid disguise without sliding off.
- Hide and seek (and prop hunt) : L1 + the d-pad no longer brings out an item
  too when JoyToKey (or the like) maps the d-pad to the keyboard's item keys.
- Prop hunt : a prop that leaves the level no longer leaves an invisible hitbox behind.
  You could run into it, and hitting it killed the prop wherever they were.
- Prop hunt : a prop locked in place no longer crashes the game when it goes to another level,
  for instance by joining a friend's custom level from F1.
- Custom levels : picking or leaving one just as you come back from a death no longer leaves you
  stuck : unseen by the others, and gone for good the next time you died.
- Prop hunt : choosing a disguise in a level that has none says so.
- Custom levels : when a level couldn't be downloaded, Join is still there to try again.
- Custom levels : if you closed the menu while a level was on its way, the next F1 after you got
  there opened the menu and shut it again at once.
- Custom levels : after a level with hazards that start over, a platform of the next one could let
  you fall through it. (None of the levels that come with the mod did this.)
- F1 menu : a page longer than the menu scrolls now, with the arrows, Page Up / Down or the mouse
  wheel. With six players or more, prop hunt's list of players ran over the text under it.
- F1 menu : text fields take every character your keyboard makes (the ":" of a server's address,
  Caps Lock, any keyboard layout).
- A full room says so, instead of "Connecting" for good, and you get in once someone leaves.
- The player list (on screen while playing) shows a level's whole name when there's room for it.
- Your own relay on Windows : a player's game crashing no longer cuts everyone off.

## 0.3.11 (2026-12-30)

### Fixed

- Security : a player with a modified game could send yours something it didn't check, and crash
  it or possibly do worse. Your game now ignores it. Everyone should update.

## 0.3.10 (2026-12-24)

### Changed

- Appearance now has two tabs : Outfits, with the outfits and Retro Harry's colors, and
  Custom skins.

### Added

- Custom skins : put a .skin file in config\Multiplayer\Characters before starting the game
  and choose it in F1, Appearance, Custom skins. Players with the same file see it on you,
  whatever its name; everyone else sees your outfit.
- Share the skin you wear with your room (off until you turn it on). The others can download
  it, one player or several at once, watch its progress or cancel. It needs a relay that
  supports it.
- Downloads are off until you accept the risk notice, in each room you join, and each skin
  asks you first. You choose the name it's saved under; no file is ever replaced.
- Rename your skins from the same page.
- Other players' sling rocks and TNT : you see them fly from their character and the TNT
  go off. They're only for show : they don't hurt you or break anything in your game, and
  they go through characters, as they do on the thrower's screen.

### Fixed

- The game could in rare cases crash when it came back from a load or a pause, or when you
  joined another room from F1 while playing.

## 0.3.9 (2026-12-18)

### Added

- A key and a controller button to show or hide the player list while playing (F1, Controls,
  Player list; none by default).

### Fixed

- Nicole's eyes (and the other outfits' faces) were wrong after changing outfit in a level :
  the outfit now goes on with its own skeleton, for you and on the other players' screens.
- The connection bars in the player list no longer drop while the game is paused,
  loading or in a cutscene : the connection was fine, only the measure was late.
- The emote wheel no longer points the wrong way when the right stick was held as
  it opened and then let go.

## 0.3.8 (2026-12-18)

### Fixed

- The hint under F1's hide and seek page could be blank on "Your role".

## 0.3.7 (2026-12-18)

### Changed

- An outfit chosen in F1 is worn at once, by you and as the others see you : no
  more waiting for the next loadzone.
- A new look for the F1 menu and everything the mod shows over the game : a
  page list with icons, page titles, settings grouped in cards, switches and
  sliders, keys drawn as keys, and sharper text. The Players page shows each
  player with an avatar in their own color, which their name tag and the player
  list use too. Messages, the player list, the hide and seek box and the emote
  wheel match. Every setting is still there; the Keys page is now Controls, and
  Display groups its settings (name tags, the player list, the others' moves).
- A Connection page in F1 : your name, the room and the server, typed in, then
  Join. You leave the room you're in and join the new one at once, no restart,
  and it's kept for next time. "Use the default server" puts the public relay
  back.

### Fixed

- Nicole, Native and Retro Harry weren't worn in the first level loaded from the
  main menu (the outfit showed only after the next loadzone).

## 0.3.6 (2026-12-16)

### Changed

- Playback delay **Auto** shows the others closer to live : as little as 80 ms
  behind (was 133 ms), starting at 150 ms (was 250 ms), and back down within
  about 10 seconds after a bumpy patch (was 30). It never goes past half a
  second (was 3 seconds) : on a really bad connection a player stops for a
  moment and jumps ahead instead, so hide and seek chases stay fair. The longer
  fixed delays are still in F1, Display.

### Fixed

- After a player paused the game or went through a loadzone, the others could
  see them further behind for a while (up to 3 seconds, for half a minute) :
  their connection looked bad when it wasn't.

## 0.3.5 (2026-12-03)

### Changed

- Harry no longer plays his idle animations (dancing, scratching his butt...)
  after standing still for a while : he keeps his plain standing idle. Emotes
  still play them.

### Fixed

- Long area names (Bittenbinder's Camp, St. Claire's Excavation Camp) no
  longer run into the hide time in the F1 menu's Hide and seek page : its
  table now reads Name, Role, Where, Time, and a name too long for its column
  is cut short with "...". Long names are cut the same way on the Players page
  and in the player list, instead of overlapping.

## 0.3.4 (2026-12-03)

### Fixed

- 0.3.3 didn't start : no F1 menu and no other players (the mod stopped right
  after the game loaded).

## 0.3.3 (2026-12-03)

### New

- Playback delay **Auto**, the new default : each player is shown as far behind
  as their connection needs, so they move smoothly without lagging more than they
  must. It goes up as soon as a connection gets bumpy and comes back down slowly.
  The F1 menu's Players page shows how far behind each one is. If you already had
  a delay saved, it's kept : choose Auto in F1, Display.

### Removed

- F7 (the next playback delay) : the delay is in F1, Display.
- F10, the animation viewer : a tool for working on the mod (finding Harry's
  animations for the emote wheel), now only in developers' builds.

## 0.3.2 (2026-11-30)

### Fixed

- Closing the F1 menu with Esc no longer opens the game's pause menu too.
- Hide and seek : a hider can't be caught for 3 seconds after going through a
  loadzone or respawning, so a seeker following them can't tag them while Harry
  plays his arrival animation.

## 0.3.1 (2026-11-25)

### Fixed

- Retro Harry no longer flashes back to his normal colours for a moment when
  the game stutters.

## 0.3.0 (2026-11-22)

### New

- F1 > **Emotes** : the list of emotes to choose from scrolls with the mouse
  wheel.

### Changed

- Needs **Gizmod 0.3.0** (the mod loader) : install it first. This version
  doesn't load with Gizmod 0.2, and older versions of the mod don't load with
  Gizmod 0.3.0.
- The logs of your last 3 games are kept (multiplayer-1.log is the one before,
  then -2 and -3), so a crash's log isn't lost when you start the game again.
  After a crash, send multiplayer.log and multiplayer-1.log.

### Fixed

- When someone pauses, their Harry now stops where they paused and stays there,
  still, until they go on. Before, he replayed his last moment over and over,
  then vanished after 5 s. (Both players need this version.)

## 0.2.0 (2026-11-17)

### New

- **Hide and seek** : F1 > **Gamemodes** > **Hide and seek**, and turn
  **Enabled** on (everyone who plays turns it on; one game mode at a time).
  - Everyone starts as a seeker; switch yourself to **Hider** and go hide.
  - Swap roles without the menu : hold **L1 / LB** and press left or right on
    the d-pad (keyboard : **Left Shift** + left or right arrow). No item comes
    out while you do. Both can be changed on the Keys page.
  - Your role and hide time show at the top left, and the page has a table of
    who's playing. Your hide time adds up while you're hidden (not while
    loading or paused) and is kept between games, until you use **Reset my
    timer**.
  - A seeker who touches a hider catches them : the hider's Harry dies, comes
    back at the last loadzone as a seeker, and everyone sees who caught whom.
  - Only seekers have name tags, and the player lists say "hiding" instead of
    where a hider is.
  - There's no head start or area limit in the game : agree on those among
    yourselves.
- **Emotes** : hold **L1 / LB**, point the right stick at an emote on the wheel
  and let go to play it (keyboard : hold **T**, point the mouse or the arrows,
  or press 1 - 8). **R1** (Tab) flips to your next wheel. Everyone sees you
  dance.
  - You need to be standing still with no item out to start one.
  - Loops keep going until you move or press anything (turning the camera
    doesn't count).
  - Breakdance and Pickaxe Spin play their ending when you do (press something
    again to skip it).
  - Some stay put until you move : Teleport Zen floats in meditation, Death and
    Death 2 lie there and then get up, Breakdance Finish keeps its pose.
  - While the wheel is out, the right stick (the arrows) doesn't move Harry's
    arm.
  - F1 > **Emotes** builds your wheels (up to 4 of 8) from all of Harry's
    animations, with a search, categories and a preview beside you (choose a
    slot to see its emote). Two wheels to start with : Party and Silly.
  - The buttons can be changed on the Keys page, including **needs R1 too**
    (L1 + R1) if L1 alone gets in your way.
- Messages ("Bob joined", "F1 : menu"...) now show at the bottom of the screen.
- Outfit **Default** : Harry wears what the area gives him, jungle or snowy
  clothes, as in the game. **Harry** now always means the jungle clothes, even
  in the snow. The list reads Default, Harry, Snowy Harry, Nicole, Native,
  Retro Harry.
- Retro Harry's colors : a **Color** row with a preview. Press Enter to type a
  hex code (#DC3228) or red, green, blue (220, 50, 40); Ctrl + V pastes one and
  Ctrl + C copies it. **Reset colors to default** puts back Retro Harry's own.
- Two sliders on the Display page choose where name tags **start fading** and
  where they're **gone** (100 and 200 to start with).
- The menu shows the mod's version, and you're told when someone in the room
  has a different one.

### Fixed

- Pitfalls no longer swallow other players.
- Other players face the way their Harry faces, not the way he moves (rafts
  too).
- Other players and enemies no longer fade away in the distance. Only name tags
  fade.
- Name tags show in every water level and stay steady behind walls, in every
  camera mode.
- No frozen copy of a player is left behind at loadzones, and nobody shows up
  in a level before they've really arrived.
- Players caught by a pitfall come back; rafts stay visible.
- Other players no longer turn into a block of ice.
- The menu's bottom hints are centred and no longer cut off.

### Changed

- Retro Harry's parts are now Hair, Head, Shirt and Pants. Settings saved by
  older versions aren't read : custom Head and Pants colors go back to the
  default, and the outfit goes back to Default.

## 0.1.0 (2026-11-14)

The first build given to players.

- Up to 8 players in a room, through the relay server. Each player is shown in
  the others' games with their animations, items (pickaxes, torch, sling, TNT,
  raft, shield, gas mask, canteen), rolls, jumps and climbs.
- Name tags over other players, joined / left messages and a player list.
- The in-game menu (F1) : players, appearance and display settings, keys.
- Outfits, one per player : Harry, Snowy Harry, Nicole, Native, and Retro Harry
  with your own colors.
- Other players stay through Harry's deaths and level changes.
- Crash logs, to send when something goes wrong.

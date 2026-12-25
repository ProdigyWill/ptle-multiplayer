# Multiplayer findings

Reverse-engineering notes from the Multiplayer mod's work. These are things not already in this
folder's other files or in Avasam's repositories. PC version 1.0.12.18-1. Each entry says how it
was found: (verified) means checked in game, (read) means read from the disassembly only.

## Threads and the device reset

The game uses several threads. A reset request (a lost fullscreen device) parks them in this order.

| Thread | Loop | Waits on the reset flag at |
| --- | --- | --- |
| Window / main loop (pumps messages, does the reset) | `0x68EBC0` | `0x68ECDA` |
| Game logic (one frame per loop, through vtable +0x64) | `0x68A070` | `0x68A0A4` |
| Draw commands (runs the render queue at this+0x38) | `0x699C50` | `0x699C88` (between two commands) |
| Jobs / loading (its own queue at this+0x24) | `0x6944C0` | `0x6944D4` |
| Another worker | around `0x66A9F9` | `0x66A9F9` |

- `byte 0x91768C`: reset requested. Set by the focus handler `0x6982A0` on deactivation (at `0x6983AC`), cleared at `0x68F1DA` once the reset is done. (read)
- `0x923AB0` / `0x923AB1`: the window thread asks the logic thread and the worker to release their resources. Each clears its own flag. (read)
- `0x923AB2` / `0x923AB3`: then asks them to recreate them. (read)
- `byte 0x8FB95C`: "game active". If `Present()` fails, the game sets it to 0 (`0x69A038`, `0x69A093`), and the logic and draw threads then wait for it. (read, verified: a failed Present stopped all drawing)
- The window thread releases the device's resources as soon as the flag is up, before the other threads have parked. A draw command that's running at that moment crashes in d3d9. (verified)
- The reset also waits for the job thread to finish (`[0x920F98]->vtbl[0x14]`, from `0x68EF4A`). That job may be blocked pushing into the full draw queue while the draw thread is parked, which freezes the game. (verified)
  - Queue wait: `0x706480`. Its 2nd argument set means "wait forever".
  - Queue push: `0x706340`. It blocks when the queue is full.
- Conclusion: triggering this reset while the game is running isn't safe.

### Which thread the mod's code runs on

- Game logic thread: Harry's and the puppets' ticks, and the level loaded event. (verified, by thread id)
- Draw command thread: `Present()`, so everything the mod does in its `Present` hook, including the F1 menu and what its buttons do. (verified, by thread id)
- When the logic thread is blocked for a while in Harry's tick, `Present()` comes again as it goes on with its frame. The draw thread's work then overlaps the next Harry tick: 40 times out of 40, with 300 ms stalls and the draw thread's update made to last 40 ms. (verified, Debug)
- How the mod uses it: Harry's tick updates the network. The `Present` hook does it instead once nobody has for 250 ms (a load, a pause). `NetLock` in `Network.cpp` keeps the two apart: the logic thread waits, the draw thread only tries. Nothing done while holding it may wait for the other thread.
- Without the lock both threads were in the network code at once, and with a pause added between choosing a loopback packet and taking it out, the packet list's own check failed ("vector subscript out of range"). The assertion first seen in a test ("vector erase iterator outside range") fits the same overlap, but its call stack was never recorded. No player has reported a crash from it.
- F1's Join used to replace the connection on the draw thread, and delete the old one while the logic thread could be using it. It's now done by the next network update, and the old connection is deleted a second later. (read, never seen to crash)
- The Custom skins page used to change the sharing and download state on the draw thread while the network update used it. The worst case was a chunk being sent while Share switched to a smaller file. (read, never seen to crash) Its buttons are now only noted, and done on the draw thread's first frame that gets the lock (`DoSkinAction`). Done without the lock, they met the game's thread 3 times in each game of the character test, whose updates are slowed just after a button; with it, never. (verified, Debug)
- The draw thread still reads names, pings and download progress without the lock, to show them. (read)
- The Custom levels page needs no button of its own done later: what it shares with the network's thread is copied in and out under the locks in `levels/`, and `AskForLevel` hands the rest to the logic thread. (read)
- A time the draw thread notes can be later than the `now` a network update began with, so an unsigned difference wraps to a huge one. A level asked for in that moment was given up at once ("no answer"). Read the clock after taking the lock that guards the noted time. (verified, Debug)

## Direct3D 9

- Device pointer: `0x941080`. Also at `0x926790 + 0x74` (`0x926804`). (read)
- Present parameters: `0x926790 + 0xED4` = `0x927664`. They're filled at device creation around `0x697E38`:
  - back buffer count: `mov [ecx+0xEE0], 2` at `0x697E6E`;
  - swap effect: `mov [edx+0xEEC], 1` (DISCARD) at `0x697EA8`;
  - multisample type: from `0x6685D0`, which always returns 0. `byte 0x940D90` set means 2 samples, at `0x697F6E`.
  (read, verified by changing them)
- `IDirect3D9::CreateDevice`: `call [eax+0x40]` at `0x697FB2`. `IDirect3DDevice9::Reset`: `call [ecx+0x40]` at `0x68F07A`. (read)
- The game's three `Present()` calls are at `0x6A243E`, `0x69A018` and `0x69A073`, all `Present(0, 0, 0, 0)`. The last two store the result in `[ebp-4]`; a failure means "inactive" (see above). (read, verified)
- `Present()` with a destination rectangle needs the COPY swap effect and a single back buffer. With DISCARD it fails. (verified)
- Display modes: `*(int*)0x920ED4` points to 16-byte entries (width, height, refresh rate, format), and `0x920EDC` is the current index. Entry 0 holds the chosen mode. `0x6679A0` copies the window size (`0x940D98` / `0x940D9C`) into the current entry. (read, verified)
- Viewport code: `0x699D20` sets the viewport from the current mode, or 512x512 when `byte 0x926428` is set (render to texture). The same goes for `0x69B150`. (read)
- Some full-screen passes (title screen) use pre-transformed vertices, so they ignore a viewport's X/Y offset. (verified)

## Window

- `CreateWindowExA`: at `0x6E8612`. The style dword is at `0x6E860A`, the extended style is `push 0`. (read)
- Bringing the window up (`0x60D650` ...):
  - `SetFocus` at `0x60D660`;
  - `SetForegroundWindow` at `0x60D66D`;
  - `SetWindowPos` at `0x60D68F`;
  - `ShowWindow(1)` at `0x60D6B2`, with its `push 1` at `0x60D6A9`.
  (read, verified by blocking them)
- The focus handler `0x6982A0` calls `SetFocus` and `ShowWindow` again on activation (`0x698383`, `0x698392`). (read)
- Keyboard poll: `call 0x6E8A80` at `0x663BBE`. It fills 256 DirectInput key states at `0x940EC0`, with the previous frame's at `0x940C90`. Overwriting them after the poll drives the game with no real key presses. (verified)

## Projectiles (`EIProjectile`, vtable `0x893210`)

Fields besides those in `ptle/EIProjectile.h`:
- `+0x1F0`: in flight. Set by Shoot.
- `+0x1F1`: may hit its thrower.
- `+0x1FC` / `+0x200`: bounces allowed / bounces so far.
- `+0x22C`: velocity.
- `+0x260`: explosion helper.
(read)

Functions:
- Shoot `0x559640(pos, dir, thrower, accuracy)`. With accuracy 1 there's no random spread: it compares a random number in 0..1 against the accuracy. (read)
- Update: `0x55B0D0` (vtable +0x2C) and `0x55A420`.
  - Sweep through the world: vtable +0x144 = `0x55AD30`. It ignores the thrower unless `+0x1F1` is set.
  - Hit: `0x559200`, called at `0x55B23C` and `0x55A523`. It does nothing if `+0x204` (hit flags) is 0. Otherwise it casts the target and calls the target's vtable +0xC8 with damage `+0x1E4` and force `+0x1E8`.
  - On impact: vtable +0x150 = `0x55B870`. Expiry: `0x55A100`, which calls vtable +0x128 and sets `+0x278`.
  (read)
- Explode (TNT): vtable +0x128 = `0x55BA10`.
  - Plays a sound (`0x473480`) and an effect (`0x4254A0` on `+0x260`).
  - Does the blast damage through `0x425060`. That function overwrites the projectile's `+0x204` / `+0x1E4` / `+0x1E8` from the explosion data, then calls Hit (`0x559200` at `0x425455`) for everything in range.
  - Broadcasts event `0x382D61C6` (`0x61EBB0` on `0x91A940`), probably a noise the animals hear.
  - Pushes physics objects with `0x55BEE0` (a sphere query for flag `0x40000`, then their vtable +0x2CC).
  So zeroing a projectile's damage doesn't stop its blast. (read)
- The factory `0x557840(type)` looks the type up in `0x9115A0` and loads the type's assets if they aren't loaded yet. (read)
- Gizmod's ProjectileShoot event comes from its patches of the throwers' calls to Shoot (`0x494253`, `0x501F12`, `0x556723`, `0x559B23`, `0x559EA5`, `0x559FFA`, `0x55E0A4`, Harry's sling `0x583711` / `0x583B77`, his TNT `0x595867` / `0x595960`). Calling Shoot directly raises no event. (read)
- The throwers clear `+0x1F1` right after the factory, which sets it. Shoot puts the projectile in its thrower's world when its `+0xC` world is null (`0x5EB5F0` on `0x917028`, then `0x6265A0`). (read)
- With TNT in hand, the first press of the item key (Up in the tests) readies it, a second throws it. The fuse runs about 1 s after landing. (tested)

How the mod shows other players' shots (`Projectiles.cpp`, projectile-sync, 2026-12-19):
- Sending : the plugin's `onProjectileShoot` keeps Harry's own sling rocks, super sling rocks and TNT (source == Harry), and sends type, position and direction twice, 50 ms apart, in `PACKET_SHOT` (11).
- Firing : as late as the puppet's moves are shown (`peer->delayMs`), from Harry's tick (not `Present`), only if the puppet is in our world. Factory, `+0x1F1` = 0, then Shoot with the puppet as thrower and accuracy 1 (the sender's spread is already in its direction). Both through register-saving thunks. The copy lands in the world and flies : the tests see it move about 38 units in 110 ms (a sling rock). (tested)
- Only for show : the mod remembers each copy and its thrower (the last 64), and patches five call sites, chaining to what was there before : Hit at `0x55B23C` and `0x55A523`, the blast `0x425060` at `0x55BD89` (so its Hits at `0x425455` don't run either), the broadcast at `0x55BE5A` and the push at `0x55BECD`. The sound and the effect still play. Tested : with these off, another player's TNT took a point of health from Harry; with them, none, and every hit, blast, noise and push of a copy is held back. (tested, autotest `PTLE_MP_SHOTTEST`)
- The sweep (vtable +0x144, `0x55AD30`, in the vtables `0x893210`, `0x897028` (Harry's sling rock and TNT use these two) and `0x86A850`; called directly only at `0x4FEFCE`) asks the world for the first thing on the path (`0x6291A0` on the projectile's world, filter `+0x264`, segment `+0x220`) and drops the hit afterwards if its instance (hit `+0x28`) is the thrower and `+0x1F1` is clear. (read)
- A player's real shot passes through the puppets on their screen, but a copy bounced off the other player's own Harry (playtest, 2026-12-19). So the mod puts its own function in the three vtables' +0x144 : for a copy, a hit on Harry or a puppet is dropped the same way, and the copy goes on through. Tested : a copy fired through Harry from 20 units away bounced back at 18 without it, got 47 along with it (`PTLE_MP_SHOTTEST`). (tested)
- Note : CheatLab's Ender Pearl patches the two Hit sites while it's on, and puts the game's call back when turned off : a copy fired after that hits for real until the game restarts. Not tried. Also not tried : a super sling rock, a TNT copy next to a breakable wall (the blast is skipped whole, so it shouldn't break), and the Release build firing a copy in game (the repro save is a boss arena with no items).

## Characters, skeletons and poses

- `CharacterBoneInfo` (in `ERCharacter::m_boneList`):
  - `m_translation` / `m_rotation` are the bone's rest pose in **model space** (heights climb from the pelvis to the head end).
  - `unknown2` is the rest rotation as a matrix; `unknown3` is its inverse.
  - With Hamilton quaternions (x, y, z, w), `unknown2` = R(q)^T: the engine uses row vectors, and translation goes in row 3.
  (verified on Bittenbinder's and Harry's skeletons)
- The Transform buffer `0x917940` (48 bytes a bone: quaternion, position, pad, scale, pad) is what `EAnimController::ComputeModelPose` (`0x61B860`, vtable slot `0x8A5888`) works from. It holds each bone's **local rotation**, not an offset from the rest pose. Identity is not "at rest": with Micay's pelvis set to identity she lies flat, since the pelvis rests at about (0.707, 0, 0.707, 0) in model space. Harry's untouched end bones are identity there only because their local rest rotation is. (verified)
- Render chain:
  1. `EIHarry` render (vtable +0x34 = `0x4B42E0`) calls the character render `0x60FA40`.
  2. That calls `ComputeFinalPose` (`0x61A970`), then the skinned draw `0x61E150` (anim controller, the model at `+0x1B4`).
  3. The skinned draw passes the anim controller's `+0x4` and `[anim+0x18]+0x18` to the model's draw `0x622630`.
  (read)
- `EAnimController::ComputeFinalPose(root, frame)` = `0x61A970` (thiscall, ret 8). Once a frame (stamp at anim `+0x24`):
  1. blends the clips into the Transform buffer;
  2. calls ComputeModelPose (vtable +4);
  3. then an optional callback `[anim+0x5C](anim+0x60, root, skeleton, m_pose)`;
  4. then `0x61C0B0` scales every bone matrix by the float at anim `+0x50` (when it isn't 1).
  `EICharacter`'s render `0x60FA40` calls it on `this+0xB4` (the anim controller) with `this+0x160` (the transform matrix).
  (read)
- The pose array (`m_pose`, anim `+4`) is new every frame. ComputeModelPose's first call `0x61AB30` (once a frame, stamp at anim `+0x20`) points it at `m_poseBuffers[[0x917798]]` if set, or else allocates (skeleton bones x 64 bytes, 16-aligned) from the per-frame arena: `0x6F5350(arena, size, align)` with arena = `0x923620 + 12 * [0x923638]`. The pose matrices are skinning matrices in world space (translation = world position). (read, verified)
- The skinned draw `0x61E150` (thiscall on the anim controller: context, model, root, flags) calls ComputeFinalPose, then passes the **value** of `m_pose` and the skeleton's bone count to the model draw `0x622630` (thiscall on the model: context, pose, bones, flags). (read)
- The body isn't drawn during the render call: `0x60FA40` (with flag 4) only queues render items (`EICharacter +0x1B0`, set up in `0x60F540`). Their draw callback (at item `+0x24`) runs later, when the scene is drawn: `0x60FCF0(context, character, flags)` for a skinned model, which calls `0x61E150` with the character's current `m_pose`. (read, verified: pointing `m_pose` elsewhere just for the render call changed nothing for the body)
- **Shadows** ("qualityshadows" in the game's config sets `byte 0x940D91`): a shadow renderer (constructor `0x57F790`, 64x64 render target) draws each caster into a texture in `0x57FB50`. There it skins **a model of its own** (`+0x258`, Harry's whatever outfit he wears) with the caster's pose: `0x61E150` on `[this+0x25C]+0xB4` at `0x57FE33`. That's why every outfit casts Harry's shadow. The ground decal is drawn by callback `0x5807D0`. (read, verified by redirecting that call)
- **Skinned model layout** (`ERModel`):
  - `+0x14` / `+0x18`: parts, 16-byte entries `{ items, item count, ?, bone }`. With bone = -1 the part is drawn skinned by `0x6AE950`.
  - Each item is 0x24 bytes: `+0` material, `+4` geometry, `+0xC` chunk count. Each item is drawn by `0x62D400`, which goes through context vtable `+0x50` → `+0x4C` (`0x6CDBC0`, records a draw command).
  - Geometry `+0x1C` points to a command list, one block per chunk:
    - opcode `0x0C` (2 dwords): palette entry n (byte 1), then the bone's matrix slot `0x91AA40 + 64 × bone`;
    - opcode `0x12` (2 dwords);
    - opcode `0x28` (12 dwords): draws the chunk. It holds the vertex count (high word of its 3rd dword), a weights pointer, the stride (0x30 rigid, 0x40 weighted), the vertex buffer and CPU copies of the positions (float4), UVs and normals.
  - A chunk has up to 4 bones; one bone means rigid. The pose is uploaded as one block keyed at `0x91AA40` (`0x6228D0` → context vtable `+0xD0`).
  - The vertex buffers are D3DPOOL_DEFAULT, WRITEONLY.
  - (read, verified by patching: Bittenbinder's model 0x8874E1AE has two face chunks that list `Bip01 Pelvis` (slot `0x91AAC0`) with the head. Repointing that slot at the head removed the spike.)
- `EIHarry +0x19B4` is another object with a mesh of its own (asset `0xC51DB329`), skinned with Harry's anim controller by its draw callback `0x4EBCE0` (at object `+0x3C`, set in `0x4EB570`). It is **not** his shadow: skipping it changed nothing visible. (read, verified)
- Both the body and Harry's shadow read the pose array **after** the render call returns (deferred).
  - The shadow uses Harry's own skeleton or mesh whatever model is set: keeping another character's skeleton on all frame didn't change it.
  - Putting Harry's own pose back after the render fixed the shadow but broke the body.
  (verified)
- **Harry's model at level load** (`0x4ADB80`–`0x4ADC4D`): with an outfit cheat on (`0x90DA18` Nicole, `0x90DA19` Native, `0x90DA1F` Retro), both `m_characterCRC` (`+0x12C`) and `m_modelCRC` (`+0x130`) are that model's CRC. Without one, they come from the level's player info, `[[0x91702C] + 4]` (`0x5E2ED0` returns `[0x91702C]`): its `+0x18` is the model (`mov [ecx+0x130], eax` at `0x4ADC1E`), its `+0x14` the character. Then `0x60FEA0` and `EICharacter::Init` (`0x60F380`). (read, verified: Default put back the snowy clothes in Spinja Lair from it)
- `EICharacter::SetModel` (`0x60F770`) does nothing if `+0x130` already holds the new CRC (and a model is loaded at `+0x1B4`). Otherwise it stores the CRC, releases the old model (`0x60F4C0`), loads the new one (`0x621120`), and builds the render items again (`0x60F540`). So changing outfit in the middle of a level is SetModel with the new CRC, not writing `m_modelCRC` first (that kept the old model drawn). (read, verified: Harry changes outfit at once and draws the new one)
- **Skeletons** (`ERCharacter`, characters archive `0x91EB78`, loaded with `0x621120`; `+0x10` refcount, released with `0x6180B0`): a character's is its anim controller's `m_characterResource` (`+0xB4 + 0x18`). Harry's (`0x780BF795`), Nicole's (`0x7BBEDDE3`) and Native's (`0x182A7689`) all have the same 76 bones (names and parents), with different rest poses (Nicole's model on Harry's skeleton: her eyes in the wrong place). `EICharacter::SetCharacter` (`0x60F3D0`) stores `+0x12C` and calls `EAnimController::SetCharacter` (`0x618620`), which clears the anim layers and frees the pose buffers (`+0x10`, `+0x14`; allocated only above 64 bones) before loading the skeleton. The game calls it mid-level before SetModel (`0x54AEB8`, `0x57E794`), but on Harry from his tick it corrupted the heap (crash at the next level unload, freeing the pose buffers). Swapping `m_characterResource` alone (load the new one, release the old) works, layers kept. (read, verified: Multiplayer autotest SKINTEST)

## Harry's states and idle variations

- `EIHarry +0x3DC` (short) is his state, `+0x3DE` the one before, `+0x3CC` a pointer to the state's descriptor, `+0x3D0` (float) seconds in the state. GetState is vtable `+0x1A4` (`0x4C1220`), SetState(state, 1) vtable `+0x198`; its body writes the fields at `0x4B2068`. (read)
- State descriptors at `0x8EAB38`, 0x30 bytes each: `+0` id, `+4` name, `+8` anim id (below), `+0x10` logic, `+0x14` tick, ... States 0 to 11: idle, idlezen, idlescratch, idledance, idledbit, idledance2, idlestartle, idletired, walkrun, jumping, landing, falling. The script function `IsHarryIdleAnim` (`0x4E9290`) is "state 1 to 7". (read)
- Harry's anim ids: table at `0x8EC900`, 0x18 bytes each `{ id, name, clip CRC, blend time, 0, 0 }`, 0xE2 of them (count at `0x8EDE30`): 0 none, 1 idle (`0xB23CB6D0`), 2 idlezen (`0x9279E598`), 3 idledance (`0xF11F8411`), 4 idlebit (`0xD19BA126`), 5 idledance2 (`0x66CE67E6`), 6 idletired (`0x3444F367`), 7 idlestartle (`0x7291E136`), 8 idlescratch (`0x1BFA84D6`), 9 idleice, 10 idleweapon, 12 runstop... `EIHarry +0xE50` points to 8-byte entries per id, `+4` the anim layer: vtable `+0x288` (`0x4BFE00`) returns it, vtable `+0x310` (`0x4C4EA0`) plays it. (read)
- **Idle variations** (boredom): idle's logic `0x4D1DA0`. Entering idle (`+0x3D9` clear), `+0x3D4` = 20 (`0x8EE000`) + `+0x3D0` + 2 × random (`0x6F3570`). Once `+0x3D0` reaches `+0x3D4` (test at `0x4D1F08`, `jne 0x4D1FFB` at `0x4D1F19`), and `[[0x90F0AC]+0x62D9]` is 0, it picks a variation at random, never the last one (`+0x1610`, an index): index i = 1 to 5 (count 6 at `0x8EDF74`) when the random number is in [`0x8EDF50`[i], `0x8EDF54`[i]) (0, 0.1, 0.25, 0.5, 0.75, 1), state `0x8EDF3C`[i]: 3 idledance 10%, 6 idlestartle 15%, 2 idlescratch 25%, 4 idledbit 25%, 5 idledance2 25%. idlezen (1) and idletired (7) aren't among them. With `+0x12F4` set it resets `+0x3D0` instead; otherwise SetState. The Multiplayer mod turns that `jne` into `jmp` (`E9 DD 00 00 00 90`): Harry keeps his plain idle. (read, verified: the emotes autotest puts `+0x3D0` past `+0x3D4`; unpatched he goes into state 4 at once, patched he stays in 0)
- `EIHarry +0x16B0` is the anim id of the run-stop (12 runstop, 13 runstopslow), played by `0x4C5A70` (locomotion blend, from idle's tick `0x4C6070`); `byte 0x90FC88` is set while it plays. (read)

## Levels, deaths and respawns

- Dying loads the **same level again**: Gizmod's `LoadLevelEvent` fires with the current level's CRC, then `LevelLoadedEvent`. Harry's world (`EInstance::m_world`) can stay the same pointer through it, so a world change alone misses a respawn. (verified, Multiplayer autotest HSTEST 6)
- On a respawn, Harry's `m_healthValue` is back above 0 on his first tick after the load, about 60 ms before Harry's first tick after `LevelLoadedEvent`. Harry doesn't tick during the loading screen. (verified, same test)
- A loadzone to another level changes `m_world`, and the load events fire as usual. (verified)

## Hits, objects and hiding Harry (prop hunt research)

- **OnHit** is `EIGameInstance` vtable `+0xC8`: `(float damage, EInstance* source, uint32_t flags, Vector3f* direction, float force, void* params)`, thiscall, `ret 0x18`. Projectiles call it from Hit `0x559200`; about 98 call sites in all (`FF 9x C8 00 00 00`). Evil Harry P's (`0x47D5F0`, vtable `0x875240`) ignores the damage: unless `+0x949` is set, it stores the flags at `+0x394` and direction x force at `+0x770`. Harry's is `0x4BA910`. (read)
- Harry's melee reaches an Evil Harry puppet through OnHit **only when the puppet is solid** (`m_enableCollision`); not solid, nothing hits it. Source = `EIHarry`, damage 1, a new call every tick or two while the move overlaps. Each move has its own flag: strikecharge (state 39) `0x4`, strikespin intro/loop (41, 42) `0x8`, strikejump (49) `0x10`, strikerisingkick (47) `0x20`, strikecrouch (50) `0x200`, strikedown (48) `0x80000`. Hits came from every side for most moves. (verified: Multiplayer research autotest PTLE_MP_PROPTEST, Jungle Trail, Harry put in each state with SetState)
- Forcing Harry into a sling state (20), pickspin (93) or backflipstart (133) with SetState crashes at `0x6180BA` (null read, from `0x4735D7`): those states need their item or move set up first. dubjumpstrike (90) can't be entered from the ground. (verified, same test)
- **Real key presses** (the default keyboard controls : numpad 1 item out/away, 2 jump, 3 run, 4 attack, 8 crouch; the arrows are the right stick, Up fires or throws), the solid puppet 3 units away, every item in hand in turn. Hits on the puppet: attack with pickaxes/TNT/nothing = strikecharge (39) `0x4`; with the sling = slingpunch (141) `0x4`; with the shield = shieldstrike (102) `0x200`; a sling rock (Up, from aiming state 19) `0x1`, its source a type with no registered name; a thrown TNT (Up, toss state 124) `0x400`, source `EIProjectile`, its thrower (`+0x250`) `EIHarry`; the lit torch's fire, about 60 hits a second whatever Harry does, `0x800`. Not triggered by holding keys: the pickaxe spin (Down held stays in pickspinintro 94) and the super sling (Up held fires a plain rock): their input or unlock is something else. (verified, same test)
- `GizmodWorld::spawnProjectile` creates and throws a projectile but never adds it to the world: those shot at the puppet hit nothing and their position read as garbage, though TNT still hurt Harry. Real shots (above) hit. (verified, same test)
- **Harry's states** (table at `0x8EAB38`, 146 entries, `+4` name): attacks are 17 slingsuper, 19 slingaim, 20 slingstrike, 39/40 strikecharge, 41-44 strikespin intro/loop/outro/end, 47 strikerisingkick, 48 strikedown, 49 strikejump, 50 strikecrouch, 90 dubjumpstrike, 93-95 pickspin, 102 shieldstrike, 141 slingpunch; 55 dying, 144 deathfall. (read)
- **Hiding Harry**: clearing his `EInstance` visible flag (`m_flags & 1`) hides his body, shadow and held item; the camera still follows him. Setting it again brings him back. (verified, screenshots)
- **Level objects**: `ERLevel::m_entitiesByID` holds the placed objects. Jungle Trail: 450 entities, 325 of them `EIStaticModel`-derived (233 EIPlant, 35 EIHavokBreakable, EIEffector, and types with no registered name), 22 distinct models (`m_modelCRC`); sizes from the model's bounds (`ERModel::m_bounds`): plants 6-19 units, a stone pillar (model `0x62270AD3`) 7.9. Spinja Lair holds only 21 entities and no models. (verified)
- Moving one of a level's own static models (its `m_worldTransform` translation and its `EInstance::m_bounds` shifted the same) draws it at the new place at once. (verified, screenshot : the pillar beside Harry)
- A new `EIStaticModel` from the type's factory, given another object's model CRC, resource, transforms and bounds, then `AddToWorld` (`0x626670`), `ERLevel_SetupEntity` (`0x6268D0`) and `Init`, keeps its resource but is **never drawn**, whether added with the level object's flags (into the spatial tree at level `+0x30`, `0x6B5670`, by its bounds at that moment) or with `0x400` and without `0x40` (the update list at level `+0x5BC`). Level objects have `+0x10` = 1, a pointer at `+0x14` and at `+0x34`; the copy gets none of them. `EInstance::m_frameCount` is no draw counter (the level's pillar, drawn, reads 0). (verified)
- **Drawing a copy by hand works**: the static model's Render (`0x620070`, thiscall (context, flags)) draws from a per-instance array of render items at `+0x158`, one 0x38-byte item per item of each of the model's parts (parts at `ERModel +0x14`, count `+0x18`, 16 bytes each, item count at `+4`), which the level's loading makes; the copy has none, so Render writes through null (`0x620181`). Given the original's `+0x140`..`+0x1DF` and an array of its own (the original's copied), it draws where its `m_worldTransform` says when Render is called from Evil Harry's render hook (vtable `0x875240 +0x34`, chained), moved every tick. (verified, screenshot : the pillar beside a hidden Harry)
- Render items hold per-draw fields (`+0x0C` flags, `+0x18` from vtable `+0x114`, `+0x1C` a matrix copy, `+0x20`) and are queued with `0x628640(world [inst+0xC], inst, item)`. (read)

## Custom levels

Read in the exe and the game's files, and used by `Multiplayer/levels/`. Unless it says otherwise, seen working in the game (Debug autotests, `PTLE_MP_LEVELTEST`), always in Pusca's arena.

- **The arena** is level `a62`, CRC `0xCFD2FE10`, reached from the Gates of El Dorado (`0x93F89D45`). 157 objects in its list. The floor is at z 0, open for about 110 units each way in X and 150 in Y; Harry's own start is (-0.1, 105.3, 0). It has no door out once the fight is gone, and no save point.
- **The 12 pillars** are `EIPuscaRigidBody` objects (model `0x56F95BD3`), in a ring at x +-90, +-40 and y +-30, +-90, z 0.8 to 29.4. The plates under them belong to the level's own mesh and stay.
- **Archives.** `data\index.ind` holds a table per archive (levels at `0x90`, models at `0x14E4`) : a count, that many sorted CRCs, then (offset, size) pairs into the uncompressed `.arc`. A model's name is at +10 of its record. 1797 models.
- **A level's object list** : u32 how many in all, then per class its name (ends with 0), u16 version, u32 count, u32 bytes, the records (u32 id, then what the class's Deserialize reads) and u32 `0x900DBEEF`. A wrong version : the class is skipped.
- **Who reads it** : `0x625C20` (thiscall on the world : stream, bool again, list; `ret 0xC`). It only calls the stream's vtable +8, `Read( void* to, size )` (to 0 : skip). Called at `0x625883` when a level loads, and at `0x625949` when Harry comes back to life in it.
- **How the mod uses it** : both calls get our own stream, holding the list with classes left out and `EIGamePlatform` records (version 5, 114 bytes, `PlatformRecord` in `LevelObjects.cpp`) added. The game makes, draws, lights and collides with them itself. No game file changes. Models load when an object needs them, from any level's : all 1797 did, as platforms, in nine levels of about 200 (test `models`, 2026-12-23; a few seconds in each, not walked on).
- **A model the game doesn't have crashes it** as the level loads : access violation at `0x622203`, reading +0x18 of a null model (called from `0x48DA99`, EIGamePlatform). The mod looks every model up in `index.ind` first (`GameHasModels`) and refuses the level, its own or another player's.
- **Gizmod's LoadLevelEvent isn't raised** for `ScheduleWorldLoad` (`0x5EBA90`, Gizmod's "Go to"), so it can't tell when a custom level ends. The mod decides at `0x625883` instead.
- **The level's own script** : `0x509760`, called once at `0x5EC105` at the end of a load, runs the ERScript with the level's CRC. The arena's starts the fight, and crashes at `0x418700` (a null object, SetState from `0x423A10`) when Pusca or his minions aren't there. The mod skips the call in custom levels. Harry is then at (0, 0, 0), not at the EIPlayerStart, so the mod puts him at the start.
- **EIGamePlatform**, in the object : position `+0x1EC`, scale `+0x1F8`, rotation (quaternion, w last) `+0x204`. Its tick (`0x48DFB0`) makes the transform, box and collision again from them, and carries whoever stands on it : writing them each tick is all a moving platform needs. No platform in the game is scaled, and one scaled and turned got a box of NaN and infinity.
- **What a line hits** : `EInstance` vtable `+0x44`, thiscall `(filter*, from*, to*, hit*)`, `0x48E420` for platforms (`+0x48`, `0x48E450`, is the sweep). Asked with Harry's own filter (`+0x230`), it tells a spike from the empty corner of its box. The mod's deadly pieces use it. A spiny ball's 5 units are under its size limit, so it goes by the box.
- **Putting Harry somewhere** : `EIHarry_Teleport` `0x4B55F0` `(matrix*, true, 1.0F)`. Row 1 of the matrix is forward. It doesn't turn the camera : the EICameraFollow (vtable `0x8715F0`) needs `m_yaw` and `m_targetYaw` = pi - Harry's angle (0 looks along -Y and it turns the other way), otherwise "forward" is still the old way.
- **Moving the camera with him** : after a teleport the EICameraFollow eases from where it was, across the whole level. To make it jump there too, write what it looks at (`+0xC0`, `+0x158`, `+0x164`, `+0x18C`, `+0x198`) and where it stands (`+0xCC`, and its matrix's last row `+0x110`) : 34.8 behind Harry, 3.5 above a point 4.1 over his feet, as it stands when it has followed him. The game sets it up again just after a load, so the mod holds it there for 0.6 s then (0.15 s after other teleports). (measured, tested by `run-<level>`)
- **What else it remembers** (2026-12-24) : where it stands is worked out each tick from what it looks at now (`+0xB4`), `m_yaw`, `m_pitch` (up is more) and `m_distance`, which goes towards how far it really got. So after a teleport out of a tight place it kept to that short distance and height, and coming up from 80 units below it got stuck under the floor. The mod sets `+0xB4`, `m_distance`, `m_pitch` and their targets too, and where he stood last (`+0x174`, its height again at `+0x170`). In a place of our own it also stops short of the wall behind him. (seen in a dump, tested by `back-<level>` : every flag, after 0.4, 1.5 and 4 s)
- **Two threads** : the game ticks (Harry, the camera, setting the renderer's view at `0x64A480`, `0x64A4C0`, `0x64A500`) on one thread, and draws and presents on another. The view for a frame is often set while the frame before it is still being presented, so "the view was set this frame" (`g_rendFrame == g_presentCount`) is false in about one frame in 15 : the checkpoint flags blinked that way. Our Present hook and so the F1 menu run on the drawing thread too. (verified : thread ids logged)
- **The camera a draw uses** : vertex shader constants c32 to c35 hold the view times the projection, transposed (c36 the view, transposed; c24 the projection). They matched our copy of the camera in all 19 frames compared, from the frame's first draw on. The mod draws its flags with c32 to c35, read at the draw it hooks. (verified, in Pusca's arena only)
- **How far he jumps** (measured, `tests/levels/probe.level`) : he runs 21 units a second. A tapped jump rises 4.75 and covers 10.9 on the flat, a held one 6.3 and 14. He lands straight on tops up to 7.5, and grabs the edge and climbs (1.5 s) from there to 12.5, the highest tried. A fall of 45 doesn't kill him.
- **A new level at the old one's address** : going from the arena to a custom level built on it (or from one of those to the next), both Harry's ERLevel pointer and the CRC stay the same. Gizmod's LevelLoadedEvent comes only after Harry's first tick there, so for that tick the mod still held the old level's puppets, already freed. It counts the calls to the level's script (`0x5EC105`, once per load) instead (`g_levelsLoaded`). (test `levelrefuse` : 4 loads of 4 failed without it, none with it)
- **The fight and a custom level** have the same CRC, so the mod sends another number as the level of a player in a custom one (`LevelKey` : its file's CRC, moved on if it's one of the game's levels). Players in different ones then don't show each other, builds from before custom levels included.
- **One clock for the moving pieces** : each player in a level asks the one who's been there longest what their clock says, takes the quickest of the last 8 answers and eases towards it (`LevelClock.cpp`). The first answer can be 300 ms off, having waited while the level loaded, so none is believed before the third. Between two games on one computer, one set 1.7 s off, the two were a few ms apart. Not tried over the internet.
- **Holding him at the start of a race** : the mod gives the game no keys and no pad (the two hooks in `Input.cpp`) until "Go!". A key held through it counts from then on. (keys tested; the pad's way is the same code, not tested with one)
- **Kaboom as a base** : level CRC `0xE411440A`, one of the native games. The same stadium as Pusca's arena, about twice as bright, open to the sky : nothing solid within 111 units of the middle at any height, walls and stands beyond, the mesh ends at z 508. Leave out `EIHavokBreakable` (168 : the TNT pillars), `EIOlympicBomberman`, `EICinematic` and `EITreasureIdol`. Pieces work up to z 486 at least (tested with Tower of the Lost). The game's own Kaboom, loaded after a custom level on it, has all its objects and its own HUD number again. It waits on its first screen, where Harry has no ticks : a test there has to run from the keyboard poll.
- **A level's HUD** : the level's data (world `+4`, then `+4`) has the CRC of the HUD class's name at `+0x88`. `0x5ED450` (thiscall on the world, one argument, called at `0x5EC0ED` before the level's script) makes it. The native games ask for their own (Kaboom : `EGamesUIBomb`, `0xF23DCD7E`), with a score and a 60 second clock, and `0x5EB090` knows a native game by it (world `+0x31`). Without the game's objects, the clock running out crashes at `0x418700` : 10 games out of 10, a minute after the start. The mod writes `EUIHudMain` (`0xEBE9B2CA`) there for custom levels, in a hook on that call : the ordinary health HUD, no clock, no crash. (tested for 80 seconds and more) The game keeps a level's data in memory after leaving it, changes included : the first version left the game's own Kaboom without its clock until a restart. So the mod remembers the number it replaced and writes it back when that level is made without a custom one. (tested : `run-tower-of-the-lost`)
- **Platforms that aren't there** : the mod hooks EIGamePlatform's vtable (`0x8779C0`) `+0x44` and `+0x48` to answer "nothing hit" for a piece that has vanished, and clears bit 0 of `m_flags` so it isn't drawn. Harry then falls through it, from standing on it too. Moved away instead, it would carry him along. (tested)
- **What Harry can jump** (tests `moves` : key presses, logged every tick; retail PC speed). He runs at 22 to 23 units a second and keeps 23.3 in the air.
  - One jump, held : 6.3 up, 14 across on the flat. Tapped : 3.7 up.
  - **The double jump** (jump again in the air, state 27) : 4.0 up from wherever he presses it, once, at any time after a jump, however fast he's falling. Best height 10.2 (pressed at the top), 26 across on the flat (pressed as late as he can).
  - Attack in the air (jump, then attack : state 49) goes as far and as high as the double jump.
  - **He can still jump after running off an edge** (coyote time), for about 0.5 s. (0.15 s and 4 units, it said here before : that was only how late the first test pressed.)
  - He grabs an edge up to 7.1 above his feet and climbs it (about 1.6 s) : 13.4 above where he stands with one jump, 16.4 with two. 14.4 and 17.4 were out of reach.
  - All together, late off the edge, late second jump, grab at the end : 33 across on the flat.
  - A robot (tests `climb`) made jumps of 31 on the flat every time and 33 sometimes. The furthest ones it made in the tower (the gap `check.py` gives) : 31 across to 9 lower, 29 to 1 up, 27 to 3 up, 25 to 4 up, 22 to 10 up, 17 to 14 up.
  - **Models he can't stand on** : the statue `3E8B6070` (he falls through it) and the tall carved stone `D0E456AB` (a pointed top, he slides off). The ice `61963BCA` is uneven. The gold pedestal `01E3C0B9` is hollow in the middle : his feet are 1.4 below its box's top.
  - These are without the skills : with the dash and the Rising Strike he goes further, see Harry's hands, items and skills. Holding run (numpad 3) made him slower, and attack while running didn't lift him.
- **A level's own files, and a place of our own** : see the next section.
- Not tried : Pickaxe, Raft, Tuco and Whack as bases (read only : all but Pickaxe are too narrow or low for a tower), dying to an enemy in a custom level, classes other than EIGamePlatform added to a list.

## A level's own files : ground, walls, sky, fog and music

How the mod gives a custom level a place of its own (`Multiplayer/levels/` : `PlaceBuild.cpp`, `PlaceLoad.cpp`, `LevelLook.cpp`). Read in the exe and checked by having the game load, draw and walk on files made from scratch (Debug tests, on Kaboom, 2026-12-24).

**Loading**

- `0x6257A0` (cdecl, a stream; called at `0x68847B`) reads a level from `levels.arc` : u32 the size of the first half, the first half, then its physics and its objects. When Harry comes back to life the file is read again, but the first half is skipped. The mod hands it a stream with its own first half, then the rest of the file.
- The first half is a store of objects : a table of classes (name CRC, u16 version, u32 count), then the objects, each ending with the byte `0xB7`. They point at each other by number, counted from 1. Ours has `EBoundTreeNode` (the parts' boxes, halved again and again; the game leaves out what isn't in view by them), `ERLevel`, `EIStaticSubModel` (one per part of the model), `EIAmbLight`, `EIPointLight` and `ELightOctreeSmall` (which lights reach where : at most 4 in one place). Then what's seen from where (`JBSP`) : one room of six planes does.
- The level's model is asked for by its CRC twice, by `0x62737F` (for itself) and `0x6B3F8C` (in `0x6B3F70`, for what's solid). Both go to `0x621120`, and the mod changes the CRC in both. The physics asks by name instead (`0x67CEA0`), so the model has to be under the CRC of the level's name. `0x6F8EC0` makes a CRC of a name (in capitals).
- `0x620D50` (thiscall on the models' manager `0x91A9B8` : crc, file, 0, true) loads a resource from a file we give it, if there isn't one by that CRC. `0x6180B0` lets go of one. `0x621950` : is there one ? So a model never has to be in the game's archives : the mod's are only in memory.
- The end of an `EIStaticSubModel`'s record says which of the model's solids (first, last) are that part's; -1 : none. The mod gives the first part all of them.

**A model (ERModel)**

- Version, name, scale, then its parts : each a bone (-1), and meshes : shader CRC, flags (2 texture coordinates, 4 colors, 0x20 indices), one chunk. The indices are one triangle strip, counterclockwise from the front; the back isn't drawn. Colors are doubled : 128 is the texture as it is.
- Then a sphere and a box round it, what may bump into it (`+0x6C` : `0x2000010F` is everything), and what's solid : an octree of faces (`EColOctree`, its count at `+0x74`; `0x622D30` asks both before looking for a hit). A leaf with one face keeps the face's place in the stream itself, one with more keeps where their list begins.
- **A model's solids are drawn too**, with their own shader. The level's aren't (no part of the level shows them), but a piece's model showed its solid box over itself. Shader `0x1F0F3D51` ("collision") isn't drawn : the mod's models use it for what's solid.
- **What bumps into a face** is in its shader's record, byte 10 : 1 Harry, 2 the camera, 4 and 8 others, 0x10 Havok; and byte 11, bit 1 : weapons. Read from the records. `CD80ADF8` ("collision") is `0D 01` : no camera, which is how it went under the stairs. The game's stone is `0F 01`, `B21EBD02` gp_collision_only_harry is `01`. The mod uses those three; the camera on the new stairs and the Harry-only walls haven't been played yet. 0x20 may be no climbing (`39781851`, `94D75DAB`) : not tried.
- **Normals** : mesh flag 8, a u32 each, signed, 11 bits x (lowest), 11 y, 10 z (compared with the game's idol). Every mesh of the game's with normals has 0x20000000 as well. Shaders with a second, reflecting layer need them : idols are `2000002A` (no colors), others with baked light `2000002E`. The mod works them out from the triangles (`WriteNormals`).
- Seen-through things are drawn in the order of a number in their shader (byte 6 of its record) : the waterfall's is 8, the light beam `0x3698D725` has 1 and vanished behind any water, `lightbeam` `0xE10A0B72` has 200 and is drawn over all of it.

**Lamps, for what's lit as it's drawn** (Harry, and shaders like the idols' gold `1B2C423C`)

- Each instance keeps its light at `+0x160` : the ambient color, then two lamps (color, direction). `0x61FC40` (vtable `+0x3C`, sets its transform) reads it again when the transform has changed, through `0x639820` : the first time as it is, later a sixth of the new light at a time. `0x620020` reads it at once. `+0x140` : whether it takes light at all (`0x620070` draws it with it).
- `0x614590` works it out : `0x62B720` asks the level's light tree (`+0x604`) for the lamps at a point, `0x614170` adds each up.
- **In `ELightOctreeSmall` a child's number has x as its lowest bit, then y, then z** (`0x6B7490`) : the other way round from the solids' tree. The mod had it as the solids', so lamps were found in the wrong places : an idol 5.5 from a lamp got only the ambient light, with it right the lamp's 0.85 0.60 0.20 too (logged, 2026-12-24).

**Sky, fog, music**

- `0x509490` (called at `0x5EC03D`) starts a level's look from its data (world `+4`) : up to three skies, model CRCs at `+0x28`, `+0x2C` and `+0x30`, and the music at `+0x34`. The mod takes the skies out for that call and puts its music in, and adds its own sky with `0x40AD10` (thiscall : crc, 0, 0, no transform). The data is put back after : the game keeps it.
- `0x40B560` (called at `0x5EC8D5`) draws the skies, each 1500 times its size (`0x90D280`) times its model's own scale (`+0x64`), round `0x90D28C`, with the far plane at 20000. The fog is on by then, so with fog nearer than that the sky was all fog. The mod's sky is 5 units in radius round the camera, and the far plane is put a thousand times further while it's drawn.
- The renderer `[0x90F0AC]` : far plane `+0x5D64`, near `+0x5D60`; `0x647280( 0 )` makes the projection again. The fog (`0x648B20`, set at `0x5EC8BD`) begins at the near plane and is whole at a quarter of the far one, so the mod sets how far one sees by the far plane. `0x648C00( on, r, g, b )` is the scripts' fog. The color behind everything : `0x5E2ED0()`, then `0x50A7F0` to set and `0x50A820` to put back.
- `0x522A60` (thiscall on `0x910850` : crc, seconds, 0) fades to another music; `*0x910850` is what plays. Streams' CRCs are in `index.ind` at `0x246F0`, shaders' at `0xCF50`. Used : `6AA55FE2` (Chameleon Temple), `B968A56C` (Crash Site), `E9B6DA62` (Native Village), `0739EF59` (Mouth of Inti), `921DC91E` (Ruins of El Dorado), `37B1AE46` and `486AD460` (Gates of El Dorado). Nobody has listened to them in the new level yet : the log says they play.

**How much it takes** (tested in the game)

- A mesh of 64,800 triangles in no order at all (a strip of over 65,535 indices) is drawn right. So is a place whose ground is one single part : the room then points at the part, with no tree over it.
- The Drowned Sun (90,431 triangles, 151 parts, 101 lamps, 82 pieces) loads in under a second more than the base alone. The mod's limits are higher (300,000 triangles, counting its own models once for each piece of them, and 5,000 meshes), and nobody has tried those.
- `0x620D50` returns whatever is loaded under a CRC already. So a level whose own models would share a CRC with one of the game's is refused, or the game could be given ours when it asks for its own.

**Not tried** : the game's own water, ladders, vines or wall holds in a place of our own, more than one room (all of it is looked at at once), another base than Kaboom.

## Harry's hands, items and skills in a custom level

Used by `levels/LevelGear.cpp`, `PieceGrab.cpp` and `LevelPieces.cpp`. Seen in the game (Debug, tests `moves` and `proving1` to `proving6`, 2026-12-24) unless it says read.

**How far he gets with the skills** (retail PC speed)

- **Heroic Dash** (the run button, numpad 6 on the keyboard here, mashed every 90 to 400 ms) : 53 units a second, a run is 23. Full speed after some 25 units; 5 units of run-up already give nearly the whole jump. Held, it fades back in about a second. `+0x191C` the skill, `+0xBE4` the button, `+0x704` dashing, `+0x1618` what's left of it (from 1; a press fills it).
- In the air he's at about 24 whatever he did on the ground. What makes the dash's jump long is that he keeps his speed for about 0.5 s after running off an edge, and can still jump then : 44 across to the same height, 49 with the edge grabbed (26 and 33 without the dash). The furthest seen : 61, to 40 lower.
- **Rising Strike** (attack, then jump 30 to 220 ms later; states 39, 47) : 14.7 up, 13 across, no double jump after it. With an edge to grab he got onto a block 20 high, not 21.
- **Smash Strike** : jump, jump again 0.4 s later, attack 0.3 s after that.
- **Pickaxes** (state 56) : he climbs what has the surface `0xDE2A7BF2` (`+0xC` of its shader). The look (`3D4DA720` and others) isn't solid to him : the solid one is shader `0x7E7B8110`. Up with the arm and forward with the stick by turns : 24 units in 2.3 to 5.3 s.
- **Sling** : the rock flies nearly flat, 3 to 6 above his feet at most distances from 8 to 95. It goes where he faced when he took it out.
- **TNT** : thrown, it lands 13 to 18 away.
- **Raft** : comes out on land or wading, not while he swims; then he hops off the edge with it (states 108, 110, 109). Each stick is an oar : both together go straight at about 12 a second, the left one alone turns right, the right one alone turns left, one up and the other down turns fastest.

**How the mod uses them**

- **An idol taken by hand** : `0x4BB830` looks for an `EITreasureIdol` in a box of 1 round Harry's hand (matrix `+0x470`, its row 3 : `+0x4A0`), only while his arm is out (`+0x368` or `+0x36C` isn't 0), and calls his vtable `+0x1C8` with it. That's states 82 and 83, begingrab and grab : half a second in, the state calls the idol's vtable `+0x120` (it was taken). The mod's `grab` pieces look for the hand the same way, and give him an object of ours with a copy of the idol's vtable (`0x89A2F8`) and an empty `+0x120` : so he takes a model of our own with the game's own movement, and no idol is counted. He has to be 1.6 to 2 away, with the arm up for up to 1.5 s.
- **What hits a piece** : EIGamePlatform's OnHit (vtable `0x8779C0`, `+0xC8`). A sling's rock gives flags 0x1 and force 1, if the shader of what's solid lets weapons hit it (byte 11 of its record : `CD80ADF8` does, `1F0F3D51`, "collision", doesn't : rocks fly through).
- **What hits Harry** : his OnHit, `0x4BA910`, picks a state from the hit's flags : `0x2000` or `0x10000000` knocks him back (state 138), `0x800000` crushes him (112), else it's an ordinary hit (32). Health is `+0x638`. The mod's `hurts` pieces send a knockback with one heart.
- **Frozen** : a hit with `0x400000` (what the game's icy water sends) puts him in a block of ice : state 125 (frozenintro, 1.1 s), 126 (frozendroped, 2.2 s : he's put 100 above the last safe place, Harry `+0x6D0`, and the ice falls down on it), 128 (frozenexit, 1.8 s, it breaks). The place is read as 126 begins and again as it ends (`0x4E6D20`). The mod's `freezes` pieces send it with one heart, after writing the place where he stood 0.4 to 0.8 s before into `+0x6D0` : on a tower the game's own idea of it wasn't tried. The ice shows his place as 126 begins. An electric shock is the same three states (next).
- **Electric water** : his ground code (`0x4B2210`) looks at the water he's in (`+0x7C`) when he'd begin to swim, so where it's 3.5 deep. Is its byte `+0x234` set, it sends his OnHit 1 heart of kind `0x20000000` (`0x4B2560`) and lights the water up (`0x682370` on its `+0x2B0`). OnHit puts both that kind and the ice's (`0x20400000` together) into state 125 (`0x4BAC36`) and keeps the kind in Harry `+0x18F0`, which is how the states tell them apart : he's flung up with lightning on him (125, 1.1 s), comes down from 100 over `+0x6D0` (126, 2.2 s) and gets up (128, 1.8 s). The game brings its own black bars, camera and sounds. A last heart isn't taken in water (`0x4BABF3`). States 129 to 132 (bigshock...) are in the table too, but this doesn't use them. 126 adds the 100.0 at `0x86B728` to the height (`fadd` at `0x4E6E0D` and `0x4E6E64`), lets him down at 45 a second (seen : 100 in 2.2 s), stops at nothing solid, and puts him on the place as it ends. The mod has those two read a number of its own, as high as there's room over the flag, and slows his fall by as much : from 100 up he and the camera were in the stone over a doorway, and from less without slowing him he sank through the floor. Tried in game (Debug) : all of the above. With one heart left the mod puts him back at his flag itself, before the game's own hit. How the mod uses it : a level's `deadly` water is of the electric kind, the mod writes the last flag into `+0x6D0` for as long as he's over it, so he lands there, and does what coming back to a flag does (things that crumbled are back) as state 126 begins. If he's in it for 1.2 s and wasn't hit, the mod sends the same hit itself.
- **Things with nothing solid** : the snowball `860A8D81` is one : a line through it meets nothing (vtable `+0x44`), so a touch never counted. The mod tries three lines through a thing's middle, and takes it for a ball as big as its box if none hits.
- **Sounds** : `0x473480` (thiscall, `[0x90F0C4]`, an `ESfxManager`) plays one : its CRC, where (a pointer), how far it's heard (-1 : its own), whose it is. 0 : it's too far from the camera (the `jingle`'s range is 200, a splash's 65), or it isn't loaded. `0x621120` on `0x920F48` loads one, and it's gone again as soon as nobody holds it (`0x6180B0` lets go) : the mod keeps its three until the level is left. The mod uses `shaman_buy` `02C41B12` (a flag), `treasure_grabbed_sting` `CC04DC71` (an idol) and `jingle` `1E86B3CC` (the finish). The game took all three on a place of our own, the flag's in Kaboom and the finish's in Pusca's arena; the agent can't hear them. `olympicwin1` to `3` and `hint_treasure_spotted` are words, by their spectrograms. In `sounds.arc` a sound's name is at `+6`, its samples' CRCs come after; those are Xbox ADPCM, in `samples.arc`.
- **The game's own webs, targets, stones and gold** (read in the archives, 2026-12-24; none used by the mod yet) :
  - A web the torch burns is an `EIPitfallCloth` with an `EIWebEffector` ("WebTorchSensor01") : Punchau Shrine, Battered Bridge, Altar of Huitaca, Jungle Trail. Scripts `9FB79E38` spiderweb_burn, `A99880D3` spiderweb_collision, `3B8841E1` spiderweb_nolook; particles `18F724E5`, `81FE755F`, `F6F945C9`, `689DD06A` flame_spiderweb_01 to 04, `D621DCD9` its ashes. Older models, 63 x 56 : BreakableTorchSpiderWeb_Static `16A69F13`, _Burning `19ADBCC4`, _Skeleton `AF2B8C7C`.
  - The Great Tree's target for the sling is the model `752B606F` ("DrainSwitch"). `D8EC3A56` is ingame_sling_target, a marker 1.3 across.
  - What falls on Harry's shield in the Native Village's rites comes from seven `EIProjectileGen`s that throw `ProjectileData/HowlerMonkeyMelon` (nine in the Great Tree). Scorpion Temple (Spirit) throws `fallingstar`.
  - A thrown thing's sound as it lands comes from one call, `0x55BC7A` (in `0x55BA10`), to `0x473480`; a coconut's is `252D0DF6`. The mod answers that call in custom levels with throwers, and lets that sound through only every 0.45 to 0.9 s (27 throwers gave 30 a second). The hits on his shield, `5FA0B654` and `0A747C30`, come from `0x619087` with his own movement, and are left alone.
  - Idols are `816D97BF` (silver) and `FC8E375F` (gold), 0.95 x 1.44 x 2.2. Their shaders `88EA4E84` and `1B2C423C` have a second layer, `E358AE3F` ice_crystal_reflection.
  - The electric eel's effects : `995A586D`, `19F445FF`, `1EF0B014`, `AE8860F3`.
- **Giving him the level's things and keeping his save clean** : `0x4BFBF0` writes Harry's skills, items, hearts and idols into the table of saved values (`[0x920058]`), called at `0x4AD3CF` (Harry destroyed, so also when a level is left) and `0x5E3A80` (the game is saved). The mod puts his own back for as long as either takes, and so for `0x59A5B0` (called at `0x59A51A` and `0x59A562`), which writes the item swap (`0x9106A2`) with the options. Saved values : `0x65FC40( key, default* )` reads, `0x65FD10( key, value* )` writes, `0x5E36C0( n )` is the key of the idols (0), the most hearts (1) and the hearts (2). Checked by reading the table after a death in the level and after leaving it. Not tried : saving from the menu inside a custom level.
- **Water** : `EIWaterType` (version 1, 102 bytes, read by `0x5E6970`) is a box he swims in, and the raft floats on. Harry `+0x7C` is the water he's in.
- **Kinds of water** : the record's kind picks one of ten entries of 0x34 bytes at `0x8F7510`, copied into the patch at `0x5E6B70`. `+0` and `+4` : its shaders (`7C2C281A` waves, `BFF9DFA2` reflection; 8 and 9 have a frozen one, `5E7C077D`). Byte `+8` : tar (kind 1; patch `+0x232`). `+9` : ice cold, he freezes (2, 5, 7, 8, 9; `+0x233`). `+0xA` : electric (3 only; `+0x234`). `+0xC` : how much one sees through it. `+0x10` : how big its picture is. `+0x20` on : its color (0 a deep blue, 3 teal, 6 as 0 but brighter). Levels : 0 the temples' pools, 6 the jungle, 3 the caverns with eels (b04, b63, c06, a01), 2, 8 and 9 the snow. A level file's `water` line takes `kind <n>`; without it it's 0, or 3 if it's `deadly`.
- **Its waves** : every kind has them, and what floats or swims makes rings in it. A flat face of our own a little under the box's top hides them : The Drowned Sun's cistern had one until 2026-12-25, and its water looked like a plate.
- **How deep the raft lies** : `0x8EE080` (0.7) under the top of the `EIWaterType` box, wherever he gets on it (read by the raft's states at `0x4CD537`, `0x4E36A0`, `0x4E386A` and `0x4E7AB7`; measured from a step, from deeper water and from a stair). In a custom level the game draws water of its own at that top, with his mirror image in it, so a higher box doesn't help : the ring stays under. The mod writes 0.1 there while a custom level is loaded and 0.7 back when it's left : the ring lies on the water. 0 works too; at -0.2 and above he never gets afloat (state 110, not 109). The record's kind (0 to 9) makes no difference to it (tried with 0, 3 and 6). How the box lies to the water one sees in the game's jungle levels : 0.7 to 0.9 above.
- **The end of an `EIWaterType` record** is a file name and then a second, empty string : two zeros for a record without either. With one missing the game reads on into the next class's section and never stops : an endless loading screen, but only when some class comes after the water. The object reader (`0x625C20`) goes on until it has counted as many objects as the list says, and doesn't check `0x900DBEEF`.

**Far things, effects, wide screen** (used by `LevelPieces.cpp`, `LevelEffects.cpp`, `LevelShots.cpp`)

- **Small things fade out from afar** : vtable `+0x108`, `0x613410` in the platforms' (`0x8779C0`) and the particle emitters' (`0x8A6098`), goes by a thing's size and distance. It sets `+0x24`, and the alpha `+0x1C` = `+0x20` * `+0x24` * `+0x28`. An idol was gone from 100 away. The mod answers that call itself for its own pieces and effects, which never fade.
- **A particle effect in a level** is an `EIParticleEmit` (version 1, 49 bytes, read by `0x631930`, constructor `0x630A90`) : `0x6339E0` turns it on and off, `0x632FE0` sets which effect, `0x633730` moves it, `+0x1DD` says whether it's giving off anything. The effects' CRCs are in `index.ind` at `0xB0CC`, 650 of them. The mod checks a level's effects against that table before it loads.
- **What some effects look like** (all seen) : the pickups' glow, rays and sparkles `16433C26`, `62A97916`, `167969DA`; white rays `3EA85EC8`, a yellow star `4A421BF8`, a blue star `EC35C6B7`, blue rays `98DF8387`. A burning web `18F724E5`, `81FE755F`, `F6F945C9` and `689DD06A`, some 10 wide each (`43383C6E` is all of them, 40 wide : it fills a passage). The eel's `995A586D` : white flashes over some 40 of floor, now and then; `AE8860F3` a bright sheet with arcs; `1EF0B014` a faint blue glow. `8B024F82` a brown cloud of dust. The `pf_cin_lightning` ones turn whole walls white.
- **Shader `6A2A787C`** (dr_eelectricity inner) on a flat face draws moving lightning, added to what's under it. `7FA8960E` (shockcloud) came out white with black holes.
- **The black bars of the game's cutscenes** : `0x471830` on `*0x90F0AC` brings them in and `0x471930` takes them away. The hearts are hidden meanwhile, the item icons stay. The game's own scripts for it (`0x53C700` to start, `0x53C760` to end) also remove every projectile (`0x5580D0`) and hide the rest (`0x53E970`); the mod only uses the bars.
- **Throwing a projectile** : the factory `0x557840`, then Shoot, `0x559640`. `62CF53CC` is the howler monkeys' melon, `984B0C66` a coconut that breaks on the first thing it hits. One that lands on the shield held up puts him in state 106 (shieldhit). It sometimes takes a heart all the same (seen : two in 5 seconds under three of them, most likely what flies about as it breaks; not looked into), so the mod gives that back while the shield is up. Without the shield each takes one (tests `shield_stands` and `no_shield`).
- **An access violation, once** : `binkw32_o.dll+0x11FE0`, reading 0 (called from `0x6D078D`, `0x6A7BCE`, `0x67857B`, `0x6944AA`), about a second after Harry was put in a room with other music and thrown out of it at once. Bink plays the streams, so most likely two changes of music (`0x522A60`) too close together. Not proved. The mod now waits until he has been somewhere for a second before it changes the music, and it hasn't come back in the few runs since.

- **`byte 0x910C1C`** : while it's 1 the game draws neither hearts nor items (`0x53E970` sets it, `0x53E9D0` clears it, both for the game's own scripts). The mod sets it during a level's shots.
- **The cross on what the sling would hit** stands in the world, and is drawn for as long as he aims (state 19), whatever the camera shows. Where it's drawn from wasn't found : not `0x46C9D0` (called with a shader's CRC, tried), nor `0x583080` (looks at states 17 and 19, tried). The mod has him put the item away as a shot begins (`m_itemInHandNext` = 0 : gone in a frame or two) and take it up again after it.
- **The camera and pieces** : the game's camera goes through anything solid with the shader `CD80ADF8`, as our pieces have, so through a closed door. `LevelCamera.cpp` looks along the line from Harry's head to the eye at every view the game sets, and brings the eye in to 1 before the first wall it's behind (one it went in through the front of and never came out of) or door that's shut.
- **Things far from Harry rest** : pieces moved by the mod stayed where they were drawn first with him 500 away, and moved with him in the room.
- **After a hit** `+0x65C` and `+0x18DA` in Harry keep him from being hit again for a moment. Written 0, the mod's own knockback (state 138) works right after a coconut's hit.
- **Music by level** (read in the levels' datasets; tracks are in `index.ind`, "AudioStreams", 68 with the spoken ones) : `6AA55FE2` Chameleon Temple, St. Claire's camp; `B968A56C` Crash Site, Native Jungle; `5343974D` Native Jungle; `0739EF59` Jungle Trail, Mouth of Inti, Turtle Monument; `7DDE4BA1`, `C4AA4EB1` Mouth of Inti; `940B925A` Battered Bridge, St. Claire's camp by day; `37B1AE46` Battered Bridge, Gates of El Dorado; `486AD460` Gates of El Dorado; `921DC91E` Native Jungle, Ruins of El Dorado; `12DAF19A` Renegade Headquarters, Turtle Monument; `0D2BE290` Renegade Headquarters; `06F6407F`, `8F0DC923` Altar of Huitaca; `F6DF1212` Jungle Trail; `AB4855BC`, `4968BC71` Mountain Sled Run; `E9B6DA62` Native Village; `E42324E0` Twin Outposts. Which one is a cutscene's and which the level's own wasn't listened to. The other levels' weren't found this way.

**The order seen-through things are drawn in**

- All shaders are read as the game starts, before a mod can hook it (`0x62CCA0`, called at `0x62CB97`). Their manager is at `0x91EF00` : `0x621120( crc, 0, 0 )` finds one. `+0x14` of it is the renderer's part, which keeps the whole description from `+4` on (copied by `0x6A7030`) : flags `+4`, how many layers `+0x10`, the order `+0x14`.
- A layer's flags (`+8` in it) : 8, it's hidden by what's in front of it (D3DRS_ZENABLE, kept at `+0xC8` of the renderer's part), `0x10`, it hides what's behind it (D3DRS_ZWRITEENABLE, `+0xCC`). `0x6CA1A0` works them out, `0x6A12C0` sets them for each draw, with the compare function (`+0xD0`), the alpha test (`+0xD4`, `+0xD8`, `+0xDC`).
- The waterfalls' orders are 3 to 11. The game's walls of fire (`0x7B1A4C85`) have 0 and no 8 : a fall behind one was drawn over it, and torches showed through floors and doors. The mod gives that shader order 12, 8 and no `0x10` while a custom level with a place of its own is loaded, and puts it back after.

## Mod loader 0.4.0

- Loads `mods\*.dll`. 0.3.0 loaded `*.asi`. (read)

## Serial number check

Found while installing the game on a second PC: the saved serial copied from the first PC fails with "PitFall Harry has exited because the serial number is not valid." The check is in the game's startup function, around `0x60D6D7` to `0x60DDA5`; the error box is at `0x60E916`.

- **Drive**: it walks `GetLogicalDrives` from `A:\` (`0x8A4EA4`), and the first drive whose `GetDriveTypeA` is 3 (fixed) and whose `GetVolumeInformationA` succeeds gives its volume serial number, kept at `0x90283C`. Normally C:. (read)
- **Registry**: the key path is stored NOT-ed (byte by byte, ending at `0xFF`) at `[0x8FB958]`: `Software\Aspyr Media\PITFALL The Lost Expedition\Install`. That's why a string search of the exe only finds `...\Settings`. It opens HKCU first and reads the 16-character string value `Key` into `0x902828`; only when HKCU has no `Key` does it read HKLM (`WOW6432Node` for this 32-bit game). The installer's serial page writes it to HKLM. (read, verified)
- **Decoding**: for each character i (0 to 15), with `vs` the volume serial:
  - index = c − `'A'` for letters, c − 0x16 for digits; v = signed byte `0x8F6C50`[i × 0x24 + index]. v = 0x20 marks a character that's invalid at that position (sets `byte 0x93ED64`, which shows the error).
  - n = ((v − (vs & 0xFF)) & 0xFF) − `0x8F7744`[i], then & 0xF, stored as a dword at `0x941240`[i]; then vs >>= 2.
- **Test**: bits of the 16 nibbles go into `0x94123C` through the table at `0x8E65A0` (16 × 4 dwords: `0x40000000` = used, `0x80000000` = inverted, low byte = bit number). Then x = (x << 16) ^ x, + `0x1000BE56`; each byte through the 4 × 256 table at `0x8F6F60`; bits permuted by the 32 bytes at `0x8F7380`; + `0x5A510113`; (x << 16) ^ x; − `0x67DAFFBD`. The result, at `0x941238`, must be within [`0x44AE21AA`, `0x45DF4EAA`], or the error box shows and the game exits. (read; verified by reimplementing it: a working install's `Key` passes with its own drive serial and fails with any other)
- So the saved `Key` is the CD key encoded for one drive's volume serial number. To move an install to another PC, decode it with the old drive's serial and encode the same nibbles again with the new one (any character whose table value gives the right nibble and isn't 0x20). Put it in HKLM like the installer does: an HKCU `Key` wins only while it exists. The game never writes or deletes registry values (no `RegSetValue` or `RegDelete` imports). Done that way for a second PC's install; whether the game then started is still to be confirmed.
- **CD check** (`0x6E8410`, called right after the serial check): a drive of type 5 (CD-ROM) whose volume label is exactly `PTLE CD2` (`0x8A4EA8`); its letter goes in `byte 0x93ED65`. The game runs only when both pass. CD missing: "CD #2 not found" and exit. CD found but serial bad: it decodes the key once more (`0x60E080` to `0x60E419`, the same code), and the "Invalid serial number" box shows when its main loop ends (`0x60E916`). (read)
- `byte 0x93ED64` is also the game's "quit" flag: the window procedures (`0x60CF30`, `0x698xxx`) set it when the main window is destroyed or closed. (read)

## Harry's rest joints on disk (PC 1.0.12.18-1)

- In the installed `data/characte.arc`, the ASCII name `Harry` followed by a zero byte and the little-endian uint32 count 76 identifies one skeleton. Other names also have 76 bones. The first bone name in this copy starts at byte 367871 (decimal). Search by header instead of relying on that offset.
- Each record starts with an int32 parent (-1 at the root), uint32 child count and that many 32-bit indices. Next come three float32 model-space coordinates, then 16 bytes, one byte, 128 bytes and a zero-terminated ASCII name. The skipped bytes fit a quaternion, flag and two matrices as in CharacterBoneInfo. Their meanings on disk were not independently tested.
- Multiplayer's offline `scripts/models/preview.py` reads those pivots and parents. All 76 names matched the CheatLab listing in order. The head (38) is near (0.001, 0.404, 4.855), left hand (24) near (2.018, 0.474, 3.959). The toes point toward negative Y and Z is up. R_HandHold (71) has zero rest translation, so do not infer the in-game grip from this position alone.
- The offline viewer uses synthetic rotations. The viewer and offline skin tools read this archive. The later Debug experiment below reads a local OBJ or baked skin and uses the live pose.


## Drawing a rigid custom character (PC, Debug experiment)

- Multiplayer's existing DrawPrimitive interception can submit a mesh during the scene. The first palette matrix at D3D9 vertex shader constants c44–c46 matches the first three columns of a world-space skinning matrix in Harry's current m_pose, transposed into three float4 registers. The test compares the rotation (tolerance 0.001) and translation (0.01) against each of the 76 bones. It checks stream zero stride 48 or 64 and skips viewports narrower than 640 to avoid small passes such as shadows. These are heuristics, not an actor ID. A stale constant, a different render target or two matching poses could fool the test.
- A rest-space vertex attached to bone i goes straight through m_pose[i] as a row vector with w = 1. No second root transform or inverse bind is needed. CharacterDraw.cpp (formerly tests/test_model.cpp) uses the view and projection the game drew that piece with, from its vertex shader constants (below, "The camera a piece is drawn with"; until 2026-12-22 it used the inverse camera matrix and name-tag projection captured in Render.cpp, which can be another camera). It submits colored triangles with DrawPrimitiveUP, identity world transform, depth testing and writes enabled, then restores the D3D state block. No game pose pointer survives the draw. After a successful submission it skips matching chunks for the rest of that Present frame.
- Verified on the retail PC install. First a head-only draw (480 triangles) followed a roll but hair showed through. The full Scout OBJ (1,920 triangles, 17 distinct bones) replaced Harry visually in the opening arena, the test map and Native Village after loading. The nearby loopback puppet still appeared as Harry. Original hand effects and the game's shadow remain. Sampled screenshots only. Wall occlusion, reflection passes, identical poses, arbitrary outfits, other graphics backends, real online players and custom shadows remain unverified.

### Textures and blended joints (Debug Scout)

The same world-space matrices work for linear blend skinning. For each corner, transform the same rest point by each influencing m_pose matrix, then sum the resulting XYZ positions weighted by normalized weights. No extra root or bind multiplication. Scout uses continuous strips with two adjacent bones across the elbows and knees. The loader accepts four influences but three and four were not tried.

The Debug renderer supplies XYZ, diffuse color and one UV pair. It binds a managed 512 by 512 A8R8G8B8 texture through the original stage-zero setter so the Retro palette hook does not record a temporary binding. D3D9 modulates the sampled color with the triangle lighting. The state block restores the game state. No additional game addresses. Verified in the opening arena and movement and item test level on retail PC. Captured the original pose changes in four directions and a jump. Single-level texture filtering can shimmer on narrow trim. The later offline Blender round trip matched the original geometry, UVs and weights at five decimal places. Orbit, a second mesh fitted in Blender, also worked in Debug. No custom shadow, online test or other backend verified.

### Local character picker

The same draw checks, D3D9 state and 76-bone pose above are used for the local SKN1 picker in Debug and Release. No new game addresses. Changing the selection drops the previous texture and corner count before loading the next file. A failed load lets the original draw run. The Debug menu test checked Off, Orbit, Scout, a truncated SKN1 and Off in one session. The first version changed only the local body. See below for the later puppet support.

Release repro.sh showed Orbit standing and running in the opening arena with hand effects. One solo run with Orbit hit a null read at 0x006D03DF in the game during the opening sequence. The same inputs succeeded with the picker off and then with Orbit again. Cause unknown.

Follow-up (2026-12-21, retail PC). The return address 0x00679A5F follows a call to 0x006D0350. That routine checks a pointer at 0x0093BD70 + 0x18 * index, calls vtable offset 0x48, then reloads the pointer. At 0x006D03DF it reads the vtable through that reloaded pointer before calling offset 0x08. The null read was here. The earlier check does not protect this second read.

Seen again (2026-12-23, retail PC, Release), 12 s after leaving a custom level for the opening arena, with an echoed player. This stack is the game's sound thread: its loop at 0x006944C0 runs the sound update (0x00694480, then 0x00679390), which lets go of each sound that has ended (0x006799A0, then 0x006D0350). So the pointer was cleared between that routine's two reads, most likely by another thread stopping the same sound. (stack and code read; the other thread not seen) Nothing of the mod's is in the stack.

This looks like DirectSound buffer cleanup. At 0x006CFFDB the game passes the slot as the output of a call through the object at 0x009216B0 (vtable offset 0x0C). The call signatures and slots match IDirectSound::CreateSoundBuffer, IDirectSoundBuffer::Stop and IUnknown::Release in the Win32 SDK. Multiplayer's skin renderer does not use this table. We don't know what cleared the pointer or whether timing contributed. No game patch.

The same opening sequence failed here once each with Orbit (three solo attempts), with skins off (two attempts) and with Multiplayer.asi completely unloaded (three attempts). The last case matched the original stack entries 0x00679A5F, 0x006FD640, 0x00678D1C and 0x00473F88. The controls still used the Release loader, WindowedMode and a background input helper, with CheatLab disabled. This establishes that the fault can occur without Multiplayer. It does not establish a cause or a crash rate for unmodified retail.

Six further Release runs reached gameplay with seven simulated peers. In the opening arena at 1280 x 1024, three 20-second Present samples with regular outfits averaged 60.6, 60.4 and 60.3 FPS. The corresponding Orbit samples averaged 60.8, 58.6 and 60.3 FPS. Frames at the 95th percentile took 20.4 to 20.6 ms across all six runs. A test helper counted eight successful 6,640-triangle DrawPrimitiveUP calls on 909 of 1,206 sampled frames in the last Orbit run. The peers replayed the client's pose at staggered positions over loopback. These timings cover one machine and one arena. They don't measure CPU headroom, eight independent clients or live transfers.

### Custom skins at a load zone

The load event announces the destination while the departing Harry still runs and
draws. ForgetPuppets clears the local snapshot too, before Harry's next tick.
During this interval the draw hook uses the current frame's renderer view
(g_rendFrame) to keep matching the live local pose. It excludes remote actors.
The body buffer table follows g_tickLevel (the world still visible), so the
outgoing buffers are forgotten on arrival instead of at the start of the fade.

Debug PTLE_MP_ZONETEST uses ScheduleWorldLoad (0x5EBA90 on 0x917028) only to set
up the start. Gizmod's find_previous_area_memory() can return null in the opening
arena. In Plane Cockpit the test sets the previous area to Plane Cockpit before
loading Crash Site to start by the cave. Both measured crossings use movement.
With a 1,206-triangle skin, the local draw succeeded on 28/28 world frames
leaving Crash Site and 26/26 leaving Plane Cockpit (previously 0/28 and 0/29).
Screenshots sampled both fades. No remote player in this test.

### Custom characters on remote puppets

A live Evil Harry puppet also matches the c44-c46 and stream stride checks above. Use the puppet's current 76 world-space pose matrices from its animation controller, after playback and the puppet offset. Do not apply the network position a second time. CharacterDraw.cpp compares the draw against Harry and each puppet outside limbo. If multiple actors match, keep the original draw. Each actor has its own texture, rest vertices and last drawn frame. No new game addresses or offsets.

### Stale body pieces and per-piece vertex buffers (2026-12-20)

- Note on the c44-c46 test above : it isn't enough on its own. Some body pieces are drawn with a palette a tick or two older than the actor's current m_pose (first matrix 0.002 to 0.02 units and about 0.01 in rotation terms off, measured in all 19 water levels standing still; up to 3.5 units while moving, see below), so they fail the exact test and the stock body (hair, backpack) was drawn over the custom character in some frames. Seen on our Harry and on puppets, mostly in levels with water; a puppet's stale pieces can be further off (its own clip runs underneath the copied pose). Measured with the water survey : hundreds of pieces per 3 seconds per level.
- Each outfit is drawn as about 70 vertex buffers, one per piece (stride 48 with one shader, 64 with another), each drawn with DrawPrimitive and offset 0. The game's skin vertex shaders are shared by all actors.
- How the mod uses it : CharacterDraw.cpp remembers, per level (keyed by the level CRC : Harry's m_world pointer changes within a level), the vertex buffers of pieces that matched exactly. A draw from one of those buffers that doesn't match exactly goes to the actor with a bone within 6 units of its first palette matrix (the nearest one; 0.6 units until 2026-12-22, too little for a moving Harry). With that, 24 consecutive frames in each water level showed no stock pieces on either character.
- How far behind, moving (2026-12-22, a Debug test running in the arena and through the Great Tree's opening, with the skin on) : of the pieces more than 0.6 units off, most match Harry's pose of the frame before exactly (0.000 in position and rotation), so the game drew them before the pose moved on. Some match none of the last six frames' poses. The distance is from the piece to the nearest bone of the pose now : usually 0.6 to 1.3 units, up to 3.48. With the limit at 0.6, 104 pieces of Retro Harry and 351 of the normal outfit were drawn over the skin in one run of the Great Tree; at 3, 2 to 4 pieces; at 6, none in three runs. How many varies from run to run.
- The Retro palette (Outfits.cpp, `BONE_NEAR` 0.5 units) looks for the drawn bone the same way, so it has the same limit. Not changed or tested here.
- The water reflection (512x512) and shadow (64x64) passes have viewports narrower than 640 and are left alone : the stock Harry is still what the reflection shows. In the six levels tests/water-levels.md lists as "one draw a frame, to the reflection", a puppet with a custom character was matched only on the screen (0 draws to another target), so that earlier reading was probably the 64x64 shadow pass.
- Tested : Debug water survey (PTLE_MP_SURVEY=3 with PTLE_MP_MODELTEST on Harry and the puppet, standing still), the full suite and full1/full2 with Scout. Not tested : moving or swimming characters in water, 8 players, two players overlapping (the nearest bone wins), Release in a water level.

### The camera a piece is drawn with (2026-12-22)

- The game's skin vertex shaders get these constants (read before Harry's draws, PC, Debug) : c24-c27 the projection, **c32-c35 view times projection**, c36-c39 a view matrix, c40-c43 the object's matrix (close to identity for Harry), c44 on the bone palette. Each register holds one column of the row-vector matrix, as the palette does, so `m[r][c]` is register `32 + c`, component `r`.
- The camera captured from the look-at builder (`g_cameraWorld` in Render.cpp) isn't always the one the game draws with. It was another one in 57 of 480 frames of aiming, and in 140 of 1140 frames from the Great Tree's loading through its opening cutscene (matrix entries up to 155 off). The renderer's own camera (`g_rendCam`) was off in 7 to 12 of those Great Tree frames, at camera cuts. The constants belong to the draw itself.
- How the mod uses it : CharacterDraw.cpp reads c32-c35 at the piece it replaces and draws the skin with that as the fixed-function projection, world and view identity. Before, a skin was drawn from the wrong camera while aiming or in a cutscene : sunk in the ground, or a blob in front of the camera.
- Tested : Debug `PTLE_MP_SKINVIEWTEST=1` (`TESTS=skinview`) on our Harry, normal and Retro outfit : running, aiming TNT, and the Great Tree's opening. It fails with the old camera and with the old 0.6 limit. Not tested : aiming the slingshot, other cutscenes, another player's skin with its player beside us in a cutscene. Name tags still use the captured camera.

Two Debug clients on a local relay with the puppets offset three units apart showed Orbit and Scout in both directions, including when both wore Orbit. A renamed copy matched. A one-pixel texture difference under the same name, a missing file and switching Off each showed the ordinary outfit on the receiving side. Checked both games' screenshots. Identical overlapping poses, reflection passes, eight-player rooms and play over the internet remain unverified.

Release with local relay echo loaded Orbit for both slots. The movement capture showed separate poses during a jump. The echo follows the same path, so the bodies often overlap. This check does not establish draw ownership for exactly identical matrices.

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
- **Puppet collision** (retail PC, Abandoned Cavern, two-player Debug hit test). Evil Harry P's vtable slots `+0x44` (segment, `0x41C480`) and `+0x48` (swept sphere, `0x41C560`) both check `m_enableCollision` at `+0x4C4`. The target sphere has radius `float +0x1AC` (3.24 here). Its center is the translation at `+0x360` plus that radius times the vector returned by slot `+0x138` (`0x47AF50` returns the pointer at `+0x6F0`, here (0, 0, 1)). The intersection helpers are cdecl `0x64BE70(start, end, center, radius, result)` and `0x64C320(start, end, sweepRadius, center, radius, result)`. On success the caller stores the instance at `result +0x28`. (read, values logged in game)
- **Movement and attacks can be separated.** The first stack argument to both slots is a filter pointer. Harry's body and ground checks passed `&harry->m_collisionFilter` (Harry +0x230). Strikecharge used a separate stack filter and a radius 2 sweep (`0x4B9399` calls `0x6298C0`, then `0x62AE00` calls slot `+0x48` at `0x62AF02`). The hit reached OnHit at `0x4B9534`. Returning false for both slots on the puppet made the attack miss. Returning false only for Harry's movement filter let the attack land and the prop respawn as a hunter. (verified with PTLE_MP_HITTEST, fragile crate)
- The sweep checks the candidate's bounds at `+0x3C` before calling the slot (`0x62AEC9`). Larger disguises need to pass that earlier check too. (read)
- **The disguise copy can answer the query.** EIStaticModel's slots (`0x620240`, `0x620330`) check for collision data at `+0x15C` and use the copy's transforms at `+0xC0` and `+0x100`. In the same test, passing the attack sweep to the placed fragile crate copy at `0x620330` returned true. Replacing the result instance at `+0x28` with the puppet sent the hit to its OnHit and both games registered the catch. This only verifies the crate. A missing collision resource returns false, so check for it before choosing a fallback. (read, sweep verified)
- **Updating the bounds.** EICharacter's UpdateBounds (`0x610040`) builds a box around the sphere and calls `0x613B80(instance, &box)` (thiscall). With a world it calls `0x627800` to update the spatial index. Writing the six floats alone skips that step. The Debug hit pair placed a double-size crate, used `0x613B80` and swept across it 8 units above its base with the level's `0x6298C0` and Harry's attack filter (`0x4B98B0`). The sweep returned the puppet above the top of its normal sphere. (read, verified)
- **How the mod uses this** (`gamemodes/PropHunt/Collision.cpp`). Both slots are hooked. A disguised prop answers with its placed copy: `0x620330` / `0x620240` when the copy has collision data at `+0x15C`, otherwise a box (the copy's `m_bounds`, lined up with the world's axes, widened by the sweep radius). Plants marked `pass` in `disguises.txt` always use the box, and return false when the filter is `&harry->m_collisionFilter`, so Harry walks through them while attacks (their own filter, from `0x4B98B0`) still hit. A swing that starts inside a plant's box hits at fraction 0, with the normal of the nearest face; inside a solid prop's box it doesn't, so Harry can move back out. Which disguise models have no collision data isn't listed yet. (verified with PTLE_MP_HITTEST, Abandoned Cavern: the fragile crate at scale 2 hit above Harry's sphere, at 0.25 missed, and set to pass let Harry through, took sweeps, segments and a swing from inside. The pass setting was only tried on the crate: no real plant has been tested yet.)
- **Standing on a character pushes Harry off.** A character's ground query result is kept at `+0x1C0` (instance at `+0x1E8`, normal at `+0x1DC`); its stand check, vtable `+0x130` (`0x610D00` for Harry), only compares the normal with a threshold. Then Harry's `0x4AFEB0`: on the ground with a ground instance (`+0x118`, `+0x1E8`), or touching one (`+0x1284`, `+0x12B0`), it casts the instance (`0x6F3930`, type at `0x90D36C`); a character whose vtable `+0x2C4` returns 0 (Evil Harry P's `0x411890` always does; Harry's returns a pointer from `+0x93C`) pushes Harry horizontally away from its position (`+0x88`). So a disguised prop's puppet, reported as the hit instance, slid Harry off its top. The mod reports the placed copy for Harry's movement filter instead (attacks still get the puppet). (read; playtest video 2026-12-18, Flooded Courtyard)
- **Ledge grabs.** Harry's ledge check is `0x4B7D10` (thiscall, one float added to its 8-unit height, `ret 4`; returns true and sets him up to hang). It's called from the jumping (`0x4D17F1`), falling (`0x4CFF0C`) and double jump (`0x4D0819`) states (state table `0x8EAB38`, 48 bytes an entry, name at `+4`; 21 = hanging, 13 = climbing, which follows by itself). Its direction is row 1 of the matrix at Harry `+0x840` (his heading, which `Teleport` `0x4B55F0` sets; his drawn `m_transformMatrix` faces the other way). In order : (1) a segment down from 8 to 2 units above him, 3.5 ahead, must hit a top (normal z above 0.86); the result's `+0x2C` must not have flag `0x40000000` at `+8` and, if it's an `EIGameInstance`, its vtable `+0xE0` must return true (EIStaticModel's `0x5438B0` does; Evil Harry P's `0x411890` doesn't); (2) a segment towards him must hit the wall; (3) a sweep with his radius x 1.1 must miss (room above); (4) a segment with the filter at Harry `+0x1940` must hit; (5) two sweeps and two segments with that filter must miss. The first three use his movement filter (`+0x230`). At the end, an `EIGamePlatform` or `EIHavokPlatform` ledge is attached to, an `EIHavokRigidBody` refused. (read; verified with the Multiplayer hit pair below)
- **Filters choose what the level asks.** The world's queries (`0x6291A0` segment, `0x6298C0` sweep) walk the spatial tree with `0x694980(node, box, mask)`, the mask being the filter's first dword : a node is a candidate only if its own mask (`*node +0x1C`) shares a bit. `0x62A700` also skips an instance with `+0x2C & 0x80` or the one at filter `+0xC` (the asker). The ledge filter (`+0x1940`) leaves characters out, so a prop's puppet was never asked for step (4) and hunters couldn't grab a prop's edge (testers, 2026-12-20). Steps (1) and (2) did reach it, and the type checks passed with the placed copy as the instance. (read; verified : without the fix no ledge-filter query reached the puppet and Harry jumped and fell back)
- **How the mod uses this** (`Collision.cpp`, "Ledges") : the five ledge-filter call sites (`0x4B85DF`, `0x4B8C06`, `0x4B8C98` segments, `0x4B8A7C`, `0x4B8BA8` sweeps) call the level's query, then ask each disguised prop as Harry's movement does, and keep the nearer hit. So plants marked `pass` can't be grabbed, and Harry holds the copy. (verified : PTLE_MP_HITTEST, Abandoned Cavern, the fragile crate at 1.5 times its size, 9.9 high : the hunter jumps from 1.5 units away, hangs after 0.17 s, climbs and stands on its top; it fails with the hooks off. Not tried : a prop that moves or unlocks while he hangs, plants, other models, a prop on a slope, Release in game.)
- **Visibility.** Before drawing, the level asks each instance's vtable `+0x30` (`IsVisible(camera, flags)`, loop at `0x6284BD`, camera at renderer `+0x41C`) and calls Render (`+0x34`) only if it returns non-zero. EICharacter's is `0x60FA10` : a sphere at `+0x11C` (center, radius at `+0xC`) through `0x637550`. Evil Harry P's `0x4160F0` returns `0x15` if `+0x65D` is set, else that test, and keeps the answer at `+0x2F8`. EIStaticModel's `0x620050` tests its box (`+0x3C`) through `0x6378A0`. A big disguise drawn from a puppet's or Harry's render vanished once the Harry-sized sphere left the screen; the mod's hooks on both `+0x30` slots test the disguise copy's box. (read; playtest video)
- Segment and sphere results have the fraction along the segment at +0, center at +4, contact at +0x10 and normal at +0x1C (three floats each). A sphere sweep subtracts radius times normal from the center to find the contact point. The sphere helper clears +0x28 and +0x2C, stores -1 at +0x30 and clears the byte at +0x34. (read at `0x64C1EA`, `0x64C34F`)
- Forcing Harry into a sling state (20), pickspin (93) or backflipstart (133) with SetState crashes at `0x6180BA` (null read, from `0x4735D7`): those states need their item or move set up first. dubjumpstrike (90) can't be entered from the ground. (verified, same test)
- **Real key presses** (the default keyboard controls : numpad 1 item out/away, 2 jump, 3 run, 4 attack, 8 crouch; the arrows are the right stick, Up fires or throws), the solid puppet 3 units away, every item in hand in turn. Hits on the puppet: attack with pickaxes/TNT/nothing = strikecharge (39) `0x4`; with the sling = slingpunch (141) `0x4`; with the shield = shieldstrike (102) `0x200`; a sling rock (Up, from aiming state 19) `0x1`, its source a type with no registered name; a thrown TNT (Up, toss state 124) `0x400`, source `EIProjectile`, its thrower (`+0x250`) `EIHarry`; the lit torch's fire, about 60 hits a second whatever Harry does, `0x800`. Not triggered by holding keys: the pickaxe spin (Down held stays in pickspinintro 94) and the super sling (Up held fires a plain rock): their input or unlock is something else. (verified, same test)
- `GizmodWorld::spawnProjectile` creates and throws a projectile but never adds it to the world: those shot at the puppet hit nothing and their position read as garbage, though TNT still hurt Harry. Real shots (above) hit. (verified, same test)
- **Harry's states** (table at `0x8EAB38`, 146 entries, `+4` name): attacks are 17 slingsuper, 19 slingaim, 20 slingstrike, 39/40 strikecharge, 41-44 strikespin intro/loop/outro/end, 47 strikerisingkick, 48 strikedown, 49 strikejump, 50 strikecrouch, 90 dubjumpstrike, 93-95 pickspin, 102 shieldstrike, 141 slingpunch; 55 dying, 144 deathfall. (read)
- **Hiding Harry**: clearing his `EInstance` visible flag (`m_flags & 1`) hides his body, shadow and held item; the camera still follows him. Setting it again brings him back. (verified, screenshots)
- **Level objects**: `ERLevel::m_entitiesByID` holds the placed objects. Jungle Trail: 450 entities, 325 of them `EIStaticModel`-derived (233 EIPlant, 35 EIHavokBreakable, EIEffector, and types with no registered name), 22 distinct models (`m_modelCRC`); sizes from the model's bounds (`ERModel::m_bounds`): plants 6-19 units, a stone pillar (model `0x62270AD3`) 7.9. Spinja Lair holds only 21 entities and no models. (verified)
- Moving one of a level's own static models (its `m_worldTransform` translation and its `EInstance::m_bounds` shifted the same) draws it at the new place at once. (verified, screenshot : the pillar beside Harry)
- A new `EIStaticModel` from the type's factory, given another object's model CRC, resource, transforms and bounds, then `AddToWorld` (`0x626670`), `ERLevel_SetupEntity` (`0x6268D0`) and `Init`, keeps its resource but is **never drawn**, whether added with the level object's flags (into the spatial tree at level `+0x30`, `0x6B5670`, by its bounds at that moment) or with `0x400` and without `0x40` (the update list at level `+0x5BC`). Level objects have `+0x10` = 1, a pointer at `+0x14` and at `+0x34`; the copy gets none of them. `EInstance::m_frameCount` is no draw counter (the level's pillar, drawn, reads 0). (verified)
- **Drawing a copy by hand works**: the static model's Render (`0x620070`, thiscall (context, flags)) draws from a per-instance array of render items at `+0x158`, one 0x38-byte item per item of each of the model's parts (parts at `ERModel +0x14`, count `+0x18`, 16 bytes each, item count at `+4`), which the level's loading makes; the copy has none, so Render writes through null (`0x620181`). Given the original's `+0x140`..`+0x1DF` and an array of its own (the original's copied), it draws where its `m_worldTransform` says when Render is called from Evil Harry's render hook (vtable `0x875240 +0x34`, chained), moved every tick. (verified, screenshot : the pillar beside a hidden Harry)
- Render items hold per-draw fields (`+0x0C` flags, `+0x18` from vtable `+0x114`, `+0x1C` the lighting block, `+0x20` the light count) and are queued with `0x628640(world [inst+0xC], inst, item)`. (read)
- **Lighting a moving copy** : copying the render fields also copies the original object's light sample point (three floats at `EIStaticModel +0x148`) and its lighting at `+0x160`. When queuing a lit model (render flag 4, flag 8 clear, byte `+0x140` set), `0x620070` copies 0x70 bytes of lighting into the frame's storage and queues the pointer and count 3. Refresh it *before* Render. The mod sets the point to the centre of the copy's current world bounds after placement and calls `0x620020` (static model vtable `+0x54`, thiscall, no arguments) for both Harry and puppets, including locked props. It calls `0x639820` (this = lighting block, arguments instance, point, false), which asks the instance's `+0x50` slot (`0x614590`) for light at that point, writing the block and two more words at block +0x70. No world registration needed. The Debug disguise check samples separately into scratch space and compares the colour and direction triples. In Abandoned Cavern both fragile crates kept the same point near (170, 140, 130) before the fix, even though they were near (324, 269, 122) and (330, 269, 122). Both failed the check before and passed after. Other levels, moving light sources and very large models spanning several lights still need a visual playtest.
- **A copy needs no place in the level**: an `EIStaticModel` from the type's factory, never added to the world (no `AddToWorld`, `SetupEntity` or `Init`), given a level object's `+0x140`..`+0x1DF`, its own render items, its model CRC, resource and flags (with the visible flag), and `EInstance::m_world` set to the level (Render queues its items there), draws wherever its `m_worldTransform` says when Render is called by hand. One copy per player, reused across levels and models (only its fields and render items change); the level never frees it. Abandoned Cavern: every model the level draws itself (21 of 26) draws this way, from a few units (a treasure idol) to 290 (cave walls); the 5 it doesn't (no render items) can't. (verified: Multiplayer disguise test and survey, PTLE_MP_DISGUISETEST=1/2, prop-hunt branch)
- **Hits on a solid puppet in play**: a hunter's charged attack (numpad 4, state 39, flag `0x4`) hit a prop's solid puppet (disguised as a crate, about 10 wide) standing 6.1 units ahead; the same attack started with the two 0.17 apart (Harry inside the puppet) never reached its OnHit. (verified: Multiplayer hit test, PTLE_MP_HITTEST=1/2, two games, Abandoned Cavern) Note : this was the game's own sphere test. Since the mod answers the query itself (above), a swing from inside still misses a solid prop but hits a `pass` one.
- **Harry's skeleton**: bone 2 is `Bip01 Pelvis` (`CharacterBoneInfo::m_name`, 3ds Max biped names). Its joint where a pose puts it: its rest `m_translation` times the bone's pose matrix. Standing it stays within about 1 unit of where it rests on Harry's transform; a standing jump carries it about 1 unit back, a landing about 1.1 for a moment. (verified: Multiplayer disguise test, prop-hunt branch)
- **Skipping Harry's tick** (`EIHarry` tick, not called from the mod's tick hook) freezes him wherever he is: mid-jump he stays in the air (no fall over 1.5 s), his pose doesn't change, and once the tick runs again he falls and lands as usual. But the camera no longer turns (L2 / R2) : Harry's tick starts by reading his controls, `0x4B0950` (vtable `+0x2BC`; both sticks and the buttons into `+0xB7C`, last tick's copy at `+0xC24`), then `0x4B11A0` (vtable `+0x280` via `0x4B11C0`) copies them to `+0x34C` .. `+0x36F` (last tick's at `+0x370`), which other code reads (the camera code at `0x42D48A` reads its player's `+0x368`). Calling just those two keeps the camera turning while the rest stays frozen. (verified: same test, Spinja Lair, numpad 7 / L2 held : 0 degrees with the tick skipped, about 108 with the two calls, 109 free; prop hunt's lock)
- **Turning and moving a locked prop** (`gamemodes/PropHunt/Placement.cpp`, applied in `Disguises.cpp`). Harry's transform is never touched : the disguise copy's `m_worldTransform` is turned about the vertical and moved (up to 2 units along the ground, 6 up or down) from the player's transform before its bounds and inverse are worked out, so drawing, visibility, lighting, hits, standing and ledge grabs all use the same placement. Which way it faces is `atan2( m[0][1], m[0][0] )` of the transform (`m_transformMatrix`), the same for Harry and for a puppet. "Forward" on the screen is the camera matrix's first row (its right) turned 90 degrees : `(-y, x)`; Shift + W moves the prop the way W walks Harry. Nothing stops a move (since 2026-12-21, on purpose) : a prop can go into the ground or through a wall. Before that the level's segment query (`0x6291A0`, Harry's movement filter) between Harry and the new place, 2 units up, kept it on his side of a wall. (verified : Multiplayer disguise test, and the hit test's two games with the crate turned (the right arrow held 0.9 s) moved 0.6 and lowered 0.3 : same yaw and offset on both, then the ledge grab, climb and attack. Only in Abandoned Cavern, crate and stone well. Not tried : plants, slopes, vines, a hunter standing on a prop that turns.)
- **Its keys** : `KEY_BINDINGS` (`0x940FC0`) 0 to 3 are the left stick (up, down, left, right : W, S, A, D by default), 14 and 15 the camera's (L2, R2). While a prop is locked the arrows are kept from the game, unless both camera keys are held (then they look around).
- **On the network** : PACKET_INFO's prop flags have `0x02` (turned), and the packet may end with `PLC1`, u16 yaw (65536 a turn), i16 x, y and z (4096 a unit), after the skin block. Builds from before it read the tag as a skin they don't know, or stop after the skin's share byte. (read, not tried with an older build) It's sent every 100 ms while it changes, then 3 more times : with 5% of packets lost, a tap's last one went missing and the puppet stayed a degree off until the next second's packet.
- **After a teleport** (`0x4B55F0`), Harry's `m_transformMatrix` follows on his next tick, which also pushes him 1.2 to 3.3 units away from a wall. (verified, same test)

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
- A rest-space vertex attached to bone i goes straight through m_pose[i] as a row vector with w = 1. No second root transform or inverse bind is needed. CharacterDraw.cpp (formerly tests/test_model.cpp) uses the inverse camera matrix and name-tag projection captured in Render.cpp. It submits colored triangles with DrawPrimitiveUP, identity world transform, depth testing and writes enabled, then restores the D3D state block. No game pose pointer survives the draw. After a successful submission it skips matching chunks for the rest of that Present frame.
- Verified on the retail PC install. First a head-only draw (480 triangles) followed a roll but hair showed through. The full Scout OBJ (1,920 triangles, 17 distinct bones) replaced Harry visually in the opening arena, the test map and Native Village after loading. The nearby loopback puppet still appeared as Harry. Original hand effects and the game's shadow remain. Sampled screenshots only. Wall occlusion, reflection passes, identical poses, arbitrary outfits, other graphics backends, real online players and custom shadows remain unverified.

### Textures and blended joints (Debug Scout)

The same world-space matrices work for linear blend skinning. For each corner, transform the same rest point by each influencing m_pose matrix, then sum the resulting XYZ positions weighted by normalized weights. No extra root or bind multiplication. Scout uses continuous strips with two adjacent bones across the elbows and knees. The loader accepts four influences but three and four were not tried.

The Debug renderer supplies XYZ, diffuse color and one UV pair. It binds a managed 512 by 512 A8R8G8B8 texture through the original stage-zero setter so the Retro palette hook does not record a temporary binding. D3D9 modulates the sampled color with the triangle lighting. The state block restores the game state. No additional game addresses. Verified in the opening arena and movement and item test level on retail PC. Captured the original pose changes in four directions and a jump. Single-level texture filtering can shimmer on narrow trim. The later offline Blender round trip matched the original geometry, UVs and weights at five decimal places. Orbit, a second mesh fitted in Blender, also worked in Debug. No custom shadow, online test or other backend verified.

### Local character picker

The same draw checks, D3D9 state and 76-bone pose above are used for the local SKN1 picker in Debug and Release. No new game addresses. Changing the selection drops the previous texture and corner count before loading the next file. A failed load lets the original draw run. The Debug menu test checked Off, Orbit, Scout, a truncated SKN1 and Off in one session. The first version changed only the local body. See below for the later puppet support.

**With prop hunt's disguises** : a disguise is drawn instead of the body's render, so the palette match never runs for it and the custom skin isn't drawn. A crate drawn beside a player with a skin keeps its own model. The skin is back once the prop is found. (verified : the hit test's two games, each with a skin, in Abandoned Cavern; only tried with the crate.)

Release repro.sh showed Orbit standing and running in the opening arena with hand effects. One solo run with Orbit hit a null read at 0x006D03DF in the game during the opening sequence. The same inputs succeeded with the picker off and then with Orbit again. Cause unknown.

Follow-up (2026-12-21, retail PC). The return address 0x00679A5F follows a call to 0x006D0350. That routine checks a pointer at 0x0093BD70 + 0x18 * index, calls vtable offset 0x48, then reloads the pointer. At 0x006D03DF it reads the vtable through that reloaded pointer before calling offset 0x08. The null read was here. The earlier check does not protect this second read.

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

- Note on the c44-c46 test above : it isn't enough on its own. Some body pieces are drawn with a palette a tick or two older than the actor's current m_pose (first matrix 0.002 to 0.02 units and about 0.01 in rotation terms off, measured in all 19 water levels), so they fail the exact test and the stock body (hair, backpack) was drawn over the custom character in some frames. Seen on our Harry and on puppets, mostly in levels with water; a puppet's stale pieces can be further off (its own clip runs underneath the copied pose). Measured with the water survey : hundreds of pieces per 3 seconds per level.
- Each outfit is drawn as about 70 vertex buffers, one per piece (stride 48 with one shader, 64 with another), each drawn with DrawPrimitive and offset 0. The game's skin vertex shaders are shared by all actors.
- How the mod uses it : CharacterDraw.cpp remembers, per level (keyed by the level CRC : Harry's m_world pointer changes within a level), the vertex buffers of pieces that matched exactly. A draw from one of those buffers that doesn't match exactly goes to the actor with a bone within 0.6 units of its first palette matrix (the nearest one). With that, 24 consecutive frames in each water level showed no stock pieces on either character.
- The water reflection (512x512) and shadow (64x64) passes have viewports narrower than 640 and are left alone : the stock Harry is still what the reflection shows. In the six levels tests/water-levels.md lists as "one draw a frame, to the reflection", a puppet with a custom character was matched only on the screen (0 draws to another target), so that earlier reading was probably the 64x64 shadow pass.
- Tested : Debug water survey (PTLE_MP_SURVEY=3 with PTLE_MP_MODELTEST on Harry and the puppet, standing still), the full suite and full1/full2 with Scout. Not tested : moving or swimming characters in water, 8 players, two players overlapping (the nearest bone wins), Release in a water level.

Two Debug clients on a local relay with the puppets offset three units apart showed Orbit and Scout in both directions, including when both wore Orbit. A renamed copy matched. A one-pixel texture difference under the same name, a missing file and switching Off each showed the ordinary outfit on the receiving side. Checked both games' screenshots. Identical overlapping poses, reflection passes, eight-player rooms and play over the internet remain unverified.

Release with local relay echo loaded Orbit for both slots. The movement capture showed separate poses during a jump. The echo follows the same path, so the bodies often overlap. This check does not establish draw ownership for exactly identical matrices.

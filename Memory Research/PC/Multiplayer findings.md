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

## Characters, skeletons and poses

- `CharacterBoneInfo` (in `ERCharacter::m_boneList`):
  - `m_translation` / `m_rotation` are the bone's rest pose in **model space** (heights climb from the pelvis to the head end).
  - `unknown2` is the rest rotation as a matrix; `unknown3` is its inverse.
  - With Hamilton quaternions (x, y, z, w), `unknown2` = R(q)^T: the engine uses row vectors, and translation goes in row 3.
  (verified on Bittenbinder's and Harry's skeletons)
- The Transform buffer `0x917940` (48 bytes a bone: quaternion, position, pad, scale, pad), which `EAnimController::ComputeModelPose` (`0x61B860`, vtable slot `0x8A5888`) works from, holds each bone's offset **from its rest pose**, not from its parent. Identity means "at rest": Harry's untouched end bones are always identity there. (verified)
- Render chain:
  1. `EIHarry` render (vtable +0x34 = `0x4B42E0`) calls the character render `0x60FA40`.
  2. That calls `ComputeFinalPose` (`0x61A970`), then the skinned draw `0x61E150` (anim controller, the model at `+0x1B4`).
  3. The skinned draw passes the anim controller's `+0x4` and `[anim+0x18]+0x18` to the model's draw `0x622630`.
  (read)
- Both the body and Harry's shadow read the pose array **after** the render call returns (deferred).
  - The shadow uses Harry's own skeleton or mesh whatever model is set: keeping another character's skeleton on all frame didn't change it.
  - Putting Harry's own pose back after the render fixed the shadow but broke the body.
  (verified)

## Mod loader 0.4.0

- Loads `mods\*.dll`. 0.3.0 loaded `*.asi`. (read)

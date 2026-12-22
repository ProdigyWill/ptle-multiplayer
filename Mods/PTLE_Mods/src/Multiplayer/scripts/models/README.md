# Offline model fitting bench

From this folder, run the following with Python 3.10 and a retail PC install. Keep the generated HTML local because it embeds joint positions from your copy.

```powershell
python -I preview.py 'C:\Program Files (x86)\Aspyr\PITFALL The Lost Expedition\Game\data\characte.arc' "$HOME\Documents\Model fitting bench.html"
```

Open the generated file in a browser. Drag Scout to rotate, show joints and move the stride slider. Save the sample OBJ as a starting point. The template preview.html requires the build step.

Use Z up, facing negative Y. Export in Harry's rest space. Split the mesh into rigid OBJ groups such as `g Bip01 Head` or `g Bip01_L_Forearm`. See the Harry listing in Memory Research/PC/Skeletons for names. A new object resets the group. Plain faces without a group stay fixed. Use convex polygons with 3–64 vertices, at most 30,000 faces and 4 MB. For flat color use a six-digit material name like `usemtl FFAA33`. MTL files, textures and weights are ignored.

This checks fit and pivot placement. The stride is illustrative. It does not load animations, write game files or make an outfit available in Multiplayer.

## Character files

The mod reads SKN1 files from `config\Multiplayer\Characters`
for the Appearance > Custom skins page. A file contains the mesh and texture. OBJ, GLB and Blender
are only needed when creating a new skin. For local tests use the instructions below.

## In-game OBJ experiment (Debug autotests only)

The separate in-game loader reads a narrower OBJ subset than the fitting bench. Use the sample's exact group names and spacing. Only comments, blank lines, v, g, usemtl and f are supported. Use positive position indices without slashes, convex faces, one bone per group, positions within ±12 per axis and six-digit hex material names. Limits are 10,000 positions, 10,000 triangles after triangulation and 1,023 bytes per line including the newline. Use a trusted local file.

Set PTLE_MP_ZONETEST=1 with PTLE_MP_MODELTEST pointing to a fitted .skin file in the Debug autotest runner to walk from Crash Site to Plane Cockpit and back. The test counts local skin draws on world frames during both fades and samples screenshots.

Set PTLE_MP_MODELTEST to the absolute Windows path of Scout.obj in the background test runner's environment. Run the full1 and full2 Debug autotests. No model is selected by default. Check the logs for 1,920 triangles and inspect the screenshots. The test results cover gameplay and items, so a pass alone cannot confirm the mesh appeared.

The first matching body draw submits the whole replacement using the current pose. Matching is a heuristic. A different camera, identical poses, other outfits or stale shader constants may produce missing or extra geometry. The original shadow stays. This OBJ path has no textures or blended weights. Use the baked format below for those. The direct OBJ path stays Debug-only.

## Textured Scout and blended joints

Run from this folder with Python 3.10, Pillow and the retail PC archive. These scripts generate local files. Keep the GLB local as it includes the game's joint positions.

```powershell
$archive = 'C:\Program Files (x86)\Aspyr\PITFALL The Lost Expedition\Game\data\characte.arc'
python -B scout.py $archive Scout.skin
python -B scout_glb.py $archive Scout.glb
python -B bake_glb.py $archive Scout.glb FromGLB.skin
Get-FileHash Scout.skin,FromGLB.skin
```

The first command also writes Scout.png. The two skin files should be byte-identical. Set PTLE_MP_MODELTEST to the absolute Windows path of either skin file for the same background tests. Look for 3,880 triangles, a 512 by 512 atlas and 2,688 blended triangle corners. PTLE_MP_MODELFILM=1 requests short sequences during full1's four walking directions and first jump. The captures use a fixed crop for the 1280 by 1024 test window and target 24 samples per second. Slow frames may reduce the actual sample count.

The GLB is an editing reference. Its 76 joints have translation-only frames at the rest pivots. The game supplies the live transforms and animation. The exported rig is Y up and retains game units. Keep the mesh in the same rest space, apply transforms before export and preserve joint names. The converter reads positions directly. It ignores node transforms and inverse bind matrices and cannot retarget an arbitrary skeleton.

Use trusted local GLBs with one skinned node, one indexed triangle primitive, float positions and UV0 in [0,1], up to four normalized influences, one opaque base-color PNG embedded at 512 by 512, and no morphs or compression. Bake colors into the image. No external resources are loaded. Scout uses two influences at each elbow and knee. Other parts are rigid. Lighting uses face normals.

SKN1 is an experiment-specific binary. The four-byte magic and a little-endian uint32 corner count precede up to 30,000 unindexed triangle corners. Each record contains five float32 values (XYZ, UV), four unsigned byte bone indices and four float32 weights. The final 512 by 512 BGRA8 texture is stored top row first. The renderer loads the selected file on demand and releases its texture on a change.

To test the F1 picker, set PTLE_MP_CHARACTERDIR to an absolute folder containing
Orbit.skin (6,640 triangles), Scout.skin (3,880 triangles) and Truncated.skin (only
the SKN1 header declaring three corners). Run the menu test with PTLE_MP_MODELTEST
unset. It cycles from Off through both models and the broken file back to Off.
Without a fixture folder the tests ignore player skins.

## Two-player checks

Run `TESTS=" " PAIRS="PTLE_MP_CHARACTERTEST=1|PTLE_MP_CHARACTERTEST=2"`
with the same PTLE_MP_CHARACTERDIR. Give it two subfolders named `1` and `2`.
To create those fixtures once in a fresh copy of the menu test folder, run
this Python snippet there.

```python
from pathlib import Path

for side, names in enumerate([("Orbit", "Explorer"), ("Robot", "Scout")], 1):
	folder = Path(str(side))
	folder.mkdir()
	for source, name in zip(["Orbit.skin", "Scout.skin"], names):
		(folder / (name + ".skin")).write_bytes(Path(source).read_bytes())
	data = bytearray(Path("Scout.skin").read_bytes())
	data[-4] = side
	(folder / "Extra.skin").write_bytes(data)

data = bytearray(Path("Orbit.skin").read_bytes())
data[-4] ^= 3
Path("1/OnlyHere.skin").write_bytes(data)
```

The check uses the same relay path as other pairs. Each game checks the local
triangle count and the other player's recent draws. Look at both logs and
screenshots for different models, both wearing Orbit, one Off, mismatched
files named Extra, a missing model and the switch back to matching files.
Use this branch's loopback relay. The pair also exercises sharing OnlyHere
(the Orbit variation) from Players, declining and reopening the risk notice,
checking that requests are blocked until acceptance, waiting for the separate
file confirmation, cancellation
and a successful retry after a truncated reply and a dropped chunk.
Both clients then download each other's Scout variant at the same time.
Test downloads go into run-<process id> in each library so a later run
still starts without those skins. The owner checks rejection of
a wrong digest, truncation and malformed records with matching digests.
The pair runner's own PASS only checks connectivity and playback.

## Fit an unrigged OBJ with Blender 5.3.1

Use a trusted local OBJ already shaped and posed to match Scout.glb. Keep the raw OBJ coordinates in game units with Z up, facing negative Y. The Blender import setting Y preserves these coordinates. Give the mesh UVs in [0,1] and one opaque 512 by 512 PNG. The importer replaces materials, combines objects and accepts up to 10,000 triangles. No bone groups are needed.

Run from this folder in PowerShell with the archive variable above. Supply a fresh output name. Run the script in a separate background Blender process because it resets the scene.

```powershell
$blender = 'C:\Program Files\Blender Foundation\Blender 5.3\blender.exe'
& $blender -b --factory-startup --disable-autoexec --python-exit-code 1 -P fit_obj.py -- Scout.glb Orbit.obj Orbit.png OrbitFit.glb
if ($LASTEXITCODE -eq 0) { python -B bake_glb.py $archive OrbitFit.glb OrbitFit.skin }
```

The example names refer to local files. Substitute your own mesh and texture. Blender interpolates weights from the nearest Scout face, keeps up to four influences per vertex and normalizes them. The GLB remains editable. Inspect it in Blender before baking, especially around shoulders, hands and close surfaces where the closest face can belong to another body part. Paint corrections on the imported armature and re-export as GLB with the same joint names. Keep the reference pose and apply object transforms. Check the baked skin in motion with the Debug tests above.

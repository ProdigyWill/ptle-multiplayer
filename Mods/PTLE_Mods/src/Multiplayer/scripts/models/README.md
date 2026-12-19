# Offline model fitting bench

From this folder, run the following with Python 3.10 and a retail PC install. Keep the generated HTML local because it embeds joint positions from your copy.

```powershell
python -I preview.py 'C:\Program Files (x86)\Aspyr\PITFALL The Lost Expedition\Game\data\characte.arc' "$HOME\Documents\Model fitting bench.html"
```

Open the generated file in a browser. Drag Scout to rotate, show joints and move the stride slider. Save the sample OBJ as a starting point. The template preview.html requires the build step.

Use Z up, facing negative Y. Export in Harry's rest space. Split the mesh into rigid OBJ groups such as `g Bip01 Head` or `g Bip01_L_Forearm`. See the Harry listing in Memory Research/PC/Skeletons for names. A new object resets the group. Plain faces without a group stay fixed. Use convex polygons with 3–64 vertices, at most 30,000 faces and 4 MB. For flat color use a six-digit material name like `usemtl FFAA33`. MTL files, textures and weights are ignored.

This checks fit and pivot placement. The stride is illustrative. It does not load animations, write game files or make an outfit available in Multiplayer.

## In-game experiment (Debug autotests only)

The separate in-game loader reads a narrower OBJ subset than the fitting bench. Use the sample's exact group names and spacing. Only comments, blank lines, v, g, usemtl and f are supported. Use positive position indices without slashes, convex faces, one bone per group, positions within ±12 per axis and six-digit hex material names. Limits are 10,000 positions, 10,000 triangles after triangulation and 1,023 bytes per line including the newline. Use a trusted local file.

Set PTLE_MP_MODELTEST to the absolute Windows path of Scout.obj in the background test runner's environment. Run the full1 and full2 Debug autotests. No model is selected by default. Check the logs for 1,920 triangles and inspect the screenshots. The test results cover gameplay and items, so a pass alone cannot confirm the mesh appeared.

The first matching body draw submits the whole replacement using the current pose. Matching is a heuristic. A different camera, identical poses, other outfits or stale shader constants may produce missing or extra geometry. The original shadow stays. This OBJ path has no textures or blended weights. Use the baked format below for those. Both paths are local Debug experiments.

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

SKN1 is an experiment-specific binary. The four-byte magic and a little-endian uint32 corner count precede up to 30,000 unindexed triangle corners. Each record contains five float32 values (XYZ, UV), four unsigned byte bone indices and four float32 weights. The final 512 by 512 BGRA8 texture is stored top row first. It is loaded once for a Debug test process.

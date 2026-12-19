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

The first matching body draw submits the whole replacement using the current pose. Matching is a heuristic. A different camera, identical poses, other outfits or stale shader constants may produce missing or extra geometry. The original shadow stays. There is no network setting, release loader, texture import or blended skinning.

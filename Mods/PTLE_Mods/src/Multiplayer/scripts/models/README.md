# Offline model fitting bench

From this folder, run the following with Python 3.10 and a retail PC install. Keep the generated HTML local because it embeds joint positions from your copy.

```powershell
python -I preview.py 'C:\Program Files (x86)\Aspyr\PITFALL The Lost Expedition\Game\data\characte.arc' "$HOME\Documents\Model fitting bench.html"
```

Open the generated file in a browser. Drag Scout to rotate, show joints and move the stride slider. Save the sample OBJ as a starting point. The template preview.html requires the build step.

Use Z up, facing negative Y. Export in Harry's rest space. Split the mesh into rigid OBJ groups such as `g Bip01 Head` or `g Bip01_L_Forearm`. See the Harry listing in Memory Research/PC/Skeletons for names. A new object resets the group. Plain faces without a group stay fixed. Use convex polygons with 3–64 vertices, at most 30,000 faces and 4 MB. For flat color use a six-digit material name like `usemtl FFAA33`. MTL files, textures and weights are ignored.

This checks fit and pivot placement. The stride is illustrative. It does not load animations, write game files or make an outfit available in Multiplayer.

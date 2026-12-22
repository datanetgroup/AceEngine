# Content Browser

Open a project from [Ace Hub](AceHub.md). Choose **Assets** at the bottom of the editor or press **Ctrl+B**. This tab manages files shared across the project. **Content** lists the current level's prefabs and the meshes available to the Details picker.

![The Assets tab showing a placed glTF model and the renamed texture it uses](Images/ContentBrowser.png)

Choose **Classes** to browse [visual classes](VisualClasses.md). Use **+ Class** to start with a box or **From actor** to copy a selected actor and its graph. **< Assets** returns to the mesh and texture browser. The mesh reference list includes class defaults as well as levels.

## Bring a model into a project

1. Choose **+ Folder**, enter a path such as `Props/Signs` and press **Enter**. Folder paths are relative to the selected folder. **All assets** returns to the root.
2. Drop a static `.gltf` or `.obj` from Explorer on the main editor window or choose **Import**. A batch can include up to 64 models, PNGs and TGAs. An invalid entry cancels the batch. glTF copies referenced base-color PNGs. For OBJ, import the images separately or in the same drop and [assign a texture](AssetEditors.md#assign-an-obj-texture) in **Inspect**.
3. Drag the model thumbnail into the viewport. **Surface** aligns it to a visible mesh. **Esc** cancels the preview. **+ Place mesh** uses the camera pivot on the ground. **Ctrl+Z** undoes a placement.
4. Save the level with **Ctrl+S**. To reuse an imported mesh on an existing actor, select the actor's mesh value in **Details**, choose a thumbnail and click **Use mesh**. The magnifier can take you back to **Assets**.

For a quick test, import `Engine/Content/Tests/Signal.gltf` from the engine directory. Click **Uses** to jump to the texture. Choose **Move / rename** and enter `Beacon.png` to move it to the root. **Reimport** lets you select `SignalAlternate.png`. The placed sign updates. Its mesh still points to the same texture ID. Click **Used by** to return to the model.

## Inspect a mesh or texture

Double-click a thumbnail or select an imported asset and choose **Inspect** beside its name. In the [mesh and texture editors](AssetEditors.md), orbit a mesh, view UVs, compare LODs, overlay a proxy or inspect individual color channels. Try the [masked arrow](AssetEditors.md#try-a-masked-arrow) included in the SDK. Click its linked image to open a second tab. **Ctrl+Tab** switches tabs, **Ctrl+Z** undoes an edit on the active tab and **Esc** returns to the browser. See [tab controls and history](AssetEditors.md#work-across-tabs).

## Find and organize

- Search by path, `type:mesh`, `type:texture` or `#1000001`. Combine words with spaces. A folder includes its descendants. Choose **Save search** and give the query a name. The search icon on the left recalls it across the project.
- **Collection** toggles the selected asset in a named collection. Choose the collection on the left to filter by membership. Removing the last member hides the collection.
- **+ Texture** creates a 16 × 16 solid PNG. Enter a name and a six-digit RGB color such as `Amber #FFB64E`. **Move / rename** takes a full path from the root, including the original extension. Create the destination folder first.
- Press **Enter** to apply a name or **Esc** to cancel. Library operations are saved immediately. The scene's undo history covers actor edits and placement.
- **Delete** checks models, the open document's undo history and saved scenes. A reference or an unreadable scene blocks removal. An unused asset requires **Confirm delete**. Removing an entry leaves the original source and stored revisions intact.

## Supported inputs and storage

- **glTF 2.0** expects one embedded binary buffer, indexed triangles, named materials and the supported metallic-roughness base color. Use external PNGs relative to the glTF folder, UV0 and default sampling. Give PNGs distinct names within the destination folder.
- **Wavefront OBJ** imports static Y-up polygons with 3–128 corners. It preserves the origin, triangulates simple faces and flips the V coordinate for top-left image sampling. It reads supplied normals or generates flat and smoothing-group normals. Units default to meters. An initial comment containing `uses centimeters as units` converts positions to meters. Check the dimensions in **Inspect**. The importer flattens groups and ignores external MTL paths.
- **PNG and TGA** use sRGB color and straight alpha. TGA supports true-color 24-bit and 32-bit files, including run-length encoding. The TGA descriptor must declare eight attribute bits for alpha.
- **Limits** are 64 MiB per source, 4096 × 4096 per image and 256 MiB per cooked package. The editor builds the whole project asset library for browsing. Import a small selection of the textures you need. FBX, binary GLB, external glTF geometry buffers, skinning, animation and other material maps are outside these importers.

Keep `Content/Assets/Library.aceassets` and `Content/Assets/Sources/` together in source control. The index stores stable IDs, logical paths, material mappings, preview links, folder names, collections and searches. Stored sources are immutable and addressed by their digest. Reimport a texture separately to change its pixels. Models retain links by glTF image URI or OBJ material name. The original source directory is unnecessary after import.

The editor derives thumbnails and packages from the project. If another editor changed the index, run **Reimport gallery** from **Ctrl+K** before retrying. Scene packaging includes the project's placed meshes and their textures. The game can load them without the source index or editor cache.

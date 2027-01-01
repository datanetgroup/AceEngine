# Content Browser

Open a project from [Ace Hub](AceHub.md). Choose **Assets** at the bottom of the editor or press **Ctrl+B**. This tab manages files shared across the project. **Content** lists the current level's prefabs and the meshes available to the Details picker.

![The Assets tab showing a placed glTF model and the renamed texture it uses](Images/ContentBrowser.png)

## Create a project asset

1. Choose **+ Folder**, enter `People` and press **Enter**. Right-click that folder or empty space in the grid. **+ Add** opens the same menu in the current folder. You can also right-click the **Content** shelf to switch to **Assets**.
2. Choose **Visual Class → Character**, type `Courier` and press **Enter**. Ace opens [Courier’s graph](VisualClasses.md#start-with-a-base-class) immediately. Compile, edit the class, save and return to the level. Drag its card into the viewport. Double-click the card to reopen its own editor.
3. Right-click the card to create a child, place an instance, rename it or check if it can be deleted. **Move / rename** takes a path from the Content root. Enter `People/Scout` to move an asset there, or just `Scout` to move it to the root. The destination folder must already exist.

Type to filter a menu, use the arrows and **Enter** to choose, or **Esc** to cancel. New class, data, AI and animation names accept 1–48 letters, digits, spaces, underscores or hyphens. **Courier** appears with its type on the card. The editor keeps storage extensions out of asset names and preserves the IDs when moving assets.

![Choosing a visual class base from the Content Browser](Images/ClassBases.png)

**Classes** still opens the dedicated [class list](VisualClasses.md). **+ Class** starts with a box. **From actor** copies a selected actor and its graph.

## Apply a Data Asset

Select a placed Courier in the level, then right-click in **Assets** and choose **Data Asset**. Name it `Fast`. Set the **Float** field `Move speed` to `7.5` and choose **Apply to selection**. Check **Details → Class variables** on the actor. During play its starter graph sets the movement component’s speed from this variable.

You can add Bool, Int, Float and Text fields. **Apply to selection** copies values into exposed variables with matching names and types. Each actor keeps its own copy. Changing the data later requires another apply. Use the reset control in Details to restore the class default. The Data Asset editor has its own undo history. Return to the level to undo the application as one edit.

![A Data Asset ready to copy a movement setting to a selected actor](Images/DataAsset.png)

## Give a character a State Tree

Select a placed Pawn or Character. Right-click a folder in **Assets** and choose **State Tree**. Give the tree a name and click **Assign to selection**. The editor creates a linked **Blackboard** and **Environment Query** in the same folder. **Esc** returns to the level. Save it, then use **F6** to watch the character find another pawn. Follow the [two-character walkthrough](CharacterAI.md) to edit the hierarchy, preview the query and inspect memory in play.

## Preview an Animation Graph

Right-click in **Assets**, choose **Animation Graph** and name it `Locomotion`. The initial states are Idle and Walk. Click **+ State** or right-click the canvas to add Run. Drag the output on Walk to Run, select Walk, and give the outgoing transition to Run a **Speed >=** threshold of `5`. Set preview speed to `6`, then choose **Reset**, **Step**, **Step**. The first matching transition runs on each step. Drag a state to move it, scroll to zoom and press **F** to frame the graph.

This editor previews transitions. Skeletal poses, clips and playback on a Character are planned for E14. Data and animation edits save after validation. **Ctrl+Z** and **Ctrl+Y** apply to the open asset. **Esc** returns to Assets.

![Idle, Walk and Run with the Walk transition selected](Images/AnimationGraph.png)

## Bring a model into a project

1. Choose **+ Folder**, enter a path such as `Props/Signs` and press **Enter**. Folder paths are relative to the selected folder. **All assets** returns to the root.
2. Drop a static `.gltf` or `.obj` from Explorer on the main editor window or choose **Import**. A batch can include up to 64 models, PNGs and TGAs. An invalid entry cancels the batch. glTF copies referenced base-color PNGs. For OBJ, import the images separately or in the same drop and [assign a texture](AssetEditors.md#assign-an-obj-texture) in **Inspect**.
3. Drag the model thumbnail into the viewport. **Surface** aligns it to a visible mesh. **Esc** cancels the preview. **+ Place mesh** uses the camera pivot on the ground. **Ctrl+Z** undoes a placement.
4. Save the level with **Ctrl+S**. To reuse an imported mesh on an existing actor, select the actor's mesh value in **Details**, choose a thumbnail and click **Use mesh**. The magnifier can take you back to **Assets**.

For a quick test, import `Engine/Content/Tests/Signal.gltf` from the engine directory. Click **Uses** to jump to the texture. Choose **Move / rename** and enter `Beacon` to move it to the root. **Reimport** lets you select `SignalAlternate.png`. The placed sign updates. Its mesh still points to the same texture ID. Click **Used by** to return to the model.

## Inspect a mesh or texture

Double-click a thumbnail or select an imported asset and choose **Inspect** beside its name. In the [mesh and texture editors](AssetEditors.md), orbit a mesh, view UVs, compare LODs, overlay a proxy or inspect individual color channels. Try the [masked arrow](AssetEditors.md#try-a-masked-arrow) included in the SDK. Click its linked image to open a second tab. **Ctrl+Tab** switches tabs, **Ctrl+Z** undoes an edit on the active tab and **Esc** returns to the browser. See [tab controls and history](AssetEditors.md#work-across-tabs).

## Find and organize

- Search by path, `type:mesh`, `type:texture`, `type:class`, `type:character`, `type:pawn`, `type:data`, `type:animation`, `type:blackboard`, `type:statetree`, `type:query` or `#1000001`. Combine words with spaces. A folder includes its descendants. Choose **Save search** and give the query a name. The search icon on the left recalls it across the project.
- **Collection** toggles the selected imported mesh or texture in a named collection. Choose the collection on the left to filter by membership. Removing the last member hides the collection.
- **+ Texture** creates a 16 × 16 solid PNG. Enter a name and a six-digit RGB color such as `Amber #FFB64E`. **Move / rename** preserves the source extension automatically. A mesh and texture may share a name such as `Arrow`. Their type labels distinguish them.
- Press **Enter** to apply a name or **Esc** to cancel. Library operations are saved immediately. The scene's undo history covers actor edits and placement.
- **Delete** checks models, the open document's undo history and saved scenes. A reference or an unreadable scene blocks removal. An unused asset requires **Confirm delete**. Removing an entry leaves the original source and stored revisions intact.

## Supported inputs and storage

- **glTF 2.0** expects one embedded binary buffer, indexed triangles, named materials and the supported metallic-roughness base color. Use external PNGs relative to the glTF folder, UV0 and default sampling. Give PNGs distinct names within the destination folder.
- **Wavefront OBJ** imports static Y-up polygons with 3–128 corners. It preserves the origin, triangulates simple faces and flips the V coordinate for top-left image sampling. It reads supplied normals or generates flat and smoothing-group normals. Units default to meters. An initial comment containing `uses centimeters as units` converts positions to meters. Check the dimensions in **Inspect**. The importer flattens groups and ignores external MTL paths.
- **PNG and TGA** use sRGB color and straight alpha. TGA supports true-color 24-bit and 32-bit files, including run-length encoding. The TGA descriptor must declare eight attribute bits for alpha.
- **Limits** are 64 MiB per source, 4096 × 4096 per image and 256 MiB per cooked package. The editor builds the whole project asset library for browsing. Import a small selection of the textures you need. FBX, binary GLB, external glTF geometry buffers, skinning, animation and other material maps are outside these importers.

Share `Content/Classes/Library.aceclasses` for classes and `Content/Assets/Definitions.aceassets` for data, animation and AI assets. Keep `Content/Assets/Library.aceassets` and `Content/Assets/Sources/` together in source control. The index stores stable IDs, logical paths, material mappings, preview links, folder names, collections and searches. Stored sources are immutable and addressed by their digest. Reimport a texture separately to change its pixels. Models retain links by glTF image URI or OBJ material name. The original source directory is unnecessary after import.

The editor derives thumbnails and packages from the project. If another editor changed the index, run **Reimport gallery** from **Ctrl+K** before retrying. Scene packaging includes the project's placed meshes and their textures. The game can load them without the source index or editor cache.

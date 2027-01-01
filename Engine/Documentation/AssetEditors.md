# Static mesh and texture editors

[Content Browser](ContentBrowser.md) · [Editor workspace](EditorWorkspace.md) · [Visual classes](VisualClasses.md)

Stop play and press **Ctrl+B** to open the Content Browser. Double-click an imported mesh or texture, or select it and choose **Inspect**. Click the texture name under a mesh's material slot to open the image beside that mesh. **Esc** or **Ctrl+B** returns to the browser and keeps the tabs available.

## Work across tabs

| Action | Result |
|---|---|
| Click a tab, **Ctrl+Tab** or **Ctrl+Shift+Tab** | Switch between open assets. Each tab remembers its camera, comparison view, filters and display settings. |
| **Ctrl+Z**, **Ctrl+Y** or **Ctrl+Shift+Z** | Undo or redo a texture assignment, mask, LOD, collision link or source reimport on this tab. The level and other tabs have separate histories. |
| **Validate** | Check this asset, its sources and linked meshes and textures. |
| **Save** or **Ctrl+S** | Validate the asset and save the project library. Edits also save as soon as you apply them. |
| **×** or **Ctrl+W** | Close the tab and forget its preview settings and edit history. Closing the last tab returns to the browser. |

Each open tab keeps up to 32 edits. Undo preserves the current asset name and collections. Deleting an unused asset removes any saved undo or redo steps that would bring back a broken link. **Reimport gallery** reloads the whole index and closes all tabs. Use the tab's **Reimport** button to replace one source and keep its history.

## Make a two-slot material

1. Import `Engine/Content/Tests/Medallion.obj`, then double-click **Medallion**. Select the **Inset** slot and choose **Open material graph**. Choose **+ New master graph**, enter `Enamel` and press **Enter**.
2. Select the **Tint** node. In **Details**, set **Master value** to `#209C96`. The preview shows the teal inset. The parameter name exposes the value for individual slots. Clear the name to make a constant private after resetting its overrides.
3. Switch to **Rim** using the slot arrows. Choose **Assign or create…** and select **Enamel**. Select the tint node and set **Rim override** to `#E9A33D`. Select **Metallic** and set its Rim override to `0.8`. Switch back to Inset to check its original values. **Reset** on an override restores the shared value.
4. Right-click the canvas and search for **Saturate**. Drag the Roughness node's output to that node's input, then drag its output to **Surface → Roughness**. Click the **Base tint** input to break its connection. The output shows the error and the preview keeps the last valid result. Repair it by connecting the tint again or press **Ctrl+Z**.
5. Choose **Save material** or press **Ctrl+S** to validate and publish the mesh's graphs and bindings together. Use **< Mesh** or **Esc** to return to the mesh inspector. Press **Esc** again to return to Assets. Place the medallion and save the level.

![One material graph gives the medallion a teal inset and a gold rim](Images/MaterialGraph.png)

**Editing.** Drag nodes to move them, drag the background to pan, scroll to zoom and press **F** to fit. Click a pin to remove its wires. Color pins are violet and scalar pins are blue. Operations accept typed inputs and reject cycles. Select **Surface** to inspect compiled values. **Isolate slot** hides other parts in the preview.

**Scope.** A master belongs to one mesh. Changes to a shared value propagate to slots without an override. The imported texture stays on the slot. The master controls opaque, masked or translucent shading. Masked graphs accept a cutoff from 1 to 255. **Assign or create… → Use imported surface** detaches a slot and removes its overrides. You can remove a master after detaching all its slots.

**History.** The material editor keeps invalid work in a draft. Exit with unsaved edits to save, discard or cancel. Undo inside the graph steps through draft edits. After saving and returning to the mesh, one mesh-tab undo restores the entire prior recipe. Only validated surface values and the selected shader variant go into the game.

### Recover from a shader error

If a surface shader fails, the preview keeps the last working image. The error bar names the slot, the **Surface** output, the shading mode and the compiler diagnostic. Select the indicated slot to see the red output. **Save material** stays disabled while any assigned slot fails, even when **Isolate slot** hides that part of the mesh.

Press **Ctrl+Z** to undo the shading change, or choose a working mode. Check the preview and save. If the error reports a missing built-in entry point such as `PSMasked`, keep the full message and verify the SDK. Reconnecting graph wires cannot repair a missing shader.

![The editor retains a teal inset after the test build fails to compile the masked shader. The Surface output is red and Save material is disabled.](Images/ShaderRecovery.png)

## Try a masked arrow

1. Open a Blank 3D project from [Ace Hub](AceHub.md). Drop `Arrow.obj` and `Arrow.tga` together from the SDK's `Engine/Content/Tests` folder. You can also use **Import** once per file.
2. Double-click **Arrow.obj** and choose **Front**. Check **XYZ size** for 2 × 1 × 0 meters. Five triangles form the arrow. The orange pivot sits at the center of the bottom edge of its bounding box.
3. Under **Default**, choose **Arrow.tga**. Click **Mask off** to turn the mask on. A round opening appears near the tail. **UV 0** shows how the triangles line up with the image.
4. Return to **Assets** and drag the mesh into a viewport. Save the level. Use **Move / rename** on the texture and give it a name ending in `.tga`. Inspect the arrow again. The same image should still be attached.
5. For a reusable actor, choose **Classes → From actor** with the arrow selected in the level. A [class](VisualClasses.md) can share the imported mesh across maps.

![Front view of the masked arrow and its assigned TGA](Images/MeshInspector.png)

## Check a mesh

Drag the preview to orbit, scroll to zoom, press **F** to frame the mesh or choose **Front** for an orthographic view. Compare **Lit**, **Unlit**, **Wireframe** and **Normals**. **Bounds** draws a box around each part. **Pivot** shows the asset origin and its local axes. **Pivot to min** measures the signed XYZ offset from the origin to the lowest corner of the bounding box.

**Vertices** counts stored geometry once. **Triangles** counts all parts, including repeated uses of a shared geometry. For a multi-material model, use the arrows beside **Material slot** and toggle **Isolate** to see a single surface. The **UV 0** square spans the 0–1 range. The image is stretched to that square, and coordinates outside it remain visible.

![Arrow triangles drawn over the selected texture in UV space](Images/UVInspector.png)

### Assign an OBJ texture

An OBJ uses the names in its `usemtl` statements. Faces without one use **Default**. Import a PNG or TGA, then select the slot and filter the project texture list. Clicking an image saves the link immediately. **Mask on** discards fragments whose alpha is below 128 of 255. **Clear texture** returns the slot to opaque white.

If a vendor supplies a separate material list, check the exact prefab, mesh and slot. The same mesh may have different color variants. A list of names cannot identify which faces belong to each material on an OBJ without face assignments. Use an export with the required slots for those models. Ace ignores external `.mtl` paths and leaves unassigned slots white. A textured slot needs UVs on every face.

For glTF, the source supplies the surface and base-color image URI. Click the linked image in the mesh tab or select **Uses** in the browser to inspect or reimport it.

### Compare LODs and collision proxies

Import the companion meshes with the same scale, axis orientation and pivot as the base mesh. Inspect the base and open **LODs**. Pick a mesh to append the next level. Switch between LOD 0 and the linked levels with the arrow buttons. The camera stays fixed, and the panel reports the triangle count relative to the base.

Choose **Collision** to assign a separate proxy. Compare its green wire overlay with the base or show the proxy alone. Proxies above 100,000 triangles use the isolated view. **Remove link** keeps the original asset.

These comparison links are editor metadata. A level placement renders the full mesh. Linking a proxy does not create a physics body. A mesh referenced only for comparison stays out of the game package.

## Check a texture

Select a PNG or TGA and choose **Inspect**. Drag to pan, scroll to zoom and press **F** to fit. Move over a pixel to read its coordinates and RGBA bytes at the selected preview level. **RGBA** uses a checkerboard behind transparency. **RGB** reveals the color under transparent texels. **R**, **G**, **B** and **A** show individual channels as grayscale.

![Texture preview with an alpha opening, a texel readout and comparison controls](Images/TextureInspector.png)

The **Preview only** controls are local comparisons. They never alter source files, import settings or shipped pixels.

| Control | What to look for |
|---|---|
| Mip − / + | Follow a detail down to one texel. Smaller levels use alpha-weighted color in linear space. |
| Bilinear / Nearest | Check smoothed edges against individual texels. |
| sRGB / Linear values | Compare encoded RGB bytes with their linear intensities. Alpha stays linear. |
| Uncompressed / BC1 preview | Inspect a 4 × 4 block palette with one-bit transparency. The size is for the selected level alone. |

The runtime currently uses the original uncompressed RGBA8 level with straight alpha, bilinear filtering and repeat addressing.

## Reimport and share

Choose **Reimport** and select a replacement with the same extension. OBJ slots keep their IDs by name. A replacement that removes a bound slot or its UVs fails and leaves the previous mesh active. Clear that binding first if the removal was intentional. Reimport a texture separately to change its pixels. Mesh links, collections, class references, preview links and placements use stable project IDs.

Share `Content/Assets/Library.aceassets` and `Content/Assets/Sources` together. A material graph requires **AceContent 3**. OBJ, TGA or comparison links without graphs use **AceContent 2**. The editor also reads version 1. Keep a project backup before saving new features with an older editor still in use.

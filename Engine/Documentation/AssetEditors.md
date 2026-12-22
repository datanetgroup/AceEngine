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

Share `Content/Assets/Library.aceassets` and `Content/Assets/Sources` together. Libraries using OBJ, TGA or comparison links write **AceContent 2**. This editor also reads version 1. Keep a project backup before saving new features with an older editor still in use.

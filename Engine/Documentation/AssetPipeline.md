# Import and cook static assets

For editor imports, see the [Content Browser](ContentBrowser.md) and [mesh and texture editors](AssetEditors.md). The catalog below remains useful for built-in fixtures, automated builds and plugin resources.

[Roadmap](Roadmap.md#m5--establish-the-shared-content-pipeline) · [Original fixtures](../Content/Tests/README.md) · [Viewport](Viewport.md) · [AceBuild](AceBuild.md)

```powershell
cmake --preset workshop-debug
cmake --build --preset workshop-debug
$bin = '.\Engine\Binaries\Windows\workshop-debug'
$pack = 'Engine/Saved/Gallery.acepack'
& "$bin\AceCook.exe" Engine/Content/Tests/Gallery.acecatalog --out $pack --cache Engine/DerivedDataCache/Fixtures
& "$bin\AceCook.exe" --inspect $pack
& "$bin\AceLauncher.exe" --check-gallery $pack
& "$bin\AceLauncher.exe" --gallery $pack
```

![Cooked meter cube, instanced character and cutout rendered by Ace](Images/Gallery.png)

Use the [viewport controls](Viewport.md#controls) to inspect the gallery. Select the visor and drag the red handle. The whole figure moves around its ground-level pivot. The glyph on the right has an opening that passes light and pick rays. Append `--capture Engine/Saved/Gallery.bmp` to save a still to a fresh path. `--check-gallery` verifies this specific test scene.

## Source and runtime data

[AceCook](../Source/Programs/AceCook/Private/Main.cpp) is a Windows command-line program. It calls [AssetTools](../Source/Developer/AssetTools/Public/AssetTools/Cook.h), the shared offline import API. [Assets](../Source/Runtime/Assets/Public/Assets/Package.h) reads the runtime data. The game has no dependency on the glTF parser, WIC image converter, cache or editor. Build only the importer with `AceBuild build --project Workshop --target AceCook`.

[Gallery.acecatalog](../Content/Tests/Gallery.acecatalog) is schema 1 JSON. Use positive numeric IDs in the unsigned 32-bit range. File locations are relative to the catalog. Moving a source means updating its `source` field while retaining its ID.

| Record | Fields |
|---|---|
| Model | Stable `id`, `kind` set to `model`, `source`, positive uniform `scale`, `slots` mapping material names to stable slot IDs, optional `textures` mapping glTF image URIs or OBJ slot names to texture IDs |
| Texture | Stable `id`, `kind` set to `texture`, `source` and `encoding` set to `srgb` |
| Placement | Stable `id`, `model` ID and optional `position` in meters, `rotation` in radians and `scale` as XYZ arrays. Optional `footprintCm` gives explicit gameplay width and depth |

A material rename needs an updated slot mapping. Missing mappings, missing sources and stale dependencies fail the cook. Distinct asset and placement namespaces let multiple placements use one model. Submeshes keep their node, shared geometry index and material slot. Navigation never derives a footprint from a visual mesh.

An OBJ recipe can also supply `cutoffs` by slot for alpha testing. Omit a cutoff for opaque rendering. Values 1–255 require a linked image. This example uses the [arrow fixtures](../Content/Tests/README.md) beside the catalog.

```json
{
  "schema": 1,
  "assets": [
    {"id": 51, "kind": "model", "source": "Arrow.obj", "scale": 1,
     "slots": {"Default": 9}, "textures": {"Default": 52}, "cutoffs": {"Default": 128}},
    {"id": 52, "kind": "texture", "source": "Arrow.tga", "encoding": "srgb"}
  ],
  "placements": [{"id": 7, "model": 51}]
}
```

`AceCook --inspect` reports triangle counts, material slots, texture IDs, alpha cutoffs and image dimensions. A masked arrow produces five triangles, a cutoff of 128 and a 128 × 64 texture.

## Supported inputs

- Static Wavefront OBJ accepts XYZ positions, UV coordinates, normals, positive or relative face indices and simple polygons with 3–128 corners. It triangulates concave faces in a dominant-axis projection. The importer keeps the origin and axis directions, expects Y up and flips V. Coordinates default to meters. An initial comment containing `uses centimeters as units` applies a factor of 0.01 before the catalog scale. Missing normals use the face normal or the area-weighted smoothing group. Faces without `usemtl` use `Default`. The importer never follows `mtllib` paths.
- True-color TGA accepts raw or RLE BGR24 and BGRA32, any origin corner, and eight declared attribute bits for straight alpha. A zero attribute count produces opaque pixels. Palette images are unsupported.
- Static glTF 2.0 JSON with one embedded base64 octet-stream buffer. The selected scene can contain a hierarchy, TRS with unit quaternions, or affine matrices. Each primitive uses indexed triangles, float positions, unit normals and optional float UV0. Indices may be unsigned 8, 16 or 32 bit. Geometry sharing uses the accessor tuple.
- Named materials with a linear base-color factor and optional mapped PNG. The importer converts linear tints to sRGB bytes. WIC decodes straight alpha and sRGB color bytes. The preview shades in display space. UVs use a repeating, linear sampler with a top-left origin. OPAQUE and MASK are supported. Alpha cutoff is quantized upward to a byte. The color pass, shadow pass and pick test use that threshold.
- No GLB, external geometry buffers, sparse accessors, custom samplers, skinning, animation, blended transparency or full PBR shading in this pass. Keep interchange files within 64 MiB, textures within 4096² and packages within 256 MiB. The commercial pack validation milestone remains separate. These checks use only original fixtures.

## Reimport and diagnostics

The cooker walks placed models and their declared dependencies. A SHA-256 cache key includes input bytes, stable IDs, slot and texture mappings, scale or color interpretation, dependency keys, converter revision, target platform and runtime schema. A filename change alone keeps the key. An unused recipe need not have an available file. A checksum guards each cached record. Damage triggers reimport. The output is replaced through a sibling staging file only after validation. An identical package keeps its timestamp.

`.acepack` starts with `ACEA`, a little-endian schema and a record kind. It contains model, texture and placement arrays, followed by a 64-bit checksum. Cache records use different kinds for a single model or texture. There are no source paths, tool settings or native container layouts in the runtime package. Checksums detect accidental corruption. The importer is intended for trusted project inputs.

| Test | Rebuilt IDs |
|---|---|
| First import | 501 cube, 502 character, 504 image, 503 signal |
| Repeat, or rename the character source and update its recipe | None |
| Replace Signal.png with the alternate palette | 504 and 503 |
| Double cube scale | 501. Placement 1001 remains 100 × 100 cm |
| Damage the cached cube | 501 |
| Remove Signal.png | Cook fails with 503, Signal.gltf, 504 and the missing filename. The prior package remains readable |

`AssetTools.Import`, `Assets.Package` and `AceCook.Gallery` exercise these cases, archive compatibility and source-free loading. A separate Release build with tests disabled used a clean source copy containing Workshop and no RTS plugin. The gallery passed with both the fixture tree and cache renamed out of service. Debug and that Release build produced the same SHA-256 package digest, `576F7C254918339722FCD243117269D9DC3A09F24AE737BAA21A46A9F1378F07`. The gallery still uses normal project startup and configuration. Standalone distribution is a later milestone.

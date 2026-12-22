# Synty pack inventories

[Roadmap](Roadmap.md) · [Architecture](Architecture.md)

## POLYGON Military · source files v5

The local source delivery was inspected read-only on 2026-12-21. It contains separate model exports and images. No pack content was imported into a project, template, test or SDK.

| Folder or file | Observed contents |
|---|---|
| `Obj` and `Fbx` | 1,887 OBJ and 1,888 FBX files share 1,886 filename stems. The remaining OBJ is an empty locator. Choose one export per object. |
| `Chr` and `Chr/Unreal_Characters` | 33 FBX files per folder with matching names. Rig layouts, animation clips and compatibility are unverified. |
| `Textures` | 88 PNGs and six uncompressed 32-bit TGAs. The largest PNGs are 4096 × 4096. |
| `MaterialList_PolygonMilitary.txt` | 1,532 prefab names, 3,657 mesh entries and 3,710 slot assignments. All 32 distinct named image references match a texture stem. Custom shader and absent albedo notes need separate handling. |

All OBJ headers declare centimeters. The files have no `mtllib` or `usemtl` records. Of 800,423 faces, 587,789 are quads and 7,840 have five to twelve corners. Five files include faces without UVs. For a future private project, start with one static mesh and its texture in the [asset editors](AssetEditors.md). Verify orientation, pivot, dimensions and UVs. Confirm the prefab context before assigning a texture. A text list alone cannot reconstruct hierarchy transforms or face-to-slot assignments. Treat FBX and character rigs as separate import work.

## M0.5 · POLYGON Office

**Candidate for M5** — POLYGON Office has modular architecture, repeatable props and characters in one pack. The local Unreal 5.3 v1.10.0 project lacks standalone model and texture sources. Use the original Ace fixtures for engine tests. Keep this pack separate for the game content pipeline.

## Local inspection

Counted filenames under the pack's `Content/` directory on 2026-12-13. It contains 1,107 `.uasset` files, two `.umap` levels and two splash PNGs. The counts below refer to Unreal files by folder and naming convention. Mesh contents, material assignments, rig compatibility and bone counts remain unverified. No licensed files were copied.

| Folder under `Content/PolygonOffice/` | Findings |
|---|---|
| `Meshes/Buildings`, `Meshes/Props`, `Meshes/Generic` | 160 building pieces, 687 prop files and 19 generic assets. Counts include variants and component parts. |
| `Meshes/Characters` | 18 skeletal meshes, six static meshes, one skeleton and one physics asset. |
| `Meshes/CharactersUE4` | 18 alternate skeletal meshes and 18 physics assets. Avoid double-counting the characters. |
| `Meshes/Rigged` | 27 prop meshes with 27 skeletons and 27 physics assets. |
| `Textures`, `Materials` | 20 texture assets including palette variants, emissive, alpha and screen textures. 28 material-related files. |
| `Blueprints`, `Maps` | 19 Blueprints, Demo and Overview maps and one built-data file. |
| `EpicContent` | 28 files, including nine mannequin animation-related assets. Exclude these from Ace imports pending separate rights and compatibility checks. |

The [Synty product listing](https://syntystore.com/products/polygon-office-pack) advertises 18 characters, FBX and OBJ source formats and no bundled character animations. No FBX, OBJ, glTF or GLB files were found in this copy. The two splash images do not supply the model textures.

## Permitted uses and next steps

The [Synty one-time purchase licence dated 9 July 2026](https://syntystore.com/pages/one-time-purchase-licence) permits adapting assets for covered games and distributing them as part of those games across game engines. It restricts content for game-creation software, source sharing outside the licensed team and redistribution for reuse. The local files do not establish the acquisition channel, applicable terms or seat entitlement.

1. Check the actual purchase terms before M5 import. Keep pack files out of the engine, templates and shared tests. Resolve any uncertainty about editor or tool distribution with the licensor before bundling assets.
2. Obtain authorized source models and matching texture files for the private game project. Try the equivalents of `SM_Prop_Bucket_01`, `SM_Bld_Door_01`, `SM_Prop_Plant_01` and `SK_Chr_Business_Female_01`. Verify whether the plant actually exercises alpha masking.
3. Check one FBX rig and separately licensed idle and walk clips before M6. Use the [M5 checks](Roadmap.md) for scale, pivots, colors and stable reimport.

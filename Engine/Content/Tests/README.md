# Import fixtures

These original glTF 2.0 fixtures use meters, Y up, indexed triangles and flat normals. The cube and character each embed one shared box geometry. [Cook and inspect the gallery](../../Documentation/AssetPipeline.md) using [Gallery.acecatalog](Gallery.acecatalog).

| Scene | Expected result |
|---|---|
| [MeterCube](MeterCube.gltf) | Neutral gray cube with a center pivot. Its bounds extend from −0.5 to +0.5 m on each axis. Expect 24 vertices and 12 triangles. |
| [BlockCharacter](BlockCharacter.gltf) | A static figure with its root at ground level, 1.80 m tall and 0.82 m wide. The amber visor points toward −Z. Seven boxes use three materials and produce 84 triangles after instancing. |
| [Signal](Signal.gltf) | A two-triangle 1.2 m square with a bottom pivot. The [original image](Signal.png) has a gold tip, a transparent opening and a teal stem. [Alternate colors](SignalAlternate.png) exercise reimport. |

Use the cube to check scale, face winding and normals. Use the character to check hierarchy, nonuniform scaling, shared mesh instances and material assignments. Use Signal to check UVs, sRGB, the alpha cutoff, picking and shadows.

## Static source fixtures

Drop [Arrow.obj](Arrow.obj) and [Arrow.tga](Arrow.tga) into the [Content Browser](../../Documentation/AssetEditors.md#try-a-masked-arrow). The original OBJ declares centimeters and contains one concave seven-corner face. Expect five triangles and a width of 2 m. The 128 × 64 TGA stores BGRA pixels starting at the bottom left. Assign it to **Default** and turn on the alpha mask. The point should be gold and the tail should have a round opening.

# Import fixtures

These two original, self-contained glTF 2.0 scenes work without a Synty pack. Both use meters, Y up, indexed triangles and flat normals. Each file embeds a single box geometry shared by all its meshes.

| Scene | Expected result |
|---|---|
| [MeterCube](MeterCube.gltf) | Neutral gray cube with a center pivot. Its bounds extend from −0.5 to +0.5 m on each axis. Expect 24 vertices and 12 triangles. |
| [BlockCharacter](BlockCharacter.gltf) | A static figure with its root at ground level, 1.80 m tall and 0.82 m wide. The amber visor points toward −Z. Seven boxes use three materials and produce 84 triangles after instancing. |

Use the cube to check scale, face winding and normals. Use the character to check hierarchy, nonuniform scaling, shared mesh instances and material assignments. Neither scene requires textures, a skeleton or animation clips.

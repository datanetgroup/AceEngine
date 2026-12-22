# Inspect a scene in 3D

[Roadmap](Roadmap.md#engine-milestones) · [Workshop](Projects.md) · [Worlds](Worlds.md) · [SandboxRTS](SandboxRTS.md)

```powershell
cmake --preset workshop-debug
cmake --build --preset workshop-debug
$workshop = '.\Engine\Binaries\Windows\workshop-debug\AceLauncher.exe'
& $workshop --viewport
```

![Workshop seen through Ace's perspective camera](Images/Viewport.png)

Click the orange spool on the workbench. Press **F** to frame it. **Tab** opens a second view from above. Drag the red arrow in either window to move the spool along X. The other view follows the same part. Press **P** in the main window to see the selected part alone. With nothing selected this opens the orange spool. Each window has its own camera, selection, bookmarks and display options.

The regular [game](Projects.md#run-workshop) animates the doors. The inspection mode starts with a snapshot of the room and operates on its individual render parts. Changes last until the window closes. Level transactions and saving belong to the editor. To start with both doors open, add `--set DoorOpen=1` before `--viewport`.

## Controls

| Input | Result |
|---|---|
| Right drag | Turn in place around the camera's eye |
| Alt + right drag | Orbit the pivot. Use F first to frame a selection |
| Hold WASD or the arrow keys | Move across the ground relative to the camera heading. In orthographic views, pan along the screen axes |
| Hold Q / E | Lower or raise the perspective camera vertically |
| Hold right and use W / S, A / D, Q / E | Fly along the perspective camera's forward, right and up directions |
| Hold Shift while moving | Travel four times faster |
| Middle drag, wheel | Pan, zoom |
| F | Frame the selection, or all parts if empty |
| 1 / 2 | Perspective / orthographic, retaining size at the pivot plane |
| 3 / 4 / 5 | Front / right / top. Hold Shift for the opposite side |
| Ctrl + 0 or Ctrl + 6 through 9 | Save the current camera. Press the digit alone to recall |
| Click, drag a rectangle | Pick the closest surface, or select projected bounds intersecting the rectangle, including obscured parts |
| Hold Ctrl while selecting | Toggle the hits in the existing selection |
| Tap W / E / R | Select move / rotate / scale. Drag an arrow, ring or box handle |
| L / N | Toggle local axes / snapping. Steps are 0.25 m, 15° and 10% |
| G / B | Toggle ground grid with XYZ axes / bounds |
| V / U / H | Toggle wireframe / unlit / directional shadows |
| Tab / P in the main window | Toggle a second scene view / isolated part |
| Esc | Cancel the current gesture or close the focused window |

Map movement scales with zoom. At the default speed a second of travel covers half the height of the view at the pivot. Right-button flight uses the configured speed in meters per second. A single **W** or **E** press shorter than 150 ms selects the tool on release. The arrow keys move immediately.

Mouse-up commits a drag. Losing focus, losing capture mid-drag or minimizing cancels the gesture and restores the original affine transform. Windows events are queued by window, so polling one window preserves its siblings' pending input.

## Coordinate and rendering contracts

- The world is right-handed. +X is right, +Y is up, and the zero-angle camera faces −Z. Positions and dimensions use meters. The boundary to simulation multiplies X and Z in centimeters by 0.01 for display. Camera and gizmo edits never modify a simulation snapshot.
- `View::Look` holds the eye fixed while yaw and tilt change. The pivot follows the new direction at the same distance. `View::Orbit` holds the pivot fixed and moves the eye around it. Both use the same sensitivity and vertical inversion settings. Flight follows the new orientation in the same frame.
- Local basis columns map to parent space. Apply a parent transform on the left. The renderer packs three affine rows per instance and uses inverse-transpose normals. A local handle follows the corresponding transformed basis. A world handle follows a cardinal axis.
- The four clip rows multiply a world point with homogeneous w = 1. Divide by clip w for normalized device coordinates. Direct3D depth runs from 0 to 1. Projection and rays use physical client pixels from the top left. Logical input uses `View::Physical` once. Perspective rays diverge from the eye. Orthographic rays start at an offset on the eye plane. A zero width or height suspends a view.
- `Renderer` extracts instances, computes a six-plane frustum, tests transformed bounds and groups visible items by mesh and texture. The directional light uses one 1024² shadow map and a nine-tap depth comparison. Filtering accounts for the receiving surface's slope. Only visible instances cast shadows in this first pass. Unlit and wireframe modes skip the pass.
- `RHI::Device` instances constructed from a common source share the D3D11 device and immediate context. Submit sequentially on the window thread. Each target has its own depth, selection, shadow and timing resources. Mesh and texture handles can outlive a view. An unrelated device rejects them.
- The title reports visible instances, draw calls, per-frame upload bytes, CPU submission time and the last completed GPU interval in milliseconds. Uploads exclude immutable mesh and texture creation. CPU submission excludes scene extraction and Present. GPU time reads zero until a query completes. The drag rectangle is an extra overlay outside the timed mesh pass.
- Test geometry, surface patterns, shaders and the Workshop room are original Ace fixtures. The spool's actual bore is open. Picking transforms the ray to mesh space and tests indexed triangles, so it can reach geometry behind that opening.

## Verification

```powershell
ctest --preset workshop-debug --output-on-failure
& $workshop --check-views
& $workshop --check-viewport
& $workshop --viewport --capture Engine/Saved/Preview.bmp
& .\Engine\Binaries\Windows\windows-debug\AceLauncher.exe --check-march
```

Use a fresh capture path. The automated scene test uses D3D11 WARP. The hidden-window test requires a desktop and a D3D11 adapter. On the RTX 3080 the main 864×486 view rendered **135 parts in 10 draws** with **8,768 bytes** uploaded. Moving a spool changed both readbacks. Resizing the 480×360 plan to 736×384 and orbiting still picked part 134. The main and 256×256 part views continued after closing the plan.

`Renderer.Views` covers the nearest overlapping surface, rendered selection edges, transformed geometry in both cameras, 7680×240 projection, nonuniform transforms, DPI, a hollow mesh and a flat shadow receiver. `Viewport.Input` exercises focus, snapping, transfer of control, cancel, marquee, bookmarks and suspension with synthetic events. Mixed-DPI physical monitor transitions still need a manual check.

`--check-march` draws all 50,000 instances in a second target at 400×240 and 576×196, then closes it as the primary camera leaves the army. At tick 12 the primary camera returns. All 13 ticks matched an independent simulation and the drawn snapshots remained unchanged. The second view submitted one draw and 3,200,128 bytes each time. This is a correctness test with primitives. The [scale plan](ScaleTests.md) defines the separate performance gates.

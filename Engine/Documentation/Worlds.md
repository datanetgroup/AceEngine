# Worlds, levels and prefabs

[Workshop](Projects.md) · [Reflected door](AceReflect.md) · [World API](../Source/Runtime/World/Public/World/World.h) · [Level API](../Source/Runtime/World/Public/World/Prefab.h)

## Try the level

```powershell
$room = '.\Engine\Binaries\Windows\workshop-debug\AceLauncher.exe'
& $room --check-prefabs
& $room --set DoorOpen=1
& .\Engine\Binaries\Windows\windows-release\AceLauncher.exe --check-armies
```

Workshop reads [one door prefab](../../Games/Workshop/Content/Maps/Door.aceprefab) and [two placements](../../Games/Workshop/Content/Maps/Studio.acelevel). Use **1** or **2** to toggle one panel. **Space** opens both or closes them together. Actor 101 overrides the angle to 64°. Actor 102 inherits 80°. `--door FILE` applies the same saved [component](AceReflect.md) to both in the play copy.

`--check-prefabs` edits copies of the real assets. It saves an override of 42°, changes the source mesh ID to 9002 and reopens the level. It checks both meshes and both angles, starts a play session, opens one door, removes the other and verifies its references were cleared. After stopping, the two editable actors and their links must remain intact.

## Ownership and lifetime

- `Scene::Engine` owns one type registry and its game instances. Register modules before reading prefabs. `NewGame` creates an isolated game with an edit world. `Close` releases its play world first, then its edit world. The registry outlives the games.
- Each world owns its services, levels, actors and component data. Install services before mounting levels. Each level mounts as a validated group. Actor IDs are positive and unique across mounted levels. Component IDs are stable within an actor. A component's parent must appear earlier on that actor.
- `StartPlay` copies resolved actor and component state into a fresh world. Links resolve in that world. Editor services stay in the editor. `StopPlay` drops the entire play copy. All references borrowed from a stopped session expire.
- A runtime handle records the world token, actor ID and generation. `Alive` and `Read` reject a foreign world, deleted actor or reused ID. Use `Find` to reacquire the current handle. Borrowed objects and references expire when their actor or level is removed. Never serialize a handle.
- Construction runs after all actors in a level are installed. Play activates after construction. Tick groups run in Input, Simulation and Presentation order, then by actor ID and declared component order. Services observe these events synchronously. A service must keep its notification nonthrowing and leave structural edits until after traversal. Components deactivate and are destroyed in reverse component order, before their services are destroyed. Editor components receive construction and destruction only.
- Parent and target links stay within one level. Deleting a target clears incoming references. Deleting a parent detaches children while preserving their global transforms. Each level releases actors in reverse ID order. World teardown unloads levels in reverse mount order.

The scene uses meters, +Y up, camera forward along negative Z and column vectors. Compose parent times local. `Transform::Local` takes XYZ radians and applies scale, roll, pitch, yaw and translation. Reparenting with `keepGlobal` preserves all three basis columns, including shear from combining rotations and nonuniform scales.

## Text formats

Each format starts with a magic name and version and finishes with `end`. Numbers use decimal notation. A transform is `identity`, `pose x y z pitch yaw roll sx sy sz` with angles in degrees, or `basis` followed by the X, Y, Z and position column triples. Saved files use the complete basis.

| Record | Contents |
|---|---|
| `AcePrefab 1` | Asset ID, revision and part count |
| `part` | Component ID, earlier parent ID or 0, tick group, transform and payload |
| `mesh`, `light`, `camera` | Mesh ID and RGB integer, RGB integer and intensity, or vertical field of view and near/far distances |
| `object` | Reflected type ID and number of editable, save-enabled defaults, each written as `value fieldID tag "value"` |
| `AceLevel 1` | Level ID and placement count |
| `place` | Actor ID, parent ID, target ID, prefab ID, minimum revision, transform and override count. Zero denotes a missing parent or target. |
| `set` | Component ID, field ID, expected reflected type ID, value tag and quoted value |

`Level::Set` validates an override against the source. `Reset` removes that one override. `Bake` resolves the current defaults and applies changes by stable IDs into an independent `CookedLevel`. The resolved snapshot carries no source or override tracking. Asset packaging remains future work. Moving a field to an incompatible component, changing its type, removing it or narrowing its range can produce a conflict naming the prefab, actor, component and field. Failed resolution leaves the editable source and previous snapshots unchanged.

## From markers to simulation

The optional [RTSWorld](../Plugins/Runtime/RTS/Source/RTSWorld/Public/RTSWorld/Army.h) module reads [two placements](../../Games/SandboxRTS/Content/Maps/Armies.acelevel) of [one marker](../../Games/SandboxRTS/Content/Maps/Army.aceprefab). Each marker specifies team, population, columns and centimeter spacing. The bridge visits actors in ID order, generates a row-major lattice, transforms to world space and rounds X and Z in centimeters to nearest with halves away from zero. It rejects map and population overflows. RTSSim receives only owner IDs and integer points. The existing Pass and March paths retain their explicit state formats.

On 2026-12-16, Debug and Release CMake builds passed 32 SandboxRTS tests and 14 Workshop tests. AceBuild Release passed the same suites. The marker fixture produced 25,000 units on each team from two authoring actors. The benchmark graph remained independent of World, Reflection, the window and graphics.

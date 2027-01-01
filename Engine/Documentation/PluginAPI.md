# Project-local plugin API

[Installed engine guide](InstalledEngine.md) · [Project host](../Source/Runtime/Projects/Public/Projects/Host.h) · [Editor project](../Source/Editor/LevelEditor/Public/LevelEditor/Project.h) · [Reflection](../Source/Runtime/Reflection/Public/Reflection/Registry.h)

## Add a signal to a blank project

Set `$ace` to the installed `Bin/AceBuild.exe` and `$file` to the absolute path of a blank project's descriptor. Use `add-module` for a new runtime startup module. Use `add-plugin` for an editable plugin example with runtime and editor modules.

```powershell
& $ace add-plugin --project $file --name Lantern
& $ace list --project $file
& $ace build --project $file --profile editor
```

The generator writes `Plugins/Lantern` and enables Lantern in the project descriptor. Existing directories are protected. The previous descriptor is stored in `Saved/AceBuild/Previous.aceproject`. Only the selected JSON array changes.

![The project-local Lantern plugin in the editor](Images/Lantern.png)

A new scene includes one beacon. For an older scene, drag **Lantern beacon** from **Place actors** or choose **Tools → Place signal**. The first placement brings in the missing prefab and graph. One undo removes the placement and its new assets. Later placements preserve authored defaults. Select a beacon and change **Brightness** in Details. Set a breakpoint on **Get Brightness** in AceGraph. Start Play, press **Space**, then step with **F10** to inspect the instance.

| File under Plugins/Lantern | How to extend it |
|---|---|
| `Lantern.aceplugin` | Declare module availability, client and editor roots, dependencies and runtime resources. |
| `Source/Lantern/Public/Lantern/Signal.h` | Give fields stable IDs and explicit Edit, Save and Script permissions. A scriptable call or event becomes a node in the palette. |
| `Source/Lantern/Private/Signal.cpp` | Implement the reflected calls and bind the plugin's presentation and interaction handlers. |
| `Source/LanternEditor/Private/Panel.cpp` | Bind types, extend the initial level and register a tool that places a prefab in one undoable edit. |
| `Resources/Signal.acegraph` | Connect Activate to Light or Dim and read the selected instance's brightness. The editor compiles the graph into the scene. |
| `Resources/Signal.acecatalog` | Import the original cutout model and texture. Packaging writes `Resources/Signal.acepack` and excludes the import sources. |

## API contracts

- Each declared `clientModules` root must be a Runtime module from the plugin. Each `editorModules` root must be an Editor module. Bindings run after the project binding. A plugin that adds an editor panel needs a project editor to extend.
- List public headers under `sources`. Add reflected headers to `reflect` and export Reflection. The client calls `Ace::Reflect::RegisterLinkedTypes` once for a fresh registry. An editor binding can chain `project.registerTypes` and call its generated `Register<Name>`. Preserve the generated numeric IDs across renames.
- Populate `Project::actors` with an `ActorType` containing a stable prefab ID, display name and definition callback. The callback receives a scratch map, project directory and type registry. Populate the prefab, label and optional graph without placing an instance. The editor previews the result and commits a row as one transaction, reusing any existing authored prefab with that ID.
- `Ace::Edit::ToolPanel` supplies the panel name, action label, read-only summary and edit callback. Keep summaries side-effect free. The callback receives the document, game directory and type registry. Use [Document](../Source/Editor/LevelEditor/Public/LevelEditor/Document.h) operations in the callback. A transaction can invalidate borrowed world and selection references. Editor code stays outside shipping targets.
- Use `"scene": "automatic"` in a Runtime module with a dependency on [ScenePlugins](../Source/Runtime/ScenePlugins/Public/ScenePlugins/Bindings.h). Implement `Ace::Scene::Bind<Name>Scene(Bindings&)` and append stateless actions and presentation functions. Both the editor and client call these handlers through the game. Keep instance state in components. The project calls `Scene::ActivatePlugins` before running the graph session and `Scene::PresentPlugins` after extracting render items. The blank project and Workshop both provide these calls.
- A plugin may list files under `Resources/`. Text, ini, compiled graphs and prebuilt packs are copied. Each catalog is cooked to a sibling pack with the same stem. Give all models, textures and placements unique IDs across packs. A collision stops the merge. The client receives installed pack paths in `Projects::Project::packs`.
- The signal action delivers the Activate event to the selected component. Its graph calls Light or Dim and records the instance's brightness. The plugin colors the beacon from the reflected component. The game has no knowledge of the component's field IDs.

## Register a mesh inspector

The generated Lantern editor module adds **Lantern slots** to the mesh inspector. Open a mesh, then choose its inspector page. This page lists the mesh's triangle count, slots and bound textures. The built-in texture inspector uses the same API.

Register a provider in the project's editor binding. The editor module needs **LevelEditor**, which exports **AssetEditor**. In the `Ace::Edit` namespace a minimal inspector looks like this.

```cpp
project.inspectors.Add({"MyTools.geometry", "Geometry", AssetsUI::Subject::Mesh,
    [](const AssetsUI::Snapshot& mesh) {
        return AssetsUI::Panel{
            AssetsUI::Heading{mesh.name},
            AssetsUI::Property{"Triangles", std::to_string(mesh.triangles)}
        };
    }});
```

Use a unique provider key. The registry belongs to the project. Each draw supplies an immutable snapshot, and the callback returns rows by value. Keep window, renderer and document ownership in the editor. Providers can request supported preview actions such as selecting or isolating a slot. The interface does not expose arbitrary writes to the project. Enable or disable a plugin and rebuild the project editor to change the registered pages.

## Upgrade a project's gameplay binding

The upgrade command preserves the project's C++ sources. A custom 0.4 editor that only registers project types must also call `Graph::RegisterActorEvents` once for its registry to offer scripted root classes. Register the same types in the client before loading scenes. This registration includes Pawn movement. Projects already using the 0.4 Blank template register actor events in both places.

For possession in a standalone project, add the Runtime module **PlayerControl** to the client and use `Player::Controller` from `<PlayerControl/Controller.h>`. Compare the new Blank template's `Startup.cpp.in` and `Stage.cpp.in` for player input, timers, activation and highlighting. Keep custom project logic when adapting the example.

For State Trees, link **AgentAI** in the client and advance one `AI::Session` per play world. Pass the controlled actor so possession suspends that agent. Set `project.supportsAgents = true` in the editor binding once the client can run the cooked trees. See [packaging and project code](CharacterAI.md#packaging-and-project-code). The editor blocks packaging a level with an assigned tree if its client lacks this support.

## Disable and recover

Save a scene containing a signal, close the editor and rebuild after a descriptor change.

```powershell
& $ace disable-plugin --project $file --name Lantern
& $ace build --project $file --profile editor
& $ace enable-plugin --project $file --name Lantern
& $ace build --project $file --profile editor
```

Disabling removes the plugin reference and leaves its directory intact. A module that still requires the plugin causes resolution to fail before the descriptor is replaced. A saved scene can still reference a disabled type. The editor reports the unresolved scene and blocks saving, autosaving and packaging over the failed load. Re-enable the plugin and reopen the project to restore the binding.

To check the failure path, run `AceEditor.exe --check-unresolved FILE.acescene` against a scene containing the disabled component. It opens a temporary copy, verifies the diagnostic and tests that the editor protects the original. After re-enabling, run `AceEditor.exe --check-editor NEW_DIRECTORY --scene FILE.acescene` to test editing a copy with the plugin available again.

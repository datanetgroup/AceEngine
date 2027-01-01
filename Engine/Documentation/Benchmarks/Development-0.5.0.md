# Ace 0.5.0 development checks

[Release plan](../ReleasePlan.md) · [Run the editor walkthrough](../Building.md#check-asset-creation-and-graph-editing) · [Installed SDK checks](../InstalledEngine.md#verification)

**31 December 2026 – 1 January 2027 · Windows x64 · MinGW GCC 15.2.0.** The working tree passed 220 test executions across five presets on the development PC. The presets repeat some suites. The preset graphics tests used the offscreen renderer. A separate hidden-window check used the graphics card. The public release remains 0.4.0 Beta.

| Preset | Passed | Main coverage |
|---|---:|---|
| `windows-debug` | 57/57 | SandboxRTS, editor and host tools |
| `windows-release` | 57/57 | Same suites with optimization |
| `workshop-debug` | 38/38 | Workshop editor and game without RTS |
| `workshop-release` | 38/38 | Same suites with optimization |
| `headless-release` | 30/30 | Simulation, replay and tools without the graphical client |

A separate build with `BUILD_TESTING=OFF` linked successfully and registered zero tests. The native and Ninja project-build checks each finished with zero compilation and link actions on an unchanged build.

## Editor and gameplay

- **Creation and persistence.** `AceEditor.Creation` drove the Content Browser, rejected invalid names, created Courier and its child Scout in People, edited the child graph and applied a typed override to one actor. The parent default stayed at 5, the child default at 6.25 and the placed override at 7.5. Saved assets reopened with their links. `LevelEditor.VisualClasses` also loaded a version 1 library, renamed a linked child and reopened it in the new format.
- **Editor modules.** `GraphCanvas.Schema` and `GraphEditor.Editing` covered typed connections and editing. `AssetEditor.Definitions` and `AssetEditor.Inspectors` covered record validation, transition rules and inspector registration. The editor preview advanced from Idle to Walk to Run. `PlayerControl.Possession` checked movement, control switching and camera behavior.
- **[Compile feedback](../AceGraph.md#check-a-compile).** The editor added an IsFalling Bool to Courier, saved it and compiled twice. Each click produced a distinct result. Removing a required wire produced a failure with a node number. Undo restored the graph.
- **[Character AI](../CharacterAI.md).** `AgentAI.Decisions` covered hierarchy, state timers, typed conditions, independent agent memory, target deletion, distance ordering and possession. The native creation test drove the menus, edited a linked Blackboard and Environment Query and checked transitions, dependency errors, undo, restart and play. The agent followed, held, investigated the last sighting, returned to its starting point and reacquired the other actor. The test also exercised the viewport and a separate play window with an AI-controlled pawn.
- **Materials.** `MaterialEditor.Authoring` and `AceEditor.Creation` exercised shared masters, per-slot overrides, invalid links, cycles, undo, redo, save, reimport and cooked values. Disconnecting an output kept the last valid preview and blocked saving. Masked, opaque and translucent variants rendered. The editor showed the imported model as Medallion when placing it and preserved the original OBJ path for import.
- **Play and hardware presentation.** A character-specific regression check verified movement at the overridden speed, the offset camera, ground constraint, pause and ejection. The earlier generic possession check had assumed every actor used the editor fly speed and a camera at the actor origin. The updated installed editor passed `--check-window` on a GeForce RTX 3080 at 1440 × 900 and 1152 × 720, including the separate play window. The AI Lab check measured movement from the moment of possession and verified that an ejected agent can resume its tree.

- **Standalone check.** A separate Blank project combined the two characters and a two-slot medallion. The package verified 34 runtime files, ran both graphs and drew 30 parts. Rebuilding the project from its 18 source and content files, cooking its startup level and capturing the development client gave a byte-identical image to the packaged game.
- **Packaged AI Lab.** A second Blank project used a level with two Characters, a training floor and the medallion. The standalone game verified 34 runtime files and rendered 49 parts. The separate 19-file source archive rebuilt with the installed SDK. Its cooked scene and captured frame matched the packaged game byte for byte. `--check-ai` reported Follow, Hold, Search, Idle and Follow. Changing only the Blackboard default selected Observe. Reducing the query radius below the initial separation selected Idle. A missing query prevented the cook from publishing a scene. The extracted Windows demo reproduced the same decisions and initial frame with only Windows system tools on the search path.

## Installation and compatibility

The [distribution test](../../Build/CheckDistribution.cmake) checked SDK relocation, an external Blank project, the Lantern plugin and inspector, missing dependencies, preserved scenes and packaged game launches. A relocated copy of the agent level followed its target, stopped, searched, returned and reacquired after its editable sources were moved away. Workshop and SandboxRTS used the same installation. A Workshop project with Mechanisms and an edited level came from the published 0.4.0 archive. After an intentional missing-resource failure, migration preserved the originals and backups. The upgraded game ran two graph instances and rendered 22 actors with 135 visible parts. The separate hidden-window Hub check verified the installation before and after exercising the SDK.

The [packaging check](../../Build/CheckPackaging.cmake) matched the warm manifest. A source texture change recooked the two dependent outputs without C++ compilation. The standalone SandboxRTS replay ran from tick 611 to 746. Simulation budgets remain those of the [0.4.0 scale report](Release-0.4.0.md). This editor check makes no new throughput claim.

## Remaining release checks

- Review the [authoring walkthrough](../ReleasePlan.md#the-release-demonstration) on a fresh Hub-created project. Repeat the [two-character walkthrough](../CharacterAI.md) through the Hub as well. Verify shader failure diagnostics separately from the graph validation exercised here.
- Repeat installation, migration and packaging against the exact Windows archives built from the intended tag commit. Check the release hashes and the published Beta download in Hub.
- Run the [clean Windows checks](../Roadmap.md#clean-windows-checks) on independent machines. The animation graph currently previews state transitions. Skeletal playback belongs to E14.

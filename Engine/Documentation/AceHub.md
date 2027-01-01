# Ace Hub

[Editor workspace](EditorWorkspace.md) · [Installed engine](InstalledEngine.md) · [Compatibility](InstalledEngine.md#compatibility) · [Project plugins](PluginAPI.md)

Download the standalone Hub from [Ace Engine releases](https://github.com/datanetgroup/AceEngine/releases) or open **Bin/AceHub.exe** in a Windows SDK that includes Hub. With a built checkout, open **Engine/Binaries/Windows/windows-debug/AceHub.exe**. In the editor, press **Ctrl+P** and choose **Open Ace Hub** to return with the current project selected.

![Ace Hub showing the three project templates in an installed engine](Images/AceHub.png)

## Install an engine

1. Extract the entire `AceHub-<version>-Windows-x64.zip` to a folder you can keep. Start **AceHub.exe** beside its DLLs. You can install an engine without a GitHub account or compiler.
2. Select **Engines → Available engines**. Opening this tab checks public GitHub releases. **Refresh** checks again. Choose **Install** next to the version you want. Hub checks the size, SHA-256 digest, SDK version and installed file inventory before it adds the engine. **Cancel** discards the partial download.
3. Hub installs each version under `%LOCALAPPDATA%\Ace\Engines\<version>`. The first SDK becomes active. Installing 0.4.1 next to 0.4.0 keeps 0.4.0 selected until you choose **Use engine**. Existing project links stay in place. To switch a compatible project, first choose the desired SDK and then **Repair link** on the project.
4. Before building a project, use **Engines → Installed → Choose bin**. The 0.4.0 and 0.5.0 builds use the 64-bit MinGW GCC 15.2.0 toolchain bundled with CLion 2026.2.1. Choose its `bin\mingw\bin` folder containing `c++.exe` and `ld.exe`. AceBuild checks the exact compiler and runtime files. The compiler is a separate installation.

The Hub lists stable releases and prereleases with a matching Windows x64 SDK. A **Beta** badge marks a prerelease. **Latest stable** identifies the newest stable SDK, even when a newer Beta is available. You can open this list directly with `AceHub.exe --available`.

A tag alone does not provide an installable engine. If GitHub is unavailable or rate-limits a request, use **Installed** to work offline and try **Refresh** later. You can also extract the SDK ZIP yourself and choose **Add engine** on its `Ace-<version>` folder. Hub never overwrites an existing installation.

## First project

1. Choose **Blank 3D**. Set a name such as `Studio` and choose a parent folder. Hub creates a new subfolder with that name. You can also start from **Workshop** or **SandboxRTS** in an installed SDK. These create editable copies and keep the original examples intact.
2. Select **Create and open**. The first build compiles the project's C++ code. Follow progress under **Build log**. When the build succeeds, the editor opens automatically.
3. Press **Ctrl+Shift+A** to [place actors](EditorWorkspace.md#place-actors). Press **Ctrl+B** to open the [Content Browser](ContentBrowser.md). Drag a mesh into the scene and press **Ctrl+S**. The editor saves a preview under `Saved/Editor/Thumbnail.bmp`. Return to Hub to see it in the project list. **F5** starts and stops play.
4. Choose **Assets → Classes** to [build an actor you can reuse](VisualClasses.md). In a new Blank 3D class, choose **+ Interaction** to [wire a switch](VisualClasses.md#add-behavior). Use **Ctrl+O** to [manage levels](EditorWorkspace.md#levels) or click the sliders at the upper right for [preferences](EditorWorkspace.md#preferences).
5. To reopen, select a recent project and click **Open editor**, or double-click the row. AceBuild checks dependencies each time. An unchanged project should skip compilation and linking.

A source checkout lists its built-in projects directly. Select **Engines** to switch to a registered installation for editable example copies. The native project build from source also builds engine dependencies on first use.

## Open or move a project

Use **Browse**, drop an `.aceproject` on Hub or pass the descriptor as the single argument to `AceHub.exe`. Hub shows the selection before building it. Only build projects and plugins from sources you trust. Opening the editor runs their native code.

- **Link and open** associates an unlinked project with the selected engine before building.
- **Repair link** updates a compatible project's association when the SDK moves. Select the intended engine first.
- **Upgrade a copy** shows the target version and proposed destination. AceBuild validates the migration. On success, review `Saved/Upgrade/Report.txt` and the descriptor backups before switching. The original stays in place. See [supported upgrades](InstalledEngine.md#upgrade-without-changing-the-original).
- **Forget** removes a recent entry. To locate a moved project, browse to its new descriptor.

## Engines and compilers

Under **Engines → Installed**, select an installation or choose **Add engine** and browse to its folder containing `Ace.install`. **Verify SDK** checks file hashes and reports unexpected files. Keep projects, saves and extra files outside the installation. Hub also discovers installations under `%LOCALAPPDATA%\Ace\Engines`. The source build can find SDKs under `Engine/Saved/AceHub` and `Engine/Saved/Distribution`.

**Reset** clears the compiler selection. The standalone Hub can use a directory supplied through `ACE_MINGW_BIN`. Locally built copies can also use their original compiler path. The selection applies to Hub and its children. The source checkout uses its bootstrap compiler.

If a build fails, fix the reported input and select **Retry**. When creation succeeded and compilation failed, Retry builds the existing project. Hub keeps failed tasks on the log screen and does not start a previous editor binary.

## Plugins

Close the project's editor before changing native modules. Select the project and open **Plugins**. A scene project can add a local signal plugin. Choose **Add plugin** and then **Projects → Open editor**. Try the [Lantern exercise](PluginAPI.md#add-a-signal-to-a-blank-project). **Disable** removes the reference and retains the plugin files. AceBuild checks dependencies on each change. Re-enable a required plugin and rebuild before reopening an affected scene.

## Local state and controls

Hub keeps up to 32 recent projects, registered SDKs, the preferred project folder and compiler selection in `%LOCALAPPDATA%\Ace\Hub\Library.txt`. **Log folder** opens the current operation's complete logs under `%LOCALAPPDATA%\Ace\Hub\Logs`. Logs can contain local paths.

| Key | Action |
|---|---|
| Ctrl+N / Ctrl+O | Create a blank project or browse for a descriptor |
| Up / Down | Select a project |
| Enter | Open the selected project, submit the current form or activate a focused control |
| Tab / Shift+Tab | Move focus forward or backward |
| Esc | Return to Projects while idle |

# Publish Windows SDKs for Ace Hub

[Build the engine](Building.md) · [Install through Ace Hub](AceHub.md#install-an-engine) · [GitHub Releases](https://github.com/datanetgroup/AceEngine/releases)

## Prepare a version

1. Set `Engine/Build/Version.txt` to a three-part version such as `0.5.0`. Keep `"engine": "0.5"` in compatible project and plugin descriptors when moving to `0.5.1`. A patch has its own SDK directory.
2. Run the [Debug and Release checks](Building.md). Review the files for the release, including new source files and `Engine/Build/Distribution.json`. Commit and push the source you plan to tag. Check that the release commit includes the Hub, the installer and every input in the distribution file.
3. Build from that commit on Windows x64. Use CMake 4.1+, Ninja and the complete 64-bit MinGW GCC 15.2.0 toolchain shipped with CLion 2026.2.1, including static zlib and the runtime notices. Put the tools on PATH. If several compilers are installed, set `ACE_MINGW_BIN` to the desired MinGW bin directory. From the repository root run the following in PowerShell.

```powershell
$previous = Resolve-Path '.\Engine\Saved\Releases\0.4.0-Beta\Ace-0.4.0-Windows-x64.zip'
cmake -DJOBS=6 "-DPREVIOUS_ARCHIVE=$previous" -P Engine/Build/PrepareRelease.cmake
```

The command runs locally and leaves Git and GitHub unchanged. It builds portable tools, makes both ZIPs and checks the following before publishing the local output folder.

- The standalone Hub installs the SDK from an offline feed without a compiler on PATH or in `ACE_MINGW_BIN`. Its executable and three runtime DLLs must match the SDK copies. When given the [published 0.4.0 Beta SDK](https://github.com/datanetgroup/AceEngine/releases/download/0.4.0/Ace-0.4.0-Windows-x64.zip), Hub installs both versions and checks cancellation, selection and restart.
- The [Hub checks](Building.md#build-and-test-ace-hub) move that SDK, create a project, recover from a missing compiler and open the editor. The new project packages three levels through the editor. The checks run each relocated game and verify the inventory again.
- The [distribution checks](InstalledEngine.md#verification) extract the SDK ZIP independently. They exercise plugin builds, editor packaging, Workshop, SandboxRTS replay and upgrade recovery with the portable host. For 0.5, point `PREVIOUS_ARCHIVE` at the published 0.4.0 SDK ZIP. The test checks its digest and creates the migration project with the old tools. Omitting that argument exercises only a descriptor fixture.
- Both copied ZIPs and `SHA256SUMS.txt` must match the tested files. The script refuses to overwrite an existing output.

Allow several GB for build files and temporary projects. The script prints the test directories under `TEMP`. For another candidate, pass a fresh `-DOUTPUT=path` before `-P`. To repeat the checks on **trusted** local files without rebuilding the ZIPs, use the same output path and add `-DVERIFY_ONLY=ON`. This runs programs from the archives. The checksum file detects mix-ups and corruption, but anyone who replaces both the ZIPs and the checksums can change what runs.

```powershell
cmake -DVERIFY_ONLY=ON "-DPREVIOUS_ARCHIVE=$previous" "-DOUTPUT=Engine/Saved/Releases/0.5.0" -P Engine/Build/PrepareRelease.cmake
```

## Publish the verified files

Open [New release](https://github.com/datanetgroup/AceEngine/releases/new) and create a draft for the exact commit used above. Use a numeric version tag such as `0.5.0` and title **Ace Engine 0.5.0 for Windows x64**. A leading `v` is optional. Attach all three files from the verified output directory printed by the script. It defaults to `Engine/Saved/Releases/0.5.0/`, which Git ignores. Keep the original file names and ZIP contents.

| Asset | Purpose |
| --- | --- |
| `Ace-0.5.0-Windows-x64.zip` | The SDK Hub installs. The archive has a single `Ace-0.5.0/` root containing `Ace.install`, `Bin/`, `Engine/`, examples and notices. |
| `AceHub-0.5.0-Windows-x64.zip` | The small standalone download for first-time users. Extract the entire folder and run `AceHub.exe`. |
| `SHA256SUMS.txt` | SHA-256 values for people verifying the two ZIPs manually. |

Use the [0.5.0 Beta notes](Releases/0.5.0.md). Compare the draft target with the full commit ID used to build the ZIPs and check all three assets. Enable **Set as a pre-release** for a **Beta**, or leave it off for a stable SDK. Then [publish the release](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository). GitHub also provides source archives automatically. Hub needs the uploaded SDK asset. The prerelease flag controls the Beta badge. Keep numerical tags and identical SDK filenames for both channels.

Open **Engines → Available engines → Refresh** in a standalone Hub and install the new version into a fresh user library. Check that the editor opens a blank project with the matching compiler selected. Use **Verify SDK** after the build. Repeat this process for `v0.5.1` using the new paths and names. Keep earlier releases available so existing users can download either patch. Existing Hubs can discover later versions without a launcher update while the format stays compatible.

## Discovery and troubleshooting

Hub reads the [public releases API](https://docs.github.com/en/rest/releases/releases#list-releases) for `datanetgroup/AceEngine` when the user opens the Available engines tab for the first time in a session or clicks **Refresh**. It follows pagination and sorts versions numerically. If two tags refer to the same numerical version, a stable SDK takes priority, then the `v` tag within the same channel. Both map to one installation folder. The list excludes drafts, non-numeric tags and releases without an uploaded Windows x64 SDK of the expected name, size and [SHA-256 digest](https://docs.github.com/en/rest/releases/assets#get-a-release-asset).

To inspect discovery from the command line, run the Hub with `--check-releases`. The following PowerShell command waits for the desktop executable and prints the result.

```powershell
& .\Engine\Binaries\Windows\windows-release\AceHub.exe --check-releases | Out-Host
```

For an online installation check, pass a fresh directory and the numeric version. The command opens the real Available engines view offscreen, saves `Available.png`, uses its Install control, verifies the download and inventory, saves `Installed.png` and reloads the isolated library. It leaves the user's settings and engine folders untouched.

```powershell
$trial = Join-Path $env:TEMP "AceHub-$([guid]::NewGuid())"
& .\Engine\Binaries\Windows\windows-release\AceHub.exe --check-install $trial 0.5.0 | Out-Host
```

- **Missing version** · Check the public release, tag, asset name and digest. A plain Git tag or draft will not appear. A [GitHub rate limit](https://docs.github.com/en/rest/using-the-rest-api/rate-limits-for-the-rest-api) or a network failure leaves installed engines usable. Try Refresh later.
- **Rejected download** · Check the archive against the published size and digest. Use the ZIP produced by the script. It uses standard ZIP32, one versioned directory, ordinary files and directory entries. Hub limits downloads to under 2 GiB and expanded content to 4 GiB and 16,384 entries. It validates file paths and the `Ace.install` inventory before publishing the version folder. These checks detect corruption and inconsistency. Publisher trust depends on control of the GitHub repository and release assets. No credentials are embedded in Hub.
- **Folder already exists** · Add an existing verified SDK under **Installed**. To preserve an incomplete copy, move it out of the installation directory before retrying.
- **Compiler missing** · Select the matching toolchain with **Engines → Installed → Choose bin**. SDK downloads and verification work independently of the compiler.

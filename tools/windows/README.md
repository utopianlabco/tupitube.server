# Building TupiTube Server on Windows

This directory contains the PowerShell scripts needed to configure, build,
deploy, and package TupiTube Server on Windows.

---

## Prerequisites

Before running any script, make sure the following are installed and built:

| Dependency | Default path | Notes |
|---|---|---|
| Qt 5.15.2 MinGW 64-bit | `C:\devel\Qt\5.15.2\mingw81_64` | Install via Qt Online Installer |
| TupiTube Desk source | `C:\devel\sources\tupitube.desk` | Must be built first |
| FFmpeg 6.x (shared) | `C:\ffmpeg` | Requires `bin\avcodec-61.dll` etc. |
| QuaZip | `C:\Quazip` | Built against the same Qt kit |
| libsndfile | `C:\devel\sources\libsndfile` | Required by `tupifwcore.dll` |
| Inno Setup 6 | `C:\Program Files (x86)\Inno Setup 6` | Only needed to build the installer |

---

## Step 1 — Configure

Generates `tupitube_config.pri` with all paths and compile flags, then runs
`qmake` to produce the `Makefile`.

```powershell
powershell -ExecutionPolicy Bypass -File .\configure.ps1 `
    -TupitubeDir C:\devel\sources\tupitube.desk
```

### Parameters

| Parameter | Required | Default | Description |
|---|---|---|---|
| `-TupitubeDir` | Yes | — | Path to the TupiTube Desk source tree |
| `-QtDir` | No | `C:\devel\Qt\5.15.2\mingw81_64` | Qt 5.15 MinGW-64 kit root |
| `-FfmpegDir` | No | `C:\ffmpeg` | FFmpeg root directory |
| `-QuazipDir` | No | `C:\Quazip` | QuaZip root directory |
| `-DataDir` | No | `C:\data` | Default directory for the SQLite database and projects |
| `-DebugBuild` | No | *(off)* | Adds the `TUP_DEBUG` define to enable verbose debug output |

### Debug build example

```powershell
powershell -ExecutionPolicy Bypass -File .\configure.ps1 `
    -TupitubeDir C:\devel\sources\tupitube.desk `
    -DebugBuild
```

---

## Step 2 — Compile

`make` must run from the **project root** (where the `Makefile` was generated), not from `tools\windows\`.

```powershell
cd ..\..      # move to C:\devel\sources\tupitube.server
make -j4
cd tools\windows
```

Adjust `-j4` to match your CPU core count.

---

## Step 3 — Deploy

Collects all runtime dependencies into the `bin\` directory, ready for
packaging or direct execution.

```powershell
powershell -ExecutionPolicy Bypass -File .\deploy.ps1 `
    -TupitubeDir C:\devel\sources\tupitube.desk
```

### Parameters

| Parameter | Required | Default | Description |
|---|---|---|---|
| `-TupitubeDir` | No | `C:\devel\sources\tupitube.desk` | Path to the TupiTube Desk source tree |
| `-QtDir` | No | `C:\devel\Qt\5.15.2\mingw81_64` | Qt 5.15 MinGW-64 kit root |
| `-FfmpegDir` | No | `C:\ffmpeg` | FFmpeg root directory |
| `-QuazipDir` | No | `C:\Quazip` | QuaZip root directory |
| `-SndfileDir` | No | `C:\devel\sources\libsndfile` | libsndfile root directory |

After this step, `bin\` will contain:

- `tupitube.server.exe`
- Qt, FFmpeg, QuaZip, MinGW, and TupiTube Desk runtime DLLs
- `plugins\tupiffmpegplugin.dll`
- `sqldrivers\qsqlite.dll`
- Qt platform and image format plugins

---

## Step 4 — Build the installer (optional)

Packages `bin\` into a Windows installer using Inno Setup:

```powershell
& "C:\Program Files (x86)\Inno Setup 6\iscc.exe" installer\tupitube_server.iss
```

The output installer is written to `installer\output\`.

## Quick reference — all four steps

All commands are run from `tools\windows\`, except `make` which needs the project root.

```powershell
powershell -ExecutionPolicy Bypass -File .\configure.ps1 -TupitubeDir C:\devel\sources\tupitube.desk
push-location ..\..\; make -j4; pop-location
powershell -ExecutionPolicy Bypass -File .\deploy.ps1   -TupitubeDir C:\devel\sources\tupitube.desk
& "C:\Program Files (x86)\Inno Setup 6\iscc.exe" installer\tupitube_server.iss
```

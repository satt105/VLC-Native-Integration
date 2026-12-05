# VLC Native Integration

A VLC plugin that integrates the player with Windows, like Spotify does:

- **Media keys and the Windows media flyout**: play, pause, next, previous, fast forward and seeking, even when VLC is in the background. Title, artist and cover art show in the media flyout and on the lock screen, and videos are shown as videos, with the same thumbnail as in File Explorer.
- **Taskbar progress**: green while playing, yellow while paused.

Works with VLC 3 and VLC 4, on x64, x86 and ARM64, on Windows 10 1607 or later.

## Installation

Close VLC, run `vlc-native-integration-<version>-setup.exe`, then open VLC again. The installer finds VLC, installs the matching plugin and enables it.

To uninstall: *Settings > Apps > Installed apps > VLC Native Integration*.

## Settings

In VLC: *Tools > Preferences*, select *All* at the bottom left, then *Interface > Control interfaces > Windows native integration*. Each integration can be turned off there, along with VLC's icon for tracks without a cover and the fast forward step. The settings follow the Windows display language (English or French).

## Building

Requirements: Visual Studio 2022 or later (or its Build Tools) with C++. The VLC SDKs are downloaded automatically.

```powershell
./tools/build.ps1                # x64
./tools/build.ps1 -Arch x86
./tools/make-installer.ps1       # installer, needs Inno Setup 6
```

To try the plugin without installing it:

```powershell
$env:VLC_PLUGIN_PATH = "$PWD\build\x64-release"
& "C:\Program Files\VideoLAN\VLC\vlc.exe" --extraintf=winintegration
```

## Authors and license

Author: **Thomas Bouret** (satt105).

Contains code adapted from [vlc-win10smtc](https://github.com/spmn/vlc-win10smtc), by spmn.

Free software under the GPLv3, see [LICENSE](LICENSE).

# Assassin’s Creed II Enhanced Patch

![Assassin’s Creed II Enhanced Patch cover featuring the rooftops of Monteriggioni](https://raw.githubusercontent.com/XssentialPilar/Assassins-Creed-II-enhanced-patch/main/docs/repository-cover.png)

A community patch for the Windows Steam edition of Assassin’s Creed II. It adapts gameplay and the interface to your display, supports refresh rates above 60 Hz, and adds native integration for supported PlayStation and Xbox controllers.

[Download the latest release](https://github.com/XssentialPilar/Assassins-Creed-II-enhanced-patch/releases/latest) · [Installation](#installation) · [Compatibility](#compatibility)

## What’s new in v1.3.0

- **Uncapped physics fixes.** The optional unlocked mode now gives Havok the measured frame step and adjusts deformable bodies, cloth velocities, and joint damping. High-refresh displays still default to 60 FPS gameplay with the engine's original physics timing.
- **Automatic input switching.** Keyboard, mouse, and controller activity switch the active input profile and its prompts in gameplay. Controller disconnects return control to keyboard and mouse.
- **Combat and NPC settings.** Group fights can regroup faster. NPC reaction cooldown and avoidance padding can be tuned in `AC2Gameplay.ini`.
- **Experimental co-op lobby.** A separate manual download offers two seats, character profile selection, ready states, and position exchange over a private network. Each installation runs its own campaign. [Co-op controls and current scope](docs/coop.md)

[Full changelog](CHANGELOG.md) · [Physics and NPC configuration](docs/gameplay.md)

## What the patch changes

- **Display and interface.** Gameplay fills the selected resolution. HUD elements retain their proportions, the minimap fills its frame, and the shop and weapon-wheel overlays extend to the screen edges.
- **Pre-rendered video.** Videos retain their original proportions. Their surrounding backgrounds extend to fill the display.
- **Physics compatibility.** A high-resolution frame pacer keeps the default 60 FPS gameplay cadence on high-refresh displays. Enable `ExperimentalUnlocked=1` and select a display mode above 60 Hz to try the adjusted Havok and deformable timing. The swinging platforms and glider mission still need targeted validation. [Gameplay configuration](docs/gameplay.md)
- **Controller support.** The patch identifies supported DualShock 3, DualShock 4, DualSense, and Xbox controllers and shows each family's button icons. Each supported button has a pressed state based on the physical input. DualShock 3 uses colored symbols with START and SELECT. DualSense uses monochrome symbols with Create and Options.
- **Keyboard and mouse prompts.** The Controls menu and gameplay action HUD follow your active bindings as you change them. Keyboard and mouse prompts use anti-aliased keycaps with a translucent dark background and turn white when pressed. Press **Ctrl + Alt + F11** while the game is focused to switch between assigned keys and the original icons.
- **Gameplay audio.** WASAPI detects the Windows output format, and XAudio2 plays the existing Wwise mix when the device is supported. Exclusive DirectOut supports a manual map with up to 24 driver channels. [Audio outputs and channel mapping](docs/audio-outputs.md)

Editable SVG artwork is available for all five input families. [Input artwork](assets/prompts) · [Complete keyboard and mouse layout](https://raw.githubusercontent.com/XssentialPilar/Assassins-Creed-II-enhanced-patch/v1.2.0/docs/screenshots/keyboard-layout-v1.2.0.png)

## In-game screenshots

![Ezio at a viewpoint over Monteriggioni, with the complete HUD visible at 1920 × 1200](https://raw.githubusercontent.com/XssentialPilar/Assassins-Creed-II-enhanced-patch/main/docs/screenshots/monteriggioni-viewpoint-16x10.png)

*Monteriggioni at 1920 × 1200 (16:10). The action prompts and minimap align with the right side of the display.*

| Action prompts and minimap at 1920 × 1200 | Weapon wheel overlay at 1440 × 1080 |
| --- | --- |
| ![Climbing HUD with the action prompts and minimap fully visible](https://raw.githubusercontent.com/XssentialPilar/Assassins-Creed-II-enhanced-patch/main/docs/screenshots/rooftop-hud-16x10.png) | ![Centered weapon wheel over an overlay that reaches all four edges](https://raw.githubusercontent.com/XssentialPilar/Assassins-Creed-II-enhanced-patch/main/docs/screenshots/weapon-wheel-4x3.png) |

## Installation

The patch supports Steam app **33230**, Windows build **1843459**.

| Download | Contents |
| --- | --- |
| Windows setup | Versioned installer and its private payload DLL. |
| Manual Win32 ZIP | Main patch DLLs and documentation. |
| Manual Co-op Preview ZIP | Same gameplay and input changes, plus the experimental two-seat lobby. Install it separately from the main build. |

[Release downloads and SHA-256 checksums](https://github.com/XssentialPilar/Assassins-Creed-II-enhanced-patch/releases/latest)

### Windows setup

Extract the entire `-Setup-win-x64.zip` and run the versioned setup executable. Keep `AC2EnhancedPatch.Payload.dll` next to setup in the extracted folder. It contains the patch and the prompt artwork. Setup typically finds your Steam game folder, or you can select it with **Browse**.

Setup uses .NET Framework 4.8, which is included with Windows 10 22H2 and Windows 11. It opens in a supported Windows display language when available, and you can select any of its 25 languages in the top corner. [Microsoft system requirements](https://learn.microsoft.com/dotnet/framework/get-started/system-requirements)

Select **View input prompts** to see the released and pressed states for every input family included in that installer. Choose **Show assigned keys** for PC prompts or **Show original game icons** to retain the game’s symbols. Then select **Install patch**. Setup checks the files against the package and backs up any existing patch files. **Restore previous files** brings back the files from before the last setup installation.

[View the Windows setup](https://raw.githubusercontent.com/XssentialPilar/Assassins-Creed-II-enhanced-patch/v1.1.0/docs/screenshots/setup-v1.1.0.png)

### Manual installation

1. Close the game, then download the standard `-win32.zip` under **Assets** for the version you want. Use the `-coop.preview-win32.zip` only if you want to test the lobby. [All releases](https://github.com/XssentialPilar/Assassins-Creed-II-enhanced-patch/releases)
2. In your Steam Library, right-click the game and choose **Manage → Browse local files**. If the folder already contains `d3d9.dll` or `SDL3.dll`, please back up those copies outside the game folder.
3. Extract `d3d9.dll` and `SDL3.dll` beside `AssassinsCreedIIGame.exe`. Launch through Steam and choose your resolution and refresh rate in the game’s graphics settings.

Each ZIP has an accompanying `.sha256` file. In PowerShell, run `Get-FileHash -Path 'AC2-Enhanced-Patch-*.zip' -Algorithm SHA256` from your download folder and compare the result for your ZIP with its checksum.

### Uninstall

Close the game, remove the two DLLs you installed from the ZIP, and restore any copies you backed up. The prompt preference is stored separately in `%APPDATA%\Ubisoft\Assassin's Creed 2\AC2EnhancedPatch.ini`. The patch leaves the game executable, saves, and original settings intact.

## Compatibility

| Area | Verification |
| --- | --- |
| Gameplay | Checked in-game at **1920 × 1200 (16:10)** and **1440 × 1080 (4:3)**. |
| Aspect ratios | Automated geometry tests also cover **16:9**, **3:2**, **5:4**, **4:5**, **2:1 (18:9)**, **21:9**, **2.375:1**, **1.85:1**, **2.35:1**, **2.39:1**, **2.40:1**, **2.76:1**, **9:16**, **19.5:1**, and **20:9**. |
| Controllers | Virtual-device tests cover switching between families, reconnection, independent vibration, and DualSense trigger reports. Direct3D tests check distinct glyphs for all four families. Physical USB and Bluetooth validation is pending. |
| Keyboard and mouse | Automated tests cover live remaps, mouse buttons, profile changes, and keycap rendering. The keycap for Sword was verified in the Controls menu during reassignment. |

### PlayStation controllers

Supported pads can be connected before launch or during gameplay. The patch remembers your keyboard profile, switches on input activity, and returns to keyboard and mouse if the active controller disconnects. Pair DualShock 4, DualSense, and Bluetooth-capable Xbox controllers in Windows Bluetooth settings. For an official DualShock 3, the setup can download and verify DsHidMini, BthPS3, and the Windows Desktop Runtime when needed. After installation, connect the DualShock 3 by USB once to pair it, then select the **SXS** profile in DsHidMini Control App. [DsHidMini installation guide](https://docs.nefarius.at/projects/DsHidMini/v3/How-to-Install/) · [DsHidMini device modes](https://docs.nefarius.at/projects/DsHidMini/v3/HID-Device-Modes-Explained/#sxs)

The patch uses the two vibration levels sent by the game. On DualSense, active vibration can add resistance to a pressed trigger. The resistance clears when the trigger is released or the effect ends. [SDL HID trigger report reference](https://github.com/libsdl-org/SDL/blob/release-3.4.16/test/testcontroller.c#L469)

On DualShock 4 and DualSense, the light bar uses warm white with a short carmine accent for strong game vibration. The patch sends a dark state when the game loses focus.

The patch converts the game's vibration levels to two haptic waveforms on DualSense. Over USB it uses a verified four-channel device endpoint. Over Bluetooth it sends stereo PCM directly to the controller's actuators. Standard rumble is used when the haptic transport fails. To select standard Bluetooth rumble, set `DualSenseBluetoothHaptics=0` under `[Controllers]` in `AC2EnhancedPatch.ini` and restart the game. The game supplies the timing and strength. The patch generates the waveforms. [Windows audio endpoint identity](https://learn.microsoft.com/en-us/windows/win32/coreaudio/device-properties) · [Bluetooth haptic packet reference](https://github.com/Lelisvaldo/godot-dualsense-native/blob/main/native/src/ds_protocol.cpp#L219)

### Troubleshooting

- **Another mod uses `d3d9.dll`.** Both mods use the same filename in the game directory. Keep a backup and choose which DLL to load.
- **The controller shows a different family’s icons.** The patch uses the controller identity exposed to Windows. If your input software presents a virtual controller, try letting Windows see the controller directly.
- **The game stays close to 60 FPS.** This is the default physics compatibility mode. To try uncapped gameplay, choose a display mode above 60 Hz and enable `ExperimentalUnlocked=1` in `AC2Gameplay.ini`. [Gameplay configuration](docs/gameplay.md)

If you encounter a problem, please include the game build, resolution, and refresh rate. For controller reports, please also include the model and connection type. Local diagnostics are available in `%TEMP%\ac2-display-trace-*.csv`. [Report an issue](https://github.com/XssentialPilar/Assassins-Creed-II-enhanced-patch/issues)

[Build and test](BUILD.md) · [MIT license](LICENSE) · [Third-party notices](THIRD_PARTY.md)

Assassin’s Creed II is a Ubisoft game. This community project is independent.

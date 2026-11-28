<p align="center">
  <img src="docs/images/header.svg" alt="Lifeline — Native PC Reconstruction" width="100%">
</p>

<p align="center">Your voice is Rio's lifeline. Explore, investigate, and survive on Windows and Linux/Steam Deck.</p>

<p align="center">
  <a href="#screenshots">Screenshots</a> ·
  <a href="#features">Features</a> ·
  <a href="#build">Build</a> ·
  <a href="#installation">Install</a> ·
  <a href="#japanese-language-support">Japanese</a> ·
  <a href="#steam-deck">Steam Deck</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#settings">Settings</a> ·
  <a href="#credits">Credits</a>
</p>

An unofficial native PC reconstruction of **Lifeline / Operator's Side**.
Guide Rio through a space hotel using spoken commands, examine her surroundings,
and direct her during combat. Windows and native Linux/Steam Deck builds share
the same game systems, configurable controls, graphics options and local speech
recognition. Steam Deck runs natively with OpenGL; Proton is not required.

This repository contains the source code to build the game and its installer.
The base game requires an ISO of your North American **Lifeline** PS2 disc
(**SLUS-20848**, boot ID `SLUS_208.48`). The optional Japanese language pack
uses an ISO of your Japanese **Operator's Side** PS2 disc
(**SCPS-15038**, boot ID `SCPS_150.38`).
Game data and disc images are not included.

## Screenshots

Fresh captures from saved games, rendered with Direct3D 12 using
the Modern visual style. Click an image to see it at full size.

| Exploration | Combat |
| :---: | :---: |
| [![Rio exploring a damaged hotel interior](docs/images/exploration.png)](docs/images/exploration.png) | [![Directing Rio's aim during combat](docs/images/combat.png)](docs/images/combat.png) |
| **Investigation** | **Later-game scenes** |
| [![Inspecting supplies in the Break Room](docs/images/investigation.png)](docs/images/investigation.png) | [![Rio floating in a brightly lit chamber](docs/images/atmosphere.png)](docs/images/atmosphere.png) |

<a id="features"></a>
<img src="docs/images/features.svg" alt="Features" width="100%">

- Voice commands processed locally with the original game's speech models.
- Independent English and Japanese settings for menu text, dialogue audio, and spoken commands.
- Direct3D 12 on Windows, native OpenGL on Linux/Steam Deck, and software rendering.
- Windowed, borderless, and fullscreen on Windows/desktop Linux; fullscreen-only on Steam Deck with adjustable rendering resolution.
- 4:3, 16:9, or automatic aspect ratios, including the Deck's 16:10 display.
- Adjustable render scale, texture filtering, shadows, reflections, and FXAA.
- Five visual styles, including Original and Modern.
- Rebindable keyboard, gamepad, and joystick controls with matching on-screen prompts.
- Playback and microphone selection, a live microphone meter, and separate movie, dialogue, and music volumes.
- Hold Confirm for five seconds to skip a movie, with an on-screen progress indicator.
- Native saves beside the Windows game or in the Linux user's data directory.

<a id="build"></a>
<img src="docs/images/build.svg" alt="Build from source" width="100%">

Use **64-bit Windows 10 or 11** with:

- Visual Studio or Visual Studio Build Tools, including **Desktop development with C++**, x64 MSVC, and a Windows SDK.
- Git for Windows, including Bash, available on PATH.
- Windows PowerShell, `curl.exe`, and `certutil.exe`.

1. Clone this repository, or download and extract its source ZIP.
2. Run **[build-installer.bat](build-installer.bat)** on Windows from the repository root.
3. Find the completed installer at **`build/Installer.exe`**.

The batch file fetches verified build dependencies, compiles the Windows and native
Linux/Steam Deck runtimes, and embeds both in the installer. The first build requires
internet access; no prebuilt Steam Deck folder or WSL is needed.
You do not need the game ISO until installation.

For a native Linux build or an explicit prebuilt-runtime override, see the
[Linux build guide](project/lifeline-linux/README.md).

Run `build-installer.bat --no-pause` from a terminal to omit the final key prompt.

<a id="installation"></a>
<img src="docs/images/install.svg" alt="Installation" width="100%">

1. On a Windows PC, run the installer from [Releases](https://github.com/S95Sedan/lifeline/releases)
   or run **`build/Installer.exe`** after building from source.
2. Choose **Windows installation** or **Steam Deck portable folder**.
3. Select your **SLUS-20848 Lifeline ISO**. You can also select your
   **SCPS-15038 Operator's Side ISO** to add Japanese support during setup.
   The border around each disc field turns green when the image verifies. A red border and a
   message identify an invalid image or a disc selected in the wrong field. Choose a writable
   destination and complete the conversion.
4. On Windows, launch **`lifeline.exe`**. For Steam Deck, follow the steps below.

Keep the installed `data/` folder beside the executable. Windows saves and settings
live in `user/` beside it; Linux uses the user-data location below. The installer
converts your disc's resources and movies locally; it does not download game content.

## Japanese language support

To add Japanese audio and spoken commands to a current installation, select just
the **SCPS-15038** image and choose the existing game folder. Setup preserves
saves and settings. Use the same install type originally chosen for that folder.

| Setting | What it changes |
| --- | --- |
| **Options → Display → Text Language** | Switch the menus between English and Japanese. The base installation supports both. The Japanese pack also supplies matching Japanese item and keyword descriptions. |
| **Options → Audio → Voice Language** | Switch dialogue, streamed speech, and movies. New rooms use the selected edition's script where available. |
| **Options → Microphone → Command Language** | Switch recognition for the language you speak. The pack covers 23 compatible contexts, including tutorial practice and the cell door. |

Each setting can be changed independently, including through **Pause → Settings**
during play. In-room voice switching covers verified responses. A cue without a
verified counterpart can be silent after a switch. Unsupported command contexts
use English. The original Japanese release uses English for title confirmations
and tutorial narration.

## Steam Deck

Copy the **entire portable folder** to your Deck. In Desktop Mode, open a terminal
in that folder and run:

```sh
sh ./launch.sh
```

Add `launch.sh` to Steam as a **Non-Steam Game**, use Steam Input's **Gamepad**
template and leave forced Steam Play compatibility off. Launch in **Gaming Mode**
for the Steam overlay. The game runs natively with OpenGL, defaulting to
**fullscreen, 1280 × 800 and Auto aspect**. Resolution changes adjust the internal
rendering size while the display stays fullscreen.

Saves, settings and `launch.log` live in `~/.local/share/Lifeline/` by default.

<a id="controls"></a>
<img src="docs/images/controls.svg" alt="Controls" width="100%">

| Action | Keyboard | Controller |
| --- | --- | --- |
| Navigate menus and panels | **Arrow keys** | **D-pad** |
| Speak | Hold **T**, talk, then release | Hold **RB / R1**, talk, then release |
| Confirm / operate | **Enter** | **A / Cross** |
| Back / close | **Escape** | **B / Circle** |
| Pause | **P** | **Start** |
| Map | **M** | **LB / L1** |
| Items | **I** | **LT / L2** |
| Keywords | **K** | **RT / R2** |

Change bindings in **Options → Controls**. During play, pause and select
**Settings** to adjust controls, display, graphics, audio, or microphone settings.

For movies, hold the configured **Confirm** input for **five seconds**. A progress
bar appears in the bottom-right corner. Release before skipping another movie.

Hold Speak while talking, then release it to submit the command. Speech
recognition runs locally. Conversations and actions can temporarily disable input.
Escape also pauses when no panel has priority and the game allows pausing.

To rebind an action, select its Keyboard or Joystick column in Controls, press
Enter, then use the desired input. Escape cancels capture; Delete clears a binding.
Assigning an input already in use swaps the two assignments. On-screen prompts
follow the saved bindings and the input device you last used.

<a id="settings"></a>

### Settings

Open **Options** from the title screen, or **Pause → Settings** during play.
Changes save immediately. Each page's **Restore Defaults** affects that page.

| Page | Options |
| --- | --- |
| Audio | Playback device, Stereo/Mono output, and separate FMV, Dialogue, and Music volumes. Volume changes play a short preview. |
| Controls | Keyboard, gamepad, and joystick bindings. |
| Display | Windows/desktop Linux: Windowed, Borderless, or Fullscreen. Deck: fullscreen-only. All builds retain resolution, VSync, and 4:3, 16:9, or Auto aspect ratio. |
| Graphics | Quality presets, render scale, FXAA, texture quality/filtering, shadow quality, Off/Low/High reflections, and visual style. |
| Microphone | Recording device, a live Input Level meter, and numeric gain from 0% to 200%. Speak normally to check the level; lower gain if Too Loud appears. |

Windows defaults to Borderless with a centered 4:3 view; Steam Deck defaults
to fullscreen at 1280 × 800 with Auto aspect. Original,
Faithful, Balanced, Modern, and Enhanced visual styles are available. Gameplay
stays paused while using Settings; graphics changes are visible behind the panel.

System default follows the operating system's audio device choice. If a preferred
device is disconnected, the game remembers it and temporarily uses the default.
Changing the microphone or gain cancels the current utterance; release Speak
before recording another command. The Input Level bar measures incoming sound.

Windows settings are stored in `user/config.ini` beside `lifeline.exe`; output
mode and bindings are in `user/menu-settings.txt`. Linux stores these files in
its user-data directory described above. Use the menus to select audio devices.
Close the game before making manual configuration edits.

<a id="credits"></a>
<img src="docs/images/credits.svg" alt="Credits and notices" width="100%">

The native PC reconstruction has been personally 
tested through 100% game completion, including story progression, combat, 
voice-controlled interactions, and optional content.

This is an unofficial project and is not affiliated with or endorsed by the
original game's developers or publishers. Lifeline / Operator's Side, its
characters, artwork, and trademarks belong to their respective owners.
Screenshots illustrate the game and do not change ownership of its content.

Third-party components retain their respective licenses:

- **SDL 3.4.12** — [zlib license](docs/third-party/SDL-LICENSE.txt).
- **FFmpeg 8.1.3** — [LGPL 2.1](docs/third-party/FFmpeg-LGPL-2.1.txt). The installer uses minimal static libraries for local movie conversion.
- **JSON for Modern C++ 3.12.0** — MIT; see the [third-party notices](project/installer/packaging/third-party-notices.txt).

The installer includes the third-party license texts and notices with the
installed program. Build tools retain the licenses in their downloaded archives.

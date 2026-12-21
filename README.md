<div align="center">

<h1><img src="docs/images/banner.png" alt="ClipBoard Dock for OBS: sponsor reads, scripts and notes, docked in OBS" width="100%"></h1>

**Paste your text into OBS, style it how you like, and pin it next to your other docks.**

![Windows](https://img.shields.io/badge/platform-Windows%2010%20%2F%2011-0078D6)
![OBS](https://img.shields.io/badge/OBS%20Studio-tested%20on%2033-302E31)
[![License: GPL v2](https://img.shields.io/badge/license-GPL--2.0-blue)](LICENSE)

### [⬇ Download the latest version](https://github.com/getgolemic/OBS-Clipboard/releases/latest)

<sub>Free. Only download it from this GitHub page.</sub>

<img src="docs/images/obs-with-dock.png" alt="OBS Studio with the ClipBoard dock on the right showing a sponsor read" width="820">

</div>

---

## What it does

- **Named notes.** Keep one for each sponsor, script or list of links, and switch between them from a menu.
- **Your style.** Font, text size, bold, italic, underline, color and alignment, for the selected words or the whole note.
- **A real OBS dock.** Resize it, float it, or pin it anywhere. OBS remembers where you put it.
- **Matches your OBS theme,** dark or light.
- **Lock** a note so you can't change it by accident while you're live.
- **Copy** the selected words, or the whole note, in one click.
- **Clean pastes.** Text arrives without the fonts and colors of the page it came from.
- **Saves by itself** about a second after you stop typing, and keeps a backup of the previous save.
- **57 languages.** The dock uses the language you picked in OBS.

## Screenshots

| Dark (Yami) | Light | Rachni |
|:---:|:---:|:---:|
| <img src="docs/images/dock-dark.png" alt="ClipBoard dock in the dark Yami theme" width="270"> | <img src="docs/images/dock-light.png" alt="ClipBoard dock in the light theme" width="270"> | <img src="docs/images/dock-rachni.png" alt="ClipBoard dock in the Rachni theme" width="270"> |

## Install

1. Close OBS.
2. Download `obs-clipboard-dock-1.0.0-windows-x64.zip` from the [latest release](https://github.com/getgolemic/OBS-Clipboard/releases/latest).
3. Press **Windows + R**, paste this and press Enter:
   ```
   C:\ProgramData\obs-studio
   ```
   Open the `plugins` folder there. If it doesn't exist, create it.
4. Copy the `obs-clipboard-dock` folder from the zip into `plugins`. You should end up with:
   ```
   C:\ProgramData\obs-studio\plugins\obs-clipboard-dock\bin\64bit\obs-clipboard-dock.dll
   C:\ProgramData\obs-studio\plugins\obs-clipboard-dock\data\locale\
   ```
5. Open OBS and turn on **Docks → ClipBoard**.

**To update,** close OBS and replace the `obs-clipboard-dock` folder with the new one. Your notes stay.

## Uninstall

1. Close OBS.
2. Delete `C:\ProgramData\obs-studio\plugins\obs-clipboard-dock`.
3. Your notes are kept in case you come back. To remove them too, delete `%APPDATA%\obs-studio\plugin_config\obs-clipboard-dock`.

## FAQ

<details>
<summary><b>The dock doesn't show up</b></summary>

Look in the **Docks** menu and tick **ClipBoard**. If it isn't in the menu, check that the folders match the ones in step 4. A common mistake is ending up with `obs-clipboard-dock` inside another `obs-clipboard-dock`.
</details>

<details>
<summary><b>Does it survive OBS updates?</b></summary>

Yes, the plugin and your notes sit outside the OBS program folder, so an update doesn't remove them. A big new OBS version can sometimes stop older plugins from loading. If that happens, your notes are safe, and you need a newer version of the plugin.
</details>

<details>
<summary><b>Which OBS versions work?</b></summary>

It's tested on OBS 33.0.3, 64-bit, on Windows. It's built with the OBS 31.1.1 files, so older versions than that are not expected to work. There is no Mac or Linux version.
</details>

<details>
<summary><b>I use portable OBS</b></summary>

Portable OBS uses its own `plugins` folder and a flatter layout. Inside your OBS folder, create `plugins\obs-clipboard-dock`, then put `obs-clipboard-dock.dll` and the `data` folder directly in it.
</details>

<details>
<summary><b>Can my viewers see the dock?</b></summary>

Not in your scenes. They would see it if you capture your whole screen, or the OBS window itself, while the dock is showing.
</details>

<details>
<summary><b>Is there a size limit?</b></summary>

Not one you'll meet with normal notes. The dock asks before a paste over about 2 MB, because OBS can freeze for a few seconds, and refuses one over 32 MB.
</details>

<details>
<summary><b>A translation is wrong</b></summary>

The translations were written with AI and most haven't been checked by native speakers. Corrections are welcome in the [Issues](https://github.com/getgolemic/OBS-Clipboard/issues). The text for each language is in `data/locale`.
</details>

## Privacy and security

The plugin has no account and no tracking, and it doesn't go online. Your notes stay on your PC in a plain, unencrypted file, so don't keep passwords or stream keys in them.

Pasting only brings in text. Pictures and links to files hidden in a note are never opened.

## Building from source

You need Visual Studio 2026 with the C++ tools (CMake is included). In the **Developer PowerShell for VS**, from the repo folder:

```
cmake --preset windows-x64
cmake --build build_x64 --config RelWithDebInfo
cmake --install build_x64 --config RelWithDebInfo --prefix release
```

The first command downloads the OBS and Qt files it needs. The project is based on the [OBS plugin template](https://github.com/obsproject/obs-plugintemplate).

## Help and ideas

Found a bug or want something added? [Open an issue](https://github.com/getgolemic/OBS-Clipboard/issues).

## License

[GPL-2.0](LICENSE), or any later version. Made by Keystar. This is an independent plugin and isn't affiliated with the OBS Project.

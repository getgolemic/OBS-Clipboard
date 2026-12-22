<div align="center">

<img src="docs/images/logo.png" alt="ClipBoard logo" width="110">

# ClipBoard

**Your stream notes, right inside OBS.**

[![Downloads](https://img.shields.io/github/downloads/getgolemic/OBS-Clipboard/total?label=downloads&color=F5B52E)](https://github.com/getgolemic/OBS-Clipboard/releases)
![Windows](https://img.shields.io/badge/platform-Windows%2010%20%2F%2011-0078D6)
![OBS](https://img.shields.io/badge/OBS%20Studio-tested%20on%2033-302E31)
[![License: GPL v2](https://img.shields.io/badge/license-GPL--2.0-blue)](LICENSE)

### [⬇ Download](https://github.com/getgolemic/OBS-Clipboard/releases/latest)

<sub>It's free. Only get it from this page, copies on other sites aren't mine.</sub>

<img src="docs/images/obs-with-dock.png" alt="OBS with the ClipBoard dock on the right, with a list of things to do tonight" width="820">

</div>

---

## What is it?

A dock for OBS where you paste your stuff so it's ready when you need it. A sponsor read, a script, your links, a list of things you always forget to say on stream, whatever.

- One note per sponsor, per game, per anything. Give them names and switch between them
- Change the font, size, colors and all that
- It's a normal OBS dock, so put it where you want, resize it or throw it on your second monitor
- It has a prompter, so you can read a script without scrolling ([more on that below](#prompter))
- There's a lock, so you don't delete half your script mid-stream. It turns red when it's on
- One button copies the whole note (or only the part you selected) if you need it in chat
- Pasting from a website or a Google Doc only keeps the text. No weird fonts or giant titles

It follows your OBS theme and language, and it saves while you type.

| Dark | Light | Rachni |
|:---:|:---:|:---:|
| <img src="docs/images/dock-dark.png" alt="The dock in the dark theme" width="270"> | <img src="docs/images/dock-light.png" alt="The dock in the light theme" width="270"> | <img src="docs/images/dock-rachni.png" alt="The dock in the Rachni theme" width="270"> |

## Prompter

Press the play button next to your note. You get a 3 second countdown, then your text scrolls in big letters while you read. The line you're on stays bright and the rest is dimmed.

<div align="center">
<img src="docs/images/prompter.png" alt="A sponsor script scrolling in the prompter, with the speed and text size controls at the bottom" width="300">
</div>

- Pick your speed in words per minute, from 60 to 260. Each note remembers its own
- Make the text bigger or smaller without changing your note
- Lost your place? Pause it, then scroll or drag the text to where you were

| Key | What it does |
|:---|:---|
| Space | Play or pause |
| Scroll wheel or ↑ ↓ | Faster or slower while it's rolling |
| Home | Back to the top |
| Esc | Back to your notes |

You can also set hotkeys for play/pause, faster, slower and back to top in OBS, under **Settings → Hotkeys**. They have no keys by default, so nothing gets pressed by accident in game.

## Install

1. Close OBS.
2. Get `obs-clipboard-dock-1.1.0-windows-x64-setup.exe` from the [download page](https://github.com/getgolemic/OBS-Clipboard/releases/latest) and run it.
3. Open OBS and click **Docks → ClipBoard**.

Windows might say it doesn't know the publisher. That's because I haven't paid for a signing certificate. If you got the file from this page, click **More info**, then **Run anyway**.

To update, run the new installer. You keep your notes.

## Uninstall

Close OBS, then remove **ClipBoard Dock for OBS** in Windows Settings under **Apps**.

Your notes stay on your PC in case you come back. If you want them gone too, delete `%APPDATA%\obs-studio\plugin_config\obs-clipboard-dock`.

## Questions

<details>
<summary><b>I can't find the dock</b></summary>

Check the **Docks** menu in OBS and click **ClipBoard**. If it's not in the list, close OBS and run the installer again. This file should exist after that:

`C:\ProgramData\obs-studio\plugins\obs-clipboard-dock\bin\64bit\obs-clipboard-dock.dll`
</details>

<details>
<summary><b>What happens when OBS updates?</b></summary>

Nothing, normally. The plugin and your notes aren't in the OBS folder, so an update doesn't touch them. If a big OBS update ever breaks the plugin, your notes are still there and you'll need a new version from this page.
</details>

<details>
<summary><b>Where do my notes go?</b></summary>

Nowhere, they stay on your PC. No account, and the plugin never goes online. It's a normal file and it's not encrypted though, so don't put your passwords or your stream key in there.
</details>

<details>
<summary><b>Can my viewers see my notes?</b></summary>

Only if you're showing your whole screen or the OBS window on stream. Otherwise no.
</details>

<details>
<summary><b>Which OBS do I need?</b></summary>

I tested it on OBS 33.0.3 on Windows. Anything older than 31.1 probably won't work. There's no Mac or Linux version.
</details>

<details>
<summary><b>I use portable OBS</b></summary>

Run the installer first. Then make a `plugins\obs-clipboard-dock` folder inside your portable OBS folder, and copy these two straight into it:

- `C:\ProgramData\obs-studio\plugins\obs-clipboard-dock\bin\64bit\obs-clipboard-dock.dll`
- the `C:\ProgramData\obs-studio\plugins\obs-clipboard-dock\data` folder
</details>

<details>
<summary><b>The translation is wrong in my language</b></summary>

The dock comes in 57 languages, but AI did the translations and most of them haven't been checked by someone who speaks the language. If you spot something off, [tell me](https://github.com/getgolemic/OBS-Clipboard/issues) and I'll fix it.
</details>

## Who made this?

Made by [Keystar](https://www.twitch.tv/keystar_), part of [Golemic](https://github.com/getgolemic). I also made [Gamepad Display](https://github.com/getgolemic/gamepad-display), a controller overlay for OBS.

Found a bug, or there's something you'd want in it? [Open an issue](https://github.com/getgolemic/OBS-Clipboard/issues).

## Build it yourself

You need Visual Studio 2026 with the C++ tools. Open the Developer PowerShell in this folder and run:

```
cmake --preset windows-x64
cmake --build build_x64 --config RelWithDebInfo
cmake --install build_x64 --config RelWithDebInfo --prefix release
```

It's based on the [OBS plugin template](https://github.com/obsproject/obs-plugintemplate).

Free under the [GPL-2.0 license](LICENSE) or later. Not made by or affiliated with the OBS Project.

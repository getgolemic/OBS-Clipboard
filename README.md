<div align="center">

<h1><img src="docs/images/banner.png" alt="ClipBoard, a notes dock for OBS" width="100%"></h1>

A notes dock for OBS. Paste in your sponsor read or your script and it's right there while you're live.

![Windows](https://img.shields.io/badge/platform-Windows%2010%20%2F%2011-0078D6)
![OBS](https://img.shields.io/badge/OBS%20Studio-tested%20on%2033-302E31)
[![License: GPL v2](https://img.shields.io/badge/license-GPL--2.0-blue)](LICENSE)

### [⬇ Download](https://github.com/getgolemic/OBS-Clipboard/releases/latest)

<sub>It's free. Only get it from this page, copies on other sites aren't mine.</sub>

<img src="docs/images/obs-with-dock.png" alt="OBS with the ClipBoard dock on the right, showing a sponsor read" width="820">

</div>

---

## What you can do with it

- Make as many notes as you want and give them names, like one per sponsor
- Change the font, size, color and alignment, or make text bold, italic or underlined
- Move it, resize it or pop it out like any other OBS dock
- Lock a note so you don't delete half your script mid-stream
- Copy the whole note, or just what you selected, with one button
- Paste from a website or a Google Doc and get only the text, not its weird fonts

It uses your OBS theme and your OBS language. Your notes save on their own while you type.

| Dark | Light | Rachni |
|:---:|:---:|:---:|
| <img src="docs/images/dock-dark.png" alt="The dock in the dark theme" width="270"> | <img src="docs/images/dock-light.png" alt="The dock in the light theme" width="270"> | <img src="docs/images/dock-rachni.png" alt="The dock in the Rachni theme" width="270"> |

## Install

1. Close OBS.
2. Get `obs-clipboard-dock-1.0.0-windows-x64-setup.exe` from the [download page](https://github.com/getgolemic/OBS-Clipboard/releases/latest) and run it.
3. Open OBS and click **Docks → ClipBoard**.

Windows might say it doesn't know the publisher. That's because I haven't paid for a signing certificate. If you got the file from this page, click **More info**, then **Run anyway**.

To update, run the new installer. You keep your notes.

<details>
<summary><b>Rather do it by hand?</b></summary>

1. Close OBS.
2. Get `obs-clipboard-dock-1.0.0-windows-x64.zip` from the same page and open it.
3. Press **Windows + R**, paste `C:\ProgramData\obs-studio` and hit Enter.
4. Open the `plugins` folder (make one if it's not there) and drag the `obs-clipboard-dock` folder from the zip into it.
</details>

## Uninstall

Close OBS, then remove **ClipBoard Dock for OBS** in Windows Settings under **Apps**. If you used the zip, delete `C:\ProgramData\obs-studio\plugins\obs-clipboard-dock` instead.

Your notes stay on your PC in case you come back. If you want them gone too, delete `%APPDATA%\obs-studio\plugin_config\obs-clipboard-dock`.

## Questions

<details>
<summary><b>I can't find the dock</b></summary>

Check the **Docks** menu in OBS and click **ClipBoard**. If it's not in the list, the folder is probably in the wrong place. This file should exist:

`C:\ProgramData\obs-studio\plugins\obs-clipboard-dock\bin\64bit\obs-clipboard-dock.dll`
</details>

<details>
<summary><b>What happens when OBS updates?</b></summary>

Nothing, normally. The plugin and your notes aren't in the OBS folder, so an update doesn't touch them. If a big OBS update ever breaks the plugin, your notes are still there and you'll need a new version from this page.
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

Make a `plugins\obs-clipboard-dock` folder inside your OBS folder, and put `obs-clipboard-dock.dll` and the `data` folder from the zip straight in it.
</details>

<details>
<summary><b>The translation is wrong in my language</b></summary>

The dock comes in 57 languages, but AI did the translations and most of them haven't been checked by someone who speaks the language. If you spot something off, [tell me](https://github.com/getgolemic/OBS-Clipboard/issues) and I'll fix it.
</details>

## Your notes are private

They stay on your PC. There's no account and the plugin never goes online. They're saved in a normal file that isn't encrypted though, so don't put passwords or your stream key in there.

## Build it yourself

You need Visual Studio 2026 with the C++ tools. Open the Developer PowerShell in this folder and run:

```
cmake --preset windows-x64
cmake --build build_x64 --config RelWithDebInfo
cmake --install build_x64 --config RelWithDebInfo --prefix release
```

It's based on the [OBS plugin template](https://github.com/obsproject/obs-plugintemplate).

## Bugs and ideas

Something broken, or something missing? [Open an issue](https://github.com/getgolemic/OBS-Clipboard/issues).

Made by Keystar. Free under the [GPL-2.0 license](LICENSE) or later. Not made by or affiliated with the OBS Project.

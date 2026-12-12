# Installing Standup-N-Slap

Download the zip for your system from the project's Releases page and unzip it. It contains:

| Folder or file | What it is |
|---|---|
| `VST3/Standup-N-Slap.vst3` | VST3 plugin (most DAWs) |
| `CLAP/Standup-N-Slap.clap` | CLAP plugin (Bitwig, Reaper, FL Studio, …) |
| `AU/Standup-N-Slap.component` | Audio Unit (macOS only: Logic, GarageBand, MainStage) |
| `Standalone/` | Stand-alone app; no DAW needed, just a MIDI keyboard |
| `Docs/` | Manual, articulation map, beta-testing guide, licence |
| `Demo MIDI/` | MIDI files to try: walking line, rockabilly, ballad, techniques, MPE |

You only need the formats your DAW uses. After copying, restart the DAW or rescan plugins. Standup-N-Slap appears as an **instrument** from the maker "Standup-N-Slap".

---

## Windows (64-bit, Windows 10 or later)

1. Copy `Standup-N-Slap.vst3` (it is a folder) to `C:\Program Files\Common Files\VST3\`.
2. Copy `Standup-N-Slap.clap` to `C:\Program Files\Common Files\CLAP\` (create the folder if it is missing).
3. The stand-alone app (`Standalone\Standup-N-Slap.exe`) runs from anywhere.

The beta is not code-signed. If Windows SmartScreen warns about the stand-alone app, click **More info → Run anyway**. Plugins loaded by a DAW are not affected.

## macOS (11 Big Sur or later; Apple Silicon and Intel)

1. Copy the plugins to your user Library. In Finder, choose **Go → Go to Folder…** and paste each path:

   | Plugin | Folder |
   |---|---|
   | `Standup-N-Slap.component` | `~/Library/Audio/Plug-Ins/Components/` |
   | `Standup-N-Slap.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
   | `Standup-N-Slap.clap` | `~/Library/Audio/Plug-Ins/CLAP/` |

2. Copy `Standup-N-Slap.app` to `Applications` if you want the stand-alone app.

**The beta is not notarised by Apple yet**, so macOS blocks it at first ("cannot be opened" or "is damaged"). Remove the download quarantine once. Open Terminal and paste these lines as they are: they use full paths, so they work from any folder. Each prints nothing when it succeeds, and "No such file" only means you did not install that format.

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Standup-N-Slap.component
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Standup-N-Slap.vst3
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/CLAP/Standup-N-Slap.clap
xattr -dr com.apple.quarantine /Applications/Standup-N-Slap.app
```

For Logic: if the AU does not show up, log out and back in (or run `killall -9 AudioComponentRegistrar`), then open **Logic Pro → Settings → Plug-in Manager** and click **Reset & Rescan Selection**.

## Linux (x86-64, glibc 2.39 or later, e.g. Ubuntu 24.04)

1. Copy the plugins:
   - `Standup-N-Slap.vst3` → `~/.vst3/`
   - `Standup-N-Slap.clap` → `~/.clap/`
2. The stand-alone app is `Standalone/Standup-N-Slap`. It needs ALSA or JACK, plus the usual desktop libraries (freetype, fontconfig, X11).

---

## First steps

Open the plugin and pick **Memphis Slap '54** from the preset menu. Play notes between E1 and G4: the plugin adds the slaps between your notes on the host tempo. Then read the [manual](MANUAL.md), and print the [articulation map](articulation-map.pdf).

## Uninstalling

Delete the files you copied. Standup-N-Slap writes nothing else to your system; its settings live in your DAW projects.

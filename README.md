# gary4juce

**gary v5: yue2, a native stem separator and midi export are now inside the DAW.**

a VST3/AU plugin for musicians who want AI to meet them where they actually
live. for me, that's ableton. for you, it might be fl studio or, if you're
insane, reaper lol

https://thepatch.gumroad.com/l/gary4juce

**latest stable releases:**

- [gary4juce v5.4.0 (windows VST3 + standalone)](https://github.com/betweentwomidnights/gary4juce/releases/tag/v5.4.0)
- [gary4juce v5.3.0-mac (macOS AU/VST3 + standalone)](https://github.com/betweentwomidnights/gary4juce/releases/tag/v5.3.0-mac)

**Linux preview:**

- [gary4juce v5.4.0-linux-preview.1 (x64 + ARM64 VST3 + standalone)](https://github.com/betweentwomidnights/gary4juce/releases/tag/v5.4.0-linux-preview.1)

**recommended local companions:**

- windows: [gary4local v0.10.0](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.10.0)
- Linux (preview): [gary4local v0.10.0 (amd64 + arm64 .deb, or the headless console)](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.10.0)
- macOS (Apple Silicon): [gary4local v0.10.0](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.10.0)

the old MLX/Swift gary4local-mac is retired. its last update,
[v0.4.2](https://github.com/betweentwomidnights/gary-localhost-installer-mac/releases/tag/v0.4.2), should still work with v5.0.8
if you haven't switched yet.

![gary4juce demo](docs/media/gary_v3_readme_720w.gif)

localhost backend source repo:

- [gary4local](https://github.com/betweentwomidnights/gary-localhost-installer), for windows, macOS (Apple Silicon) and Linux
- the retired MLX/Swift [gary4local-mac](https://github.com/betweentwomidnights/gary-localhost-installer-mac)

videos about it here when i can: https://youtube.com/@thepatch_dev

---

## built for musicians

If you just want pure text-to-music, you probably do not need a VST. This
project exists for people who want AI to sit inside the session with them.

gary4juce now gives you **nine AI music models** directly in your DAW:

- **yuey** ([YuE2](https://github.com/multimodal-art-projection/YuE)) - songs with or without lyrics in your tempo and key, remixes of your audio through its own transcription, continuations, and a score you can edit and drag in as MIDI
- **sa3** ([stable-audio-3](https://github.com/stability-ai/stable-audio-3)) - text-to-audio, loops, transforms, continuations, LoRA blending, seed recall, key/BPM-aware prompting
- **gary** ([musicgen](https://github.com/facebookresearch/audiocraft)) - continuation/anti-looper. Extends your audio in creative directions
- **jerry** ([stable-audio-open-small](https://huggingface.co/stabilityai/stable-audio-open-small)) - BPM-aware 12-second loop generation in under a second
- **rc-jerry** ([foundation-1](https://huggingface.co/RoyalCities/Foundation-1)) - BPM and key-aware 4/8-bar loop generation with structured prompt assembly
- **carey** ([ace-step](https://github.com/ace-step/ACE-Step-1.5)) - stem generation, audio continuation, and remix/cover with lyrics and multilingual support
- **ACE Music** ([ACE Music](https://acemusic.ai) v1 Flash) - carey's other sub-tab. songs with or without lyrics, remixes, and continuations from a score or from the audio, with the score back as MIDI
- **terry** ([melodyflow](https://huggingface.co/spaces/facebook/melodyflow)) - audio transformation. Turn your guitar into an orchestra
- **darius** ([magenta-realtime](https://github.com/magenta/magenta-realtime) 3 and 2) - MRT3 accompanies your recording or gary's output: pick the parts (bass, drums, other) and up to four weighted styles, and it renders them to fit. MRT2 plays your midi in the styles you describe. both are offline renders, not live. the old MRT1 continuations are still in their own sub-tab

and one thing that isn't a model you prompt: a **stem separator**, built on
[stems.cpp](https://github.com/betweentwomidnights/stems.cpp), that splits
gary's output or your recording buffer into stems on your own machine. beside it,
**midi transcription** ([dettato](https://github.com/betweentwomidnights/dettato.cpp))
writes down the notes of any of that audio, a part for each instrument and the drums.

Put it on your master, press play, record some audio, and start iterating.

> yuey runs on the remote backend for everyone, and locally through gary4local on Windows, macOS and Linux.

---

## latest update

### v5.4.0 - 12/30

**midi from any audio.** the output, the recording buffer and every stem have a
`midi` handle. click it, and
[dettato](https://github.com/betweentwomidnights/dettato.cpp) writes down a part
for each instrument it hears, and the drums. drag them into your DAW one by one or
all together, at your project's tempo.

install it from `midi transcription...` in the settings menu, 77 to 90 MB. it runs
inside the plugin, with no gary4local and no remote backend. for bass, separate the
stems first: it's a lot more accurate on a bass stem than on the full mix.

**standalone works out the bpm** of the midi, from the output's own tempo or from
the notes. set your DAW to the bpm it shows.

pair it with [gary4local v0.10.0](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.10.0),
the same as v5.3.0.

older release notes now live in [docs/CHANGELOG.md](docs/CHANGELOG.md).

---

## roadmap

- [x] bring local yuey to macOS (gary4local mac v0.4.0)
- [x] unify gary4local into one cross-platform app ([gary4local v0.7.6](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.7.6))
- [x] introduce optional lightweight native stem separator
- [x] pick yuey LoRAs trained or imported in gary4local (v5.0.9, with gary4local v0.7.8). it works, but we're still not happy with the LoRAs we've trained for this model
- [x] run darius locally: MRT3 through gary4local and [mrt.cpp](https://github.com/betweentwomidnights/mrt.cpp) (v5.1.0, with gary4local v0.8.0)
- [x] add ACE Music beside ACE-Step through [acemusic.cpp](https://github.com/betweentwomidnights/acemusic.cpp) (v5.2.0, with gary4local v0.9.0)
- [x] play midi with magenta realtime 2 in darius (v5.3.0, with gary4local v0.10.0)
- [x] get midi from any audio with [dettato.cpp](https://github.com/betweentwomidnights/dettato.cpp) (v5.4.0)

---

## installation

### windows

The Windows release has two downloads: the VST3 ZIP for use in a DAW and the
standalone ZIP for running gary4juce as its own app.

For the VST3:

1. Close your DAW.
2. Use **Extract All** on the ZIP.
3. Choose `C:\Program Files\Common Files\VST3\` as the destination, or extract
   somewhere else and copy the `gary4juce.vst3` folder there.
4. Reopen your DAW and rescan plugins if needed.

You can put the VST3 literally anywhere as long as your DAW scans that
location. `C:\Program Files\Common Files\VST3\` is just the default path most
DAWs already check.

For the standalone app, extract the standalone ZIP anywhere you want to keep
it, then run `gary4juce.exe` from the extracted `gary4juce-standalone` folder.
If Windows reports missing Visual C++ runtime DLLs, run the included,
Microsoft-signed `VC_redist.x64.exe` once and try again. License and source
information for gary4juce lives in the adjacent `Legal` folder.

If permission errors appear, run Command Prompt as admin:

```bat
xcopy "path\to\extracted\gary4juce.vst3" "C:\Program Files\Common Files\VST3\gary4juce.vst3" /E /I /Y
```

LMMS support is not working yet. We did an initial VST2/LV2 compatibility pass
and documented the exact Windows alpha environment here:
[LMMS compatibility notes](docs/lmms-compatibility.md).

### linux (preview)

both gary4juce and [gary4local v0.10.0](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.10.0)
have Ubuntu 24.04 builds for x64 PCs and ARM64 systems such as DGX Spark.
choose the architecture that matches your machine.

for gary4juce, close your DAW, extract the VST3 ZIP and copy the
`gary4juce.vst3` folder into `~/.vst3/`, then rescan. for standalone, extract
the whole `gary4juce-standalone` folder and run `./gary4juce` inside it.

for local generation, install the matching gary4local `.deb` and a Vulkan
runtime through its UI, then download the models you want. see the
[gary4local Linux install guide](https://github.com/betweentwomidnights/gary-localhost-installer/blob/v0.10.0/docs/linux-desktop.md).
GPU drivers, models and backend runtimes are separate downloads.

Linux remains a preview. the gary4local arm64 build has been tested end to end
on a DGX Spark; amd64 has CI checks and still needs real desktop feedback.
gary4juce has a **copy** button beside output for DAWs that can't accept a
plugin drag. built-in stem separation works on Linux too, with Vulkan or CPU
fallback; install its runtime from gary settings. midi transcription installs the
same way, but we haven't used it in a Linux DAW yet. see the
[Linux preview guide](docs/LINUX_PREVIEW.md) for dependencies and testing notes.

### macOS AU/VST3/standalone

The macOS release has separate universal DMGs for AU, VST3, and the standalone
app.

1. Quit your DAW and the standalone app.
2. Open the DMG for the format you want.
3. Drag to the matching folder:
   - `gary4juce.component` -> Components (Audio Unit)
   - `gary4juce.vst3` -> VST3
   - `gary4juce.app` -> Applications
4. Reopen your DAW and rescan if you installed a plugin.

GarageBand and Logic use AU. Ableton, FL, Reaper, Cubase, and Bitwig can use
VST3.

---

## backends

The plugin can use either:

- **remote backend** - self-hosted on a DGX Spark, free for now, limited to the models I have loaded
- **localhost** - your machine, requires GPU, full control

Remote base URL: `https://g4l.thecollabagepatch.com`

### gary4local

Use [gary4local](https://github.com/betweentwomidnights/gary-localhost-installer) for localhost. it's one app on windows, macOS (Apple
Silicon) and Linux, and it manages local runtimes for gary, terry, jerry,
carey, ACE Music, foundation-1, SA3, yuey and darius on all three. windows supports CUDA or
Vulkan, Linux uses Vulkan, and macOS uses Metal. the retired MLX/Swift
[gary4local-mac](https://github.com/betweentwomidnights/gary-localhost-installer-mac) isn't developed anymore.

the [stem separator](#stem-separator) and [midi transcription](#midi-transcription)
aren't among these services. they run inside the plugin, whichever backend you use.

gary4local doesn't have to run on the same computer as your DAW. set
`gary4local host...` in gary settings to the other machine's name or IP; leave
it empty for this computer. the gary4local services only listen on loopback,
so the other machine needs a way in:

- **headless gary4local can open one itself.** type `listen on` in its console,
  then enter the address and pairing token it prints in `gary4local host...`.
  everything goes through one port, 8020, and requests without the token are
  refused. this needs gary4juce v5.0.8 and
  [gary4local v0.7.7](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.7.7)
  or newer, and it's meant for networks you trust. see
  [the LAN listener](https://github.com/betweentwomidnights/gary-localhost-installer/blob/main/control-center/runtime-core/README.md#the-lan-listener).
- **otherwise, bridge the usual ports** with Tailscale or SSH, which also works
  for the desktop app. the headless guide covers
  [both](https://github.com/betweentwomidnights/gary-localhost-installer/blob/main/control-center/runtime-core/README.md#using-gary-from-another-computer).

Recommended hardware:

- 10 GB+ GPU VRAM minimum
- 16 GB+ recommended for heavier local models
- 24 GB+ recommended for the MRT1 darius backend below

### SA3 backend

SA3 can run on the remote backend:

`https://g4l.thecollabagepatch.com/sa3`

or the local gary4local service on Windows, Linux or macOS:

`http://localhost:8006`

Public upstream repo: https://github.com/stability-ai/stable-audio-3

### darius backend

darius's **MRT3** sub-tab runs on the remote backend:

`https://g4l.thecollabagepatch.com/darius`

or the local gary4local service on Windows, Linux or macOS:

`http://localhost:8008`

the **MRT2** sub-tab needs gary4local v0.10.0. it isn't on the remote backend yet.

on the only mac we have to test on, a fanless M4 MacBook Air, renders work but
are slower than the audio they accompany. upstream's
[hardware table](https://github.com/magenta/magenta-realtime#hardware-requirements)
lists which macs run MRT3 in real time.

the **MRT1** sub-tab still needs a separate backend, and it's too heavy to run
alongside the other gary4local services. easiest path: duplicate this Hugging
Face Space:

https://huggingface.co/spaces/thecollabagepatch/magenta-retry

Use an L40s or A100-class runtime. Enter the duplicated Space URL in the MRT1
sub-tab.

Local Docker option:

```bash
git clone https://github.com/betweentwomidnights/magenta-rt
cd magenta-rt
docker build -f Dockerfile.cuda -t magenta-rt .
docker run --gpus all -p 7860:7860 magenta-rt
```

---

## how to use

1. Put gary4juce on your master track, a bus, or any track you want to listen to.
2. Press play in your DAW.
3. Save the recording buffer when you have audio you want a model to react to.
4. Generate, transform, continue, crop, drag, and repeat.
5. Want the notes instead of the audio? Click `midi` on the waveform. See
   [midi transcription](#midi-transcription).

### yuey tab

yuey uses YuE2.

- **create** - a song in your tempo and key, with lyrics or instrumental. by
  default it renders over a chord scaffold straight away; "let yuey plan" lets
  the model compose the whole score first
- **remix** - transcribe your recording into a score and render it again in a
  new style
- **continue** - extend your audio from its score, or from the audio itself

the prompt is shared across all three, so switching sub-tabs keeps what you
typed.

choose `midi` in remix or continue to drop or pick a melody file, a chords file,
or both. `.mid`, `.midi` and saved MIDI Live Clips (`.alc`) are supported. crop
to whole bars and give both lanes the same length; Gary imports the notes,
not the clip's instrument or effects. the guide explains the supported rhythms
and chord shapes.

every render keeps its score: drag it into your DAW as MIDI, or open the score
window to edit it, transpose it, or halve or double the tempo, and render it
again. the score window has the same prompt box and dice, so you can change the
sound without leaving it.

the score is what the render started from. for what's actually in the audio, bass
and drums included, use [midi transcription](#midi-transcription).

full guide: [YUEY.md](docs/YUEY.md)

learn more: https://github.com/multimodal-art-projection/YuE

### jerry tab

The Jerry tab now has three sub-tabs:

#### sa3 - stable-audio-3

- Generate text-to-audio up to 380 seconds on localhost or 240 seconds remotely.
- Toggle loop mode for 4/8/16-bar loop generation.
- Transform either the saved recording buffer or the current output audio.
- Continue either the saved recording buffer or the current output audio.
- Use optional key/scale and automatic DAW BPM prompting.
- Use seed recall for reproducible takes.
- Use LoRA sliders in advanced settings. Sliders default to 0.
- Use dice prompts from the default pool, or from selected LoRA pools when one or more LoRA sliders are above 0.

Full guide: [SA3.md](docs/SA3.md)

#### jerry - stable-audio-open-small

- Generates short loops aligned to your DAW BPM.
- Smart loop mode can bias toward drums or instruments.
- Localhost supports custom finetunes through the model picker.

Learn more: https://huggingface.co/stabilityai/stable-audio-open-small

#### rc-jerry - foundation-1

- Generates 4 or 8 bar loops synced to BPM and key.
- Uses structured prompt assembly through knobs, toggles, and tag controls.
- Randomize builds coherent presets through the backend prompt engine.
- Presets can be saved/loaded as `.f1preset` files.
- Available on remote and in gary4local on windows, macOS (Apple Silicon) and Linux.

Learn more: https://huggingface.co/RoyalCities/Foundation-1

### gary tab

Gary uses MusicGen continuation models.

- Uses the first selected seconds of your recording buffer.
- Generates continuation audio.
- Output can be cropped, continued, retried, or dragged to the DAW timeline.

Model lists are fetched dynamically from the backend, so the menu depends on
what is loaded locally or remotely.

Learn more: https://github.com/facebookresearch/audiocraft

### carey tab

carey has two sub-tabs.

**ACE Music** ([ACE Music](https://acemusic.ai) v1 Flash):

- **create** - a song in your tempo and key, with lyrics or instrumental. "let
  ACE Music plan" has the model compose the score first
- **remix** - turn a recording, gary's output or midi into a score and render it
  again in a new style
- **continue** - from the score, or from up to 240 seconds of audio
- the score window, midi import and midi drag work like they do in the
  [yuey tab](#yuey-tab)
- runs in gary4local (port 8009) or on the remote backend. locally, remixing or
  continuing a recording needs **add audio tools** in gary4local's ACE Music panel

**ACE-Step**:

- **lego** - generate vocals/backing vocals over your audio
- **complete** - extend audio into a full continuation
- **cover** - remix/restyle with caption guidance

there used to be an extract mode here. it's hidden as of v5.0.0 because the
built-in [stem separator](#stem-separator) does that job better.

shared lyrics editor, 50-language support, key/scale/time signature selection,
caption popouts, and LoRA support live here.

for lego mode, regular `acestep-v15-base` is still the safer default if you
don't have a LoRA trained. `xl-base` gets much more interesting when a matching
xl-base LoRA is attached, especially for vocals and backing vocals. some
instrument bleed can happen, but it often fits the source audio anyway.

full guide: [CAREY.md](docs/CAREY.md)

learn more: https://github.com/ace-step/ACE-Step-1.5

### terry tab

- Transforms audio with style presets or custom prompts.
- Can use either the recording buffer or current output audio.
- Undo is available after transforms.

Learn more: https://huggingface.co/spaces/facebook/Melodyflow

### darius tab

**MRT3** ([magenta realtime 3](https://github.com/magenta/magenta-realtime)):

- accompanies your recording or gary's output.
- **parts** picks what it plays: bass, drums, other, any two, or all parts.
- up to four styles with relative weights. the dice roll styles that fit the
  parts you picked.
- **priming** lets it listen to the first 1, 2 or 4 bars before it starts.
  start the source on a downbeat.
- the result lines up with the start of the source. drop it at the same
  position.
- advanced: seed, temperature, top-k, and style, audio and role guidance.
- runs in gary4local or on the remote backend.

**MRT2** ([magenta realtime 2](https://github.com/magenta/magenta-realtime)):

- plays your notes, from midi files or Live clips, one for the melody and one for
  the chords. or darius writes them out from the recording or the output, once
  gary4local's darius has its audio tools.
- up to four styles, each with an automation lane if you want it to change over
  the render.
- **notes** keeps it to yours or lets it join in. **drums** turns its own drums on
  or off.
- **count-in** and **pulse** help it hold your tempo.
- runs in gary4local only.

**MRT1**:

- high-quality 48 kHz continuations.
- style steering with prompts, base model, or custom weights.
- works on the recording buffer or current output audio.
- requires a separate backend.

Learn more: https://github.com/magenta/magenta-realtime

### stem separator

this one isn't a tab. it's a `stems` handle at the bottom right of the output
waveform, and of the recording buffer once it has audio. it stays dimmed until
you've installed the runtime and at least one model. click it then and it opens
the stem separator settings, which also live in the settings menu under
`stem separator...`. the
runtime is small (about 19 MB on windows, 6 MB on mac). the models download
from Hugging Face.

- stems attaches to the right in compact layout. in wide layout, it uses the
  model area until you close it, keeping the window the same width.
- pick a model, press separate. every stem gets its own waveform you can play,
  pause and seek.
- drag the stems you want into your DAW. only a stem you drag out is kept. the
  rest are deleted when you close the stems panel.
- drop a stem on the recording buffer to replace what's in it. that's how you
  pull the drums out of something you dragged in from the DAW.
- with `mdx23c_drumsep` downloaded, a drums stem gets a `split kit` button that
  splits it into kick, snare, toms, hi-hat, ride and crash, right there in the
  panel. pick DrumSep from the menu to split the audio itself instead, which is
  what you want for a drum loop. a `from` menu beside it switches between the
  two.
- click `midi` on a stem to get its notes, with dettato installed. it's the best way
  to transcribe a bass line. see [midi transcription](#midi-transcription).
- it's disabled while a generation is running.

you can now drop or pick up to ten minutes of audio into the recording buffer,
regardless of the selected model or local/remote connection, then separate the
whole track. larger files open the selection window so you can choose a section
up to ten minutes. double-click the buffer to select a shorter section for
generation: the window opens at the active model's input limit, and the handles
cannot stretch past it (30 seconds on Terry; 380 on local SA3/Carey or 240 remotely).
an orange hint shows when the buffer exceeds the selected model's
input limit; oversized requests are stopped before upload. importing a full
track does not raise a generator's duration limit.

the buffer grows for long imports when needed; live recording keeps its existing
five-minute limit. separation still computes all the model's stems. none of
the models gets faster from choosing fewer outputs.

it runs on the GPU by default (Vulkan on windows, so NVIDIA, AMD and Intel all
work, and Metal on apple silicon), with a toggle for the CPU. on the CPU,
htdemucs and the UVR cleanup models are the ones to use. the RoFormers are much
slower there, and DrumSep runs at about a tenth of realtime. intel macs are CPU
only.

| model | stems | download |
|---|---|---|
| **stems** | | |
| `htdemucs` | drums, bass, other, vocals | 100 MB |
| `htdemucs_6s` | drums, bass, other, vocals, guitar, piano | 71 MB |
| `htdemucs_ft` | same four as htdemucs, best quality, about 4x slower | 401 MB |
| **vocals and instrumental** | | |
| `mel_band_roformer_kim` | vocals, instrumental | 436 MB |
| `bs_roformer_viperx_317` | vocals, instrumental | 610 MB |
| `mdx_net_kim_vocal_2` | vocals, instrumental; small and quick | 64 MB |
| **noise, echo and reverb** | | |
| `uvr_denoise` | noise, denoised | 121 MB |
| `uvr_denoise_lite` | noise, denoised; smaller and quicker | 17 MB |
| `uvr_deecho_normal` | no_echo, echo | 121 MB |
| `uvr_deecho_aggressive` | echo, no_echo; removes more | 121 MB |
| `uvr_deecho_dereverb` | no_reverb, reverb; echo and reverb together | 213 MB |
| `bs_roformer_dereverb_room` | noreverb, reverb; for vocals recorded in a room | 112 MB |
| **drum kit** | | |
| `mdx23c_drumsep` | kick, snare, toms, hh, ride, crash; feed it drums | 417 MB |

the cleanup models each give you both halves, the clean audio and what was
taken out of it, so you can keep either. the two de-echo models list them in
opposite orders because that's how UVR trained them.

`htdemucs` is the default. `bs_roformer_viperx_317`, `mdx_net_kim_vocal_2`,
`mdx23c_drumsep` and the five `uvr_` models have no license upstream, and
`bs_roformer_dereverb_room` is GPL-3.0, so check the [license section](#license)
before you use them for anything beyond your own sessions.

learn more: https://github.com/betweentwomidnights/stems.cpp

### midi transcription

every waveform with audio has a `midi` handle at its top left: the output, the
saved recording buffer, and each stem in the stems panel. it's dimmed until you've
installed dettato from `midi transcription...` in the settings menu (77 to 90 MB
with its model). it runs inside the plugin, so no gary4local is needed.

- click it, and a small panel lists the parts dettato heard, with their notes
  drawn. drag one into your DAW, or `everything` for all of them, a midi file for
  each part.
- the notes stay where they were played. the files are written at your project's
  tempo, so they line up with the audio when both start at the same place.
- the standalone app has no project, so its panel has a bpm of its own: the one
  the output was made at, or the one it hears in the notes. set your DAW to the
  same bpm. if it heard half or double the tempo, press `x2` or `1/2`, or
  double-click the bpm to type one.
- on a stem, dettato knows what it's listening to. a bass stem becomes one bass
  line with its octaves checked, a drums stem only drums. for bass that's a lot
  more accurate than transcribing the full mix, so separate it first.
- an output that yuey or ACE Music rendered from a score keeps its midi. with
  dettato installed the handle becomes a menu: the score it was rendered from, or
  `dettato` for what's in the audio. the score is called `sheetsage2` when it was
  transcribed from your audio, and `yuey's score` or `ACE Music's score` when the
  model wrote it. dragging the handle itself still takes the score's midi.
- velocities are real for drums. for everything else they say how sure dettato is
  of a note, because it doesn't hear loudness.

it uses a dedicated GPU if you have one, Metal on Apple Silicon, and the CPU
otherwise. the first run on a GPU can take 20 seconds or more while the driver gets
ready. after that a 40 second clip takes about 3 on an RTX 5070 laptop.

learn more: https://github.com/betweentwomidnights/dettato.cpp

---

## building from source

Requirements:

- JUCE 8.0.8
- Visual Studio 2022 on Windows
- Xcode on macOS

Steps:

1. Open `gary4juce.jucer` in Projucer.
2. Save the project to regenerate build files.
3. Open the generated IDE project.
4. Build release configuration.

Linux uses the shared source with a separate CMake build. See the
[Linux preview build instructions](docs/LINUX_PREVIEW.md) for x64/ARM64 dependencies,
builds and regression checks. Windows and macOS continue to use Projucer.

Maintainers: see the [release checklist](docs/RELEASING.md) for packaging and
verification.

---

## community

**discord:** https://discord.gg/VECkyXEnAd

**musicgen community:** https://discord.gg/Mxd3nYQre9

**email:** kev@thecollabagepatch.com

**twitter/x:** https://twitter.com/@thepatch_kev

---

## credits

- **stable-audio-3:** Stability AI ([repo](https://github.com/stability-ai/stable-audio-3))
- **underfit:** dadabots ([repo](https://github.com/dada-bots/underfit))
- **musicgen:** Meta AI / Audiocraft team
- **stable-audio-open-small:** Stability AI
- **foundation-1:** RoyalCities ([model](https://huggingface.co/RoyalCities/Foundation-1), [tools](https://github.com/RoyalCities/RC-stable-audio-tools))
- **ace-step:** ACE-Step team ([repo](https://github.com/ace-step/ACE-Step-1.5))
- [ACE Music](https://acemusic.ai) v1 Flash: TimeDomain ([model](https://huggingface.co/ACE-Music/ACE-Music-V1-Flash))
- **melodyflow:** Meta AI / Audiocraft team
- **magenta-realtime:** Google Magenta team
- **stems.cpp:** tinycrops ([repo](https://github.com/betweentwomidnights/stems.cpp)), the native runtime behind the stem separator
- **dettato:** kobimusic ([model](https://huggingface.co/kobimusic/dettato-gguf)) and hidude562 ([dettato.cpp](https://github.com/hidude562/dettato.cpp), which [our fork](https://github.com/betweentwomidnights/dettato.cpp) builds on), the midi transcription
- **htdemucs:** Meta AI ([demucs](https://github.com/facebookresearch/demucs))
- **mel-band-roformer:** KimberleyJSN ([model](https://huggingface.co/KimberleyJSN/melbandroformer))
- **bs-roformer ep_317:** viperx, released through the UVR model repo
- **JUCE:** JUCE framework
- **community finetunes:** lyra, vanya, hoenn, CZ-84, and everyone contributing models

Special thanks to Zach and the guys at Stability for letting me be part of the
Stable Audio 3 beta while this integration came together.

---

## license

The source code and other original material in this repository, including
earlier gary4juce versions authored by the copyright holder, are free software
licensed under the
[GNU Affero General Public License v3.0 only](LICENSE) (`AGPL-3.0-only`).
You may use, study, modify, and redistribute that material under the license.
Redistribution and network use of modified versions are subject to the AGPLv3's
notice and Corresponding Source requirements.

Copyright (C) 2025-2026 Kevin Griffing.
Developed and published by the collabage patch, inc.

This project is built with JUCE 8.0.8 under JUCE's AGPLv3 option. See
[Third-Party Notices](THIRD_PARTY_NOTICES.md) for the pinned JUCE source and
license information.

This license statement is limited to this repository. It does not set the
license for the separate gary4local applications or installers, model weights,
hosted services, or any other separately distributed part of the broader Gary
ecosystem. Consult each project's own license before using or redistributing it.

The AI models and backend services used with gary4juce are separate works and
are not included in this repository. Code and model weights may use different
licenses:

- stable-audio-3: [MIT code](https://github.com/stability-ai/stable-audio-3);
  weights use the Stability AI Community License
- musicgen: [MIT code and CC-BY-NC-4.0 weights](https://github.com/facebookresearch/audiocraft#license)
- stable-audio-open-small:
  [Stability AI Community License](https://huggingface.co/stabilityai/stable-audio-open-small)
- foundation-1:
  [Stability AI Community License](https://huggingface.co/RoyalCities/Foundation-1)
- ace-step 1.5: [MIT](https://github.com/ace-step/ACE-Step-1.5)
- [ACE Music](https://acemusic.ai) v1 Flash:
  [Community License](https://huggingface.co/ACE-Music/ACE-Music-V1-Flash/blob/main/LICENSE)
- melodyflow:
  [MIT code and CC-BY-NC-4.0 weights](https://huggingface.co/facebook/melodyflow-t24-30secs)
- magenta-realtime: [Apache-2.0 code](https://github.com/magenta/magenta-realtime);
  model-weight terms depend on the selected version
- stems.cpp: [MIT](https://github.com/betweentwomidnights/stems.cpp/blob/main/LICENSE)
- dettato: [Apache-2.0](https://huggingface.co/kobimusic/dettato-gguf). some of the
  music it was trained on was shared for non-commercial use
- htdemucs: [MIT](https://huggingface.co/thepatch/htdemucs-GGUF) (Meta)
- mel-band-roformer (Kim): [MIT](https://huggingface.co/thepatch/mel-band-roformer-kim-GGUF)
- bs-roformer viperx ep_317: no license upstream. it's
  [published as "other"](https://huggingface.co/thepatch/bs-roformer-viperx-317-GGUF)
  with a notice saying so. treat it as unlicensed.

Always consult the exact upstream code and model version before commercial use
or redistribution.

---

## support the project

If gary4juce is useful to you:

- share your creations and tag `@thepatch_kev`
- contribute finetunes to the community
- help improve docs
- Gumroad: https://thepatch.gumroad.com/l/gary4juce (this is one of the only ways to support the project monetarily rn...working on some easier paths like github sponsors)

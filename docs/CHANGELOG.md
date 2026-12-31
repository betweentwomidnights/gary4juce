# gary4juce changelog

release history for gary4juce. the README keeps the current release notes near
the top so it does not turn into a museum hallway.

## v5.4.0 - 12/30

midi from any audio. the output, the recording buffer and every stem have a `midi`
handle now. click it and
[dettato](https://github.com/betweentwomidnights/dettato.cpp) writes down what it
hears, a part for each instrument and the drums. drag the parts into your DAW one
by one, or `everything` for a track each. they're written at your project's tempo,
so they line up with the audio.

install it from `midi transcription...` in the settings menu, 77 to 90 MB with its
model. it runs inside the plugin on Windows, macOS and Linux, with no gary4local
and no remote backend. it uses a GPU if you have one and the CPU if you don't.

for bass, separate the stems first. dettato knows a bass stem is one bass line, so
it checks the octaves, and that's a lot more accurate than the full mix. a drums
stem gets only drums.

when yuey or ACE Music rendered the output from a score, the handle offers both:
`sheetsage2` for the melody and chords it started from, `dettato` for what's in
the audio. dragging the handle itself still takes the score's midi.

the standalone app has no project to take a tempo from, so the panel works out the
bpm: the one the output was made at, or the one it hears in the notes. set your DAW
to the same. if it heard half or double, press `x2` or `1/2`, or type your own. see
[midi transcription](../README.md#midi-transcription).

no gary4local update this time. v0.10.0 is still the one to pair with.

## v5.3.0 - 12/29

darius plays your midi. a third sub-tab, **MRT2**, runs
[magenta realtime 2](https://github.com/magenta/magenta-realtime) in
[gary4local v0.10.0](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.10.0)
through [mrt.cpp](https://github.com/betweentwomidnights/mrt.cpp). MRT3 listens to
audio and accompanies it. MRT2 plays the notes you give it, in the styles you
describe.

the notes come from midi files or Live clips, one for the melody and one for the
chords. render them together as one performance, or each alone with its own styles
for two parts you can mix. or pick **recording** or **output**, and darius writes
the melody and chords out first. that needs **add audio tools** in gary4local's
darius panel.

each style can have an automation lane, in the same panel SA3's LoRA strengths
use, so you can fade one style into another or switch on a bar.

**notes** decides whether MRT2 sticks to your notes or joins in with its own, and
**drums** turns its drums on or off. it plays its own drums, not a pattern of
yours. **count-in** has it hear a few bars of drums first to get the tempo, which
aren't in the output. **pulse** strikes held notes again on the beat, for long
chords that drift off your tempo.

MRT2 only runs in gary4local for now. the remote backend doesn't have it yet. to
play it live instead,
[MRT2Keys](https://github.com/betweentwomidnights/mrt.cpp/releases/tag/mrtiplug2-v0.8.0)
is a VST3 instrument with the same model.

the score window that yuey and ACE Music share can change a score's meter. **4/4**
and **6/8** work in both, and **7/8** in ACE Music. the button for the meter
you're in lights up, and the line above says how many bars and what tempo came
out. each button starts from the score as it was before the first one, so you can
try them all without wearing it down, and undo goes back. **+ bass line** writes a
part that helps ACE Music stay in 6/8. the buttons only show up when the server
has them: gary4local v0.10.0, or the remote backend.

7/8 takes some patience. the transcriber never writes 7/8, so a song in seven
arrives in 3/4 or 4/4. press **7/8** and the bar lines move to where they belong.
ACE Music holds it best between about 90 and 120 bpm, and sometimes slips anyway,
so try another seed. it needs a whole tempo to stay in seven, so 7/8 rounds to the
nearest half bpm and tells you when that moves it off your project's tempo.

rendering an edited score keeps the edit's tempo now instead of going back to the
project's.

jerry never sends the pingpong sampler with a stable audio open small finetune
anymore. on a fresh instance it could pick the finetune and then keep the standard
model's sampler, which made the finetune sound worse than it should. projects
saved that way are fixed when you open them.

pair it with gary4local v0.10.0.

## v5.2.0 - 12/22

carey has a second model. the carey tab splits into two sub-tabs: **ACE-Step** is
everything carey already did, and **ACE Music** runs
[ACE Music](https://acemusic.ai) v1 Flash, either in
[gary4local v0.9.0](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.9.0)
through [acemusic.cpp](https://github.com/betweentwomidnights/acemusic.cpp) on
port 8009, or on the remote backend when gary4local isn't running.

the ACE Music tab works like yuey's, because it's the same interface. **create**
makes a song in your tempo and key, with lyrics or instrumental. by default gary
writes a chord scaffold and it renders straight away; **let ACE Music plan** has
the model compose the score first, which is freer and slower. **remix** turns
your recording, gary's output or your own midi into a score and renders it again
in a new style. **continue** extends a recording from its score, or from the
audio itself.

when a render has a score you get it back, with the same score window as yuey:
edit it, transpose it, halve or double the tempo, render it again, or drag it
into your DAW as midi. ACE Music's scores keep your project's decimal tempo where
yuey's round it.

audio continuation keeps up to 240 seconds of your source, and no score comes
back with it. gary asks the server what it accepts before each render, so an
older gary4local says its own limit instead of failing halfway.

length is either a number of bars or **let ACE Music choose**, up to the natural
length set in gary4local: 120 seconds unless you raise it. on continue, that
total includes the source.

the dice have 105 prompts, split by the instrumental toggle. most are adapted
from ACE Music's own Apache-2.0 examples, credited in
[THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md). ACE Music doesn't take LoRAs
here and has no advanced fold.

remixing or continuing a recording needs ACE Music's audio tools, a separate
download in gary4local. without them gary points you to **add audio tools**
instead of showing you the server's error.

lyrics, their language, the audio source and your midi files are shared between
ACE-Step, ACE Music and yuey, so you can try the same idea on all three. the
ACE Music and yuey boxes show placeholder text now. the shared text box had been
storing it without ever drawing it.

pair it with gary4local v0.9.0.

## v5.1.0 - 12/15

darius renders accompaniment now. the darius tab splits into two sub-tabs. **MRT3** runs
[magenta realtime 3](https://github.com/magenta/magenta-realtime), google's
audio-to-audio model, either in
[gary4local v0.8.0](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.8.0)
through [mrt.cpp](https://github.com/betweentwomidnights/mrt.cpp) on port 8008,
or on the remote backend at `https://g4l.thecollabagepatch.com/darius` when
gary4local isn't running. **MRT1** is the darius tab you already had, still
pointed at the backend you set up yourself.

MRT3 accompanies your recording or gary's output. **parts** picks what it plays:
bass, drums, other, any two of them, or all three. **priming** lets it listen to
the first 1, 2 or 4 bars once before it renders from the start, so start the
source on a downbeat. the result lines up with the start of the source, so drop
it at the same position. up to four style rows steer it, each with a relative
weight; empty rows and zero weights are skipped.

the dice used MRT1's prompt generator at first, which ignores the part, so drums
could roll a saxophone. they now use MRTIPlug2Demo's suggestion list:
instruments are offered only for the parts MRT3 is playing, moods and genres fit
any part, each row cycles instrument, mood and genre, and a roll prefers a style
no other row is using. MRT1 keeps its own generator.

the advanced fold has a seed, with the same `use seed` toggle as the other tabs,
plus temperature, top-k, and style, audio and role guidance. **defaults**
returns them to MRT3's recommended values. they need a darius from mrt.cpp
v0.2.0 or later, which gary4local v0.8.0 is.

while a render runs, the tab shows its progress from darius's own `/health`
reports. gary4local can cap how much of a long source darius accompanies
(**longest render** in its darius panel, 600 seconds unless you lower it); when
a render hits that cap, gary says how many seconds it accompanied.

every tab's action buttons now stay in view below a scrolling panel, so a long
panel no longer pushes **generate** off the bottom of a short window.

if you'd rather jam live than render,
[MRTIPlug2](https://github.com/betweentwomidnights/mrt.cpp/releases/tag/mrtiplug2-v0.6.0)
is a VST3 and standalone app that plays along with your input in real time
through gary4local's darius.

recommended with gary4local v0.8.0.

## v5.0.9 - 12/01

yuey takes LoRAs. a `use lora` toggle in the yuey tab, shared by create, remix
and continue the way the prompt and seed are, opens a dropdown of the styles
gary4local has trained or imported, with a strength slider. the list comes from
yuey's own `/loras` and shows only styles: yuey's built-in instrumental and
real-audio adapters stay hidden. audio continuation can't take a style, so the
toggle greys out there. a style trained on top of yuey's instrumental adapter
makes the job instrumental and locks the instrumental toggle, because yuey
refuses lyrics with it. any other style leaves lyrics to you.

the dice roll a style's own prompts, without its trigger word. training puts the
trigger at the front of every caption, and the dice used to roll those captions
as they were, so `billie. lo-fi hip hop.` landed in the prompt field. now they
roll `lo-fi hip hop.`. the trigger stays yours to type, and typing it pulls the
style out further when you want that. gary never adds it for you. older styles
whose captions also carry "Instrumental music." lose that too. the trigger only
comes off as a whole word at the start, so a style triggered by `kev` leaves
"kevlar tones" alone.

the yuey tab has an advanced fold, like carey's, with yuey's sampling settings:
temperature, top-p, top-k, repetition, decoder steps and cfg, plus the score
planner's own temperature, top-p and top-k while yuey writes the score, which is
create with `let yuey plan` and score continuation. `yuey default` is the
server's own sampling. balanced, focused and exploratory are the three profiles
the sv-billie YuE2 LoRA's card recommends, and they use its 100 decoder steps
against yuey's 32, so they take longer. moving a slider makes the profile
`custom`. gary only sends the settings you moved, so yuey keeps its own defaults
for the rest, including the guidance it uses when there's no score. the score
settings need the yuey in gary4local v0.7.8; an older one ignores them and
plans as before. every setting, and whether the fold is open, is saved with the
session.

the built-in stem separator moves to stems.cpp v0.1.9 on every platform, from
v0.1.5 on Windows and macOS and v0.1.7 on Linux, and gary settings > stem
separator offers the update. separation itself didn't change: the same models
and the same C ABI on a newer ggml. on Windows the runtime now carries its own
Visual C++ runtime. on macOS it ships precompiled Metal libraries beside
`libstems.dylib`, so Metal no longer compiles its shaders every time the runtime
starts, which on an M4 MacBook Air was most of a cold start.

pair it with gary4local v0.7.8, which trains yuey styles and imports them.

## v5.0.8 - 11/25

`gary4local host...` takes an optional pairing token. headless gary4local can
open a listener to your network (`listen on` in Gary) that prints one; with
the host set to that machine and its token entered, every service goes through
the listener's one port, 8020, so you don't need Tailscale or an SSH tunnel on a
trusted network. without a token nothing changes: this computer, and other
machines over Tailscale or SSH, use the usual service ports. the token stays in
gary's preferences, never in a DAW project, and is only sent to that listener.
if the listener refuses it, gary says so instead of showing the services as
offline.

the host field accepts the address exactly as Gary prints it, with `:8020` on
the end. any other port is still refused. while the listener answers but
nothing has been started on that machine yet, the status line reads `paired`
and names the host, instead of `disconnected` as if pairing had failed. the
refused-token and bad-host popups use gary's colors now.

yuey won't upload a source it can't continue. gary4local v0.7.7's yuey holds a
continuation to its natural length as a whole, the source plus what it adds,
so continuing an output that's already a couple of minutes long used to run
for ten minutes, and now gets refused. gary reads that limit from yuey before
uploading, and an over-long source gets a popup saying how long it is, what the
limit is and what to crop. a remix is as long as its source, so its source is
held to the whole natural length. on gary4local the limit is yuey's natural
length setting. when yuey does refuse a request, gary shows yuey's reason
instead of `yuey submit failed (HTTP 400)`.

pair every platform with
[gary4local v0.7.7](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.7.7).

## v5.0.7 - 11/24

macOS builds from main now, like Windows and Linux. the macOS differences are
guarded in the source: the standalone's Dock icon, the `stable-mac.json` update
feed and the infinite tail that keeps GarageBand's master track processing.
local mode on a Mac pairs with the unified
[gary4local v0.7.6](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.7.6),
which replaces gary4local-mac. the old app's localhost code (sampler profiles,
`request_id` polling, the saomlx finetune section and MLX quantization) is
gone, so local jerry doesn't work against gary4local-mac v0.4.1. gary4local
v0.7.6 needs an Apple Silicon Mac; the plugin stays universal, and Intel Macs
can still use the remote backend.

output shows as playing once the host has actually rendered it, not as soon as
you press play. if no audio callback arrives, gary shows a hint (on macOS, the
GarageBand master-track one). previewing a stem or playing the saved buffer
cancels an output play that's still waiting for the host, so a callback for
the new source can't light up output's play button or move its cursor.

local mode can reach gary4local on another machine. the new `gary4local
host...` setting takes a hostname or IP; empty keeps this computer. it's a
machine preference, not DAW project state, and changing it rechecks services
and LoRAs like a backend switch.

localhost connection errors for gary, terry and jerry point at gary4local
instead of Docker Compose.

built-in stem separation is available on Linux x64 and ARM64. the settings
panel installs the pinned stems.cpp v0.1.7 core and Vulkan packages, with CPU
fallback when no supported GPU is available. models remain separate downloads.
the Linux runtime targets Ubuntu 24.04; real GPU and DAW validation is still
needed.

pair every platform with
[gary4local v0.7.6](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.7.6).

## v5.0.6 - 11/18

Windows and Linux now build from the same source on main. Linux keeps host
keyboard focus, copy-only audio drags and the export-copy fallback for Bitwig
and file-manager workflows. Windows and macOS keep their existing Projucer
settings and drag behavior. Linux builds read the native version from the
shared project file; its preview updater stays separate from the Windows and
macOS stable feeds.

the stems separator attaches beside the compact editor. in wide mode it uses
the model column until you close it, keeping the window the same width.
six-stem results scroll inside the panel. opening stems keeps automation
settings, and closing it restores the automation panel. storage, error and
other editor popups use gary's black/red palette. built-in stem separation
still needs a pinned runtime before it can run on Linux.

embedded WAV and FLAC generation records use compact JSON, so metadata viewers
don't turn indentation and line breaks into large gaps. prompts, lyrics and
SA3 automation curves keep their values. separate JSON exports stay formatted
for reading. FLAC puts the complete record in matching `COMMENT` and
`DESCRIPTION` fields so tag editors and Windows Comments can show it.

pair the Windows and Linux builds with
[gary4local v0.7.4](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.7.4).
that release includes the Windows installer and Ubuntu 24.04 `.deb` packages
for amd64 and arm64; Linux remains a preview.

## v5.0.5-linux-preview.1 - Linux desktop refresh

merge main through v5.0.5 into the old Linux branch, retaining host keyboard
focus, copy-only external audio drags and the Bitwig export-copy fallback.
the copy path now uses the current storage, WAV/FLAC and generation-details
settings. native Ubuntu 24.04 builds are prepared for x64 and ARM64; a dedicated
Linux preview updater uses the full preview version. built-in stems remain
unavailable until a Linux runtime is pinned. real desktop/DAW and GPU generation
testing is still needed. see [Linux preview](LINUX_PREVIEW.md).

## v5.0.5 - embedded generation details

audio storage now lets you choose off, a matching JSON file, or embedded audio
tags for dragged WAV and FLAC files. both metadata modes keep the successful
render's model, reported seed, prompt, supplied lyrics and request settings.
embedded mode carries those details inside the audio file without creating an
export JSON. WAV uses RIFF comments and ID3 tags; FLAC uses Vorbis comments.

lyrics retain line breaks and Unicode. crops keep the source render's details
and edit history, and untracked audio is marked as having unavailable generation
details. tagging preserves the WAV audio bytes and the FLAC export's encoded
frames. tag visibility varies by audio app; Explorer may expose only some
fields. the setting still defaults to off, and an existing enabled JSON
preference stays on JSON after upgrading.

pair this Windows release with gary4local v0.7.3.

## v5.0.4 - SA3 LoRA automation lanes

SA3 has an automation panel beside the editor, with a lane for each active
LoRA. draw how strongly each LoRA acts across the output, snap points to the
beat, half bar or bar, and give each lane its own prompt. its dice draw from
that LoRA's own prompt pool. a drawn curve replaces the fixed strength slider.

the blend slider has four stops from smooth to responsive, changing how many
denoising steps the lanes share. generate, transform and continue all send the
curves; continuations read them from where the source audio ends. the panel
follows output playback, and its curves, prompts, snap and blend settings
are saved with the editor state. the window widens while it is open and uses
the compact layout if the wide layout and panel would not fit on screen.

a backend must report lane support. local SA3 also needs gary4local v0.7.1,
whose adapter forwards the curves, and sa3.cpp v0.2.3. older runtimes are
refused rather than silently ignoring automation; the capability check runs
again when the local server changes. update gary4local and press
`update all runtimes` before using lanes on localhost.

## v5.0.3 - generation details

gary's model dropdown stays current as local models are downloaded or removed.

audio storage has an optional generation-details setting. dragged audio keeps
its timestamped filename, with a matching JSON file for the model, seed, prompt
and request settings. those details come from the render that actually reached
disk, not whichever controls are showing when you drag. crops retain the source
render's details and record the retained range; Terry's undo restores the source
provenance when it's known. WAV and FLAC exports both carry the sidecar.

first handed to Kostas as a Windows preview alongside gary4local-rocm
v0.7.0-rocm.1, then promoted unchanged alongside gary4local v0.7.0. stems.cpp
stays pinned to v0.1.5; its v0.1.6 runtime update is held for the next release.

## v5.0.2 - Carey on ace-server

v5.0.2-rc.1 as a stable release, paired with gary4local v0.6.0, where Carey
moves to acestep.cpp. the plugin is the same build as the preview below:
Carey's tabs use ace-server's job API on localhost and on the remote backend,
the new generate tab makes audio from a caption, and the saved recording keeps
its own waveform lane while an unsaved take is present.

local Carey needs the C++ runtime: press `migrate runtime` on Carey in
gary4local v0.6.0 before using it on localhost. this plugin doesn't speak
Python Carey's API anymore. the remote backend serves both APIs, so an older
plugin keeps working there.

## v5.0.2-rc.1 - Carey on ace-server

Carey's tabs use ace-server's job API on both localhost and the remote
backend. the new generate tab makes audio from a caption; continue extends
the recording, cover reworks it, lego adds a stem, extract pulls a stem out,
and complete arranges other tracks around the recording. lego and complete
are still hit or miss, and their tabs say so. model size lives in each tab's
advanced settings on localhost, where you can choose 2B or XL; the remote
backend serves XL, so it doesn't show that choice. model and LoRA choices,
progress, cancellation and adapter captions follow the new server contract.

the saved recording buffer now has its own waveform lane while an unsaved
recording is present. playback and stem separation use the saved buffer, and
opening a file restores it there too. recording after a save marks the new
audio as unsaved from the first sample, with its lane and label shown right
away.

pair this Windows preview with gary4local-rocm v0.6.0-rocm.1 for native Carey
and its LoRA training. the remote backend keeps the legacy API alongside the
new one for older plugins. local Carey needs the C++ migration in the paired
gary4local build. the plugin reports version 5.0.2; the release tag identifies
this preview.

## v5.0.1 - cleanup models and drum kits

the stem separator moves to stems.cpp v0.1.5 and gets eight more models:
UVR's DeNoise and DeNoise Lite, De-Echo Normal and Aggressive, and
DeEcho-DeReverb; anvuew's room dereverb for vocals recorded in a room;
Kim_Vocal_2, a small and quick vocal splitter; and DrumSep, which splits drums
into kick, snare, toms, hi-hat, ride and crash. each downloads from Hugging
Face in the stem separator settings and is checked against a pinned hash. the
cleanup models give you both halves, the clean audio and what was taken out.
the settings list and the popup's model menu are grouped by what a model is
for, and the list scrolls. thanks to kostas
([@tsigoulas](https://github.com/tsigoulas)) for asking for these and checking
them against UVR5.

DrumSep is made for drums. after a separation with htdemucs, the drums stem
gets a `split kit` button that splits it in place. picking DrumSep from the
menu splits the audio itself, which is the one for a drum loop, and a `from`
menu switches between the two.

the `stems` handle shows on every waveform with audio now, not only after
setup. until the runtime and a model are installed it's dimmed, its tooltip
says what's missing, and clicking it opens the stem separator settings. the
settings window is titled "gary settings > stem separator", so you know where
to find it again.

the runtime from v5.0.0 (stems.cpp v0.1.2) can't load the new models. the
stems handle and the settings panel both offer to update it.

jerry on localhost follows gary4local's new C++ jerry service. the model
dropdown lists the base model and the finetunes you've downloaded in
gary4local, the same way it lists the remote backend's, so the localhost-only
`+` section for adding a Hugging Face checkpoint is gone. picking a finetune
now loads its dice prompts on localhost too; before, only the remote backend
did.

## v5.0.1-rc.2 - jerry on gary4local's C++ runtime

jerry on localhost follows gary4local's new C++ jerry service. the model
dropdown lists the base model and the finetunes you've downloaded in
gary4local, the same way it lists the remote backend's, so the localhost-only
`+` section for adding a Hugging Face checkpoint is gone. picking a finetune
now loads its dice prompts on localhost too; before, only the remote backend
did.

everything else is the same as v5.0.1-rc.1.

## v5.0.1-rc.1 - cleanup models and drum kits

the stem separator moves to stems.cpp v0.1.5 and gets eight more models:
UVR's DeNoise and DeNoise Lite, De-Echo Normal and Aggressive, and
DeEcho-DeReverb; anvuew's room dereverb for vocals recorded in a room;
Kim_Vocal_2, a small and quick vocal splitter; and DrumSep, which splits drums
into kick, snare, toms, hi-hat, ride and crash. each downloads from Hugging
Face in the stem separator settings and is checked against a pinned hash. the
settings list and the popup's model menu are now grouped by what a model is
for, and the list scrolls.

DrumSep is made for drums. after a separation with htdemucs, the drums stem
gets a `split kit` button that splits it in place. picking DrumSep from the
menu splits the audio itself, which is the one for a drum loop, and a `from`
menu switches between the two.

the runtime from v5.0.0 (stems.cpp v0.1.2) can't load the new models, so the
settings panel offers to update it. the stems handle stays hidden until you
do. the plugin reports version 5.0.1; the tag identifies this preview.

## v5.0.0 - 2026-10-07 - yuey and stems

**yue2 is now inside the DAW.** the yuey tab runs
[YuE2](https://github.com/multimodal-art-projection/YuE) through
[yuey.cpp](https://github.com/betweentwomidnights/yuey.cpp), a native C++/GGML
build of the model, on the remote backend and on Windows gary4local v0.4.0
(CUDA on NVIDIA, Vulkan on AMD and Intel). there's no Python in it at all, and
it's the first of the native runtimes every gary4local service is moving to.

it doesn't work quite the way official YuE does, on purpose. create renders
over a chord scaffold built from your tempo, key and bar count, rolled from a
pool of familiar progressions, instead of waiting 40 seconds to four minutes
for the model to plan a whole song. "let yuey plan" brings the planning back,
and key "none" drops both. remix transcribes your audio with SheetSage2 and
renders the score again; continue can work from the score or from the audio
itself. every render keeps its score, which you can drag in as MIDI or edit in
the score window, with quick edits for tempo, transposition, lanes and chords.
[docs/YUEY.md](YUEY.md) goes through each of these choices.

instrumental is still best effort. YuE2 can sing when the score says not to,
which is what the instrumental LoRA is for, and gary4local uses it when it's
downloaded.

sa3's generate and continue also get an "ending" choice. "ends here" asks SA3
to plan the ending where the audio stops. "keeps going" composes six seconds
past the end and throws them away, so the audio cuts off in full swing; chain
continuations on it, then switch the last one to "ends here" for an outro.

**stems are built in.** the output waveform and the recording buffer each get a
`stems` handle that splits the audio into stems on your own computer, with
[stems.cpp](https://github.com/betweentwomidnights/stems.cpp), our native
C++/GGML build of HTDemucs and the RoFormer separators. there's no Python and
no gary4local in it, nothing is uploaded, and it works the same with the remote
backend. the runtime (about 19 MB on windows, 6 MB on mac) installs from the
settings menu, from stems.cpp's GitHub release and checked against hashes
pinned in the plugin. the models download from Hugging Face: htdemucs (four
stems, six with guitar and piano, or the slower fine-tuned bag) and two
RoFormers that split vocals from everything else. on windows it runs on Vulkan,
so NVIDIA, AMD and Intel GPUs all work, with a toggle for the CPU. on apple
silicon it runs on Metal, and intel macs are CPU only.

stems are ephemeral. the popup works in its own temporary folder, deletes it
when it closes, and keeps only the stems you drag out. dropping a stem on the
recording buffer replaces it, which is how you pull the drums out of something
you dragged in from the DAW. one of the RoFormers, viperx's, has no license
upstream, and the readme says so.

**carey's extract tab is hidden.** the stem separator does what extract was
attempting, and does it better, so the tab is gone from carey. the code is still
there behind one switch, in case something changes for ace-step, but i expect to
remove it. if you closed a session with extract selected, it reopens on lego.

**the yuey prompt is shared across create, remix and continue.** each sub-tab
used to keep its own, and the score window had none, so re-rendering a score
sent whatever the create tab held, which was nothing for a score that came out
of a remix. there's one prompt now: switching sub-tabs keeps it, and the score
window shows the same box and dice. if an older session saved three different
prompts, it restores the one from the sub-tab you were last on.

**the audio selection window zooms.** the magnifier buttons halve or double the
visible range down to about one sample per pixel, ctrl or cmd plus the wheel
zooms around the mouse, and the wheel alone pans. a click on the waveform seeks,
as it does on the output.

a job no longer sits frozen when the network drops its result partway through.
yuey renders on the remote backend kept parking at 91-95 per cent with the
result still waiting on the server: on Windows, a read the network had
abandoned could block indefinitely, and the plugin never noticed. the result
poll now has a deadline and a watchdog that cancels a stuck read and asks
again. every tab shares that poll, so it isn't only yuey that benefits.

**MIDI and Live Clips can be the source.** remix and continue have a third
source choice with melody and chords slots. the importer accepts straight-grid,
monophonic melodies and root-position major/minor triads; unsupported input gets
an explanation. saved Ableton MIDI clips carry notes only. save a timeline clip
to the User Library before dragging it from Live's browser. standalone tempo is
editable on every yuey sub-tab; hosted tabs show the project BPM read-only.
the wide panel now fits those controls on the shared dark-grey background.

**full-track stem imports go up to ten minutes.** audio and stems are read and
written in bounded blocks, and waveform peaks come from disk. the recording
buffer grows for imports; live recording stays at five minutes. generation
keeps each model's limit, shown by an orange hint and checked before upload.
double-click selection starts at that limit and cannot expand beyond it.
local SA3 and Carey allow 380 seconds, while remote requests stay at 240.
the local connection indicator shows the seven managed services as `/7 online`;
Darius keeps its separate backend.

pair this with [gary4local v0.4.0](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.4.0).
after updating the app, press `update runtime` on yuey's row to install
[yuey.cpp v0.2.2](https://github.com/betweentwomidnights/yuey.cpp/releases/tag/v0.2.2).
that fixes the short MIDI score failure reported as
`invalid YuE2 AR sampling configuration`.

## v5.0.0-rc.4 - full-track audio import

the recording buffer accepts imports up to ten minutes for stem separation,
independently of the selected model or backend. longer files open the selection
window. the buffer grows only when needed; live recording remains five minutes.
an orange hint explains when a model needs a shorter section, and requests
validate the source duration before upload. double-click selection starts at the
active model's input limit and cannot expand beyond it. SA3 and Carey allow up
to 380 seconds on localhost; their remote limits remain 240 seconds.
no stem checkboxes: the shipped Demucs and RoFormer models would
still perform the same inference.

stem input/output uses bounded blocks, and the popup builds waveform peaks from
disk rather than keeping every full stem decoded in memory. long imports are
saved and played in full, with no silent five-minute truncation.

the local connection indicator now reads `/7 online`, matching the seven
managed services. Darius keeps its separate backend and health indicator.

pair this with [gary4local v0.4.0-rc.4](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.4.0-rc.4)
or [gary4local-rocm v0.4.0-rocm.4](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.4.0-rocm.4).
after updating gary4local, press `update runtime` on yuey's row for v0.2.2's
short MIDI score fix. the plugin still reports version 5.0.0; the tag identifies
this preview.

## v5.0.0-rc.3 - MIDI and Live Clips for yuey

this Windows pre-release includes the embedded stem separator, selection-window
zoom and shared yuey prompt from rc.2, plus MIDI as a source for yuey's remix
and continue tabs. choose `midi`, then drop or pick a melody file, a chords file,
or both. remix renders the imported score; continue extends it before rendering.
create stays driven by the prompt, key and BPM.

saved Ableton MIDI Live Clips (`.alc`) work too, as notes only: save a timeline
clip to the User Library first, then drag it from Live's browser into Gary.
instruments and effects are not imported. Drum Rack clips, active groove,
envelopes, per-note expression and probability are refused. straight-grid,
monophonic melody and root-position major/minor triads are supported. crop to
whole bars, and give both lanes the same length; unsupported input gets an
explanation rather than silently changing the score.

standalone now shows the BPM wheel on remix and continue as well as create.
hosted yuey tabs show the project's BPM read-only. MIDI, audio transcribe/remix
and score continuation render at that tempo; audio continuation follows its
source. imported file paths are saved with the session and reread on restore.

the wide yuey panel uses the same dark-grey background as the other models and
fits its visible controls, growing for MIDI summaries or errors. the prompt
stays at the top when everything fits, with no unnecessary scrollbar. compact
windows still scroll when they need to.

the plugin still reports version 5.0.0; the release tag identifies this preview.
the stable download links and updater feeds remain unchanged.

## v4.0.15

adjusted duration limits for sa3 and ace-step.
added the official RoyalCities sampler type to foundation-1.

if you were fine with durations and don't use foundation-1 much, you can go
ahead and skip this release.

## v4.0.14 - clearer SA3 continuations

SA3's continue slider now chooses how many seconds of new audio to add and
tracks the selected recording or output source. This pairs with the backend
continuation improvements in gary4local v0.3.1.

## v4.0.13 - gary's advanced controls

gary's tab has an advanced section now: cfg, top k, a description box, and a
seed that works the same way terry's does. the defaults match what the plugin
used to send, so nothing changes unless you open it.

gary also says when it's downloading a model instead of sitting on
'processing audio...' for the length of a multi-gigabyte pull.

jerry's SAOS tab used to sit on 'loading models...' on a fresh instance until
you left the tab and came back, and then drove a finetune with the standard
model's cfg and steps. both fixed.

## v4.0.12 - minor Terry and preset fixes

Terry can now reuse an exact seed. Jerry's SAOS model list now refreshes
correctly after loading presets, including older presets saved while models
were still loading.

## v4.0.11 - waveform ranges and FLAC drag storage

the recording buffer and output waveform now share the same double-click
start/end range editor, making it possible to trim either source directly in
gary4juce.

storage settings can now create lossless FLAC files in `dragged_audio` while
keeping WAV as the compatibility default and as the internal/backend format.
the FLAC option includes guidance for DAWs that do not document FLAC import.

REAPER preset restores now revalidate backend health so an open plugin does
not remain stuck on a stale disconnected status.

## v4.0.10 - file picker and preset fixes

the recorded-audio file picker now remembers the last folder you used.
saved presets in REAPER now update open plugin instances like they should.

## v4.0.9 - wide mode for our friends who hate scroll bars

v4.0.9 adds an optional wide layout with the input and output audio on the
left and model controls on the right. compact mode is still available from the
new settings menu, and the selected layout is remembered.

## v4.0.8 - input playback, standalone polish, and movable storage

v4.0.8 adds input-buffer playback in both the plugin and standalone app, plus
exact segment selection for short input audio. standalone tempo controls now
share one persistent BPM wheel across the relevant tabs, including Carey
complete mode, with steadier Foundation-1 layout when its BPM warning appears.

the `gary4juce` audio folder can now be moved out of Documents to another
location or external drive. migration reports progress, keeps the original
copy, preserves conflicting files, and uses recovery storage when the chosen
location is unavailable. the standalone app now ships beside the VST3 as a
separate asset in the regular Windows release.

## v4.0.7 - popup lifecycle cleanup

v4.0.7 makes plugin-owned popups and asynchronous callbacks shut down safely
with their editor or tab. the audit covers update reminders, backend/support
dialogs, prompt and lyrics popouts, preset choosers, audio-selection windows,
and related popup menus.

backend outage messaging now also distinguishes local gary4local failures from
the self-hosted remote backend and provides the appropriate recovery guidance.

## v4.0.6 - terminal failure cleanup

v4.0.6 is a small reliability release. terminal generation and polling failures
now use one cleanup path, so malformed responses and failed jobs return the UI
to a ready state consistently instead of leaving stale generation controls
behind.

## v4.0.5 - SA3 default tuning and drag handoff

v4.0.5 changes SA3's default distribution shift to `logsnr` and lowers the
default transform strength to `0.5` for more controllable transformations.

dragging generated audio to a DAW now preserves the handoff file long enough
for the host to receive it reliably.

## v4.0.4 - Carey lego LoRAs and SA3 prompt popouts

v4.0.4 adds LoRA selection and strength controls to Carey's lego mode, with
the selected adapter persisted with the rest of the editor state. it also adds
prompt popouts to SA3 generate, transform, and continue workflows, making
longer prompt editing more practical inside a DAW session.

## v4.0.3 - carey seeds and SA3 polish

v4.0.3 adds reproducible seed controls to Carey so supported Carey workflows
can reuse a known seed and show the last seed returned by the backend.

this release also fixes two SA3 UI edge cases. restored sessions that reopen
directly to the SA3 subtab now refresh available LoRAs correctly, and dragging
audio in with SA3 active now keeps the longer SA3/Carey-style selection window
instead of falling back to the shorter model limit.

the Windows VST3 ZIP now nests license and Corresponding Source files inside
`gary4juce.vst3`, so Windows **Extract All** can target a VST3 folder without
leaving loose files beside the plugin.

## v4.0.2 - open-source licensing and source access

v4.0.2 explicitly releases gary4juce under the GNU Affero General Public
License v3.0 only. the repository now includes the canonical AGPLv3 text,
copyright and SPDX notices, pinned JUCE 8.0.8 licensing information, and an
in-plugin about dialog with direct access to the source and license.

release packages now include the applicable license and third-party notice
files plus exact links to the Corresponding Source used for the build. this
release does not change any music models, request formats, or backend
requirements.

## v4.0.1 - UI persistence and localhost responsiveness

v4.0.1 is a focused maintenance release. it does not add or change any music
models. its purpose is to make the plugin remember its UI settings when the
editor is closed and reopened, including when a DAW temporarily removes the
editor while navigating between plugins.

settings now persist across editor reopens throughout Gary, Jerry, SA3, Terry,
Carey, Darius, and Foundation-1. this includes prompts, generation controls,
selected tabs and models, advanced sections, SA3 seeds and LoRAs, and the shared
recording/output source selector.

the local service status also survives editor recreation. on Windows, local
health checks now update per service and bypass the slower shared HTTP path, so
a running Gary, Terry, Jerry, Carey, Foundation-1, or SA3 service is reflected
in the UI immediately instead of waiting for every offline port to time out.

## v4.0.0 - stable-audio-3

gary4juce entered v4 with a new **sa3** sub-tab inside Jerry, positioned
alongside the original SAOS and Foundation-1 workflows.

SA3 includes:

- **generate** - text-to-audio up to 300 seconds, plus 4/8/16-bar loop mode
- **transform** - restyle the recording buffer or current output audio
- **continue** - continue the recording buffer or current output audio to a target total duration
- **seed recall** - random generations show the backend-returned seed so a take can be reproduced
- **key/scale prompting** - optional Carey-style key and mode dropdown appended to the final prompt
- **LoRA sliders** - one strength slider per available SA3 LoRA, defaulting to 0
- **smart dice** - prompt rolls come from the default pool or from every LoRA whose slider is above 0

practical guide: [SA3.md](SA3.md)

launch notes:

- SA3 outputs can be hot, especially with LoRAs. treat gain staging like part of the instrument for now.
- continue results can leave a quiet/fading tail near the end of longer continuations. this is being audited against the upstream SA3 UI.
- local SA3 is available in gary4local on Windows and macOS, including LoRAs and both continuation modes.

## v3 highlights

v3 brought Carey, Foundation-1, and the first pass at the modern multi-model
workflow:

- Carey joined with lego, complete, cover, extract, lyrics, language, key/scale, time signature, LoRA selection, LoRA dice captions, and caption popouts.
- Foundation-1 became `rc-jerry`, a structured BPM/key-aware loop generator inside the Jerry tab.
- Foundation-1 landed in gary4local mac on Apple silicon.
- plugin-safe update checks and editor lifecycle hardening made the app much harder to crash during in-flight requests.

carey guide: [CAREY.md](CAREY.md)

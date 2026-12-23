# carey (ace-step) - guide

> this doc is probably a bit outdated right now. i am always learning new tricks with these models, and documentation hasn't been top of mind for me. this is a great place to add a contribution if you've found some clever ways to use this model inside of gary.

carey brings the [ACE-Step](https://github.com/ace-step/ACE-Step-1.5) music generation model into gary4juce with three modes: **lego**, **complete**, and **cover**. (there's a fourth, **extract**, but it's hidden as of v5.0.0. see [extract mode](#extract-mode).) each mode uses the same underlying model family, but the backend routing and the best practices are a little different depending on what you're trying to do.

this guide covers the **ACE-Step** sub-tab. **ACE Music**, the other one, works like the yuey tab, so [YUEY.md](YUEY.md) is the closer guide for it.

backend repo: [ace-lego](https://github.com/betweentwomidnights/ace-lego)

---

## lego mode

**what it does:** generates a single stem (vocals, backing vocals, etc.) over your existing audio.

**best with:** ~2 minutes of recorded audio. shorter clips work thanks to loop assist (see below).

**model note:** if you don't have a LoRA trained, regular `acestep-v15-base` is still the safer lego choice. `xl-base` without a matching LoRA has been pretty rough in my testing. with an `xl-base` LoRA, though, lego vocals are pretty amazing.

### tips

- **vocals and backing vocals are the sweet spot.** these produce genuinely impressive results. the other stem options (synth, keyboard, etc.) will generate layers that harmonically "fit" your audio, but tend to sound generic. the chords are correct though, so they can serve as a compositional reference.
- **xl-base wants a LoRA here.** plain xl-base lego vocals have not been good enough for me to recommend yet. once an xl-base LoRA is attached, vocals and backing vocals can become the best version of this mode.
- **backing vocals trick:** sound out words that match the syllables you hear in the existing vocal layer. alternatively, if you generated vocals with lyrics, use the same lyrics for backing vocals - the model will create harmonies.
- **lyrics are optional.** leave them blank for wordless vocal generation, or what we affectionately call sims-core gibberish. it's based, and it's better than the 'neon skies' nonsense your claude would write.

### backend notes

- lego mode uses the active base family only: base when regular models are active, xl-base when xl models are active. turbo and sft choices stay hidden here.
- matching LoRAs are available in lego mode when they match the active model family.
- some non-vocal lego targets with xl-base LoRAs are still lightly tested. i've also heard occasional instrument bleed from xl-base vocal LoRAs. the nice part is that the bleed tends to fit the input audio anyway, so it can be annoying, useful, or both.
- if you specifically need strong lyric adherence, complete or cover mode with an xl model is usually a better place to work than lego.

### loop assist & trim to input

the model doesn't perform well with audio shorter than ~1 minute. loop assist duplicates your input audio up to a length the model prefers (~2 minutes).

- **loop assist ON + trim to input ON:** the model generates over the full looped audio, then trims the output back to match your original input length. seamless - you won't notice the model actually worked with 2 minutes of audio.
- **trim to input OFF:** hear the full generation. useful even with short input audio - sometimes the model's iteration over the repeated sections produces interesting variations.

---

## complete mode

**what it does:** produces a continuation from your recorded audio, extending it into new territory.

**best with:** any length of input audio. unlike musicgen, ace-step doesn't seem to perform better or worse based on input length.

### tips

- **as of april 22, 2026, this mode is much more reliable.** older complete-mode builds were more unhinged and could sometimes create very wild, interesting continuations, but the current backend uses the repainting branch of ace-step and lands in a more controllable place.
- **duration slider** controls how long the output will be. remote generation supports 30-240 seconds, while localhost supports up to 380 seconds. the model generates the full duration including your input audio as the beginning. just like the other modes, longer duration is better even if you only want a 20 second sample to use.
- **use source as reference** passes your audio as both the conditioning input and a style reference, encouraging the continuation to stay closer to your original timbre and feel. i actually think this should be discontinued, tbh. it kind of lowers output fidelity even though it does help the model stick to your notes better.

### remote xl models

on the remote backend, complete mode uses ACE-Step v1.5 XL models. it defaults to [acestep-v15-xl-turbo](https://huggingface.co/ACE-Step/acestep-v15-xl-turbo), which is fixed at 8 inference steps and 1.0 cfg for faster results. advanced settings can switch to [acestep-v15-xl-base](https://huggingface.co/ACE-Step/acestep-v15-xl-base), which restores editable steps/cfg and defaults to 50 steps and 7.0 cfg.

---

## cover mode

**what it does:** remixes/restyles your input audio, similar to a melodyflow (terry) transformation but with different strengths and characteristics.

**best with:** xl models, especially when vocals and lyrics are present. cover is also the most fun Carey mode to use with a LoRA.

### key parameters

- **noise strength** (0.0-1.0): lower values = more creative departure from source. higher = stays closer to the original structure. default 0.2 works well.
- **audio strength** (0.0-1.0): fraction of diffusion steps that use your source audio's semantic codes. 0.3 for instrumental, 0.5-0.7 if vocals are present.
- **cfg scale** (3.0-10.0): how strictly the model follows your caption. 7 is balanced, 9+ is very literal.
- **use source as reference:** forces the model to adhere more strictly to your input audio at the cost of some audio quality due to the encoding process.

### tips

- **vocals make everything better.** the model produces noticeably higher quality cover outputs when vocals are present in the input audio.
- **vocal replacement is the magic trick.** if you have a human vocal take, put the same lyrics into Carey and use a LoRA in cover mode. the LoRA can effectively replace the vocalist while preserving the phrasing and musical context from the source.
- **the gibberish-to-lyrics workflow:** generate wordless vocals in lego mode (no lyrics set), then switch to cover mode and type actual lyrics. the model will fill in the vocal melody with real words. this gets powerful with iteration.
- **loop assist is less reliable here.** cover mode has the same loop assist/trim-to-input functionality as lego, but the results are less consistent with looped short audio. if possible, give it a full minute+ of source material.
- **as of may 2026, cover mode is much more reliable than it used to be.** one very practical use is cleaning up a noisy xl-base complete result. running that through cover mode with xl-turbo and a fairly high `cover_noise_strength` can make it feel much shinier.
- **if you're chasing melodyflow-style flow matching, be careful.** dropping `cover_noise_strength` low enough to transform the audio more aggressively can also change your chords quite a bit.

### backend notes

- cover mode now uses the upstream ACE-Step `cover-nofsq` path.
- previously, the cover path pushed source audio through the FSQ semantic-code route, which effectively collapsed source guidance down to about 5 Hz. that made for poor init noise and mushier source conditioning.
- `cover-nofsq` keeps the source audio useful for the repaint/cover workflow, which is a big part of why current cover results feel more musical and controllable.

---

## extract mode

**hidden as of v5.0.0.** the built-in stem separator (see the
[stem separator section of the readme](../README.md#stem-separator)) does this
job better, so the tab is gone from the plugin. the code is still there behind
`CareyUI::kExtractTabVisible`, and it can probably be cleaned up for good unless
something drastic changes for ace-step. the notes below are from before that.

**what it does:** tries to pull out a target stem from your recorded audio using the carey workflow instead of a traditional separator.

### notes

- **vocals are the strongest use case so far.** we've also had some genuinely useful bass extractions.
- **expect noise.** the outputs can be messy, but inside a daw you can often make them usable with filtering, editing, or additional processing.
- **guitars have been rough.** we've had terrible results trying to extract guitars so far.
- **most of the other extract targets are still lightly tested as of april 22, 2026.** this model can do so much, and we haven't had time to fully dogfood every extract-mode option yet.

---

## lora adapters

- loras can currently be used in **lego**, **complete**, or **cover** mode.
- lego dice captions stay track-type based; LoRA caption pools are aimed at full-song complete/cover prompts. i think my dice captions for lego mode are terrible. write some really detailed ones.
- for lego mode specifically, regular base is the better default when no LoRA is loaded. xl-base starts making sense when you have a matching xl-base LoRA, especially for vocals and backing vocals.
- adapters trained on **xl-base** can also be used on **xl-turbo**.

---

## shared features across the main generation modes

### lyrics

- one shared lyrics editor across lego, complete, and cover - click the **lyrics** button on any of those tabs
- supports [structure tags] like `[Verse 1]`, `[Chorus]`, etc.
- use one line per phrase
- leave blank for instrumental/wordless generation
- lyrics persist across plugin restarts (saved in your DAW project)

### language

- 50 languages supported via a dropdown in the lyrics dialog
- defaults to English
- **important:** the language setting tells the model how to vocalize - it does NOT translate. write your lyrics in the target language.

### key & scale

- select from the dropdown for best results if you know your song's key
- use your ears to find the root note of your project's "home" chord
- this guides the model's harmonic choices

### BPM

- automatically picks up your DAW's global BPM (like jerry/stable-audio)
- standalone mode has a manual BPM slider

### cfg scale

- available on all three tabs (lego, complete, cover)
- controls how strictly the model follows your caption
- 3.0 = loose interpretation, 7.0 = balanced, 10.0 = very strict
- recommended range: 7-9

### inference steps

- more steps = higher quality but slower generation
- 50 is a solid default
- 32 is fine for quick previews
- cover mode supports down to 8 steps for rapid experimentation

---

## a note for musicians

this model, like jerry (stable-audio-open-small), uses your DAW's global BPM as input. for best results, know what key and scale your song is in.

if you want pure text-to-music without a DAW, use the [official ace-step repo](https://github.com/ace-step/ACE-Step-1.5) directly - it can generate full songs from just a text prompt. carey in gary4juce is designed specifically for the DAW workflow: record audio, generate stems, iterate.

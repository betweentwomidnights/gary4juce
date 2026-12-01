- **yuey takes LoRAs.** tick `use lora` in the yuey tab to pick a style gary4local has trained or imported, with its own strength. it's shared by create, remix and continue; audio continuation can't take a style, so the toggle greys out there. a style trained on yuey's instrumental adapter makes the job instrumental.
- the dice roll a style's own prompts without its trigger word. type the trigger yourself when you want the style pulled out further; gary never adds it for you.
- **yuey has an advanced fold**, like carey's: temperature, top-p, top-k, repetition, decoder steps and cfg, plus the score planner's sampling when yuey writes the score. the balanced, focused and exploratory profiles come from the sv-billie LoRA's card and use 100 decoder steps, so they take longer than yuey's default. the score settings need gary4local v0.7.8.
- **the stem separator moves to stems.cpp v0.1.9.** gary settings > stem separator offers the update. separation is unchanged, and on macOS the runtime ships precompiled Metal libraries, so it no longer compiles its shaders on every cold start.

pair it with [gary4local v0.7.8](https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.7.8) on Apple Silicon Macs, which trains and imports yuey styles. on an Intel Mac the plugin still works with the remote backend.

All three downloads contain universal x86_64/arm64 binaries and include the project license, third-party notices, and exact Corresponding Source information.

[changelog](https://github.com/betweentwomidnights/gary4juce/blob/v5.0.9-mac/docs/CHANGELOG.md)

Included DMGs:

- `gary4juce-v5.0.9-mac-AU.dmg`
- `gary4juce-v5.0.9-mac-VST3.dmg`
- `gary4juce-v5.0.9-mac-STANDALONE.dmg`

SHA-256:

- AU: `f4214d98260ee352a2c5a0d8dbd4aa4329a6c41eedd43244676b28fa81de128b`
- VST3: `f1769fe9edaccee231d9ff75d8bf4b056823139ecb0d2aa9603faec7fe1e6717`
- Standalone: `ad623cf606758c42bf929705a9f069b74b71b71226bd632392fbb83b40461fc4`

Recommended gary4local:
https://github.com/betweentwomidnights/gary-localhost-installer/releases/tag/v0.7.8

Close your DAW and the standalone app before replacing files with a downloaded update.

# Reverb — el-visio Dattorro

Stereo reverb based on Jon Dattorro's plate reverberator algorithm, integrated into YMusic's audio path on every platform (Android, Android TV, macOS, Windows, Linux, iOS). It runs in the same native DSP stage as the equalizer, bass, and virtualizer, so it works for both the YouTube (`:mse`) stream and local files, with no WebView and no extra audio session.

The C implementation is [el-visio/dattorro-verb](https://github.com/el-visio/dattorro-verb), a port of Dattorro's tank faithful to the original paper (*Effect Design Part 1: Reverberator and Other Filters*, JAES 1997). Mono input feeds four all-pass diffusers and two delay loops, tapped for a wide stereo image.

## File layout

| Layer | File | Role |
|-------|------|------|
| C DSP (Android / JVM / Apple) | `mse/native/audio_fx.c` | Dattorro tank on the PCM fill path; `audio_fx_set_reverb` applies the config. |
| C DSP (local files, JVM) | `mse/native/file_av.c` | Same tank via `file_av_set_reverb`. |
| Dattorro tank (el-visio) | `mse/native/verb.c`, `verb.h`, `verb_structs.h` | el-visio dattorro-verb sources (replaced `verb_edjing.c`). |
| Mirror Rust (desktop app) | `desktopRust/crates/ym-mse/src/lib.rs` (`Reverb`) | Bit-matching tank for the native Rust desktop player. |
| Config + plumbing | `ReverbConfig` → `Player.setReverb` → `MsePlayer` / `AndroidLocalPlayer` / `JvmLocalPlayer` | One config object flows to whichever host is playing. |
| UI | `commonUi/.../EqualizerSheet.kt` (`ReverbSection`) | Reverb Level slider in the sound sheet. |
| Persistence | `audio_effects` (Rust) / shared prefs (Kotlin) | The setting survives restarts. |

The tank's delay lengths are Dattorro's magic numbers (fixed, not re-scaled to the sample rate).

## Controls

**Single Reverb Level slider.** Reverb is configured with one normalized `0..1` slider that controls both decay time and dry/wet mix simultaneously:

| Control | Range | What it does |
|---------|-------|--------------|
| Reverb Level | 0..1 | Adjusts reverb intensity: higher = longer decay + more wet signal |

At minimum (0): reverb is dry only, no decay tail.
At maximum (1): maximum reverb decay + full wet mix.

## Factory defaults (Edjing Mix v7.42.00 CUSTOM preset)

| Parameter | Value | Description |
|-----------|-------|-------------|
| Decay (RVT) | 0.75f | Reverb time — controls how long the reverb tail rings out |
| Mix (dry/wet) | 0.5f | Balance between dry signal and wet reverb signal |

These values match the Edjing Mix v7.42.00 CUSTOM preset defaults.

## DSP parameter vector

`audio_fx_set_reverb(fx, params[10])`, all 0..1 unless noted:

- `[0]` active (0 = off, 1 = on)
- `[1]` preDelay (0f — diabaikan, parameter x tidak mempengaruhi sound)
- `[2]` preFilter (1f — diabaikan, parameter y tidak mempengaruhi sound)
- `[3]` inputDiffusion1 (0.75f — default Edjing CUSTOM)
- `[4]` inputDiffusion2 (0.625f — default Edjing CUSTOM)
- `[5]` decayDiffusion (0.70f — default Edjing CUSTOM)
- `[6]` decay (0.75f — **Reverb Level** / RVT, parameter utama dari ReverbConfig)
- `[7]` damping (0.95f — default Edjing CUSTOM)
- `[8]` mix (0.5f — **Dry/Wet** balance, parameter utama dari ReverbConfig)
- `[9]` reserved

All call sites pass a 10-element array to `audio_fx_set_reverb` with no extra index assumptions.

## Edit and reset

- **Editable:** Yes. The Reverb Level slider can be changed individually via the sound sheet UI.
- **Resettable:** Yes. The reset button in the equalizer dialog calls `player.setReverb(ReverbConfig())`, restoring the default (disabled, all knobs at their default values).

## End-of-stream tail

When a track ends, the reverb tail is allowed to drain instead of being cut off: the DAC path keeps pulling wet-only frames until the tank rings out.

## Credits

- **Jon Dattorro** — the algorithm. *Effect Design Part 1*, JAES 1997. https://ccrma.stanford.edu/~dattorro/EffectDesignPart1.pdf
- **el-visio** — `dattorro-verb` port. https://github.com/el-visio/dattorro-verb
- **YMusic** — host application and native DSP pipeline. YMusic is GPL-3.0; see LICENSE.
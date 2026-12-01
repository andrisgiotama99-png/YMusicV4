# Reverb — el-visio Dattorro

Stereo reverb based on Jon Dattorro's plate reverberator algorithm, integrated into YMusic's audio
path on every platform (Android, Android TV, macOS, Windows, Linux, iOS). It runs in the same native
DSP stage as the equalizer, bass, and virtualizer, so it works for both the YouTube (`:mse`) stream
and local files, with no WebView and no extra audio session.

The C implementation is [el-visio/dattorro-verb](https://github.com/el-visio/dattorro-verb), a port
of Dattorro's tank faithful to the original paper (*Effect Design Part 1: Reverberator and Other
Filters*, JAES 1997). Mono input feeds four all-pass diffusers and two delay loops, tapped for a wide
stereo image.

## File layout

| Layer | File | Role |
|-------|------|------|
| C DSP (Android / JVM / Apple) | `mse/native/audio_fx.c` | Dattorro tank on the PCM fill path; `audio_fx_set_reverb` applies the config. |
| C DSP (local files, JVM) | `mse/native/file_av.c` | Same tank via `file_av_set_reverb`. |
| Dattorro tank (el-visio) | `mse/native/verb.c`, `verb.h`, `verb_structs.h` | el-visio dattorro-verb sources (replaced `verb_edjing.c`). |
| Mirror Rust (desktop app) | `desktopRust/crates/ym-mse/src/lib.rs` (`Reverb`) | Bit-matching tank for the native Rust desktop player. |
| Config + plumbing | `ReverbConfig` → `Player.setReverb` → `MsePlayer` / `AndroidLocalPlayer` / `JvmLocalPlayer` | One config object flows to whichever host is playing. |
| UI | `commonUi/.../EqualizerSheet.kt` (`ReverbSection`) | Preset picker + normalized knobs in the sound sheet. |
| Persistence | `audio_effects` (Rust) / shared prefs (Kotlin) | The setting survives restarts. |

The tank's delay lengths are Dattorro's magic numbers (fixed, not re-scaled to the sample rate).

## Controls

**No single slider.** Reverb is configured with a preset picker plus normalized `0..1` knobs, one per
tank parameter:

| Control | Range | What it does |
|---------|-------|--------------|
| Preset | Off / 9 rooms/halls/arenas / Custom | Loads a factory tuning and (except Off/Custom) enables reverb. |
| Pre-delay | 0..1 | Delay before the reverb starts, relative to the tank's max pre-delay buffer. |
| Pre-filter | 0..1 | Input low-pass amount. |
| Input diffusion 1 / 2 | 0..1 | All-pass diffusion gains on the input stage. |
| Decay | 0..1 | Reverb time (tank decay). |
| Decay diffusion | 0..1 | Decay-stage all-pass diffusion. |
| Damping | 0..1 | High-frequency damping in the tank. |
| Mix | 0..1 | Wet/dry balance (0 = dry only, 1 = full wet). |

Choosing a room/hall/arena preset loads its values into the knobs and turns reverb on. Knobs stay
editable after a preset, so a preset is a starting point, not a lock.

## Presets

| Preset | Character |
|--------|-----------|
| Small Room | Short, bright, tight reflections |
| Medium Room | Mid-sized room body |
| Large Room | Bigger room, longer tail |
| Small Hall | Concert-hall warmth, shorter |
| Medium Hall | Full hall body |
| Large Hall | Long, spacious hall |
| Small Arena | Large open space, shorter |
| Medium Arena | Arena-scale reverb |
| Large Arena | Very long, open arena tail |

## Preset factory values

(preDelay, preFilter, inDiff1, inDiff2, decDiff, decay, damping, mix; all 0..1)

| Preset | preDelay | preFilter | inDiff1 | inDiff2 | decDiff | decay | damping | mix |
|--------|----------|-----------|---------|---------|---------|-------|---------|-----|
| Small Room | 0.05 | 0.80 | 0.70 | 0.60 | 0.70 | 0.30 | 0.90 | 0.40 |
| Medium Room | 0.08 | 0.82 | 0.72 | 0.62 | 0.70 | 0.45 | 0.85 | 0.45 |
| Large Room | 0.10 | 0.84 | 0.74 | 0.64 | 0.70 | 0.60 | 0.80 | 0.50 |
| Small Hall | 0.12 | 0.85 | 0.75 | 0.625 | 0.70 | 0.65 | 0.78 | 0.50 |
| Medium Hall | 0.15 | 0.86 | 0.76 | 0.63 | 0.70 | 0.75 | 0.75 | 0.55 |
| Large Hall | 0.18 | 0.87 | 0.78 | 0.64 | 0.70 | 0.85 | 0.70 | 0.60 |
| Small Arena | 0.20 | 0.88 | 0.80 | 0.65 | 0.70 | 0.80 | 0.72 | 0.55 |
| Medium Arena | 0.22 | 0.89 | 0.82 | 0.66 | 0.70 | 0.88 | 0.68 | 0.60 |
| Large Arena | 0.25 | 0.90 | 0.84 | 0.68 | 0.70 | 0.92 | 0.65 | 0.60 |

## Native parameter vector

`audio_fx_set_reverb(fx, params[10])`, all 0..1 unless noted:

- `[0]` active (0 = off, 1 = on)
- `[1]` preDelay, `[2]` preFilter, `[3]` inputDiffusion1, `[4]` inputDiffusion2
- `[5]` decayDiffusion, `[6]` decay, `[7]` damping, `[8]` mix (wet amount)
- `[9]` reserved

All call sites pass a 10-element array to `audio_fx_set_reverb` with no extra index assumptions.

## Edit and reset

- **Editable:** Yes. Every knob (preDelay, preFilter, inputDiffusion1/2, decayDiffusion, decay,
  damping, mix) can be changed individually via the sound sheet UI. Nothing is collapsed into one
  slider.
- **Resettable:** Yes. The reset button in the equalizer dialog calls
  `player.setReverb(ReverbConfig())`, restoring the default (disabled, preset CUSTOM, all knobs at
  their default values).

## End-of-stream tail

When a track ends, the reverb tail is allowed to drain instead of being cut off: the DAC path keeps
pulling wet-only frames until the tank rings out.

## Credits

- **Jon Dattorro** — the algorithm. *Effect Design Part 1*, JAES 1997.
  <https://ccrma.stanford.edu/~dattorro/EffectDesignPart1.pdf>
- **el-visio** — `dattorro-verb` port.
  <https://github.com/el-visio/dattorro-verb>
- **YMusic** — host application and native DSP pipeline. YMusic is GPL-3.0; see [`LICENSE`](LICENSE).

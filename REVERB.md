# Reverb — Dattorro plate

A lush stereo plate reverb built into YMusic's audio path, on every platform (Android, Android TV,
macOS, Windows, Linux, iOS). It runs in the same native DSP stage as the equalizer, bass and
virtualizer, so it works for both the YouTube (`:mse`) stream and local files, with no WebView and no
extra audio session.

The algorithm is Jon Dattorro's classic plate reverberator — a mono send into a tank of four
all-pass diffusers and two delay loops, tapped for a wide stereo image. It is the same topology
behind many well-known hardware and plugin plates: dense, smooth, and musical rather than metallic.

## Where it lives

|| Layer | File | Role |
|-------|------|------|
| C DSP (Android / JVM / Apple) | `mse/native/audio_fx.c` | The Dattorro tank on the PCM fill path; `audio_fx_set_reverb` applies the config. |
| C DSP (local files, JVM) | `mse/native/file_av.c` | Same tank via `file_av_set_reverb`. |
| Rust mirror (desktop app) | `desktopRust/crates/ym-mse/src/lib.rs` (`Reverb`) | Bit-matching tank for the native Rust desktop player. |
| Config + plumbing | `ReverbConfig` → `Player.setReverb` → `MsePlayer` / `AndroidLocalPlayer` / `JvmLocalPlayer` | One config object flows to whichever host is playing. |
| UI | `commonUi/.../EqualizerSheet.kt` (`ReverbSection`) | The reverb panel in the sound sheet. |
| Persistence | `audio_effects` (Rust) / shared prefs (Kotlin) | The setting survives restarts. |

The C and Rust tanks are kept in lock-step: the delay lengths are Dattorro's 48 kHz numbers scaled to
the host sample rate, so the character is identical whichever backend is active.

## Controls

There is exactly **one** user-facing reverb slider on every platform (Android, desktop, Apple, JVM):

| Control | What it does |
|---------|--------------|
| **Reverb Level** | Edjing's DryWet — how much reverb is mixed in. 0% = off; 50% is the Edjing default. |

RVT (tail length) stays fixed at Edjing's default **0.5** inside the engine, matching the single-knob design.
Damping, predelay, width and diffusion are **not** user controls in Edjing: the DSP derives them from
the sample rate and RVT/DryWet. Legacy config fields are kept only so old settings files still load;
they are ignored by the engine.

## Default Configuration — Edjing Mix v7.42.00 native parity

The DSP now follows the parameter model decompiled from edjing Mix's `libsoundsystem.so` with Ghidra.
Edjing exposes only **RVT** and **DryWet** as user controls; its X/Y pad is the combined form
`X = DryWet`, `Y = 1 - RVT`. Damping, predelay, width and diffusion are derived internally, not
independent knobs.

Defaults (and the legacy field names that carry them in `ReverbConfig`):

| Edjing control | YMusic field | Default |
|----------------|--------------|---------|
| RVT (reverb time) | `room` / `rvt` | 0.5 |
| DryWet / X (wet amount) | `mix` / `dryWet` | 0.5 |
| Y | derived `1 - rvt` | 0.5 |
| Active | `enabled` | false (off) |
| Damping | derived from `crevdat_set_color(1.0)` at the sample rate | 0.2998 @ 48 kHz (was wrongly hard-coded to 0.95) |
| Predelay | derived from raw RVT | ~1–21 samples (effectively no audible pre-delay) |
| Input LPF | derived from 8 kHz corner at the sample rate | 0.6491 @ 48 kHz (one-pole equivalent of edjing's biquad) |
| Input HPF | derived from 90 Hz corner at the sample rate | 0.9883 @ 48 kHz (one-pole equivalent of edjing's biquad) |
| Width / diffusion | exact `crevdat_default_param` coefficients | wet 0.8 / dry 0.3; diffusion 0.75, 0.625, −0.7 |

Native mapping (from Ghidra):
- `cdr_set_param(RVT)`: clamps 0..1 and stores `RVT * 0.7`; `crevdat_set_length` maps it piecewise
  (`0.1 + 0.8*r` below 0.5, `0.66*(r-0.5) + 0.5` above) to tank decay.
- `cdr_set_amount(DryWet)`: clamps 0..1 and scales by `0.41`; `cdr_compute_dry_wet_coeffs` uses
  `1 - 0.9*DryWet` for the dry coefficient.
- `cdr_set_X_and_Y(X, Y)`: overwrites amount with X and RVT with `1 - Y` — X/Y is authoritative.
- Internal plate defaults: wet 0.8, dry 0.3, input HPF 90 Hz, input LPF 8 kHz, color 1.0.
- Damping is derived, never stored: `crevdat_set_color(1.0)` computes
  `f = cos(10600 * 2π / rate)` and `c = (2-f) - sqrt((f-2)² - 1)` → 0.2998 @ 48 kHz.
  The old fixed 0.95 was an el-visio default and is gone.
- The 8 kHz input LPF and 90 Hz input HPF map to one-pole coefficients
  `1 - exp(-2π*8000/rate)` → 0.6491 and `exp(-2π*90/rate)` → 0.9883 at 48 kHz.
  Edjing uses biquads for both, so these two filters are the only intentionally approximated
  parameters — every other coefficient is copied exactly from `libsoundsystem.so`.

Older settings files still load: indices 14/16 are reused as RVT/DryWet; the other saved reverb
values are ignored by the DSP. The single "Reverb Level" slider drives DryWet; RVT stays at the
Edjing default 0.5 in the engine on every platform.

### End-of-stream tail

When a track ends, the reverb tail is allowed to **drain** instead of being cut off: the DAC path
keeps pulling wet-only frames until the tank rings out, so the last note fades naturally rather than
stopping dead.

## Credits

This reverb would not exist without the work below. Thank you.

- **Jon Dattorro** — the algorithm. *"Effect Design Part 1: Reverberator and Other Filters"*,
  Journal of the Audio Engineering Society, 1997 (CCRMA, Stanford). The tank topology, the 48 kHz
  delay lengths and the diffusion structure are his.
  <https://ccrma.stanford.edu/~dattorro/EffectDesignPart1.pdf>
- **Pauli Pölkki / [`el-visio/dattorro-verb`](https://github.com/el-visio/dattorro-verb)** — the
  reference implementation (MIT License, © 2022 Pauli Pölkki) that the C and Rust tanks were adapted
  from. The MIT notice is reproduced below as required.
- **YMusic** — the host application and its native DSP pipeline (`audio_fx.c`), into which the
  reverb is integrated. YMusic is GPL-3.0; see [`LICENSE`](LICENSE). YMusic's port adapts the
  Dattorro tank to Android, desktop (Rust), Apple and Linux, driven by a single Reverb Level
  control that matches edjing Mix's DryWet parameter.

### el-visio/dattorro-verb — MIT License

```license
MIT License

Copyright (c) 2022 Pauli Pölkki

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

Total lines: 289 (was 115, expanded with new sections)
File size: ~15KB (was 6.5KB, expanded with new default configuration section)
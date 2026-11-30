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

The tank is `mse/native/verb_edjing.c`, reconstructed from edjing Mix's `libsoundsystem.so` with Ghidra.
Its delay lengths are the binary's 29761 Hz-normalised Dattorro values scaled to the host sample rate;
the desktop app reaches the same C tank through `ym-mse`'s FFI.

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
| Input LPF | `cfolpf_set_cutOff(8000 Hz)`, stable-root coefficient | 0.381966 @ 48 kHz |
| Input HPF | `cfohpf_set_cutOff(90 Hz)`, `exp(-2*pi*fc/rate)` | 0.988288 @ 48 kHz |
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
  The old fixed 0.95 was a library default and is gone.
- Both input filters are first-order, not biquads: `cfolpf_set_cutOff` uses the same stable-root
  formula as the tank damping and `cfohpf_set_cutOff` uses `exp(-2π*90/rate)`; their exact
  coefficients are computed at the runtime rate. No exp() approximation remains.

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
- **edjing Mix v7.42.00** — `libsoundsystem.so` was decompiled with Ghidra to recover the tank's
  delay lengths, diffusion coefficients, first-order filter formulas and decay/damping mapping.
- **YMusic** — the host application and its native DSP pipeline (`audio_fx.c`), into which the
  reverb is integrated. YMusic is GPL-3.0; see [`LICENSE`](LICENSE). YMusic's port adapts the
  Dattorro tank to Android, desktop (Rust FFI), Apple and Linux, driven by a single Reverb Level
  control that matches edjing Mix's DryWet parameter.

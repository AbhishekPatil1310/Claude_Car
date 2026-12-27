# Audio

Every sound is synthesised in real time from the physics. There are no
recordings, so pitch and tone follow the car exactly and nothing loops.

## Flow

1. Each 240 Hz physics tick fills a `SoundState`
   ([`sound_state.h`](../native/src/audio/sound_state.h)): revs, throttle, slip,
   surface and load per wheel, impacts, tunnel, forest, weather, camera.
2. `AudioDevice` hands the latest one to the sound card callback. miniaudio
   picks the output (PulseAudio or ALSA on Linux). If none opens, the game runs
   silently and `CrTelemetry.audio` is -1.
3. `Synth::render` runs the voices and mixes them for the camera.

One-off sounds use counters: a changed `impacts`, `gear` or `checkpoint`
triggers once.

## Voices

| File | Sounds |
|---|---|
| `engine_voice` | Exhaust, intake, valve train, final-drive whine, overrun crackle |
| `tyre_voice` | Rolling noise and grit for each surface, wet-road hiss, squeal |
| `ambience` | Wind, rain, rain on the roof, thunder, birds by day, crickets at night |
| `synth` | Impacts, scraping, suspension, gear changes, horn, chimes, reverb, limiter |

Each car has its own `EngineSpec`:

| Car | Engine | Character |
|---|---|---|
| Concept | 72-degree V10 | Dense, even wail |
| Desert racer | Flat-plane V8, short open pipes | Hard and raspy, gear whine, tread hum on tarmac |
| Muscle | Cross-plane V8 firing 1-8-4-3-6-5-7-2 | Deep, uneven burble, lumpy idle |

An engine fires one pressure pulse per cylinder every two crank turns. Each passes through
its own header runner into a resonating pipe per bank. Load changes pulse
strength and opens the exhaust valve, which is why full throttle sounds
different from cruising at the same revs. It runs at 96 kHz to limit aliasing.

## Tuning

| To change | Edit |
|---|---|
| Balance for each camera | `Synth::kMix` in `synth.cpp` |
| How a surface sounds | `TyreVoice::kGround` in `tyre_voice.cpp` |
| Exhaust tone | the car's row in `engineSpec()` |
| Load and rev response | `EngineVoice::control` |

Render a scene with `sound_render`, listen, repeat. `audio_tests` checks pitch,
levels, silence when paused or muted, clipping and CPU cost.

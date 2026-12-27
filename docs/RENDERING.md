# Rendering

Contracts between the C++ renderer (`native/src/render/`) and the shaders
(`native/shaders/`). If you change one side, change the other.

## Conventions

- World space is metres, y up. Shading happens in linear HDR; only the final
  target is display-encoded.
- Depth is reversed-Z with an infinite far plane: 1 at the near plane, 0 at
  infinity, `GL_GREATER` tests. Shadow and sky-occlusion maps use normal depth.
- "Unjittered" matrices (`NJ`) exclude the TAA sub-pixel offset. Velocity always
  uses them.

## Frame graph

| # | Pass | Shader | Target |
|---|---|---|---|
| 1 | Tyre ruts | `rut` | 2048² RGBA16F, 61.44 m window that scrolls with the car |
| 2 | Sky and environment | `sky_lut`, `env` | 192x128 sky LUT; 128² prefiltered cube, 16² irradiance cube, refreshed over several frames |
| 3 | Shadows | depth variants | 4-layer depth array; 1024 / 1536 / 2048 by quality |
| 4 | Sky occlusion | depth variants | 256² overhead depth, 128 m wide |
| 5 | Planar reflection | `planar_sky`, reflection variants | half res with mips; only near reflective surfaces |
| 6 | G-buffer | G-buffer variants | see below |
| 7 | Ambient occlusion | `lindepth`, `ssao`, `ssao_blur` | half res |
| 8 | Lighting, sky, fog | `deferred` | RGBA16F |
| 9 | Lake water | `water` | RGBA16F, reads a copy of the scene |
| 10 | Volumetric light | `volumetric`, `volume_apply` | quarter res, added |
| 11 | Glass, particles, rain and snow | `glass`, `particle`, `precip` | RGBA16F, premultiplied alpha |
| 12 | Heat shimmer offsets | `particle` with `uShimmer` = 1 | half res |
| 13 | Temporal AA | `taa` | RGBA16F history pair |
| 14 | Motion blur | `velmax`, `motionblur` | 16-pixel velocity tiles, then full res |
| 15 | Bloom and exposure | `bloom`, `exposure` | 6-level chain; 1x1 adapted exposure |
| 16 | ACES, LUT, output | `tonemap` | output-size RGBA8 |

Cascades cover about 15, 56, 210 and 800 m (the first is 9 m in the cockpit).
Cascades 0 and 1 are redrawn every frame, 2 every second frame, and 3 every
fourth.

Low quality skips grass and volumetric light. High quality adds grass shadows,
more shadow samples and the full particle count for rain and snow.

## `Frame` uniform block

`layout(std140, binding = 0)`, uploaded once per frame. Declared in
`common.glsl`, mirrored by `FrameUBO` in `renderer.h`. Use only `mat4` and
`vec4` members, in the same order on both sides, so std140 adds no padding.

| Member | Contents |
|---|---|
| `uView`, `uProj`, `uViewProj`, `uInvViewProj` | Camera, jittered |
| `uViewProjNJ`, `uPrevViewProjNJ` | This and last frame, unjittered |
| `uShadow[4]` | World to shadow UV and depth, per cascade |
| `uCarInv` | World to vehicle space |
| `uCascadeSize` | World width of each cascade (m) |
| `uCam` | Eye xyz; time (s) |
| `uSunDir` | Direction to the sun or moon; tan of its angular radius |
| `uSunCol` | Illuminance rgb; daylight 0..1 |
| `uWeather` | Wetness, snow cover, fog density (1/m), precipitation |
| `uWind` | Wind xz, cloud cover, storminess |
| `uRes` | Internal width, height, and their reciprocals |
| `uInfo` | Frame index, dt, near plane, quality 0..2 |
| `uRut` | Rut window centre xz, size (m), 1/size |
| `uTop` | Sky-occlusion centre xz, half extent, top height |
| `uPlane`, `uPlaneInfo` | Reflection plane; enabled, height tolerance (m), top mip |
| `uHeadPos[2]`, `uHeadDir`, `uHeadCol` | Headlights |
| `uTailPos[2]`, `uTailCol` | Tail and brake lights |
| `uLampPos[8]`, `uLampCol` | Nearest tunnel lamps; count in `uLampCol.w` |

## Texture units

Sampler names map to fixed units when a program links (`gl.cpp`), so passes only
bind textures. A new sampler name must be added to that table.

| Unit | Samplers |
|---|---|
| 0, 1 | `uMatA`, `uMatB` |
| 2 | `uRutMap` |
| 3, 4 | `uShadowCmp` (comparison), `uShadowRaw` (raw depth, same texture) |
| 5, 6 | `uEnv`, `uIrr` |
| 7 | `uTopMap` |
| 8 | `uPlanar` |
| 9 | `uSkyLut` |
| 10 | `uBaseMap`, `uImpA`, `uG0`, `uScene`, `uTex`, `uCur` |
| 11 | `uNormMap`, `uImpN`, `uG1`, `uHist`, `uPrev`, `uBloom` |
| 12 | `uAoMap`, `uG2`, `uVel`, `uExpTex` |
| 13 | `uLeaf`, `uDepth` |
| 14 | `uSsao`, `uLin`, `uTile` |
| 15 | `uVol`, `uShim`, `uLut` |

Samplers that share a unit cannot be used in the same program.

## Material contract

An opaque material's fragment shader includes `surface.glsl`, fills a `Surface`
and calls `emit(surface, worldPos)`.

| Field | Range | Meaning |
|---|---|---|
| `albedo` | linear 0..1 | Base colour; emitted colour when `emit` > 0 |
| `ao` | 0..1 | Baked occlusion |
| `N` | unit, world | Shading normal |
| `rough` | 0..1 | Ice, wet tarmac and paint low; rubber, dirt and worn asphalt high |
| `metal` | 0..1 | Metallic |
| `coat` | 0..1 | Clearcoat strength |
| `sss` | 0..1 | Light passing through: foliage, snow, lamp lenses |
| `emit` | 0..255 | Emission multiplier, stored as a log |

`Renderer::buildPrograms` compiles each material three times:

| Define | Result |
|---|---|
| `GBUFFER` | Writes the G-buffer |
| `REFLECTION` | Shades directly with a cheaper model, for the planar pass |
| `DEPTH_ONLY` | Alpha test only, for shadows |

`GBUFFER` vertex shaders must also write `vClip` and `vPrevClip`, the unjittered
clip positions for this and the last frame.

| G-buffer target | Format | Contents |
|---|---|---|
| 0 | SRGB8_ALPHA8 | Albedo, baked AO |
| 1 | RGBA8 | Octahedral normal (12+12 bits), roughness |
| 2 | RGBA8 | Metal, clearcoat, subsurface, `log2(1 + emit) / 8` |
| 3 | RG16F | Screen motion in UV units |

### Baked ground materials

`bake_material.frag` generates ten tileable 1024² layers from multi-octave noise
at startup. `uMatA` holds albedo and height; `uMatB` holds normal xy, roughness
and AO. Layers: 0 grass, 1 mud, 2 rock, 3 snow, 4 sand, 5 asphalt, 6 ice,
7 concrete, 8 forest floor, 9 gravel.

### Rut map

| Channel | Contents |
|---|---|
| r | Pressed depth (m) |
| g | Berm height (m) |
| b | Rubber laid down |
| a | Churned soil |

`sampleRut(xz)` converts height to a gradient and fades out at the window edge.

## Per-draw uniforms

| Shader | Uniform | Contents |
|---|---|---|
| all geometry | `uVP` | View-projection of the current view |
| `terrain` | `uChunk` | Origin xz, vertex spacing, morph start distance |
| `car` | `uModel`, `uPrevModel` | Part transforms |
| `car` | `uBase` | Base colour rgb, metallic |
| `car` | `uMat` | Roughness, clearcoat, emission, subsurface |
| `car` | `uUVX` | Normal-map scale xy and strength, base-map flag |
| `car` | `uStripe` | Twin racing stripes: centre offset, half width (0 = none) |
| `car` | `uKind` | Paint flag, tyre flag, grime, snow grime |
| `car` | `uDentP[8]`, `uDentD[8]`, `uDents` | Dent centres, directions, count |
| `impostor` | `uFacing`, `uFade` | View origin or light direction; cut-in distances |
| `grass` | `uGrassR` | Draw radius (m) |
| `water` | `uLake` | Centre xz, radius, level |
| `motionblur`, `velmax` | `uShutter` | Shutter fraction, normalised to 60 Hz |
| `taa`, `exposure` | `uReset` | 1 discards history (camera cut) |
| `tonemap` | `uOut`, `uEV` | Output size; photo-mode exposure offset |

## Adding a material

1. Write `foo.vert` and `foo.frag`; include `common.glsl` first, then
   `surface.glsl`.
2. Fill a `Surface` and call `emit`.
3. Build it with `set("foo.vert", "foo.frag")` in `buildPrograms`.
4. Draw it in the shadow, planar and G-buffer passes in `Renderer::render`.

F5 in the running app recompiles the shaders. It reads the copy in the app
bundle (`data/carrace/shaders`), so edit those files or rebuild.

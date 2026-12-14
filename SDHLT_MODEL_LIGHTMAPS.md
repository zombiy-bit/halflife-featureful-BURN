# SDHLT studio-model lightmaps (Xash3D FWGS OpenGL)

The experimental client reads the compiler's `SDHLT_MDL_LIGHTING` BSPX lump.
New compiler builds use SDML v3: each MDL material texture is stored as its own record, and each record carries one indexed RGB lightmap plane per active baked lightstyle. The original albedo remains the Xash-loaded MDL material texture. The client uploads the baked style planes once, then uses a GLSL/FBO pass to combine the albedo with the current lightstyle weights on the GPU. It does not interpret the runtime GL texture index as an MDL byte offset and does not upload a newly CPU-composited albedo texture for every lightstyle change.

## SDML versions

- **v1**: legacy helper-MDL overlay path. Retained temporarily for compatibility only.
- **v2**: one precombined indexed diffuse-times-lightmap texture plus a separate reduced lightmap. Static style 0 only.
- **v3**: separate indexed RGB light layers keyed by GoldSrc/Xash lightstyle IDs, with a coverage mask per layer and an optional transparency mask. No precombined baked image is needed in BSPX because the source MDL provides the diffuse albedo.

The v3 record is per source MDL texture index. This is intentional: an MDL may contain many separate BMP materials, and every texture is baked independently. The current v3 format still uses the source MDL ST UV channel; it does not yet solve overlapping/mirrored UV islands.

## Live lightstyles

The client reads current style intensities through Xash3D FWGS render API v37:
- `RenderGetParm(PARM_LIGHTSTYLEVALUE, styleId)` provides the current fixed-point intensity (256 is the normal/default scale).
- When any referenced style intensity changes, the client updates the material's composite texture with a fullscreen GPU pass into an FBO. Albedo and per-style light textures are sampled directly by GLSL; no per-pixel CPU composition or full texture upload is performed during animation.
- Style planes and the composite use base-level filtering without mipmaps to avoid regenerating a full mip chain on every animated update. This trades some distant-texture filtering quality for more consistent update performance.
- The model is still drawn through the original studio geometry path once. The client temporarily swaps the material's `mstudiotexture_t::index`, calls `StudioDrawPoints()`, then restores the original texture index. No extra geometry/lightmap draw pass is used by SDML v2/v3.

SDML v3 requires a full style-aware SDHLRAD bake. The legacy `-mdllightcheap` approximation intentionally produces only style 0, so it cannot produce animated lightstyle layers.

## Required network setup

The compiler adds `sdhlt_mdl_lightmap` to each baked entity. The server stores the tagged 32-bit value in `pev->iuser1`; `AddToFullPack` copies it to `entity_state_t.iuser1`. Copy the branch's `network/delta.lst` to the mod root as `<mod>/delta.lst`. The server DLL, client DLL, and delta definition must come from matching builds.

## Recompiling a map with the same name

After compiling and loading a replacement BSP with the same map name, run:

```
sdhlt_reload_lightmaps
```

This releases the BSPX-created engine texture objects, clears the client's lightmap cache and reloads the current BSPX data on the next studio-model draw. Switching to a different BSP path clears the cache automatically. A full game restart should not be necessary.

## Current limitations

- Xash3D FWGS desktop OpenGL / render API v37 with GLSL 1.20 and framebuffer-object support. The GPU must expose at least one texture image unit for albedo plus one additional unit per baked lightstyle layer; materials exceeding the available unit count are skipped.
- Animated lightstyles are available only for styles for which SDHLRAD actually exported an independent layer. Unbaked/unsupported styles cannot illuminate the model at runtime.
- The GPU FBO pass still shades the complete affected material texture when a referenced style changes, but avoids CPU pixel loops, full texture data uploads, and mip-chain regeneration. The studio mesh itself is still submitted only once.
- Uses the original MDL ST UV channel, not an independent lightmap UV channel. Overlapping/mirrored UV islands can therefore blend their baked lighting.
- The per-texture record layout already handles models with multiple separate MDL material textures (e.g. ten BMPs); it does not merge them into one texture.
- Baked shading uses the model's default sequence pose; static props are the intended target.
- Legacy SDML v1 helper-MDL compatibility is temporary. New SDML v2/v3 maps do not need helper MDLs or lightmap `.res` entries.

## Planned independent lightmap UV

The next geometry-format revision should store the lightmap mapping per material/submodel and per triangle corner, rather than assuming one global UV set. A model with ten original BMP materials should remain ten independently addressable material slots (or use explicit atlas-page IDs with per-triangle material/page references). The client must temporarily replace the relevant triangle-corner ST coordinates and restore them after the single studio draw. This is the intended route to avoid overlapping/mirrored UV collisions without merging or losing the model's original material layout.

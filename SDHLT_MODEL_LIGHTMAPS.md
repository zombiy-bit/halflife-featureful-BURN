# SDHLT studio-model lightmaps (Xash3D FWGS OpenGL)

The client reads the compiler's `SDHLT_MDL_LIGHTING` BSPX lump. The active format is **SDML v4**. This branch is an experimental implementation for the SDHLT test map; it intentionally no longer accepts the old helper-MDL/v1, precombined-v2, or shared-ST-v3 formats.

## SDML v4 per-material atlases

Each record describes one original MDL material slot. Separate BMP materials remain separate records and separate GPU textures; the compiler does not merge them into one material.

For each material, SDHLRAD:

- Finds connected UV charts from the source MDL triangle-command vertices. Charts sharing a source command vertex stay together; overlapping or mirrored charts with separate command vertices are packed into separate non-overlapping atlas rectangles.
- Builds a matching diffuse/albedo atlas from the original material, including the transparent-index mask when present.
- Bakes one indexed RGB light plane and coverage mask for each exported GoldSrc lightstyle.
- Exports a remap table from each source MDL command-vertex S/T byte offset to its packed atlas UV.

The client temporarily changes the material's texture index, dimensions and complete 32-bit flags word, patches the recorded command-vertex S/T pairs, and submits all bodyparts through the normal `StudioDrawPoints()` path. It then restores the original texture metadata, complete flags word and UV bytes. Before patching, the SDK validates that every remap offset is an actual S/T field in a terminated MDL GL-command stream and rejects duplicate or unsafe entries. No helper MDL, `.res` entry, extra geometry pass, or CPU-precombined diffuse texture is used.

## Live lightstyles

The client reads current style intensities through Xash3D FWGS render API v37. `RenderGetParm(PARM_LIGHTSTYLEVALUE, styleId)` provides the current fixed-point intensity (256 is the normal/default scale).

The source albedo atlas and the separate indexed style layers are uploaded to GPU textures. A GLSL 1.20/FBO pass combines them using the current style weights. When a lightstyle changes, only the material's composite GPU texture is redrawn; CPU-side full-texture recomposition and texture re-upload are avoided.

The albedo atlas and final model texture use `TF_NOMIPMAP | TF_ALLOW_NEAREST`, so the material texture filtering follows `gl_texture_nearest`. Individual lightstyle layer textures deliberately use `TF_NOMIPMAP` without `TF_ALLOW_NEAREST`, so the shader samples those intermediate planes linearly regardless of that cvar. There is an important limitation: the FBO then writes albedo multiplied by lighting into one final material texture, and that final texture still uses `TF_ALLOW_NEAREST`. Therefore the final combined result can still become nearest-filtered. Keeping the lightmap soft independently all the way through the model draw requires a renderer path that samples albedo and lighting as separate textures (or a dedicated prefilter stage); the current one-texture composite does not fully separate their final sampler state.

## Incremental first-use preparation

The client starts reading and parsing BSPX from `HUD_Frame`, before a tagged model needs to draw. It prepares all model/material records incrementally in 64-row batches. Tagged models continue to use their original textures until every BSPX material atlas has finished preparation; then the complete set is enabled together, avoiding per-model lightmap pop-in. The actual BSP read still uses synchronous `COM_LoadFile`, and GL texture uploads/FBO composites remain individual GPU operations.

## Required network setup

The compiler adds `sdhlt_mdl_lightmap` to each baked entity. The server stores the tagged 32-bit value in `pev->iuser1`; `AddToFullPack` copies it to `entity_state_t.iuser1`. Copy the branch's `network/delta.lst` to the mod root as `<mod>/delta.lst`. The server DLL, client DLL, and delta definition must come from matching builds.

## Recompiling a map with the same name

A changed BSP path is detected automatically. A backwards client-time reset, a change to the world-model/cache pointer, and `HUD_Reset` also clear the old cache, including same-name map restarts. For a replacement BSP loaded without any of those signals, run:

```
sdhlt_reload_lightmaps
```

This releases the BSPX-created engine texture objects, clears the client's parser and texture caches, and reloads the current BSPX data on subsequent model draws. Switching to a different BSP path clears the cache automatically.

## Current limitations

- Requires Xash3D FWGS desktop OpenGL, render API v37, GLSL 1.20, framebuffer-object support, and at least one texture image unit for albedo plus one additional unit per baked lightstyle layer. Materials exceeding the available unit count are skipped.
- Only styles exported by SDHLRAD can affect the model at runtime.
- The FBO pass redraws the complete material atlas when a referenced style changes. The model geometry itself is still submitted once.
- BSPX loading begins before the first tagged model draw, but reading the BSP file itself remains synchronous and may still cause a short stall.
- SDHLT-burn v4.6.2 introduced geometry-derived atlas coordinates for planar and near-planar source UV charts, with source-albedo resampling and chart-owner-aware dilation. Strongly curved or folded charts retain source-UV mapping as a safe fallback.
- SDHLT-burn v4.6.3 aligns geometric atlas axes to the average 3D source S/T gradient directions and derives isotropic texel density from source UV area versus 3D surface area. This avoids arbitrary atlas rotation and severe downsampling. The compiler logs the derived texel-density range for each model.
- SDHLT-burn v4.6.4 assigns each reduced-resolution lightmap texel to one triangle instead of averaging contributions from unrelated overlapping triangle footprints. Pixel-centre hits take priority over conservative edge-only coverage.
- Geometry projection is accepted only for very-near-planar charts whose projected triangles do not overlap. Curved, folded, or self-overlapping charts fall back to source UV mapping rather than generating a folded geometric atlas.
- Chart connectivity is now scoped to an MDL material slot. If any eligible diffuse facet in a material lacks a safe UV remap, the compiler leaves that entire material slot on its original texture rather than partially switching it to an atlas.
- The SDML v4 BSPX record format and client SDK parser are unchanged.
- SDHLT-burn v4.6.5 improves polygon-seam sampling without changing SDML v4: duplicated mesh edges with matching source S/T can be joined into one chart; low-resolution texels accumulate fractional triangle coverage; lightmap upscaling filters within one chart owner; and ray origins use an outward-oriented geometric face normal with a 0.05-unit near-hit threshold for model blockers.
- Baked shading uses the model's default sequence pose; static props are the intended target.
- **SDML v4 is required.** Old test BSPs using helper MDLs or SDML v2/v3 must be recompiled with the v4 compiler.

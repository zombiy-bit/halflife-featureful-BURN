# SDHLT studio-model lightmaps (Xash3D FWGS OpenGL)

The client reads the compiler's `SDHLT_MDL_LIGHTING` BSPX lump. The active format is **SDML v4**. This branch is an experimental implementation for the SDHLT test map; it intentionally no longer accepts the old helper-MDL/v1, precombined-v2, or shared-ST-v3 formats.

## SDML v4 per-material atlases

Each record describes one original MDL material slot. Separate BMP materials remain separate records and separate GPU textures; the compiler does not merge them into one material.

For each material, SDHLRAD:

- Finds connected UV charts from the source MDL triangle-command vertices. Charts sharing a source command vertex stay together; overlapping or mirrored charts with separate command vertices are packed into separate non-overlapping atlas rectangles.
- Builds a matching diffuse/albedo atlas from the original material, including the transparent-index mask when present.
- Bakes one indexed RGB light plane and coverage mask for each exported GoldSrc lightstyle.
- Exports a remap table from each source MDL command-vertex S/T byte offset to its packed atlas UV.

The client temporarily changes that material's texture index and dimensions, patches the recorded command-vertex S/T pairs, calls the normal `StudioDrawPoints()` once, and restores the original texture metadata and UV bytes immediately afterwards. No helper MDL, `.res` entry, extra geometry pass, or CPU-precombined diffuse texture is used.

## Live lightstyles

The client reads current style intensities through Xash3D FWGS render API v37. `RenderGetParm(PARM_LIGHTSTYLEVALUE, styleId)` provides the current fixed-point intensity (256 is the normal/default scale).

The source albedo atlas and the separate indexed style layers are uploaded to GPU textures. A GLSL 1.20/FBO pass combines them using the current style weights. When a lightstyle changes, only the material's composite GPU texture is redrawn; CPU-side full-texture recomposition and texture re-upload are avoided.

SDHLT atlas, style and composite textures are created with `TF_NOMIPMAP | TF_ALLOW_NEAREST`. Therefore `gl_texture_nearest 1` also switches these non-mipmapped textures to nearest filtering; without `TF_ALLOW_NEAREST`, Xash3D intentionally keeps non-mipmapped textures linear-filtered.

## Incremental first-use preparation

BSPX material records are parsed one per rendered frame. Albedo atlas conversion and style-layer expansion are processed in 64-row batches, with GPU textures created when their CPU-side data is ready. This distributes the initial CPU preparation over frames instead of converting every atlas and every style layer during the first model draw. The actual GL texture upload and the final FBO composite still happen as individual GPU operations.

## Required network setup

The compiler adds `sdhlt_mdl_lightmap` to each baked entity. The server stores the tagged 32-bit value in `pev->iuser1`; `AddToFullPack` copies it to `entity_state_t.iuser1`. Copy the branch's `network/delta.lst` to the mod root as `<mod>/delta.lst`. The server DLL, client DLL, and delta definition must come from matching builds.

## Recompiling a map with the same name

After compiling and loading a replacement BSP with the same map name, run:

```
sdhlt_reload_lightmaps
```

This releases the BSPX-created engine texture objects, clears the client's parser and texture caches, and reloads the current BSPX data on subsequent model draws. Switching to a different BSP path clears the cache automatically.

## Current limitations

- Requires Xash3D FWGS desktop OpenGL, render API v37, GLSL 1.20, framebuffer-object support, and at least one texture image unit for albedo plus one additional unit per baked lightstyle layer. Materials exceeding the available unit count are skipped.
- Only styles exported by SDHLRAD can affect the model at runtime.
- The FBO pass redraws the complete material atlas when a referenced style changes. The model geometry itself is still submitted once.
- UV charting preserves the source UV parameterization and separates disconnected/overlapping source charts. It is not a new geometric unwrap for arbitrary curved surfaces.
- Baked shading uses the model's default sequence pose; static props are the intended target.
- **SDML v4 is required.** Old test BSPs using helper MDLs or SDML v2/v3 must be recompiled with the v4 compiler.

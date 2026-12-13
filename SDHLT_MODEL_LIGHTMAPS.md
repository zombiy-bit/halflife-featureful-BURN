# SDHLT studio-model lightmaps (Xash3D FWGS OpenGL)

The experimental client reads the compiler's `SDHLT_MDL_LIGHTING` BSPX lump.
New compiler builds use SDML v2: the lump contains a precombined indexed
texture (source diffuse multiplied by the baked lightmap), plus the separate
reduced-resolution lightmap samples and their palette. No helper MDL files or
lightmap entries in `maps/<map>.res` are required for v2 maps.

The client uses Xash3D FWGS render API v37 (`GL_CreateTexture` /
`GL_FreeTexture`) to create engine-owned textures from the BSPX data. During
the original studio draw it temporarily swaps the matching
`mstudiotexture_t::index`, calls `StudioDrawPoints()` once, and restores the
original model texture indices. This avoids a second geometry pass. It is a
single-pass precombined-texture path, not two-unit GPU multitexturing; the
independent lightmap layer remains in BSPX for a future runtime lightstyle
implementation.

## Required network setup

The compiler adds `sdhlt_mdl_lightmap` to each baked entity. The server stores
the tagged 32-bit value in `pev->iuser1`; `AddToFullPack` copies it to
`entity_state_t.iuser1`. Copy the branch's `network/delta.lst` to the mod
root as `<mod>/delta.lst`. It includes a 32-bit `entity_state_t.iuser1`
entry. The server DLL, client DLL, and delta definition must come from matching
builds.

## Recompiling a map with the same name

After compiling and loading a replacement BSP with the same map name, run:

```
sdhlt_reload_lightmaps
```

This releases the BSPX-created engine texture objects, clears the client's
lightmap cache and reloads the current BSPX data on the next studio-model draw.
Switching to a different BSP path clears the cache automatically. A full game
restart should not be necessary.

For SDML v1 maps, the client retains the older helper-MDL overlay path for
backward compatibility. New SDML v2 maps do not need helper MDLs or lightmap
`.res` entries.

## Current limitations

- Xash3D FWGS OpenGL / render API v37 only.
- Static style 0 only; dynamic/animated lightstyles are not applied yet.
- Uses the original MDL ST UV channel, not an independent lightmap UV channel.
- Baked shading uses the model's default sequence pose; static props are the
  intended target.
- The baked replacement is a palette-quantized full-resolution texture;
  the separate, reduced-resolution lightmap is also preserved in BSPX.

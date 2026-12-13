#ifndef SDHLT_MODEL_LIGHTMAPS_H
#define SDHLT_MODEL_LIGHTMAPS_H

/* Must stay byte-for-byte compatible with SDHLT-burn's BSPX payload. */
#define SDHLT_MDL_LIGHTMAPS_BSPX_NAME "SDHLT_MDL_LIGHTMAPS"
#define SDHLT_MDL_LIGHTMAPS_MAGIC "SDLM"
#define SDHLT_MDL_LIGHTMAPS_VERSION 1
#define SDHLT_MDL_LIGHTMAPS_MAX_STYLES 4
#define SDHLT_MDL_LIGHTMAPS_MODEL_NAME 64
#define SDHLT_MDL_LIGHTMAPS_TEXTURE_NAME 64

#pragma pack(push, 1)
typedef struct sdhlt_mdl_lm_header_s
{
    char magic[4];
    unsigned int version;
    unsigned int instanceCount;
} sdhlt_mdl_lm_header_t;

typedef struct sdhlt_mdl_lm_instance_s
{
    char modelName[SDHLT_MDL_LIGHTMAPS_MODEL_NAME];
    float origin[3];
    float angles[3];
    float scale[3];
    int body;
    unsigned int textureCount;
} sdhlt_mdl_lm_instance_t;

typedef struct sdhlt_mdl_lm_texture_s
{
    char textureName[SDHLT_MDL_LIGHTMAPS_TEXTURE_NAME];
    unsigned int textureIndex;
    unsigned int width;
    unsigned int height;
    unsigned int skinRefCount;
    unsigned char styleCount;
    unsigned char styleIds[SDHLT_MDL_LIGHTMAPS_MAX_STYLES];
} sdhlt_mdl_lm_texture_t;
#pragma pack(pop)

#endif

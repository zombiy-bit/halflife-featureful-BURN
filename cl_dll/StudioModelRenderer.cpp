//========= Copyright (c) 1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

// studio_model.cpp
// routines for setting up to draw 3DStudio models

#include "windows_lean.h"
#include "const.h"
#include "cl_entity.h"
#include "render_api.h"
#include "gl_dynamic.h"

#include <cstdlib>
#include <cstring>
#include <math.h>
#include <stdio.h>
#include <map>
#include <set>
#include <string>
#include "hud.h"
#include "cl_util.h"
#include "com_model.h"
#include "studio.h"
#include "cl_entity.h"
#include "dlight.h"
#include "triangleapi.h"

#include "studio_util.h"
#include "r_studioint.h"

#include "StudioModelRenderer.h"
#include "GameStudioModelRenderer.h"

#include <vector>
#include "clamp.h"

// The global studio API is defined below; declare it before the SDHLT helpers.
extern engine_studio_api_t IEngineStudio;
extern render_api_t *g_SDHLTRenderAPI;

#if OPENGL_AVAILABLE
#define GL_CLAMP_TO_EDGE 0x812F

static GLuint g_iBlankTex = 0;

struct SDHLTModelLightmapAsset
{
	bool attempted;
	model_t* model;
	int textureCount;
	int whiteTextureIndex;
	int lastAttemptFrame;
	std::vector<int> textureIndices;

	SDHLTModelLightmapAsset()
		: attempted(false), model(NULL), textureCount(0), whiteTextureIndex(0), lastAttemptFrame(-100000)
	{
	}
};

struct SDHLTModelLightmapV2Record
{
	unsigned int textureWidth, textureHeight, sampleWidth, sampleHeight;
	unsigned int recordFlags, bakedEncoding, lightEncoding;
	std::vector<unsigned char> bakedPalette, bakedIndices, lightPalette, lightIndices, alphaMask;
};
struct SDHLTModelLightmapV3Layer
{
	unsigned int encoding;
	std::vector<unsigned char> palette, indices, mask;
};
struct SDHLTModelLightmapV3UVEntry
{
	unsigned int offset;
	unsigned short u, v;
};
struct SDHLTModelLightmapV3Record
{
	unsigned int textureWidth, textureHeight, sampleWidth, sampleHeight, recordFlags;
	unsigned int sourceTextureWidth, sourceTextureHeight, uvFormat, albedoEncoding;
	bool hasAtlasAlbedo;
	std::vector<unsigned char> albedoPalette, albedoIndices;
	std::vector<unsigned char> alphaMask;
	std::vector<SDHLTModelLightmapV3UVEntry> uvMap;
	std::map<unsigned int, SDHLTModelLightmapV3Layer> layers;
	SDHLTModelLightmapV3Record()
		: textureWidth(0), textureHeight(0), sampleWidth(0), sampleHeight(0), recordFlags(0),
		  sourceTextureWidth(0), sourceTextureHeight(0), uvFormat(0), albedoEncoding(0), hasAtlasAlbedo(false)
	{
	}
};
struct SDHLTModelLightmapV3PreparedLayer
{
	int textureIndex;
	SDHLTModelLightmapV3PreparedLayer() : textureIndex(0) {}
};
struct SDHLTModelLightmapV3PreparedTexture
{
	std::vector<SDHLTModelLightmapV3PreparedLayer> layers;
	bool pending;
	bool failed;
	unsigned int pendingStyleId;
	unsigned int pendingNextRow;
	std::vector<unsigned char> pendingSampleIndices;
	std::vector<unsigned char> pendingPixels;
	SDHLTModelLightmapV3PreparedTexture()
		: pending(false), failed(false), pendingStyleId(0), pendingNextRow(0)
	{
	}
};
static std::map<int, std::map<int, SDHLTModelLightmapV2Record> > g_SDHLTModelLightmapV2Records;
static std::map<int, std::map<int, SDHLTModelLightmapV3Record> > g_SDHLTModelLightmapV3Records;
static std::map<int, std::map<int, SDHLTModelLightmapV3Record> > g_SDHLTModelLightmapV4Records;
static std::map<int, std::map<int, int> > g_SDHLTAlbedoAtlasIndices;
static int g_SDHLTLastPrepareFrame = -100000;
static std::map<int, std::map<int, SDHLTModelLightmapV3PreparedTexture> > g_SDHLTPreparedStyleTextures;
static std::map<int, std::map<int, std::vector<int> > > g_SDHLTLastStyleValues;
static std::map<int, std::map<int, int> > g_SDHLTBakedTextureIndices;
static std::map<int, std::vector<unsigned int> > g_SDHLTOwnedBakedTextures;
static size_t g_SDHLTBakedTextureBytes = 0;
static const size_t SDHLT_MAX_BSPX_PAYLOAD_BYTES = 256u * 1024u * 1024u;
static const size_t SDHLT_MAX_BAKED_TEXTURE_BYTES = 512u * 1024u * 1024u;
static std::map<int, std::set<int> > g_SDHLTModelLightmapRecords;
static std::map<int, SDHLTModelLightmapAsset> g_SDHLTModelLightmapAssets;
static std::string g_SDHLTLoadedMap;
static std::string g_SDHLTMapName;
static bool g_SDHLTMapLoadAttempted = false;
static int g_SDHLTMapLastAttemptFrame = -100000;
static std::set<int> g_SDHLTLoggedEntities;
static std::set<int> g_SDHLTLoggedOverlays;
static bool g_SDHLTLoggedMissingGL = false;

#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_FRAMEBUFFER_BINDING
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_FRAMEBUFFER_COMPLETE
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif
#ifndef GL_TEXTURE_BINDING_2D
#define GL_TEXTURE_BINDING_2D 0x8069
#endif
#ifndef GL_CURRENT_PROGRAM
#define GL_CURRENT_PROGRAM 0x8B8D
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_INFO_LOG_LENGTH
#define GL_INFO_LOG_LENGTH 0x8B84
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif

typedef GLuint (APIENTRY *SDHLTGLCreateShaderFn)(GLenum);
typedef void (APIENTRY *SDHLTGLShaderSourceFn)(GLuint, GLsizei, const char * const *, const GLint *);
typedef void (APIENTRY *SDHLTGLCompileShaderFn)(GLuint);
typedef void (APIENTRY *SDHLTGLGetShaderivFn)(GLuint, GLenum, GLint *);
typedef void (APIENTRY *SDHLTGLGetShaderInfoLogFn)(GLuint, GLsizei, GLsizei *, char *);
typedef void (APIENTRY *SDHLTGLDeleteShaderFn)(GLuint);
typedef GLuint (APIENTRY *SDHLTGLCreateProgramFn)(void);
typedef void (APIENTRY *SDHLTGLAttachShaderFn)(GLuint, GLuint);
typedef void (APIENTRY *SDHLTGLinkProgramFn)(GLuint);
typedef void (APIENTRY *SDHLTGLGetProgramivFn)(GLuint, GLenum, GLint *);
typedef void (APIENTRY *SDHLTGLGetProgramInfoLogFn)(GLuint, GLsizei, GLsizei *, char *);
typedef void (APIENTRY *SDHLTGLDeleteProgramFn)(GLuint);
typedef void (APIENTRY *SDHLTGLUseProgramFn)(GLuint);
typedef GLint (APIENTRY *SDHLTGLGetUniformLocationFn)(GLuint, const char *);
typedef void (APIENTRY *SDHLTGLUniform1iFn)(GLint, GLint);
typedef void (APIENTRY *SDHLTGLUniform1fFn)(GLint, GLfloat);
typedef void (APIENTRY *SDHLTGLGenFramebuffersFn)(GLsizei, GLuint *);
typedef void (APIENTRY *SDHLTGLBindFramebufferFn)(GLenum, GLuint);
typedef void (APIENTRY *SDHLTGLFramebufferTexture2DFn)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef GLenum (APIENTRY *SDHLTGLCheckFramebufferStatusFn)(GLenum);
typedef void (APIENTRY *SDHLTGLDeleteFramebuffersFn)(GLsizei, const GLuint *);
typedef void (APIENTRY *SDHLTGLViewportFn)(GLint, GLint, GLsizei, GLsizei);
typedef void (APIENTRY *SDHLTGLBeginFn)(GLenum);
typedef void (APIENTRY *SDHLTGLEndFn)(void);
typedef void (APIENTRY *SDHLTGLTexCoord2fFn)(GLfloat, GLfloat);
typedef void (APIENTRY *SDHLTGLVertex2fFn)(GLfloat, GLfloat);
typedef void (APIENTRY *SDHLTGLColorMaskFn)(GLboolean, GLboolean, GLboolean, GLboolean);

struct SDHLTGLComposerAPI
{
	bool attempted;
	bool available;
	GLuint framebuffer;
	SDHLTGLCreateShaderFn CreateShader;
	SDHLTGLShaderSourceFn ShaderSource;
	SDHLTGLCompileShaderFn CompileShader;
	SDHLTGLGetShaderivFn GetShaderiv;
	SDHLTGLGetShaderInfoLogFn GetShaderInfoLog;
	SDHLTGLDeleteShaderFn DeleteShader;
	SDHLTGLCreateProgramFn CreateProgram;
	SDHLTGLAttachShaderFn AttachShader;
	SDHLTGLinkProgramFn LinkProgram;
	SDHLTGLGetProgramivFn GetProgramiv;
	SDHLTGLGetProgramInfoLogFn GetProgramInfoLog;
	SDHLTGLDeleteProgramFn DeleteProgram;
	SDHLTGLUseProgramFn UseProgram;
	SDHLTGLGetUniformLocationFn GetUniformLocation;
	SDHLTGLUniform1iFn Uniform1i;
	SDHLTGLUniform1fFn Uniform1f;
	SDHLTGLGenFramebuffersFn GenFramebuffers;
	SDHLTGLBindFramebufferFn BindFramebuffer;
	SDHLTGLFramebufferTexture2DFn FramebufferTexture2D;
	SDHLTGLCheckFramebufferStatusFn CheckFramebufferStatus;
	SDHLTGLDeleteFramebuffersFn DeleteFramebuffers;
	SDHLTGLViewportFn Viewport;
	SDHLTGLBeginFn Begin;
	SDHLTGLEndFn End;
	SDHLTGLTexCoord2fFn TexCoord2f;
	SDHLTGLVertex2fFn Vertex2f;
	SDHLTGLColorMaskFn ColorMask;

	SDHLTGLComposerAPI() { memset(this, 0, sizeof(*this)); }
};

struct SDHLTGPUStyleProgram
{
	GLuint program;
	GLint albedoSampler;
	std::vector<GLint> styleSamplers;
	std::vector<GLint> styleIntensities;
	SDHLTGPUStyleProgram() : program(0), albedoSampler(-1) {}
};

static SDHLTGLComposerAPI g_SDHLTGLComposer;
static std::map<unsigned int, SDHLTGPUStyleProgram> g_SDHLTGPUStylePrograms;
static bool g_SDHLTLoggedGPUComposerFailure = false;
static void SDHLT_ShutdownGPUComposer();

static const unsigned int SDHLT_MODEL_LIGHTMAP_TAG = 0x53440000u;
static const unsigned int SDHLT_MODEL_LIGHTMAP_TAG_MASK = 0xFFFF0000u;

static bool SDHLT_IsTaggedEntity(const cl_entity_t* entity)
{
	return entity &&
		(((unsigned int)entity->curstate.iuser1 & SDHLT_MODEL_LIGHTMAP_TAG_MASK) ==
			SDHLT_MODEL_LIGHTMAP_TAG);
}

static unsigned int SDHLT_ReadLE32(const unsigned char* p)
{
	return (unsigned int)p[0] |
		((unsigned int)p[1] << 8) |
		((unsigned int)p[2] << 16) |
		((unsigned int)p[3] << 24);
}

static void SDHLT_ClearModelLightmapState()
{
	SDHLT_ShutdownGPUComposer();
	if (g_SDHLTRenderAPI && g_SDHLTRenderAPI->GL_FreeTexture)
	{
		for (std::map<int, std::vector<unsigned int> >::iterator it = g_SDHLTOwnedBakedTextures.begin();
			it != g_SDHLTOwnedBakedTextures.end(); ++it)
			for (size_t n = 0; n < it->second.size(); ++n)
				g_SDHLTRenderAPI->GL_FreeTexture(it->second[n]);
	}
	g_SDHLTOwnedBakedTextures.clear();
	g_SDHLTBakedTextureBytes = 0;
	g_SDHLTBakedTextureIndices.clear();
	g_SDHLTModelLightmapV2Records.clear();
	g_SDHLTModelLightmapV3Records.clear();
	g_SDHLTModelLightmapV4Records.clear();
	g_SDHLTAlbedoAtlasIndices.clear();
	g_SDHLTLastPrepareFrame = -100000;
	g_SDHLTPreparedStyleTextures.clear();
	g_SDHLTLastStyleValues.clear();
	g_SDHLTModelLightmapRecords.clear();
	g_SDHLTModelLightmapAssets.clear();
	g_SDHLTLoggedEntities.clear();
	g_SDHLTLoggedOverlays.clear();
}

static bool SDHLT_GetCurrentMapPaths(std::string& bspPath, std::string& mapName)
{
	if (!gEngfuncs.pfnGetLevelName)
		return false;

	const char* levelName = gEngfuncs.pfnGetLevelName();
	if (!levelName || !levelName[0])
		return false;

	bspPath.assign(levelName);
	for (size_t i = 0; i < bspPath.size(); ++i)
	{
		if (bspPath[i] == '\\')
			bspPath[i] = '/';
	}

	if (bspPath.find("maps/") == std::string::npos)
		bspPath = std::string("maps/") + bspPath;
	if (bspPath.size() < 4 || bspPath.substr(bspPath.size() - 4) != ".bsp")
		bspPath += ".bsp";

	const size_t slash = bspPath.find_last_of('/');
	mapName = (slash == std::string::npos) ? bspPath : bspPath.substr(slash + 1);
	if (mapName.size() >= 4 && mapName.substr(mapName.size() - 4) == ".bsp")
		mapName.resize(mapName.size() - 4);

	for (size_t i = 0; i < mapName.size(); ++i)
	{
		unsigned char c = (unsigned char)mapName[i];
		if (c < 32 || mapName[i] == '/' || mapName[i] == '\\' ||
			mapName[i] == ':' || mapName[i] == '*' || mapName[i] == '?' ||
			mapName[i] == '"' || mapName[i] == '<' || mapName[i] == '>' ||
			mapName[i] == '|' || mapName[i] == ' ')
			mapName[i] = '_';
	}

	return !mapName.empty();
}

static void SDHLT_LoadModelLightmapRecords(int frameCount)
{
	if (!gEngfuncs.COM_LoadFile || !gEngfuncs.COM_FreeFile)
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: COM_LoadFile/COM_FreeFile unavailable\n");
		return;
	}

	std::string bspPath;
	std::string mapName;
	if (!SDHLT_GetCurrentMapPaths(bspPath, mapName))
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: could not resolve current BSP path\n");
		return;
	}

	if (g_SDHLTLoadedMap != bspPath)
	{
		SDHLT_ClearModelLightmapState();
		g_SDHLTLoadedMap = bspPath;
		g_SDHLTMapName = mapName;
		g_SDHLTMapLoadAttempted = false;
		g_SDHLTMapLastAttemptFrame = -100000;
	}

	if (g_SDHLTMapLoadAttempted || frameCount - g_SDHLTMapLastAttemptFrame < 30)
		return;

	g_SDHLTMapLastAttemptFrame = frameCount;
	gEngfuncs.Con_DPrintf("SDHLT lightmaps: loading BSPX data from '%s'\n", bspPath.c_str());

	int fileLength = 0;
	unsigned char* fileData = (unsigned char*)gEngfuncs.COM_LoadFile(bspPath.c_str(), 5, &fileLength);
	if (!fileData || fileLength < 8)
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: COM_LoadFile failed for '%s' (length %d); will retry\n",
			bspPath.c_str(), fileLength);
		if (fileData)
			gEngfuncs.COM_FreeFile(fileData);
		return;
	}

	// Once the BSP is readable, a missing/invalid BSPX directory is a final
	// result for this map. A transient file-load failure above is retried.
	g_SDHLTMapLoadAttempted = true;
	const unsigned char* lumpData = NULL;
	int lumpLength = 0;
	const int scanStart = fileLength - 8;
	const int scanEnd = (scanStart > 8 + 32 * 128) ? scanStart - (8 + 32 * 128) : 0;
	bool foundDirectory = false;

	for (int pos = scanStart; pos >= scanEnd; --pos)
	{
		if (memcmp(fileData + pos, "BSPX", 4) != 0)
			continue;

		const unsigned int numLumps = SDHLT_ReadLE32(fileData + pos + 4);
		if (numLumps == 0 || numLumps > 128)
			continue;
		if ((unsigned long long)pos + 8ull + (unsigned long long)numLumps * 32ull != (unsigned long long)fileLength)
			continue;

		foundDirectory = true;
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: BSPX directory found (%u lump(s))\n", numLumps);
		for (unsigned int i = 0; i < numLumps; ++i)
		{
			const unsigned char* entry = fileData + pos + 8 + i * 32;
			if (strncmp((const char*)entry, "SDHLT_MDL_LIGHTING", 24) != 0)
				continue;

			const unsigned int fileOffset = SDHLT_ReadLE32(entry + 24);
			const unsigned int dataLength = SDHLT_ReadLE32(entry + 28);
			if (fileOffset > (unsigned int)fileLength ||
				dataLength > (unsigned int)fileLength - fileOffset)
			{
				gEngfuncs.Con_DPrintf("SDHLT lightmaps: BSPX lump has invalid bounds (offset %u, length %u)\n",
					fileOffset, dataLength);
				break;
			}

			lumpData = fileData + fileOffset;
			lumpLength = (int)dataLength;
			gEngfuncs.Con_DPrintf("SDHLT lightmaps: SDHLT_MDL_LIGHTING lump found (%d bytes)\n", lumpLength);
			break;
		}
		break;
	}

	if (!foundDirectory)
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: no BSPX directory found at end of '%s'\n", bspPath.c_str());
	else if (!lumpData)
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: BSPX directory has no SDHLT_MDL_LIGHTING lump\n");

	unsigned int v3ValidRecords = 0;
	unsigned int formatVersion = (lumpData && lumpLength >= 8 && memcmp(lumpData, "SDML", 4) == 0)
		? SDHLT_ReadLE32(lumpData + 4) : 0;
	if (formatVersion == 4)
	{
		unsigned int v4ValidRecords = 0;
		const unsigned int recordCount = SDHLT_ReadLE32(lumpData + 8);
		size_t v4Cursor = 12;
		const size_t headerBytes = 18u * 4u;
		unsigned long long acceptedPayloadBytes = 0;
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: SDML v4 declares %u atlas/material records\\n", recordCount);
		if (recordCount <= 131072)
		{
			for (unsigned int record = 0; record < recordCount; ++record)
			{
				if (v4Cursor > (size_t)lumpLength || headerBytes > (size_t)lumpLength - v4Cursor)
					break;
				const unsigned char* h = lumpData + v4Cursor;
				const unsigned int instanceId = SDHLT_ReadLE32(h + 0);
				const unsigned int modelId = SDHLT_ReadLE32(h + 4);
				const unsigned int textureIndex = SDHLT_ReadLE32(h + 8);
				const unsigned int sourceWidth = SDHLT_ReadLE32(h + 12);
				const unsigned int sourceHeight = SDHLT_ReadLE32(h + 16);
				const unsigned int atlasWidth = SDHLT_ReadLE32(h + 20);
				const unsigned int atlasHeight = SDHLT_ReadLE32(h + 24);
				const unsigned int sw = SDHLT_ReadLE32(h + 28);
				const unsigned int sh = SDHLT_ReadLE32(h + 32);
				const unsigned int uvChannel = SDHLT_ReadLE32(h + 36);
				const unsigned int styleCount = SDHLT_ReadLE32(h + 40);
				const unsigned int styleSentinel = SDHLT_ReadLE32(h + 44);
				const unsigned int rflags = SDHLT_ReadLE32(h + 48);
				const unsigned int uvFormat = SDHLT_ReadLE32(h + 52);
				const unsigned int uvMapCount = SDHLT_ReadLE32(h + 56);
				const unsigned int alphaBytes = SDHLT_ReadLE32(h + 60);
				const unsigned int albedoEncoding = SDHLT_ReadLE32(h + 64);
				const unsigned int albedoStreamBytes = SDHLT_ReadLE32(h + 68);
				v4Cursor += headerBytes;

				const unsigned long long fullPixels = (unsigned long long)atlasWidth * atlasHeight;
				const unsigned long long samplePixels = (unsigned long long)sw * sh;
				const unsigned int expectedAlpha = (rflags & 1u) ? (unsigned int)((fullPixels + 7ull) / 8ull) : 0u;
				const unsigned long long fixedPayload = 768ull + albedoStreamBytes;
				const bool headerValid = instanceId > 0 && instanceId <= 65535 && modelId == instanceId &&
					textureIndex < MAXSTUDIOSKINS && sourceWidth > 0 && sourceHeight > 0 &&
					sourceWidth <= 8192 && sourceHeight <= 8192 && atlasWidth > 0 && atlasHeight > 0 &&
					atlasWidth <= 8192 && atlasHeight <= 8192 && sw > 0 && sh > 0 &&
					sw <= 8192 && sh <= 8192 && uvChannel == 2 && styleCount > 0 &&
					styleCount <= 64 && styleSentinel == 0xFFFFFFFFu && (rflags & ~1u) == 0 &&
					uvFormat <= 1 && uvMapCount > 0 && uvMapCount <= 196605u &&
					alphaBytes == expectedAlpha && albedoEncoding <= 1 &&
					fullPixels <= 64ull * 1024ull * 1024ull &&
					samplePixels <= 64ull * 1024ull * 1024ull &&
					albedoStreamBytes > 0 && albedoStreamBytes <= fullPixels &&
					(albedoEncoding != 0 || albedoStreamBytes == fullPixels) &&
					fixedPayload <= (unsigned long long)((size_t)lumpLength - v4Cursor);
				if (!headerValid)
				{
					gEngfuncs.Con_DPrintf("SDHLT lightmaps: rejected SDML v4 header %u (instance %u, material %u)\\n",
						record, instanceId, textureIndex);
					break;
				}

				SDHLTModelLightmapV3Record item;
				item.textureWidth = atlasWidth;
				item.textureHeight = atlasHeight;
				item.sampleWidth = sw;
				item.sampleHeight = sh;
				item.recordFlags = rflags;
				item.sourceTextureWidth = sourceWidth;
				item.sourceTextureHeight = sourceHeight;
				item.uvFormat = uvFormat;
				item.albedoEncoding = albedoEncoding;
				item.hasAtlasAlbedo = true;
				item.albedoPalette.assign(lumpData + v4Cursor, lumpData + v4Cursor + 768u);
				v4Cursor += 768u;
				item.albedoIndices.assign(lumpData + v4Cursor, lumpData + v4Cursor + albedoStreamBytes);
				v4Cursor += albedoStreamBytes;
				unsigned long long recordPayloadBytes = fixedPayload;
				bool recordValid = true;
				bool hasStyleZero = false;

				for (unsigned int layerIndex = 0; layerIndex < styleCount; ++layerIndex)
				{
					if (v4Cursor > (size_t)lumpLength || 16u > (size_t)lumpLength - v4Cursor)
					{
						recordValid = false;
						break;
					}
					const unsigned int styleId = SDHLT_ReadLE32(lumpData + v4Cursor + 0);
					const unsigned int streamBytes = SDHLT_ReadLE32(lumpData + v4Cursor + 4);
					const unsigned int encoding = SDHLT_ReadLE32(lumpData + v4Cursor + 8);
					const unsigned int maskBytes = SDHLT_ReadLE32(lumpData + v4Cursor + 12);
					v4Cursor += 16;
					const unsigned int expectedMaskBytes = (unsigned int)((samplePixels + 7ull) / 8ull);
					const unsigned long long layerPayloadBytes = 768ull + streamBytes + maskBytes;
					const bool layerValid = styleId < 64 && item.layers.find(styleId) == item.layers.end() &&
						encoding <= 1 && maskBytes == expectedMaskBytes && streamBytes > 0 &&
						streamBytes <= samplePixels && (encoding != 0 || streamBytes == samplePixels) &&
						layerPayloadBytes <= (unsigned long long)((size_t)lumpLength - v4Cursor);
					if (!layerValid)
					{
						recordValid = false;
						break;
					}
					SDHLTModelLightmapV3Layer layer;
					layer.encoding = encoding;
					layer.palette.assign(lumpData + v4Cursor, lumpData + v4Cursor + 768u);
					v4Cursor += 768u;
					layer.indices.assign(lumpData + v4Cursor, lumpData + v4Cursor + streamBytes);
					v4Cursor += streamBytes;
					layer.mask.assign(lumpData + v4Cursor, lumpData + v4Cursor + maskBytes);
					v4Cursor += maskBytes;
					item.layers[styleId] = layer;
					recordPayloadBytes += 16ull + layerPayloadBytes;
					if (styleId == 0) hasStyleZero = true;
				}

				if (!recordValid || !hasStyleZero || alphaBytes > (size_t)lumpLength - v4Cursor)
				{
					gEngfuncs.Con_DPrintf("SDHLT lightmaps: rejected incomplete SDML v4 style data for instance %u material %u\\n",
						instanceId, textureIndex);
					break;
				}
				if (alphaBytes)
				{
					item.alphaMask.assign(lumpData + v4Cursor, lumpData + v4Cursor + alphaBytes);
					v4Cursor += alphaBytes;
				}
				recordPayloadBytes += alphaBytes;
				const unsigned long long uvBytes = (unsigned long long)uvMapCount * 8ull;
				if (uvBytes > (unsigned long long)((size_t)lumpLength - v4Cursor))
				{
					gEngfuncs.Con_DPrintf("SDHLT lightmaps: truncated SDML v4 UV remap for instance %u material %u\\n",
						instanceId, textureIndex);
					break;
				}
				std::set<unsigned int> seenOffsets;
				for (unsigned int uvIndex = 0; uvIndex < uvMapCount; ++uvIndex)
				{
					const unsigned int offset = SDHLT_ReadLE32(lumpData + v4Cursor);
					const unsigned short u = (unsigned short)(lumpData[v4Cursor + 4] | (lumpData[v4Cursor + 5] << 8));
					const unsigned short v = (unsigned short)(lumpData[v4Cursor + 6] | (lumpData[v4Cursor + 7] << 8));
					v4Cursor += 8;
					if (offset == 0 || offset > 64u * 1024u * 1024u || !seenOffsets.insert(offset).second)
					{
						recordValid = false;
						break;
					}
					SDHLTModelLightmapV3UVEntry uv;
					uv.offset = offset;
					uv.u = u;
					uv.v = v;
					item.uvMap.push_back(uv);
				}
				if (!recordValid || item.uvMap.size() != uvMapCount)
				{
					gEngfuncs.Con_DPrintf("SDHLT lightmaps: rejected duplicate/invalid UV remap in SDML v4 record %u\\n", record);
					break;
				}
				recordPayloadBytes += uvBytes;
				if (recordPayloadBytes > SDHLT_MAX_BSPX_PAYLOAD_BYTES - acceptedPayloadBytes)
				{
					gEngfuncs.Con_Printf("SDHLT lightmaps: SDML v4 payload exceeds the 256 MiB safety budget; remaining records skipped\\n");
					break;
				}
				acceptedPayloadBytes += recordPayloadBytes;
				g_SDHLTModelLightmapV4Records[(int)instanceId][(int)textureIndex] = item;
				++v4ValidRecords;
			}
		}
		else
			gEngfuncs.Con_DPrintf("SDHLT lightmaps: SDML v4 record count %u exceeds safety limit\\n", recordCount);
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: accepted %u SDML v4 atlas record(s) for %u instances\\n",
			v4ValidRecords, (unsigned int)g_SDHLTModelLightmapV4Records.size());
	}
	else if (formatVersion == 3)
	{
		const unsigned int recordCount = SDHLT_ReadLE32(lumpData + 8);
		size_t cursor = 12;
		const size_t headerBytes = 16u * 4u;
		unsigned long long acceptedPayloadBytes = 0;
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: SDML v3 declares %u embedded texture records\n", recordCount);
		if (recordCount <= 131072)
		{
			for (unsigned int record = 0; record < recordCount; ++record)
			{
				if (cursor > (size_t)lumpLength || headerBytes > (size_t)lumpLength - cursor)
					break;
				const unsigned char* h = lumpData + cursor;
				const unsigned int instanceId = SDHLT_ReadLE32(h + 0);
				const unsigned int modelId = SDHLT_ReadLE32(h + 4);
				const unsigned int textureIndex = SDHLT_ReadLE32(h + 8);
				const unsigned int tw = SDHLT_ReadLE32(h + 12);
				const unsigned int th = SDHLT_ReadLE32(h + 16);
				const unsigned int sw = SDHLT_ReadLE32(h + 20);
				const unsigned int sh = SDHLT_ReadLE32(h + 24);
				const unsigned int uv = SDHLT_ReadLE32(h + 28);
				const unsigned int styleCount = SDHLT_ReadLE32(h + 32);
				const unsigned int styleSentinel = SDHLT_ReadLE32(h + 36);
				const unsigned int rflags = SDHLT_ReadLE32(h + 40);
				const unsigned int reserved0 = SDHLT_ReadLE32(h + 44);
				const unsigned int reserved1 = SDHLT_ReadLE32(h + 48);
				const unsigned int reserved2 = SDHLT_ReadLE32(h + 52);
				const unsigned int reserved3 = SDHLT_ReadLE32(h + 56);
				const unsigned int alphaBytes = SDHLT_ReadLE32(h + 60);
				cursor += headerBytes;
				const unsigned long long fullPixels = (unsigned long long)tw * th;
				const unsigned long long samplePixels = (unsigned long long)sw * sh;
				const unsigned int expectedAlpha = (rflags & 1u) ? (unsigned int)((fullPixels + 7ull) / 8ull) : 0u;
				const bool headerValid = instanceId > 0 && instanceId <= 65535 && modelId == instanceId &&
					textureIndex < MAXSTUDIOSKINS && tw > 0 && th > 0 && tw <= 8192 && th <= 8192 &&
					sw > 0 && sh > 0 && sw <= 8192 && sh <= 8192 && uv == 1 &&
					styleCount > 0 && styleCount <= 64 && styleSentinel == 0xFFFFFFFFu &&
					(rflags & ~1u) == 0 && reserved0 == 0 && reserved1 == 0 &&
					reserved2 == 0 && reserved3 == 0 &&
					fullPixels <= 64ull * 1024ull * 1024ull &&
					samplePixels <= 64ull * 1024ull * 1024ull &&
					alphaBytes == expectedAlpha;
				if (!headerValid)
				{
					gEngfuncs.Con_DPrintf("SDHLT lightmaps: rejected SDML v3 record header %u (instance %u)\n",
						record, instanceId);
					break;
				}

				SDHLTModelLightmapV3Record item;
				item.textureWidth = tw;
				item.textureHeight = th;
				item.sampleWidth = sw;
				item.sampleHeight = sh;
				item.recordFlags = rflags;
				unsigned long long recordPayloadBytes = 0;
				bool recordValid = true;
				bool hasStyleZero = false;
				for (unsigned int layerIndex = 0; layerIndex < styleCount; ++layerIndex)
				{
					if (cursor > (size_t)lumpLength || 16u > (size_t)lumpLength - cursor)
					{
						recordValid = false;
						break;
					}
					const unsigned int styleId = SDHLT_ReadLE32(lumpData + cursor + 0);
					const unsigned int streamBytes = SDHLT_ReadLE32(lumpData + cursor + 4);
					const unsigned int encoding = SDHLT_ReadLE32(lumpData + cursor + 8);
					const unsigned int maskBytes = SDHLT_ReadLE32(lumpData + cursor + 12);
					cursor += 16;
					const unsigned int expectedMaskBytes = (unsigned int)((samplePixels + 7ull) / 8ull);
					const unsigned long long layerPayloadBytes = 768ull + streamBytes + maskBytes;
					const bool layerValid = styleId < 64 && item.layers.find(styleId) == item.layers.end() &&
						encoding <= 1 && maskBytes == expectedMaskBytes &&
						streamBytes <= samplePixels &&
						(encoding != 0 || streamBytes == samplePixels) &&
						layerPayloadBytes <= (unsigned long long)((size_t)lumpLength - cursor);
					if (!layerValid)
					{
						recordValid = false;
						break;
					}
					SDHLTModelLightmapV3Layer layer;
					layer.encoding = encoding;
					layer.palette.assign(lumpData + cursor, lumpData + cursor + 768);
					cursor += 768;
					layer.indices.assign(lumpData + cursor, lumpData + cursor + streamBytes);
					cursor += streamBytes;
					layer.mask.assign(lumpData + cursor, lumpData + cursor + maskBytes);
					cursor += maskBytes;
					item.layers[styleId] = layer;
					recordPayloadBytes += 16ull + layerPayloadBytes;
					if (styleId == 0)
						hasStyleZero = true;
				}
				if (!recordValid || !hasStyleZero ||
					alphaBytes > (size_t)lumpLength - cursor)
				{
					gEngfuncs.Con_DPrintf("SDHLT lightmaps: rejected incomplete SDML v3 record %u for instance %u\n",
						record, instanceId);
					break;
				}
				if (alphaBytes)
				{
					item.alphaMask.assign(lumpData + cursor, lumpData + cursor + alphaBytes);
					cursor += alphaBytes;
				}
				recordPayloadBytes += alphaBytes;
				if (recordPayloadBytes > SDHLT_MAX_BSPX_PAYLOAD_BYTES - acceptedPayloadBytes)
				{
					gEngfuncs.Con_Printf("SDHLT lightmaps: SDML v3 payload exceeds the 256 MiB safety budget; remaining records skipped\n");
					break;
				}
				acceptedPayloadBytes += recordPayloadBytes;
				g_SDHLTModelLightmapV3Records[(int)instanceId][(int)textureIndex] = item;
				++v3ValidRecords;
			}
		}
		else
			gEngfuncs.Con_DPrintf("SDHLT lightmaps: SDML v3 record count %u exceeds safety limit\n", recordCount);
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: accepted %u embedded v3 record(s) for %u instances\n",
			v3ValidRecords, (unsigned int)g_SDHLTModelLightmapV3Records.size());
	}
	else if (formatVersion == 2)
	{
		unsigned int v2ValidRecords = 0;
		const unsigned int recordCount = SDHLT_ReadLE32(lumpData + 8);
		size_t v2Cursor = 12;
		const size_t v2HeaderBytes = 16u * 4u;
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: SDML v2 declares %u embedded texture records\n", recordCount);
		unsigned long long acceptedV2PayloadBytes = 0;
		if (recordCount <= 131072)
		{
			for (unsigned int record = 0; record < recordCount; ++record)
			{
				if (v2Cursor > (size_t)lumpLength || v2HeaderBytes > (size_t)lumpLength - v2Cursor) break;
				const unsigned char* h = lumpData + v2Cursor;
				const unsigned int instanceId = SDHLT_ReadLE32(h + 0);
				const unsigned int modelId = SDHLT_ReadLE32(h + 4);
				const unsigned int textureIndex = SDHLT_ReadLE32(h + 8);
				const unsigned int tw = SDHLT_ReadLE32(h + 12);
				const unsigned int th = SDHLT_ReadLE32(h + 16);
				const unsigned int sw = SDHLT_ReadLE32(h + 20);
				const unsigned int sh = SDHLT_ReadLE32(h + 24);
				const unsigned int uv = SDHLT_ReadLE32(h + 28);
				const unsigned int styles = SDHLT_ReadLE32(h + 32);
				const unsigned int style = SDHLT_ReadLE32(h + 36);
				const unsigned int rflags = SDHLT_ReadLE32(h + 40);
				const unsigned int bakedBytes = SDHLT_ReadLE32(h + 44);
				const unsigned int bakedEnc = SDHLT_ReadLE32(h + 48);
				const unsigned int lightBytes = SDHLT_ReadLE32(h + 52);
				const unsigned int lightEnc = SDHLT_ReadLE32(h + 56);
				const unsigned int alphaBytes = SDHLT_ReadLE32(h + 60);
				v2Cursor += v2HeaderBytes;
				const unsigned long long fullPixels = (unsigned long long)tw * th;
				const unsigned long long samplePixels = (unsigned long long)sw * sh;
				const unsigned int expectedAlpha = (rflags & 1u) ? (unsigned int)((fullPixels + 7ull) / 8ull) : 0u;
				const unsigned long long payloadBytes = 768ull + bakedBytes + 768ull + lightBytes + alphaBytes;
				const bool valid = instanceId > 0 && instanceId <= 65535 && modelId == instanceId &&
					textureIndex < MAXSTUDIOSKINS && tw > 0 && th > 0 && tw <= 8192 && th <= 8192 &&
					sw > 0 && sh > 0 && sw <= 8192 && sh <= 8192 && uv == 1 && styles == 1 &&
					style == 0 && (rflags & ~1u) == 0 && bakedEnc <= 1 && lightEnc <= 1 &&
					fullPixels <= 64ull * 1024ull * 1024ull && samplePixels <= 64ull * 1024ull * 1024ull &&
					alphaBytes == expectedAlpha && bakedBytes <= fullPixels && lightBytes <= samplePixels &&
					(bakedEnc != 0 || bakedBytes == fullPixels) &&
					(lightEnc != 0 || lightBytes == samplePixels) &&
					payloadBytes <= (unsigned long long)((size_t)lumpLength - v2Cursor);
				if (!valid)
				{
					gEngfuncs.Con_DPrintf("SDHLT lightmaps: rejected SDML v2 record %u for instance %u\n", record, instanceId);
					if (payloadBytes <= (unsigned long long)((size_t)lumpLength - v2Cursor))
						v2Cursor += (size_t)payloadBytes;
					else break;
					continue;
				}
				if (payloadBytes > (unsigned long long)SDHLT_MAX_BSPX_PAYLOAD_BYTES - acceptedV2PayloadBytes)
				{
					gEngfuncs.Con_Printf("SDHLT lightmaps: SDML v2 payload exceeds the 256 MiB safety budget; remaining records skipped\n");
					break;
				}
				acceptedV2PayloadBytes += payloadBytes;
				SDHLTModelLightmapV2Record item;
				item.textureWidth=tw; item.textureHeight=th; item.sampleWidth=sw; item.sampleHeight=sh;
				item.recordFlags=rflags; item.bakedEncoding=bakedEnc; item.lightEncoding=lightEnc;
				item.bakedPalette.assign(lumpData+v2Cursor,lumpData+v2Cursor+768); v2Cursor+=768;
				item.bakedIndices.assign(lumpData+v2Cursor,lumpData+v2Cursor+bakedBytes); v2Cursor+=bakedBytes;
				item.lightPalette.assign(lumpData+v2Cursor,lumpData+v2Cursor+768); v2Cursor+=768;
				item.lightIndices.assign(lumpData+v2Cursor,lumpData+v2Cursor+lightBytes); v2Cursor+=lightBytes;
				if(alphaBytes){item.alphaMask.assign(lumpData+v2Cursor,lumpData+v2Cursor+alphaBytes);v2Cursor+=alphaBytes;}
				g_SDHLTModelLightmapV2Records[(int)instanceId][(int)textureIndex]=item;
				++v2ValidRecords;
			}
		}
		else gEngfuncs.Con_DPrintf("SDHLT lightmaps: SDML v2 record count %u exceeds safety limit\n",recordCount);
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: accepted %u embedded v2 record(s) for %u instances\n",
			v2ValidRecords,(unsigned int)g_SDHLTModelLightmapV2Records.size());
	}
	unsigned int validRecords = 0;
	if (lumpData && lumpLength >= 12 && memcmp(lumpData, "SDML", 4) == 0 &&
		SDHLT_ReadLE32(lumpData + 4) == 1)
	{
		const unsigned int recordCount = SDHLT_ReadLE32(lumpData + 8);
		size_t cursor = 12;
		const size_t headerBytes = 9u * 4u;
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: SDML v1 declares %u record(s)\n", recordCount);

		if (recordCount <= 131072)
		{
			for (unsigned int record = 0; record < recordCount; ++record)
			{
				if (cursor > (size_t)lumpLength || headerBytes > (size_t)lumpLength - cursor)
					break;

				const unsigned char* recordHeader = lumpData + cursor;
				const unsigned int instanceId = SDHLT_ReadLE32(recordHeader + 0);
				const unsigned int modelId = SDHLT_ReadLE32(recordHeader + 4);
				const unsigned int textureIndex = SDHLT_ReadLE32(recordHeader + 8);
				const unsigned int width = SDHLT_ReadLE32(recordHeader + 12);
				const unsigned int height = SDHLT_ReadLE32(recordHeader + 16);
				const unsigned int uvChannel = SDHLT_ReadLE32(recordHeader + 20);
				const unsigned int styleCount = SDHLT_ReadLE32(recordHeader + 24);
				const unsigned int styleId = SDHLT_ReadLE32(recordHeader + 28);
				const unsigned int rgbBytes = SDHLT_ReadLE32(recordHeader + 32);
				cursor += headerBytes;

				const unsigned long long expectedBytes =
					(unsigned long long)width * (unsigned long long)height * 3ull;
				if (rgbBytes > (size_t)lumpLength - cursor)
					break;

				if (instanceId > 0 && instanceId <= 65535 &&
					modelId == instanceId && textureIndex < MAXSTUDIOSKINS &&
					width > 0 && height > 0 && width <= 8192 && height <= 8192 &&
					uvChannel == 1 && styleCount == 1 && styleId == 0 &&
					expectedBytes == rgbBytes && expectedBytes <= 64ull * 1024ull * 1024ull)
				{
					g_SDHLTModelLightmapRecords[(int)instanceId].insert((int)textureIndex);
					++validRecords;
				}
				else
				{
					gEngfuncs.Con_DPrintf("SDHLT lightmaps: rejected record %u (instance %u, model %u, texture %u, %ux%u, uv %u, styles %u, style %u, bytes %u)\n",
						record, instanceId, modelId, textureIndex, width, height,
						uvChannel, styleCount, styleId, rgbBytes);
				}

				cursor += rgbBytes;
			}
		}
		else
		{
			gEngfuncs.Con_DPrintf("SDHLT lightmaps: record count %u exceeds safety limit\n", recordCount);
		}
	}
	else if (lumpData && formatVersion != 1 && formatVersion != 2 && formatVersion != 3)
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: unsupported or malformed SDML header (version %u)\n", formatVersion);
	}

	gEngfuncs.Con_DPrintf("SDHLT lightmaps: accepted %u record(s) for %u instance(s)\n",
		validRecords, (unsigned int)g_SDHLTModelLightmapRecords.size());
	gEngfuncs.COM_FreeFile(fileData);
}

static SDHLTModelLightmapAsset* SDHLT_GetModelLightmapAsset(int instanceId, int frameCount)
{
	std::map<int, SDHLTModelLightmapAsset>::iterator cached =
		g_SDHLTModelLightmapAssets.find(instanceId);
	if (cached != g_SDHLTModelLightmapAssets.end())
	{
		if (cached->second.model)
			return &cached->second;
		// Resource manifests may download helper MDLs after the first visible
		// frame. Do not permanently cache a failed Mod_ForName() result.
		if (frameCount - cached->second.lastAttemptFrame < 60)
			return NULL;
		g_SDHLTModelLightmapAssets.erase(cached);
	}

	SDHLTModelLightmapAsset asset;
	asset.attempted = true;
	asset.lastAttemptFrame = frameCount;

	if (!IEngineStudio.Mod_ForName || !IEngineStudio.Mod_Extradata || g_SDHLTMapName.empty())
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: studio model API unavailable for instance %d\n", instanceId);
		g_SDHLTModelLightmapAssets[instanceId] = asset;
		return NULL;
	}

	char helperPath[256];
	snprintf(helperPath, sizeof(helperPath),
		"models/lightmaps/%s/sdhlt_lightmap_%04d.mdl", g_SDHLTMapName.c_str(), instanceId);

	asset.model = IEngineStudio.Mod_ForName(helperPath, 0);
	if (!asset.model)
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: helper MDL '%s' is not loaded/available; will retry\n", helperPath);
		g_SDHLTModelLightmapAssets[instanceId] = asset;
		return NULL;
	}

	studiohdr_t* helperHeader = (studiohdr_t*)IEngineStudio.Mod_Extradata(asset.model);
	if (!helperHeader || helperHeader->textureindex <= 0 ||
		helperHeader->numtextures < 2 || helperHeader->numtextures > MAXSTUDIOSKINS + 1)
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: helper MDL '%s' has invalid texture header\n", helperPath);
		asset.model = NULL;
		g_SDHLTModelLightmapAssets[instanceId] = asset;
		return NULL;
	}

	const size_t tableEnd = (size_t)helperHeader->textureindex +
		(size_t)helperHeader->numtextures * sizeof(mstudiotexture_t);
	if (tableEnd > (size_t)helperHeader->length)
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: helper MDL '%s' texture table exceeds file length\n", helperPath);
		asset.model = NULL;
		g_SDHLTModelLightmapAssets[instanceId] = asset;
		return NULL;
	}

	mstudiotexture_t* helperTextures = (mstudiotexture_t*)
		((byte*)helperHeader + helperHeader->textureindex);

	asset.textureCount = helperHeader->numtextures - 1;
	asset.textureIndices.resize(asset.textureCount, 0);
	for (int i = 0; i < asset.textureCount; ++i)
		asset.textureIndices[i] = helperTextures[i].index;
	asset.whiteTextureIndex = helperTextures[asset.textureCount].index;

	if (asset.whiteTextureIndex <= 0)
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: helper MDL '%s' white texture index is invalid (%d)\n",
			helperPath, asset.whiteTextureIndex);
		asset.model = NULL;
	}

	if (asset.model)
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: loaded helper '%s' (%d lightmap slot(s), white texture %d)\n",
			helperPath, asset.textureCount, asset.whiteTextureIndex);

	g_SDHLTModelLightmapAssets[instanceId] = asset;
	return asset.model ? &g_SDHLTModelLightmapAssets[instanceId] : NULL;
}

static bool SDHLT_UnpackBakedIndices(const SDHLTModelLightmapV2Record& data,
	std::vector<unsigned char>& output, size_t expected)
{
	output.clear();
	if (data.bakedEncoding == 0)
	{
		if (data.bakedIndices.size() != expected) return false;
		output = data.bakedIndices;
		return true;
	}
	if (data.bakedEncoding != 1) return false;
	size_t cursor = 0;
	output.reserve(expected);
	while (cursor < data.bakedIndices.size() && output.size() < expected)
	{
		const unsigned int control = data.bakedIndices[cursor++];
		const size_t count = (control & 0x80u) ? ((control & 0x7Fu) + 1u) : (control + 1u);
		if (count > expected - output.size()) return false;
		if (control & 0x80u)
		{
			if (cursor >= data.bakedIndices.size()) return false;
			output.insert(output.end(), count, data.bakedIndices[cursor++]);
		}
		else
		{
			if (count > data.bakedIndices.size() - cursor) return false;
			output.insert(output.end(), data.bakedIndices.begin()+cursor, data.bakedIndices.begin()+cursor+count);
			cursor += count;
		}
	}
	return cursor == data.bakedIndices.size() && output.size() == expected;
}

static bool SDHLT_UnpackStyleIndices(const SDHLTModelLightmapV3Layer& layer,
	std::vector<unsigned char>& output, size_t expected)
{
	output.clear();
	if (layer.encoding == 0)
	{
		if (layer.indices.size() != expected) return false;
		output = layer.indices;
		return true;
	}
	if (layer.encoding != 1) return false;
	size_t cursor = 0;
	output.reserve(expected);
	while (cursor < layer.indices.size() && output.size() < expected)
	{
		const unsigned int control = layer.indices[cursor++];
		const size_t count = (control & 0x80u) ? ((control & 0x7Fu) + 1u) : (control + 1u);
		if (count > expected - output.size()) return false;
		if (control & 0x80u)
		{
			if (cursor >= layer.indices.size()) return false;
			output.insert(output.end(), count, layer.indices[cursor++]);
		}
		else
		{
			if (count > layer.indices.size() - cursor) return false;
			output.insert(output.end(), layer.indices.begin() + cursor, layer.indices.begin() + cursor + count);
			cursor += count;
		}
	}
	return cursor == layer.indices.size() && output.size() == expected;
}

static bool SDHLT_LoadGPUComposerAPI()
{
	if (g_SDHLTGLComposer.attempted)
		return g_SDHLTGLComposer.available;

	g_SDHLTGLComposer.attempted = true;
	if (!g_SDHLTRenderAPI || !g_SDHLTRenderAPI->GL_GetProcAddress ||
		!g_SDHLTRenderAPI->GL_Bind || !g_SDHLTRenderAPI->GL_SelectTexture ||
		!g_SDHLTRenderAPI->GL_CleanUpTextureUnits ||
		!GL_glGetIntegerv || !GL_glGetBooleanv || !GL_glIsEnabled ||
		!GL_glEnable || !GL_glDisable || !GL_glDepthMask)
		return false;

#define SDHLT_GET_GL_PROC(member, type, name) \
	g_SDHLTGLComposer.member = (type)g_SDHLTRenderAPI->GL_GetProcAddress(name)
#define SDHLT_GET_GL_PROC_ALT(member, type, coreName, extName) \
	do { \
		g_SDHLTGLComposer.member = (type)g_SDHLTRenderAPI->GL_GetProcAddress(coreName); \
		if (!g_SDHLTGLComposer.member) \
			g_SDHLTGLComposer.member = (type)g_SDHLTRenderAPI->GL_GetProcAddress(extName); \
	} while (0)

	SDHLT_GET_GL_PROC(CreateShader, SDHLTGLCreateShaderFn, "glCreateShader");
	SDHLT_GET_GL_PROC(ShaderSource, SDHLTGLShaderSourceFn, "glShaderSource");
	SDHLT_GET_GL_PROC(CompileShader, SDHLTGLCompileShaderFn, "glCompileShader");
	SDHLT_GET_GL_PROC(GetShaderiv, SDHLTGLGetShaderivFn, "glGetShaderiv");
	SDHLT_GET_GL_PROC(GetShaderInfoLog, SDHLTGLGetShaderInfoLogFn, "glGetShaderInfoLog");
	SDHLT_GET_GL_PROC(DeleteShader, SDHLTGLDeleteShaderFn, "glDeleteShader");
	SDHLT_GET_GL_PROC(CreateProgram, SDHLTGLCreateProgramFn, "glCreateProgram");
	SDHLT_GET_GL_PROC(AttachShader, SDHLTGLAttachShaderFn, "glAttachShader");
	SDHLT_GET_GL_PROC(LinkProgram, SDHLTGLinkProgramFn, "glLinkProgram");
	SDHLT_GET_GL_PROC(GetProgramiv, SDHLTGLGetProgramivFn, "glGetProgramiv");
	SDHLT_GET_GL_PROC(GetProgramInfoLog, SDHLTGLGetProgramInfoLogFn, "glGetProgramInfoLog");
	SDHLT_GET_GL_PROC(DeleteProgram, SDHLTGLDeleteProgramFn, "glDeleteProgram");
	SDHLT_GET_GL_PROC(UseProgram, SDHLTGLUseProgramFn, "glUseProgram");
	SDHLT_GET_GL_PROC(GetUniformLocation, SDHLTGLGetUniformLocationFn, "glGetUniformLocation");
	SDHLT_GET_GL_PROC(Uniform1i, SDHLTGLUniform1iFn, "glUniform1i");
	SDHLT_GET_GL_PROC(Uniform1f, SDHLTGLUniform1fFn, "glUniform1f");

	SDHLT_GET_GL_PROC_ALT(GenFramebuffers, SDHLTGLGenFramebuffersFn,
		"glGenFramebuffers", "glGenFramebuffersEXT");
	SDHLT_GET_GL_PROC_ALT(BindFramebuffer, SDHLTGLBindFramebufferFn,
		"glBindFramebuffer", "glBindFramebufferEXT");
	SDHLT_GET_GL_PROC_ALT(FramebufferTexture2D, SDHLTGLFramebufferTexture2DFn,
		"glFramebufferTexture2D", "glFramebufferTexture2DEXT");
	SDHLT_GET_GL_PROC_ALT(CheckFramebufferStatus, SDHLTGLCheckFramebufferStatusFn,
		"glCheckFramebufferStatus", "glCheckFramebufferStatusEXT");
	SDHLT_GET_GL_PROC_ALT(DeleteFramebuffers, SDHLTGLDeleteFramebuffersFn,
		"glDeleteFramebuffers", "glDeleteFramebuffersEXT");

	SDHLT_GET_GL_PROC(Viewport, SDHLTGLViewportFn, "glViewport");
	SDHLT_GET_GL_PROC(Begin, SDHLTGLBeginFn, "glBegin");
	SDHLT_GET_GL_PROC(End, SDHLTGLEndFn, "glEnd");
	SDHLT_GET_GL_PROC(TexCoord2f, SDHLTGLTexCoord2fFn, "glTexCoord2f");
	SDHLT_GET_GL_PROC(Vertex2f, SDHLTGLVertex2fFn, "glVertex2f");
	SDHLT_GET_GL_PROC(ColorMask, SDHLTGLColorMaskFn, "glColorMask");

#undef SDHLT_GET_GL_PROC
#undef SDHLT_GET_GL_PROC_ALT

	g_SDHLTGLComposer.available =
		g_SDHLTGLComposer.CreateShader && g_SDHLTGLComposer.ShaderSource &&
		g_SDHLTGLComposer.CompileShader && g_SDHLTGLComposer.GetShaderiv &&
		g_SDHLTGLComposer.DeleteShader && g_SDHLTGLComposer.CreateProgram &&
		g_SDHLTGLComposer.AttachShader && g_SDHLTGLComposer.LinkProgram &&
		g_SDHLTGLComposer.GetProgramiv && g_SDHLTGLComposer.DeleteProgram &&
		g_SDHLTGLComposer.UseProgram && g_SDHLTGLComposer.GetUniformLocation &&
		g_SDHLTGLComposer.Uniform1i && g_SDHLTGLComposer.Uniform1f &&
		g_SDHLTGLComposer.GenFramebuffers && g_SDHLTGLComposer.BindFramebuffer &&
		g_SDHLTGLComposer.FramebufferTexture2D && g_SDHLTGLComposer.CheckFramebufferStatus &&
		g_SDHLTGLComposer.DeleteFramebuffers && g_SDHLTGLComposer.Viewport &&
		g_SDHLTGLComposer.Begin && g_SDHLTGLComposer.End &&
		g_SDHLTGLComposer.TexCoord2f && g_SDHLTGLComposer.Vertex2f &&
		g_SDHLTGLComposer.ColorMask;

	if (!g_SDHLTGLComposer.available && !g_SDHLTLoggedGPUComposerFailure)
	{
		g_SDHLTLoggedGPUComposerFailure = true;
		gEngfuncs.Con_Printf("SDHLT lightmaps: GPU style compositor requires GLSL and framebuffer-object support; v3 textures skipped\n");
	}
	return g_SDHLTGLComposer.available;
}

static void SDHLT_ShutdownGPUComposer()
{
	if (g_SDHLTGLComposer.DeleteProgram)
	{
		for (std::map<unsigned int, SDHLTGPUStyleProgram>::iterator it = g_SDHLTGPUStylePrograms.begin();
			it != g_SDHLTGPUStylePrograms.end(); ++it)
			if (it->second.program)
				g_SDHLTGLComposer.DeleteProgram(it->second.program);
	}
	g_SDHLTGPUStylePrograms.clear();

	if (g_SDHLTGLComposer.framebuffer && g_SDHLTGLComposer.DeleteFramebuffers)
		g_SDHLTGLComposer.DeleteFramebuffers(1, &g_SDHLTGLComposer.framebuffer);

	g_SDHLTGLComposer = SDHLTGLComposerAPI();
	g_SDHLTLoggedGPUComposerFailure = false;
}

static bool SDHLT_CompileGPUShader(GLenum shaderType, const std::string& source, GLuint& shader)
{
	shader = g_SDHLTGLComposer.CreateShader(shaderType);
	if (!shader)
		return false;

	const char* sourcePtr = source.c_str();
	g_SDHLTGLComposer.ShaderSource(shader, 1, &sourcePtr, NULL);
	g_SDHLTGLComposer.CompileShader(shader);

	GLint compiled = 0;
	g_SDHLTGLComposer.GetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
	if (!compiled)
	{
		if (g_SDHLTGLComposer.GetShaderInfoLog)
		{
			GLint logLength = 0;
			g_SDHLTGLComposer.GetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);
			if (logLength > 1 && logLength < 8192)
			{
				std::vector<char> log((size_t)logLength + 1u, 0);
				g_SDHLTGLComposer.GetShaderInfoLog(shader, logLength, NULL, &log[0]);
				gEngfuncs.Con_DPrintf("SDHLT lightmaps: GLSL shader compile failed: %s\n", &log[0]);
			}
		}
		g_SDHLTGLComposer.DeleteShader(shader);
		shader = 0;
		return false;
	}
	return true;
}

static SDHLTGPUStyleProgram* SDHLT_GetGPUStyleProgram(unsigned int layerCount)
{
	std::map<unsigned int, SDHLTGPUStyleProgram>::iterator existing =
		g_SDHLTGPUStylePrograms.find(layerCount);
	if (existing != g_SDHLTGPUStylePrograms.end())
		return &existing->second;
	if (!layerCount || layerCount > 63 || !SDHLT_LoadGPUComposerAPI())
		return NULL;

	std::string vertexSource =
		"#version 120\n"
		"void main(void)\n"
		"{\n"
		"    gl_Position = gl_Vertex;\n"
		"    gl_TexCoord[0] = gl_MultiTexCoord0;\n"
		"}\n";

	std::string fragmentSource =
		"#version 120\n"
		"uniform sampler2D uAlbedo;\n";
	for (unsigned int i = 0; i < layerCount; ++i)
	{
		char uniformName[64];
		snprintf(uniformName, sizeof(uniformName), "uniform sampler2D uStyle%u;\n", i);
		fragmentSource += uniformName;
		snprintf(uniformName, sizeof(uniformName), "uniform float uIntensity%u;\n", i);
		fragmentSource += uniformName;
	}
	fragmentSource +=
		"void main(void)\n"
		"{\n"
		"    vec2 uv = gl_TexCoord[0].st;\n"
		"    vec4 base = texture2D(uAlbedo, uv);\n"
		"    vec3 lighting = vec3(0.0);\n";
	for (unsigned int i = 0; i < layerCount; ++i)
	{
		char expression[96];
		snprintf(expression, sizeof(expression),
			"    lighting += texture2D(uStyle%u, uv).rgb * uIntensity%u;\n", i, i);
		fragmentSource += expression;
	}
	fragmentSource +=
		"    gl_FragColor = vec4(base.rgb * clamp(lighting, 0.0, 1.0), base.a);\n"
		"}\n";

	GLuint vertexShader = 0;
	GLuint fragmentShader = 0;
	if (!SDHLT_CompileGPUShader(GL_VERTEX_SHADER, vertexSource, vertexShader))
		return NULL;
	if (!SDHLT_CompileGPUShader(GL_FRAGMENT_SHADER, fragmentSource, fragmentShader))
	{
		g_SDHLTGLComposer.DeleteShader(vertexShader);
		return NULL;
	}

	SDHLTGPUStyleProgram result;
	result.program = g_SDHLTGLComposer.CreateProgram();
	if (!result.program)
	{
		g_SDHLTGLComposer.DeleteShader(vertexShader);
		g_SDHLTGLComposer.DeleteShader(fragmentShader);
		return NULL;
	}
	g_SDHLTGLComposer.AttachShader(result.program, vertexShader);
	g_SDHLTGLComposer.AttachShader(result.program, fragmentShader);
	g_SDHLTGLComposer.LinkProgram(result.program);
	g_SDHLTGLComposer.DeleteShader(vertexShader);
	g_SDHLTGLComposer.DeleteShader(fragmentShader);

	GLint linked = 0;
	g_SDHLTGLComposer.GetProgramiv(result.program, GL_LINK_STATUS, &linked);
	if (!linked)
	{
		if (g_SDHLTGLComposer.GetProgramInfoLog)
		{
			GLint logLength = 0;
			g_SDHLTGLComposer.GetProgramiv(result.program, GL_INFO_LOG_LENGTH, &logLength);
			if (logLength > 1 && logLength < 8192)
			{
				std::vector<char> log((size_t)logLength + 1u, 0);
				g_SDHLTGLComposer.GetProgramInfoLog(result.program, logLength, NULL, &log[0]);
				gEngfuncs.Con_DPrintf("SDHLT lightmaps: GLSL program link failed: %s\n", &log[0]);
			}
		}
		g_SDHLTGLComposer.DeleteProgram(result.program);
		return NULL;
	}

	result.albedoSampler = g_SDHLTGLComposer.GetUniformLocation(result.program, "uAlbedo");
	if (result.albedoSampler < 0)
	{
		g_SDHLTGLComposer.DeleteProgram(result.program);
		return NULL;
	}
	for (unsigned int i = 0; i < layerCount; ++i)
	{
		char uniformName[64];
		snprintf(uniformName, sizeof(uniformName), "uStyle%u", i);
		result.styleSamplers.push_back(g_SDHLTGLComposer.GetUniformLocation(result.program, uniformName));
		snprintf(uniformName, sizeof(uniformName), "uIntensity%u", i);
		result.styleIntensities.push_back(g_SDHLTGLComposer.GetUniformLocation(result.program, uniformName));
		if (result.styleSamplers.back() < 0 || result.styleIntensities.back() < 0)
		{
			g_SDHLTGLComposer.DeleteProgram(result.program);
			return NULL;
		}
	}

	g_SDHLTGPUStylePrograms[layerCount] = result;
	return &g_SDHLTGPUStylePrograms[layerCount];
}

static bool SDHLT_RenderGPUStyleComposite(
	int sourceTexture, int outputTexture,
	const SDHLTModelLightmapV3PreparedTexture& prepared,
	const std::vector<int>& currentScales,
	unsigned int width, unsigned int height)
{
	if (!SDHLT_LoadGPUComposerAPI() || !g_SDHLTRenderAPI->RenderGetParm ||
		!g_SDHLTRenderAPI->GL_CreateTexture || !GL_glGetIntegerv ||
		!GL_glGetBooleanv || !GL_glIsEnabled || !GL_glEnable ||
		!GL_glDisable || !GL_glDepthMask)
		return false;

	const unsigned int layerCount = (unsigned int)prepared.layers.size();
	const int maxImageUnits = (int)g_SDHLTRenderAPI->RenderGetParm(PARM_MAX_IMAGE_UNITS, 0);
	if (!layerCount || layerCount != currentScales.size() ||
		maxImageUnits <= 1 || layerCount + 1u > (unsigned int)maxImageUnits)
	{
		if (!g_SDHLTLoggedGPUComposerFailure)
		{
			g_SDHLTLoggedGPUComposerFailure = true;
			gEngfuncs.Con_Printf("SDHLT lightmaps: style layer count exceeds available GPU image units (%u layers, %d units)\n",
				layerCount, maxImageUnits);
		}
		return false;
	}

	SDHLTGPUStyleProgram* program = SDHLT_GetGPUStyleProgram(layerCount);
	if (!program)
		return false;

	if (!g_SDHLTGLComposer.framebuffer)
		g_SDHLTGLComposer.GenFramebuffers(1, &g_SDHLTGLComposer.framebuffer);
	if (!g_SDHLTGLComposer.framebuffer)
		return false;

	GLint oldFramebuffer = 0;
	GLint oldProgram = 0;
	GLint oldViewport[4] = { 0, 0, 0, 0 };
	GLboolean oldDepthMask = GL_TRUE;
	GLboolean oldColorMask[4] = { GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE };
	GL_glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFramebuffer);
	GL_glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
	GL_glGetIntegerv(GL_VIEWPORT, oldViewport);
	GL_glGetBooleanv(GL_DEPTH_WRITEMASK, &oldDepthMask);
	GL_glGetBooleanv(GL_COLOR_WRITEMASK, oldColorMask);

	const GLenum caps[] = { GL_BLEND, GL_DEPTH_TEST, GL_ALPHA_TEST, GL_SCISSOR_TEST, GL_CULL_FACE, GL_STENCIL_TEST };
	GLboolean wasEnabled[sizeof(caps) / sizeof(caps[0])];
	for (size_t i = 0; i < sizeof(caps) / sizeof(caps[0]); ++i)
		wasEnabled[i] = GL_glIsEnabled(caps[i]);

	bool rendered = false;
	GLint outputGLTexture = 0;
	g_SDHLTRenderAPI->GL_SelectTexture(0);
	g_SDHLTRenderAPI->GL_Bind(0, (unsigned int)outputTexture);
	GL_glGetIntegerv(GL_TEXTURE_BINDING_2D, &outputGLTexture);

	if (outputGLTexture > 0)
	{
		g_SDHLTGLComposer.BindFramebuffer(GL_FRAMEBUFFER, g_SDHLTGLComposer.framebuffer);
		g_SDHLTGLComposer.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
			GL_TEXTURE_2D, (GLuint)outputGLTexture, 0);

		if (g_SDHLTGLComposer.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
		{
			for (size_t i = 0; i < sizeof(caps) / sizeof(caps[0]); ++i)
				GL_glDisable(caps[i]);
			GL_glDepthMask(GL_FALSE);
			g_SDHLTGLComposer.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
			g_SDHLTGLComposer.Viewport(0, 0, (GLsizei)width, (GLsizei)height);

			g_SDHLTRenderAPI->GL_Bind(0, (unsigned int)sourceTexture);
			for (unsigned int i = 0; i < layerCount; ++i)
				g_SDHLTRenderAPI->GL_Bind((int)i + 1, (unsigned int)prepared.layers[i].textureIndex);

			g_SDHLTGLComposer.UseProgram(program->program);
			g_SDHLTGLComposer.Uniform1i(program->albedoSampler, 0);
			for (unsigned int i = 0; i < layerCount; ++i)
			{
				g_SDHLTGLComposer.Uniform1i(program->styleSamplers[i], (GLint)i + 1);
				const float intensity = (currentScales[i] > 0) ? (float)currentScales[i] / 256.0f : 0.0f;
				g_SDHLTGLComposer.Uniform1f(program->styleIntensities[i], intensity);
			}

			g_SDHLTRenderAPI->GL_SelectTexture(0);
			g_SDHLTGLComposer.Begin(GL_TRIANGLE_STRIP);
			g_SDHLTGLComposer.TexCoord2f(0.0f, 0.0f);
			g_SDHLTGLComposer.Vertex2f(-1.0f, -1.0f);
			g_SDHLTGLComposer.TexCoord2f(1.0f, 0.0f);
			g_SDHLTGLComposer.Vertex2f(1.0f, -1.0f);
			g_SDHLTGLComposer.TexCoord2f(0.0f, 1.0f);
			g_SDHLTGLComposer.Vertex2f(-1.0f, 1.0f);
			g_SDHLTGLComposer.TexCoord2f(1.0f, 1.0f);
			g_SDHLTGLComposer.Vertex2f(1.0f, 1.0f);
			g_SDHLTGLComposer.End();

			rendered = true;
		}
		else if (!g_SDHLTLoggedGPUComposerFailure)
		{
			g_SDHLTLoggedGPUComposerFailure = true;
			gEngfuncs.Con_Printf("SDHLT lightmaps: GPU composite framebuffer is incomplete\n");
		}
	}

	g_SDHLTGLComposer.BindFramebuffer(GL_FRAMEBUFFER, (GLuint)oldFramebuffer);
	g_SDHLTGLComposer.Viewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);
	g_SDHLTGLComposer.UseProgram((GLuint)oldProgram);
	GL_glDepthMask(oldDepthMask);
	g_SDHLTGLComposer.ColorMask(oldColorMask[0], oldColorMask[1], oldColorMask[2], oldColorMask[3]);
	for (size_t i = 0; i < sizeof(caps) / sizeof(caps[0]); ++i)
	{
		if (wasEnabled[i]) GL_glEnable(caps[i]);
		else GL_glDisable(caps[i]);
	}

	g_SDHLTRenderAPI->GL_SelectTexture((int)layerCount);
	g_SDHLTRenderAPI->GL_CleanUpTextureUnits(1);
	g_SDHLTRenderAPI->GL_SelectTexture(0);
	return rendered;
}

static int SDHLT_CreateAlbedoAtlasTexture(int instanceId, int textureIndex,
	const SDHLTModelLightmapV3Record& data)
{
	std::map<int, int>::const_iterator existing = g_SDHLTAlbedoAtlasIndices[instanceId].find(textureIndex);
	if (existing != g_SDHLTAlbedoAtlasIndices[instanceId].end())
		return existing->second;
	if (!data.hasAtlasAlbedo || data.albedoPalette.size() != 768u ||
		!g_SDHLTRenderAPI || !g_SDHLTRenderAPI->GL_CreateTexture ||
		!g_SDHLTRenderAPI->GL_FreeTexture)
		return 0;

	const size_t pixels = (size_t)data.textureWidth * data.textureHeight;
	if (!pixels || pixels > 64u * 1024u * 1024u ||
		data.alphaMask.size() != ((data.recordFlags & 1u) ? (pixels + 7u) / 8u : 0u))
		return 0;
	const unsigned long long bytes = (unsigned long long)pixels * 4ull;
	if (bytes > (unsigned long long)(SDHLT_MAX_BAKED_TEXTURE_BYTES - g_SDHLTBakedTextureBytes))
	{
		gEngfuncs.Con_Printf("SDHLT lightmaps: albedo atlas exceeds the 512 MiB texture budget; instance %d material %d skipped\n",
			instanceId, textureIndex);
		return 0;
	}

	SDHLTModelLightmapV3Layer encoded;
	encoded.encoding = data.albedoEncoding;
	encoded.palette = data.albedoPalette;
	encoded.indices = data.albedoIndices;
	std::vector<unsigned char> unpacked;
	if (!SDHLT_UnpackStyleIndices(encoded, unpacked, pixels))
		return 0;

	std::vector<unsigned char> rgba(pixels * 4u, 255u);
	for (size_t pixel = 0; pixel < pixels; ++pixel)
	{
		const unsigned int paletteIndex = unpacked[pixel];
		rgba[pixel * 4u + 0u] = data.albedoPalette[paletteIndex * 3u + 0u];
		rgba[pixel * 4u + 1u] = data.albedoPalette[paletteIndex * 3u + 1u];
		rgba[pixel * 4u + 2u] = data.albedoPalette[paletteIndex * 3u + 2u];
		if (!data.alphaMask.empty() &&
			!(data.alphaMask[pixel >> 3] & (1u << (pixel & 7u))))
			rgba[pixel * 4u + 3u] = 0u;
	}

	char atlasName[256];
	snprintf(atlasName, sizeof(atlasName), "*sdhl4_albedo_%04d_%02d", instanceId, textureIndex);
	texFlags_t flags = (texFlags_t)(TF_COLORMAP | TF_NOMIPMAP | TF_ALLOW_NEAREST);
	if (!data.alphaMask.empty())
		flags = (texFlags_t)(flags | TF_HAS_ALPHA);
	const int atlasTexture = g_SDHLTRenderAPI->GL_CreateTexture(
		atlasName, (int)data.textureWidth, (int)data.textureHeight, &rgba[0], flags);
	if (atlasTexture <= 0)
		return 0;

	g_SDHLTAlbedoAtlasIndices[instanceId][textureIndex] = atlasTexture;
	g_SDHLTOwnedBakedTextures[instanceId].push_back((unsigned int)atlasTexture);
	g_SDHLTBakedTextureBytes += pixels * 4u;
	return atlasTexture;
}

static bool SDHLT_CreateStyleBakedTextures(int instanceId, studiohdr_t* sourceHeader, int frameCount)
{
	if (!g_SDHLTRenderAPI || !g_SDHLTRenderAPI->GL_CreateTexture ||
		!g_SDHLTRenderAPI->GL_FreeTexture || !g_SDHLTRenderAPI->RenderGetParm)
	{
		if (!g_SDHLTLoggedMissingGL)
		{
			g_SDHLTLoggedMissingGL = true;
			gEngfuncs.Con_Printf("SDHLT lightmaps: Xash3D render API v37 texture/lightstyle functions are unavailable\n");
		}
		return false;
	}
	if (!sourceHeader || sourceHeader->textureindex <= 0 || sourceHeader->numtextures <= 0 ||
		sourceHeader->numtextures > MAXSTUDIOSKINS)
		return false;
	if (!SDHLT_LoadGPUComposerAPI())
		return false;

	const int maxImageUnits = (int)g_SDHLTRenderAPI->RenderGetParm(PARM_MAX_IMAGE_UNITS, 0);
	if (maxImageUnits <= 1)
		return false;

	const std::map<int, SDHLTModelLightmapV3Record>* recordMap = NULL;
	std::map<int, std::map<int, SDHLTModelLightmapV3Record> >::const_iterator recordsV4 =
		g_SDHLTModelLightmapV4Records.find(instanceId);
	if (recordsV4 != g_SDHLTModelLightmapV4Records.end())
		recordMap = &recordsV4->second;
	else
	{
		std::map<int, std::map<int, SDHLTModelLightmapV3Record> >::const_iterator recordsV3 =
			g_SDHLTModelLightmapV3Records.find(instanceId);
		if (recordsV3 != g_SDHLTModelLightmapV3Records.end())
			recordMap = &recordsV3->second;
	}
	if (!recordMap)
		return false;

	mstudiotexture_t* sourceTextures = (mstudiotexture_t*)((byte*)sourceHeader + sourceHeader->textureindex);
	unsigned int updatedCount = 0;
	for (std::map<int, SDHLTModelLightmapV3Record>::const_iterator rec = recordMap->begin();
		rec != recordMap->end(); ++rec)
	{
		const int ti = rec->first;
		const SDHLTModelLightmapV3Record& data = rec->second;
		const unsigned int expectedSourceWidth = data.sourceTextureWidth ? data.sourceTextureWidth : data.textureWidth;
		const unsigned int expectedSourceHeight = data.sourceTextureHeight ? data.sourceTextureHeight : data.textureHeight;
		if (ti < 0 || ti >= sourceHeader->numtextures ||
			sourceTextures[ti].width != (int)expectedSourceWidth ||
			sourceTextures[ti].height != (int)expectedSourceHeight ||
			sourceTextures[ti].index <= 0)
			continue;
		if (data.layers.empty() || data.layers.size() + 1u > (unsigned int)maxImageUnits)
		{
			if (!g_SDHLTLoggedGPUComposerFailure)
			{
				g_SDHLTLoggedGPUComposerFailure = true;
				gEngfuncs.Con_Printf("SDHLT lightmaps: material %d needs %u GPU texture units (available %d); GPU style composition skipped\n",
					ti, (unsigned int)data.layers.size() + 1u, maxImageUnits);
			}
			continue;
		}

		const int sourceTexture = data.hasAtlasAlbedo ?
			SDHLT_CreateAlbedoAtlasTexture(instanceId, ti, data) : sourceTextures[ti].index;
		if (sourceTexture <= 0)
			continue;

		const size_t fullPixels = (size_t)data.textureWidth * data.textureHeight;
		const size_t samplePixels = (size_t)data.sampleWidth * data.sampleHeight;
		if (!fullPixels || !samplePixels || fullPixels > 64u * 1024u * 1024u ||
			samplePixels > 64u * 1024u * 1024u)
			continue;

		std::vector<int> currentScales;
		for (std::map<unsigned int, SDHLTModelLightmapV3Layer>::const_iterator layerIt = data.layers.begin();
			layerIt != data.layers.end(); ++layerIt)
		{
			int scale = (int)g_SDHLTRenderAPI->RenderGetParm(PARM_LIGHTSTYLEVALUE, (int)layerIt->first);
			if (scale < 0) scale = 0;
			currentScales.push_back(scale);
		}

		std::map<int, std::vector<int> >::const_iterator previousScales =
			g_SDHLTLastStyleValues[instanceId].find(ti);
		std::map<int, int>::const_iterator existingTexture =
			g_SDHLTBakedTextureIndices[instanceId].find(ti);
		const bool isNewOutput = existingTexture == g_SDHLTBakedTextureIndices[instanceId].end();
		if (!isNewOutput && previousScales != g_SDHLTLastStyleValues[instanceId].end() &&
			previousScales->second == currentScales)
			continue;

		SDHLTModelLightmapV3PreparedTexture& prepared = g_SDHLTPreparedStyleTextures[instanceId][ti];
		const unsigned long long layerBytes = (unsigned long long)fullPixels * 4ull;
		const size_t remainingLayers = data.layers.size() > prepared.layers.size() ?
			data.layers.size() - prepared.layers.size() : 0u;
		const unsigned long long requiredBytes = layerBytes * remainingLayers +
			(isNewOutput ? layerBytes : 0ull);
		if (requiredBytes > (unsigned long long)(SDHLT_MAX_BAKED_TEXTURE_BYTES - g_SDHLTBakedTextureBytes))
		{
			gEngfuncs.Con_Printf("SDHLT lightmaps: GPU style textures exceed the 512 MiB texture budget; instance %d texture %d skipped\n",
				instanceId, ti);
			continue;
		}
		if (prepared.failed)
			continue;
		if (prepared.layers.size() < data.layers.size())
		{
			// Limit CPU decompression/upsampling work to one small row batch per
			// frame. The first draw can therefore keep using the original model
			// while the atlas/style textures are prepared incrementally.
			if (g_SDHLTLastPrepareFrame == frameCount)
				continue;

			if (!prepared.pending)
			{
				std::map<unsigned int, SDHLTModelLightmapV3Layer>::const_iterator nextLayer =
					data.layers.begin();
				for (size_t layerIndex = 0; layerIndex < prepared.layers.size() && nextLayer != data.layers.end(); ++layerIndex)
					++nextLayer;
				if (nextLayer == data.layers.end())
				{
					prepared.failed = true;
					continue;
				}
				if (nextLayer->second.mask.size() != (samplePixels + 7u) / 8u ||
					!SDHLT_UnpackStyleIndices(nextLayer->second, prepared.pendingSampleIndices, samplePixels))
				{
					prepared.failed = true;
					gEngfuncs.Con_DPrintf("SDHLT lightmaps: invalid indexed style data for instance %d material %d\n",
						instanceId, ti);
					continue;
				}
				prepared.pendingStyleId = nextLayer->first;
				prepared.pendingNextRow = 0;
				prepared.pendingPixels.assign(fullPixels * 4u, 0u);
				prepared.pending = true;
			}

			std::map<unsigned int, SDHLTModelLightmapV3Layer>::const_iterator pendingLayer =
				data.layers.find(prepared.pendingStyleId);
			if (pendingLayer == data.layers.end() ||
				prepared.pendingSampleIndices.size() != samplePixels ||
				prepared.pendingPixels.size() != fullPixels * 4u)
			{
				prepared.failed = true;
				continue;
			}

			const unsigned int rowsPerFrame = 64u;
			const unsigned int endRow = (unsigned int)qmin((int)data.textureHeight,
				(int)prepared.pendingNextRow + (int)rowsPerFrame);
			for (unsigned int y = prepared.pendingNextRow; y < endRow; ++y)
			for (unsigned int x = 0; x < data.textureWidth; ++x)
			{
				const float sx = ((x + 0.5f) * data.sampleWidth / data.textureWidth) - 0.5f;
				const float sy = ((y + 0.5f) * data.sampleHeight / data.textureHeight) - 0.5f;
				int x0 = (int)floor(sx);
				int y0 = (int)floor(sy);
				float fx = sx - x0;
				float fy = sy - y0;
				int x1, y1;
				unsigned int sample[4];
				float weights[4], coverage = 0.0f;
				const size_t dst = (size_t)y * data.textureWidth + x;
				if (x0 < 0) { x0 = 0; fx = 0.0f; }
				if (y0 < 0) { y0 = 0; fy = 0.0f; }
				x1 = x0 + 1; y1 = y0 + 1;
				if (x1 >= (int)data.sampleWidth) x1 = (int)data.sampleWidth - 1;
				if (y1 >= (int)data.sampleHeight) y1 = (int)data.sampleHeight - 1;
				sample[0] = (unsigned int)y0 * data.sampleWidth + x0;
				sample[1] = (unsigned int)y0 * data.sampleWidth + x1;
				sample[2] = (unsigned int)y1 * data.sampleWidth + x0;
				sample[3] = (unsigned int)y1 * data.sampleWidth + x1;
				weights[0] = (1.0f - fx) * (1.0f - fy);
				weights[1] = fx * (1.0f - fy);
				weights[2] = (1.0f - fx) * fy;
				weights[3] = fx * fy;
				for (int n = 0; n < 4; ++n)
					if (pendingLayer->second.mask[sample[n] >> 3] & (1u << (sample[n] & 7u)))
						coverage += weights[n];
				if (coverage > 0.000001f)
				{
					for (int channel = 0; channel < 3; ++channel)
					{
						float value = 0.0f;
						for (int n = 0; n < 4; ++n)
						{
							if (pendingLayer->second.mask[sample[n] >> 3] & (1u << (sample[n] & 7u)))
							{
								const unsigned int paletteIndex = prepared.pendingSampleIndices[sample[n]];
								value += pendingLayer->second.palette[paletteIndex * 3u + channel] * weights[n];
							}
						}
						value /= coverage;
						if (value < 0.0f) value = 0.0f;
						if (value > 255.0f) value = 255.0f;
						prepared.pendingPixels[dst * 4u + channel] = (unsigned char)(value + 0.5f);
					}
				}
				prepared.pendingPixels[dst * 4u + 3u] = 255u;
			}
			prepared.pendingNextRow = endRow;
			g_SDHLTLastPrepareFrame = frameCount;

			if (prepared.pendingNextRow >= data.textureHeight)
			{
				char layerName[256];
				snprintf(layerName, sizeof(layerName), "*sdhl4_lm_%04d_%02d_%02u",
					instanceId, ti, prepared.pendingStyleId);
				const int layerTexture = g_SDHLTRenderAPI->GL_CreateTexture(
					layerName, (int)data.textureWidth, (int)data.textureHeight,
					&prepared.pendingPixels[0],
					(texFlags_t)(TF_COLORMAP | TF_NOMIPMAP | TF_ALLOW_NEAREST));
				if (layerTexture <= 0)
				{
					prepared.failed = true;
					prepared.pending = false;
					prepared.pendingSampleIndices.clear();
					prepared.pendingPixels.clear();
					continue;
				}
				SDHLTModelLightmapV3PreparedLayer preparedLayer;
				preparedLayer.textureIndex = layerTexture;
				prepared.layers.push_back(preparedLayer);
				g_SDHLTOwnedBakedTextures[instanceId].push_back((unsigned int)layerTexture);
				g_SDHLTBakedTextureBytes += fullPixels * 4u;
				prepared.pending = false;
				prepared.pendingSampleIndices.clear();
				prepared.pendingPixels.clear();
			}
			if (prepared.layers.size() != data.layers.size())
				continue;
		}

		if (prepared.layers.size() != currentScales.size())
			continue;

		int outputTexture = 0;
		if (isNewOutput)
		{
			const unsigned long long outputBytes = (unsigned long long)fullPixels * 4ull;
			if (outputBytes > (unsigned long long)(SDHLT_MAX_BAKED_TEXTURE_BYTES - g_SDHLTBakedTextureBytes))
				continue;

			std::vector<unsigned char> blank(fullPixels * 4u, 0);
			const bool hasAlpha = !data.alphaMask.empty() ||
				(sourceTextures[ti].flags & STUDIO_NF_TRANSPARENT) != 0;
			texFlags_t flags = (texFlags_t)(TF_COLORMAP | TF_NOMIPMAP | TF_ALLOW_NEAREST);
			if (hasAlpha)
				flags = (texFlags_t)(flags | TF_HAS_ALPHA);
			char outputName[256];
			snprintf(outputName, sizeof(outputName), "*sdhl4_%04d_%02d", instanceId, ti);
			outputTexture = g_SDHLTRenderAPI->GL_CreateTexture(
				outputName, (int)data.textureWidth, (int)data.textureHeight, &blank[0], flags);
			if (outputTexture <= 0)
				continue;
		}
		else
			outputTexture = existingTexture->second;

		SDHLTModelLightmapV3PreparedTexture& preparedTexture = prepared;
		if (!SDHLT_RenderGPUStyleComposite(sourceTexture, outputTexture,
			preparedTexture, currentScales, data.textureWidth, data.textureHeight))
		{
			if (isNewOutput)
				g_SDHLTRenderAPI->GL_FreeTexture((unsigned int)outputTexture);
			continue;
		}

		if (isNewOutput)
		{
			g_SDHLTBakedTextureIndices[instanceId][ti] = outputTexture;
			g_SDHLTOwnedBakedTextures[instanceId].push_back((unsigned int)outputTexture);
			g_SDHLTBakedTextureBytes += fullPixels * 4u;
		}
		g_SDHLTLastStyleValues[instanceId][ti] = currentScales;
		++updatedCount;
	}

	if (g_SDHLTBakedTextureIndices[instanceId].empty())
		return false;
	if (updatedCount)
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: GPU-composited %u SDML v4/v3 material atlas texture(s) for instance %d from live lightstyles\n",
			updatedCount, instanceId);
	return true;
}

static bool SDHLT_CreateBakedTextures(int instanceId, studiohdr_t* sourceHeader)
{
	if (!g_SDHLTRenderAPI || !g_SDHLTRenderAPI->GL_CreateTexture ||
		!g_SDHLTRenderAPI->GL_FreeTexture)
	{
		if (!g_SDHLTLoggedMissingGL)
		{
			g_SDHLTLoggedMissingGL = true;
			gEngfuncs.Con_Printf("SDHLT lightmaps: Xash3D render API v37 texture functions are unavailable\n");
		}
		return false;
	}
	if (!sourceHeader || sourceHeader->textureindex <= 0 || sourceHeader->numtextures <= 0 ||
		sourceHeader->numtextures > MAXSTUDIOSKINS)
		return false;
	std::map<int, std::map<int, SDHLTModelLightmapV2Record> >::const_iterator records =
		g_SDHLTModelLightmapV2Records.find(instanceId);
	if (records == g_SDHLTModelLightmapV2Records.end()) return false;
	if (g_SDHLTBakedTextureIndices[instanceId].size() >= records->second.size()) return true;

	mstudiotexture_t* sourceTextures = (mstudiotexture_t*)((byte*)sourceHeader+sourceHeader->textureindex);
	for (std::map<int, SDHLTModelLightmapV2Record>::const_iterator rec=records->second.begin();rec!=records->second.end();++rec)
	{
		const int ti=rec->first;
		const SDHLTModelLightmapV2Record& data=rec->second;
		if (g_SDHLTBakedTextureIndices[instanceId].find(ti) != g_SDHLTBakedTextureIndices[instanceId].end())
			continue;
		if(ti<0||ti>=sourceHeader->numtextures||sourceTextures[ti].width!=(int)data.textureWidth||
			sourceTextures[ti].height!=(int)data.textureHeight) continue;
		const size_t pixels=(size_t)data.textureWidth*data.textureHeight;
		const size_t textureBytes = pixels * 4u;
		if (textureBytes > SDHLT_MAX_BAKED_TEXTURE_BYTES - g_SDHLTBakedTextureBytes)
		{
			gEngfuncs.Con_Printf("SDHLT lightmaps: embedded textures exceed the 512 MiB GPU texture safety budget; instance %d texture %d skipped\n",
				instanceId, ti);
			continue;
		}
		std::vector<unsigned char> indices;
		if(!SDHLT_UnpackBakedIndices(data,indices,pixels)) continue;
		const bool hasAlpha = !data.alphaMask.empty();
		const size_t outputComponents = hasAlpha ? 4u : 3u;
		std::vector<unsigned char> rgba(pixels * outputComponents, 255);
		for(size_t p=0;p<pixels;++p)
		{
			const unsigned int pi=indices[p];
			rgba[p*outputComponents+0]=data.bakedPalette[pi*3+0];
			rgba[p*outputComponents+1]=data.bakedPalette[pi*3+1];
			rgba[p*outputComponents+2]=data.bakedPalette[pi*3+2];
			if(hasAlpha && (data.alphaMask[p>>3]&(1u<<(p&7u)))==0) rgba[p*4+3]=0;
		}
		char name[256];
		// Texture names must fit Xash3D's fixed texture-name table. We free
		// these objects on map change/reload, so instance+texture IDs suffice.
		snprintf(name,sizeof(name),"*sdhl2_%04d_%02d",instanceId,ti);
		// Match the normal studio texture's repeat addressing. Only mark alpha
		// when the source MDL material carries a transparent-index mask.
		texFlags_t flags=TF_COLORMAP;
		if(hasAlpha) flags=(texFlags_t)(flags|TF_HAS_ALPHA);
		const int tex=g_SDHLTRenderAPI->GL_CreateTexture(name,(int)data.textureWidth,(int)data.textureHeight,&rgba[0],flags);
		if(tex>0)
		{
			g_SDHLTBakedTextureIndices[instanceId][ti]=tex;
			g_SDHLTOwnedBakedTextures[instanceId].push_back((unsigned int)tex);
			g_SDHLTBakedTextureBytes += textureBytes;
		}
	}
	if(g_SDHLTBakedTextureIndices[instanceId].empty()) return false;
	gEngfuncs.Con_DPrintf("SDHLT lightmaps: created %u embedded baked texture(s) for instance %d\n",
		(unsigned int)g_SDHLTBakedTextureIndices[instanceId].size(),instanceId);
	return true;
}

void SDHLT_ReloadLightmaps_f(void)
{
#if OPENGL_AVAILABLE
	SDHLT_ClearModelLightmapState();
	g_SDHLTLoadedMap.clear();
	g_SDHLTMapName.clear();
	g_SDHLTMapLoadAttempted=false;
	g_SDHLTMapLastAttemptFrame=-100000;
	gEngfuncs.Con_Printf("SDHLT lightmaps: cache cleared; BSPX will be reloaded on the next model draw\n");
#else
	gEngfuncs.Con_Printf("SDHLT lightmaps: OpenGL renderer is unavailable\n");
#endif
}

#endif

#if !OPENGL_AVAILABLE
void SDHLT_ReloadLightmaps_f(void)
{
	gEngfuncs.Con_Printf("SDHLT lightmaps: this build has no OpenGL renderer\n");
}
#endif

extern cvar_t* cl_righthand;
extern bool ShouldMirrorCurrentViewModel();
#ifdef CLIENT_DLL
extern bool g_bCrossbowScopeVisible;
#endif


// Global engine <-> studio model rendering code interface
engine_studio_api_t IEngineStudio;

#ifdef CLIENT_DLL
static void DrawCrossbowScopeOverlay()
{
	if (!g_bCrossbowScopeVisible)
		return;

	static const char* kScopeSpriteNames[] = {
		"crossbow_scope",
		"sniper_scope",
		"scope"
	};

	HSPRITE hScopeSprite = NULL;
	const wrect_t* pScopeRect = NULL;

	for (size_t i = 0; i < sizeof(kScopeSpriteNames) / sizeof(kScopeSpriteNames[0]); ++i)
	{
		int spriteIndex = gHUD.GetSpriteIndex(kScopeSpriteNames[i]);
		if (spriteIndex < 0)
			continue;

		hScopeSprite = gHUD.GetSprite(spriteIndex);
		pScopeRect = &gHUD.GetSpriteRect(spriteIndex);
		break;
	}

	if (!hScopeSprite || !pScopeRect)
		return;

	SPR_Set(hScopeSprite, 255, 255, 255);
	SPR_DrawHoles(0, 0, 0, pScopeRect);
}
#endif

/////////////////////
// Implementation of CStudioModelRenderer.h
#define LEGS_BONES_COUNT	8

// enumerate all the bones that used for gait animation
const char* legs_bones[] =
{
	"Bip01",
	"Bip01 Pelvis",
	"Bip01 L Leg",
	"Bip01 L Leg1",
	"Bip01 L Foot",
	"Bip01 R Leg",
	"Bip01 R Leg1",
	"Bip01 R Foot"
};

/*
====================
Init

====================
*/
void CStudioModelRenderer::Init()
{
	StudioCacheFullbrightNames();

	// Set up some variables shared with engine
	m_pCvarHiModels = IEngineStudio.GetCvar("cl_himodels");
	m_pCvarDeveloper = IEngineStudio.GetCvar("developer");
	m_pCvarDrawEntities = IEngineStudio.GetCvar("r_drawentities");

	m_pChromeSprite = IEngineStudio.GetChromeSprite();

	IEngineStudio.GetModelCounters(&m_pStudioModelCount, &m_pModelsDrawn);

	// Get pointers to engine data structures
	m_pbonetransform = (float (*)[MAXSTUDIOBONES][3][4])IEngineStudio.StudioGetBoneTransform();
	m_plighttransform = (float (*)[MAXSTUDIOBONES][3][4])IEngineStudio.StudioGetLightTransform();
	m_paliastransform = (float (*)[3][4])IEngineStudio.StudioGetAliasTransform();
	m_protationmatrix = (float (*)[3][4])IEngineStudio.StudioGetRotationMatrix();
}

/*
====================
CStudioModelRenderer

====================
*/
CStudioModelRenderer::CStudioModelRenderer()
{
	m_fDoInterp = 1;
	m_fGaitEstimation = 1;
	m_pCurrentEntity = NULL;
	m_pCvarHiModels = NULL;
	m_pCvarDeveloper = NULL;
	m_pCvarDrawEntities = NULL;
	m_pChromeSprite = NULL;
	m_pStudioModelCount = NULL;
	m_pModelsDrawn = NULL;
	m_protationmatrix = NULL;
	m_paliastransform = NULL;
	m_pbonetransform = NULL;
	m_plighttransform = NULL;
	m_pStudioHeader = NULL;
	m_pBodyPart = NULL;
	m_pSubModel = NULL;
	m_pPlayerInfo = NULL;
	m_pRenderModel = NULL;
}

/*
====================
~CStudioModelRenderer

====================
*/
CStudioModelRenderer::~CStudioModelRenderer()
{
}

/*
====================
StudioCalcBoneAdj

====================
*/
void CStudioModelRenderer::StudioCalcBoneAdj(float dadt, float* adj, const byte* pcontroller1, const byte* pcontroller2, byte mouthopen)
{
	int i, j;
	float value;
	mstudiobonecontroller_t* pbonecontroller;

	pbonecontroller = (mstudiobonecontroller_t*)((byte*)m_pStudioHeader + m_pStudioHeader->bonecontrollerindex);

	for (j = 0; j < m_pStudioHeader->numbonecontrollers; j++)
	{
		i = pbonecontroller[j].index;
		if (i <= 3)
		{
			// check for 360% wrapping
			if (pbonecontroller[j].type & STUDIO_RLOOP)
			{
				if (abs(pcontroller1[i] - pcontroller2[i]) > 128)
				{
					int a, b;
					a = (pcontroller1[j] + 128) % 256;
					b = (pcontroller2[j] + 128) % 256;
					value = ((a * dadt) + (b * (1.0f - dadt)) - 128.0f) * (360.0f / 256.0f) + pbonecontroller[j].start;
				}
				else
				{
					value = ((pcontroller1[i] * dadt + (pcontroller2[i]) * (1.0f - dadt))) * (360.0f / 256.0f) + pbonecontroller[j].start;
				}
			}
			else
			{
				value = (pcontroller1[i] * dadt + pcontroller2[i] * (1.0f - dadt)) / 255.0f;
				if (value < 0.0f) value = 0.0f;
				if (value > 1.0f) value = 1.0f;
				value = (1.0f - value) * pbonecontroller[j].start + value * pbonecontroller[j].end;
			}
			// Con_DPrintf( "%d %d %f : %f\n", m_pCurrentEntity->curstate.controller[j], m_pCurrentEntity->latched.prevcontroller[j], value, dadt );
		}
		else
		{
			value = mouthopen / 64.0f;
			if (value > 1.0f) value = 1.0f;
			value = (1.0f - value) * pbonecontroller[j].start + value * pbonecontroller[j].end;
			// Con_DPrintf( "%d %f\n", mouthopen, value );
		}

		switch (pbonecontroller[j].type & STUDIO_TYPES)
		{
		case STUDIO_XR:
		case STUDIO_YR:
		case STUDIO_ZR:
			adj[j] = value * (M_PI_F / 180.0f);
			break;
		case STUDIO_X:
		case STUDIO_Y:
		case STUDIO_Z:
			adj[j] = value;
			break;
		}
	}
}


/*
====================
StudioCalcBoneQuaterion

====================
*/
void CStudioModelRenderer::StudioCalcBoneQuaterion(int frame, float s, mstudiobone_t* pbone, mstudioanim_t* panim, float* adj, float* q)
{
	int j, k;
	vec4_t q1, q2;
	Vector angle1, angle2;
	mstudioanimvalue_t* panimvalue;

	for (j = 0; j < 3; j++)
	{
		if (panim->offset[j + 3] == 0)
		{
			angle2[j] = angle1[j] = pbone->value[j + 3]; // default;
		}
		else
		{
			panimvalue = (mstudioanimvalue_t*)((byte*)panim + panim->offset[j + 3]);
			k = frame;
			// DEBUG
			if (panimvalue->num.total < panimvalue->num.valid)
				k = 0;
			while (panimvalue->num.total <= k)
			{
				k -= panimvalue->num.total;
				panimvalue += panimvalue->num.valid + 1;
				// DEBUG
				if (panimvalue->num.total < panimvalue->num.valid)
					k = 0;
			}
			// Bah, missing blend!
			if (panimvalue->num.valid > k)
			{
				angle1[j] = panimvalue[k + 1].value;

				if (panimvalue->num.valid > k + 1)
				{
					angle2[j] = panimvalue[k + 2].value;
				}
				else
				{
					if (panimvalue->num.total > k + 1)
						angle2[j] = angle1[j];
					else
						angle2[j] = panimvalue[panimvalue->num.valid + 2].value;
				}
			}
			else
			{
				angle1[j] = panimvalue[panimvalue->num.valid].value;
				if (panimvalue->num.total > k + 1)
				{
					angle2[j] = angle1[j];
				}
				else
				{
					angle2[j] = panimvalue[panimvalue->num.valid + 2].value;
				}
			}
			angle1[j] = pbone->value[j + 3] + angle1[j] * pbone->scale[j + 3];
			angle2[j] = pbone->value[j + 3] + angle2[j] * pbone->scale[j + 3];
		}

		if (pbone->bonecontroller[j + 3] != -1)
		{
			angle1[j] += adj[pbone->bonecontroller[j + 3]];
			angle2[j] += adj[pbone->bonecontroller[j + 3]];
		}
	}

	if (!VectorCompare(angle1, angle2))
	{
		AngleQuaternion(angle1, q1);
		AngleQuaternion(angle2, q2);
		QuaternionSlerp(q1, q2, s, q);
	}
	else
	{
		AngleQuaternion(angle1, q);
	}
}

/*
====================
StudioCalcBonePosition

====================
*/
void CStudioModelRenderer::StudioCalcBonePosition(int frame, float s, mstudiobone_t* pbone, mstudioanim_t* panim, float* adj, float* pos)
{
	int j, k;
	mstudioanimvalue_t* panimvalue;

	for (j = 0; j < 3; j++)
	{
		pos[j] = pbone->value[j]; // default;
		if (panim->offset[j] != 0)
		{
			panimvalue = (mstudioanimvalue_t*)((byte*)panim + panim->offset[j]);
			/*
			if( i == 0 && j == 0 )
				Con_DPrintf( "%d  %d:%d  %f\n", frame, panimvalue->num.valid, panimvalue->num.total, s );
			*/

			k = frame;
			// DEBUG
			if (panimvalue->num.total < panimvalue->num.valid)
				k = 0;
			// find span of values that includes the frame we want
			while (panimvalue->num.total <= k)
			{
				k -= panimvalue->num.total;
				panimvalue += panimvalue->num.valid + 1;
				// DEBUG
				if (panimvalue->num.total < panimvalue->num.valid)
					k = 0;
			}
			// if we're inside the span
			if (panimvalue->num.valid > k)
			{
				// and there's more data in the span
				if (panimvalue->num.valid > k + 1)
				{
					pos[j] += (panimvalue[k + 1].value * (1.0f - s) + s * panimvalue[k + 2].value) * pbone->scale[j];
				}
				else
				{
					pos[j] += panimvalue[k + 1].value * pbone->scale[j];
				}
			}
			else
			{
				// are we at the end of the repeating values section and there's another section with data?
				if (panimvalue->num.total <= k + 1)
				{
					pos[j] += (panimvalue[panimvalue->num.valid].value * (1.0f - s) + s * panimvalue[panimvalue->num.valid + 2].value) * pbone->scale[j];
				}
				else
				{
					pos[j] += panimvalue[panimvalue->num.valid].value * pbone->scale[j];
				}
			}
		}
		if (pbone->bonecontroller[j] != -1 && adj)
		{
			pos[j] += adj[pbone->bonecontroller[j]];
		}
	}
}

/*
====================
StudioSlerpBones

====================
*/
void CStudioModelRenderer::StudioSlerpBones(vec4_t q1[], float pos1[][3], vec4_t q2[], float pos2[][3], float s)
{
	int i;
	float s1;

	if (s < 0.0f)
		s = 0.0f;
	else if (s > 1.0f)
		s = 1.0f;

	s1 = 1.0f - s;

	switch (m_pStudioHeader->numbones % 4)
	{
	case 3:
		QuaternionSlerp(q1[0], q2[0], s, q1[0]);
		QuaternionSlerp(q1[1], q2[1], s, q1[1]);
		QuaternionSlerp(q1[2], q2[2], s, q1[2]);
		break;
	case 2:
		QuaternionSlerp(q1[0], q2[0], s, q1[0]);
		QuaternionSlerp(q1[1], q2[1], s, q1[1]);
		break;
	case 1:
		QuaternionSlerp(q1[0], q2[0], s, q1[0]);
		break;
	case 0:
		break;
	}
	for (i = m_pStudioHeader->numbones % 4; i < m_pStudioHeader->numbones; i += 4)
		QuaternionSlerpX4(q1 + i, q2 + i, s, q1 + i);

	for (i = 0; i < m_pStudioHeader->numbones; i++)
	{
		pos1[i][0] = pos1[i][0] * s1 + pos2[i][0] * s;
		pos1[i][1] = pos1[i][1] * s1 + pos2[i][1] * s;
		pos1[i][2] = pos1[i][2] * s1 + pos2[i][2] * s;
	}
}

/*
====================
StudioGetAnim

====================
*/
mstudioanim_t* CStudioModelRenderer::StudioGetAnim(model_t* m_pSubModel, mstudioseqdesc_t* pseqdesc)
{
	mstudioseqgroup_t* pseqgroup;
	cache_user_t* paSequences;

	pseqgroup = (mstudioseqgroup_t*)((byte*)m_pStudioHeader + m_pStudioHeader->seqgroupindex) + pseqdesc->seqgroup;

	if (pseqdesc->seqgroup == 0)
	{
		return (mstudioanim_t*)((byte*)m_pStudioHeader + pseqdesc->animindex);
	}

	paSequences = (cache_user_t*)m_pSubModel->submodels;

	if (paSequences == NULL)
	{
		paSequences = (cache_user_t*)IEngineStudio.Mem_Calloc(16, sizeof(cache_user_t)); // UNDONE: leak!
		m_pSubModel->submodels = (dmodel_t*)paSequences;
	}

	if (!IEngineStudio.Cache_Check((struct cache_user_s*)&(paSequences[pseqdesc->seqgroup])))
	{
		gEngfuncs.Con_DPrintf("loading %s\n", pseqgroup->name);
		IEngineStudio.LoadCacheFile(pseqgroup->name, (struct cache_user_s*)&paSequences[pseqdesc->seqgroup]);
	}
	return (mstudioanim_t*)((byte*)paSequences[pseqdesc->seqgroup].data + pseqdesc->animindex);
}

/*
====================
StudioPlayerBlend

====================
*/
void CStudioModelRenderer::StudioPlayerBlend(mstudioseqdesc_t* pseqdesc, int* pBlend, float* pPitch)
{
	// calc up/down pointing
	*pBlend = (*pPitch * 3);
	if (*pBlend < pseqdesc->blendstart[0])
	{
		*pPitch -= pseqdesc->blendstart[0] / 3.0f;
		*pBlend = 0;
	}
	else if (*pBlend > pseqdesc->blendend[0])
	{
		*pPitch -= pseqdesc->blendend[0] / 3.0f;
		*pBlend = 255;
	}
	else
	{
		if (pseqdesc->blendend[0] - pseqdesc->blendstart[0] < 0.1f) // catch qc error
			*pBlend = 127;
		else
			*pBlend = 255 * (*pBlend - pseqdesc->blendstart[0]) / (pseqdesc->blendend[0] - pseqdesc->blendstart[0]);
		*pPitch = 0;
	}
}

/*
====================
StudioSetUpTransform

====================
*/
void CStudioModelRenderer::StudioSetUpTransform(int trivial_accept)
{
	int i;
	Vector angles;
	Vector modelpos;

	// tweek model origin
	//for( i = 0; i < 3; i++ )
	//	modelpos[i] = m_pCurrentEntity->origin[i];

	VectorCopy(m_pCurrentEntity->origin, modelpos);

	// TODO: should really be stored with the entity instead of being reconstructed
	// TODO: should use a look-up table
	// TODO: could cache lazily, stored in the entity
	angles[ROLL] = m_pCurrentEntity->curstate.angles[ROLL];
	angles[PITCH] = m_pCurrentEntity->curstate.angles[PITCH];
	angles[YAW] = m_pCurrentEntity->curstate.angles[YAW];

	//Con_DPrintf( "Angles %4.2f prev %4.2f for %i\n", angles[PITCH], m_pCurrentEntity->index );
	//Con_DPrintf( "movetype %d %d\n", m_pCurrentEntity->movetype, m_pCurrentEntity->aiment );
	if (m_pCurrentEntity->curstate.movetype == MOVETYPE_STEP)
	{
		float f = 0;
		float d;
		mstudioseqdesc_t* pseqdesc = (mstudioseqdesc_t*)((byte*)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->curstate.sequence;//acess to studio flags

		// don't do it if the goalstarttime hasn't updated in a while.

		// NOTE:  Because we need to interpolate multiplayer characters, the interpolation time limit
		//  was increased to 1.0 s., which is 2x the max lag we are accounting for.

		if ((m_clTime < m_pCurrentEntity->curstate.animtime + 1.0f) &&
			(m_pCurrentEntity->curstate.animtime != m_pCurrentEntity->latched.prevanimtime))
		{
			f = (m_clTime - m_pCurrentEntity->curstate.animtime) / (m_pCurrentEntity->curstate.animtime - m_pCurrentEntity->latched.prevanimtime);
			//Con_DPrintf( "%4.2f %.2f %.2f\n", f, m_pCurrentEntity->curstate.animtime, m_clTime );
		}

		if (m_fDoInterp)
		{
			// ugly hack to interpolate angle, position. current is reached 0.1 seconds after being set
			f = f - 1.0f;
		}
		else
		{
			f = 0.0f;
		}
#if 1
		if (pseqdesc->motiontype & STUDIO_LX || m_pCurrentEntity->curstate.eflags & EFLAG_SLERP)
#endif
			for (i = 0; i < 3; i++)
			{
				modelpos[i] += (m_pCurrentEntity->origin[i] - m_pCurrentEntity->latched.prevorigin[i]) * f;
			}

		// NOTE:  Because multiplayer lag can be relatively large, we don't want to cap
		//  f at 1.5 anymore.
		//if( f > -1.0f && f < 1.5f ) {}
			//Con_DPrintf( "%.0f %.0f\n",m_pCurrentEntity->msg_angles[0][YAW], m_pCurrentEntity->msg_angles[1][YAW] );
		for (i = 0; i < 3; i++)
		{
			float ang1, ang2;

			ang1 = m_pCurrentEntity->angles[i];
			ang2 = m_pCurrentEntity->latched.prevangles[i];

			d = ang1 - ang2;
			if (d > 180.0f)
			{
				d -= 360.0f;
			}
			else if (d < -180.0f)
			{
				d += 360.0f;
			}

			angles[i] += d * f;
		}
		//Con_DPrintf( "%.3f \n", f );
	}
	else if (m_pCurrentEntity->curstate.movetype != MOVETYPE_NONE)
	{
		VectorCopy(m_pCurrentEntity->angles, angles);
	}

	//Con_DPrintf( "%.0f %0.f %0.f\n", modelpos[0], modelpos[1], modelpos[2] );
	//Con_DPrintf( "%.0f %0.f %0.f\n", angles[0], angles[1], angles[2] );

	angles[PITCH] = -angles[PITCH];
	AngleMatrix(angles, (*m_protationmatrix));

	if (!IEngineStudio.IsHardware())
	{
		static float viewmatrix[3][4];

		VectorCopy(m_vRight, viewmatrix[0]);
		VectorCopy(m_vUp, viewmatrix[1]);
		VectorInverse(viewmatrix[1]);
		VectorCopy(m_vNormal, viewmatrix[2]);

		(*m_protationmatrix)[0][3] = modelpos[0] - m_vRenderOrigin[0];
		(*m_protationmatrix)[1][3] = modelpos[1] - m_vRenderOrigin[1];
		(*m_protationmatrix)[2][3] = modelpos[2] - m_vRenderOrigin[2];

		ConcatTransforms(viewmatrix, (*m_protationmatrix), (*m_paliastransform));

		// do the scaling up of x and y to screen coordinates as part of the transform
		// for the unclipped case (it would mess up clipping in the clipped case).
		// Also scale down z, so 1/z is scaled 31 bits for free, and scale down x and y
		// correspondingly so the projected x and y come out right
		// FIXME: make this work for clipped case too?
		if (trivial_accept)
		{
			for (i = 0; i < 4; i++)
			{
				(*m_paliastransform)[0][i] *= m_fSoftwareXScale * (1.0f / (ZISCALE * 0x10000));
				(*m_paliastransform)[1][i] *= m_fSoftwareYScale * (1.0f / (ZISCALE * 0x10000));
				(*m_paliastransform)[2][i] *= 1.0f / (ZISCALE * 0x10000);
			}
		}
	}

	(*m_protationmatrix)[0][3] = modelpos[0];
	(*m_protationmatrix)[1][3] = modelpos[1];
	(*m_protationmatrix)[2][3] = modelpos[2];

	if (m_pCurrentEntity->curstate.scale != 0)
	{
		int j;
		for (i = 0; i < 3; i++)
		{
			for (j = 0; j < 3; j++)
			{
				(*m_protationmatrix)[i][j] *= m_pCurrentEntity->curstate.scale;
			}
		}
	}
}

/*
====================
StudioEstimateInterpolant

====================
*/
float CStudioModelRenderer::StudioEstimateInterpolant()
{
	float dadt = 1.0f;

	if (m_fDoInterp && (m_pCurrentEntity->curstate.animtime >= m_pCurrentEntity->latched.prevanimtime + 0.01f))
	{
		dadt = (m_clTime - m_pCurrentEntity->curstate.animtime) / 0.1f;
		if (dadt > 2.0f)
		{
			dadt = 2.0f;
		}
	}
	return dadt;
}

/*
====================
StudioCalcRotations

====================
*/
void CStudioModelRenderer::StudioCalcRotations(float pos[][3], vec4_t* q, mstudioseqdesc_t* pseqdesc, mstudioanim_t* panim, float f)
{
	int i;
	int frame;
	mstudiobone_t* pbone;

	float s;
	float adj[MAXSTUDIOCONTROLLERS];
	float dadt;

	if (f > pseqdesc->numframes - 1)
	{
		f = 0.0f;	// bah, fix this bug with changing sequences too fast
	}
	// BUG ( somewhere else ) but this code should validate this data.
	// This could cause a crash if the frame # is negative, so we'll go ahead
	//  and clamp it here
	else if (f < -0.01f)
	{
		f = -0.01f;
	}

	frame = (int)f;

	// Con_DPrintf( "%d %.4f %.4f %.4f %.4f %d\n", m_pCurrentEntity->curstate.sequence, m_clTime, m_pCurrentEntity->animtime, m_pCurrentEntity->frame, f, frame );

	// Con_DPrintf( "%f %f %f\n", m_pCurrentEntity->angles[ROLL], m_pCurrentEntity->angles[PITCH], m_pCurrentEntity->angles[YAW] );

	// Con_DPrintf( "frame %d %d\n", frame1, frame2 );

	dadt = StudioEstimateInterpolant();
	s = (f - frame);

	// add in programtic controllers
	pbone = (mstudiobone_t*)((byte*)m_pStudioHeader + m_pStudioHeader->boneindex);

	StudioCalcBoneAdj(dadt, adj, m_pCurrentEntity->curstate.controller, m_pCurrentEntity->latched.prevcontroller, m_pCurrentEntity->mouth.mouthopen);

	for (i = 0; i < m_pStudioHeader->numbones; i++, pbone++, panim++)
	{
		StudioCalcBoneQuaterion(frame, s, pbone, panim, adj, q[i]);

		StudioCalcBonePosition(frame, s, pbone, panim, adj, pos[i]);
		// if( 0 && i == 0 )
		//	Con_DPrintf( "%d %d %d %d\n", m_pCurrentEntity->curstate.sequence, frame, j, k );
	}

	if (pseqdesc->motiontype & STUDIO_X)
	{
		pos[pseqdesc->motionbone][0] = 0.0f;
	}
	if (pseqdesc->motiontype & STUDIO_Y)
	{
		pos[pseqdesc->motionbone][1] = 0.0f;
	}
	if (pseqdesc->motiontype & STUDIO_Z)
	{
		pos[pseqdesc->motionbone][2] = 0.0f;
	}

	s = 0 * ((1.0f - (f - (int)(f))) / (pseqdesc->numframes)) * m_pCurrentEntity->curstate.framerate;

	if (pseqdesc->motiontype & STUDIO_LX)
	{
		pos[pseqdesc->motionbone][0] += s * pseqdesc->linearmovement[0];
	}
	if (pseqdesc->motiontype & STUDIO_LY)
	{
		pos[pseqdesc->motionbone][1] += s * pseqdesc->linearmovement[1];
	}
	if (pseqdesc->motiontype & STUDIO_LZ)
	{
		pos[pseqdesc->motionbone][2] += s * pseqdesc->linearmovement[2];
	}
}

/*
====================
Studio_FxTransform

====================
*/
void CStudioModelRenderer::StudioFxTransform(cl_entity_t* ent, float transform[3][4])
{
	switch (ent->curstate.renderfx)
	{
	case kRenderFxDistort:
	case kRenderFxHologram:
		if (gEngfuncs.pfnRandomLong(0, 49) == 0)
		{
			int axis = gEngfuncs.pfnRandomLong(0, 1);
			if (axis == 1) // Choose between x & z
				axis = 2;
			VectorScale(transform[axis], gEngfuncs.pfnRandomFloat(1.0f, 1.484f), transform[axis]);
		}
		else if (gEngfuncs.pfnRandomLong(0, 49) == 0)
		{
			float offset;
			/*int axis = gEngfuncs.pfnRandomLong(0,1);
			if( axis == 1 ) // Choose between x & z
				axis = 2;*/
			offset = gEngfuncs.pfnRandomFloat(-10.0f, 10.0f);
			transform[gEngfuncs.pfnRandomLong(0, 2)][3] += offset;
		}
		break;
	case kRenderFxExplode:
	{
		float scale;

		scale = 1.0f + (m_clTime - ent->curstate.animtime) * 10.0f;
		if (scale > 2)	// Don't blow up more than 200%
			scale = 2;
		transform[0][1] *= scale;
		transform[1][1] *= scale;
		transform[2][1] *= scale;
	}
	break;
	}
}

/*
====================
StudioEstimateFrame

====================
*/
float CStudioModelRenderer::StudioEstimateFrame(mstudioseqdesc_t* pseqdesc)
{
	double dfdt, f;

	if (m_fDoInterp)
	{
		if (m_clTime < m_pCurrentEntity->curstate.animtime)
		{
			dfdt = 0;
		}
		else
		{
			dfdt = (m_clTime - m_pCurrentEntity->curstate.animtime) * m_pCurrentEntity->curstate.framerate * pseqdesc->fps;
		}
	}
	else
	{
		dfdt = 0;
	}

	if (pseqdesc->numframes <= 1)
	{
		f = 0.0;
	}
	else
	{
		f = (m_pCurrentEntity->curstate.frame * (pseqdesc->numframes - 1)) / 256.0;
	}

	f += dfdt;

	if (pseqdesc->flags & STUDIO_LOOPING)
	{
		if (pseqdesc->numframes > 1)
		{
			f -= (int)(f / (pseqdesc->numframes - 1)) * (pseqdesc->numframes - 1);
		}
		if (f < 0)
		{
			f += (pseqdesc->numframes - 1);
		}
	}
	else
	{
		if (f >= pseqdesc->numframes - 1.001)
		{
			f = pseqdesc->numframes - 1.001;
		}
		if (f < 0.0)
		{
			f = 0.0;
		}
	}
	return f;
}

/*
====================
StudioSetupBones

====================
*/
void CStudioModelRenderer::StudioSetupBones()
{
	int i, j;
	double f;

	mstudiobone_t* pbones;
	mstudioseqdesc_t* pseqdesc;
	mstudioanim_t* panim;

	static float pos[MAXSTUDIOBONES][3];
	static vec4_t q[MAXSTUDIOBONES];
	float bonematrix[3][4];

	static float pos2[MAXSTUDIOBONES][3];
	static vec4_t q2[MAXSTUDIOBONES];
	static float pos3[MAXSTUDIOBONES][3];
	static vec4_t q3[MAXSTUDIOBONES];
	static float pos4[MAXSTUDIOBONES][3];
	static vec4_t q4[MAXSTUDIOBONES];

	if (m_pCurrentEntity->curstate.sequence >= m_pStudioHeader->numseq)
	{
		m_pCurrentEntity->curstate.sequence = 0;
	}

	pseqdesc = (mstudioseqdesc_t*)((byte*)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->curstate.sequence;

	f = StudioEstimateFrame(pseqdesc);

	if (m_pCurrentEntity->latched.prevframe > f)
	{
		//Con_DPrintf( "%f %f\n", m_pCurrentEntity->prevframe, f );
	}

	panim = StudioGetAnim(m_pRenderModel, pseqdesc);
	StudioCalcRotations(pos, q, pseqdesc, panim, f);

	if (pseqdesc->numblends > 1)
	{
		float s;
		float dadt;

		panim += m_pStudioHeader->numbones;
		StudioCalcRotations(pos2, q2, pseqdesc, panim, f);

		dadt = StudioEstimateInterpolant();
		s = (m_pCurrentEntity->curstate.blending[0] * dadt + m_pCurrentEntity->latched.prevblending[0] * (1.0 - dadt)) / 255.0;

		StudioSlerpBones(q, pos, q2, pos2, s);

		if (pseqdesc->numblends == 4)
		{
			panim += m_pStudioHeader->numbones;
			StudioCalcRotations(pos3, q3, pseqdesc, panim, f);

			panim += m_pStudioHeader->numbones;
			StudioCalcRotations(pos4, q4, pseqdesc, panim, f);

			s = (m_pCurrentEntity->curstate.blending[0] * dadt + m_pCurrentEntity->latched.prevblending[0] * (1.0 - dadt)) / 255.0;
			StudioSlerpBones(q3, pos3, q4, pos4, s);

			s = (m_pCurrentEntity->curstate.blending[1] * dadt + m_pCurrentEntity->latched.prevblending[1] * (1.0 - dadt)) / 255.0;
			StudioSlerpBones(q, pos, q3, pos3, s);
		}
	}

	if (m_fDoInterp && m_pCurrentEntity->latched.sequencetime &&
		(m_pCurrentEntity->latched.sequencetime + 0.2 > m_clTime) &&
		(m_pCurrentEntity->latched.prevsequence < m_pStudioHeader->numseq))
	{
		// blend from last sequence
		static float pos1b[MAXSTUDIOBONES][3];
		static vec4_t q1b[MAXSTUDIOBONES];
		float s;

		pseqdesc = (mstudioseqdesc_t*)((byte*)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->latched.prevsequence;
		panim = StudioGetAnim(m_pRenderModel, pseqdesc);
		// clip prevframe
		StudioCalcRotations(pos1b, q1b, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);

		if (pseqdesc->numblends > 1)
		{
			panim += m_pStudioHeader->numbones;
			StudioCalcRotations(pos2, q2, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);

			s = (m_pCurrentEntity->latched.prevseqblending[0]) / 255.0;
			StudioSlerpBones(q1b, pos1b, q2, pos2, s);

			if (pseqdesc->numblends == 4)
			{
				panim += m_pStudioHeader->numbones;
				StudioCalcRotations(pos3, q3, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);

				panim += m_pStudioHeader->numbones;
				StudioCalcRotations(pos4, q4, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);

				s = (m_pCurrentEntity->latched.prevseqblending[0]) / 255.0;
				StudioSlerpBones(q3, pos3, q4, pos4, s);

				s = (m_pCurrentEntity->latched.prevseqblending[1]) / 255.0;
				StudioSlerpBones(q1b, pos1b, q3, pos3, s);
			}
		}

		s = 1.0 - (m_clTime - m_pCurrentEntity->latched.sequencetime) / 0.2;
		StudioSlerpBones(q, pos, q1b, pos1b, s);
	}
	else
	{
		//Con_DPrintf("prevframe = %4.2f\n", f);
		m_pCurrentEntity->latched.prevframe = f;
	}

	pbones = (mstudiobone_t*)((byte*)m_pStudioHeader + m_pStudioHeader->boneindex);

	// calc gait animation
	if (m_pPlayerInfo && m_pPlayerInfo->gaitsequence != 0)
	{
		if (m_pPlayerInfo->gaitsequence >= m_pStudioHeader->numseq)
		{
			m_pPlayerInfo->gaitsequence = 0;
		}

		pseqdesc = (mstudioseqdesc_t*)((byte*)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pPlayerInfo->gaitsequence;

		panim = StudioGetAnim(m_pRenderModel, pseqdesc);
		StudioCalcRotations(pos2, q2, pseqdesc, panim, m_pPlayerInfo->gaitframe);

		for (i = 0; i < m_pStudioHeader->numbones; i++)
		{
			for (j = 0; j < LEGS_BONES_COUNT; j++)
			{
				if (!strcmp(pbones[i].name, legs_bones[j]))
					break;
			}

			if (j == LEGS_BONES_COUNT)
				continue;	// not used for legs

			memcpy(pos[i], pos2[i], sizeof(pos[i]));
			memcpy(q[i], q2[i], sizeof(q[i]));
		}
	}

	for (i = 0; i < m_pStudioHeader->numbones; i++)
	{
		QuaternionMatrix(q[i], bonematrix);

		bonematrix[0][3] = pos[i][0];
		bonematrix[1][3] = pos[i][1];
		bonematrix[2][3] = pos[i][2];

		if (pbones[i].parent == -1)
		{
			if (IEngineStudio.IsHardware())
			{
				if (cl_righthand->value > 0.0f && gEngfuncs.GetViewModel() == m_pCurrentEntity)
				{
					bonematrix[1][0] = -bonematrix[1][0];
					bonematrix[1][1] = -bonematrix[1][1];
					bonematrix[1][2] = -bonematrix[1][2];
					bonematrix[1][3] = -bonematrix[1][3];
				}

				ConcatTransforms((*m_protationmatrix), bonematrix, (*m_pbonetransform)[i]);

				// MatrixCopy should be faster...
				//ConcatTransforms( (*m_protationmatrix), bonematrix, (*m_plighttransform)[i] );
				MatrixCopy((*m_pbonetransform)[i], (*m_plighttransform)[i]);
			}
			else
			{
				ConcatTransforms((*m_paliastransform), bonematrix, (*m_pbonetransform)[i]);
				ConcatTransforms((*m_protationmatrix), bonematrix, (*m_plighttransform)[i]);
			}

			// Apply client-side effects to the transformation matrix
			StudioFxTransform(m_pCurrentEntity, (*m_pbonetransform)[i]);
		}
		else
		{
			ConcatTransforms((*m_pbonetransform)[pbones[i].parent], bonematrix, (*m_pbonetransform)[i]);
			ConcatTransforms((*m_plighttransform)[pbones[i].parent], bonematrix, (*m_plighttransform)[i]);
		}
	}
}

/*
====================
StudioSaveBones

====================
*/
void CStudioModelRenderer::StudioSaveBones()
{
	int i;

	mstudiobone_t* pbones;
	pbones = (mstudiobone_t*)((byte*)m_pStudioHeader + m_pStudioHeader->boneindex);

	m_nCachedBones = m_pStudioHeader->numbones;

	for (i = 0; i < m_pStudioHeader->numbones; i++)
	{
		strcpy(m_nCachedBoneNames[i], pbones[i].name);
		MatrixCopy((*m_pbonetransform)[i], m_rgCachedBoneTransform[i]);
		MatrixCopy((*m_plighttransform)[i], m_rgCachedLightTransform[i]);
	}
}

/*
====================
StudioMergeBones

====================
*/
void CStudioModelRenderer::StudioMergeBones(model_t* m_pSubModel)
{
	int i, j;
	double f;

	mstudiobone_t* pbones;
	mstudioseqdesc_t* pseqdesc;
	mstudioanim_t* panim;

	static float pos[MAXSTUDIOBONES][3];
	float bonematrix[3][4];
	static vec4_t q[MAXSTUDIOBONES];

	if (m_pCurrentEntity->curstate.sequence >= m_pStudioHeader->numseq)
	{
		m_pCurrentEntity->curstate.sequence = 0;
	}

	pseqdesc = (mstudioseqdesc_t*)((byte*)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->curstate.sequence;

	f = StudioEstimateFrame(pseqdesc);

	if (m_pCurrentEntity->latched.prevframe > f)
	{
		//Con_DPrintf( "%f %f\n", m_pCurrentEntity->prevframe, f );
	}

	panim = StudioGetAnim(m_pSubModel, pseqdesc);
	StudioCalcRotations(pos, q, pseqdesc, panim, f);

	pbones = (mstudiobone_t*)((byte*)m_pStudioHeader + m_pStudioHeader->boneindex);

	for (i = 0; i < m_pStudioHeader->numbones; i++)
	{
		for (j = 0; j < m_nCachedBones; j++)
		{
			if (stricmp(pbones[i].name, m_nCachedBoneNames[j]) == 0)
			{
				MatrixCopy(m_rgCachedBoneTransform[j], (*m_pbonetransform)[i]);
				MatrixCopy(m_rgCachedLightTransform[j], (*m_plighttransform)[i]);
				break;
			}
		}
		if (j >= m_nCachedBones)
		{
			QuaternionMatrix(q[i], bonematrix);

			bonematrix[0][3] = pos[i][0];
			bonematrix[1][3] = pos[i][1];
			bonematrix[2][3] = pos[i][2];

			if (pbones[i].parent == -1)
			{
				if (IEngineStudio.IsHardware())
				{
					ConcatTransforms((*m_protationmatrix), bonematrix, (*m_pbonetransform)[i]);

					// MatrixCopy should be faster...
					//ConcatTransforms( (*m_protationmatrix), bonematrix, (*m_plighttransform)[i] );
					MatrixCopy((*m_pbonetransform)[i], (*m_plighttransform)[i]);
				}
				else
				{
					ConcatTransforms((*m_paliastransform), bonematrix, (*m_pbonetransform)[i]);
					ConcatTransforms((*m_protationmatrix), bonematrix, (*m_plighttransform)[i]);
				}

				// Apply client-side effects to the transformation matrix
				StudioFxTransform(m_pCurrentEntity, (*m_pbonetransform)[i]);
			}
			else
			{
				ConcatTransforms((*m_pbonetransform)[pbones[i].parent], bonematrix, (*m_pbonetransform)[i]);
				ConcatTransforms((*m_plighttransform)[pbones[i].parent], bonematrix, (*m_plighttransform)[i]);
			}
		}
	}
}

/*
====================
StudioDrawModel

====================
*/
int CStudioModelRenderer::StudioDrawModel(int flags)
{
	alight_t lighting;
	Vector dir;

	m_pCurrentEntity = IEngineStudio.GetCurrentEntity();

#ifdef CLIENT_DLL
	if (g_bCrossbowScopeVisible && m_pCurrentEntity == gEngfuncs.GetViewModel() && m_pCurrentEntity->model && strcmp(m_pCurrentEntity->model->name, "models/v_crossbow.mdl") == 0)
	{
		DrawCrossbowScopeOverlay();
		return 0;
	}
#endif

	bool bChangedRightHand = false;
	int iRightHandValue;
	if (m_pCurrentEntity == gEngfuncs.GetViewModel() && (flags & (STUDIO_RENDER | STUDIO_EVENTS)) && ShouldMirrorCurrentViewModel())
	{
		bChangedRightHand = true;
		iRightHandValue = cl_righthand->value;
		cl_righthand->value = !cl_righthand->value;
	}

	IEngineStudio.GetTimes(&m_nFrameCount, &m_clTime, &m_clOldTime);
	IEngineStudio.GetViewInfo(m_vRenderOrigin, m_vUp, m_vRight, m_vNormal);
	IEngineStudio.GetAliasScale(&m_fSoftwareXScale, &m_fSoftwareYScale);

	if (m_nCachedFrameCount != m_nFrameCount)
	{
		b_PlayerMarkerParsed = false;
		m_nCachedFrameCount = m_nFrameCount;
	}

	if (m_pCurrentEntity->curstate.renderfx == kRenderFxClampMinScale && strcmp(m_pCurrentEntity->model->name, "models/player.mdl") == 0)
	{
		if (CanRenderReflections() && !b_PlayerMarkerParsed)
		{
			cl_entity_t* player = gEngfuncs.GetLocalPlayer();
			entity_state_t* shinyplr = IEngineStudio.GetPlayerState(0);

			int save_interp = m_fDoInterp;
			m_fDoInterp = 0;

			// draw as though it were a player
			flags |= 2048;

			m_pCurrentEntity = player;

			StudioDrawPlayer(flags, shinyplr);

			b_PlayerMarkerParsed = true;
			m_fDoInterp = save_interp;
		}
		return 1;
	}

	if (m_pCurrentEntity->curstate.renderfx == kRenderFxDeadPlayer)
	{
		entity_state_t deadplayer;

		int result;
		int save_interp;

		if (m_pCurrentEntity->curstate.renderamt <= 0 || m_pCurrentEntity->curstate.renderamt > gEngfuncs.GetMaxClients())
			return 0;

		// get copy of player
		deadplayer = *(IEngineStudio.GetPlayerState(m_pCurrentEntity->curstate.renderamt - 1)); //cl.frames[cl.parsecount & CL_UPDATE_MASK].playerstate[m_pCurrentEntity->curstate.renderamt - 1];

		// clear weapon, movement state
		deadplayer.number = m_pCurrentEntity->curstate.renderamt;
		deadplayer.weaponmodel = 0;
		deadplayer.gaitsequence = 0;

		deadplayer.movetype = MOVETYPE_NONE;
		VectorCopy(m_pCurrentEntity->curstate.angles, deadplayer.angles);
		VectorCopy(m_pCurrentEntity->curstate.origin, deadplayer.origin);

		save_interp = m_fDoInterp;
		m_fDoInterp = 0;

		// draw as though it were a player
		result = StudioDrawPlayer(flags, &deadplayer);

		m_fDoInterp = save_interp;
		return result;
	}

	m_pRenderModel = m_pCurrentEntity->model;
	m_pStudioHeader = (studiohdr_t*)IEngineStudio.Mod_Extradata(m_pRenderModel);
	IEngineStudio.StudioSetHeader(m_pStudioHeader);
	IEngineStudio.SetRenderModel(m_pRenderModel);

	StudioSetUpTransform(0);

	if (flags & STUDIO_RENDER)
	{
		// see if the bounding box lets us trivially reject, also sets
		if (!IEngineStudio.StudioCheckBBox())
		{
			if (!gHUD.HasActiveFakeMirrors())
			{
				return 0;
			}
			else
			{
				Vector delta;
				float dist;
				VectorSubtract(gHUD.fakeMirrors[mirror_id].origin, m_pCurrentEntity->origin, delta);
				dist = Length(delta);
				if (gHUD.fakeMirrors[mirror_id].radius < dist)
					return 0;
			}
		}

		(*m_pModelsDrawn)++;
		(*m_pStudioModelCount)++; // render data cache cookie

		if (m_pStudioHeader->numbodyparts == 0)
			return 1;
	}

	if (m_pCurrentEntity->curstate.movetype == MOVETYPE_FOLLOW)
	{
		StudioMergeBones(m_pRenderModel);
	}
	else
	{
		StudioSetupBones();
	}
	StudioSaveBones();

	if (flags & STUDIO_EVENTS)
	{
		HandleStudioEvents();
	}

	if (flags & STUDIO_RENDER)
	{
		// get remap colors
		SetRemapColors();

		if ((SDHLT_IsTaggedEntity(m_pCurrentEntity) && m_nTopColor == 0 && m_nBottomColor == 0) ||
			HasFullbrightSupportInEngine() || IEngineStudio.IsHardware() != 1 || !StudioGetFullbright(m_pRenderModel))
		{
			lighting.plightvec = dir;
			SetupLighting(lighting);

			StudioRenderModel();
		}
		else
		{
			StudioRenderEntity(false);
			StudioRenderEntity(true);
		}
	}

	if (CanRenderReflections() && !(m_pCurrentEntity->curstate.effects & EF_NOREFLECTION) && gHUD.HasActiveFakeMirrors() && (gEngfuncs.GetViewModel() != m_pCurrentEntity))
	{
		bool shouldSetupTransform = false;

		for (size_t ic = 0; ic < gHUD.fakeMirrors.size(); ic++)
		{
			if (!gHUD.fakeMirrors[ic].enabled)
			{
				continue;
			}

			Vector delta;
			float dist;
			VectorSubtract(gHUD.fakeMirrors[ic].origin, m_pCurrentEntity->origin, delta);
			dist = Length(delta);

			if (gHUD.fakeMirrors[ic].radius < dist)
			{
				continue;
			}

			if (shouldSetupTransform) // no need to do it if there's only one mirror
				StudioSetUpTransform(0);
			MirrorRotationMatrix(gHUD.fakeMirrors[ic]);
			shouldSetupTransform = true;
			mirror_id = ic;

			gEngfuncs.pTriAPI->CullFace(TRI_NONE);
			m_reinforceNoneCulling = true;

			if (flags & STUDIO_RENDER)
			{
				// see if the bounding box lets us trivially reject, also sets
				if (!IEngineStudio.StudioCheckBBox()) //no need disabled frustrum cull for "mirroring" models. G-Cont
					return 0;

				(*m_pModelsDrawn)++;
				(*m_pStudioModelCount)++; // render data cache cookie

				if (m_pStudioHeader->numbodyparts == 0)
					return 1;
			}

			if (m_pCurrentEntity->curstate.movetype == MOVETYPE_FOLLOW)
			{
				StudioMergeBones(m_pRenderModel);
			}
			else
			{
				StudioSetupBones();
			}
			StudioSaveBones();

			if (flags & STUDIO_EVENTS)
			{
				HandleStudioEvents();
			}

			if (flags & STUDIO_RENDER)
			{
				lighting.plightvec = dir;
				SetupLighting(lighting);

				// get remap colors
				SetRemapColors();

				StudioRenderModel();
			}

			gEngfuncs.pTriAPI->CullFace(TRI_FRONT);
			m_reinforceNoneCulling = false;
		}
	}

	if (bChangedRightHand)
	{
		cl_righthand->value = iRightHandValue;
	}

	return 1;
}

/*
====================
StudioEstimateGait

====================
*/
void CStudioModelRenderer::StudioEstimateGait(entity_state_t* pplayer)
{
	float dt;
	Vector est_velocity;

	dt = (m_clTime - m_clOldTime);
	if (dt < 0.0f)
		dt = 0.0f;
	else if (dt > 1.0f)
		dt = 1.0f;

	if (dt == 0 || m_pPlayerInfo->renderframe == m_nFrameCount)
	{
		m_flGaitMovement = 0;
		return;
	}

	// VectorAdd( pplayer->velocity, pplayer->prediction_error, est_velocity );
	if (m_fGaitEstimation)
	{
		VectorSubtract(m_pCurrentEntity->origin, m_pPlayerInfo->prevgaitorigin, est_velocity);
		VectorCopy(m_pCurrentEntity->origin, m_pPlayerInfo->prevgaitorigin);
		m_flGaitMovement = Length(est_velocity);
		if (dt <= 0 || m_flGaitMovement / dt < 5)
		{
			m_flGaitMovement = 0;
			est_velocity[0] = 0;
			est_velocity[1] = 0;
		}
	}
	else
	{
		VectorCopy(pplayer->velocity, est_velocity);
		m_flGaitMovement = Length(est_velocity) * dt;
	}

	if (est_velocity[1] == 0 && est_velocity[0] == 0)
	{
		float flYawDiff = m_pCurrentEntity->angles[YAW] - m_pPlayerInfo->gaityaw;
		flYawDiff = flYawDiff - (int)(flYawDiff / 360.0f) * 360.0f;
		if (flYawDiff > 180.0f)
			flYawDiff -= 360.0f;
		if (flYawDiff < -180.0f)
			flYawDiff += 360.0f;

		if (dt < 0.25f)
			flYawDiff *= dt * 4.0f;
		else
			flYawDiff *= dt;

		m_pPlayerInfo->gaityaw += flYawDiff;
		m_pPlayerInfo->gaityaw = m_pPlayerInfo->gaityaw - (int)(m_pPlayerInfo->gaityaw / 360.0f) * 360.0f;

		m_flGaitMovement = 0;
	}
	else
	{
		m_pPlayerInfo->gaityaw = (atan2(est_velocity[1], est_velocity[0]) * 180.0f / M_PI_F);
		if (m_pPlayerInfo->gaityaw > 180.0f)
			m_pPlayerInfo->gaityaw = 180.0f;
		if (m_pPlayerInfo->gaityaw < -180.0f)
			m_pPlayerInfo->gaityaw = -180.0f;
	}
}

/*
====================
StudioProcessGait

====================
*/
void CStudioModelRenderer::StudioProcessGait(entity_state_t* pplayer)
{
	mstudioseqdesc_t* pseqdesc;
	float dt;
	int iBlend;
	float flYaw;	 // view direction relative to movement

	if (m_pCurrentEntity->curstate.sequence >= m_pStudioHeader->numseq)
	{
		m_pCurrentEntity->curstate.sequence = 0;
	}

	pseqdesc = (mstudioseqdesc_t*)((byte*)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->curstate.sequence;

	StudioPlayerBlend(pseqdesc, &iBlend, &m_pCurrentEntity->angles[PITCH]);

	m_pCurrentEntity->latched.prevangles[PITCH] = m_pCurrentEntity->angles[PITCH];
	m_pCurrentEntity->curstate.blending[0] = iBlend;
	m_pCurrentEntity->latched.prevblending[0] = m_pCurrentEntity->curstate.blending[0];
	m_pCurrentEntity->latched.prevseqblending[0] = m_pCurrentEntity->curstate.blending[0];

	// Con_DPrintf( "%f %d\n", m_pCurrentEntity->angles[PITCH], m_pCurrentEntity->blending[0] );

	dt = (m_clTime - m_clOldTime);
	if (dt < 0.0f)
		dt = 0.0f;
	else if (dt > 1.0f)
		dt = 1.0f;

	StudioEstimateGait(pplayer);

	// Con_DPrintf( "%f %f\n", m_pCurrentEntity->angles[YAW], m_pPlayerInfo->gaityaw );

	// calc side to side turning
	flYaw = m_pCurrentEntity->angles[YAW] - m_pPlayerInfo->gaityaw;
	flYaw = flYaw - (int)(flYaw / 360.0f) * 360.0f;
	if (flYaw < -180.0f)
		flYaw = flYaw + 360.0f;
	if (flYaw > 180.0f)
		flYaw = flYaw - 360.0f;

	if (flYaw > 120.0f)
	{
		m_pPlayerInfo->gaityaw = m_pPlayerInfo->gaityaw - 180.0f;
		m_flGaitMovement = -m_flGaitMovement;
		flYaw = flYaw - 180.0f;
	}
	else if (flYaw < -120.0f)
	{
		m_pPlayerInfo->gaityaw = m_pPlayerInfo->gaityaw + 180.0f;
		m_flGaitMovement = -m_flGaitMovement;
		flYaw = flYaw + 180.0f;
	}

	// adjust torso
	m_pCurrentEntity->curstate.controller[0] = ((flYaw / 4.0f) + 30.0f) / (60.0f / 255.0f);
	m_pCurrentEntity->curstate.controller[1] = ((flYaw / 4.0f) + 30.0f) / (60.0f / 255.0f);
	m_pCurrentEntity->curstate.controller[2] = ((flYaw / 4.0f) + 30.0f) / (60.0f / 255.0f);
	m_pCurrentEntity->curstate.controller[3] = ((flYaw / 4.0f) + 30.0f) / (60.0f / 255.0f);
	m_pCurrentEntity->latched.prevcontroller[0] = m_pCurrentEntity->curstate.controller[0];
	m_pCurrentEntity->latched.prevcontroller[1] = m_pCurrentEntity->curstate.controller[1];
	m_pCurrentEntity->latched.prevcontroller[2] = m_pCurrentEntity->curstate.controller[2];
	m_pCurrentEntity->latched.prevcontroller[3] = m_pCurrentEntity->curstate.controller[3];

	m_pCurrentEntity->angles[YAW] = m_pPlayerInfo->gaityaw;
	if (m_pCurrentEntity->angles[YAW] < -0.0f)
		m_pCurrentEntity->angles[YAW] += 360.0f;
	m_pCurrentEntity->latched.prevangles[YAW] = m_pCurrentEntity->angles[YAW];

	if (pplayer->gaitsequence >= m_pStudioHeader->numseq)
	{
		pplayer->gaitsequence = 0;
	}

	pseqdesc = (mstudioseqdesc_t*)((byte*)m_pStudioHeader + m_pStudioHeader->seqindex) + pplayer->gaitsequence;

	// calc gait frame
	if (pseqdesc->linearmovement[0] > 0)
	{
		m_pPlayerInfo->gaitframe += (m_flGaitMovement / pseqdesc->linearmovement[0]) * pseqdesc->numframes;
	}
	else
	{
		m_pPlayerInfo->gaitframe += pseqdesc->fps * dt;
	}

	// do modulo
	m_pPlayerInfo->gaitframe = m_pPlayerInfo->gaitframe - (int)(m_pPlayerInfo->gaitframe / pseqdesc->numframes) * pseqdesc->numframes;
	if (m_pPlayerInfo->gaitframe < 0)
		m_pPlayerInfo->gaitframe += pseqdesc->numframes;
}

/*
====================
StudioDrawPlayer

====================
*/
int CStudioModelRenderer::StudioDrawPlayer(int flags, entity_state_t* pplayer)
{
	alight_t lighting;
	Vector dir;

	if (!(flags & 2048))
	{
		m_pCurrentEntity = IEngineStudio.GetCurrentEntity();
	}

	IEngineStudio.GetTimes(&m_nFrameCount, &m_clTime, &m_clOldTime);
	IEngineStudio.GetViewInfo(m_vRenderOrigin, m_vUp, m_vRight, m_vNormal);
	IEngineStudio.GetAliasScale(&m_fSoftwareXScale, &m_fSoftwareYScale);

	// Con_DPrintf( "DrawPlayer %d\n", m_pCurrentEntity->blending[0] );

	// Con_DPrintf( "DrawPlayer %d %d (%d)\n", m_nFrameCount, pplayer->player_index, m_pCurrentEntity->curstate.sequence );

	// Con_DPrintf("Player %.2f %.2f %.2f\n", pplayer->velocity[0], pplayer->velocity[1], pplayer->velocity[2] );

	m_nPlayerIndex = pplayer->number - 1;

	if (m_nPlayerIndex < 0 || m_nPlayerIndex >= gEngfuncs.GetMaxClients())
		return 0;

	m_pRenderModel = IEngineStudio.SetupPlayerModel(m_nPlayerIndex);
	if (m_pRenderModel == NULL)
		return 0;

	m_pStudioHeader = (studiohdr_t*)IEngineStudio.Mod_Extradata(m_pRenderModel);
	IEngineStudio.StudioSetHeader(m_pStudioHeader);
	IEngineStudio.SetRenderModel(m_pRenderModel);

	if (CanRenderReflections() && gHUD.HasActiveFakeMirrors())
	{
		m_reinforceNoneCulling = true;

		for (size_t ic = 0; ic < gHUD.fakeMirrors.size(); ic++)
		{
			m_pStudioHeader = (studiohdr_t*)IEngineStudio.Mod_Extradata(m_pRenderModel);
			IEngineStudio.StudioSetHeader(m_pStudioHeader);
			IEngineStudio.SetRenderModel(m_pRenderModel);

			if (!gHUD.fakeMirrors[ic].enabled)
			{
				continue;
			}

			Vector delta;
			float dist;
			VectorSubtract(gHUD.fakeMirrors[ic].origin, m_pCurrentEntity->origin, delta);
			dist = Length(delta);

			if (gHUD.fakeMirrors[ic].radius < dist)
			{
				continue;
			}

			mirror_id = ic;

			gEngfuncs.pTriAPI->CullFace(TRI_NONE);

			HandleGaitsequence(pplayer, &gHUD.fakeMirrors[mirror_id]);

			if (flags & STUDIO_RENDER)
			{
				// see if the bounding box lets us trivially reject, also sets
				if (!IEngineStudio.StudioCheckBBox())
					return 0;

				(*m_pModelsDrawn)++;
				(*m_pStudioModelCount)++; // render data cache cookie

				if (m_pStudioHeader->numbodyparts == 0)
					return 1;
			}

			m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);
			StudioSetupBones();
			StudioSaveBones();
			m_pPlayerInfo->renderframe = m_nFrameCount;

			m_pPlayerInfo = NULL;

			if (flags & STUDIO_EVENTS)
			{
				HandleStudioEvents();
			}

			if (flags & STUDIO_RENDER)
			{
				HandlePlayerModel(pplayer, lighting, dir);
			}
		} //end for

		m_reinforceNoneCulling = false;
		gEngfuncs.pTriAPI->CullFace(TRI_FRONT);
	}

	if (flags & 2048)
		return 1;

	m_pStudioHeader = (studiohdr_t*)IEngineStudio.Mod_Extradata(m_pRenderModel);
	IEngineStudio.StudioSetHeader(m_pStudioHeader);
	IEngineStudio.SetRenderModel(m_pRenderModel);

	HandleGaitsequence(pplayer);

	if (flags & STUDIO_RENDER)
	{
		// see if the bounding box lets us trivially reject, also sets
		if (!IEngineStudio.StudioCheckBBox())
			return 0;

		(*m_pModelsDrawn)++;
		(*m_pStudioModelCount)++; // render data cache cookie

		if (m_pStudioHeader->numbodyparts == 0)
			return 1;
	}

	m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);
	StudioSetupBones();
	StudioSaveBones();
	m_pPlayerInfo->renderframe = m_nFrameCount;

	m_pPlayerInfo = NULL;

	if (flags & STUDIO_EVENTS)
	{
		HandleStudioEvents();
	}

	if (flags & STUDIO_RENDER)
	{
		HandlePlayerModel(pplayer, lighting, dir);
	}

	return 1;
}

/*
====================
StudioCalcAttachments

====================
*/
void CStudioModelRenderer::StudioCalcAttachments()
{
	int i;
	mstudioattachment_t* pattachment;

	if (m_pStudioHeader->numattachments > 4)
	{
		gEngfuncs.Con_DPrintf("Too many attachments on %s\n", m_pCurrentEntity->model->name);
		exit(-1);
	}

	// calculate attachment points
	pattachment = (mstudioattachment_t*)((byte*)m_pStudioHeader + m_pStudioHeader->attachmentindex);
	for (i = 0; i < m_pStudioHeader->numattachments; i++)
	{
		VectorTransform(pattachment[i].org, (*m_plighttransform)[pattachment[i].bone], m_pCurrentEntity->attachment[i]);
	}
}

/*
====================
StudioRenderModel

====================
*/
void CStudioModelRenderer::StudioRenderModel()
{
	IEngineStudio.SetChromeOrigin();
	IEngineStudio.SetForceFaceFlags(0);

	if (m_pCurrentEntity->curstate.renderfx == kRenderFxGlowShell)
	{
		m_pCurrentEntity->curstate.renderfx = kRenderFxNone;
		StudioRenderFinal();

		if (!IEngineStudio.IsHardware())
		{
			gEngfuncs.pTriAPI->RenderMode(kRenderTransAdd);
		}

		IEngineStudio.SetForceFaceFlags(STUDIO_NF_CHROME);

		gEngfuncs.pTriAPI->SpriteTexture(m_pChromeSprite, 0);
		m_pCurrentEntity->curstate.renderfx = kRenderFxGlowShell;

		StudioRenderFinal();
		if (!IEngineStudio.IsHardware())
		{
			gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
		}
	}
	else
	{
		StudioRenderFinal();
	}
}

/*
====================
StudioRenderFinal_Software

====================
*/
void CStudioModelRenderer::StudioRenderFinal_Software()
{
	int i;

	// Note, rendermode set here has effect in SW
	IEngineStudio.SetupRenderer(0);

	if (m_pCvarDrawEntities->value == 2)
	{
		IEngineStudio.StudioDrawBones();
	}
	else if (m_pCvarDrawEntities->value == 3)
	{
		IEngineStudio.StudioDrawHulls();
	}
	else
	{
		for (i = 0; i < m_pStudioHeader->numbodyparts; i++)
		{
			IEngineStudio.StudioSetupModel(i, (void**)&m_pBodyPart, (void**)&m_pSubModel);
			IEngineStudio.StudioDrawPoints();
		}
	}

	if (m_pCvarDrawEntities->value == 4)
	{
		gEngfuncs.pTriAPI->RenderMode(kRenderTransAdd);
		IEngineStudio.StudioDrawHulls();
		gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
	}

	if (m_pCvarDrawEntities->value == 5)
	{
		IEngineStudio.StudioDrawAbsBBox();
	}

	IEngineStudio.RestoreRenderer();
}

/*
====================
StudioRenderFinal_Hardware

====================
*/
bool CStudioModelRenderer::StudioApplyBSPXBakedTextures(std::vector<int>& originalIndices)
{
#if OPENGL_AVAILABLE
	if (!m_pCurrentEntity || !SDHLT_IsTaggedEntity(m_pCurrentEntity) || !m_pStudioHeader ||
		!m_pRenderModel || !m_pRenderModel->cache.data || m_nTopColor || m_nBottomColor)
		return false;

	const int id = (int)((unsigned int)m_pCurrentEntity->curstate.iuser1 & 0xFFFFu);
	if (g_SDHLTModelLightmapV4Records.find(id) == g_SDHLTModelLightmapV4Records.end() &&
		g_SDHLTModelLightmapV3Records.find(id) == g_SDHLTModelLightmapV3Records.end() &&
		g_SDHLTModelLightmapV2Records.find(id) == g_SDHLTModelLightmapV2Records.end())
	{
		SDHLT_LoadModelLightmapRecords(m_nFrameCount);
	}

	const bool hasV4 = g_SDHLTModelLightmapV4Records.find(id) != g_SDHLTModelLightmapV4Records.end();
	const bool hasV3 = g_SDHLTModelLightmapV3Records.find(id) != g_SDHLTModelLightmapV3Records.end();
	if (hasV4 || hasV3)
	{
		if (!SDHLT_CreateStyleBakedTextures(id, (studiohdr_t*)m_pStudioHeader, m_nFrameCount))
			return false;
	}
	else
	{
		if (g_SDHLTModelLightmapV2Records.find(id) == g_SDHLTModelLightmapV2Records.end() ||
			!SDHLT_CreateBakedTextures(id, (studiohdr_t*)m_pStudioHeader))
			return false;
	}

	studiohdr_t* hdr = (studiohdr_t*)m_pStudioHeader;
	unsigned char* modelData = (unsigned char*)m_pRenderModel->cache.data;
	mstudiotexture_t* tex = (mstudiotexture_t*)(modelData + hdr->textureindex);
	originalIndices.assign((size_t)hdr->numtextures * 3u, 0);
	bool changed = false;

	for (int i = 0; i < hdr->numtextures; ++i)
	{
		const size_t stateIndex = (size_t)i * 3u;
		originalIndices[stateIndex + 0] = tex[i].index;
		originalIndices[stateIndex + 1] = tex[i].width;
		originalIndices[stateIndex + 2] = tex[i].height;
		std::map<int, int>::const_iterator baked = g_SDHLTBakedTextureIndices[id].find(i);
		if (baked == g_SDHLTBakedTextureIndices[id].end())
			continue;

		tex[i].index = baked->second;
		if (hasV4)
		{
			std::map<int, SDHLTModelLightmapV3Record>::const_iterator record =
				g_SDHLTModelLightmapV4Records[id].find(i);
			if (record != g_SDHLTModelLightmapV4Records[id].end())
			{
				tex[i].width = (int)record->second.textureWidth;
				tex[i].height = (int)record->second.textureHeight;
			}
		}
		changed = true;
	}

	// Patch only the MDL command-vertex S/T pairs belonging to atlas materials.
	// Each byte offset is restored after StudioDrawPoints(), retaining the
	// engine's normal studio geometry submission and its single draw pass.
	if (hasV4)
	{
		std::map<int, SDHLTModelLightmapV3Record>& records = g_SDHLTModelLightmapV4Records[id];
		for (std::map<int, SDHLTModelLightmapV3Record>::const_iterator record = records.begin();
			record != records.end(); ++record)
		{
			const int textureIndex = record->first;
			if (g_SDHLTBakedTextureIndices[id].find(textureIndex) == g_SDHLTBakedTextureIndices[id].end())
				continue;
			for (size_t uvIndex = 0; uvIndex < record->second.uvMap.size(); ++uvIndex)
			{
				const SDHLTModelLightmapV3UVEntry& uv = record->second.uvMap[uvIndex];
				if (uv.offset == 0 || uv.offset > (unsigned int)hdr->length ||
					4u > (unsigned int)hdr->length - uv.offset)
					continue;
				unsigned int oldPacked = 0;
				memcpy(&oldPacked, modelData + uv.offset, sizeof(oldPacked));
				originalIndices.push_back((int)uv.offset);
				originalIndices.push_back((int)oldPacked);
				unsigned short packedUV[2];
				packedUV[0] = uv.u;
				packedUV[1] = uv.v;
				memcpy(modelData + uv.offset, packedUV, sizeof(packedUV));
				changed = true;
			}
		}
	}

	if (changed && g_SDHLTLoggedOverlays.insert(id).second)
		gEngfuncs.Con_Printf("SDHLT lightmaps: using SDML v4 atlas/albedo textures and independent UVs for instance %d (single geometry pass)\n", id);
	return changed;
#else
	return false;
#endif
}

void CStudioModelRenderer::StudioRestoreBSPXBakedTextures(const std::vector<int>& originalIndices)
{
#if OPENGL_AVAILABLE
	if (!m_pRenderModel || !m_pRenderModel->cache.data || !m_pStudioHeader)
		return;
	studiohdr_t* hdr = (studiohdr_t*)m_pStudioHeader;
	const size_t textureStateCount = (size_t)hdr->numtextures * 3u;
	if (originalIndices.size() < textureStateCount)
		return;

	unsigned char* modelData = (unsigned char*)m_pRenderModel->cache.data;
	mstudiotexture_t* tex = (mstudiotexture_t*)(modelData + hdr->textureindex);
	for (int i = 0; i < hdr->numtextures; ++i)
	{
		const size_t stateIndex = (size_t)i * 3u;
		tex[i].index = originalIndices[stateIndex + 0];
		tex[i].width = originalIndices[stateIndex + 1];
		tex[i].height = originalIndices[stateIndex + 2];
	}

	// The remaining values are offset/value pairs storing the original four
	// bytes of each command-vertex S/T pair.
	for (size_t i = textureStateCount; i + 1u < originalIndices.size(); i += 2u)
	{
		const unsigned int offset = (unsigned int)originalIndices[i];
		const unsigned int packed = (unsigned int)originalIndices[i + 1u];
		if (offset == 0 || offset > (unsigned int)hdr->length ||
			4u > (unsigned int)hdr->length - offset)
			continue;
		memcpy(modelData + offset, &packed, sizeof(packed));
	}
#endif
}

void CStudioModelRenderer::StudioRenderLightmapOverlay(int bodyPart, int rendermode)
{
#if OPENGL_AVAILABLE
	if (!m_pCurrentEntity)
		return;

	const int entityIndex = m_pCurrentEntity->index;
	if (g_SDHLTLoggedEntities.insert(entityIndex).second)
	{
		const char* modelName = (m_pCurrentEntity->model && m_pCurrentEntity->model->name) ?
			m_pCurrentEntity->model->name : "<no model>";
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: entity %d model '%s' iuser1=0x%08x\n",
			entityIndex, modelName, (unsigned int)m_pCurrentEntity->curstate.iuser1);
	}

	if (!SDHLT_IsTaggedEntity(m_pCurrentEntity))
		return;

	// OpenGL entry points are resolved dynamically by the client SDK. Never
	// call the system GL import library directly from this renderer.
	if (!GL_glBlendFunc || !GL_glDepthFunc || !GL_glDepthMask ||
		!GL_glDisable || !GL_glEnable || !GL_glGetBooleanv ||
		!GL_glGetIntegerv || !GL_glGetTexEnviv || !GL_glIsEnabled ||
		!GL_glTexEnvi)
	{
		if (!g_SDHLTLoggedMissingGL)
		{
			g_SDHLTLoggedMissingGL = true;
			gEngfuncs.Con_Printf("SDHLT lightmaps: required OpenGL entry points are unavailable\n");
		}
		return;
	}

	if (!m_pStudioHeader || !m_pRenderModel || !m_pRenderModel->cache.data)
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: tagged entity %d has no studio header/cache\n", entityIndex);
		return;
	}

	const int forceFaceFlags = IEngineStudio.GetForceFaceFlags();
	if (rendermode != kRenderNormal || forceFaceFlags != 0 ||
		m_nTopColor != 0 || m_nBottomColor != 0)
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: entity %d skipped (render mode %d, force flags %d, remap %d/%d)\n",
			entityIndex, rendermode, forceFaceFlags, m_nTopColor, m_nBottomColor);
		return;
	}

	if (m_pStudioHeader->textureindex <= 0 || m_pStudioHeader->numtextures <= 0 ||
		m_pStudioHeader->numtextures > MAXSTUDIOSKINS)
		return;

	SDHLT_LoadModelLightmapRecords(m_nFrameCount);
	const int instanceId = (int)((unsigned int)m_pCurrentEntity->curstate.iuser1 & 0xFFFFu);
	if (g_SDHLTModelLightmapV4Records.find(instanceId) != g_SDHLTModelLightmapV4Records.end() ||
		g_SDHLTModelLightmapV3Records.find(instanceId) != g_SDHLTModelLightmapV3Records.end() ||
		g_SDHLTModelLightmapV2Records.find(instanceId) != g_SDHLTModelLightmapV2Records.end())
		return; // embedded atlas records are applied by the original studio geometry pass.
	gEngfuncs.Con_DPrintf("SDHLT lightmaps: tagged entity %d resolves to instance %d\n",
		entityIndex, instanceId);
	std::map<int, std::set<int> >::const_iterator records =
		g_SDHLTModelLightmapRecords.find(instanceId);
	if (records == g_SDHLTModelLightmapRecords.end() || records->second.empty())
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: no BSPX texture records for instance %d\n", instanceId);
		return;
	}

	SDHLTModelLightmapAsset* asset = SDHLT_GetModelLightmapAsset(instanceId, m_nFrameCount);
	if (!asset)
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: helper asset unavailable for instance %d\n", instanceId);
		return;
	}
	if (asset->textureCount != m_pStudioHeader->numtextures || asset->whiteTextureIndex <= 0)
	{
		gEngfuncs.Con_Printf("SDHLT lightmaps: texture count mismatch for instance %d (source %d, helper %d, white %d)\n",
			instanceId, m_pStudioHeader->numtextures, asset->textureCount, asset->whiteTextureIndex);
		return;
	}

	studiohdr_t* pHdr = (studiohdr_t*)m_pStudioHeader;
	mstudiotexture_t* pTexture =
		(mstudiotexture_t*)((byte*)m_pRenderModel->cache.data + pHdr->textureindex);

	std::vector<int> originalTextureIndices;
	std::vector<int> originalTextureFlags;
	originalTextureIndices.resize(pHdr->numtextures);
	originalTextureFlags.resize(pHdr->numtextures);
	bool hasLightmap = false;

	for (int i = 0; i < pHdr->numtextures; ++i)
	{
		originalTextureIndices[i] = pTexture[i].index;
		originalTextureFlags[i] = pTexture[i].flags;

		// Every unlit material uses the dedicated white helper texture. For a
		// mapped material use the matching helper slot, which the Xash model
		// loader has already registered in its own GL texture table.
		pTexture[i].index = asset->whiteTextureIndex;
		if (records->second.find(i) != records->second.end() &&
			i < (int)asset->textureIndices.size() && asset->textureIndices[i] > 0)
		{
			pTexture[i].index = asset->textureIndices[i];
			hasLightmap = true;
		}

		// Render this second pass as plain opaque geometry. Depth-equal makes
		// alpha holes and non-depth-writing translucent surfaces keep the
		// result from the original pass; the white helper texture is a no-op.
		pTexture[i].flags = originalTextureFlags[i] & 0x1000; // Xash3D STUDIO_NF_TWOSIDE
	}

	if (!hasLightmap)
	{
		gEngfuncs.Con_DPrintf("SDHLT lightmaps: instance %d has no usable helper texture indices\n", instanceId);
		for (int i = 0; i < pHdr->numtextures; ++i)
		{
			pTexture[i].index = originalTextureIndices[i];
			pTexture[i].flags = originalTextureFlags[i];
		}
		return;
	}

	GLboolean blendWasEnabled = GL_glIsEnabled(GL_BLEND);
	GLboolean oldDepthMask = GL_TRUE;
	GLint oldBlendSrc = GL_ONE;
	GLint oldBlendDst = GL_ZERO;
	GLint oldDepthFunc = GL_LEQUAL;
	GLint oldTextureEnv = GL_MODULATE;

	GL_glGetBooleanv(GL_DEPTH_WRITEMASK, &oldDepthMask);
	GL_glGetIntegerv(GL_BLEND_SRC, &oldBlendSrc);
	GL_glGetIntegerv(GL_BLEND_DST, &oldBlendDst);
	GL_glGetIntegerv(GL_DEPTH_FUNC, &oldDepthFunc);
	GL_glGetTexEnviv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, &oldTextureEnv);

	IEngineStudio.StudioSetupModel(bodyPart, (void**)&m_pBodyPart, (void**)&m_pSubModel);
	IEngineStudio.GL_SetRenderMode(rendermode);

	// The first pass is unlit albedo. This second pass multiplies it by the
	// independently loaded RGB lightmap. GL_REPLACE ignores studio vertex
	// colour, and GL_DST_COLOR/GL_ZERO computes framebuffer * lightmap.
	if (g_SDHLTLoggedOverlays.insert(instanceId).second)
		gEngfuncs.Con_Printf("SDHLT lightmaps: applying OpenGL lightmap overlay to instance %d\n", instanceId);
	GL_glEnable(GL_BLEND);
	GL_glBlendFunc(GL_DST_COLOR, GL_ZERO);
	GL_glDepthMask(GL_FALSE);
	GL_glDepthFunc(GL_EQUAL);
	GL_glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
	IEngineStudio.StudioDrawPoints();

	GL_glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, oldTextureEnv);
	GL_glDepthFunc(oldDepthFunc);
	GL_glDepthMask(oldDepthMask);
	GL_glBlendFunc(oldBlendSrc, oldBlendDst);
	if (!blendWasEnabled)
		GL_glDisable(GL_BLEND);

	for (int i = 0; i < pHdr->numtextures; ++i)
	{
		pTexture[i].index = originalTextureIndices[i];
		pTexture[i].flags = originalTextureFlags[i];
	}
#endif
}

void CStudioModelRenderer::StudioRenderFinal_Hardware()
{
	int i;
	int rendermode;

	rendermode = IEngineStudio.GetForceFaceFlags() ? kRenderTransAdd : m_pCurrentEntity->curstate.rendermode;
	IEngineStudio.SetupRenderer(rendermode);

	if (m_pCvarDrawEntities->value == 2)
	{
		IEngineStudio.StudioDrawBones();
	}
	else if (m_pCvarDrawEntities->value == 3)
	{
		IEngineStudio.StudioDrawHulls();
	}
	else
	{
		for (i = 0; i < m_pStudioHeader->numbodyparts; i++)
		{
			IEngineStudio.StudioSetupModel(i, (void**)&m_pBodyPart, (void**)&m_pSubModel);

			if (m_fDoInterp)
			{
				// interpolation messes up bounding boxes.
				m_pCurrentEntity->trivial_accept = 0;
			}

			IEngineStudio.GL_SetRenderMode(rendermode);
			std::vector<int> originalBakedTextureIndices;
			const bool usingEmbeddedBakedTexture = StudioApplyBSPXBakedTextures(originalBakedTextureIndices);
			IEngineStudio.StudioDrawPoints();
			if (usingEmbeddedBakedTexture)
				StudioRestoreBSPXBakedTextures(originalBakedTextureIndices);
			else
				StudioRenderLightmapOverlay(i, rendermode);
			IEngineStudio.GL_StudioDrawShadow();

			if (m_reinforceNoneCulling)
				gEngfuncs.pTriAPI->CullFace(TRI_NONE);
		}
	}

	if (m_pCvarDrawEntities->value == 4)
	{
		gEngfuncs.pTriAPI->RenderMode(kRenderTransAdd);
		IEngineStudio.StudioDrawHulls();
		gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
	}

	if (m_pCvarDrawEntities->value == 5)
	{
		IEngineStudio.StudioDrawAbsBBox();
	}

	IEngineStudio.RestoreRenderer();
}

/*
====================
StudioRenderFinal

====================
*/
void CStudioModelRenderer::StudioRenderFinal()
{
	if (IEngineStudio.IsHardware())
	{
		StudioRenderFinal_Hardware();
	}
	else
	{
		StudioRenderFinal_Software();
	}
}
/*
====================
StudioGetFullbright

returns true if model has a fullbright texture
also caches the name if it isnt cached yet
====================
*/
bool CStudioModelRenderer::StudioGetFullbright(model_s* pmodel)
{
#if OPENGL_AVAILABLE
	if (!pmodel || pmodel->type != mod_studio)
		return false;

	// check if this model is already been checked
	auto foundFullBright = m_szFullBrightModels.find(pmodel->name);
	if (foundFullBright != m_szFullBrightModels.cend())
	{
		return true;
	}

	auto foundCheckedModel = m_szCheckedModels.find(pmodel->name);
	if (foundCheckedModel != m_szCheckedModels.cend())
	{
		return false;
	}

	studiohdr_t* pHdr = (studiohdr_t*)IEngineStudio.Mod_Extradata(pmodel);
	mstudiotexture_t* pTexture = (mstudiotexture_t*)((byte*)pmodel->cache.data + pHdr->textureindex);

	if (strncmp((const char*)pHdr, "IDST", 4) && strncmp((const char*)pHdr, "IDSQ", 4))
	{
		m_szCheckedModels.insert(pmodel->name);
		return false;
	}

	bool foundfullbright = false;
	if (pHdr->textureindex)
	{
		for (int i = 0; i < pHdr->numtextures; i++)
		{
			if (pTexture[i].flags & STUDIO_NF_FULLBRIGHT)
			{
				foundfullbright = true;
				break;
			}
		}
		if (foundfullbright)
		{
			m_szFullBrightModels.insert(pmodel->name);
		}
	}

	m_szCheckedModels.insert(pmodel->name);

	return foundfullbright;
#else
	return false;
#endif
}

/*
====================
StudioRenderEntity

if fullbright boolean is true, it renders only the fullbright texture
if false, it renders all non-fullbright textures
====================
*/
void CStudioModelRenderer::StudioRenderEntity(bool fullbright)
{
#if OPENGL_AVAILABLE
	studiohdr_t* pHdr = (studiohdr_t*)m_pStudioHeader;
	mstudiotexture_t* pTexture = (mstudiotexture_t*)((byte*)m_pRenderModel->cache.data + pHdr->textureindex);

	std::vector<mstudiotexture_t> savedtexture;

	if (pHdr->textureindex > 0)
	{
		for (int i = 0; i < pHdr->numtextures; i++)
		{
			savedtexture.push_back(pTexture[i]);
			if ((pTexture[i].flags & STUDIO_NF_FULLBRIGHT) != 0)
			{
				if (!fullbright)
				{
					pTexture[i].index = g_iBlankTex;
					pTexture[i].flags |= STUDIO_NF_ADDITIVE;
				}
			}
			else if (fullbright)
			{
				pTexture[i].index = g_iBlankTex;
				pTexture[i].flags |= STUDIO_NF_ADDITIVE;
			}
		}
	}

	alight_t lighting;
	Vector dir;
	lighting.plightvec = dir;

	if (fullbright)
	{
		lighting.ambientlight = 128;
		lighting.shadelight = 192;
		lighting.color = { 255, 255, 255 };
		// model and frame independant
		IEngineStudio.StudioSetupLighting(&lighting);

		StudioRenderModel();
	}
	else
	{
		IEngineStudio.StudioDynamicLight(m_pCurrentEntity, &lighting);
		IEngineStudio.StudioEntityLight(&lighting);
		// model and frame independant
		IEngineStudio.StudioSetupLighting(&lighting);

		StudioRenderModel();
	}

	for (int i = 0; i < pHdr->numtextures; i++)
	{
		memcpy(&pTexture[i], &savedtexture[i], sizeof(mstudiotexture_t));
	}
#endif
}

#if OPENGL_AVAILABLE
void GenBlackTex()
{
	if (GL_glGenTextures)
	{
		GLubyte pixels[3] = { 0,0,0 };

		GL_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		GL_glGenTextures(1, &g_iBlankTex);
		GL_glBindTexture(GL_TEXTURE_2D, g_iBlankTex);

		GL_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, pixels);
		GL_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		GL_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		GL_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	}
}
#endif

/*
====================
StudioCacheFullbrightNames

====================
*/
void CStudioModelRenderer::StudioCacheFullbrightNames()
{
#if OPENGL_AVAILABLE
	if (HasFullbrightSupportInEngine())
		return;

	if (g_iBlankTex == 0)
		GenBlackTex();

	// clear the cache
	m_szFullBrightModels.clear();
	m_szCheckedModels.clear();

	for (int i = 0; i < 512; i++)
	{
		StudioGetFullbright(IEngineStudio.GetModelByIndex(i));
	}
#endif
}

bool CStudioModelRenderer::HasFullbrightSupportInEngine()
{
	return IsAnyXash() || !LibrarySideFullbrightSupportIsOn();
}

void CStudioModelRenderer::HandleGaitsequence(entity_state_t* pplayer, const FakeMirror* mirror)
{
	if (pplayer->gaitsequence)
	{
		Vector orig_angles;
		m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);

		VectorCopy(m_pCurrentEntity->angles, orig_angles);

		StudioProcessGait(pplayer);

		m_pPlayerInfo->gaitsequence = pplayer->gaitsequence;
		m_pPlayerInfo = NULL;

		StudioSetUpTransform(0);
		if (mirror)
		{
			MirrorRotationMatrix(*mirror, true);
		}
		VectorCopy(orig_angles, m_pCurrentEntity->angles);
	}
	else
	{
		m_pCurrentEntity->curstate.controller[0] = 127;
		m_pCurrentEntity->curstate.controller[1] = 127;
		m_pCurrentEntity->curstate.controller[2] = 127;
		m_pCurrentEntity->curstate.controller[3] = 127;
		m_pCurrentEntity->latched.prevcontroller[0] = m_pCurrentEntity->curstate.controller[0];
		m_pCurrentEntity->latched.prevcontroller[1] = m_pCurrentEntity->curstate.controller[1];
		m_pCurrentEntity->latched.prevcontroller[2] = m_pCurrentEntity->curstate.controller[2];
		m_pCurrentEntity->latched.prevcontroller[3] = m_pCurrentEntity->curstate.controller[3];

		m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);
		m_pPlayerInfo->gaitsequence = 0;

		StudioSetUpTransform(0);
		if (mirror)
		{
			MirrorRotationMatrix(*mirror, true);
		}
	}
}

void CStudioModelRenderer::HandleStudioEvents()
{
	StudioCalcAttachments();
	IEngineStudio.StudioClientEvents();
	// copy attachments into global entity array
	if (m_pCurrentEntity->index > 0)
	{
		cl_entity_t* ent = gEngfuncs.GetEntityByIndex(m_pCurrentEntity->index);
		memcpy(ent->attachment, m_pCurrentEntity->attachment, sizeof(Vector) * 4);
	}
}

void CStudioModelRenderer::HandlePlayerModel(entity_state_t* pplayer, alight_t& lighting, Vector& dir)
{
	if (m_pCvarHiModels->value && m_pRenderModel != m_pCurrentEntity->model)
	{
		// show highest resolution multiplayer model
		m_pCurrentEntity->curstate.body = 255;
	}

	if (!(m_pCvarDeveloper->value == 0 && gEngfuncs.GetMaxClients() == 1) && (m_pRenderModel == m_pCurrentEntity->model))
	{
		m_pCurrentEntity->curstate.body = 1; // force helmet
	}

	lighting.plightvec = dir;
	SetupLighting(lighting);

	m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);

	// get remap colors
	SetRemapColorsForPlayer();

	StudioRenderModel();
	m_pPlayerInfo = NULL;

	if (pplayer->weaponmodel)
	{
		cl_entity_t saveent = *m_pCurrentEntity;

		model_t* pweaponmodel = IEngineStudio.GetModelByIndex(pplayer->weaponmodel);

		m_pStudioHeader = (studiohdr_t*)IEngineStudio.Mod_Extradata(pweaponmodel);
		IEngineStudio.StudioSetHeader(m_pStudioHeader);

		StudioMergeBones(pweaponmodel);

		IEngineStudio.StudioSetupLighting(&lighting);

		StudioRenderModel();
		StudioCalcAttachments();
		*m_pCurrentEntity = saveent;
	}
}

void CStudioModelRenderer::SetRemapColors()
{
	m_nTopColor = m_pCurrentEntity->curstate.colormap & 0xFF;
	m_nBottomColor = (m_pCurrentEntity->curstate.colormap & 0xFF00) >> 8;
	IEngineStudio.StudioSetRemapColors(m_nTopColor, m_nBottomColor);
}

void CStudioModelRenderer::SetRemapColorsForPlayer()
{
	m_nTopColor = m_pPlayerInfo->topcolor;
	m_nBottomColor = m_pPlayerInfo->bottomcolor;

	m_nTopColor = clamp(m_nTopColor, 0, 360);
	m_nBottomColor = clamp(m_nBottomColor, 0, 360);

	IEngineStudio.StudioSetRemapColors(m_nTopColor, m_nBottomColor);
}

void CStudioModelRenderer::SetupLighting(alight_t& lighting)
{
	if (SDHLT_IsTaggedEntity(m_pCurrentEntity) && IEngineStudio.IsHardware() == 1 &&
		m_nTopColor == 0 && m_nBottomColor == 0)
	{
		lighting.color = Vector(1.0f, 1.0f, 1.0f);
		lighting.ambientlight = 255;
		lighting.shadelight = 0;
		IEngineStudio.StudioSetupLighting(&lighting);
		return;
	}

	IEngineStudio.StudioDynamicLight(m_pCurrentEntity, &lighting);

	if (m_pCurrentEntity->curstate.effects & EF_MODEL_BRIGHT)
	{
		lighting.color = Vector(1.0f, 1.0f, 1.0f);
		lighting.ambientlight = Q_max(240, lighting.ambientlight);
	}

	IEngineStudio.StudioEntityLight(&lighting);

	// model and frame independant
	IEngineStudio.StudioSetupLighting(&lighting);
}

void CStudioModelRenderer::MirrorRotationMatrix(const FakeMirror& mirror, bool player)
{
	switch (mirror.type)
	{
	case 0:
		(*m_protationmatrix)[0][0] *= -1;
		(*m_protationmatrix)[0][1] *= -1;
		(*m_protationmatrix)[0][2] *= -1;
		(*m_protationmatrix)[0][3] = mirror.origin[0] * 2 - m_pCurrentEntity->origin[0];
		break;

	case 1:
		(*m_protationmatrix)[1][1] *= -1;
		(*m_protationmatrix)[1][0] *= -1;
		(*m_protationmatrix)[1][2] *= -1;
		(*m_protationmatrix)[1][3] = mirror.origin[1] * 2 - m_pCurrentEntity->origin[1];
		break;

	case 2:
		(*m_protationmatrix)[2][2] *= -1;
		if (player)
		{
			(*m_protationmatrix)[2][1] *= -1;
			(*m_protationmatrix)[2][0] *= -1;
			(*m_protationmatrix)[2][3] = mirror.origin[2] * 2.3 - m_pCurrentEntity->origin[2];
		}
		break;
	}
}

bool CStudioModelRenderer::CanRenderReflections()
{
	return IEngineStudio.IsHardware() != 0;
}

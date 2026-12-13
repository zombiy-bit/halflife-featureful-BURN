#pragma once
#ifndef GL_DYNAMIC_H
#define GL_DYNAMIC_H

#if (_WIN32 || (__unix__ && !__ANDROID__) || __APPLE__)
#define OPENGL_AVAILABLE 1
#else
#define OPENGL_AVAILABLE 0
#endif

#if OPENGL_AVAILABLE

#if defined (_WIN32)

#else // _WIN32

#define APIENTRY // __stdcall ?

#endif // _WIN32

#ifdef __APPLE__
#include <TargetConditionals.h>
#if TARGET_OS_IOS
#include <OpenGLES/ES1/gl.h>
#else
#include <OpenGL/gl.h>
#endif //TARGET_OS_IOS
#else
#include <GL/gl.h>
#endif //__APPLE__

typedef void (APIENTRY *GLAPI_glFogi)(GLenum pname, GLint param);

typedef void (APIENTRY *GLAPI_glPixelStorei)(GLenum pname, GLint param);
typedef void (APIENTRY *GLAPI_glGenTextures)(GLsizei n, GLuint *textures);
typedef void (APIENTRY *GLAPI_glBindTexture)(GLenum target, GLuint texture);
typedef void (APIENTRY *GLAPI_glTexImage2D)(GLenum target, GLint level,
										   GLint internalFormat,
										   GLsizei width, GLsizei height,
										   GLint border, GLenum format, GLenum type,
										   const GLvoid *pixels);
typedef void (APIENTRY *GLAPI_glTexParameteri)(GLenum target, GLenum pname, GLint param);

typedef void (APIENTRY *GLAPI_glBlendFunc)(GLenum sfactor, GLenum dfactor);
typedef void (APIENTRY *GLAPI_glDepthFunc)(GLenum func);
typedef void (APIENTRY *GLAPI_glDepthMask)(GLboolean flag);
typedef void (APIENTRY *GLAPI_glDisable)(GLenum cap);
typedef void (APIENTRY *GLAPI_glEnable)(GLenum cap);
typedef void (APIENTRY *GLAPI_glGetBooleanv)(GLenum pname, GLboolean *data);
typedef void (APIENTRY *GLAPI_glGetIntegerv)(GLenum pname, GLint *data);
typedef void (APIENTRY *GLAPI_glGetTexEnviv)(GLenum target, GLenum pname, GLint *params);
typedef GLboolean (APIENTRY *GLAPI_glIsEnabled)(GLenum cap);
typedef void (APIENTRY *GLAPI_glTexEnvi)(GLenum target, GLenum pname, GLint param);

// For fog
extern GLAPI_glFogi GL_glFogi;

// For fullbright textures on models
extern GLAPI_glPixelStorei GL_glPixelStorei;
extern GLAPI_glGenTextures GL_glGenTextures;
extern GLAPI_glBindTexture GL_glBindTexture;
extern GLAPI_glTexImage2D GL_glTexImage2D;
extern GLAPI_glTexParameteri GL_glTexParameteri;

// Studio lightmap overlay state functions
extern GLAPI_glBlendFunc GL_glBlendFunc;
extern GLAPI_glDepthFunc GL_glDepthFunc;
extern GLAPI_glDepthMask GL_glDepthMask;
extern GLAPI_glDisable GL_glDisable;
extern GLAPI_glEnable GL_glEnable;
extern GLAPI_glGetBooleanv GL_glGetBooleanv;
extern GLAPI_glGetIntegerv GL_glGetIntegerv;
extern GLAPI_glGetTexEnviv GL_glGetTexEnviv;
extern GLAPI_glIsEnabled GL_glIsEnabled;
extern GLAPI_glTexEnvi GL_glTexEnvi;

#endif

#endif // GL_DYNAMIC_H

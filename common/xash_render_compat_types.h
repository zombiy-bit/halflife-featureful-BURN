// Compatibility type required by the Xash3D FWGS render_api.h ABI.
// The HL SDK uses Vector for math but does not define the engine's vec3_t
// typedef. colorVec is supplied by common/cl_entity.h.
#ifndef XASH_RENDER_COMPAT_TYPES_H
#define XASH_RENDER_COMPAT_TYPES_H

#ifndef XASH_RENDER_VEC3_T_DEFINED
typedef float vec3_t[3];
#define XASH_RENDER_VEC3_T_DEFINED
#endif

#endif // XASH_RENDER_COMPAT_TYPES_H

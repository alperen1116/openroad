#pragma once
#include <SDL.h>
#include <cstdio>
#if defined(__ANDROID__) && !defined(OR_GLES)
#define OR_GLES 1
#endif
#ifdef OR_GLES
// OpenGL ES 3.0 (Android and the Linux ES test build): functions are linked directly, no loader needed
#include <GLES3/gl3.h>
#else
#include <SDL_opengl.h>
#endif

#ifndef GL_SRGB8
#define GL_SRGB8 0x8C41
#endif
#ifndef GL_CLIP_DISTANCE0
#define GL_CLIP_DISTANCE0 0x3000
#endif
#ifndef GL_PROGRAM_POINT_SIZE
#define GL_PROGRAM_POINT_SIZE 0x8642
#endif

#ifndef OR_GLES
#define glCreateShader pf_glCreateShader
#define glShaderSource pf_glShaderSource
#define glCompileShader pf_glCompileShader
#define glGetShaderiv pf_glGetShaderiv
#define glGetShaderInfoLog pf_glGetShaderInfoLog
#define glCreateProgram pf_glCreateProgram
#define glAttachShader pf_glAttachShader
#define glLinkProgram pf_glLinkProgram
#define glGetProgramiv pf_glGetProgramiv
#define glGetProgramInfoLog pf_glGetProgramInfoLog
#define glUseProgram pf_glUseProgram
#define glDeleteShader pf_glDeleteShader
#define glGetUniformLocation pf_glGetUniformLocation
#define glUniform1i pf_glUniform1i
#define glUniform1f pf_glUniform1f
#define glUniform2f pf_glUniform2f
#define glUniform3f pf_glUniform3f
#define glUniform4f pf_glUniform4f
#define glUniform4fv pf_glUniform4fv
#define glUniformMatrix4fv pf_glUniformMatrix4fv
#define glUniformMatrix3fv pf_glUniformMatrix3fv
#define glGenVertexArrays pf_glGenVertexArrays
#define glBindVertexArray pf_glBindVertexArray
#define glGenBuffers pf_glGenBuffers
#define glBindBuffer pf_glBindBuffer
#define glBufferData pf_glBufferData
#define glBufferSubData pf_glBufferSubData
#define glEnableVertexAttribArray pf_glEnableVertexAttribArray
#define glVertexAttribPointer pf_glVertexAttribPointer
#define glVertexAttribDivisor pf_glVertexAttribDivisor
#define glDrawElementsInstanced pf_glDrawElementsInstanced
#define glDrawArraysInstanced pf_glDrawArraysInstanced
#define glActiveTexture pf_glActiveTexture
#define glGenerateMipmap pf_glGenerateMipmap
#define glGenFramebuffers pf_glGenFramebuffers
#define glBindFramebuffer pf_glBindFramebuffer
#define glFramebufferTexture2D pf_glFramebufferTexture2D
#define glCheckFramebufferStatus pf_glCheckFramebufferStatus
#define glGenRenderbuffers pf_glGenRenderbuffers
#define glBindRenderbuffer pf_glBindRenderbuffer
#define glRenderbufferStorage pf_glRenderbufferStorage
#define glFramebufferRenderbuffer pf_glFramebufferRenderbuffer
#define glDeleteFramebuffers pf_glDeleteFramebuffers
#define glDeleteRenderbuffers pf_glDeleteRenderbuffers
#define glBlendFuncSeparate pf_glBlendFuncSeparate

#endif

#ifndef OR_GLES
#define GL_FUNCS(X) \
 X(PFNGLCREATESHADERPROC, glCreateShader) \
 X(PFNGLSHADERSOURCEPROC, glShaderSource) \
 X(PFNGLCOMPILESHADERPROC, glCompileShader) \
 X(PFNGLGETSHADERIVPROC, glGetShaderiv) \
 X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) \
 X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
 X(PFNGLATTACHSHADERPROC, glAttachShader) \
 X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
 X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) \
 X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) \
 X(PFNGLUSEPROGRAMPROC, glUseProgram) \
 X(PFNGLDELETESHADERPROC, glDeleteShader) \
 X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
 X(PFNGLUNIFORM1IPROC, glUniform1i) \
 X(PFNGLUNIFORM1FPROC, glUniform1f) \
 X(PFNGLUNIFORM2FPROC, glUniform2f) \
 X(PFNGLUNIFORM3FPROC, glUniform3f) \
 X(PFNGLUNIFORM4FPROC, glUniform4f) \
 X(PFNGLUNIFORM4FVPROC, glUniform4fv) \
 X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv) \
 X(PFNGLUNIFORMMATRIX3FVPROC, glUniformMatrix3fv) \
 X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays) \
 X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray) \
 X(PFNGLGENBUFFERSPROC, glGenBuffers) \
 X(PFNGLBINDBUFFERPROC, glBindBuffer) \
 X(PFNGLBUFFERDATAPROC, glBufferData) \
 X(PFNGLBUFFERSUBDATAPROC, glBufferSubData) \
 X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
 X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) \
 X(PFNGLVERTEXATTRIBDIVISORPROC, glVertexAttribDivisor) \
 X(PFNGLDRAWELEMENTSINSTANCEDPROC, glDrawElementsInstanced) \
 X(PFNGLDRAWARRAYSINSTANCEDPROC, glDrawArraysInstanced) \
 X(PFNGLACTIVETEXTUREPROC, glActiveTexture) \
 X(PFNGLGENERATEMIPMAPPROC, glGenerateMipmap) \
 X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) \
 X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) \
 X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) \
 X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) \
 X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers) \
 X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer) \
 X(PFNGLRENDERBUFFERSTORAGEPROC, glRenderbufferStorage) \
 X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer) \
 X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers) \
 X(PFNGLDELETERENDERBUFFERSPROC, glDeleteRenderbuffers) \
 X(PFNGLBLENDFUNCSEPARATEPROC, glBlendFuncSeparate)

#define X(T, N) inline T N = nullptr;
GL_FUNCS(X)
#undef X

inline bool loadGL() {
    bool ok = true;
#define X(T, N) N = (T)SDL_GL_GetProcAddress(#N); if (!N) { fprintf(stderr, "GL fonksiyonu yok: %s\n", #N); ok = false; }
    GL_FUNCS(X)
#undef X
    return ok;
}
#else
inline bool loadGL() { return true; }
#endif

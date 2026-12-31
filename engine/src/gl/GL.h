#pragma once
// Redline's own tiny OpenGL 3.3 loader.
//
// OpenGL functions live in the graphics driver and must be looked up at
// runtime. Instead of pulling in a generated loader, we list exactly the
// functions the engine uses below. Need a new one? Add a line to
// RL_GL_FUNCTIONS (and any constants it needs) and it is loaded automatically.

#include <cstddef>
#include <cstdint>

#if defined(_WIN32)
#define RL_APIENTRY __stdcall
#else
#define RL_APIENTRY
#endif

using GLenum = unsigned int;
using GLboolean = unsigned char;
using GLbitfield = unsigned int;
using GLint = int;
using GLuint = unsigned int;
using GLsizei = int;
using GLfloat = float;
using GLchar = char;
using GLubyte = unsigned char;
using GLsizeiptr = std::ptrdiff_t;
using GLintptr = std::ptrdiff_t;

// ---- Constants --------------------------------------------------------------
constexpr GLenum GL_FALSE = 0;
constexpr GLenum GL_TRUE = 1;
constexpr GLenum GL_NONE = 0;
constexpr GLenum GL_NO_ERROR = 0;
constexpr GLenum GL_DEPTH_BUFFER_BIT = 0x00000100;
constexpr GLenum GL_COLOR_BUFFER_BIT = 0x00004000;
constexpr GLenum GL_TRIANGLES = 0x0004;
constexpr GLenum GL_LESS = 0x0201;
constexpr GLenum GL_LEQUAL = 0x0203;
constexpr GLenum GL_FRONT = 0x0404;
constexpr GLenum GL_BACK = 0x0405;
constexpr GLenum GL_FRONT_AND_BACK = 0x0408;
constexpr GLenum GL_CULL_FACE = 0x0B44;
constexpr GLenum GL_DEPTH_TEST = 0x0B71;
constexpr GLenum GL_DEPTH_CLAMP = 0x864F;
constexpr GLenum GL_TEXTURE_2D = 0x0DE1;
constexpr GLenum GL_UNSIGNED_INT = 0x1405;
constexpr GLenum GL_FLOAT = 0x1406;
constexpr GLenum GL_DEPTH_COMPONENT = 0x1902;
constexpr GLenum GL_LINE = 0x1B01;
constexpr GLenum GL_FILL = 0x1B02;
constexpr GLenum GL_VENDOR = 0x1F00;
constexpr GLenum GL_RENDERER = 0x1F01;
constexpr GLenum GL_VERSION = 0x1F02;
constexpr GLenum GL_LINEAR = 0x2601;
constexpr GLenum GL_TEXTURE_MAG_FILTER = 0x2800;
constexpr GLenum GL_TEXTURE_MIN_FILTER = 0x2801;
constexpr GLenum GL_TEXTURE_WRAP_S = 0x2802;
constexpr GLenum GL_TEXTURE_WRAP_T = 0x2803;
constexpr GLenum GL_POLYGON_OFFSET_FILL = 0x8037;
constexpr GLenum GL_TEXTURE_BORDER_COLOR = 0x1004;
constexpr GLenum GL_CLAMP_TO_BORDER = 0x812D;
constexpr GLenum GL_CLAMP_TO_EDGE = 0x812F;
constexpr GLenum GL_DEPTH_COMPONENT24 = 0x81A6;
constexpr GLenum GL_TEXTURE0 = 0x84C0;
constexpr GLenum GL_TEXTURE_COMPARE_MODE = 0x884C;
constexpr GLenum GL_TEXTURE_COMPARE_FUNC = 0x884D;
constexpr GLenum GL_COMPARE_REF_TO_TEXTURE = 0x884E;
constexpr GLenum GL_ARRAY_BUFFER = 0x8892;
constexpr GLenum GL_ELEMENT_ARRAY_BUFFER = 0x8893;
constexpr GLenum GL_STATIC_DRAW = 0x88E4;
constexpr GLenum GL_FRAGMENT_SHADER = 0x8B30;
constexpr GLenum GL_VERTEX_SHADER = 0x8B31;
constexpr GLenum GL_COMPILE_STATUS = 0x8B81;
constexpr GLenum GL_LINK_STATUS = 0x8B82;
constexpr GLenum GL_INFO_LOG_LENGTH = 0x8B84;
constexpr GLenum GL_FRAMEBUFFER_COMPLETE = 0x8CD5;
constexpr GLenum GL_DEPTH_ATTACHMENT = 0x8D00;
constexpr GLenum GL_FRAMEBUFFER = 0x8D40;
constexpr GLenum GL_READ_FRAMEBUFFER = 0x8CA8;
constexpr GLenum GL_DRAW_FRAMEBUFFER = 0x8CA9;
constexpr GLenum GL_FRAMEBUFFER_SRGB = 0x8DB9;
constexpr GLenum GL_MULTISAMPLE = 0x809D;
constexpr GLenum GL_TEXTURE_2D_ARRAY = 0x8C1A;
constexpr GLenum GL_COMPRESSED_RGB_S3TC_DXT1_EXT = 0x83F0;
constexpr GLenum GL_COMPRESSED_SRGB_S3TC_DXT1_EXT = 0x8C4C;
constexpr GLenum GL_COMPRESSED_RG_RGTC2 = 0x8DBD;
constexpr GLenum GL_LINEAR_MIPMAP_LINEAR = 0x2703;
constexpr GLenum GL_REPEAT = 0x2901;
constexpr GLenum GL_TEXTURE_MAX_ANISOTROPY = 0x84FE;
constexpr GLenum GL_TEXTURE_BASE_LEVEL = 0x813C;
constexpr GLenum GL_TEXTURE_3D = 0x806F;
constexpr GLenum GL_UNPACK_ALIGNMENT = 0x0CF5;
constexpr GLenum GL_TEXTURE_WRAP_R = 0x8072;
constexpr GLenum GL_VIEWPORT = 0x0BA2;
constexpr GLenum GL_TEXTURE_MAX_LEVEL = 0x813D;
constexpr GLenum GL_DYNAMIC_DRAW = 0x88E8;
constexpr GLenum GL_STREAM_DRAW = 0x88E0;
constexpr GLenum GL_BLEND = 0x0BE2;
constexpr GLenum GL_ZERO = 0;
constexpr GLenum GL_ONE = 1;
constexpr GLenum GL_SRC_ALPHA = 0x0302;
constexpr GLenum GL_ONE_MINUS_SRC_ALPHA = 0x0303;
constexpr GLenum GL_UNSIGNED_BYTE = 0x1401;
constexpr GLenum GL_SHORT = 0x1402;
constexpr GLenum GL_RGBA = 0x1908;
constexpr GLenum GL_PACK_ALIGNMENT = 0x0D05;
constexpr GLenum GL_RGBA8 = 0x8058;
constexpr GLenum GL_RGBA16F = 0x881A;
constexpr GLenum GL_RGBA32F = 0x8814;
constexpr GLenum GL_RGBA32UI = 0x8D70;
constexpr GLenum GL_TEXTURE_BUFFER = 0x8C2A;
constexpr GLenum GL_R11F_G11F_B10F = 0x8C3A;
constexpr GLenum GL_R8 = 0x8229;
constexpr GLenum GL_R16F = 0x822D;
constexpr GLenum GL_RG32F = 0x8230;
constexpr GLenum GL_RG16F = 0x822F;
constexpr GLenum GL_RG = 0x8227;
constexpr GLenum GL_CONSTANT_COLOR = 0x8001;
constexpr GLenum GL_ONE_MINUS_CONSTANT_COLOR = 0x8002;
constexpr GLenum GL_RED = 0x1903;
constexpr GLenum GL_RGB = 0x1907;
constexpr GLenum GL_HALF_FLOAT = 0x140B;
constexpr GLenum GL_NEAREST = 0x2600;
constexpr GLenum GL_COLOR_ATTACHMENT0 = 0x8CE0;
constexpr GLenum GL_DEPTH_COMPONENT32F = 0x8CAC;
// Program binaries (OpenGL 4.1 / ARB_get_program_binary): optional.
constexpr GLenum GL_PROGRAM_BINARY_RETRIEVABLE_HINT = 0x8257;
constexpr GLenum GL_PROGRAM_BINARY_LENGTH = 0x8741;
constexpr GLenum GL_NUM_PROGRAM_BINARY_FORMATS = 0x87FE;

// ---- Functions: X(return type, name without "gl", parameter list) -----------
#define RL_GL_FUNCTIONS(X)                                                                          \
    X(void, Clear, (GLbitfield mask))                                                               \
    X(void, ClearColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a))                               \
    X(void, Viewport, (GLint x, GLint y, GLsizei w, GLsizei h))                                     \
    X(void, Enable, (GLenum cap))                                                                   \
    X(void, Disable, (GLenum cap))                                                                  \
    X(void, CullFace, (GLenum mode))                                                                \
    X(void, DepthFunc, (GLenum func))                                                               \
    X(void, DepthMask, (GLboolean flag))                                                            \
    X(void, PolygonMode, (GLenum face, GLenum mode))                                                \
    X(void, PolygonOffset, (GLfloat factor, GLfloat units))                                         \
    X(GLenum, GetError, (void))                                                                     \
    X(void, GetIntegerv, (GLenum pname, GLint* data))                                               \
    X(const GLubyte*, GetString, (GLenum name))                                                     \
    X(void, DrawElements, (GLenum mode, GLsizei count, GLenum type, const void* indices))            \
    X(void, DrawArrays, (GLenum mode, GLint first, GLsizei count))                                  \
    X(void, GenVertexArrays, (GLsizei n, GLuint* arrays))                                           \
    X(void, BindVertexArray, (GLuint array))                                                        \
    X(void, DeleteVertexArrays, (GLsizei n, const GLuint* arrays))                                  \
    X(void, GenBuffers, (GLsizei n, GLuint* buffers))                                               \
    X(void, BindBuffer, (GLenum target, GLuint buffer))                                             \
    X(void, BufferData, (GLenum target, GLsizeiptr size, const void* data, GLenum usage))           \
    X(void, DeleteBuffers, (GLsizei n, const GLuint* buffers))                                      \
    X(void, EnableVertexAttribArray, (GLuint index))                                                \
    X(void, VertexAttribPointer,                                                                    \
      (GLuint index, GLint size, GLenum type, GLboolean norm, GLsizei stride, const void* ptr))     \
    X(GLuint, CreateShader, (GLenum type))                                                          \
    X(void, ShaderSource, (GLuint shader, GLsizei count, const GLchar* const* str, const GLint* len)) \
    X(void, CompileShader, (GLuint shader))                                                         \
    X(void, GetShaderiv, (GLuint shader, GLenum pname, GLint* params))                              \
    X(void, GetShaderInfoLog, (GLuint shader, GLsizei max, GLsizei* len, GLchar* log))              \
    X(void, DeleteShader, (GLuint shader))                                                          \
    X(GLuint, CreateProgram, (void))                                                                \
    X(void, AttachShader, (GLuint program, GLuint shader))                                          \
    X(void, LinkProgram, (GLuint program))                                                          \
    X(void, GetProgramiv, (GLuint program, GLenum pname, GLint* params))                            \
    X(void, GetProgramInfoLog, (GLuint program, GLsizei max, GLsizei* len, GLchar* log))            \
    X(void, DeleteProgram, (GLuint program))                                                        \
    X(void, UseProgram, (GLuint program))                                                           \
    X(GLint, GetUniformLocation, (GLuint program, const GLchar* name))                              \
    X(void, Uniform1i, (GLint loc, GLint v))                                                        \
    X(void, Uniform1f, (GLint loc, GLfloat v))                                                      \
    X(void, Uniform3fv, (GLint loc, GLsizei count, const GLfloat* v))                               \
    X(void, Uniform4fv, (GLint loc, GLsizei count, const GLfloat* v))                               \
    X(void, BufferSubData, (GLenum target, GLintptr offset, GLsizeiptr size, const void* data))     \
    X(void, TexParameterf, (GLenum target, GLenum pname, GLfloat param))                            \
    X(void, CompressedTexImage3D, (GLenum target, GLint level, GLenum internalFormat, GLsizei w,    \
                                   GLsizei h, GLsizei d, GLint border, GLsizei size, const void* data)) \
    X(void, CompressedTexSubImage3D, (GLenum target, GLint level, GLint x, GLint y, GLint z,        \
                                      GLsizei w, GLsizei h, GLsizei d, GLenum format, GLsizei size,  \
                                      const void* data))                                            \
    X(void, UniformMatrix4fv, (GLint loc, GLsizei count, GLboolean transpose, const GLfloat* v))    \
    X(void, UniformMatrix3fv, (GLint loc, GLsizei count, GLboolean transpose, const GLfloat* v))    \
    X(void, GenTextures, (GLsizei n, GLuint* textures))                                             \
    X(void, BindTexture, (GLenum target, GLuint texture))                                           \
    X(void, DeleteTextures, (GLsizei n, const GLuint* textures))                                    \
    X(void, ActiveTexture, (GLenum unit))                                                           \
    X(void, TexParameteri, (GLenum target, GLenum pname, GLint param))                              \
    X(void, TexParameterfv, (GLenum target, GLenum pname, const GLfloat* params))                   \
    X(void, TexImage2D, (GLenum target, GLint level, GLint internalFormat, GLsizei w, GLsizei h,    \
                         GLint border, GLenum format, GLenum type, const void* pixels))             \
    X(void, GenFramebuffers, (GLsizei n, GLuint* fbos))                                             \
    X(void, BindFramebuffer, (GLenum target, GLuint fbo))                                           \
    X(void, DeleteFramebuffers, (GLsizei n, const GLuint* fbos))                                    \
    X(void, FramebufferTexture2D,                                                                   \
      (GLenum target, GLenum attachment, GLenum texTarget, GLuint texture, GLint level))            \
    X(GLenum, CheckFramebufferStatus, (GLenum target))                                              \
    X(void, DrawBuffer, (GLenum buf))                                                               \
    X(void, BlendFunc, (GLenum src, GLenum dst))                                                    \
    X(void, BlendColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a))                               \
    X(void, BlendFuncSeparate, (GLenum srcRgb, GLenum dstRgb, GLenum srcAlpha, GLenum dstAlpha))    \
    X(void, DrawBuffers, (GLsizei n, const GLenum* bufs))                                           \
    X(void, Uniform2fv, (GLint loc, GLsizei count, const GLfloat* v))                               \
    X(void, ReadBuffer, (GLenum buf))                                                               \
    X(void, BlitFramebuffer, (GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0,      \
                              GLint dx1, GLint dy1, GLbitfield mask, GLenum filter))                \
    X(void, PixelStorei, (GLenum pname, GLint param))                                               \
    X(void, ReadPixels, (GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void* data))   \
    X(void, VertexAttribDivisor, (GLuint index, GLuint divisor))                                    \
    X(void, VertexAttribIPointer, (GLuint index, GLint size, GLenum type, GLsizei stride, const void* ptr)) \
    X(void, TexBuffer, (GLenum target, GLenum internalFormat, GLuint buffer))                       \
    X(void, DrawElementsInstanced, (GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instances)) \
    X(void, TexImage3D, (GLenum target, GLint level, GLint internalFormat, GLsizei w, GLsizei h, GLsizei d,        \
                         GLint border, GLenum format, GLenum type, const void* data))                             \
    X(void, FramebufferTextureLayer, (GLenum target, GLenum attachment, GLuint texture, GLint level, GLint layer)) \
    X(void, GenerateMipmap, (GLenum target))

// Functions the game can live without (null when the driver lacks them).
#define RL_GL_OPTIONAL_FUNCTIONS(X)                                                                 \
    X(void, GetProgramBinary, (GLuint program, GLsizei bufSize, GLsizei* length, GLenum* format, void* binary)) \
    X(void, ProgramBinary, (GLuint program, GLenum format, const void* binary, GLsizei length))    \
    X(void, ProgramParameteri, (GLuint program, GLenum pname, GLint value))

// Declare one function pointer per entry, then map glFoo -> rlgl_Foo.
#define RL_GL_DECLARE(ret, name, params)                    \
    using PFN_rlgl_##name = ret(RL_APIENTRY*) params;       \
    extern PFN_rlgl_##name rlgl_##name;
RL_GL_FUNCTIONS(RL_GL_DECLARE)
RL_GL_OPTIONAL_FUNCTIONS(RL_GL_DECLARE)
#undef RL_GL_DECLARE

#define glClear rlgl_Clear
#define glGetProgramBinary rlgl_GetProgramBinary
#define glProgramBinary rlgl_ProgramBinary
#define glProgramParameteri rlgl_ProgramParameteri
#define glClearColor rlgl_ClearColor
#define glViewport rlgl_Viewport
#define glEnable rlgl_Enable
#define glDisable rlgl_Disable
#define glCullFace rlgl_CullFace
#define glDepthFunc rlgl_DepthFunc
#define glDepthMask rlgl_DepthMask
#define glPolygonMode rlgl_PolygonMode
#define glPolygonOffset rlgl_PolygonOffset
#define glGetError rlgl_GetError
#define glGetIntegerv rlgl_GetIntegerv
#define glGetString rlgl_GetString
#define glDrawElements rlgl_DrawElements
#define glDrawArrays rlgl_DrawArrays
#define glGenVertexArrays rlgl_GenVertexArrays
#define glBindVertexArray rlgl_BindVertexArray
#define glDeleteVertexArrays rlgl_DeleteVertexArrays
#define glGenBuffers rlgl_GenBuffers
#define glBindBuffer rlgl_BindBuffer
#define glBufferData rlgl_BufferData
#define glDeleteBuffers rlgl_DeleteBuffers
#define glEnableVertexAttribArray rlgl_EnableVertexAttribArray
#define glVertexAttribPointer rlgl_VertexAttribPointer
#define glCreateShader rlgl_CreateShader
#define glShaderSource rlgl_ShaderSource
#define glCompileShader rlgl_CompileShader
#define glGetShaderiv rlgl_GetShaderiv
#define glGetShaderInfoLog rlgl_GetShaderInfoLog
#define glDeleteShader rlgl_DeleteShader
#define glCreateProgram rlgl_CreateProgram
#define glAttachShader rlgl_AttachShader
#define glLinkProgram rlgl_LinkProgram
#define glGetProgramiv rlgl_GetProgramiv
#define glGetProgramInfoLog rlgl_GetProgramInfoLog
#define glDeleteProgram rlgl_DeleteProgram
#define glUseProgram rlgl_UseProgram
#define glGetUniformLocation rlgl_GetUniformLocation
#define glUniform1i rlgl_Uniform1i
#define glUniform1f rlgl_Uniform1f
#define glUniform3fv rlgl_Uniform3fv
#define glUniform4fv rlgl_Uniform4fv
#define glBufferSubData rlgl_BufferSubData
#define glTexParameterf rlgl_TexParameterf
#define glCompressedTexImage3D rlgl_CompressedTexImage3D
#define glCompressedTexSubImage3D rlgl_CompressedTexSubImage3D
#define glUniformMatrix4fv rlgl_UniformMatrix4fv
#define glUniformMatrix3fv rlgl_UniformMatrix3fv
#define glGenTextures rlgl_GenTextures
#define glBindTexture rlgl_BindTexture
#define glDeleteTextures rlgl_DeleteTextures
#define glActiveTexture rlgl_ActiveTexture
#define glTexParameteri rlgl_TexParameteri
#define glTexParameterfv rlgl_TexParameterfv
#define glTexImage2D rlgl_TexImage2D
#define glGenFramebuffers rlgl_GenFramebuffers
#define glBindFramebuffer rlgl_BindFramebuffer
#define glDeleteFramebuffers rlgl_DeleteFramebuffers
#define glFramebufferTexture2D rlgl_FramebufferTexture2D
#define glCheckFramebufferStatus rlgl_CheckFramebufferStatus
#define glDrawBuffer rlgl_DrawBuffer
#define glReadBuffer rlgl_ReadBuffer
#define glBlitFramebuffer rlgl_BlitFramebuffer
#define glPixelStorei rlgl_PixelStorei
#define glReadPixels rlgl_ReadPixels
#define glBlendFunc rlgl_BlendFunc
#define glBlendColor rlgl_BlendColor
#define glBlendFuncSeparate rlgl_BlendFuncSeparate
#define glDrawBuffers rlgl_DrawBuffers
#define glUniform2fv rlgl_Uniform2fv
#define glVertexAttribDivisor rlgl_VertexAttribDivisor
#define glVertexAttribIPointer rlgl_VertexAttribIPointer
#define glTexBuffer rlgl_TexBuffer
#define glDrawElementsInstanced rlgl_DrawElementsInstanced
#define glTexImage3D rlgl_TexImage3D
#define glFramebufferTextureLayer rlgl_FramebufferTextureLayer
#define glGenerateMipmap rlgl_GenerateMipmap

namespace redline::gl {

using ProcLoader = void* (*)(const char* name);

// Looks up every function in RL_GL_FUNCTIONS. Returns false (and logs which
// one) if the driver is missing any of them.
bool loadFunctions(ProcLoader loader);

} // namespace redline::gl

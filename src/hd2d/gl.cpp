// The OpenGL functions the renderer uses, found at run time (instead of the whole of GLEW, whose headers name them).
// Made by a script from the list of those in use: add a line for each new one.
#include "gfx.h"

#define HD_FUNCTIONS( X ) \
	X( PFNGLGETSTRINGIPROC, __glewGetStringi, "glGetStringi" ) \
	X( PFNGLBLENDFUNCSEPARATEPROC, __glewBlendFuncSeparate, "glBlendFuncSeparate" ) \
	X( PFNGLBEGINQUERYPROC, __glewBeginQuery, "glBeginQuery" ) \
	X( PFNGLBINDBUFFERPROC, __glewBindBuffer, "glBindBuffer" ) \
	X( PFNGLDELETEBUFFERSPROC, __glewDeleteBuffers, "glDeleteBuffers" ) \
	X( PFNGLENDQUERYPROC, __glewEndQuery, "glEndQuery" ) \
	X( PFNGLGENBUFFERSPROC, __glewGenBuffers, "glGenBuffers" ) \
	X( PFNGLGENQUERIESPROC, __glewGenQueries, "glGenQueries" ) \
	X( PFNGLGETQUERYOBJECTIVPROC, __glewGetQueryObjectiv, "glGetQueryObjectiv" ) \
	X( PFNGLATTACHSHADERPROC, __glewAttachShader, "glAttachShader" ) \
	X( PFNGLCOMPILESHADERPROC, __glewCompileShader, "glCompileShader" ) \
	X( PFNGLCREATEPROGRAMPROC, __glewCreateProgram, "glCreateProgram" ) \
	X( PFNGLCREATESHADERPROC, __glewCreateShader, "glCreateShader" ) \
	X( PFNGLDELETEPROGRAMPROC, __glewDeleteProgram, "glDeleteProgram" ) \
	X( PFNGLDELETESHADERPROC, __glewDeleteShader, "glDeleteShader" ) \
	X( PFNGLGETPROGRAMINFOLOGPROC, __glewGetProgramInfoLog, "glGetProgramInfoLog" ) \
	X( PFNGLGETPROGRAMIVPROC, __glewGetProgramiv, "glGetProgramiv" ) \
	X( PFNGLGETSHADERINFOLOGPROC, __glewGetShaderInfoLog, "glGetShaderInfoLog" ) \
	X( PFNGLGETSHADERIVPROC, __glewGetShaderiv, "glGetShaderiv" ) \
	X( PFNGLGETUNIFORMLOCATIONPROC, __glewGetUniformLocation, "glGetUniformLocation" ) \
	X( PFNGLLINKPROGRAMPROC, __glewLinkProgram, "glLinkProgram" ) \
	X( PFNGLSHADERSOURCEPROC, __glewShaderSource, "glShaderSource" ) \
	X( PFNGLUNIFORM1FPROC, __glewUniform1f, "glUniform1f" ) \
	X( PFNGLUNIFORM1IPROC, __glewUniform1i, "glUniform1i" ) \
	X( PFNGLUNIFORM2FPROC, __glewUniform2f, "glUniform2f" ) \
	X( PFNGLUNIFORM2IPROC, __glewUniform2i, "glUniform2i" ) \
	X( PFNGLUNIFORM3FPROC, __glewUniform3f, "glUniform3f" ) \
	X( PFNGLUNIFORM3IVPROC, __glewUniform3iv, "glUniform3iv" ) \
	X( PFNGLUNIFORM4FPROC, __glewUniform4f, "glUniform4f" ) \
	X( PFNGLUNIFORM2FVPROC, __glewUniform2fv, "glUniform2fv" ) \
	X( PFNGLUNIFORM4FVPROC, __glewUniform4fv, "glUniform4fv" ) \
	X( PFNGLUNIFORM4IPROC, __glewUniform4i, "glUniform4i" ) \
	X( PFNGLUNIFORM4IVPROC, __glewUniform4iv, "glUniform4iv" ) \
	X( PFNGLUNIFORMMATRIX4FVPROC, __glewUniformMatrix4fv, "glUniformMatrix4fv" ) \
	X( PFNGLUSEPROGRAMPROC, __glewUseProgram, "glUseProgram" ) \
	X( PFNGLCLEARBUFFERFVPROC, __glewClearBufferfv, "glClearBufferfv" ) \
	X( PFNGLDRAWARRAYSINSTANCEDPROC, __glewDrawArraysInstanced, "glDrawArraysInstanced" ) \
	X( PFNGLDRAWELEMENTSINSTANCEDBASEINSTANCEPROC, __glewDrawElementsInstancedBaseInstance, "glDrawElementsInstancedBaseInstance" ) \
	X( PFNGLCLIPCONTROLPROC, __glewClipControl, "glClipControl" ) \
	X( PFNGLDISPATCHCOMPUTEPROC, __glewDispatchCompute, "glDispatchCompute" ) \
	X( PFNGLBINDTEXTUREUNITPROC, __glewBindTextureUnit, "glBindTextureUnit" ) \
	X( PFNGLBLITNAMEDFRAMEBUFFERPROC, __glewBlitNamedFramebuffer, "glBlitNamedFramebuffer" ) \
	X( PFNGLCHECKNAMEDFRAMEBUFFERSTATUSPROC, __glewCheckNamedFramebufferStatus, "glCheckNamedFramebufferStatus" ) \
	X( PFNGLCLEARNAMEDFRAMEBUFFERFVPROC, __glewClearNamedFramebufferfv, "glClearNamedFramebufferfv" ) \
	X( PFNGLCREATEBUFFERSPROC, __glewCreateBuffers, "glCreateBuffers" ) \
	X( PFNGLCREATEFRAMEBUFFERSPROC, __glewCreateFramebuffers, "glCreateFramebuffers" ) \
	X( PFNGLCREATESAMPLERSPROC, __glewCreateSamplers, "glCreateSamplers" ) \
	X( PFNGLCREATETEXTURESPROC, __glewCreateTextures, "glCreateTextures" ) \
	X( PFNGLCREATEVERTEXARRAYSPROC, __glewCreateVertexArrays, "glCreateVertexArrays" ) \
	X( PFNGLENABLEVERTEXARRAYATTRIBPROC, __glewEnableVertexArrayAttrib, "glEnableVertexArrayAttrib" ) \
	X( PFNGLGENERATETEXTUREMIPMAPPROC, __glewGenerateTextureMipmap, "glGenerateTextureMipmap" ) \
	X( PFNGLGETTEXTURELEVELPARAMETERIVPROC, __glewGetTextureLevelParameteriv, "glGetTextureLevelParameteriv" ) \
	X( PFNGLNAMEDBUFFERDATAPROC, __glewNamedBufferData, "glNamedBufferData" ) \
	X( PFNGLNAMEDBUFFERSTORAGEPROC, __glewNamedBufferStorage, "glNamedBufferStorage" ) \
	X( PFNGLNAMEDBUFFERSUBDATAPROC, __glewNamedBufferSubData, "glNamedBufferSubData" ) \
	X( PFNGLNAMEDFRAMEBUFFERDRAWBUFFERSPROC, __glewNamedFramebufferDrawBuffers, "glNamedFramebufferDrawBuffers" ) \
	X( PFNGLNAMEDFRAMEBUFFERTEXTUREPROC, __glewNamedFramebufferTexture, "glNamedFramebufferTexture" ) \
	X( PFNGLTEXTUREPARAMETERFPROC, __glewTextureParameterf, "glTextureParameterf" ) \
	X( PFNGLTEXTUREPARAMETERFVPROC, __glewTextureParameterfv, "glTextureParameterfv" ) \
	X( PFNGLTEXTUREPARAMETERIPROC, __glewTextureParameteri, "glTextureParameteri" ) \
	X( PFNGLTEXTURESTORAGE2DPROC, __glewTextureStorage2D, "glTextureStorage2D" ) \
	X( PFNGLTEXTURESTORAGE3DPROC, __glewTextureStorage3D, "glTextureStorage3D" ) \
	X( PFNGLTEXTURESUBIMAGE2DPROC, __glewTextureSubImage2D, "glTextureSubImage2D" ) \
	X( PFNGLTEXTURESUBIMAGE3DPROC, __glewTextureSubImage3D, "glTextureSubImage3D" ) \
	X( PFNGLVERTEXARRAYATTRIBBINDINGPROC, __glewVertexArrayAttribBinding, "glVertexArrayAttribBinding" ) \
	X( PFNGLVERTEXARRAYATTRIBFORMATPROC, __glewVertexArrayAttribFormat, "glVertexArrayAttribFormat" ) \
	X( PFNGLVERTEXARRAYBINDINGDIVISORPROC, __glewVertexArrayBindingDivisor, "glVertexArrayBindingDivisor" ) \
	X( PFNGLVERTEXARRAYELEMENTBUFFERPROC, __glewVertexArrayElementBuffer, "glVertexArrayElementBuffer" ) \
	X( PFNGLVERTEXARRAYVERTEXBUFFERPROC, __glewVertexArrayVertexBuffer, "glVertexArrayVertexBuffer" ) \
	X( PFNGLBINDFRAMEBUFFERPROC, __glewBindFramebuffer, "glBindFramebuffer" ) \
	X( PFNGLBLITFRAMEBUFFERPROC, __glewBlitFramebuffer, "glBlitFramebuffer" ) \
	X( PFNGLDELETEFRAMEBUFFERSPROC, __glewDeleteFramebuffers, "glDeleteFramebuffers" ) \
	X( PFNGLGETTEXTURESUBIMAGEPROC, __glewGetTextureSubImage, "glGetTextureSubImage" ) \
	X( PFNGLBINDSAMPLERPROC, __glewBindSampler, "glBindSampler" ) \
	X( PFNGLSAMPLERPARAMETERIPROC, __glewSamplerParameteri, "glSamplerParameteri" ) \
	X( PFNGLBINDIMAGETEXTUREPROC, __glewBindImageTexture, "glBindImageTexture" ) \
	X( PFNGLMEMORYBARRIERPROC, __glewMemoryBarrier, "glMemoryBarrier" ) \
	X( PFNGLTEXPAGECOMMITMENTARBPROC, __glewTexPageCommitmentARB, "glTexPageCommitmentARB" ) \
	X( PFNGLGETQUERYOBJECTUI64VPROC, __glewGetQueryObjectui64v, "glGetQueryObjectui64v" ) \
	X( PFNGLBINDBUFFERBASEPROC, __glewBindBufferBase, "glBindBufferBase" ) \
	X( PFNGLBINDVERTEXARRAYPROC, __glewBindVertexArray, "glBindVertexArray" ) \
	X( PFNGLBUFFERSTORAGEMEMEXTPROC, __glewBufferStorageMemEXT, "glBufferStorageMemEXT" ) \
	X( PFNGLCREATEMEMORYOBJECTSEXTPROC, __glewCreateMemoryObjectsEXT, "glCreateMemoryObjectsEXT" ) \
	X( PFNGLDELETEMEMORYOBJECTSEXTPROC, __glewDeleteMemoryObjectsEXT, "glDeleteMemoryObjectsEXT" ) \
	X( PFNGLGETUNSIGNEDBYTEVEXTPROC, __glewGetUnsignedBytevEXT, "glGetUnsignedBytevEXT" ) \
	X( PFNGLMEMORYOBJECTPARAMETERIVEXTPROC, __glewMemoryObjectParameterivEXT, "glMemoryObjectParameterivEXT" ) \
	X( PFNGLTEXSTORAGEMEM2DEXTPROC, __glewTexStorageMem2DEXT, "glTexStorageMem2DEXT" ) \
	X( PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC, __glewImportMemoryWin32HandleEXT, "glImportMemoryWin32HandleEXT" ) \
	X( PFNGLDELETESEMAPHORESEXTPROC, __glewDeleteSemaphoresEXT, "glDeleteSemaphoresEXT" ) \
	X( PFNGLGENSEMAPHORESEXTPROC, __glewGenSemaphoresEXT, "glGenSemaphoresEXT" ) \
	X( PFNGLSEMAPHOREPARAMETERUI64VEXTPROC, __glewSemaphoreParameterui64vEXT, "glSemaphoreParameterui64vEXT" ) \
	X( PFNGLSIGNALSEMAPHOREEXTPROC, __glewSignalSemaphoreEXT, "glSignalSemaphoreEXT" ) \
	X( PFNGLWAITSEMAPHOREEXTPROC, __glewWaitSemaphoreEXT, "glWaitSemaphoreEXT" ) \
	X( PFNGLIMPORTSEMAPHOREWIN32HANDLEEXTPROC, __glewImportSemaphoreWin32HandleEXT, "glImportSemaphoreWin32HandleEXT" ) \
	X( PFNGLDEBUGMESSAGECALLBACKPROC, __glewDebugMessageCallback, "glDebugMessageCallback" ) \
	X( PFNWGLCREATECONTEXTATTRIBSARBPROC, __wglewCreateContextAttribsARB, "wglCreateContextAttribsARB" ) \
	X( PFNWGLSWAPINTERVALEXTPROC, __wglewSwapIntervalEXT, "wglSwapIntervalEXT" )
#define X( TYPE, VAR, NAME ) TYPE VAR;
extern "C" { HD_FUNCTIONS( X ) GLboolean __GLEW_ARB_sparse_texture, __GLEW_EXT_memory_object_win32, __GLEW_EXT_semaphore_win32; GLboolean glewExperimental; }
#undef X

static void* find( const char* name )
{
	void* p = (void*)wglGetProcAddress( name );
	return (intptr_t)p > 3 || (intptr_t)p < -1 ? p : (void*)GetProcAddress( GetModuleHandleA( "opengl32.dll" ), name );
}
GLenum glewInit()
{
#define X( TYPE, VAR, NAME ) VAR = (TYPE)find( NAME );
	HD_FUNCTIONS( X )
#undef X
	if ( !__glewGetStringi ) return GLEW_OK; // (an old context: it only makes the new one)
	GLint n = 0;
	glGetIntegerv( GL_NUM_EXTENSIONS, &n );
	for ( GLint i = 0; i < n; i++ ) {
		const char* e = (const char*)glGetStringi( GL_EXTENSIONS, i );
		if ( !e ) continue;
		if ( !strcmp( e, "GL_ARB_sparse_texture" ) ) __GLEW_ARB_sparse_texture = 1;
		if ( !strcmp( e, "GL_EXT_memory_object_win32" ) ) __GLEW_EXT_memory_object_win32 = 1;
		if ( !strcmp( e, "GL_EXT_semaphore_win32" ) ) __GLEW_EXT_semaphore_win32 = 1;
	}
	return GLEW_OK;
}

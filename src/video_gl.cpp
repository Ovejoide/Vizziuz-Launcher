#include "video_gl.h"
#include <SDL_opengl.h>
#include <algorithm>

namespace {

// Las funciones se piden en marcha: asi el programa no depende de ninguna biblioteca de OpenGL
struct Funciones {
    void (APIENTRY* genTextures)(GLsizei, GLuint*);
    void (APIENTRY* deleteTextures)(GLsizei, const GLuint*);
    void (APIENTRY* bindTexture)(GLenum, GLuint);
    void (APIENTRY* texImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
    void (APIENTRY* texParameteri)(GLenum, GLenum, GLint);
    void (APIENTRY* readPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
    void (APIENTRY* pixelStorei)(GLenum, GLint);
    void (APIENTRY* getIntegerv)(GLenum, GLint*);
    PFNGLGENFRAMEBUFFERSPROC genFramebuffers;
    PFNGLDELETEFRAMEBUFFERSPROC deleteFramebuffers;
    PFNGLBINDFRAMEBUFFERPROC bindFramebuffer;
    PFNGLFRAMEBUFFERTEXTURE2DPROC framebufferTexture2D;
    PFNGLFRAMEBUFFERRENDERBUFFERPROC framebufferRenderbuffer;
    PFNGLCHECKFRAMEBUFFERSTATUSPROC checkFramebufferStatus;
    PFNGLGENRENDERBUFFERSPROC genRenderbuffers;
    PFNGLDELETERENDERBUFFERSPROC deleteRenderbuffers;
    PFNGLBINDRENDERBUFFERPROC bindRenderbuffer;
    PFNGLRENDERBUFFERSTORAGEPROC renderbufferStorage;
    PFNGLBINDBUFFERPROC bindBuffer;
} gl;

template <class T> bool pedir(T& f, const char* nombre) {
    f = reinterpret_cast<T>(SDL_GL_GetProcAddress(nombre));
    return f != nullptr;
}

bool pedirTodo() {
    bool ok = true;
#define PEDIR(campo, nombre) ok = pedir(gl.campo, #nombre) && ok
    PEDIR(genTextures, glGenTextures); PEDIR(deleteTextures, glDeleteTextures); PEDIR(bindTexture, glBindTexture);
    PEDIR(texImage2D, glTexImage2D); PEDIR(texParameteri, glTexParameteri); PEDIR(readPixels, glReadPixels);
    PEDIR(pixelStorei, glPixelStorei); PEDIR(getIntegerv, glGetIntegerv);
    PEDIR(genFramebuffers, glGenFramebuffers); PEDIR(deleteFramebuffers, glDeleteFramebuffers);
    PEDIR(bindFramebuffer, glBindFramebuffer); PEDIR(framebufferTexture2D, glFramebufferTexture2D);
    PEDIR(framebufferRenderbuffer, glFramebufferRenderbuffer);
    PEDIR(checkFramebufferStatus, glCheckFramebufferStatus);
    PEDIR(genRenderbuffers, glGenRenderbuffers); PEDIR(deleteRenderbuffers, glDeleteRenderbuffers);
    PEDIR(bindRenderbuffer, glBindRenderbuffer); PEDIR(renderbufferStorage, glRenderbufferStorage);
    PEDIR(bindBuffer, glBindBuffer);
#undef PEDIR
    return ok;
}

}  // namespace

bool VideoGL::crear(const retro_hw_render_callback& pedido) {
    destruir();
    SDL_GL_ResetAttributes();
    if (pedido.context_type == RETRO_HW_CONTEXT_OPENGL_CORE) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, (int)pedido.version_major);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, (int)pedido.version_minor);
    }
    conStencil = pedido.stencil;
    ventana = SDL_CreateWindow("", 0, 0, 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (ventana) contexto = SDL_GL_CreateContext(ventana);
    SDL_GL_ResetAttributes();
    if (!contexto || !pedirTodo()) { destruir(); return false; }
    gl.genFramebuffers(1, &fbo);
    gl.genTextures(1, &color);
    gl.genRenderbuffers(1, &fondo);
    if (!tamano(640, 480)) { destruir(); return false; }
    return true;
}

bool VideoGL::tamano(int ancho, int alto) {
    if (!contexto) return false;
    activar();
    maxW = std::max(ancho, maxW);
    maxH = std::max(alto, maxH);
    gl.bindTexture(GL_TEXTURE_2D, color);
    gl.texImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, maxW, maxH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.bindTexture(GL_TEXTURE_2D, 0);
    gl.bindRenderbuffer(GL_RENDERBUFFER, fondo);
    gl.renderbufferStorage(GL_RENDERBUFFER, conStencil ? GL_DEPTH24_STENCIL8 : GL_DEPTH_COMPONENT24, maxW, maxH);
    gl.bindRenderbuffer(GL_RENDERBUFFER, 0);
    gl.bindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl.framebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    gl.framebufferRenderbuffer(GL_FRAMEBUFFER, conStencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT,
                               GL_RENDERBUFFER, fondo);
    const bool ok = gl.checkFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    gl.bindFramebuffer(GL_FRAMEBUFFER, 0);
    return ok;
}

void VideoGL::activar() {
    if (contexto) SDL_GL_MakeCurrent(ventana, contexto);
}

const uint32_t* VideoGL::leer(int ancho, int alto) {
    if (!contexto || ancho <= 0 || alto <= 0 || ancho > maxW || alto > maxH) return nullptr;
    pixeles.resize((size_t)ancho * alto);
    // El nucleo deja sus propios ajustes puestos: se guardan, se lee y se devuelven como estaban
    GLint leido = 0, paquete = 0, fila = 0, alineado = 4;
    gl.getIntegerv(GL_READ_FRAMEBUFFER_BINDING, &leido);
    gl.getIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &paquete);
    gl.getIntegerv(GL_PACK_ROW_LENGTH, &fila);
    gl.getIntegerv(GL_PACK_ALIGNMENT, &alineado);
    gl.bindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    gl.bindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    gl.pixelStorei(GL_PACK_ROW_LENGTH, 0);
    gl.pixelStorei(GL_PACK_ALIGNMENT, 4);
    gl.readPixels(0, 0, ancho, alto, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, pixeles.data());
    gl.pixelStorei(GL_PACK_ALIGNMENT, alineado);
    gl.pixelStorei(GL_PACK_ROW_LENGTH, fila);
    gl.bindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)paquete);
    gl.bindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)leido);
    return pixeles.data();
}

void VideoGL::destruir() {
    if (contexto) {
        activar();
        if (fbo) gl.deleteFramebuffers(1, &fbo);
        if (color) gl.deleteTextures(1, &color);
        if (fondo) gl.deleteRenderbuffers(1, &fondo);
        SDL_GL_MakeCurrent(ventana, nullptr);
        SDL_GL_DeleteContext(contexto);
    }
    if (ventana) SDL_DestroyWindow(ventana);
    contexto = nullptr;
    ventana = nullptr;
    fbo = color = fondo = 0;
    maxW = maxH = 0;
    pixeles.clear();
    pixeles.shrink_to_fit();
}

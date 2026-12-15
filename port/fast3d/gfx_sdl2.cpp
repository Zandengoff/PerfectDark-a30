#include <stdio.h>
#include <cstring>
#include <cstdlib>
#include <SDL.h>
#include <unistd.h>
#include <time.h>

#include "platform.h"
#include "system.h"

#include "gfx_window_manager_api.h"
#include "gfx_screen_config.h"

#if defined(MIYOO_A30)
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#ifndef GL_DEPTH_STENCIL_ATTACHMENT
#define GL_DEPTH_STENCIL_ATTACHMENT 0x821A
#endif
#ifndef GL_DEPTH24_STENCIL8_OES
#define GL_DEPTH24_STENCIL8_OES 0x88F1
#endif
#define A30_PANEL_W 480
#define A30_PANEL_H 640
#define A30_GAME_W 640
#define A30_GAME_H 480
extern "C" void controller_handheld_key(int sym, int down);
extern "C" void a30_menu_run(void);
extern "C" void port_request_exit(void);
extern "C" void savestate_request_exit_save(void);
extern "C" int handheld_power_pending(void);
#endif

#if defined(MIYOO_A30)
/* Window/context and GL object names belong to this process, never to a save
 * state written by another process. */
#define A30_SDL_NOSAVE __attribute__((section("dontsave")))
#else
#define A30_SDL_NOSAVE
#endif

static SDL_Window* wnd A30_SDL_NOSAVE;
static SDL_GLContext ctx A30_SDL_NOSAVE;
static SDL_Renderer* renderer A30_SDL_NOSAVE;
static int sdl_to_lus_table[512];
static bool vsync_enabled = true;
// OTRTODO: These are redundant. Info can be queried from SDL.
static int window_width = DESIRED_SCREEN_WIDTH;
static int window_height = DESIRED_SCREEN_HEIGHT;
static uint32_t fullscreen_flag = SDL_WINDOW_FULLSCREEN_DESKTOP;
static bool fullscreen_state;
static bool maximized_state;
static bool is_running = true;
static void (*on_fullscreen_changed_callback)(bool is_now_fullscreen);

static int target_fps = 120; // above 60 since vsync is enabled by default
static uint64_t previous_time;
static uint64_t qpc_freq;

#define FRAME_INTERVAL_US_NUMERATOR 1000000
#define FRAME_INTERVAL_US_DENOMINATOR (target_fps)

#if defined(MIYOO_A30)
static GLuint sScreenFbo A30_SDL_NOSAVE;
static GLuint sScreenTex A30_SDL_NOSAVE;
static GLuint sScreenRbo A30_SDL_NOSAVE;
static GLuint sScreenDepthRbo A30_SDL_NOSAVE;
static GLuint sScreenStencilRbo A30_SDL_NOSAVE;
static GLuint sPresentProg A30_SDL_NOSAVE;
static GLuint sPresentVbo A30_SDL_NOSAVE;
static GLuint sPresentVao A30_SDL_NOSAVE;
static GLint sPresentPosLoc A30_SDL_NOSAVE = -1;
static GLint sPresentUvLoc A30_SDL_NOSAVE = -1;
static GLint sPresentSamplerLoc A30_SDL_NOSAVE = -1;
static bool sScreenReady A30_SDL_NOSAVE;

typedef void (*a30_gen_vao_fn)(GLsizei, GLuint*);
typedef void (*a30_bind_vao_fn)(GLuint);
static a30_gen_vao_fn sGenVao A30_SDL_NOSAVE;
static a30_bind_vao_fn sBindVao A30_SDL_NOSAVE;

static void a30_gen_vao(GLsizei n, GLuint *arrays) {
    if (sGenVao != nullptr) {
        sGenVao(n, arrays);
    } else {
        for (GLsizei i = 0; i < n; ++i) {
            arrays[i] = 0;
        }
    }
}

static void a30_bind_vao(GLuint array) {
    if (sBindVao != nullptr) {
        sBindVao(array);
    }
}

static GLuint a30_compile_shader(GLenum type, const char *source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[1024] = {};
        GLsizei len = 0;
        glGetShaderInfoLog(shader, sizeof(log) - 1, &len, log);
        sysLogPrintf(LOG_ERROR, "A30 present shader compile failed: %s", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static void a30_create_screen_framebuffer(void)
{
    while (glGetError() != GL_NO_ERROR) {
    }

    glGenTextures(1, &sScreenTex);
    glBindTexture(GL_TEXTURE_2D, sScreenTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, A30_GAME_W, A30_GAME_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    bool packedOk = true;
    glGenRenderbuffers(1, &sScreenRbo);
    glBindRenderbuffer(GL_RENDERBUFFER, sScreenRbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8_OES, A30_GAME_W, A30_GAME_H);
    {
        GLint rbW = 0, rbH = 0;
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &rbW);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &rbH);
        if (glGetError() != GL_NO_ERROR || rbW < A30_GAME_W || rbH < A30_GAME_H) {
            packedOk = false;
        }
    }
    glBindRenderbuffer(GL_RENDERBUFFER, 0);

    glGenFramebuffers(1, &sScreenFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, sScreenFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sScreenTex, 0);

    if (packedOk) {
        while (glGetError() != GL_NO_ERROR) {
        }
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, sScreenRbo);
        if (glGetError() != GL_NO_ERROR) {
            packedOk = false;
        }
    }

    if (!packedOk) {
        const char *exts = (const char *)glGetString(GL_EXTENSIONS);
        const GLenum depthFormat =
            (exts != nullptr && strstr(exts, "GL_OES_depth24") != nullptr) ? (GLenum)0x81A6 : (GLenum)GL_DEPTH_COMPONENT16;
        glGenRenderbuffers(1, &sScreenDepthRbo);
        glBindRenderbuffer(GL_RENDERBUFFER, sScreenDepthRbo);
        glRenderbufferStorage(GL_RENDERBUFFER, depthFormat, A30_GAME_W, A30_GAME_H);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sScreenDepthRbo);

        glGenRenderbuffers(1, &sScreenStencilRbo);
        glBindRenderbuffer(GL_RENDERBUFFER, sScreenStencilRbo);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_STENCIL_INDEX8, A30_GAME_W, A30_GAME_H);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, sScreenStencilRbo);
    }

    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        sysLogPrintf(LOG_ERROR, "A30 screen framebuffer incomplete: 0x%x", (unsigned)status);
    } else {
        sysLogPrintf(LOG_NOTE, "A30 screen framebuffer ready (packed depth-stencil=%d)", packedOk ? 1 : 0);
    }

    glViewport(0, 0, A30_GAME_W, A30_GAME_H);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    sScreenReady = (status == GL_FRAMEBUFFER_COMPLETE);
}

static void a30_create_present_program(void)
{
    static const char *vsSrc =
        "#version 100\n"
        "attribute vec2 aPos;\n"
        "attribute vec2 aUv;\n"
        "varying vec2 vUv;\n"
        "void main() {\n"
        "    vUv = aUv;\n"
        "    gl_Position = vec4(aPos, 0.0, 1.0);\n"
        "}\n";
    static const char *fsSrc =
        "#version 100\n"
        "precision mediump float;\n"
        "varying vec2 vUv;\n"
        "uniform sampler2D s;\n"
        "void main() {\n"
        "    gl_FragColor = texture2D(s, vUv);\n"
        "}\n";

    GLuint vs = a30_compile_shader(GL_VERTEX_SHADER, vsSrc);
    GLuint fs = a30_compile_shader(GL_FRAGMENT_SHADER, fsSrc);
    if (vs == 0 || fs == 0) {
        if (vs != 0) {
            glDeleteShader(vs);
        }
        if (fs != 0) {
            glDeleteShader(fs);
        }
        return;
    }

    sPresentProg = glCreateProgram();
    glAttachShader(sPresentProg, vs);
    glAttachShader(sPresentProg, fs);
    glLinkProgram(sPresentProg);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = GL_FALSE;
    glGetProgramiv(sPresentProg, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[1024] = {};
        GLsizei len = 0;
        glGetProgramInfoLog(sPresentProg, sizeof(log) - 1, &len, log);
        sysLogPrintf(LOG_ERROR, "A30 present program link failed: %s", log);
        glDeleteProgram(sPresentProg);
        sPresentProg = 0;
        return;
    }

    sPresentPosLoc = glGetAttribLocation(sPresentProg, "aPos");
    sPresentUvLoc = glGetAttribLocation(sPresentProg, "aUv");
    sPresentSamplerLoc = glGetUniformLocation(sPresentProg, "s");

    /* A -90 degree turn onto the 480x640 portrait panel.  The uv table is the
     * one PaperBoat's A30 present pass settled on; if the picture reads
     * upside-down on the device, transpose the uv column. */
    static const GLfloat quad[] = {
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 0.0f, 0.0f,
        -1.0f,  1.0f, 1.0f, 1.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
    };

    a30_gen_vao(1, &sPresentVao);
    glGenBuffers(1, &sPresentVbo);
    a30_bind_vao(sPresentVao);
    glBindBuffer(GL_ARRAY_BUFFER, sPresentVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    if (sPresentPosLoc >= 0) {
        glEnableVertexAttribArray((GLuint)sPresentPosLoc);
        glVertexAttribPointer((GLuint)sPresentPosLoc, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), (const void *)0);
    }
    if (sPresentUvLoc >= 0) {
        glEnableVertexAttribArray((GLuint)sPresentUvLoc);
        glVertexAttribPointer((GLuint)sPresentUvLoc, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat),
                              (const void *)(2 * sizeof(GLfloat)));
    }
    a30_bind_vao(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

static GLuint sUiTex A30_SDL_NOSAVE;
static uint8_t *sUiPixels A30_SDL_NOSAVE;
static int sUiTexW A30_SDL_NOSAVE;
static int sUiTexH A30_SDL_NOSAVE;

extern "C" void a30_present_ui_surface(SDL_Surface *surface)
{
    if (surface == nullptr || surface->pixels == nullptr || sPresentProg == 0) {
        return;
    }

    const int w = surface->w;
    const int h = surface->h;
    if (sUiTex == 0) {
        glGenTextures(1, &sUiTex);
    }
    const bool newUiTexture = (sUiTexW != w || sUiTexH != h || sUiPixels == nullptr);
    if (newUiTexture) {
        free(sUiPixels);
        sUiPixels = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
        sUiTexW = w;
        sUiTexH = h;
    }
    if (sUiPixels == nullptr) {
        return;
    }

    if (SDL_MUSTLOCK(surface)) {
        SDL_LockSurface(surface);
    }
    if (surface->format->BitsPerPixel == 32) {
        const uint32_t *src = (const uint32_t *)surface->pixels;
        const int pitch = surface->pitch / 4;
        for (int y = 0; y < h; ++y) {
            const uint32_t *row = src + (size_t)y * (size_t)pitch;
            /* SDL surfaces start at the top; GL textures start at the bottom. */
            uint8_t *dst = sUiPixels + (size_t)(h - 1 - y) * (size_t)w * 4u;
            for (int x = 0; x < w; ++x) {
                const uint32_t p = row[x];
                dst[x * 4 + 0] = (uint8_t)((p >> 16) & 0xff);
                dst[x * 4 + 1] = (uint8_t)((p >> 8) & 0xff);
                dst[x * 4 + 2] = (uint8_t)(p & 0xff);
                dst[x * 4 + 3] = 0xff;
            }
        }
    } else if (surface->format->BitsPerPixel == 16) {
        const uint16_t *src = (const uint16_t *)surface->pixels;
        const int pitch = surface->pitch / 2;
        for (int y = 0; y < h; ++y) {
            const uint16_t *row = src + (size_t)y * (size_t)pitch;
            uint8_t *dst = sUiPixels + (size_t)(h - 1 - y) * (size_t)w * 4u;
            for (int x = 0; x < w; ++x) {
                const uint16_t p = row[x];
                dst[x * 4 + 0] = (uint8_t)((p >> 11) << 3);
                dst[x * 4 + 1] = (uint8_t)(((p >> 5) & 0x3f) << 2);
                dst[x * 4 + 2] = (uint8_t)((p & 0x1f) << 3);
                dst[x * 4 + 3] = 0xff;
            }
        }
    } else {
        if (SDL_MUSTLOCK(surface)) {
            SDL_UnlockSurface(surface);
        }
        return;
    }
    if (SDL_MUSTLOCK(surface)) {
        SDL_UnlockSurface(surface);
    }

    GLint prevFbo = 0, prevProgram = 0, prevBuffer = 0, prevVao = 0;
    GLint prevTexture = 0, prevActiveTexture = GL_TEXTURE0;
    GLint prevViewport[4] = { 0, 0, 0, 0 };
    const GLboolean wasDepthTest = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean wasCullFace = glIsEnabled(GL_CULL_FACE);
    const GLboolean wasBlend = glIsEnabled(GL_BLEND);
    const GLboolean wasScissor = glIsEnabled(GL_SCISSOR_TEST);

    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING_OES, &prevVao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActiveTexture);
    glGetIntegerv(GL_VIEWPORT, prevViewport);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, A30_PANEL_W, A30_PANEL_H);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);

    glUseProgram(sPresentProg);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexture);
    glBindTexture(GL_TEXTURE_2D, sUiTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (newUiTexture) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, sUiPixels);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, sUiPixels);
    }
    glUniform1i(sPresentSamplerLoc, 0);
    a30_bind_vao(sPresentVao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    a30_bind_vao((GLuint)prevVao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prevBuffer);
    glBindTexture(GL_TEXTURE_2D, (GLuint)prevTexture);
    glActiveTexture((GLenum)prevActiveTexture);
    glUseProgram((GLuint)prevProgram);
    if (wasBlend) {
        glEnable(GL_BLEND);
    }
    if (wasScissor) {
        glEnable(GL_SCISSOR_TEST);
    }
    if (wasCullFace) {
        glEnable(GL_CULL_FACE);
    }
    if (wasDepthTest) {
        glEnable(GL_DEPTH_TEST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    SDL_GL_SwapWindow(wnd);
}

static void a30_present(void)
{
    if (!sScreenReady || sPresentProg == 0) {
        return;
    }

    GLint prevFbo = 0, prevProgram = 0, prevBuffer = 0, prevVao = 0;
    GLint prevTexture = 0, prevActiveTexture = GL_TEXTURE0;
    GLint prevViewport[4] = { 0, 0, 0, 0 };
    GLint prevBlendSrc = GL_SRC_ALPHA, prevBlendDst = GL_ONE_MINUS_SRC_ALPHA;
    GLint prevBlendSrcA = GL_SRC_ALPHA, prevBlendDstA = GL_ONE_MINUS_SRC_ALPHA;
    const GLboolean wasDepthTest = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean wasCullFace = glIsEnabled(GL_CULL_FACE);
    const GLboolean wasBlend = glIsEnabled(GL_BLEND);
    const GLboolean wasScissor = glIsEnabled(GL_SCISSOR_TEST);

    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING_OES, &prevVao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActiveTexture);
    glGetIntegerv(GL_VIEWPORT, prevViewport);
    glGetIntegerv(GL_BLEND_SRC_RGB, &prevBlendSrc);
    glGetIntegerv(GL_BLEND_DST_RGB, &prevBlendDst);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &prevBlendSrcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &prevBlendDstA);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, A30_PANEL_W, A30_PANEL_H);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);

    glUseProgram(sPresentProg);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexture);
    glBindTexture(GL_TEXTURE_2D, sScreenTex);
    glUniform1i(sPresentSamplerLoc, 0);
    a30_bind_vao(sPresentVao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    a30_bind_vao((GLuint)prevVao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prevBuffer);
    glBindTexture(GL_TEXTURE_2D, (GLuint)prevTexture);
    glActiveTexture((GLenum)prevActiveTexture);
    glUseProgram((GLuint)prevProgram);
    glBlendFuncSeparate((GLenum)prevBlendSrc, (GLenum)prevBlendDst, (GLenum)prevBlendSrcA, (GLenum)prevBlendDstA);
    if (wasBlend) {
        glEnable(GL_BLEND);
    }
    if (wasScissor) {
        glEnable(GL_SCISSOR_TEST);
    }
    if (wasCullFace) {
        glEnable(GL_CULL_FACE);
    }
    if (wasDepthTest) {
        glEnable(GL_DEPTH_TEST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
}

static uint32_t gfx_sdl_get_screen_framebuffer(void)
{
    return sScreenFbo;
}

static uint32_t gfx_sdl_get_screen_texture(void)
{
    return sScreenTex;
}
#endif

static int32_t gfx_sdl_get_maximized_state(void) {
    return (int32_t)maximized_state;
}

static int32_t gfx_sdl_get_fullscreen_state(void) {
    return (int32_t)fullscreen_state;
}

static int32_t gfx_sdl_get_fullscreen_flag_mode(void) {
    return fullscreen_flag == SDL_WINDOW_FULLSCREEN_DESKTOP ? 0 : 1;
}

static void gfx_sdl_set_fullscreen_flag(int32_t mode) {
    switch (mode) {
        case 0: {
            fullscreen_flag = SDL_WINDOW_FULLSCREEN_DESKTOP;
        } break;
        case 1: {
            fullscreen_flag = SDL_WINDOW_FULLSCREEN;
        } break;
    }
}

static void set_fullscreen(bool on, bool call_callback) {
    fullscreen_state = on;
    SDL_SetWindowFullscreen(wnd, on ? fullscreen_flag : 0);
    if (call_callback && on_fullscreen_changed_callback) {
        on_fullscreen_changed_callback(on);
    }
}

static void set_maximize_window(bool on) {
	maximized_state = on;
	if (on) {
		SDL_MaximizeWindow(wnd);
	} else {
		SDL_RestoreWindow (wnd);
	}
}

static void gfx_sdl_get_active_window_refresh_rate(uint32_t* refresh_rate) {
    int display_in_use = SDL_GetWindowDisplayIndex(wnd);

    SDL_DisplayMode mode;
    SDL_GetCurrentDisplayMode(display_in_use, &mode);
    *refresh_rate = mode.refresh_rate;
}

static void gfx_sdl_init(const struct GfxWindowInitSettings *set) {
    window_width = set->width;
    window_height = set->height;

#if defined(MIYOO_A30)
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_JOYSTICK) != 0) {
        sysFatalError("Could not init SDL:\n%s", SDL_GetError());
    }
    SDL_ShowCursor(SDL_DISABLE);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 16);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);

    Uint32 a30_flags = SDL_WINDOW_SHOWN | SDL_WINDOW_OPENGL;
    if (set->fullscreen) {
        a30_flags |= SDL_WINDOW_FULLSCREEN;
        fullscreen_state = true;
    }
    wnd = SDL_CreateWindow(set->title, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                           A30_PANEL_W, A30_PANEL_H, a30_flags);
    if (wnd == nullptr) {
        sysFatalError("Could not open the A30 SDL window:\n%s", SDL_GetError());
    }
    ctx = SDL_GL_CreateContext(wnd);
    if (ctx == nullptr) {
        sysFatalError("Could not create the A30 GLES2 context:\n%s", SDL_GetError());
    }
    SDL_GL_MakeCurrent(wnd, ctx);
    SDL_GL_SetSwapInterval(1);

    window_width = set->width;
    window_height = set->height;

    const char *a30_glver_str = (const char *)glGetString(GL_VERSION);
    const char *a30_glren = (const char *)glGetString(GL_RENDERER);
    sysLogPrintf(LOG_NOTE, "A30 GLES2 context: %s / %s", a30_glren ? a30_glren : "?", a30_glver_str ? a30_glver_str : "?");

    sGenVao = (a30_gen_vao_fn)SDL_GL_GetProcAddress("glGenVertexArraysOES");
    sBindVao = (a30_bind_vao_fn)SDL_GL_GetProcAddress("glBindVertexArrayOES");

    a30_create_screen_framebuffer();
    a30_create_present_program();

    qpc_freq = SDL_GetPerformanceFrequency();
    return;
#endif

#ifdef SDL_HINT_VIDEO_HIGHDPI_DISABLED
    if (!set->allow_hidpi) {
        // HiDPI control, if available
        SDL_SetHint(SDL_HINT_VIDEO_HIGHDPI_DISABLED, "1");
#if defined(PLATFORM_WIN32) && defined(SDL_HINT_WINDOWS_DPI_AWARENESS)
        // if HiDPI is disabled, declare ourselves DPI aware to get 1:1 window size on Windows
        SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitor");
#endif
    }
#endif

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        sysFatalError("Could not init SDL:\n%s", SDL_GetError());
    }

    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    if (sysArgCheck("--debug-gl")) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);
    }

    int posX = set->x;
    int posY = set->y;
    int display_in_use = SDL_GetWindowDisplayIndex(wnd);
    if (display_in_use < 0) { // Fallback to default if out of bounds
        posX = SDL_WINDOWPOS_UNDEFINED;
        posY = SDL_WINDOWPOS_UNDEFINED;
    }

    if (set->centered) {
        SDL_DisplayMode mode = {};
        SDL_GetCurrentDisplayMode(0, &mode);
        posX = mode.w / 2 - window_width / 2;
        posY = mode.h / 2 - window_height / 2;
    }

    if (set->fullscreen_is_exclusive) {
        fullscreen_flag = SDL_WINDOW_FULLSCREEN;
    }

    // we will unhide the window once the GL context is successfully created
    Uint32 flags = SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_OPENGL;

    // if fullscreen was requested, start the window in fullscreen right away
    if (set->fullscreen) {
        flags |= fullscreen_flag;
        fullscreen_state = true;
    }

    if (set->maximized) {
        flags |= SDL_WINDOW_MAXIMIZED;
        maximized_state = true;
    }

#ifdef SDL_WINDOW_ALLOW_HIGHDPI
    if (set->allow_hidpi) {
        flags |= SDL_WINDOW_ALLOW_HIGHDPI;
    }
#endif

    // ideally we need 3.0 compat
    // if that doesn't work, try 3.2 core in case we're on mac, 2.1 compat as a last resort
    static u32 glver[][3] = {
        { 0, 0, 0                                    }, // for command line override
        { 3, 0, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY }, // 3.0: default, has all the features required
        { 4, 1, SDL_GL_CONTEXT_PROFILE_CORE          }, // 4.1core: macs only have core profile and this is the latest
        { 3, 2, SDL_GL_CONTEXT_PROFILE_CORE          }, // 3.2core: older macs will only have this at best
        { 3, 0, SDL_GL_CONTEXT_PROFILE_ES            }, // es3: don't really support ES properly, but we can try
        { 2, 1, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY }, // 2.1: absolute last resort, will still require GLSL130 as an extension
    };

    u32 verstart = 1;
    const u32 verend = sizeof(glver) / sizeof(*glver);
    const char *verstr = sysArgGetString("--gl-version");
    if (verstr && *verstr) {
        // user override
        glver[0][2] = strstr(verstr, "core") ? SDL_GL_CONTEXT_PROFILE_CORE :
            (strstr(verstr, "es") ? SDL_GL_CONTEXT_PROFILE_ES :
            SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
        sscanf(verstr, "%d.%d", &glver[0][0], &glver[0][1]);
        if (glver[0][0] >= 1 && glver[0][0] <= 4 && glver[0][1] < 9) {
            verstart = 0;
        }
    }

    ctx = NULL;
    u32 vmin = 0, vmaj = 0, vprof = SDL_GL_CONTEXT_PROFILE_COMPATIBILITY;
    const char *vprofstr = "";
    for (u32 i = verstart; i < verend && !ctx; ++i) {
        vmaj = glver[i][0];
        vmin = glver[i][1];
        vprof = glver[i][2];
        vprofstr = (vprof == SDL_GL_CONTEXT_PROFILE_CORE ? "core" :
            (vprof == SDL_GL_CONTEXT_PROFILE_ES ? "es" : ""));

        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, vmaj);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, vmin);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, vprof);

        wnd = SDL_CreateWindow(set->title, posX, posY, window_width, window_height, flags);
        if (!wnd) {
            sysLogPrintf(LOG_WARNING, "SDL: could not open SDL window for GL%d.%d%s:\n%s", vmaj, vmin, vprofstr, SDL_GetError());
            continue;
        }

        ctx = SDL_GL_CreateContext(wnd);
        if (!ctx) {
            sysLogPrintf(LOG_WARNING, "SDL: could not create GL%d.%d%s context: %s", vmaj, vmin, vprofstr, SDL_GetError());
            SDL_DestroyWindow(wnd);
            wnd = nullptr;
        }
    }

    if (!wnd || !ctx) {
        sysFatalError("Could not open SDL window with an OpenGL context of any supported version:\n%s", SDL_GetError());
    } else {
        sysLogPrintf(LOG_NOTE, "SDL: created GL%d.%d%s context", vmaj, vmin, vprofstr);
    }

    SDL_GL_MakeCurrent(wnd, ctx);
    SDL_GL_SetSwapInterval(1);

    SDL_ShowWindow(wnd);

    qpc_freq = SDL_GetPerformanceFrequency();
}

static void gfx_sdl_close(void) {
    is_running = false;
}

static void gfx_sdl_set_fullscreen_changed_callback(void (*on_fullscreen_changed)(bool is_now_fullscreen)) {
    on_fullscreen_changed_callback = on_fullscreen_changed;
}

static void gfx_sdl_set_fullscreen(bool enable) {
    set_fullscreen(enable, true);
}

static void gfx_sdl_set_fullscreen_exclusive(bool enable) {
    const uint32_t newflag = enable ? SDL_WINDOW_FULLSCREEN : SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (fullscreen_flag != newflag) {
        fullscreen_flag = newflag;
        // reset fullscreen to take new value into account if it already is in fullscreen
        if (fullscreen_state) {
            fullscreen_state = false;
            set_fullscreen(enable, true);
        }
    }
}

static void gfx_sdl_set_maximize_window(bool enable) {
    set_maximize_window(enable);
}

static void gfx_sdl_set_cursor_visibility(bool visible) {
    if (visible) {
        SDL_ShowCursor(SDL_ENABLE);
    } else {
        SDL_ShowCursor(SDL_DISABLE);
    }
}

static void get_centered_positions_native(int32_t width, int32_t height, int32_t *posX, int32_t *posY) {
    const int disp_idx = SDL_GetWindowDisplayIndex(wnd);
    SDL_DisplayMode mode = {};
    SDL_GetDesktopDisplayMode(disp_idx, &mode);
    *posX = mode.w / 2 - width / 2;
    *posY = mode.h / 2 - height / 2;
}

static void gfx_sdl_get_centered_positions(int32_t width, int32_t height, int32_t *posX, int32_t *posY) {
    const int disp_idx = SDL_GetWindowDisplayIndex(wnd);
    SDL_DisplayMode mode = {};
    SDL_GetCurrentDisplayMode(disp_idx, &mode);
    *posX = mode.w / 2 - width / 2;
    *posY = mode.h / 2 - height / 2;
}

static void gfx_sdl_set_closest_resolution(int32_t width, int32_t height, bool should_center) {
    const SDL_DisplayMode mode = {.w = width, .h = height};
    const int disp_idx = SDL_GetWindowDisplayIndex(wnd);
    SDL_DisplayMode closest = {};
    if (SDL_GetClosestDisplayMode(disp_idx, &mode, &closest)) {
        SDL_SetWindowDisplayMode(wnd, &closest);
        SDL_SetWindowSize(wnd, closest.w, closest.h);
        if (should_center) {
            int32_t posX = 0;
            int32_t posY = 0;
            get_centered_positions_native(closest.w, closest.h, &posX, &posY);
            SDL_SetWindowPosition(wnd, posX, posY);
        }
    }
}

static void gfx_sdl_set_dimensions(uint32_t width, uint32_t height, int32_t posX, int32_t posY) {
#if defined(MIYOO_A30)
    SDL_SetWindowSize(wnd, A30_PANEL_W, A30_PANEL_H);
#else
    SDL_SetWindowSize(wnd, width, height);
#endif
    SDL_SetWindowPosition(wnd, posX, posY);
}

static void gfx_sdl_get_dimensions(uint32_t* width, uint32_t* height, int32_t* posX, int32_t* posY) {
#if defined(MIYOO_A30)
    *width = (uint32_t)window_width;
    *height = (uint32_t)window_height;
#else
    SDL_GL_GetDrawableSize(wnd, static_cast<int*>((void*)width), static_cast<int*>((void*)height));
#endif
    SDL_GetWindowPosition(wnd, static_cast<int*>(posX), static_cast<int*>(posY));
}

static void gfx_sdl_handle_events(void) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
#if defined(MIYOO_A30)
            case SDL_KEYDOWN:
                if (event.key.keysym.sym == SDLK_ESCAPE) {
                    a30_menu_run();
                } else {
                    controller_handheld_key(event.key.keysym.sym, 1);
                }
                break;
            case SDL_KEYUP:
                controller_handheld_key(event.key.keysym.sym, 0);
                break;
            case SDL_QUIT:
                port_request_exit();
                break;
#else
            case SDL_KEYDOWN:
                if (event.key.keysym.sym == SDLK_RETURN && (event.key.keysym.mod & KMOD_ALT)) {
                    // alt-enter received, switch fullscreen state
                    set_fullscreen(!fullscreen_state, true);
                }
                break;
            case SDL_WINDOWEVENT:
                if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    SDL_GL_GetDrawableSize(wnd, &window_width, &window_height);
                    if (!fullscreen_state) {
                        maximized_state = SDL_GetWindowFlags(wnd) & SDL_WINDOW_MAXIMIZED ? true : false;
                    }
                } else if (event.window.event == SDL_WINDOWEVENT_CLOSE &&
                           event.window.windowID == SDL_GetWindowID(wnd)) {
                    // We listen specifically for main window close because closing main window
                    // on macOS does not trigger SDL_Quit.
                    exit(0);
                }
                break;
            case SDL_QUIT:
                exit(0);
                break;
#endif
        }
    }
#if defined(MIYOO_A30)
    if (handheld_power_pending()) {
        savestate_request_exit_save();
    }
#endif
}

static bool gfx_sdl_start_frame(void) {
    return true;
}

static uint64_t qpc_to_100ns(uint64_t qpc) {
    return qpc / qpc_freq * 10000000 + qpc % qpc_freq * 10000000 / qpc_freq;
}

static inline void sync_framerate_with_timer(void) {
    uint64_t t;
    t = qpc_to_100ns(SDL_GetPerformanceCounter());

    const int64_t next = previous_time + 10 * FRAME_INTERVAL_US_NUMERATOR / FRAME_INTERVAL_US_DENOMINATOR;
    int64_t left = next - t;
    // We want to exit a bit early, so we can busy-wait the rest to never miss the deadline
    left -= 15000UL;
    if (left > 0) {
        sysSleep(left);
    }

    do {
        sysCpuRelax();
        t = qpc_to_100ns(SDL_GetPerformanceCounter());
    } while ((int64_t)t < next);

    t = qpc_to_100ns(SDL_GetPerformanceCounter());
    if (left > 0 && t - next < 10000) {
        // In case it takes some time for the application to wake up after sleep,
        // or inaccurate timer,
        // don't let that slow down the framerate.
        t = next;
    }
    previous_time = t;
}

static void gfx_sdl_swap_buffers_begin(void) {
    if (target_fps) {
        sync_framerate_with_timer();
    }
#if defined(MIYOO_A30)
    a30_present();
#endif
    SDL_GL_SwapWindow(wnd);
}

static void gfx_sdl_swap_buffers_end(void) {

}

static double gfx_sdl_get_time(void) {
    return SDL_GetPerformanceCounter() / (double)qpc_freq;
}

static int32_t gfx_sdl_get_target_fps(void) {
    return target_fps;
}

static void gfx_sdl_set_target_fps(int fps) {
    target_fps = fps;
}

static bool gfx_sdl_can_disable_vsync(void) {
    return true;
}

static void *gfx_sdl_get_window_handle(void) {
    return (void *)wnd;
}

static void gfx_sdl_set_window_title(const char *title) {
    SDL_SetWindowTitle(wnd, title);
}

static int gfx_sdl_get_swap_interval(void) {
    return SDL_GL_GetSwapInterval();
}

static bool gfx_sdl_set_swap_interval(int interval) {
    const bool success = SDL_GL_SetSwapInterval(interval) >= 0;
    vsync_enabled = success && (interval != 0);
    if (!success) {
        sysLogPrintf(LOG_WARNING, "SDL: failed to set vsync %d: %s", interval, SDL_GetError());
    }
    return success;
}

int gfx_sdl_get_display_mode(int modenum, int *out_w, int *out_h) {
    const int display_in_use = SDL_GetWindowDisplayIndex(wnd);
    SDL_DisplayMode sdlmode;
    if (SDL_GetDisplayMode(display_in_use, modenum, &sdlmode) == 0) {
        *out_w = sdlmode.w;
        *out_h = sdlmode.h;
        return 1;
    }
    return 0;
}

int gfx_sdl_get_current_display_mode(int *out_w, int *out_h) {
    const int display_in_use = SDL_GetWindowDisplayIndex(wnd);
    SDL_DisplayMode sdlmode;
    if (SDL_GetCurrentDisplayMode(display_in_use, &sdlmode) == 0) {
        *out_w = sdlmode.w;
        *out_h = sdlmode.h;
        return 1;
    }
    return 0;
}

int gfx_sdl_get_num_display_modes(void) {
    const int display_in_use = SDL_GetWindowDisplayIndex(wnd);
    return SDL_GetNumDisplayModes(display_in_use);
}

struct GfxWindowManagerAPI gfx_sdl = {
    gfx_sdl_init,
    gfx_sdl_close,
    gfx_sdl_get_display_mode,
    gfx_sdl_get_current_display_mode,
    gfx_sdl_get_num_display_modes,
    gfx_sdl_get_fullscreen_state,
    gfx_sdl_set_fullscreen_changed_callback,
    gfx_sdl_set_fullscreen,
    gfx_sdl_set_fullscreen_exclusive,
    gfx_sdl_set_fullscreen_flag,
    gfx_sdl_get_fullscreen_flag_mode,
    gfx_sdl_get_maximized_state,
    gfx_sdl_set_maximize_window,
    gfx_sdl_get_active_window_refresh_rate,
    gfx_sdl_set_cursor_visibility,
    gfx_sdl_set_closest_resolution,
    gfx_sdl_set_dimensions,
    gfx_sdl_get_dimensions,
    gfx_sdl_get_centered_positions,
    gfx_sdl_handle_events,
    gfx_sdl_start_frame,
    gfx_sdl_swap_buffers_begin,
    gfx_sdl_swap_buffers_end,
    gfx_sdl_get_time,
    gfx_sdl_get_target_fps,
    gfx_sdl_set_target_fps,
    gfx_sdl_can_disable_vsync,
    gfx_sdl_get_window_handle,
    gfx_sdl_set_window_title,
    gfx_sdl_get_swap_interval,
    gfx_sdl_set_swap_interval,
#if defined(MIYOO_A30)
    gfx_sdl_get_screen_framebuffer,
    gfx_sdl_get_screen_texture,
#else
    nullptr,
    nullptr,
#endif
};

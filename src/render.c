/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * render.c
 *
 * Everything that talks to OpenGL.
 */

#include "render.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <math.h>
#include <stddef.h>

#include "matrix.h"

#ifndef APIENTRY
#define APIENTRY
#endif

/* OpenGL functions are found when running, as Windows only links to very old
 * ones and Android has a different library. */
#define GL_FUNCTIONS                                                                        \
    X(void, ActiveTexture, (GLenum))                                                        \
    X(void, AttachShader, (GLuint, GLuint))                                                 \
    X(void, BindBuffer, (GLenum, GLuint))                                                   \
    X(void, BindFramebuffer, (GLenum, GLuint))                                              \
    X(void, BindRenderbuffer, (GLenum, GLuint))                                             \
    X(void, BindTexture, (GLenum, GLuint))                                                  \
    X(void, BindVertexArray, (GLuint))                                                      \
    X(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum))                            \
    X(void, BufferData, (GLenum, GLsizeiptr, const void *, GLenum))                         \
    X(GLenum, CheckFramebufferStatus, (GLenum))                                             \
    X(void, Clear, (GLbitfield))                                                            \
    X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))                               \
    X(void, CompileShader, (GLuint))                                                        \
    X(GLuint, CreateProgram, (void))                                                        \
    X(GLuint, CreateShader, (GLenum))                                                       \
    X(void, DeleteShader, (GLuint))                                                         \
    X(void, Disable, (GLenum))                                                              \
    X(void, DrawArrays, (GLenum, GLint, GLsizei))                                           \
    X(void, DrawBuffers, (GLsizei, const GLenum *))                                         \
    X(void, DrawElements, (GLenum, GLsizei, GLenum, const void *))                          \
    X(void, Enable, (GLenum))                                                               \
    X(void, EnableVertexAttribArray, (GLuint))                                              \
    X(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))                      \
    X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))                  \
    X(void, GenBuffers, (GLsizei, GLuint *))                                                \
    X(void, GenFramebuffers, (GLsizei, GLuint *))                                           \
    X(void, GenRenderbuffers, (GLsizei, GLuint *))                                          \
    X(void, GenTextures, (GLsizei, GLuint *))                                               \
    X(void, GenVertexArrays, (GLsizei, GLuint *))                                           \
    X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, char *))                        \
    X(void, GetProgramiv, (GLuint, GLenum, GLint *))                                        \
    X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *))                         \
    X(void, GetShaderiv, (GLuint, GLenum, GLint *))                                         \
    X(GLint, GetUniformLocation, (GLuint, const char *))                                    \
    X(void, LinkProgram, (GLuint))                                                          \
    X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *))           \
    X(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei))                        \
    X(void, ShaderSource, (GLuint, GLsizei, const char *const *, const GLint *))            \
    X(void, TexImage2D,                                                                     \
      (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *))        \
    X(void, TexParameteri, (GLenum, GLenum, GLint))                                         \
    X(void, TexSubImage2D,                                                                  \
      (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *))        \
    X(void, Uniform1f, (GLint, GLfloat))                                                    \
    X(void, Uniform1i, (GLint, GLint))                                                      \
    X(void, Uniform2f, (GLint, GLfloat, GLfloat))                                           \
    X(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat))                                  \
    X(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))                         \
    X(void, UniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat *))                 \
    X(void, UseProgram, (GLuint))                                                           \
    X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
    X(void, Viewport, (GLint, GLint, GLsizei, GLsizei))

static struct {
#define X(type, name, args) type(APIENTRY *name) args;
    GL_FUNCTIONS
#undef X
} gl;

/* kinds of OpenGL to try, best first */
typedef struct {
    int profile, major, minor;
    const char *shader_start;
} gl_version;

static const gl_version desktop_gl = {SDL_GL_CONTEXT_PROFILE_CORE, 3, 3, "#version 330 core\n"};
static const gl_version mobile_gl = {SDL_GL_CONTEXT_PROFILE_ES, 3, 0,
                                     "#version 300 es\nprecision highp float;\n"};

/* The models. Lighting is worked out relative to the viewer. Only even scaling
 * is used, so the same matrix turns normals. */
static const char model_vertex_shader[] =
    "layout(location = 0) in vec3 position;\n"
    "layout(location = 1) in vec3 normal;\n"
    "uniform mat4 matrix;\n"
    "uniform mat4 view;\n"
    "out vec3 place;\n"
    "out vec3 facing;\n"
    "void main() {\n"
    "    gl_Position = matrix * vec4(position, 1.0);\n"
    "    place = vec3(view * vec4(position, 1.0));\n"
    "    facing = mat3(view) * normal;\n"
    "}\n";
static const char model_fragment_shader[] =
    "uniform vec3 color;\n"
    "uniform int style;\n"    /* render_style_type */
    "uniform int material;\n" /* render_material_type */
    "uniform vec3 sun;\n"
    "uniform int lamps;\n"
    "uniform vec4 lamp_place[5];\n" /* w is how far it reaches */
    "uniform vec3 lamp_color[5];\n"
    "in vec3 place;\n"
    "in vec3 facing;\n"
    "layout(location = 0) out vec4 result;\n"
    "layout(location = 1) out vec4 glow;\n" /* only used by the neon style */
    "\n"
    "vec3 night(vec3 normal, vec3 eye) {\n"
    "    vec3 light = vec3(0.0);\n"
    "    for (int i = 0; i < lamps; i++) {\n"
    "        vec3 to_lamp = lamp_place[i].xyz - place;\n"
    "        float away = length(to_lamp) / lamp_place[i].w;\n"
    "        float angle = max(dot(normal, normalize(to_lamp)), 0.0);\n"
    "        light += lamp_color[i] * (0.25 + 0.75 * angle) / (1.0 + 6.0 * away * away);\n"
    "    }\n"
    "    if (material == 3) return color * light / (1.0 + 1.5 * light);\n" /* no bright spots */
    "    if (material == 2) return color * (0.55 + 0.45 * max(dot(normal, eye), 0.0));\n"
    "    return color + mix(color, vec3(1.0), 0.3) * light * 0.6;\n"
    "}\n"
    "\n"
    "void main() {\n"
    "    vec3 light = color;\n"
    "    if (style != 0 && material != 0) {\n"
    "        vec3 eye = normalize(vec3(0.0, 0.0, 2.5) - place);\n"
    "        vec3 normal = normalize(facing);\n"
    "        if (dot(normal, eye) < 0.0) normal = -normal;\n" /* seen from inside */
    "        if (style == 4) {\n"
    "            light = material == 1 ? color : night(normal, eye);\n"
    "        } else if (style == 3) {\n"
    "            light = night(normal, eye);\n"
    "        } else {\n"
    "            float amount = dot(normal, sun) * 0.5 + 0.5;\n"
    "            light = color * min(mix(0.4, 1.18, amount * amount), 1.0);\n"
    "            if (style == 2) {\n"
    "                float shine = max(dot(normal, normalize(sun + eye)), 0.0);\n"
    "                float edge = 1.0 - max(dot(normal, eye), 0.0);\n"
    "                light += vec3(0.55) * pow(shine, 50.0);\n"
    "                if (material == 2) light += (color * 0.5 + 0.1) * pow(edge, 3.0);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "    float haze = 1.0;\n"
    "    if (style == 4 && material == 1) haze = 0.0;\n" /* walls keep the game's own colors */
    "    if (style == 4 && material == 2) haze = 0.25;\n"
    "    result = vec4(light, haze);\n"
    "    glow = vec4(material == 1 ? color : vec3(0.0), 1.0);\n"
    "}\n";

/* The 2D screen. The corners come from the vertex number. */
static const char picture_vertex_shader[] =
    "uniform mat4 matrix;\n"
    "out vec2 place;\n"
    "void main() {\n"
    "    place = vec2(gl_VertexID % 2, gl_VertexID / 2);\n"
    "    gl_Position = matrix * vec4(place.x, -place.y, 0.0, 1.0);\n"
    "}\n";
static const char picture_fragment_shader[] =
    "uniform sampler2D picture;\n"
    "uniform float opaque;\n" /* 1 if it has no transparency */
    "in vec2 place;\n"
    "out vec4 result;\n"
    "void main() {\n"
    "    vec4 color = texture(picture, place);\n"
    "    result = vec4(color.rgb, max(color.a, opaque));\n"
    "}\n";

/* how far lamps shine, in the game's pixels */
#define LAMPREACH 60.0

/* These three cover the whole screen, or a small copy of it. "place" is 0 to 1. */
static const char cover_vertex_shader[] =
    "out vec2 place;\n"
    "void main() {\n"
    "    place = vec2(gl_VertexID % 2, gl_VertexID / 2);\n"
    "    gl_Position = vec4(place * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";
/* shrinks by four, using every pixel so that thin walls don't flicker */
static const char shrink_fragment_shader[] =
    "uniform sampler2D picture;\n"
    "uniform vec2 offset;\n" /* one pixel of the large picture */
    "in vec2 place;\n"
    "out vec4 result;\n"
    "void main() {\n"
    "    result = 0.25 * (texture(picture, place + offset * vec2(-1.0, -1.0))\n"
    "                   + texture(picture, place + offset * vec2( 1.0, -1.0))\n"
    "                   + texture(picture, place + offset * vec2(-1.0,  1.0))\n"
    "                   + texture(picture, place + offset * vec2( 1.0,  1.0)));\n"
    "}\n";
/* blurs in one direction */
static const char blur_fragment_shader[] =
    "uniform sampler2D picture;\n"
    "uniform vec2 offset;\n" /* between samples */
    "in vec2 place;\n"
    "out vec4 result;\n"
    "void main() {\n"
    "    vec3 total = vec3(0.0);\n"
    "    float weights = 0.0;\n"
    "    for (int i = -6; i <= 6; i++) {\n"
    "        float weight = exp(-float(i * i) / 14.0);\n"
    "        total += texture(picture, place + offset * float(i)).rgb * weight;\n"
    "        weights += weight;\n"
    "    }\n"
    "    result = vec4(total / weights, 1.0);\n"
    "}\n";
/* Puts the scene on the screen with its glow. The scene's alpha is how much glow
 * to add. A little noise hides the steps between dark colors. */
static const char combine_fragment_shader[] =
    "uniform sampler2D picture;\n"
    "uniform sampler2D near_glow;\n"
    "uniform sampler2D wide_glow;\n"
    "uniform float strength;\n"
    "in vec2 place;\n"
    "out vec4 result;\n"
    "void main() {\n"
    "    vec3 glow = texture(near_glow, place).rgb * 0.4 + texture(wide_glow, place).rgb * 3.6;\n"
    "    glow *= strength;\n"
    "    glow /= 1.0 + 0.8 * max(glow.r, max(glow.g, glow.b));\n" /* no washed out walls */
    "    vec4 scene = texture(picture, place);\n"
    "    float noise = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - "
    "0.5;\n"
    "    result = vec4(scene.rgb + glow * scene.a + noise / 255.0, 1.0);\n"
    "}\n";

static SDL_GLContext context;
static matrix projection;

static GLuint model_program, picture_program;
static GLint model_matrix, model_view, model_color, picture_matrix, picture_opaque;
static GLint model_style, model_material, model_sun;
static GLint model_lamps, model_lamp_place, model_lamp_color;
static int lamps = 0;
static GLuint model_array, picture_array;
static GLuint picture_texture;
static int picture_w = 0, picture_h = 0;

/* pictures for the neon style, made when first needed */
#define GLOWSHRINK 4
enum { SCENE, WALLS, NEAR_GLOW, WIDE_GLOW, SPARE, MAX_LAYERS };
static GLuint layers[MAX_LAYERS];
static GLuint scene_buffer, scene_depth, layer_buffer;
static GLuint shrink_program, blur_program, combine_program;
static GLint shrink_offset, blur_offset, combine_strength;
static int layers_w = 0, layers_h = 0;
static bool layers_work = false;
static bool glowing = false; /* drawing this frame into the pictures */
static int screen_w, screen_h;

/*-- Setup -------------------------------------------------------------------*/
static bool load_functions(void) {
#define X(type, name, args)                                             \
    gl.name = (type(APIENTRY *) args)SDL_GL_GetProcAddress("gl" #name); \
    if (gl.name == NULL) return SDL_SetError("OpenGL has no gl" #name);
    GL_FUNCTIONS
#undef X
    return true;
}

static GLuint compile_shader(GLenum type, const char *start, const char *source) {
    const char *parts[2];
    char message[512] = "";
    GLuint shader = gl.CreateShader(type);
    GLint ok = 0;

    parts[0] = start;
    parts[1] = source;
    gl.ShaderSource(shader, 2, parts, NULL);
    gl.CompileShader(shader);
    gl.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        gl.GetShaderInfoLog(shader, sizeof(message), NULL, message);
        SDL_SetError("Shader does not compile: %s", message);
        return 0;
    }
    return shader;
}

static GLuint build_program(const char *start, const char *vertex_source,
                            const char *fragment_source) {
    char message[512] = "";
    GLuint program, vert, frag;
    GLint ok = 0;

    vert = compile_shader(GL_VERTEX_SHADER, start, vertex_source);
    if (vert == 0) return 0;
    frag = compile_shader(GL_FRAGMENT_SHADER, start, fragment_source);
    if (frag == 0) return 0;

    program = gl.CreateProgram();
    gl.AttachShader(program, vert);
    gl.AttachShader(program, frag);
    gl.LinkProgram(program);
    gl.DeleteShader(vert);
    gl.DeleteShader(frag);
    gl.GetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        gl.GetProgramInfoLog(program, sizeof(message), NULL, message);
        SDL_SetError("Shaders do not link: %s", message);
        return 0;
    }
    return program;
}

static bool setup(const gl_version *version) {
    if (!load_functions()) return false;

    model_program =
        build_program(version->shader_start, model_vertex_shader, model_fragment_shader);
    if (model_program == 0) return false;
    model_matrix = gl.GetUniformLocation(model_program, "matrix");
    model_view = gl.GetUniformLocation(model_program, "view");
    model_color = gl.GetUniformLocation(model_program, "color");
    model_style = gl.GetUniformLocation(model_program, "style");
    model_material = gl.GetUniformLocation(model_program, "material");
    model_sun = gl.GetUniformLocation(model_program, "sun");
    model_lamps = gl.GetUniformLocation(model_program, "lamps");
    model_lamp_place = gl.GetUniformLocation(model_program, "lamp_place");
    model_lamp_color = gl.GetUniformLocation(model_program, "lamp_color");

    picture_program =
        build_program(version->shader_start, picture_vertex_shader, picture_fragment_shader);
    if (picture_program == 0) return false;
    picture_matrix = gl.GetUniformLocation(picture_program, "matrix");
    picture_opaque = gl.GetUniformLocation(picture_program, "opaque");
    gl.UseProgram(picture_program);
    gl.Uniform1i(gl.GetUniformLocation(picture_program, "picture"), 0);

    shrink_program =
        build_program(version->shader_start, cover_vertex_shader, shrink_fragment_shader);
    blur_program = build_program(version->shader_start, cover_vertex_shader, blur_fragment_shader);
    combine_program =
        build_program(version->shader_start, cover_vertex_shader, combine_fragment_shader);
    if (shrink_program == 0 || blur_program == 0 || combine_program == 0) return false;
    shrink_offset = gl.GetUniformLocation(shrink_program, "offset");
    blur_offset = gl.GetUniformLocation(blur_program, "offset");
    combine_strength = gl.GetUniformLocation(combine_program, "strength");
    gl.UseProgram(combine_program);
    gl.Uniform1i(gl.GetUniformLocation(combine_program, "picture"), 0);
    gl.Uniform1i(gl.GetUniformLocation(combine_program, "near_glow"), 1);
    gl.Uniform1i(gl.GetUniformLocation(combine_program, "wide_glow"), 2);

    gl.GenVertexArrays(1, &model_array);
    gl.GenVertexArrays(1, &picture_array);

    gl.ActiveTexture(GL_TEXTURE0);
    gl.GenTextures(1, &picture_texture);
    gl.BindTexture(GL_TEXTURE_2D, picture_texture);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);

    gl.Enable(GL_DEPTH_TEST);
    gl.ClearColor(0, 0, 0, 1);
    return true;
}

SDL_Window *render_create_window(const char *title, int w, int h, SDL_WindowFlags flags) {
    const gl_version *versions[2] = {&desktop_gl, &mobile_gl};
    char error[600] = "";
    SDL_Window *window;
    int i;

#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_EMSCRIPTEN)
    versions[0] = &mobile_gl;
#else
    /* to try the Android drawing on a desktop */
    if (SDL_getenv("PACIFI3D_GLES") != NULL) versions[0] = &mobile_gl;
#endif

    for (i = 0; i < 2; i++) {
        if (i > 0 && versions[i] == versions[0]) break;

        SDL_GL_ResetAttributes();
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, versions[i]->profile);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, versions[i]->major);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, versions[i]->minor);
        SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 5);
        SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 5);
        SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 5);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

        window = SDL_CreateWindow(title, w, h, flags | SDL_WINDOW_OPENGL);
        if (window != NULL) {
            context = SDL_GL_CreateContext(window);
            if (context != NULL && setup(versions[i])) return window;
        }

        /* the first reason is the most useful */
        if (i == 0) SDL_strlcpy(error, SDL_GetError(), sizeof(error));
        render_shutdown();
        if (window != NULL) SDL_DestroyWindow(window);
    }
    SDL_SetError("%s", error);
    return NULL;
}

void render_shutdown(void) {
    if (context != NULL) SDL_GL_DestroyContext(context);
    context = NULL;
}

void render_resize(int w, int h) {
    double ratio = (double)w / (double)h;
    double top = tan(30.0 * SDL_PI_D / 180.0); /* 60 degree field of view */

    /* see further up and down on a tall screen, rather than lose the sides */
    if (ratio < RENDER_MINRATIO) top *= RENDER_MINRATIO / ratio;

    screen_w = w;
    screen_h = h;
    gl.Viewport(0, 0, w, h);
    matrix_frustum(&projection, -top * ratio, top * ratio, -top, top, 1.0, 8192.0);
    /* move everything back a little */
    projection.m[12] -= 2.5 * projection.m[8];
    projection.m[13] -= 2.5 * projection.m[9];
    projection.m[14] -= 2.5 * projection.m[10];
    projection.m[15] -= 2.5 * projection.m[11];
}

void render_upload(const vertex *vertices, int vertex_count, const Uint32 *indices,
                   int index_count) {
    GLuint buffers[2];

    gl.BindVertexArray(model_array);
    gl.GenBuffers(2, buffers);
    gl.BindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    gl.BufferData(GL_ARRAY_BUFFER, vertex_count * sizeof(vertex), vertices, GL_STATIC_DRAW);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
    gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, index_count * sizeof(Uint32), indices, GL_STATIC_DRAW);

    gl.EnableVertexAttribArray(0);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(vertex),
                           (const void *)offsetof(vertex, pos));
    gl.EnableVertexAttribArray(1);
    gl.VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(vertex),
                           (const void *)offsetof(vertex, normal));
}

/*-- Drawing -----------------------------------------------------------------*/
/* OpenGL ES only has single precision */
static void send_matrix(GLint place, const matrix *m) {
    GLfloat single[16];
    int i;

    for (i = 0; i < 16; i++) single[i] = m->m[i];
    gl.UniformMatrix4fv(place, 1, GL_FALSE, single);
}

/* get the neon style's pictures ready for this size of window */
static bool prepare_layers(void) {
    static const GLenum both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    int i;

    if (layers_w == screen_w && layers_h == screen_h) return layers_work;
    layers_w = screen_w;
    layers_h = screen_h;

    if (scene_buffer == 0) {
        gl.GenTextures(MAX_LAYERS, layers);
        gl.GenRenderbuffers(1, &scene_depth);
        gl.GenFramebuffers(1, &scene_buffer);
        gl.GenFramebuffers(1, &layer_buffer);
    }
    for (i = 0; i < MAX_LAYERS; i++) {
        int shrink = i <= WALLS ? 1 : GLOWSHRINK;

        gl.BindTexture(GL_TEXTURE_2D, layers[i]);
        /* the glow is made much brighter later, so needs finer steps */
        gl.TexImage2D(GL_TEXTURE_2D, 0, shrink == 1 ? GL_RGBA8 : GL_RGB10_A2,
                      SDL_max(1, screen_w / shrink), SDL_max(1, screen_h / shrink), 0, GL_RGBA,
                      shrink == 1 ? GL_UNSIGNED_BYTE : GL_UNSIGNED_INT_2_10_10_10_REV, NULL);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    gl.BindRenderbuffer(GL_RENDERBUFFER, scene_depth);
    gl.RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, screen_w, screen_h);

    gl.BindFramebuffer(GL_FRAMEBUFFER, scene_buffer);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, both[0], GL_TEXTURE_2D, layers[SCENE], 0);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, both[1], GL_TEXTURE_2D, layers[WALLS], 0);
    gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, scene_depth);
    gl.DrawBuffers(2, both);
    layers_work = gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    return layers_work;
}

/* run the current program over a whole small picture */
static void draw_layer(int from, int to) {
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, layers[to], 0);
    gl.BindTexture(GL_TEXTURE_2D, layers[from]);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static void blur_layer(int from, int to, double pixels) {
    gl.Uniform2f(blur_offset, pixels / (layers_w / GLOWSHRINK), 0.0);
    draw_layer(from, SPARE);
    gl.Uniform2f(blur_offset, 0.0, pixels / (layers_h / GLOWSHRINK));
    draw_layer(SPARE, to);
}

void render_finish(double glow, double reach) {
    double spread;

    if (!glowing) return;
    glowing = false;

    /* the same size of glow in any window */
    spread = reach * screen_h / 1400.0;

    gl.Disable(GL_DEPTH_TEST);
    gl.BindVertexArray(picture_array);
    gl.BindFramebuffer(GL_FRAMEBUFFER, layer_buffer);
    gl.Viewport(0, 0, SDL_max(1, screen_w / GLOWSHRINK), SDL_max(1, screen_h / GLOWSHRINK));

    gl.UseProgram(shrink_program);
    gl.Uniform2f(shrink_offset, 1.0 / screen_w, 1.0 / screen_h);
    draw_layer(WALLS, WIDE_GLOW);
    gl.UseProgram(blur_program);
    blur_layer(WIDE_GLOW, NEAR_GLOW, 2.5 * spread);
    blur_layer(NEAR_GLOW, WIDE_GLOW, 9.0 * spread);

    gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl.Viewport(0, 0, screen_w, screen_h);
    gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl.UseProgram(combine_program);
    gl.Uniform1f(combine_strength, glow);
    gl.ActiveTexture(GL_TEXTURE2);
    gl.BindTexture(GL_TEXTURE_2D, layers[WIDE_GLOW]);
    gl.ActiveTexture(GL_TEXTURE1);
    gl.BindTexture(GL_TEXTURE_2D, layers[NEAR_GLOW]);
    gl.ActiveTexture(GL_TEXTURE0);
    gl.BindTexture(GL_TEXTURE_2D, layers[SCENE]);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    gl.Enable(GL_DEPTH_TEST);

    /* stop reading these, as they are drawn into next time */
    gl.ActiveTexture(GL_TEXTURE2);
    gl.BindTexture(GL_TEXTURE_2D, 0);
    gl.ActiveTexture(GL_TEXTURE1);
    gl.BindTexture(GL_TEXTURE_2D, 0);
    gl.ActiveTexture(GL_TEXTURE0);
}

void render_begin(render_style_type style) {
    glowing = style == STYLE_NEON && prepare_layers();
    if (glowing) gl.BindFramebuffer(GL_FRAMEBUFFER, scene_buffer);

    gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl.UseProgram(model_program);
    gl.BindVertexArray(model_array);
    gl.Uniform1i(model_style, style);
}

void render_color(double r, double g, double b) { gl.Uniform3f(model_color, r, g, b); }

void render_material(render_material_type material) { gl.Uniform1i(model_material, material); }

void render_sun(double x, double y, double z) {
    const double *m = matrix_current()->m;
    double sx = m[0] * x + m[4] * y + m[8] * z;
    double sy = m[1] * x + m[5] * y + m[9] * z;
    double sz = m[2] * x + m[6] * y + m[10] * z;
    double length = sqrt(sx * sx + sy * sy + sz * sz);

    gl.Uniform3f(model_sun, sx / length, sy / length, sz / length);
}

void render_lamps_off(void) {
    lamps = 0;
    gl.Uniform1i(model_lamps, 0);
}

void render_lamp(double x, double y, double z, double r, double g, double b) {
    const double *m = matrix_current()->m;
    double scale = sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);

    if (lamps == MAXLAMPS) return;
    gl.Uniform4f(model_lamp_place + lamps, m[0] * x + m[4] * y + m[8] * z + m[12],
                 m[1] * x + m[5] * y + m[9] * z + m[13], m[2] * x + m[6] * y + m[10] * z + m[14],
                 LAMPREACH * scale);
    gl.Uniform3f(model_lamp_color + lamps, r, g, b);
    gl.Uniform1i(model_lamps, ++lamps);
}

double render_viewer_angle(void) {
    const double *m = matrix_current()->m;
    double x = -m[12], y = -m[13], z = 2.5 - m[14]; /* to the viewer */

    /* back through the rotation, scale does not change the angle */
    return atan2(m[4] * x + m[5] * y + m[6] * z, m[0] * x + m[1] * y + m[2] * z) * 180.0 / SDL_PI_D;
}

void render_triangles(int first_index, int index_count) {
    matrix m;

    matrix_multiply(&m, &projection, matrix_current());
    send_matrix(model_matrix, &m);
    send_matrix(model_view, matrix_current());
    gl.DrawElements(GL_TRIANGLES, index_count, GL_UNSIGNED_INT,
                    (const void *)(first_index * sizeof(Uint32)));
}

/* m takes 0,0 to 1,-1 to where it goes */
static void draw_picture(const void *pixels, int pixel_w, int pixel_h, const matrix *m,
                         bool opaque) {
    gl.BindTexture(GL_TEXTURE_2D, picture_texture);
    if (pixel_w != picture_w || pixel_h != picture_h) {
        gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pixel_w, pixel_h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                      pixels);
        picture_w = pixel_w;
        picture_h = pixel_h;
    } else {
        gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pixel_w, pixel_h, GL_RGBA, GL_UNSIGNED_BYTE,
                         pixels);
    }

    gl.UseProgram(picture_program);
    gl.BindVertexArray(picture_array);
    send_matrix(picture_matrix, m);
    gl.Uniform1f(picture_opaque, opaque ? 1.0 : 0.0);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    /* ready for more models */
    gl.UseProgram(model_program);
    gl.BindVertexArray(model_array);
}

void render_picture(const void *pixels, int pixel_w, int pixel_h, double w, double h) {
    matrix m;

    matrix_push();
    matrix_scale(w, h, 1.0);
    matrix_multiply(&m, &projection, matrix_current());
    matrix_pop();
    draw_picture(pixels, pixel_w, pixel_h, &m, true);
}

void render_overlay(const void *pixels, int pixel_w, int pixel_h, double x, double y, double w,
                    double h) {
    matrix m;

    matrix_push();
    matrix_identity();
    matrix_translate(2.0 * x / screen_w - 1.0, 1.0 - 2.0 * y / screen_h, 0.0);
    matrix_scale(2.0 * w / screen_w, 2.0 * h / screen_h, 1.0);
    m = *matrix_current();
    matrix_pop();

    gl.Disable(GL_DEPTH_TEST);
    gl.Enable(GL_BLEND);
    /* leaves the window itself opaque */
    gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    draw_picture(pixels, pixel_w, pixel_h, &m, false);
    gl.Disable(GL_BLEND);
    gl.Enable(GL_DEPTH_TEST);
}

void render_read_pixels(int w, int h, void *pixels) {
    gl.ReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
}

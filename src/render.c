/*
 * render.c
 *
 * Everything that talks to OpenGL.
 */

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <math.h>
#include <stddef.h>
#include "matrix.h"
#include "render.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#ifndef APIENTRY
#define APIENTRY
#endif

/* OpenGL functions are found when running, as Windows only links to very old
 * ones and Android has a different library. */
#define GL_FUNCTIONS \
    X(void,   ActiveTexture, (GLenum)) \
    X(void,   AttachShader, (GLuint, GLuint)) \
    X(void,   BindBuffer, (GLenum, GLuint)) \
    X(void,   BindTexture, (GLenum, GLuint)) \
    X(void,   BindVertexArray, (GLuint)) \
    X(void,   BufferData, (GLenum, GLsizeiptr, const void *, GLenum)) \
    X(void,   Clear, (GLbitfield)) \
    X(void,   ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(void,   CompileShader, (GLuint)) \
    X(GLuint, CreateProgram, (void)) \
    X(GLuint, CreateShader, (GLenum)) \
    X(void,   DeleteShader, (GLuint)) \
    X(void,   DrawArrays, (GLenum, GLint, GLsizei)) \
    X(void,   DrawElements, (GLenum, GLsizei, GLenum, const void *)) \
    X(void,   Enable, (GLenum)) \
    X(void,   EnableVertexAttribArray, (GLuint)) \
    X(void,   GenBuffers, (GLsizei, GLuint *)) \
    X(void,   GenTextures, (GLsizei, GLuint *)) \
    X(void,   GenVertexArrays, (GLsizei, GLuint *)) \
    X(void,   GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, char *)) \
    X(void,   GetProgramiv, (GLuint, GLenum, GLint *)) \
    X(void,   GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *)) \
    X(void,   GetShaderiv, (GLuint, GLenum, GLint *)) \
    X(GLint,  GetUniformLocation, (GLuint, const char *)) \
    X(void,   LinkProgram, (GLuint)) \
    X(void,   ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
    X(void,   ShaderSource, (GLuint, GLsizei, const char *const *, const GLint *)) \
    X(void,   TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    X(void,   TexParameteri, (GLenum, GLenum, GLint)) \
    X(void,   TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
    X(void,   Uniform1i, (GLint, GLint)) \
    X(void,   Uniform3f, (GLint, GLfloat, GLfloat, GLfloat)) \
    X(void,   UniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat *)) \
    X(void,   UseProgram, (GLuint)) \
    X(void,   VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
    X(void,   Viewport, (GLint, GLint, GLsizei, GLsizei))

static struct {
#define X(type, name, args) type (APIENTRY *name) args;
    GL_FUNCTIONS
#undef X
} gl;

/* kinds of OpenGL to try, best first */
typedef struct {
    int profile, major, minor;
    const char *shader_start;
} gl_version;

static const gl_version desktop_gl =
    {SDL_GL_CONTEXT_PROFILE_CORE, 3, 3, "#version 330 core\n"};
static const gl_version mobile_gl =
    {SDL_GL_CONTEXT_PROFILE_ES, 3, 0, "#version 300 es\nprecision highp float;\n"};

/* The models. Colors are flat for now. */
static const char model_vertex_shader[] =
    "layout(location = 0) in vec3 position;\n"
    "uniform mat4 matrix;\n"
    "void main() {\n"
    "    gl_Position = matrix * vec4(position, 1.0);\n"
    "}\n";
static const char model_fragment_shader[] =
    "uniform vec3 color;\n"
    "out vec4 result;\n"
    "void main() {\n"
    "    result = vec4(color, 1.0);\n"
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
    "in vec2 place;\n"
    "out vec4 result;\n"
    "void main() {\n"
    "    result = vec4(texture(picture, place).rgb, 1.0);\n"
    "}\n";

static SDL_GLContext context;
static matrix projection;

static GLuint model_program, picture_program;
static GLint model_matrix, model_color, picture_matrix;
static GLuint model_array, picture_array;
static GLuint picture_texture;
static int picture_w = 0, picture_h = 0;


/*-- Setup -------------------------------------------------------------------*/
static bool load_functions(void) {
#define X(type, name, args) \
    gl.name = (type (APIENTRY *) args) SDL_GL_GetProcAddress("gl" #name); \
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

    model_program = build_program(version->shader_start,
                                  model_vertex_shader, model_fragment_shader);
    if (model_program == 0) return false;
    model_matrix = gl.GetUniformLocation(model_program, "matrix");
    model_color = gl.GetUniformLocation(model_program, "color");

    picture_program = build_program(version->shader_start,
                                    picture_vertex_shader, picture_fragment_shader);
    if (picture_program == 0) return false;
    picture_matrix = gl.GetUniformLocation(picture_program, "matrix");
    gl.UseProgram(picture_program);
    gl.Uniform1i(gl.GetUniformLocation(picture_program, "picture"), 0);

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

#ifdef SDL_PLATFORM_ANDROID
    versions[0] = &mobile_gl;
#else
    /* to try the Android drawing on a desktop */
    if (SDL_getenv("PACIFI3D_GLES") != NULL) versions[0] = &mobile_gl;
#endif

    for (i=0; i<2; i++) {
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
    float ratio = (float) w / (float) h;
    float top = tan(30.0 * M_PI / 180.0);   /* 60 degree field of view */

    gl.Viewport(0, 0, w, h);
    matrix_frustum(&projection, -top * ratio, top * ratio, -top, top, 1.0f, 8192.0f);
    /* move everything back a little */
    projection.m[12] -= 2.5f * projection.m[8];
    projection.m[13] -= 2.5f * projection.m[9];
    projection.m[14] -= 2.5f * projection.m[10];
    projection.m[15] -= 2.5f * projection.m[11];
}


void render_upload(const vertex *vertices, int vertex_count,
                   const Uint32 *indices, int index_count) {
    GLuint buffers[2];

    gl.BindVertexArray(model_array);
    gl.GenBuffers(2, buffers);
    gl.BindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    gl.BufferData(GL_ARRAY_BUFFER, vertex_count * sizeof(vertex), vertices, GL_STATIC_DRAW);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
    gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, index_count * sizeof(Uint32), indices, GL_STATIC_DRAW);

    gl.EnableVertexAttribArray(0);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(vertex),
                           (const void *) offsetof(vertex, pos));
}


/*-- Drawing -----------------------------------------------------------------*/
void render_clear(void) {
    gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl.UseProgram(model_program);
    gl.BindVertexArray(model_array);
}


void render_color(float r, float g, float b) {
    gl.Uniform3f(model_color, r, g, b);
}


void render_triangles(int first_index, int index_count) {
    matrix m;

    matrix_multiply(&m, &projection, matrix_current());
    gl.UniformMatrix4fv(model_matrix, 1, GL_FALSE, m.m);
    gl.DrawElements(GL_TRIANGLES, index_count, GL_UNSIGNED_INT,
                    (const void *) (first_index * sizeof(Uint32)));
}


void render_picture(const void *pixels, int pixel_w, int pixel_h, float w, float h) {
    matrix m;

    if (pixel_w != picture_w || pixel_h != picture_h) {
        gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pixel_w, pixel_h, 0,
                      GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        picture_w = pixel_w;
        picture_h = pixel_h;
    } else {
        gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pixel_w, pixel_h,
                         GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    }

    matrix_push();
    matrix_scale(w, h, 1.0f);
    matrix_multiply(&m, &projection, matrix_current());
    matrix_pop();

    gl.UseProgram(picture_program);
    gl.BindVertexArray(picture_array);
    gl.UniformMatrix4fv(picture_matrix, 1, GL_FALSE, m.m);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    /* ready for more models */
    gl.UseProgram(model_program);
    gl.BindVertexArray(model_array);
}


void render_read_pixels(int w, int h, void *pixels) {
    gl.ReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
}

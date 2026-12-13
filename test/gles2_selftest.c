/*
 * gles2_selftest.c - headless OpenGL ES 2.0 self-test for the Mali-400 (lima).
 *
 * Finds the render node bound to the lima driver, creates a surfaceless
 * EGL/GBM context, renders into an off-screen framebuffer, reads the pixels
 * back, and checks them. It then times a fill-rate loop.
 *
 * It needs no development packages: the few EGL/GBM declarations it uses are
 * written out below, every GLES function is fetched with eglGetProcAddress,
 * and it links directly against libEGL.so.1 and libgbm.so.1, which the stock
 * PYNQ image ships.
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* ---- Minimal EGL declarations (Khronos EGL 1.5) ---- */
typedef void *EGLDisplay, *EGLConfig, *EGLContext, *EGLSurface;
typedef int32_t EGLint;
typedef unsigned int EGLBoolean, EGLenum;
typedef intptr_t EGLAttrib;
#define EGL_NONE                   0x3038
#define EGL_RENDERABLE_TYPE        0x3040
#define EGL_OPENGL_ES2_BIT         0x0004
#define EGL_SURFACE_TYPE           0x3033
#define EGL_CONTEXT_CLIENT_VERSION 0x3098
#define EGL_OPENGL_ES_API          0x30A0
#define EGL_PLATFORM_GBM_KHR       0x31D7
#define EGL_EXTENSIONS             0x3055
#define EGL_VENDOR                 0x3053
#define EGL_NO_CONTEXT             ((EGLContext)0)
#define EGL_NO_SURFACE             ((EGLSurface)0)
EGLDisplay eglGetPlatformDisplay(EGLenum, void *, const EGLAttrib *);
EGLBoolean eglInitialize(EGLDisplay, EGLint *, EGLint *);
EGLBoolean eglBindAPI(EGLenum);
EGLBoolean eglChooseConfig(EGLDisplay, const EGLint *, EGLConfig *, EGLint, EGLint *);
EGLContext eglCreateContext(EGLDisplay, EGLConfig, EGLContext, const EGLint *);
EGLBoolean eglMakeCurrent(EGLDisplay, EGLSurface, EGLSurface, EGLContext);
EGLBoolean eglDestroyContext(EGLDisplay, EGLContext);
EGLBoolean eglTerminate(EGLDisplay);
const char *eglQueryString(EGLDisplay, EGLint);
EGLint eglGetError(void);
void *eglGetProcAddress(const char *);

/* ---- Minimal GBM declarations ---- */
struct gbm_device;
struct gbm_device *gbm_create_device(int fd);
void gbm_device_destroy(struct gbm_device *);

/* ---- GLES 2.0 types, constants, and function pointers ---- */
typedef unsigned int GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef float GLfloat;
typedef char GLchar;
typedef unsigned char GLubyte;
#define GL_VENDOR               0x1F00
#define GL_RENDERER             0x1F01
#define GL_VERSION              0x1F02
#define GL_TEXTURE_2D           0x0DE1
#define GL_RGBA                 0x1908
#define GL_UNSIGNED_BYTE        0x1401
#define GL_FLOAT                0x1406
#define GL_FRAMEBUFFER          0x8D40
#define GL_COLOR_ATTACHMENT0    0x8CE0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_VERTEX_SHADER        0x8B31
#define GL_FRAGMENT_SHADER      0x8B30
#define GL_COMPILE_STATUS       0x8B81
#define GL_LINK_STATUS          0x8B82
#define GL_TRIANGLE_STRIP       0x0005
#define GL_COLOR_BUFFER_BIT     0x00004000
#define GL_TEXTURE_MIN_FILTER   0x2801
#define GL_NEAREST              0x2600
#define GL_NO_ERROR             0

#define GL_FUNCS(X)                                                            \
  X(const GLubyte *, glGetString, (GLenum))                                    \
  X(GLenum, glGetError, (void))                                                \
  X(void, glGenTextures, (GLsizei, GLuint *))                                  \
  X(void, glBindTexture, (GLenum, GLuint))                                     \
  X(void, glTexParameteri, (GLenum, GLenum, GLint))                            \
  X(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint,        \
                         GLenum, GLenum, const void *))                        \
  X(void, glGenFramebuffers, (GLsizei, GLuint *))                              \
  X(void, glBindFramebuffer, (GLenum, GLuint))                                 \
  X(void, glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))     \
  X(GLenum, glCheckFramebufferStatus, (GLenum))                                \
  X(GLuint, glCreateShader, (GLenum))                                          \
  X(void, glShaderSource, (GLuint, GLsizei, const GLchar *const *,             \
                           const GLint *))                                     \
  X(void, glCompileShader, (GLuint))                                           \
  X(void, glGetShaderiv, (GLuint, GLenum, GLint *))                            \
  X(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *))          \
  X(GLuint, glCreateProgram, (void))                                           \
  X(void, glAttachShader, (GLuint, GLuint))                                    \
  X(void, glBindAttribLocation, (GLuint, GLuint, const GLchar *))              \
  X(void, glLinkProgram, (GLuint))                                             \
  X(void, glGetProgramiv, (GLuint, GLenum, GLint *))                           \
  X(void, glUseProgram, (GLuint))                                              \
  X(GLint, glGetUniformLocation, (GLuint, const GLchar *))                     \
  X(void, glUniform1f, (GLint, GLfloat))                                       \
  X(void, glVertexAttribPointer, (GLuint, GLint, GLenum, unsigned char,        \
                                  GLsizei, const void *))                      \
  X(void, glEnableVertexAttribArray, (GLuint))                                 \
  X(void, glViewport, (GLint, GLint, GLsizei, GLsizei))                        \
  X(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))                  \
  X(void, glClear, (GLbitfield))                                               \
  X(void, glDrawArrays, (GLenum, GLint, GLsizei))                              \
  X(void, glReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum,       \
                         void *))                                              \
  X(void, glFinish, (void))

#define DECLARE(ret, name, args) static ret(*name) args;
GL_FUNCS(DECLARE)
#undef DECLARE

static int fail(const char *msg) {
  fprintf(stderr, "FAIL: %s (EGL error 0x%x)\n", msg, (unsigned)eglGetError());
  return 1;
}

/* Returns the path of the render node whose kernel driver is `driver`. */
static int find_render_node(const char *driver, char *out, size_t out_len) {
  DIR *d = opendir("/sys/class/drm");
  struct dirent *e;
  if (!d)
    return -1;
  while ((e = readdir(d)) != NULL) {
    char link[PATH_MAX], target[PATH_MAX];
    ssize_t n;
    const char *base;
    if (strncmp(e->d_name, "renderD", 7) != 0)
      continue;
    snprintf(link, sizeof(link), "/sys/class/drm/%s/device/driver", e->d_name);
    n = readlink(link, target, sizeof(target) - 1);
    if (n < 0)
      continue;
    target[n] = '\0';
    base = strrchr(target, '/');
    base = base ? base + 1 : target;
    if (strcmp(base, driver) == 0) {
      snprintf(out, out_len, "/dev/dri/%s", e->d_name);
      closedir(d);
      return 0;
    }
  }
  closedir(d);
  return -1;
}

static GLuint compile(GLenum type, const char *src) {
  GLuint s = glCreateShader(type);
  GLint ok = 0;
  glShaderSource(s, 1, &src, NULL);
  glCompileShader(s);
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[1024];
    glGetShaderInfoLog(s, sizeof(log), NULL, log);
    fprintf(stderr, "shader compile error: %s\n", log);
    return 0;
  }
  return s;
}

static double now_s(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec + ts.tv_nsec * 1e-9;
}

int main(void) {
  enum { W = 256, H = 256 };
  char node[PATH_MAX];
  int fd, errors = 0;
  struct gbm_device *gbm;
  EGLDisplay dpy;
  EGLConfig cfg;
  EGLContext ctx;
  EGLint major, minor, ncfg = 0;
  GLuint tex, fbo, vs, fs, prog;
  static unsigned char px[W * H * 4];

  if (find_render_node("lima", node, sizeof(node)) != 0) {
    fprintf(stderr, "FAIL: no render node is bound to the lima driver "
                    "(is lima.ko loaded?)\n");
    return 1;
  }
  fd = open(node, O_RDWR | O_CLOEXEC);
  if (fd < 0) {
    perror(node);
    return 1;
  }
  gbm = gbm_create_device(fd);
  if (!gbm)
    return fail("gbm_create_device");
  dpy = eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, gbm, NULL);
  if (!dpy || !eglInitialize(dpy, &major, &minor))
    return fail("eglInitialize");
  if (!strstr(eglQueryString(dpy, EGL_EXTENSIONS), "EGL_KHR_surfaceless_context"))
    return fail("EGL_KHR_surfaceless_context is not supported");
  eglBindAPI(EGL_OPENGL_ES_API);
  {
    const EGLint attrs[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                            EGL_SURFACE_TYPE, 0, EGL_NONE};
    if (!eglChooseConfig(dpy, attrs, &cfg, 1, &ncfg) || ncfg < 1)
      return fail("eglChooseConfig");
  }
  {
    const EGLint attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, attrs);
    if (ctx == EGL_NO_CONTEXT)
      return fail("eglCreateContext");
  }
  if (!eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx))
    return fail("eglMakeCurrent");

#define LOAD(ret, name, args)                                                  \
  name = (ret(*) args)eglGetProcAddress(#name);                                \
  if (!name)                                                                   \
    return fail("eglGetProcAddress(" #name ")");
  GL_FUNCS(LOAD)
#undef LOAD

  printf("render node : %s\n", node);
  printf("EGL         : %d.%d (%s)\n", major, minor, eglQueryString(dpy, EGL_VENDOR));
  printf("GL_VENDOR   : %s\n", glGetString(GL_VENDOR));
  printf("GL_RENDERER : %s\n", glGetString(GL_RENDERER));
  printf("GL_VERSION  : %s\n", glGetString(GL_VERSION));

  /* Off-screen render target. */
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  glGenFramebuffers(1, &fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    return fail("framebuffer incomplete");
  glViewport(0, 0, W, H);

  /* Test 1: clear to a known colour. */
  glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);

  /* Test 2: draw a quad over the left half whose red channel is a gradient
   * across x and whose green channel is fixed at 1. */
  vs = compile(GL_VERTEX_SHADER,
               "attribute vec2 pos;\n"
               "varying float u;\n"
               "void main() { u = pos.x * 0.5 + 0.5;\n"
               "  gl_Position = vec4(pos.x * 0.5 - 0.5, pos.y, 0.0, 1.0); }\n");
  fs = compile(GL_FRAGMENT_SHADER,
               "precision mediump float;\n"
               "varying float u;\n"
               "uniform float k;\n"
               "void main() { gl_FragColor = vec4(u * k, 1.0, 0.0, 1.0); }\n");
  if (!vs || !fs)
    return 1;
  prog = glCreateProgram();
  glAttachShader(prog, vs);
  glAttachShader(prog, fs);
  glBindAttribLocation(prog, 0, "pos");
  glLinkProgram(prog);
  {
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok)
      return fail("program link");
  }
  glUseProgram(prog);
  glUniform1f(glGetUniformLocation(prog, "k"), 1.0f);
  {
    static const GLfloat quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, quad);
    glEnableVertexAttribArray(0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }
  glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
  if (glGetError() != GL_NO_ERROR)
    return fail("GL error after drawing");

  /* Check: right half stays blue; left half is (gradient, 255, 0). */
  for (int y = 0; y < H; y += 7) {
    for (int x = 0; x < W; x += 3) {
      const unsigned char *p = &px[(y * W + x) * 4];
      if (x >= W / 2) {
        if (p[0] != 0 || p[1] != 0 || p[2] != 255 || p[3] != 255)
          errors++;
      } else {
        int expect = (int)(((x + 0.5) / (W / 2.0)) * 255.0 + 0.5);
        if (abs(p[0] - expect) > 2 || p[1] != 255 || p[2] != 0)
          errors++;
      }
    }
  }
  printf("pixel check : %s (%d mismatches)\n", errors ? "FAIL" : "PASS", errors);

  /* Fill-rate: redraw the left-half quad many times. */
  {
    const int reps = 2000;
    double t0, t1;
    glFinish();
    t0 = now_s();
    for (int i = 0; i < reps; ++i)
      glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glFinish();
    t1 = now_s();
    printf("fill rate   : %.1f Mpixel/s (%d draws of %dx%d in %.3f s)\n",
           (double)reps * (W / 2.0) * H / (t1 - t0) / 1e6, reps, W / 2, H, t1 - t0);
  }

  eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroyContext(dpy, ctx);
  eglTerminate(dpy);
  gbm_device_destroy(gbm);
  close(fd);
  return errors ? 1 : 0;
}

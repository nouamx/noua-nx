// Dibuja el icono de noua nx: el logo sobre un cristal esmerilado claro.
// clang++ -std=c++17 -w icono.cpp -framework OpenGL -framework ImageIO -framework CoreGraphics -framework CoreFoundation -o icono && ./icono logo.png salida.png [lado]
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <ImageIO/ImageIO.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
static const char* FS = R"(#version 410
in vec2 q; out vec4 o; uniform sampler2D logo; uniform vec4 caja; // caja: el logo dentro de su imagen
const float LADO = .84, RAD = .40;
float sd(vec2 p){ vec2 k = abs(p) - LADO + RAD; return length(max(k, 0.)) + min(max(k.x, k.y), 0.) - RAD; }
uniform float razon; // alto entre ancho del logo
const float W = .655;
float tinta(vec2 p){ // 1 donde hay letras
    vec2 u = p / vec2(W, W * razon) * .5 + .5;
    if (any(lessThan(u, vec2(-.02))) || any(greaterThan(u, vec2(1.02)))) return 0.;
    return textureLod(logo, caja.xy + u * caja.zw, 0.).r;
}
float azar(vec2 p){ return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
float mancha(vec2 p, vec2 c, float r){ vec2 x = (p - c) / r; return exp(-dot(x, x)); }
void main(){
    vec2 p = q; // y hacia abajo
    float d = sd(p), px = fwidth(d), hondo = -d;
    vec2 n = normalize(vec2(sd(p + vec2(.002, 0)) - sd(p - vec2(.002, 0)), sd(p + vec2(0, .002)) - sd(p - vec2(0, .002))) + 1e-6);
    // afuera: gris claro con la sombra del cristal
    vec3 fondo = mix(vec3(.925, .928, .935), vec3(.865, .87, .88), smoothstep(-1.1, 1.3, p.y + .25 * p.x));
    fondo -= .13 * exp(-max(sd(p - vec2(0., .035)), 0.) / .055) * smoothstep(0., .01, d);
    // adentro: luces de color muy desenfocadas, vistas a través del esmerilado (el borde las dobla)
    vec2 m = p - n * .22 * exp(-hondo / .06);
    vec3 c = mix(vec3(.955, .96, .97), vec3(.895, .905, .925), smoothstep(-.9, .9, m.y));
    c = mix(c, vec3(.62, .74, .98), .26 * mancha(m, vec2(-.62, .62), .62));
    c = mix(c, vec3(.80, .68, .97), .20 * mancha(m, vec2(.10, .85), .55));
    c = mix(c, vec3(.99, .74, .80), .20 * mancha(m, vec2(.78, .42), .55));
    c = mix(c, vec3(.97, .98, 1.), .60 * mancha(m, vec2(-.35, -.75), .70));
    c = mix(c, vec3(1.), .10);
    c += (azar(floor(gl_FragCoord.xy / 3.)) - .5) * .030; // el grano
    // el logo, con su sombra suave sobre el cristal
    vec2 t = p - vec2(0., .022); float s = 0.;
    for (int x = -6; x <= 6; ++x) for (int y = -6; y <= 6; ++y) s += tinta(t + vec2(x, y) * .004) / 169.;
    c *= 1. - .22 * s;
    c = mix(c, vec3(.035, .037, .048), tinta(p));
    // el canto: un filo de luz y una línea oscura fina
    float li = dot(n, normalize(vec2(-.55, -.84)));
    c += smoothstep(.10, .0, hondo) * (.16 * max(li, 0.) + .10 * max(-li, 0.));
    c -= .07 * exp(-pow((hondo - .050) / .022, 2.)) * (.5 + .5 * abs(li));
    c = mix(c, vec3(1.), exp(-pow((hondo - .010) / .009, 2.)) * (.45 + .55 * abs(li)));
    o = vec4(clamp(mix(fondo, c, smoothstep(px, -px, d)), 0., 1.), 1.);
})";
static GLuint sh(GLenum t, const char* s) { GLuint x = glCreateShader(t); glShaderSource(x, 1, &s, 0); glCompileShader(x); GLint k; glGetShaderiv(x, GL_COMPILE_STATUS, &k); if (!k) { char b[4000]; glGetShaderInfoLog(x, 4000, 0, b); std::puts(b); std::exit(1); } return x; }
int main(int n, char** v) {
    if (n < 3) return 1;
    const int L = n > 3 ? std::atoi(v[3]) : 1024, SS = 2, G = L * SS;
    CGLPixelFormatAttribute at[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core, (CGLPixelFormatAttribute)0}; CGLPixelFormatObj pf; GLint k; CGLContextObj cx; CGLChoosePixelFormat(at, &pf, &k); CGLCreateContext(pf, 0, &cx); CGLSetCurrentContext(cx);
    auto url = [](const char* s) { return CFURLCreateFromFileSystemRepresentation(0, (const UInt8*)s, strlen(s), false); };
    CGImageRef im = CGImageSourceCreateImageAtIndex(CGImageSourceCreateWithURL(url(v[1]), 0), 0, 0); if (!im) { std::puts("sin logo"); return 1; }
    const int w = CGImageGetWidth(im), h = CGImageGetHeight(im); std::vector<unsigned char> a(w * h * 4, 255);
    CGContextRef c = CGBitmapContextCreate(a.data(), w, h, 8, w * 4, CGColorSpaceCreateDeviceRGB(), kCGImageAlphaNoneSkipLast); CGContextSetRGBFillColor(c, 1, 1, 1, 1); CGContextFillRect(c, CGRectMake(0, 0, w, h)); CGContextDrawImage(c, CGRectMake(0, 0, w, h), im); CGContextFlush(c);
    std::vector<unsigned char> m(w * h); int x0 = w, x1 = 0, y0 = h, y1 = 0;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if ((m[y * w + x] = 255 - a[(y * w + x) * 4]) > 128) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, m.data()); glGenerateMipmap(GL_TEXTURE_2D); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    for (auto e : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, e, GL_CLAMP_TO_EDGE);
    GLuint fb, tx; glGenTextures(1, &tx); glBindTexture(GL_TEXTURE_2D, tx); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, G, G, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0); glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tx, 0);
    GLuint p = glCreateProgram(), va; glAttachShader(p, sh(GL_VERTEX_SHADER, "#version 410\nout vec2 q;void main(){vec2 c=vec2(gl_VertexID&1,gl_VertexID>>1)*2.-1.;q=c;gl_Position=vec4(c,0,1);}")); glAttachShader(p, sh(GL_FRAGMENT_SHADER, FS)); glLinkProgram(p); glUseProgram(p);
    glUniform1f(glGetUniformLocation(p, "razon"), float(y1 - y0 + 1) / (x1 - x0 + 1)); glUniform4f(glGetUniformLocation(p, "caja"), float(x0) / w, float(y0) / h, float(x1 - x0 + 1) / w, float(y1 - y0 + 1) / h); glBindTexture(GL_TEXTURE_2D, t); glGenVertexArrays(1, &va); glBindVertexArray(va); glViewport(0, 0, G, G); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    std::vector<unsigned char> r(G * G * 4), f(L * L * 4); glReadPixels(0, 0, G, G, GL_RGBA, GL_UNSIGNED_BYTE, r.data()); // la fila 0 ya es la de arriba
    for (int y = 0; y < L; ++y) for (int x = 0; x < L; ++x) for (int e = 0; e < 4; ++e) { int s = 0; for (int j = 0; j < SS; ++j) for (int i = 0; i < SS; ++i) s += r[((y * SS + j) * G + x * SS + i) * 4 + e]; f[(y * L + x) * 4 + e] = s / (SS * SS); }
    CGContextRef g = CGBitmapContextCreate(f.data(), L, L, 8, L * 4, CGColorSpaceCreateWithName(kCGColorSpaceSRGB), kCGImageAlphaNoneSkipLast); CGImageDestinationRef de = CGImageDestinationCreateWithURL(url(v[2]), CFSTR("public.png"), 1, 0); CGImageDestinationAddImage(de, CGBitmapContextCreateImage(g), 0); CGImageDestinationFinalize(de);
}

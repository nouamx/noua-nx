// Vista previa de nouaNX en la Mac: mismo Ui.cpp y mismo cristal que en la consola, con juegos de mentira.
// uso: vista <raíz noua-nx> <carpeta de salida> <guion>; guion: "A.5 foto:nombre der x ..." (número = segundos)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <chrono>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>
#include "../noua-nx/menu/src/Ui.hpp"
#include "../noua-nx/menu/src/Idioma.hpp"
#include <regex>
#include <set>
// En otro idioma, lo que se dibuja todavía en español (para completar las traducciones).
static void falta(const std::string& de, const std::string& a) {
    static std::set<std::string> vistos;
    if (noua::idioma::codigo() == "es" || de != a) return;
    static const std::regex es("[áéíóúñ¿¡]|\\b(de|del|la|las|los|el|en|un|una|no|sin|con|para|que|se|tu|su|hay|al|y|o)\\b", std::regex::icase);
    if (std::regex_search(de, es) && vistos.insert(de).second) std::fprintf(stderr, "FALTA\t%s\n", de.c_str());
}
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
using namespace noua;
static std::string RAIZ;
struct T { GLuint id = 0; int w = 0, h = 0; };
static GLuint shader(GLenum t, std::string s) {
    GLuint o = glCreateShader(t); const char* p = s.c_str(); glShaderSource(o, 1, &p, nullptr); glCompileShader(o);
    GLint ok; glGetShaderiv(o, GL_COMPILE_STATUS, &ok); if (!ok) { char b[2000]; glGetShaderInfoLog(o, 2000, nullptr, b); std::puts(b); std::exit(1); } return o; }
static GLuint prog(const char* vs, std::string fs) { GLuint p = glCreateProgram(); glAttachShader(p, shader(GL_VERTEX_SHADER, vs)); glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs)); glLinkProgram(p); GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { char b[2000]; glGetProgramInfoLog(p, 2000, nullptr, b); std::puts(b); std::exit(1); } return p; }
static std::string leer(const std::string& f) { std::ifstream i(f); std::stringstream s; s << i.rdbuf(); return s.str(); }
static void quita(std::string& s, const std::string& a, const std::string& b) { size_t p; while ((p = s.find(a)) != std::string::npos) s.replace(p, a.size(), b); }
static T* textura(const void* px, int w, int h) { auto* t = new T{0, w, h}; glGenTextures(1, &t->id); glBindTexture(GL_TEXTURE_2D, t->id); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    for (auto k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, k, GL_LINEAR); for (auto k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, k, GL_CLAMP_TO_EDGE); return t; }
static CFStringRef cf(const std::string& s) { return CFStringCreateWithCString(nullptr, s.c_str(), kCFStringEncodingUTF8); }
static const char* VS = "#version 410\nuniform vec4 q,uvq;uniform vec2 pant;layout(location=0) out vec2 fragUV;layout(location=1) out vec4 fragColor;uniform vec4 col;layout(location=2) out vec2 px;void main(){vec2 c=vec2(gl_VertexID&1,gl_VertexID>>1);px=q.xy+c*q.zw;fragUV=uvq.xy+c*uvq.zw;fragColor=col;gl_Position=vec4(px/pant*vec2(2,-2)+vec2(-1,1),0,1);}";

struct L : Lienzo {
    GLuint pB, pG, pD, fb[8], tx[8], ubo; CTFontRef f[kFuentes]; std::map<std::string, T*> txt, ico;
    L() {
        for (int i = 0; i < 8; ++i) { glGenFramebuffers(1, &fb[i]); tx[i] = textura(nullptr, i ? 640 : 1280, i ? 360 : 720)->id; glBindFramebuffer(GL_FRAMEBUFFER, fb[i]); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tx[i], 0); }
        pB = prog(VS, "#version 410\nlayout(location=0) in vec2 fragUV;layout(location=1) in vec4 fragColor;layout(location=2) in vec2 px;out vec4 o;uniform sampler2D t;uniform int us;uniform vec4 r;uniform vec2 rg;uniform vec4 col2;uniform int grad;float sd(vec2 p){float k=min(rg.x,min(r.z,r.w)*.5);vec2 q=abs(p)-r.zw*.5+k;return length(max(q,0.))+min(max(q.x,q.y),0.)-k;}void main(){vec4 c=fragColor;if(grad==1)c=mix(fragColor,col2,fragUV.y);if(us==1)c*=texture(t,fragUV);if(rg.x>0.){float d=sd(px-r.xy-r.zw*.5);if(rg.y>0.)c.a*=1.-smoothstep(-1.,1.,abs(d+rg.y*.5)-rg.y*.5);else c.a*=1.-smoothstep(-1.,1.,d);}o=c;}");
        pD = prog(VS, "#version 410\nlayout(location=0) in vec2 fragUV;out vec4 o;uniform sampler2D t;uniform vec2 paso;void main(){float w[5]=float[](.227027,.194946,.121622,.054054,.016216);vec4 c=texture(t,fragUV)*w[0];for(int i=1;i<5;i++){c+=texture(t,fragUV+paso*i)*w[i];c+=texture(t,fragUV-paso*i)*w[i];}o=vec4(c.rgb,1);}");
        std::string g = leer(RAIZ + "/shaders/noua_glass_fsh.glsl"); g = g.substr(g.find("#version")); quita(g, "#version 460", "#version 410"); quita(g, "layout (binding = 0) ", ""); quita(g, "layout (binding = 1) ", ""); quita(g, "std140, binding = 1", "std140"); quita(g, "return clamp(p / vec2(1280.0, 720.0)", "p.y = 720. - p.y; return clamp( p / vec2(1280.0, 720.0)");
        pG = prog(VS, g); glUseProgram(pG); glUniform1i(glGetUniformLocation(pG, "tex"), 0); glUniform1i(glGetUniformLocation(pG, "nitida"), 1); glUniformBlockBinding(pG, glGetUniformBlockIndex(pG, "FsUniforms"), 1); glGenBuffers(1, &ubo);
        GLuint v; glGenVertexArrays(1, &v); glBindVertexArray(v); glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        const std::pair<int, int> t[] = {{192, 600}, {33, 700}, {30, 600}, {24, 700}, {21, 700}, {20, 700}, {20, 600}, {18, 600}, {16, 500}, {14, 700}};
        for (int i = 0; i < kFuentes; ++i) { CFStringRef s = cf(RAIZ + "/recursos/fonts/Inter-" + std::to_string(t[i].second) + ".ttf"); CFURLRef u = CFURLCreateWithFileSystemPath(nullptr, s, kCFURLPOSIXPathStyle, false); CFArrayRef a = CTFontManagerCreateFontDescriptorsFromURL(u); f[i] = CTFontCreateWithFontDescriptor((CTFontDescriptorRef)CFArrayGetValueAtIndex(a, 0), t[i].first * 2, nullptr); }
    }
    void quad(GLuint p, R r, R uv, C c, float W = 1280, float H = 720) { glUniform4f(glGetUniformLocation(p, "q"), r.x, r.y, r.w, r.h); glUniform4f(glGetUniformLocation(p, "uvq"), uv.x, uv.y, uv.w, uv.h); glUniform4f(glGetUniformLocation(p, "col"), c.r, c.g, c.b, c.a); glUniform2f(glGetUniformLocation(p, "pant"), W, H); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); }
    void base(GLuint t, R r, R uv, C c, float rad, float gr, C* c2 = nullptr) { glUseProgram(pB); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t); glUniform1i(glGetUniformLocation(pB, "us"), t ? 1 : 0); glUniform4f(glGetUniformLocation(pB, "r"), r.x, r.y, r.w, r.h); glUniform2f(glGetUniformLocation(pB, "rg"), rad, gr); glUniform1i(glGetUniformLocation(pB, "grad"), c2 ? 1 : 0); if (c2) glUniform4f(glGetUniformLocation(pB, "col2"), c2->r, c2->g, c2->b, c2->a); quad(pB, r, uv, c); }
    static R cubre(const T* t, R r) { float ta = float(t->w) / t->h, ra = r.w / r.h; if (ta > ra) { float w = ra / ta; return {(1 - w) / 2, 0, w, 1}; } float h = ta / ra; return {0, (1 - h) / 2, 1, h}; }
    void fondo(Tex a, Tex b, float m, float par, float velo) override { glClearColor(.1, .12, .18, 1); glClear(GL_COLOR_BUFFER_BIT); int i = 0; for (Tex q : {a, b}) if (auto* t = (const T*)q) { R u = cubre(t, {0, 0, 1280, 720}); u.x += u.w * (.03f + par); u.y += u.h * .03f; u.w *= .94f; u.h *= .94f; base(t->id, {0, 0, 1280, 720}, u, {1, 1, 1, i++ ? m : 1}, 0, 0); } else ++i;
        base(0, {0, 0, 1280, 720}, {0, 0, 1, 1}, {0, 0, 0, velo}, 0, 0); C z{0, 0, 0, 0}, ab{0, 0, 0, .42}; base(0, {0, 0, 1280, 200}, {0, 0, 1, 1}, {0, 0, 0, .34}, 0, 0, &z); base(0, {0, 504, 1280, 216}, {0, 0, 1, 1}, z, 0, 0, &ab); }
    int cd = 1, cn = 3, copias = 0; void capa(int n) override { cd = n ? 2 + n * 2 : 1; cn = n ? 3 + n * 2 : 3; }
    void capturar() override { glBindFramebuffer(GL_READ_FRAMEBUFFER, fb[0]); ++copias; for (int d : {cd, cn}) { glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb[d]); glBlitFramebuffer(0, 0, 1280, 720, 0, 0, 640, 360, GL_COLOR_BUFFER_BIT, GL_LINEAR); }
        glDisable(GL_BLEND); glViewport(0, 0, 640, 360); glUseProgram(pD); glActiveTexture(GL_TEXTURE0); for (int p = 0; p < 2; ++p) for (int h = 0; h < 2; ++h) { glBindFramebuffer(GL_FRAMEBUFFER, fb[h ? cd : 2]); glBindTexture(GL_TEXTURE_2D, tx[h ? 2 : cd]); glUniform2f(glGetUniformLocation(pD, "paso"), h ? 0 : 2.5f / 640, h ? 2.5f / 360 : 0); quad(pD, {0, 0, 640, 360}, {0, 1, 1, -1}, {}, 640, 360); }
        glEnable(GL_BLEND); glViewport(0, 0, 1280, 720); glBindFramebuffer(GL_FRAMEBUFFER, fb[0]); }
    void cristal(R r, float rad, float ti, float lu, float al, float bl, float cla, C to, C to2, float liso) override { if (al < .005f) return; glUseProgram(pG); struct { int u; float a, l, b; R r; float f[4]; C to, to2; } d{1, al, lu, bl, r, {std::min(rad, std::min(r.w, r.h) / 2), ti, cla, liso}, to, to2}; glBindBuffer(GL_UNIFORM_BUFFER, ubo); glBufferData(GL_UNIFORM_BUFFER, sizeof d, &d, GL_STREAM_DRAW); glBindBufferBase(GL_UNIFORM_BUFFER, 1, ubo); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, tx[cn]); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tx[cd]); R q{r.x - 44, r.y - 44, r.w + 88, r.h + 96}; quad(pG, q, q, {}); }
    std::vector<R> m_recortes; // se anidan, como en la consola
    void recorte(const R* r) override {
        if (r) {
            R c = *r;
            if (!m_recortes.empty()) {
                const R& p = m_recortes.back();
                const float x0 = std::max(c.x, p.x), y0 = std::max(c.y, p.y), x1 = std::min(c.x + c.w, p.x + p.w), y1 = std::min(c.y + c.h, p.y + p.h);
                c = {x0, y0, std::max(0.f, x1 - x0), std::max(0.f, y1 - y0)};
            }
            m_recortes.push_back(c);
        } else if (!m_recortes.empty()) m_recortes.pop_back();
        if (m_recortes.empty()) { glDisable(GL_SCISSOR_TEST); return; }
        const R& c = m_recortes.back();
        glEnable(GL_SCISSOR_TEST);
        glScissor(c.x, 720 - c.y - c.h, c.w, c.h);
    }
    GLuint pL = 0, fbL = 0, txL = 0;
    void lente(R r, float rad, float zoom, float dobla, float a) override {
        if (!pL) { std::string g = leer(RAIZ + "/shaders/noua_lente_fsh.glsl"); g = g.substr(g.find("#version")); quita(g, "#version 460", "#version 410"); quita(g, "layout (binding = 0) ", ""); quita(g, "std140, binding = 1", "std140"); quita(g, "vec3 ver(vec2 p) {", "vec3 ver( vec2 p) { p.y = 2. * region.y + region.w - p.y;");
            pL = prog(VS, g); glUniformBlockBinding(pL, glGetUniformBlockIndex(pL, "FsUniforms"), 1); txL = textura(nullptr, 640, 360)->id; glGenFramebuffers(1, &fbL); glBindFramebuffer(GL_FRAMEBUFFER, fbL); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, txL, 0); }
        const float rw = 1280 / 3.f, rh = 240; const R re{std::clamp(r.x + r.w / 2 - rw / 2, 0.f, 1280 - rw), std::clamp(r.y + r.h / 2 - rh / 2, 0.f, 720 - rh), rw, rh};
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fb[0]); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbL); const bool sc = glIsEnabled(GL_SCISSOR_TEST); glDisable(GL_SCISSOR_TEST); glBlitFramebuffer(re.x, 720 - re.y - rh, re.x + rw, 720 - re.y, 0, 0, 640, 360, GL_COLOR_BUFFER_BIT, GL_LINEAR); glBindFramebuffer(GL_FRAMEBUFFER, fb[0]); if (sc) glEnable(GL_SCISSOR_TEST);
        struct { int u; float a, z, d; R r, re; float f[4]; } d{1, a, zoom, dobla, r, re, {std::min(rad, std::min(r.w, r.h) / 2)}};
        glUseProgram(pL); glUniform1i(glGetUniformLocation(pL, "tex"), 0); glBindBuffer(GL_UNIFORM_BUFFER, ubo); glBufferData(GL_UNIFORM_BUFFER, sizeof d, &d, GL_STREAM_DRAW); glBindBufferBase(GL_UNIFORM_BUFFER, 1, ubo); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, txL);
        const R q{r.x - 24, r.y - 24, r.w + 48, r.h + 56}; quad(pL, q, q, {});
    }
    void imagen(Tex t, R r, float rad, float a) override { auto* x = (const T*)t; base(x->id, r, cubre(x, r), {1, 1, 1, a}, rad, 0); }
    void caja(R r, C c, float rad) override { base(0, r, {0, 0, 1, 1}, c, rad, 0); }
    void contorno(R r, C c, float rad, float g) override { base(0, r, {0, 0, 1, 1}, c, rad, g); }
    CTLineRef linea(const std::string& s, Fuente fu) { CFStringRef k[] = {kCTFontAttributeName, kCTForegroundColorFromContextAttributeName}; const void* v[] = {f[fu], kCFBooleanTrue}; CFDictionaryRef d = CFDictionaryCreate(nullptr, (const void**)k, v, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); CFStringRef c = cf(s); CFAttributedStringRef a = CFAttributedStringCreate(nullptr, c, d); CTLineRef l = CTLineCreateWithAttributedString(a); CFRelease(a); CFRelease(c); CFRelease(d); return l; }
    float ancho(const std::string& s0, Fuente fu) override { const std::string& s = noua::idioma::ver(s0); static std::map<std::string, float> m; auto& x = m[std::to_string(fu) + s]; if (!x && !s.empty()) { CTLineRef l = linea(s, fu); x = CTLineGetTypographicBounds(l, 0, 0, 0) / 2; CFRelease(l); } return x; }
    void texto(const std::string& s0, float x, float cy, Fuente fu, C c) override { if (s0.empty() || c.a <= 0) return; const std::string& s = noua::idioma::ver(s0); falta(s0, s); auto*& t = txt[std::to_string(fu) + s]; CGFloat as = CTFontGetAscent(f[fu]), de = CTFontGetDescent(f[fu]); if (!t) { int w = std::ceil(ancho(s, fu) * 2) + 4, h = std::ceil(as + de) + 2; std::vector<unsigned char> p(w * h * 4); CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB(); CGContextRef g = CGBitmapContextCreate(p.data(), w, h, 8, w * 4, cs, kCGImageAlphaPremultipliedLast); CGContextSetRGBFillColor(g, 1, 1, 1, 1); CGContextSetTextPosition(g, 0, de + 1); CTLineRef l = linea(s, fu); CTLineDraw(l, g); CFRelease(l); CGContextRelease(g); CGColorSpaceRelease(cs); for (size_t i = 0; i < p.size(); i += 4) p[i] = p[i + 1] = p[i + 2] = 255; t = textura(p.data(), w, h); }
        base(t->id, {x, cy - t->h / 4.f, t->w / 2.f, t->h / 2.f}, {0, 0, 1, 1}, c, 0, 0); }
    void icono(const char* n, float cx, float cy, float ta, C c) override { auto*& t = ico[n]; if (!t) { CFStringRef s = cf(RAIZ + "/recursos/icons/" + n + ".png"); CFURLRef u = CFURLCreateWithFileSystemPath(nullptr, s, kCFURLPOSIXPathStyle, false); CGImageSourceRef src = CGImageSourceCreateWithURL(u, nullptr); if (!src) { std::printf("falta icono %s\n", n); return; } CGImageRef im = CGImageSourceCreateImageAtIndex(src, 0, nullptr); int w = CGImageGetWidth(im), h = CGImageGetHeight(im); std::vector<unsigned char> p(w * h * 4); CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB(); CGContextRef g = CGBitmapContextCreate(p.data(), w, h, 8, w * 4, cs, kCGImageAlphaPremultipliedLast); CGContextDrawImage(g, CGRectMake(0, 0, w, h), im); for (size_t i = 0; i < p.size(); i += 4) if (p[i + 3]) for (int k = 0; k < 3; ++k) p[i + k] = std::min(255, p[i + k] * 255 / p[i + 3]); t = textura(p.data(), w, h); } base(t->id, {cx - ta / 2, cy - ta / 2, ta, ta}, {0, 0, 1, 1}, c, 0, 0); }
    void foto(const std::string& ruta) { std::vector<unsigned char> p(1280 * 720 * 4), q(p.size()); glBindFramebuffer(GL_FRAMEBUFFER, fb[0]); glReadPixels(0, 0, 1280, 720, GL_RGBA, GL_UNSIGNED_BYTE, p.data()); for (int y = 0; y < 720; ++y) std::memcpy(&q[y * 5120], &p[(719 - y) * 5120], 5120); for (size_t i = 3; i < q.size(); i += 4) q[i] = 255; CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB(); CGContextRef g = CGBitmapContextCreate(q.data(), 1280, 720, 8, 5120, cs, kCGImageAlphaPremultipliedLast); CGImageRef im = CGBitmapContextCreateImage(g); CFStringRef s = cf(ruta); CFURLRef u = CFURLCreateWithFileSystemPath(nullptr, s, kCFURLPOSIXPathStyle, false); CGImageDestinationRef d = CGImageDestinationCreateWithURL(u, CFSTR("public.png"), 1, nullptr); CGImageDestinationAddImage(d, im, nullptr); CGImageDestinationFinalize(d); }
};

struct K : Consola {
    Ui* ui; std::uint64_t ab = 0; int senal = getenv("SENAL") ? atoi(getenv("SENAL")) : 3, yo = 0, bri = 85, vol = 40; bool alf = false, wifi = true, avion = false, son = true; std::string reg; std::map<std::string, T*> arte; std::map<std::uint64_t, int> var[3]; std::vector<Elem> j, h, s;
    T* gen(const Elem& e, int w, int hh, int v) { auto*& t = arte[std::to_string(e.id) + "/" + std::to_string(w) + "/" + std::to_string(v)]; if (!t) { static const std::uint32_t P[][3] = {{0x123a7a, 0x3f7fc4, 0xffb886}, {0x1a0b3b, 0x6b1f8f, 0xff5f8a}, {0x274b7d, 0x8fb4d9, 0xffd9b8}, {0x07081c, 0x1b1650, 0xff8a5c}, {0x0b2f35, 0x3f8f86, 0xd7ecc0}, {0x3b1d5e, 0xc2447a, 0xffb057}}; auto& p = P[(e.id + v) % 6]; auto px = paisajeSuave(w, hh, p[0], p[1], p[2], int(e.id) + v); t = textura(px.data(), w, hh); } return t; }
    Tex foto() override { static T* t = nullptr; static bool ya = false; if (!ya) { ya = true; if (const char* r = getenv("FOTO")) { CFStringRef q = cf(r); CFURLRef u = CFURLCreateWithFileSystemPath(nullptr, q, kCFURLPOSIXPathStyle, false); CGImageSourceRef src = CGImageSourceCreateWithURL(u, nullptr); CGImageRef im = src ? CGImageSourceCreateImageAtIndex(src, 0, nullptr) : nullptr; if (im) { int w = CGImageGetWidth(im), hh = CGImageGetHeight(im); std::vector<unsigned char> p(w * hh * 4); CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB(); CGContextRef c = CGBitmapContextCreate(p.data(), w, hh, 8, w * 4, cs, kCGImageAlphaPremultipliedLast); CGContextDrawImage(c, CGRectMake(0, 0, w, hh), im); t = textura(p.data(), w, hh); } } } return t; }
    Tex cuadrada(const Elem& e) override { return e.nombre == "Niebla" ? nullptr : gen(e, 256, 256, var[0][e.id]); }
    Tex alta(const Elem& e) override { return gen(e, 400, 600, var[1][e.id]); }
    Tex paisaje(const Elem& e) override { return gen(e, 640, 360, var[2][e.id]); }
    int hsvp[3] = {205, 75, 85}; bool carg = false; int bat = 95; C prop() { return deHsv(hsvp[0] / 360.f, hsvp[1] / 100.f, hsvp[2] / 100.f); }
    bool colores(const Elem& e, C o[2]) override { static const std::uint32_t P[][3] = {{0x123a7a, 0x3f7fc4, 0xffb886}, {0x1a0b3b, 0x6b1f8f, 0xff5f8a}, {0x274b7d, 0x8fb4d9, 0xffd9b8}, {0x07081c, 0x1b1650, 0xff8a5c}, {0x0b2f35, 0x3f8f86, 0xd7ecc0}, {0x3b1d5e, 0xc2447a, 0xffb057}}; auto& p = P[(e.id + var[0][e.id]) % 6]; auto px = paisajeSuave(96, 96, p[0], p[1], p[2], int(e.id)); return coloresDe(px.data(), 96, 96, o); }
    Ficha ficha(const Elem&) override { return {"1.2.0", "6.4 GB", "microSD"}; }
    float desc = -1;
    std::uint64_t milis() override { return std::uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
    Estado estado() override { Estado e{"18:42", "martes, 15 de diciembre", std::to_string(bat) + "%", carg, wifi && senal, bat, senal}; e.descarga = desc; e.nueva = nueva; return e; }
    bool nueva = false; std::function<bool()> camino() { return [this] { return nueva || desc >= 0; }; }
    std::uint64_t abierto() override { return ab; }
    std::string nombreAbierto() override { for (auto* l : {&j, &h}) for (auto& e : *l) if (e.id == ab) return e.nombre; return ""; }
    bool lanzar(const Elem& e) override { reg += "lanzar:" + e.nombre + " "; if (e.tipo != Tipo::Sistema) { ab = e.id; ui->regresar(); ui->volverDeJuego(e.id); } return true; }
    bool reanudar() override { reg += "reanudar "; ui->regresar(); return true; }
    void cerrarJuego(std::function<void()> f) override { reg += "cerrar "; ab = 0; if (f) f(); }
    std::uint64_t antesOc = 0;
    void pon() { std::vector<Elem> q; ui->ocultos = 0; for (auto& e : h) { ui->ocultos += e.oculto; if (!e.oculto || ui->verOcultos || ab == e.id || (ui->enOpciones() && ui->elegida() == e.id)) q.push_back(e); } std::stable_partition(q.begin(), q.end(), [w = ui->enOpciones() ? ui->elegida() : 0](auto& e) { return !e.oculto || e.id == w; }); if (!ui->ocultos) ui->verOcultos = false; ui->listas(j, q, s); }
    void ocultar(const Elem& e) override { for (auto* l : {&h, &j}) for (auto& x : *l) if (x.id == e.id) x.oculto = !x.oculto; sobra = true; pon(); }
    bool sobra = false;
    void paso() { if (ui->verOcultos && ui->enPagina() != 1) { ui->verOcultos = false; sobra = true; } if (sobra && !ui->enOpciones()) { sobra = false; pon(); } }
    std::string nombreMenos() override { return getenv("MENOS") ? getenv("MENOS") : "Homebrew"; }
    void menos() override {
        if (ui->enPagina() != 1) { reg += "menos "; ui->aviso("Se abriría " + nombreMenos()); return; }
        if (!ui->ocultos) { ui->aviso("No hay homebrew ocultos. Se ocultan desde sus opciones, con +"); return; }
        const bool ver = ui->verOcultos = !ui->verOcultos; if (ver) antesOc = ui->elegida(); pon(); std::uint64_t id = antesOc;
        if (ver) for (auto& e : ui->pagina(1)) if (e.oculto) { id = e.id; break; } ui->elegir(id);
    }
    std::string puedeAbrir(const Elem&) override { return ""; }
    void apariencia(const Elem& e, Arte f, int d) override { auto& v = var[int(f)][e.id]; v = (v + d + 6) % 6; }
    std::string aparienciaTexto(const Elem& e, Arte f) override { int v = var[int(f)][e.id]; return v ? std::to_string(v) + " de 14" : "Original"; }
    void restablecer(const Elem& e) override { var[0][e.id] = var[1][e.id] = var[2][e.id] = 0; ui->aviso("Se restauraron la carátula y el fondo"); }
    void renombrar(const Elem& e) override { ui->pedirTexto("Cambiar nombre", "Vacío: vuelve a " + e.nombre, e.nombre, 64, [this](std::string t) { reg += "nombre:" + t + " "; }); }
    void fijar(const Elem& e) override { for (auto& x : j) if (x.id == e.id) x.fijo = !x.fijo; std::stable_sort(j.begin(), j.end(), [](auto& a, auto& b) { return a.fijo > b.fijo; }); pon(); }
    void mostrarEnJuegos(const Elem& e) override { bool si = !e.enJuegos; std::uint64_t i = e.id; std::erase_if(j, [&](auto& x) { return x.id == i; }); for (auto& x : h) if (x.id == i) { x.enJuegos = si; if (si) { Elem y = x; y.sub.clear(); y.segundos = 7200; j.insert(j.begin(), y); } } pon(); }
    void desbloqueada() override { reg += "desbloqueada "; }
    void borrar(const Elem& e) override { reg += "borrar:" + e.nombre + " "; std::erase_if(j, [&](auto& x) { return x.id == e.id; }); pon(); ui->aviso(e.nombre + " se borró"); }
    void finOpciones(const Elem&) override {}
    void color() { std::vector<Fila> r; Fila m; m.clase = Fila::Dato; m.tono = kPersonalizado; m.nombre = "Tu color"; m.dice = [] { return std::string("#3699D9"); }; r.push_back(m); int k = 0; for (auto n : {"Color", "Intensidad", "Brillo"}) { Fila b; b.clase = Fila::Barra; b.nombre = n; int* v = &hsvp[k]; int tope = k ? 100 : 359; b.num = [v, tope] { return int(std::lround(*v * 100.f / tope)); }; if (k) b.dice = [v] { return std::to_string(*v) + "%"; }; b.cambia = [this, v, tope](int d) { *v = tope == 100 ? std::clamp(*v + d * 2, 0, 100) : (*v + d * 3 + 360) % 360; ui->tema(kPersonalizado, prop()); }; b.pon = [this, v, tope](float q) { *v = int(q * tope); ui->tema(kPersonalizado, prop()); }; b.pinta = k == 0 ? std::function<C(float)>([](float q) { return deHsv(q * .997f, .9f, 1); }) : k == 1 ? std::function<C(float)>([this](float q) { return deHsv(hsvp[0] / 360.f, q, std::max(.35f, hsvp[2] / 100.f)); }) : std::function<C(float)>([this](float q) { return deHsv(hsvp[0] / 360.f, hsvp[1] / 100.f, q); }); r.push_back(b); ++k; } ui->abrirPanel("Tema personalizado", r, false, [this] { temas(); }); }
    int tem = 1; void temas() { std::vector<Fila> r; for (int t : {kTransparente, kClaro, kOscuro, kAutomatico, kTransOscuro, kAdaptativo, kPersonalizado}) { Fila f{.nombre = tono(t).nombre}; f.tono = t; f.queda = true; f.activa = t == tem; if (t == kAdaptativo) f.sub = "Toma el color del juego"; if (t == kTransOscuro) f.sub = "De noche cambia a oscuro"; if (t == kPersonalizado) f.sub = "Elige tu color"; if (t == kAutomatico) f.sub = "Claro de día, oscuro de noche"; f.pulsa = [this, t] { tem = t; ui->tema(t, prop()); if (t == kPersonalizado) color(); else temas(); }; r.push_back(f); } ui->abrirPanel("Color del tema", r, false, [this] { ui->boton(Boton::Rr); }); }
    // El reproductor (maqueta del de NouaActivity::abrirMusica)
    std::vector<std::pair<std::string, std::string>> mCan{{"Lluvia de verano", "Los Faros"}, {"Marea alta", "Ana Lucía"}, {"Camino al norte", ""}, {"Noche de ciudad", "Neón"}, {"Un viaje larguísimo por las montañas del sur, con nombre muy largo", "Orquesta del Valle"}, {"Brisa", "Ana Lucía"}, {"Domingo", "Los Faros"}};
    int mIdx = 0, mVol = 60; bool mPausa = false, mOn = true;
    void reproductor() {
        const bool nuevo = ui->panel() != "Música";
        std::vector<Fila> r;
        Fila h; h.clase = Fila::Dato; h.cabeza = h.arriba = true;
        if (mOn) { h.nombre = mCan[mIdx].first; h.sub = mCan[mIdx].second; h.progreso = [] { return .38f; }; h.dice = [] { return std::string("1:24 / 3:41"); }; }
        else { h.nombre = "Música apagada"; h.sub = "Elige una canción o enciéndela abajo"; }
        r.push_back(h);
        auto bo = [&](const char* n, const char* ic, std::function<void()> f) { Fila b{.nombre = n}; b.icono = ic; b.queda = b.arriba = true; b.pulsa = [this, f] { if (!mOn) mOn = true; else f(); reproductor(); }; r.push_back(b); };
        bo("Anterior", "anterior", [this] { mIdx = (mIdx + int(mCan.size()) - 1) % int(mCan.size()); mPausa = false; });
        const bool pa = mPausa || !mOn;
        bo(pa ? "Reproducir" : "Pausa", pa ? "play" : "pausa", [this] { mPausa = !mPausa; });
        bo("Siguiente", "siguiente", [this] { mIdx = (mIdx + 1) % int(mCan.size()); mPausa = false; });
        { Fila g{.nombre = "Canciones"}; g.clase = Fila::Dato; g.grupo = g.arriba = true; r.push_back(g); }
        for (int i = 0; i < int(mCan.size()); ++i) { Fila c{.nombre = mCan[i].first}; c.activa = mOn && i == mIdx; c.queda = true; c.pulsa = [this, i] { mIdx = i; mOn = true; mPausa = false; reproductor(); }; r.push_back(c); }
        { Fila v{.nombre = "Volumen"}; v.clase = Fila::Barra; v.fija = v.separa = true; v.num = [this] { return mVol; }; v.cambia = [this](int d) { mVol = std::clamp(mVol + d * 5, 0, 100); }; r.push_back(v); }
        { Fila m{.nombre = "Música"}; m.clase = Fila::Interruptor; m.fija = true; m.queda = true; m.si = [this] { return mOn; }; m.pulsa = [this] { mOn = !mOn; reproductor(); }; r.push_back(m); }
        ui->abrirPanel("Música", r, false, [this] { ui->abrirPanel("Panel rápido", panelRapido(), false); });
        if (nuevo) ui->elegirFila(2);
    }
    std::vector<Fila> panelRapido() override { auto b = [](const char* n, int* v) { Fila f; f.clase = Fila::Barra; f.nombre = n; f.num = [v] { return *v; }; f.cambia = [v](int d) { *v = std::clamp(*v + d * 5, 0, 100); }; f.pon = [v](float q) { *v = int(std::lround(q * 100)); }; return f; }; auto i = [](const char* n, const char* ic, bool* v) { Fila f; f.icono = ic; f.clase = Fila::Interruptor; f.nombre = n; f.si = [v] { return *v; }; f.pulsa = [v] { *v = !*v; }; return f; }; std::vector<Fila> r{b("Brillo", &bri), b("Volumen", &vol), i("Wi-Fi", "wifi", &wifi), i("Avión", "avion", &avion), devBoton ? i("Modo desarrollador", "codigo", &dev) : i("Sonidos", "sonido", &son)}; { Fila q{.nombre = "Reiniciar"}; q.icono = "reinicio"; q.pulsa = [this] { ui->preguntar("Reiniciar", {{.nombre = "Reiniciar el sistema"}, {.nombre = "Reiniciar en hekate"}, {.nombre = "Cancelar"}}); }; r.push_back(q); } { Fila d; d.clase = Fila::Interruptor; d.nombre = "Modo desarrollador"; d.si = [this] { return dev; }; d.pulsa = [this] { dev = !dev; ui->aviso(dev ? "Modo desarrollador activado" : "Modo desarrollador desactivado: así la ve un usuario normal"); }; r.push_back(d); } { Fila d; d.clase = Fila::Interruptor; d.nombre = "Animaciones"; d.si = [this] { return anim; }; d.pulsa = [this] { anim = !anim; }; r.push_back(d); } { Fila t; t.clase = Fila::Valor; t.nombre = "Tema"; t.dice = [this] { return std::string(tono(tem).nombre); }; t.pulsa = [this] { temas(); }; r.push_back(t); } { Fila t; t.clase = Fila::Valor; t.nombre = "Orden de los juegos"; t.dice = [this] { return std::string(alf ? "Alfabético" : "Recientes"); }; t.cambia = [this](int) { alf = !alf; if (alf) std::stable_sort(j.begin(), j.end(), [](auto& a, auto& b) { return claveOrden(a.nombre) < claveOrden(b.nombre); }); else std::stable_sort(j.begin(), j.end(), [](auto& a, auto& b) { return a.id < b.id; }); pon(); }; r.push_back(t); } { Fila t; t.clase = Fila::Valor; t.nombre = "Tipo de tarjetas"; t.dice = [this] { return std::string(ui->verticales ? "Verticales" : "Horizontales"); }; t.cambia = [this](int) { ui->ponVerticales(!ui->verticales); }; t.pulsa = [c = t.cambia] { c(1); }; t.queda = true; r.push_back(t); } for (auto n : {"Controles", "Suspender", "Acerca de la consola"}) { Fila q{.nombre = n}; r.push_back(q); } { Fila q{.nombre = "Apagar", .roja = true}; q.pulsa = [this] { ui->preguntar("Apagar", {{.nombre = "Reiniciar la consola"}, {.nombre = "Reiniciar en hekate"}, {.nombre = "Apagar", .roja = true}}); }; r.push_back(q); } { Fila g{.nombre = "Notificaciones"}; g.clase = Fila::Dato; g.grupo = true; r.push_back(g); } { Fila m{.nombre = mCan[mIdx].first}; m.progreso = [] { return .38f; }; m.dice = [] { return std::string("1:24 / 3:41"); }; m.queda = true; m.pulsa = [this] { reproductor(); }; r.push_back(m); } if (nueva && desc < 0) { Fila d{.nombre = "nouaNX v1.8.65", .sub = "Versión nueva"}; d.azul = camino(); d.pulsa = [this] { maqueta(8); }; r.push_back(d); } if (desc >= 0) { Fila d{.nombre = "nouaNX 1.8.31"}; d.azul = camino(); d.progreso = [this] { return desc; }; d.llena = true; r.push_back(d); } return r; }
    void abrirAjustes() override { ajustes(); }
    bool bt = true, anim = false, dev = true, devBoton = false;
    void editor() {
        std::vector<Fila> r;
        for (auto [n, d] : std::vector<std::pair<const char*, const char*>>{{"Brillo", "Barra"}, {"Volumen", "Barra"}, {"Wi-Fi", "Botón"}, {"Modo avión", "Botón"}, {"Sonidos del menú", "Botón"}, {"Reiniciar", "Botón"}, {"Tema", "Acceso"}, {"Orden de la pestaña", "Acceso"}, {"Bluetooth", "Oculto"}, {"Ajustes", "Acceso"}, {"Acerca de la consola", "Acceso"}, {"Apagar", "Botón"}}) {
            Fila f{.nombre = n}; f.clase = Fila::Valor; f.agarra = true; f.queda = true; std::string v = d; f.dice = [v] { return v; }; f.cambia = [](int) {}; f.pulsa = [] {};
            if (std::string(n) == "Tema") { f.activa = true; f.sub = "Muévela con ↑ ↓ y déjala con A"; }
            r.push_back(f);
        }
        Fila x{.nombre = "Dejar como venía"}; x.separa = true; r.push_back(x);
        ui->abrirPanel("Tu panel rápido", r, false, [this] { ajustes(); });
    }
    void ajustes() {
        std::vector<Fila> s; auto g = [&](const char* t) { Fila f{.nombre = t}; f.clase = Fila::Dato; f.grupo = true; s.push_back(f); };
        auto x = [&](const char* t, std::function<void()> h) { Fila f{.nombre = t}; f.pulsa = h; s.push_back(f); };
        auto simple = [this](const char* t, std::vector<const char*> v) { return [this, t, v] { std::vector<Fila> r; for (auto n : v) { Fila f{.nombre = n}; f.queda = true; r.push_back(f); } ui->abrirPanel(t, r, false, [this] { ajustes(); }); }; };
        auto apariencia = [this] { std::vector<Fila> r; for (auto n : {"Tema", "Animaciones", "Luz del botón HOME"}) { Fila f{.nombre = n}; f.queda = true; r.push_back(f); } Fila g{.nombre = "Pantallas"}; g.clase = Fila::Dato; g.grupo = true; r.push_back(g); Fila a{.nombre = "Pantalla de inicio", .sub = "Fondo: tu foto"}; a.pulsa = [this] { maqueta(0); }; a.queda = true; r.push_back(a); Fila b{.nombre = "Pantalla de bloqueo", .sub = "Activada"}; b.pulsa = [this] { maqueta(1); }; b.queda = true; r.push_back(b); ui->abrirPanel("Apariencia", r, false, [this] { ajustes(); }); };
        g("nouaNX"); x("Apariencia", apariencia); x("Panel rápido", [this] { editor(); }); x("Juegos y homebrew", simple("Juegos y homebrew", {"Orden de los juegos", "Orden de homebrew", "Carátulas", "Botón −"}));
        g("Consola"); x("Internet y Bluetooth", simple("Internet y Bluetooth", {"Wi-Fi", "Bluetooth", "Audífonos Bluetooth"})); x("Pantalla y sonido", simple("Pantalla y sonido", {"Brillo", "Volumen"})); x("Controles", simple("Controles", {"Emparejar", "Botones"})); x("Energía", simple("Energía", {"Suspender sola", "Suspender", "Reiniciar", "Apagar"}));
        g("General"); x("Usuarios", simple("Usuarios", {"noua"})); x("Acerca de la consola", [this] { std::vector<Fila> r; Fila a{.nombre = "Actualizaciones", .sub = "Hay una versión nueva: 1.8.31"}; a.queda = true; r.push_back(a); Fila b{.nombre = "Fecha y hora", .sub = "martes, 15 de diciembre, 18:42"}; b.queda = true; r.push_back(b); Fila g{.nombre = "Consola"}; g.clase = Fila::Dato; g.grupo = true; r.push_back(g); for (auto [n, v] : std::vector<std::pair<const char*, const char*>>{{"Sistema", "23.0.1"}, {"Atmosphère", "1.12.1"}, {"Dirección IP", "192.168.1.20"}}) { Fila d{.nombre = n}; d.clase = Fila::Dato; std::string q = v; d.dice = [q] { return q; }; r.push_back(d); } ui->abrirPanel("Acerca de la consola", r, false, [this] { ajustes(); }); });
        ui->abrirAjustes(s);
    }
    void maqueta(int n) { std::vector<Fila> r; auto g = [&](const char* t) { Fila f{.nombre = t}; f.clase = Fila::Dato; f.grupo = true; r.push_back(f); }; auto x = [&](const char* t, bool si = false, const char* sub = "") { Fila f{.nombre = t, .sub = sub}; f.queda = true; f.activa = si; r.push_back(f); }; auto val = [&](const char* t, const char* d) { Fila f{.nombre = t}; f.clase = Fila::Valor; f.dice = [d] { return std::string(d); }; r.push_back(f); }; auto in = [&](const char* t) { Fila f{.nombre = t}; f.clase = Fila::Interruptor; f.si = [] { return true; }; r.push_back(f); };
        if (n == 0) { g("Fondo de pantalla"); x("Imagen de cada juego"); x("Tu foto", true); x("Cambiar foto"); g("Orden y botones"); val("Orden de los juegos", "Recientes"); val("Orden de homebrew", "Alfabético"); x("Opciones del panel rápido"); x("Botón −"); ui->abrirPanel("Pantalla de inicio", r, false, [this] { ajustes(); }); }
        if (n == 1) { in("Usar pantalla de bloqueo"); g("Al presionar el botón de bloqueo"); x("Apagar la pantalla"); x("Bloquear sin apagar", true, "Otra vez para apagarla"); g("Fondo"); x("Juego actual"); x("Pantalla de inicio"); x("Color del tema"); x("Tu foto", true); x("Cambiar foto"); x("Ver cómo queda"); r.back().separa = true; ui->abrirPanel("Pantalla de bloqueo", r, false, [this] { ajustes(); }); }
        if (n == 2) { g("Carpeta wallpapers de la microSD"); x("Playa", true); r.back().ancha = true; r.back().foto = foto(); int k = 0; for (auto t : {"Montañas", "Nieve"}) { x(t); r.back().ancha = true; r.back().foto = paisaje(j[k++]); } g("Capturas del Álbum"); for (auto t : {"14 dic 2026, 21:07", "12 dic 2026, 18:30"}) { x(t); r.back().ancha = true; r.back().foto = paisaje(j[k++ % 3]); } ui->abrirPanel("Elegir foto", r, false); }
        if (n == 8) { auto da = [&](const char* t, const char* d) { Fila f{.nombre = t}; f.clase = Fila::Dato; f.dice = [d] { return std::string(d); }; r.push_back(f); }; da("Instalada", "1.8.60"); da("Nueva", "v1.8.61"); x("Descargar e instalar", false); r.back().sub = ""; r.back().azul = camino(); Fila o{.nombre = "Descargar desde"}; o.clase = Fila::Valor; o.dice = [] { return std::string("GitHub"); }; o.separa = true; r.push_back(o); Fila g{.nombre = "Novedades"}; g.clase = Fila::Dato; g.grupo = true; g.separa = true; r.push_back(g); std::ifstream in(std::string(RAIZ) + "/../publicar/notas.md"); std::stringstream ss; ss << in.rdbuf(); for (auto& f : noua::filasNotas(ss.str())) r.push_back(f); ui->abrirPanel("Actualizaciones", r, false, [this] { ajustes(); }); }
        if (n == 6 || n == 7) { auto da = [&](const char* t, const char* d) { Fila f{.nombre = t}; f.clase = Fila::Dato; f.dice = [d] { return std::string(d); }; r.push_back(f); }; da("Instalada", "1.8.9"); da("Nueva", "v1.9.0"); if (n == 6) x("Instalar ahora", false, "Solo se reinicia nouaNX"); else x("Reiniciar para instalar", false, "Esta versión necesita reiniciar la consola"); x("Descargar desde", false, "Tu computadora"); r.back().separa = true; ui->abrirPanel("Actualizaciones", r, false); }
        if (n == 4 || n == 5) { static int q[9] = {}, modo = 0; if (modo != n) { modo = n; for (int i = 0; i < 9; ++i) q[i] = n == 4 ? 1 : i % 4; } static std::vector<std::string> pq; pq = {"Vidrio", "Seco", "Wii U"}; if (n == 5) pq.push_back("Wii");
            g("Paquete completo"); for (size_t k = 0; k < pq.size(); ++k) { x(pq[k].c_str(), std::all_of(q, q + 9, [&](int z) { return z == int(k); })); r.back().callada = true; r.back().pulsa = [this, n, k] { for (int& z : q) z = int(k); maqueta(n); }; }
            g("Uno por uno"); int i = 0; for (auto t : {"Moverse", "Cambiar de pestaña", "Elegir", "Confirmar o desbloquear", "Abrir un panel", "Cerrar un panel", "Abrir un juego", "Encender", "Apagar"}) { Fila f{.nombre = t}; f.clase = Fila::Valor; f.callada = true; f.dice = [i] { return pq[q[i]]; }; f.cambia = [this, n, i](int d) { q[i] = (q[i] + d + int(pq.size())) % int(pq.size()); maqueta(n); }; r.push_back(f); ++i; }
            ui->abrirPanel("Sonidos del menú", r, false); }
        if (n == 3) { g("Carpeta wallpapers de la microSD"); Fila f{.nombre = "Vacía: agrega JPG o PNG"}; f.clase = Fila::Dato; r.push_back(f); g("Capturas del Álbum"); x("14 dic 2026, 21:07"); r.back().ancha = true; r.back().foto = paisaje(j[0]); ui->abrirPanel("Elegir foto", r, false); } }
    std::vector<Fila> panelUsuarios() override { std::vector<Fila> r; int i = 0; for (auto n : {"noua", "Vale", "Leo", "Invitado"}) { Fila f{.nombre = n}; Elem e; e.id = 40 + i; f.foto = gen(e, 96, 96, 0); f.activa = i == yo; if (f.activa) f.sub = "Usuario activo"; f.pulsa = [this, i] { yo = i; }; r.push_back(f); ++i; } Fila a{.nombre = "Agregar usuario"}; a.separa = true; r.push_back(a); r.push_back({.nombre = "Administrar perfiles"}); return r; }
    std::string usuario() override { static const char* n[] = {"noua", "Vale", "Leo", "Invitado"}; return n[yo]; }
    void sonido(const char*) override {}
};
// Las pantallas de noua-nx.nro (activador/): se guardan en PNG y en bruto para comprimirlas.
static void pantallaNro(L& l, const std::string& cual, const std::string& a) {
    struct P { const char *t, *s1, *s2; bool dos; };
    static const std::map<std::string, P> ps{{"activado", {"nouaNX está activado", "Reinicia la consola para usarlo como menú de inicio.", "", true}},
        {"ya", {"nouaNX ya estaba activado", "Si todavía ves el menú de Nintendo, reinicia la consola.", "", true}},
        {"falta", {"No se encontró nouaNX", "Faltan archivos en la tarjeta SD.", "Vuelve a copiar la carpeta atmosphere de nouaNX.", false}},
        {"fallo", {"No se pudo activar nouaNX", "La tarjeta SD no dejó cambiar los archivos. No se modificó nada.", "Reinicia la consola y vuelve a intentarlo.", false}},
        {"amano", {"Reinicia la consola a mano", "nouaNX ya quedó activado, pero no se pudo reiniciar sola.", "Mantén presionado el botón de encendido.", false}}};
    const P& p = ps.at(cual);
    auto px = paisajeSuave(1280, 720, 0x0b1030, 0x33307a, 0xe0568a, 7); T* f = textura(px.data(), 1280, 720);
    CFStringRef s = cf(RAIZ + "/../herramientas/icono/icono-1024.png"); CFURLRef u = CFURLCreateWithFileSystemPath(nullptr, s, kCFURLPOSIXPathStyle, false); CGImageRef im = CGImageSourceCreateImageAtIndex(CGImageSourceCreateWithURL(u, nullptr), 0, nullptr);
    std::vector<unsigned char> q(384 * 384 * 4); CGContextRef g = CGBitmapContextCreate(q.data(), 384, 384, 8, 384 * 4, CGColorSpaceCreateDeviceRGB(), kCGImageAlphaPremultipliedLast); CGContextSetInterpolationQuality(g, kCGInterpolationHigh); CGContextDrawImage(g, CGRectMake(0, 0, 384, 384), im); T* ic = textura(q.data(), 384, 384);
    glBindFramebuffer(GL_FRAMEBUFFER, l.fb[0]); glViewport(0, 0, 1280, 720);
    l.fondo(f, f, 1, 0, .30f); l.capturar();
    l.cristal({260, 80, 760, 560}, 44, .42f, .02f, 1, 0, 0, {.20f, .24f, .36f, .4f}, {.35f, .20f, .40f, .4f}, 0);
    l.imagen(ic, {544, 122, 192, 192}, 44, 1);
    auto centro = [&](const std::string& t, float cy, Fuente fu, C c) { l.texto(t, (1280 - l.ancho(t, fu)) / 2, cy, fu, c); };
    centro(p.t, 366, F33, {1, 1, 1, 1}); centro(p.s1, 420, F20m, {1, 1, 1, .92f}); centro(p.s2, 452, F20m, {1, 1, 1, .92f});
    auto boton = [&](float cx, const char* k, const std::string& t, bool lleno) { const float w = 11 + 32 + 12 + l.ancho(t, F20) + 24, x = cx - w / 2; const C tinta{.043f, .059f, .086f, 1}, b{1, 1, 1, 1}; l.caja({x, 533, w, 54}, lleno ? b : C{1, 1, 1, .17f}, 27); l.caja({x + 11, 544, 32, 32}, lleno ? tinta : b, 16); l.texto(k, x + 27 - l.ancho(k, F16) / 2, 560, F16, lleno ? b : tinta); l.texto(t, x + 55, 560, F20, lleno ? tinta : b); };
    if (p.dos) { boton(520, "A", "Reiniciar ahora", true); boton(760, "B", "Después", false); } else boton(640, "B", "Salir", true);
    l.foto(a + "/nro-" + cual + ".png");
    std::vector<unsigned char> r(1280 * 720 * 4); glReadPixels(0, 0, 1280, 720, GL_RGBA, GL_UNSIGNED_BYTE, r.data()); std::ofstream o(a + "/" + cual + ".raw", std::ios::binary); for (int y = 719; y >= 0; --y) for (int x = 0; x < 1280; ++x) { char* z = (char*)&r[(y * 1280 + x) * 4]; z[3] = -1; o.write(z, 4); }
}
int main(int c, char** v) {
    if (c < 4) return 1; RAIZ = v[1];
    CGLPixelFormatAttribute at[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core, kCGLPFAColorSize, (CGLPixelFormatAttribute)24, (CGLPixelFormatAttribute)0}; CGLPixelFormatObj pf; GLint n; CGLContextObj x; CGLChoosePixelFormat(at, &pf, &n); if (CGLCreateContext(pf, nullptr, &x)) { std::puts("sin GL"); return 1; } CGLSetCurrentContext(x);
    L l; K k; Ui ui(k); k.ui = &ui; std::uint64_t id = 1; int hs = 42;
    for (auto q : {"Marea Alta", "Neón 88", "The Legend of Zelda: Tears of the Kingdom", "Última Órbita", "Bosque Adentro", "Kilómetro Cero", "Costa Verde", "Pico Rojo", "Anillo Azul", "Distrito 9PM", "Niebla", "Ruta Norte", "Faro Sur", "Cobre", "Nueve Lunas", "Valle", "Delta", "Prisma", "Eco", "Trece", "Vela"}) { k.j.push_back({.id = id, .nombre = q, .segundos = std::uint64_t(hs) * 3600}); ++id; hs = hs * 7 % 61; }
    for (auto q : {"Sphaira", "RetroArch", "JKSV"}) k.h.push_back({.id = id++, .nombre = q, .sub = "App homebrew", .tipo = Tipo::Homebrew});
    for (auto q : {std::pair{"Álbum", "album"}, {"Ajustes", "ajustes"}, {"Usuarios", "usuarios"}, {"Controles", "controles"}, {"Editor de Mii", "mii"}}) k.s.push_back({.id = id++, .nombre = q.first, .sub = "De la consola", .accion = q.second, .tipo = Tipo::Sistema});
    ui.listas(k.j, k.h, k.s);
    std::map<std::string, Boton> B{{"izq", Boton::Izq}, {"der", Boton::Der}, {"arr", Boton::Arr}, {"aba", Boton::Aba}, {"a", Boton::A}, {"b", Boton::B}, {"x", Boton::X}, {"y", Boton::Y}, {"+", Boton::Mas}, {"-", Boton::Menos}, {"l", Boton::L}, {"r", Boton::Rr}, {"zl", Boton::ZL}, {"zr", Boton::ZR}, {"home", Boton::Home}};
    auto cuadro = [&] { k.paso(); ui.paso(1 / 60.f); glBindFramebuffer(GL_FRAMEBUFFER, l.fb[0]); glViewport(0, 0, 1280, 720); ui.dibujar(l); };
    float ax = 0, ay = 0; float &mx = ax, &my = ay; std::stringstream g(v[3]); std::string o; while (g >> o) { if (o.rfind("foto:", 0) == 0) { cuadro(); l.foto(std::string(v[2]) + "/" + o.substr(5) + ".png"); } else if (o.rfind("toca:", 0) == 0) { float a, b; std::sscanf(o.c_str(), "toca:%f,%f", &a, &b); cuadro(); ui.tocar(a, b); } else if (B.count(o)) ui.boton(B[o]); else if (std::isdigit(o[0]) || o[0] == '.') { for (int i = 0; i < std::stof(o) * 60; ++i) cuadro(); } else if (o.rfind("tema:", 0) == 0) ui.tema(k.tem = std::stoi(o.substr(5)), k.prop()); else if (o == "nueva") k.nueva = true; else if (o.rfind("idioma:", 0) == 0) noua::idioma::poner(o.substr(7), std::string(v[1]) + "/recursos/idiomas/"); else if (o.rfind("desc:", 0) == 0) k.desc = std::stof(o.substr(5)); else if (o.rfind("bat:", 0) == 0) { k.bat = std::abs(std::stoi(o.substr(4))); k.carg = o[4] == '-'; } else if (o.rfind("hsv:", 0) == 0) { std::sscanf(o.c_str(), "hsv:%d,%d,%d", &k.hsvp[0], &k.hsvp[1], &k.hsvp[2]); ui.tema(k.tem, k.prop()); } else if (o.rfind("baja:", 0) == 0 || o.rfind("mueve:", 0) == 0) {  float a, b; std::sscanf(o.c_str() + o.find(':') + 1, "%f,%f", &a, &b); cuadro(); if (o[0] == 'b') ui.dedoBaja(a, b); else for (int i = 1; i <= 12; ++i) { ui.dedoMueve(ax + (a - ax) * i / 12, ay + (b - ay) * i / 12, 1 / 60.f); cuadro(); } ax = a; ay = b; } else if (o == "copias") { std::printf("copias=%d\n", l.copias); l.copias = 0; } else if (o == "quieto") { for (int i = 0; i < 12; ++i) cuadro(); } else if (o == "sube") ui.dedoSube(); else if (o.rfind("vista:", 0) == 0) ui.vista = static_cast<Bloqueo>(o[6] - '0'); else if (o == "abpanel") { std::vector<Fila> r; Fila s; s.clase = Fila::Interruptor; s.nombre = "Usar pantalla de bloqueo"; s.si = [] { return true; }; r.push_back(s); for (auto [a, b] : {std::pair{"Juego actual", "Su imagen, esmerilada"}, {"Pantalla de inicio", "Tal cual, esmerilada"}, {"Color del tema", "Sin imágenes"}}) { Fila f{.nombre = a, .sub = b}; f.queda = true; f.separa = r.size() == 1; f.activa = r.size() == 2; r.push_back(f); } Fila v{.nombre = "Ver cómo queda"}; v.separa = true; r.push_back(v); ui.abrirPanel("Pantalla de bloqueo", r, false); } else if (o == "manten") { for (int i = 0; i < 40; ++i) { ui.dedoMueve(mx, my, 1 / 60.f); cuadro(); } } else if (o.rfind("nro:", 0) == 0) { pantallaNro(l, o.substr(4), v[2]); } else if (o == "apaga") { ui.preguntar("¿Desactivar nouaNX? La consola se reinicia con el menú de Nintendo. Se cierra The Legend of Zelda: Tears of the Kingdom. Para volver, abre nouaNX desde el menú homebrew.", {{.nombre = "Cancelar"}, {.nombre = "Desactivar y reiniciar", .roja = true}}); } else if (o == "largo") { std::vector<Fila> r; for (int i = 1; i <= 20; ++i) { Fila f{.nombre = "Opción " + std::to_string(i)}; f.pulsa = [&k, i] { k.reg += "opcion" + std::to_string(i) + " "; }; f.queda = true; r.push_back(f); } ui.abrirPanel("Lista larga", r, false); } else if (o == "ajustes") k.ajustes(); else if (o == "vert") ui.ponVerticales(!ui.verticales); else if (o == "sinhb") ui.ponHomebrew(ui.sinHomebrew); else if (o == "mantenR") { for (int i = 0; i < 27; ++i) cuadro(); if (ui.rAbreRapido()) k.ajustes(); } else if (o == "devboton") k.devBoton = true; else if (o == "musica") { k.mOn = true; k.ui->abrirPanel("Panel rápido", k.panelRapido(), false); k.reproductor(); } else if (o == "tiempo") ui.verTiempo = !ui.verTiempo; else if (o == "bloq") ui.bloquear(); else if (o == "candado") ui.bloquear(true); else if (o == "fondo:foto") ui.fotoInicio = true; else if (o == "fondo:juego") ui.fotoInicio = false; else if (o.rfind("aj:", 0) == 0) k.maqueta(o[3] - '0'); else if (o == "cierra") ui.cerrarTodo(); else if (o == "estado") std::printf("det=%d bri=%d vol=%d bloq=%d panel=%s pag=%d sel=%s abierto=%llu animando=%d [%s]\n", ui.enOpciones(), k.bri, k.vol, ui.bloqueada(), ui.panel().c_str(), int(&ui.visibles() - &ui.pagina(0)), ui.actual() ? ui.actual()->nombre.c_str() : "-", k.ab, ui.animando(), k.reg.c_str()); else std::printf("? %s\n", o.c_str()); }
    if (GLenum e = glGetError()) std::printf("GL error %x\n", e);
}

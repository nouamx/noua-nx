// nouaNX: estado, animaciones y dibujo de la pantalla de inicio (ver Ui.hpp).
#include "Ui.hpp"
#include "Idioma.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace noua {
namespace {
constexpr float W = 1280.f, H = 720.f;
constexpr float kInfoVertical = 132; // en la vista vertical: nombre, tiempo y botón bajo la carátula
const C kBlanco{1, 1, 1, 1}, kTinta{.063f, .082f, .122f, 1};
float lim(float v, float a = 0.f, float b = 1.f) { return std::max(a, std::min(b, v)); }
float mez(float a, float b, float t) { return a + (b - a) * t; }
C mez(C a, C b, float t) { return {mez(a.r, b.r, t), mez(a.g, b.g, t), mez(a.b, b.b, t), mez(a.a, b.a, t)}; }
C alfa(C c, float a) { c.a *= a; return c; }
float curva(float t, float a, float b) { t = lim((t - a) / (b - a)); return t * t * (3 - 2 * t); } // de 0 a 1 entre a y b, sin arrancones
float suave(float t) { t = lim(t); return 1 - (1 - t) * (1 - t) * (1 - t); }
float lejos(C a, C b) { return std::fabs(a.r - b.r) + std::fabs(a.g - b.g) + std::fabs(a.b - b.b) + std::fabs(a.a - b.a); }
float negro(float abre) { const float t = lim((abre - .02f) / .95f); return .5f * t + .5f * t * t * (3 - 2 * t); } // de la tarjeta a la pantalla negra
R mez(R a, R b, float t) { return {mez(a.x, b.x, t), mez(a.y, b.y, t), mez(a.w, b.w, t), mez(a.h, b.h, t)}; }
bool dentro(const R& r, float x, float y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }
size_t largo(unsigned char c) { return c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; }

// El mismo lienzo, con todo lo que se dibuje en él más tenue
class Tenue final : public Lienzo {
public:
    Tenue(Lienzo& l, float a) : m_l(l), m_a(a), m_si(a > .004f) {}
    void fondo(Tex a, Tex b, float m, float p, float v) override { m_l.fondo(a, b, m, p, v); }
    void capa(int n) override { m_l.capa(n); }
    void capturar() override { m_l.capturar(); }
    void cristal(R r, float rad, float t, float luz, float a, float b, float cl, C c, C c2, float li) override { if (m_si) m_l.cristal(r, rad, t, luz, a * m_a, b, cl, c, c2, li); }
    void lente(R r, float rad, float z, float d, float a) override { if (m_si) m_l.lente(r, rad, z, d, a * m_a); }
    void recorte(const R* r) override { m_l.recorte(r); }
    void imagen(Tex t, R r, float rad, float a) override { if (m_si) m_l.imagen(t, r, rad, a * m_a); }
    void caja(R r, C c, float rad) override { if (m_si) m_l.caja(r, alfa(c, m_a), rad); }
    void contorno(R r, C c, float rad, float g) override { if (m_si) m_l.contorno(r, alfa(c, m_a), rad, g); }
    void texto(const std::string& s, float x, float cy, Fuente f, C c) override { if (m_si) m_l.texto(s, x, cy, f, alfa(c, m_a)); }
    float ancho(const std::string& s, Fuente f) override { return m_l.ancho(s, f); }
    void icono(const char* n, float cx, float cy, float t, C c) override { if (m_si) m_l.icono(n, cx, cy, t, alfa(c, m_a)); }
private:
    Lienzo& m_l;
    float m_a;
    bool m_si;
};

// Tecla redonda (A, B, X...) o alargada (L, ZL...)
void esmerilRojo(Lienzo& l, R r, float a) { // deja pasar el cristal de la tarjeta, que ya viene borroso
    constexpr float m = 5; // lo mismo por los cuatro lados; el marco de la selección tiene radio 22, y este sigue su curva
    r = {r.x + m, r.y + m, r.w - 2 * m, r.h - 2 * m};
    const float rad = std::min(22 - m, r.h / 2);
    l.caja(r, {.80f, .10f, .18f, .58f * a}, rad);
    l.contorno(r, {1, .62f, .66f, .55f * a}, rad, 1.5f);
}
void tecla(Lienzo& l, const char* s, float cx, float cy, float d, C fondo, C letra, bool alargada = false) {
    const std::string q = s;
    if (q == "+" || q == "−") { // dibujados: en la letra quedan descentrados
        const float m = std::round(d * .39f), g = std::max(2.f, d * .092f); // como las letras
        l.caja({cx - d / 2, cy - d / 2, d, d}, fondo, d / 2);
        l.caja({cx - m / 2, cy - g / 2, m, g}, letra, g / 2);
        if (q == "+") l.caja({cx - g / 2, cy - m / 2, g, m}, letra, g / 2);
        return;
    }
    const float w = alargada ? std::max(d, l.ancho(s, F14) + 14.f) : d;
    l.caja({cx - w / 2, cy - d / 2, w, d}, fondo, alargada ? 8.f : d / 2);
    const Fuente f = alargada || d < 30 ? F14 : F16;
    l.texto(s, cx - l.ancho(s, f) / 2, cy, f, letra);
}
// txt: el color del texto que tiene al lado
void interruptor(Lienzo& l, float der, float cy, bool si, C txt, float a) {
    const R r{der - 54, cy - 16, 54, 32};
    const C bola = txt.r > .5f ? kTinta : kBlanco;
    l.caja(r, alfa(txt, (si ? .96f : .26f) * a), 16);
    l.caja({si ? r.x + 26 : r.x + 4, r.y + 4, 24, 24}, alfa(si ? bola : kBlanco, a), 12);
}
void barra(Lienzo& l, float der, float cy, float largo, int v, C txt, float a) {
    const R r{der - largo, cy - 6, largo, 12};
    l.caja(r, alfa(txt, .23f * a), 6);
    if (v > 0) l.caja({r.x, r.y, std::max(12.f, r.w * lim(v / 100.f)), r.h}, alfa(txt, a), 6);
}
void bateria(Lienzo& l, float x, float cy, const Estado& e, C txt) {
    l.contorno({x, cy - 7, 27, 14}, txt, 4.5f, 2);
    l.caja({x + 28.5f, cy - 2.5f, 2.5f, 5}, txt, 1);
    const bool tinta = txt.r < .5f;
    const float w = 19.f * lim(e.carga / 100.f);
    l.caja({x + 4, cy - 3, std::max(3.f, w), 6}, alfa(e.cargando ? (tinta ? C{.08f, .5f, .2f, 1} : C{.55f, 1.f, .62f, 1}) : e.carga <= 15 ? (tinta ? C{.75f, .12f, .1f, 1} : C{1, .45f, .4f, 1}) : txt, txt.a), 1.5f);
}
void wifi(Lienzo& l, float cx, float cy, float t, C c, const Estado& e) { // lo que falta de señal, tenue
    cy -= t / 24; // en su archivo está un poco abajo del centro
    const int n = e.wifi ? std::clamp(e.senal, 1, 3) : 0;
    if (n == 3) return l.icono("wifi", cx, cy, t, c);
    l.icono("wifi", cx, cy, t, alfa(c, .3f));
    if (n) l.icono(n == 1 ? "wifi-1" : "wifi-2", cx, cy, t, c);
}
// Un nombre sin mayúsculas ni letras altas ("noua") se ve abajo del centro: cuánto subirlo
float sube20(const std::string& s) { return s.find_first_not_of("acegmnopqrsuvwxyz ._-") == std::string::npos ? -1.8f : 0; }
} // namespace

void Muelle::paso(float dt, float k, float z) {
    const int n = std::max(1, static_cast<int>(std::ceil(dt / .008f)));
    dt /= n;
    for (int i = 0; i < n; ++i) {
        s += (-k * (v - t) - 2 * z * std::sqrt(k) * s) * dt;
        v += s * dt;
    }
    if (quieto(.0004f)) { v = t; s = 0; } // (los que van de 0 a 1 mueven cientos de píxeles: más grueso se nota el salto)
}
bool Muelle::quieto(float e) const { return std::fabs(v - t) < e && std::fabs(s) < e * 8; }

std::vector<Fila> filasNotas(const std::string& md) {
    std::vector<Fila> r;
    std::istringstream in(md);
    for (std::string t; std::getline(in, t);) {
        while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back();
        std::size_t sangria = 0;
        while (sangria < t.size() && t[sangria] == ' ') ++sangria;
        t.erase(0, sangria);
        if (t.rfind("<!--", 0) == 0) { if (t.find("detalle") != std::string::npos) break; continue; } // lo de abajo es el detalle: solo en GitHub
        for (const char* m : {"**", "__", "`"}) for (std::size_t k; (k = t.find(m)) != std::string::npos;) t.erase(k, std::strlen(m));
        const bool titulo = t.rfind("#", 0) == 0;
        while (!t.empty() && (t[0] == '#' || t[0] == ' ')) t.erase(0, 1);
        if (t.empty() || t.rfind("Instalación", 0) == 0) continue;
        const bool punto = t.size() > 1 && (t[0] == '-' || t[0] == '*') && t[1] == ' ';
        if (!punto && !titulo && sangria && !r.empty() && r.back().parrafo) { r.back().nombre += " " + t; continue; } // sigue el renglón de arriba
        if (punto) t = (sangria ? "      – " : "• ") + t.substr(2);
        Fila d;
        d.clase = Fila::Dato;
        d.nombre = t;
        (titulo ? d.grupo : d.parrafo) = true;
        r.push_back(std::move(d));
    }
    if (!r.empty()) { // lo completo, en el repositorio
        Fila d;
        d.clase = Fila::Dato;
        d.parrafo = d.separa = true;
        d.nombre = idioma::ver("Para ver los cambios completos y detallados, visita el repositorio en GitHub:") + " github.com/nouamx/nouaNX/releases";
        r.push_back(std::move(d));
    }
    return r;
}

std::string recorta(Lienzo& l, const std::string& s0, Fuente f, float w) {
    const std::string s = idioma::ver(s0); // se recorta ya traducido
    if (l.ancho(s, f) <= w) return s;
    std::string r;
    for (size_t i = 0; i < s.size();) {
        const size_t n = largo(static_cast<unsigned char>(s[i]));
        if (l.ancho(r + s.substr(i, n) + "…", f) > w) break;
        r += s.substr(i, n);
        i += n;
    }
    while (!r.empty() && r.back() == ' ') r.pop_back();
    return r + "…";
}

std::vector<std::string> renglones(Lienzo& l, const std::string& s, Fuente f, float w, int max) {
    std::vector<std::string> out;
    std::string linea, resto = s;
    while (!resto.empty()) {
        const size_t e = resto.find(' ');
        const std::string pal = resto.substr(0, e);
        const std::string prueba = linea.empty() ? pal : linea + " " + pal;
        if (linea.empty() || l.ancho(prueba, f) <= w) {
            linea = prueba;
            resto = e == std::string::npos ? "" : resto.substr(e + 1);
        } else {
            if (static_cast<int>(out.size()) == max - 1) { linea += " " + resto; resto.clear(); break; }
            out.push_back(linea);
            linea.clear();
        }
    }
    if (!linea.empty()) out.push_back(linea);
    for (auto& o : out) o = recorta(l, o, f, w);
    return out;
}

std::vector<std::uint8_t> paisajeSuave(int w, int h, std::uint32_t o, std::uint32_t m, std::uint32_t c, int semilla) {
    auto col = [](std::uint32_t x) { return C{((x >> 16) & 255) / 255.f, ((x >> 8) & 255) / 255.f, (x & 255) / 255.f, 1}; };
    const C co = col(o), cm = col(m), cc = col(c), capas[3] = {cc, mez(cm, cc, .45f), mez(co, cm, .6f)};
    std::vector<std::uint8_t> px(static_cast<size_t>(w) * h * 4);
    for (int x = 0; x < w; ++x) {
        float cresta[5];
        for (int i = 0; i < 5; ++i) {
            const float u = static_cast<float>(x) / h * 1.1f + i * 1.7f + semilla * .9f;
            cresta[i] = .3f + .16f * i + .11f * (std::sin(u * 2.1f) + .5f * std::sin(u * 4.7f + 1) + .24f * std::sin(u * 11 + 2)) * .75f;
        }
        for (int y = 0; y < h; ++y) {
            const float fy = static_cast<float>(y) / h;
            C p = mez(co, cm, fy);
            for (int i = 0; i < 5; ++i) {
                const float cubre = lim((fy - cresta[i]) * h / 1.5f + .5f);
                if (cubre > 0) p = mez(p, mez(capas[i % 3], i % 2 ? cm : co, lim(fy)), cubre);
            }
            std::uint8_t* q = &px[(static_cast<size_t>(y) * w + x) * 4];
            q[0] = static_cast<std::uint8_t>(lim(p.r) * 255);
            q[1] = static_cast<std::uint8_t>(lim(p.g) * 255);
            q[2] = static_cast<std::uint8_t>(lim(p.b) * 255);
            q[3] = 255;
        }
    }
    return px;
}

std::string claveOrden(const std::string& s) {
    static const std::pair<const char*, const char*> k[] = {{"á", "a"}, {"à", "a"}, {"ä", "a"}, {"â", "a"}, {"ã", "a"}, {"å", "a"}, {"ā", "a"}, {"Á", "a"}, {"À", "a"}, {"Ä", "a"}, {"Â", "a"}, {"Ã", "a"}, {"Å", "a"}, {"Ā", "a"},
        {"é", "e"}, {"è", "e"}, {"ë", "e"}, {"ê", "e"}, {"ē", "e"}, {"É", "e"}, {"È", "e"}, {"Ë", "e"}, {"Ê", "e"}, {"Ē", "e"}, {"í", "i"}, {"ì", "i"}, {"ï", "i"}, {"î", "i"}, {"ī", "i"}, {"Í", "i"}, {"Ì", "i"}, {"Ï", "i"}, {"Î", "i"}, {"Ī", "i"},
        {"ó", "o"}, {"ò", "o"}, {"ö", "o"}, {"ô", "o"}, {"õ", "o"}, {"ø", "o"}, {"ō", "o"}, {"Ó", "o"}, {"Ò", "o"}, {"Ö", "o"}, {"Ô", "o"}, {"Õ", "o"}, {"Ø", "o"}, {"Ō", "o"}, {"ú", "u"}, {"ù", "u"}, {"ü", "u"}, {"û", "u"}, {"ū", "u"},
        {"Ú", "u"}, {"Ù", "u"}, {"Ü", "u"}, {"Û", "u"}, {"Ū", "u"}, {"ç", "c"}, {"Ç", "c"}, {"ñ", "n~"}, {"Ñ", "n~"}, {"™", ""}, {"®", ""}, {"©", ""}, {"’", ""}, {"¡", ""}, {"¿", ""}};
    std::string r;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const size_t n = largo(c);
        const std::string x = s.substr(i, n);
        i += n;
        if (c < 0x80) {
            if (std::isalnum(c)) r += static_cast<char>(std::tolower(c));
            else if (c == ' ' && !r.empty() && r.back() != ' ') r += ' ';
            continue;
        }
        const auto* f = std::find_if(std::begin(k), std::end(k), [&](const auto& p) { return x == p.first; });
        r += f != std::end(k) ? f->second : x;
    }
    return r.empty() ? s : r;
}

// ---------------------------------------------------------------- tema

const Tono& tono(int i) {
    static const Tono t[] = {
        {"Transparente", {.74f, .82f, .90f, 1}, {.20f, .25f, .32f, 0}, .36f},
        {"Oscuro", {.16f, .18f, .23f, 1}, {.075f, .09f, .125f, 0}, 0},
        {"Claro/Oscuro", {.93f, .94f, .96f, 1}, {.50f, .53f, .58f, 1}, 0},
        {"Claro", {.93f, .94f, .96f, 1}, {.50f, .53f, .58f, 1}, 0},
        {"Adaptativo", {.98f, .45f, .25f, 1}, {}, 0},
        {"Personalizado", {}, {}, 0},
        {"Transparente/Oscuro", {.74f, .82f, .90f, 1}, {.20f, .25f, .32f, 0}, 0},
    };
    return t[i == kAdaptativo ? 4 : i == kPersonalizado ? 5 : i == kTransOscuro ? 6 : std::clamp(i, 0, 3)];
}
C deHsv(float h, float s, float v) {
    h = (h - std::floor(h)) * 6;
    const float f = h - std::floor(h), p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (static_cast<int>(h) % 6) {
        case 0: return {v, t, p, 1};
        case 1: return {q, v, p, 1};
        case 2: return {p, v, t, 1};
        case 3: return {p, q, v, 1};
        case 4: return {t, p, v, 1};
        default: return {v, p, q, 1};
    }
}
void aHsv(C c, float& h, float& s, float& v) {
    v = std::max({c.r, c.g, c.b});
    const float d = v - std::min({c.r, c.g, c.b});
    s = v > 0 ? d / v : 0;
    h = d <= 0 ? 0 : c.r >= v ? (c.g - c.b) / d : c.g >= v ? 2 + (c.b - c.r) / d : 4 + (c.r - c.g) / d;
    h /= 6;
    if (h < 0) h += 1;
}
bool coloresDe(const std::uint8_t* px, int w, int alto, C out[2]) {
    constexpr int N = 36; // cada 10 grados
    double peso[N] = {}, suma[N][3] = {}, total = 0;
    const int salto = std::max(1, w * alto / 12000);
    int n = 0;
    for (int i = 0; i < w * alto; i += salto) {
        const std::uint8_t* q = px + static_cast<size_t>(i) * 4;
        if (q[3] < 128) continue;
        ++n;
        float h, s, v;
        aHsv({q[0] / 255.f, q[1] / 255.f, q[2] / 255.f, 1}, h, s, v);
        if (s < .22f || v < .18f) continue; // grises y casi negros no dicen nada
        const double p = std::pow(s, 1.4) * v;
        const int k = std::min(N - 1, static_cast<int>(h * N));
        peso[k] += p; total += p;
        suma[k][0] += p * q[0] / 255; suma[k][1] += p * q[1] / 255; suma[k][2] += p * q[2] / 255;
    }
    if (!n || total / n < .03) return false;
    auto grupo = [&](int k) { return peso[(k + N - 1) % N] + peso[k] + peso[(k + 1) % N]; };
    auto mejor = [&](int lejos) {
        int b = -1;
        for (int k = 0; k < N; ++k) {
            const int d = std::abs(k - lejos), dist = std::min(d, N - d);
            if ((lejos < 0 || dist >= 4) && (b < 0 || grupo(k) > grupo(b))) b = k;
        }
        return b;
    };
    auto color = [&](int k) {
        C c{0, 0, 0, 1};
        double p = 0;
        for (int d : {N - 1, 0, 1}) { const int i = (k + d) % N; p += peso[i]; c.r += static_cast<float>(suma[i][0]); c.g += static_cast<float>(suma[i][1]); c.b += static_cast<float>(suma[i][2]); }
        const float q = p > 0 ? static_cast<float>(1 / p) : 0;
        c.r *= q; c.g *= q; c.b *= q;
        float h, s, v;
        aHsv(c, h, s, v);
        return deHsv(h, std::max(s, .6f), std::max(v, .75f)); // vivo: la imagen puede ser oscura
    };
    const int a = mejor(-1), b = mejor(a);
    out[0] = color(a);
    out[1] = b >= 0 && grupo(b) > grupo(a) * .16 ? color(b) : mez(out[0], kBlanco, .25f);
    return true;
}
namespace {
C aVidrio(C c) { // tan oscuro como haga falta para leer letras blancas, sin perder su matiz
    float h, s, v;
    aHsv(c, h, s, v);
    const C m = deHsv(h, s, 1);
    const float L = .2126f * m.r + .7152f * m.g + .0722f * m.b, k = std::min(1.f, .52f / L);
    return {c.r * k, c.g * k, c.b * k, 1};
}
} // namespace
void Ui::tema(int cual, C propio, bool deGolpe) {
    m_cual = cual;
    m_propio = propio;
    const Tono& t = tono(cual);
    m_claro.t = t.claro;
    if (cual == kAdaptativo) adaptar();
    else m_tonoT = m_tono2T = cual == kPersonalizado ? aVidrio(propio) : t.vidrio;
    if (deGolpe || quietud) { m_claro.fija(m_claro.t); m_tono = m_tonoT; m_tono2 = m_tono2T; }
}
void Ui::adaptar() { // solo los colores del juego
    const Elem* ab = m_bloqE.v > .005f && vista != Bloqueo::Inicio ? elemAbierto() : nullptr;
    const Elem* e = ab ? ab : actual();
    C c[2] = {{.42f, .47f, .55f, 1}, {.42f, .47f, .55f, 1}}; // su imagen no tiene color
    if (e) con.colores(*e, c);
    m_tonoT = aVidrio(c[0]);
    m_tono2T = aVidrio(c[1]);
}
void Ui::vidrio(Lienzo& l, R r, float rad, float ti, float lu, float al, float ac, float liso, float hacia) {
    r = gel(r);
    const float c = lim(m_claro.v);
    const float encima = ti >= .45f ? 1 : hacia; // lo que tapa otras cosas (paneles, opciones) conserva parte del esmerilado para poder leerse
    ti = mez(ti, std::max(ti, .5f), hacia); // (hacia: cuánto lleva una cápsula de volverse panel)
    const float pinta = ti + (.68f - ti) * .68f * m_tono.a; // con color, hace falta un poco más para que se note
    l.cristal(r, rad, mez(std::max(ti, pinta), mez(ti * .22f, .28f, encima), c), lu + c * .12f * (1 - ac), al, ac, c * mez(1, .15f, encima), m_tono, m_tono2, liso);
}
R Ui::gel(R r, int donde) const { // lo que se toca crece un poco y se estira hacia el dedo
    if (m_gelP != donde || quietud || !dentro(r, m_g0x, m_g0y)) return r;
    const float g = m_gel.v * (r.w > 500 ? 3.f : 4.5f), x = m_gsx.v, y = m_gsy.v;
    return {r.x - g + std::min(0.f, x), r.y - g + std::min(0.f, y), r.w + 2 * g + std::fabs(x), r.h + 2 * g + std::fabs(y)};
}
R Ui::foco(Foco& f, R r) {
    const float q[] = {r.x, r.y, r.w, r.h};
    Muelle* m[] = {&f.x, &f.y, &f.w, &f.h};
    for (int i = 0; i < 4; ++i) { if (!f.hay || quietud) m[i]->fija(q[i]); else m[i]->t = q[i]; }
    f.hay = true;
    const float vx = std::min(1.f, std::fabs(f.x.s) / 1800), vy = std::min(1.f, std::fabs(f.y.s) / 1400); // se estira hacia donde corre
    const float dx = 14 * vx - 8 * vy, dy = 14 * vy - 8 * vx;
    return {f.x.v - dx / 2, f.y.v - dy / 2, f.w.v + dx, f.h.v + dy};
}
void Ui::pasoFoco(Foco& f, float dt) {
    f.x.paso(dt, 360, .74f); f.y.paso(dt, 360, .74f); f.w.paso(dt, 300, .8f); f.h.paso(dt, 300, .8f);
}
void Ui::dibujaFoco(Lienzo& l, R r, float rad, float a) {
    rad = std::min(rad, std::min(r.w, r.h) / 2);
    l.caja(r, realce(a), rad);
    l.contorno(r, letra(a), rad, 2);
}
C Ui::letra(float a, float ac) const { return alfa(mez(kBlanco, kTinta, lim((ac - .3f) / .4f)), a); }
C Ui::realce(float a) const { return {1, 1, 1, .17f * a}; }
void Ui::teclaEn(Lienzo& l, const char* s, float cx, float cy, float d, float a, bool alargada) {
    const C c = letra();
    tecla(l, s, cx, cy, d, alfa(c, .9f * a), alfa(c.r > .5f ? C{.043f, .059f, .086f, 1} : kBlanco, a), alargada);
}

// ---------------------------------------------------------------- listas y selección

const Elem* Ui::actual() const {
    const auto& v = m_pag[m_p];
    return m_sel[m_p] >= 0 && m_sel[m_p] < static_cast<int>(v.size()) ? &v[static_cast<size_t>(m_sel[m_p])] : nullptr;
}
const Elem* Ui::elemAbierto() const {
    if (const std::uint64_t id = con.abierto())
        for (const auto& p : m_pag)
            for (const Elem& e : p)
                if (e.id == id) return &e;
    return nullptr;
}
bool Ui::esAbierto(const Elem& e) const { return e.id && e.id == con.abierto(); }

std::string Ui::horas(const Elem& e, bool siempre) const {
    if (e.tipo != Tipo::Juego && !e.sub.empty()) return e.sub;
    if (!verTiempo && !siempre) return ""; // oculto solo en el inicio: en las opciones se ve
    const std::uint64_t m = e.segundos / 60;
    if (m < 1) return "Sin jugar";
    return m < 60 ? std::to_string(m) + " min jugados" : std::to_string(m / 60) + " h jugadas";
}

void Ui::listas(std::vector<Elem> j, std::vector<Elem> h, std::vector<Elem> s) {
    std::vector<Elem>* nuevas[3] = {&j, &h, &s};
    const std::uint64_t visto = actual() ? actual()->id : 0;
    bool iguales = true;
    for (int p = 0; p < 3; ++p) {
        const std::uint64_t id = m_sel[p] < static_cast<int>(m_pag[p].size()) ? m_pag[p][static_cast<size_t>(m_sel[p])].id : 0;
        if (p == m_p) {
            iguales = nuevas[p]->size() == m_pag[p].size();
            for (size_t i = 0; iguales && i < m_pag[p].size(); ++i) iguales = (*nuevas[p])[i].id == m_pag[p][i].id;
        }
        m_pag[p] = std::move(*nuevas[p]);
        m_sel[p] = std::clamp(m_sel[p], 0, std::max(0, static_cast<int>(m_pag[p].size()) - 1));
        for (size_t i = 0; i < m_pag[p].size(); ++i)
            if (id && m_pag[p][i].id == id) m_sel[p] = static_cast<int>(i);
    }
    if (!iguales) armar();
    if (m_det && (!actual() || actual()->id != visto)) m_det = false; // la borraron
    colocar();
    if (!iguales) // en su lugar, sin desfile
        for (auto& t : m_t)
            for (Muelle* q : {&t.x, &t.y, &t.w, &t.h, &t.o, &t.m, &t.cw, &t.ch, &t.wh}) q->fija(q->t);
}

void Ui::elegir(std::uint64_t id, int pagina) {
    for (int p = 0; p < 3; ++p)
        if (pagina < 0 || p == pagina)
        for (size_t i = 0; i < m_pag[p].size(); ++i)
            if (m_pag[p][i].id == id) {
                if (p == 1 && sinHomebrew) continue; // (su pestaña no se ve)
                if (m_p != p) { m_p = p; armar(); }
                m_sel[p] = static_cast<int>(i);
                colocar();
                for (auto& t : m_t)
                    for (Muelle* q : {&t.x, &t.y, &t.w, &t.h, &t.o, &t.m, &t.cw, &t.ch, &t.wh}) q->fija(q->t);
                return;
            }
}

void Ui::volverDeJuego(std::uint64_t id) {
    elegir(id);
    if (const Elem* e = actual(); e && e->id == id && !quietud) { m_lanzaE = *e; m_vuelve = 1; }
}

void Ui::armar() {
    m_t.assign(lista().size(), {});
    for (size_t i = 0; i < m_t.size(); ++i) {
        Ficha3& t = m_t[i];
        t.x.fija(W + 100 + std::min<size_t>(i, 12) * 80.f);
        t.y.fija(250); t.w.fija(190); t.h.fija(190); t.m.fija(7); t.cw.fija(176); t.ch.fija(176); t.a.fija(1);
    }
}

void Ui::colocar() {
    if (m_t.size() != lista().size()) armar();
    const int s = sel();
    const bool D = m_det;
    m_dv.t = D ? 1 : 0;
    m_nombre.t = m_todo && !D ? 1 : 0;
    const int n_ = static_cast<int>(m_t.size()), tope = std::max(0, (n_ - 1) / 6 - 2);
    if (m_cambio || !m_todo) m_arriba = std::max(0, s / 6 - 2);
    else if (m_g != Gesto::Todo) m_arriba = std::min(std::clamp(m_arriba, s / 6 - 2, s / 6), tope);
    m_arriba = std::max(0, m_arriba);
    const float arriba = m_g == Gesto::Todo ? m_pos : static_cast<float>(m_arriba);
    for (int i = 0; i < static_cast<int>(m_t.size()); ++i) {
        Ficha3& t = m_t[static_cast<size_t>(i)];
        const bool f = i == s, ab = esAbierto(lista()[static_cast<size_t>(i)]);
        const int fila = i / 6;
        if (m_todo) {
            const float z = f ? 170.f : 154.f;
            t.x.t = 118 + (i % 6) * 178 + (154 - z) / 2;
            t.y.t = 112 + (fila - arriba) * 172 + (154 - z) / 2;
            t.y.t += 130 * (lim(fila - arriba - 2) - lim(arriba - fila));
            t.w.t = t.h.t = z;
            t.o.t = 0;
        } else if (verticales) { // todas con su carátula; la elegida, más grande y con su información abajo
            constexpr float kW0 = 168, kW1 = 262, kPaso = 186;
            auto X = [&](int k, int e) { return k < e ? 150.f - (e - k) * kPaso : k == e ? 150.f : 150.f + kW1 + 18 + (k - e - 1) * kPaso; };
            float p = static_cast<float>(s), orilla = 0;
            if (m_g == Gesto::Fila) { p = std::clamp(m_pos, 0.f, static_cast<float>(std::max(0, n_ - 1))); orilla = (p - m_pos) * 90; }
            const int i0 = static_cast<int>(p), i1 = std::min(i0 + 1, std::max(0, n_ - 1));
            const float fr = p - i0, o = std::max(0.f, 1 - std::fabs(i - p));
            t.x.t = X(i, i0) + (X(i, i1) - X(i, i0)) * fr + orilla;
            t.w.t = kW0 + (kW1 - kW0) * o;
            t.o.t = o; // (el alto y la altura, abajo: dependen de la orilla)
        } else {
            t.w.t = f ? 664 : 190;
            t.h.t = f ? 312 : 190;
            t.x.t = f ? 150.f : i < s ? 150.f - (s - i) * 212 : 150.f + 664 + 22 + (i - s - 1) * 212;
            t.y.t = f ? 186 : 247;
            t.o.t = f ? 1 : 0;
            if (m_g == Gesto::Fila) { // entre una tarjeta y otra: la del frente se encoge mientras crece la que sigue
                const float p = std::clamp(m_pos, 0.f, static_cast<float>(n_ - 1)), o = std::max(0.f, 1 - std::fabs(i - p));
                const int i0 = static_cast<int>(p);
                const float x0 = 150 - (p - i0) * 212 + (p - m_pos) * 90; // en las orillas cede un poco
                t.x.t = i <= i0 ? x0 - (i0 - i) * 212 : x0 + 190 + 474 * (1 - (p - i0)) + 22 + (i - i0 - 1) * 212 + (i > i0 + 1 ? 474 * (p - i0) : 0);
                t.w.t = 190 + 474 * o; t.h.t = 190 + 122 * o; t.y.t = 247 - 61 * o; t.o.t = o;
            }
        }
        t.a.t = m_todo && !m_cambio && t.salto == Salto::No ? 1 - lim(1.7f * std::max(fila - arriba - 2, arriba - fila)) : 1; // las que salen se desvanecen
        if (!m_cambio && t.salto == Salto::Pega) t.salto = Salto::No;
        if (m_cambio) t.salto = fila == s / 6 ? Salto::No : m_cambio == 1 ? Salto::Entra : Salto::Sale;
        if (t.salto == Salto::Sale && m_cambio) t.hx = t.x.v + 1320;
        t.wh.t = ab ? 1 : 0;
        t.m.t = ab ? 12 : m_todo ? 7 : 7 + 5 * t.o.t;
        t.cw.t = t.ch.t = t.h.t - 2 * t.m.t;
        if (verticales && !m_todo) { // la carátula es de 2:3; las carátulas quedan centradas a la misma altura
            t.m.t = ab ? 12 : 6 + 2 * t.o.t;
            t.cw.t = t.w.t - 2 * t.m.t;
            t.ch.t = t.cw.t * 1.5f;
            t.h.t = t.ch.t + 2 * t.m.t + kInfoVertical * t.o.t;
            t.y.t = 292.5f - t.m.t - t.ch.t / 2;
        }
        if (D) {
            if (f) {
                t.x.t = 56; t.y.t = 100; t.w.t = 1168; t.h.t = 524; t.o.t = 1; t.m.t = 14; t.cw.t = 331; t.ch.t = 496;
            } else if (m_todo) t.y.t += i % 6 < s % 6 || fila < s / 6 ? -H : H;
            else t.x.t += i < s ? -500 : W;
        }
        if (quietud) {
            t.salto = Salto::No;
            for (Muelle* q : {&t.x, &t.y, &t.w, &t.h, &t.o, &t.m, &t.cw, &t.ch, &t.wh}) q->fija(q->t);
        }
    }
    if (m_cambio) { m_cambio = 0; m_suave = m_reloj + 1.5f; }
    m_par.t = (static_cast<float>(s) / std::max<size_t>(1, lista().size() - 1) - .5f) * .045f;
    if (quietud) m_par.fija(0);
    if (m_dockListo && m_g != Gesto::Dock) { m_lx.t = m_dockX[m_p]; m_lw.t = m_dockW[m_p]; }
}

void Ui::aviso(const std::string& s) { m_aviso = s; m_avisoT = 2.4f; m_avisoE.t = 1; }

bool Ui::animando() const {
    if ((m_panel.abierto && m_casP < kCasPFin) || (m_menu.abierto && m_casM < kCasMFin) || m_g > Gesto::Muerto || std::fabs(m_panel.vel) > 8 || m_lanza > 0 || m_vuelve > 0 || m_fm < 1 || m_avisoT > 0 || !m_avisoE.quieto(.01f) || !m_panel.e.quieto(.0008f) || !m_menu.e.quieto(.0008f) || !m_panel.b.quieto(.0008f) || !m_panel.g.quieto(.0008f) || !m_bat.quieto(.004f) || !m_cap.quieto(.003f) || !m_menu.b.quieto(.0008f) || (m_tibias < 12 && !panelVisible() && !m_bloq)
        || !m_panel.fo.y.quieto() || !m_panel.fo.x.quieto() || !m_menu.fo.y.quieto() || !m_foD.y.quieto() || !m_foD.x.quieto()
        || !m_lev.quieto(.004f) || !m_gel.quieto(.01f) || !m_gsx.quieto(.1f) || !m_gsy.quieto(.1f) || !m_barL.quieto(.01f) || m_barT > 0
        || lejos(m_tono, m_tonoT) > .004f || lejos(m_tono2, m_tono2T) > .004f
        || !m_claro.quieto(.004f) || !m_bloqE.quieto(.004f) || !m_tec.e.quieto(.004f) || !m_dv.quieto(.004f) || m_cas != (m_dv.t > 0 ? kCasFin : 0.f) || !m_lx.quieto() || !m_nombre.quieto(.01f) || !m_par.quieto(.0002f)) return true;
    if (m_respira) return true;
    for (const auto& t : m_t)
        if (t.salto != Salto::No || !t.x.quieto() || !t.y.quieto() || !t.w.quieto() || !t.cw.quieto() || !t.wh.quieto(.01f)) return true;
    return false;
}

bool Ui::escenaQuieta() const {
    if (m_lanza > 0 || m_vuelve > 0 || m_fm < 1 || lejos(m_tono, m_tonoT) > .004f || lejos(m_tono2, m_tono2T) > .004f || !m_claro.quieto(.004f)
        || !m_bloqE.quieto(.004f) || !m_dv.quieto(.004f) || m_cas != (m_dv.t > 0 ? kCasFin : 0.f) || !m_lx.quieto() || !m_lev.quieto(.004f) || !m_nombre.quieto(.01f) || !m_par.quieto(.0002f)) return false;
    for (const auto& t : m_t)
        if (t.salto != Salto::No || !t.x.quieto() || !t.y.quieto() || !t.w.quieto() || !t.wh.quieto(.01f)) return false;
    return true;
}

// ---------------------------------------------------------------- paneles

void Ui::abrirAjustes(std::vector<Fila> s) {
    const bool ya = m_panel.grande && (m_panel.abierto || m_panel.e.v > .5f); // (B lo acaba de cerrar para volver aquí)
    const int n = static_cast<int>(s.size());
    int i = ya ? m_lado.i : -1;
    if (i < 0 || i >= n) { i = 0; while (i + 1 < n && s[static_cast<size_t>(i)].clase == Fila::Dato) ++i; }
    for (int k = 0; k < n; ++k) {
        Fila& f = s[static_cast<size_t>(k)];
        f.queda = true;
        f.callada = true;
        if (f.clase == Fila::Dato) continue;
        f.pulsa = [this, k, va = std::move(f.pulsa)] {
            m_lado.i = k;
            for (size_t q = 0; q < m_lado.f.size(); ++q) m_lado.f[q].activa = static_cast<int>(q) == k;
            m_entraAj = true;
            if (va) va();
            m_entraAj = false;
        };
    }
    m_lado.f = std::move(s);
    m_lado.i = i;
    m_panel.grande = true;
    m_panel.g.t = 1;
    m_mudo = ya;
    abrirSeccion();
    m_mudo = false;
    m_panel.enLado = true;
}
void Ui::abrirSeccion() {
    if (m_lado.i < 0 || m_lado.i >= static_cast<int>(m_lado.f.size())) return;
    const Fila f = m_lado.f[static_cast<size_t>(m_lado.i)];
    if (f.pulsa) f.pulsa();
}
R Ui::finPanel() const {
    const float x = m_panel.izq ? 28 : W - 428, g = std::clamp(m_panel.g.v, 0.f, 1.05f);
    return {mez(x, 56.f, g), mez(28.f, 100.f, g), mez(400.f, W - 112.f, g), mez(664.f, 524.f, g)}; // grande: como la información de un juego
}

void Ui::abrirPanel(std::string titulo, std::vector<Fila> f, bool izq, std::function<void()> atras) {
    if (!m_entraAj && !m_panel.abierto && m_panel.e.v < .5f) { m_panel.grande = m_panel.enLado = false; m_panel.g.fija(0); } // abre de nuevo: el de siempre
    if (m_panel.grande) izq = false;
    const bool mismo = m_panel.abierto && m_panel.titulo == titulo;
    const int i = mismo ? std::min<int>(m_panel.i, std::max<int>(0, static_cast<int>(f.size()) - 1)) : 0;
    const bool cambia = !m_panel.abierto && m_panel.e.v > .9f && m_panel.izq == izq; // de un panel a otro: sin salir
    if (!mismo && !cambia && (!panelVisible() || m_panel.izq != izq)) { // (si apenas se cerraba, sigue desde donde iba)
        m_panel.tirado = false;
        m_panel.e.fija(0); m_panel.b.fija(0);
        m_casP = 0; }
    m_panel.atras = std::move(atras);
    m_panel.tecla = nullptr;
    m_panel.titulo = std::move(titulo);
    m_panel.f = std::move(f);
    m_panel.izq = izq;
    m_panel.abierto = true;
    m_panel.i = i;
    if (!mismo) {
        m_panel.desp = m_panel.vel = 0;
        m_panel.libre = false;
        m_panel.fo.hay = false;
        m_barP = nullptr;
        m_copiaP = -1;
        for (size_t k = 0; k < m_panel.f.size(); ++k)
            if (m_panel.f[k].activa) m_panel.i = static_cast<int>(k);
        if (m_panel.grande) m_casP = 0; // otra sección: sus renglones llegan uno tras otro
        if (!m_mudo) con.sonido("show_modal");
    }
    while (m_panel.i + 1 < static_cast<int>(m_panel.f.size()) && m_panel.f[static_cast<size_t>(m_panel.i)].clase == Fila::Dato) ++m_panel.i;
    m_bat.t = m_panel.titulo == "Panel rápido";
    if (m_panel.e.v <= 0) m_bat.fija(m_bat.t); // al abrirse ya viene en la cápsula
    m_panel.e.t = 1;
    if (quietud) m_panel.e.fija(1);
}
void Ui::preguntar(std::string titulo, std::vector<Fila> f) {
    m_menu = {};
    m_menu.de = m_panel.e.v > .4f || (m_det && m_di) ? m_rFoco : m_ult == Boton::X ? m_rX : m_rJugar;
    m_menu.titulo = std::move(titulo);
    m_menu.f = std::move(f);
    m_menu.abierto = true;
    m_casM = 0;
    m_menu.e.t = 1;
    con.sonido("show_modal");
}
bool Ui::cerrarTodo() {
    if (m_bloq) return true; // HOME no desbloquea
    if (m_tec.abierto) { m_tec.abierto = false; m_tec.e.t = 0; con.sonido("hide_modal"); return true; }
    const bool algo = m_menu.abierto || m_panel.abierto || m_det || m_todo;
    m_menu.abierto = m_panel.abierto = false;
    m_menu.e.t = m_panel.e.t = 0;
    if (m_det && actual()) { con.finOpciones(*actual()); m_det = false; }
    else if (m_todo) { verTodo(); return true; }
    colocar();
    return algo;
}

void Ui::pulsaFila(Panel& p) {
    if (p.i < 0 || p.i >= static_cast<int>(p.f.size())) return;
    const Fila f = p.f[static_cast<size_t>(p.i)]; // copia: la acción puede cambiar el panel
    if (f.clase == Fila::Dato) return;
    if (&p == &m_panel) p.enLado = false;
    if (f.clase == Fila::Barra) return;
    if (f.clase == Fila::Valor && f.agarra && f.pulsa) { f.pulsa(); return; }
    if (f.clase == Fila::Valor) { if (f.cambia) f.cambia(1); else if (f.pulsa) f.pulsa(); if (!f.callada) con.sonido("navigation"); return; }
    if (f.clase == Fila::Accion && !f.queda) { p.abierto = false; p.e.t = 0; }
    if (f.clase == Fila::Interruptor) { // suena según cómo quedó
        if (f.pulsa) f.pulsa();
        con.sonido(f.si && f.si() ? "toggle_on" : "toggle_off");
    } else {
        if (!f.callada) con.sonido("activation");
        if (f.pulsa) f.pulsa();
    }
    colocar();
}

// Los botones seguidos se acomodan en renglones de hasta cuatro, repartidos parejo (cinco: tres y dos).
// ini: dónde empieza el renglón de cada uno; cnt: cuántos lleva. Lo que no es botón queda en -1 y 0.
static void renglones(const std::vector<Fila>& f, std::vector<int>& ini, std::vector<int>& cnt) {
    const int n = static_cast<int>(f.size());
    ini.assign(f.size(), -1);
    cnt.assign(f.size(), 0);
    for (int i = 0; i < n;) {
        if (!f[static_cast<size_t>(i)].icono) { ++i; continue; }
        int j = i;
        while (j < n && f[static_cast<size_t>(j)].icono && (j == i || !f[static_cast<size_t>(j)].separa)) ++j;
        const int total = j - i, filas = (total + 3) / 4;
        for (int r = 0, k = i; r < filas; ++r) {
            const int c = total / filas + (r < total % filas ? 1 : 0);
            for (int q = 0; q < c; ++q) { ini[static_cast<size_t>(k + q)] = k; cnt[static_cast<size_t>(k + q)] = c; }
            k += c;
        }
        i = j;
    }
}

void Ui::panelBoton(Panel& p, Boton b) {
    const int n = static_cast<int>(p.f.size());
    p.libre = false;
    auto cerrar = [&] { p.abierto = false; p.e.t = 0; con.sonido("hide_modal"); };
    const auto boton_ = [&](int i) { return i >= 0 && i < n && p.f[static_cast<size_t>(i)].icono; };
    std::vector<int> ini, cnt;
    renglones(p.f, ini, cnt);
    const auto junto = [&](int i, int j) { return boton_(i) && boton_(j) && ini[static_cast<size_t>(i)] == ini[static_cast<size_t>(j)]; }; // en el mismo renglón
    if (&p == &m_panel && !p.enLado && p.tecla) { const auto t = p.tecla; if (t(b)) return; }
    if (&p == &m_panel && p.grande) { // grande: las secciones a la izquierda
        const int nl = static_cast<int>(m_lado.f.size());
        const bool algo = std::any_of(p.f.begin(), p.f.end(), [](const Fila& f) { return f.clase != Fila::Dato; });
        if (p.enLado) {
            if (nl && (b == Boton::Arr || b == Boton::Aba)) {
                int k = m_lado.i;
                for (int q = 0; q < nl; ++q) {
                    k = (k + (b == Boton::Aba ? 1 : nl - 1)) % nl;
                    if (m_lado.f[static_cast<size_t>(k)].clase != Fila::Dato) break;
                }
                con.sonido("navigation");
                m_lado.i = k;
                m_mudo = true;
                abrirSeccion();
                m_mudo = false;
                p.enLado = true;
            } else if ((b == Boton::A || b == Boton::Der) && algo) { p.enLado = false; con.sonido("navigation"); }
            else if (b == Boton::B || b == Boton::Home) cerrar();
            return;
        }
        const Fila* f = p.i >= 0 && p.i < n ? &p.f[static_cast<size_t>(p.i)] : nullptr;
        const bool primero = !junto(p.i, p.i - 1);
        if (b == Boton::Izq && f && primero && !(f->cambia && !f->icono)) { p.enLado = true; con.sonido("navigation"); return; }
        if (b == Boton::B && !p.atras) { p.enLado = true; con.sonido("hide_modal"); return; }
        if (b == Boton::Home) { cerrar(); return; }
    }
    if (n && b == Boton::Aba && &p == &m_panel && p.desp + 1 < p.tope) { // abajo de lo último que se elige aún hay texto: se recorre
        bool despues = false;
        for (int k = p.i + 1; k < n; ++k) despues |= p.f[static_cast<size_t>(k)].clase != Fila::Dato && !(boton_(k) && boton_(p.i) && ini[static_cast<size_t>(k)] == ini[static_cast<size_t>(p.i)]);
        if (!despues) { p.libre = true; p.desp = std::min(p.tope, p.desp + 160); con.sonido("navigation"); return; }
    }
    if (n && (b == Boton::Arr || b == Boton::Aba)) {
        const bool baja = b == Boton::Aba;
        if (boton_(p.i)) p.i = baja ? ini[static_cast<size_t>(p.i)] + cnt[static_cast<size_t>(p.i)] - 1 : ini[static_cast<size_t>(p.i)]; // cada renglón de botones es uno
        for (int k = 0; k < n; ++k) { // los datos no se eligen
            p.i = (p.i + (b == Boton::Aba ? 1 : n - 1)) % n;
            if (p.f[static_cast<size_t>(p.i)].clase != Fila::Dato) break;
        }
        if (boton_(p.i)) p.i = ini[static_cast<size_t>(p.i)]; // siempre se entra por el primero
        con.sonido("navigation");
    } else if (boton_(p.i) && (b == Boton::Izq || b == Boton::Der)) {
        const int q = p.i + (b == Boton::Der ? 1 : -1);
        if (junto(p.i, q)) { p.i = q; con.sonido("navigation"); }
    } else if (n && (b == Boton::Izq || b == Boton::Der)) {
        const Fila f = p.f[static_cast<size_t>(p.i)]; // copia: cambiarla puede rehacer el panel
        if (f.cambia) { if (f.clase == Fila::Barra) tocaBarra(&p, p.i); f.cambia(b == Boton::Der ? 1 : -1); if (!f.callada) con.sonido("navigation"); }
    } else if (b == Boton::A) pulsaFila(p);
    else if (b == Boton::B && p.atras) { const auto f = p.atras; con.sonido("hide_modal"); p.abierto = false; p.e.t = 0; f(); }
    else if (b == Boton::B || b == Boton::Home) cerrar();
    else if (&p == &m_menu) { if (b == Boton::X) cerrar(); }
    else if (b == Boton::Rr && &p == &m_panel && p.grande) { // en Ajustes, R: el cristal se encoge y queda el panel rápido
        p.abierto = false;
        p.grande = p.enLado = false;
        p.g.t = 0;
        boton(b);
    } else if (b == Boton::L || b == Boton::Rr) {
        const bool otro = (b == Boton::L) != p.izq;
        cerrar();
        if (otro) boton(b);
    }
}

// ---------------------------------------------------------------- botones

void Ui::mover(int d) {
    const int q = sel() + d;
    if (q < 0 || q >= static_cast<int>(lista().size())) return;
    sel() = q;
    con.sonido("navigation");
    colocar();
}
void Ui::pagina_(int d) {
    m_p = (m_p + d + 3) % 3;
    if (m_p == 1 && sinHomebrew) m_p = (m_p + (d < 0 ? -1 : 1) + 3) % 3;
    con.sonido("tab_transition");
    armar();
    colocar();
}
void Ui::verTodo() {
    if (lista().empty()) return;
    m_todo = !m_todo;
    m_cambio = m_todo ? 1 : 2;
    con.sonido("tab_transition");
    colocar();
}

void Ui::empezar(const Elem& e, bool reanuda) {
    suelta();
    m_lanzaE = e;
    m_reanuda = reanuda;
    m_lanzado = false;
    m_lanza = quietud ? .98f : .001f;
    m_vuelve = 0;
    m_panel.abierto = m_menu.abierto = false;
    m_panel.e.t = m_menu.e.t = 0;
    con.sonido("launch_game");
}
void Ui::regresar() { m_lanza = 0; m_lanzado = false; colocar(); }

void Ui::jugar(const Elem& e) {
    if (m_lanza > 0) return;
    if (esAbierto(e)) return empezar(e, true);
    const std::string no = con.puedeAbrir(e);
    if (!no.empty()) return aviso(no);
    if (e.tipo == Tipo::Sistema) { con.sonido("activation"); con.lanzar(e); return; }
    if (con.abierto()) {
        Fila nada{.nombre = "Cancelar"}, si{.nombre = "Cerrar y abrir", .roja = true};
        si.pulsa = [this, e] { con.cerrarJuego([this, e] { empezar(e, false); }); };
        return preguntar("¿Cerrar " + con.nombreAbierto() + " para abrir " + e.nombre + "?", {nada, si});
    }
    empezar(e, false);
}
void Ui::pedirCierre() {
    if (!con.abierto()) return aviso("No hay ningún juego abierto");
    Fila nada{.nombre = "Cancelar"}, si{.nombre = "Cerrar", .roja = true};
    si.pulsa = [this] { const std::string n = con.nombreAbierto(); con.cerrarJuego([this, n] { aviso(n + " se cerró"); colocar(); }); };
    preguntar("¿Cerrar " + con.nombreAbierto() + "? Se pierde lo que no hayas guardado.", {nada, si});
}

void Ui::boton(Boton b) {
    if (m_lanza > 0) return;
    suelta();
    m_ult = b;
    if (m_bloq) { if (b == Boton::A) desbloquear(); return; } // solo con A
    if (m_tec.abierto) return tecladoBoton(b);
    if (m_menu.abierto) return panelBoton(m_menu, b);
    if (m_panel.abierto) return panelBoton(m_panel, b);
    if (b == Boton::Rr) { con.refrescaRapido(); con.rapidoAbierto(); return abrirPanel("Panel rápido", con.panelRapido(), false); }
    if (b == Boton::L) return abrirPanel("Usuarios", con.panelUsuarios(), true);
    if (m_det) return opciones(b);
    const Elem* e = actual();
    switch (b) {
        case Boton::Izq: mover(-1); break;
        case Boton::Der: mover(1); break;
        case Boton::Arr: if (m_todo) mover(-6); break;
        case Boton::Aba:
            if (m_todo) {
                const int n = static_cast<int>(lista().size());
                if (sel() + 6 < n) mover(6);
                else if (sel() / 6 < (n - 1) / 6) mover(n - 1 - sel());
            }
            break;
        case Boton::A: if (e) jugar(*e); break;
        case Boton::X: pedirCierre(); break;
        case Boton::Y: verTodo(); break;
        case Boton::B: if (m_todo) verTodo(); break;
        case Boton::Mas:
            if (e && e->tipo != Tipo::Sistema) { m_det = true; m_edita = false; m_di = 0; m_tira = 1; con.sonido("show_modal"); colocar(); }
            break;
        case Boton::Menos: con.menos(); break;
        case Boton::ZL: pagina_(-1); break;
        case Boton::ZR: pagina_(1); break;
        case Boton::Home:
            if (const std::uint64_t id = con.abierto()) {
                Elem a;
                a.id = id;
                a.nombre = con.nombreAbierto();
                for (const auto& p : m_pag)
                    for (const auto& x : p)
                        if (x.id == id) a = x;
                return empezar(a, true);
            }
            m_p ? (m_p = 0, armar()) : void();
            m_sel[0] = 0;
            if (m_todo) { m_todo = false; m_cambio = 2; }
            colocar();
            break;
        default: break;
    }
}

void Ui::opciones(Boton b) {
    const Elem* e = actual();
    if (!e) { m_det = false; return; }
    if (m_edita && !esArte(op())) m_edita = false;
    if (m_edita && (b == Boton::Izq || b == Boton::Der)) { con.apariencia(*e, arte(op()), b == Boton::Der ? 1 : -1); con.sonido("navigation"); }
    else if (m_edita && (b == Boton::A || b == Boton::B)) { m_edita = false; con.sonido(b == Boton::A ? "confirm" : "hide_modal"); }
    else if (b == Boton::Arr || b == Boton::Aba) { // Jugar, las tres imágenes (1 a 3, en una fila) y lo demás
        m_edita = false;
        const bool baja = b == Boton::Aba;
        if (esArte(op())) m_di = baja ? 4 : 0;
        else if (baja ? m_di == 0 : m_di == 4) m_di = m_tira;
        else m_di = (m_di + (baja ? 1 : filas() - 1)) % filas();
        con.sonido("navigation");
    } else if ((b == Boton::Izq || b == Boton::Der) && esArte(op())) {
        const int q = std::clamp(m_di + (b == Boton::Der ? 1 : -1), 1, 3);
        if (q != m_di) { m_di = m_tira = q; con.sonido("navigation"); }
    }
    else if (b == Boton::A) pulsaOpcion();
    else if (b == Boton::B || b == Boton::Mas || b == Boton::Home) { m_det = m_edita = false; con.sonido("hide_modal"); con.finOpciones(*e); }
    colocar();
}
std::vector<Ui::Op> Ui::ops(const Elem& e) {
    if (e.tipo == Tipo::Homebrew) return {Jugar, Miniatura, Caratula, Fondo, Nombre, Fijar, EnJuegos, EnHomebrew, Restablecer, Borrar};
    return {Jugar, Miniatura, Caratula, Fondo, Nombre, Fijar, Restablecer, Borrar};
}
void Ui::pulsaOpcion() {
    const Elem* p = actual();
    if (!p) return;
    const Elem e = *p;
    const Op o = op();
    con.sonido(o == Fijar ? (e.fijo ? "toggle_off" : "toggle_on") : o == EnJuegos ? (e.enJuegos ? "toggle_off" : "toggle_on") : o == EnHomebrew ? (e.oculto ? "toggle_on" : "toggle_off") : "activation");
    switch (o) {
        case Jugar: con.finOpciones(e); m_det = false; jugar(e); break;
        case Miniatura: case Caratula: case Fondo: m_edita = true; con.apariencia(e, arte(o), 0); break;
        case Nombre: con.renombrar(e); break;
        case Fijar: con.fijar(e); break;
        case EnJuegos: {
            con.mostrarEnJuegos(e);
            aviso(e.enJuegos ? e.nombre + " ya no sale en Juegos" : e.nombre + " ahora también sale en Juegos");
            break;
        }
        case EnHomebrew:
            con.ocultar(e);
            aviso(e.oculto ? e.nombre + " vuelve a salir en Homebrew" : e.nombre + " ya no sale en Homebrew. Con − ves los ocultos");
            break;
        case Restablecer: con.restablecer(e); break;
        case Borrar: {
            if (esAbierto(e)) return aviso("Cierra " + e.nombre + " antes de borrarlo");
            Fila nada{.nombre = "Cancelar"}, si{.nombre = "Borrar", .roja = true};
            si.pulsa = [this, e] { con.borrar(e); };
            preguntar(e.tipo == Tipo::Juego ? "¿Borrar " + e.nombre + "? Tus partidas guardadas se conservan."
                                            : "¿Borrar " + e.nombre + " de la tarjeta SD?", {nada, si});
            break;
        }
    }
}

// ---------------------------------------------------------------- teclado

namespace {
const std::vector<std::vector<const char*>> kLetras = {{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"}, {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p"},
    {"a", "s", "d", "f", "g", "h", "j", "k", "l", "ñ"}, {"z", "x", "c", "v", "b", "n", "m", ",", ".", "-"}};
const std::vector<std::vector<const char*>> kMayus = {{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"}, {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P"},
    {"A", "S", "D", "F", "G", "H", "J", "K", "L", "Ñ"}, {"Z", "X", "C", "V", "B", "N", "M", ";", ":", "_"}};
const std::vector<std::vector<const char*>> kSimbolos = {{"á", "é", "í", "ó", "ú", "ü", "Á", "É", "Í", "Ó"}, {"¡", "!", "¿", "?", "@", "#", "$", "%", "&", "/"},
    {"(", ")", "[", "]", "+", "=", "*", "'", "\"", "Ú"}, {"<", ">", "|", "~", "^", "°", "ç", "™", "®", "·"}};
struct Baja { const char* n; float x, w; };
constexpr Baja kBajas[5] = {{"Mayús", 0, 148}, {"Símbolos", 158, 168}, {"Espacio", 336, 280}, {"Borrar", 626, 148}, {"Listo", 784, 166}};
constexpr float kTecX = 165, kTecP = 96, kTecA = 62; // origen, paso y alto de las teclas
}

void Ui::pedirTexto(std::string titulo, std::string guia, std::string inicial, int max, std::function<void(std::string)> f) {
    const float e = m_tec.e.v;
    m_tec = {};
    m_tec.titulo = std::move(titulo); m_tec.guia = std::move(guia); m_tec.texto = std::move(inicial);
    m_tec.max = max; m_tec.listo = std::move(f); m_tec.abierto = true; m_tec.e.v = e; m_tec.e.t = 1;
    if (quietud) m_tec.e.fija(1);
    con.sonido("show_modal");
}
void Ui::teclear(const std::string& s) {
    int n = 0;
    for (unsigned char c : m_tec.texto) n += (c & 0xC0) != 0x80;
    if (n >= m_tec.max) return aviso("No caben más letras");
    m_tec.texto += s;
    m_tec.mayus = false;
    con.sonido("navigation");
}
void Ui::borrarLetra() {
    auto& t = m_tec.texto;
    while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80) t.pop_back();
    if (!t.empty()) t.pop_back();
    con.sonido("navigation");
}
void Ui::tecladoBoton(Boton b) {
    auto& t = m_tec;
    auto cerrar = [&] { t.abierto = false; t.e.t = 0; };
    auto listo = [&] { const auto f = t.listo; const std::string s = t.texto; cerrar(); con.sonido("confirm"); if (f) f(s); };
    auto baja = [](int c) { const float x = c * kTecP + kTecP / 2; int k = 0; for (int i = 0; i < 5; ++i) if (x >= kBajas[i].x) k = i; return k; };
    switch (b) {
        case Boton::Izq: case Boton::Der: { const int n = t.f == 4 ? 5 : 10; t.c = (t.c + (b == Boton::Der ? 1 : n - 1)) % n; con.sonido("navigation"); break; }
        case Boton::Arr: case Boton::Aba: {
            const int antes = t.f;
            t.f = (t.f + (b == Boton::Aba ? 1 : 4)) % 5;
            if (antes == 4) t.c = std::min(9, static_cast<int>((kBajas[t.c].x + kBajas[t.c].w / 2) / kTecP));
            else if (t.f == 4) t.c = baja(t.c);
            con.sonido("navigation");
            break;
        }
        case Boton::A:
            if (t.f < 4) { teclear((t.simbolos ? kSimbolos : t.mayus ? kMayus : kLetras)[static_cast<size_t>(t.f)][static_cast<size_t>(t.c)]); break; }
            if (t.c == 0) { t.mayus = !t.mayus; t.simbolos = false; con.sonido("navigation"); }
            else if (t.c == 1) { t.simbolos = !t.simbolos; con.sonido("navigation"); }
            else if (t.c == 2) teclear(" ");
            else if (t.c == 3) borrarLetra();
            else listo();
            break;
        case Boton::B: if (t.texto.empty()) { cerrar(); con.sonido("hide_modal"); } else borrarLetra(); break;
        case Boton::X: t.mayus = !t.mayus; t.simbolos = false; con.sonido("navigation"); break;
        case Boton::Y: teclear(" "); break;
        case Boton::Mas: listo(); break;
        case Boton::Menos: case Boton::Home: cerrar(); con.sonido("hide_modal"); break;
        default: break;
    }
}
void Ui::dibujaTeclado(Lienzo& l) {
    const float e = lim(m_tec.e.v);
    if (e < .005f) return;
    const auto& t = m_tec;
    const float by = (1 - e) * 40;
    l.caja({0, 0, W, H}, {0, 0, 0, .3f * e}, 0);
    l.capturar();
    m_ca = nullptr;
    if (t.abierto) zona({0, 0, W, H}, nullptr);
    vidrio(l, {130, 60 + by, 1020, 610}, 40, .5f, .02f, e);
    const float en = suave((e - .8f) / .19f); // las teclas, cuando la tarjeta ya llegó
    if (en < .01f) return;
    const C c = letra(en);
    l.texto(t.titulo, 166, 106 + by, F24, c);
    l.texto(recorta(l, t.guia, F16, 940), 166, 136 + by, F16, alfa(c, .88f));
    const R campo{165, 164 + by, 950, 62};
    l.caja(campo, realce(en), 20);
    std::string v = t.texto; // lo último siempre se ve
    while (l.ancho(v, F24) > 890 && !v.empty()) v.erase(0, largo(static_cast<unsigned char>(v[0])));
    l.texto(v, campo.x + 22, campo.y + 31, F24, c);
    if (std::fmod(m_reloj, 1.f) < .55f) l.caja({campo.x + 25 + l.ancho(v, F24), campo.y + 16, 2.5f, 30}, c, 1);
    auto una = [&](const std::string& s, R r, bool foco, bool puesta, int f, int k, Fuente fu) {
        const C nl = c.r > .5f ? alfa(kTinta, en) : alfa(kBlanco, en);
        l.caja(r, foco ? alfa(c, .96f) : puesta ? alfa(c, .4f) : realce(en), 18);
        l.texto(s, r.x + (r.w - l.ancho(s, fu)) / 2, r.y + r.h / 2, fu, foco ? nl : c);
        if (t.abierto) zona(r, [this, f, k] { m_tec.f = f; m_tec.c = k; tecladoBoton(Boton::A); });
    };
    const auto& m = t.simbolos ? kSimbolos : t.mayus ? kMayus : kLetras;
    for (int f = 0; f < 4; ++f)
        for (int k = 0; k < 10; ++k) una(m[static_cast<size_t>(f)][static_cast<size_t>(k)], {kTecX + k * kTecP, 244 + by + f * 70.f, 86, kTecA}, t.f == f && t.c == k, false, f, k, F24);
    for (int k = 0; k < 5; ++k) una(kBajas[k].n, {kTecX + kBajas[k].x, 244 + by + 280, kBajas[k].w, kTecA}, t.f == 4 && t.c == k, (k == 0 && t.mayus) || (k == 1 && t.simbolos), 4, k, F20m);
    const std::pair<const char*, const char*> p[] = {{"B", "Borrar"}, {"X", "Mayús"}, {"Y", "Espacio"}, {"−", "Cancelar"}, {"+", "Listo"}};
    float x = 166;
    for (const auto& [k, n] : p) { teclaEn(l, k, x + 14, 640 + by, 28, en, false); l.texto(n, x + 36, 640 + by, F16, c); x += 36 + l.ancho(n, F16) + 26; }
}

// ---------------------------------------------------------------- bloqueo

void Ui::bloquear(bool suave) { // suave: con la pantalla encendida, la barra de abajo crece hasta ser la tarjeta
    suelta();
    suave = suave && !quietud;
    m_bloq = true;
    m_bloqE.t = 1;
    if (!suave) m_bloqE.fija(1);
    m_crece = suave;
    m_panel.abierto = m_menu.abierto = m_tec.abierto = false;
    for (Muelle* q : {&m_panel.e, &m_menu.e, &m_tec.e}) suave ? void(q->t = 0) : q->fija(0);
    m_lanza = m_vuelve = 0;
    m_avisoT = 0; m_avisoE.fija(0);
}
void Ui::desbloquear() {
    if (!m_bloq) return;
    m_bloq = m_crece = false;
    m_bloqE.t = 0;
    if (quietud) m_bloqE.fija(0);
    con.sonido("confirm");
    con.desbloqueada();
}
const Elem* Ui::delBloqueo() const { const Elem* a = elemAbierto(); return a ? a : actual(); }
float Ui::controles() const { return curva(1 - m_bloqE.v, .35f, .95f); }
void Ui::dibujaBloqueo(Lienzo& l) {
    if (m_bloqE.v < .005f) return;
    const float t = lim(1 - m_bloqE.v), e = 1 - curva(t, 0, 1);
    const Estado s = con.estado();
    if (m_bloq) zona({0, 0, W, H}, nullptr); // la pantalla táctil no desbloquea
    const Elem* j = vista == Bloqueo::Juego ? delBloqueo() : nullptr;
    const bool mia = vista != Bloqueo::Color && m_fb && (vista == Bloqueo::Foto ? con.foto() != nullptr : fotoInicio && m_fb == con.foto());
    const bool imagen = j && con.paisaje(*j) && m_fb == con.paisaje(*j);
    if (vista == Bloqueo::Foto && mia) // la foto, borrosa tras el cristal
        l.cristal({-80, -80, W + 160, H + 160}, 1, .5f, 0, e, 0, 0, alfa(m_tono, m_tono.a * .5f), m_tono2, 0);
    else if (vista == Bloqueo::Inicio) { // todo el inicio, tras el cristal
        l.capturar();
        l.cristal({-80, -80, W + 160, H + 160}, 1, .58f, 0, e, 0, 0, alfa(m_tono, m_tono.a * .5f), m_tono2, 0);
    } else if (imagen || mia) l.cristal({-80, -80, W + 160, H + 160}, 1, .3f, 0, e, 0, .55f, alfa(m_tono, m_tono.a * .5f), m_tono2, 0);
    else l.cristal({-80, -80, W + 160, H + 160}, 1, 0, 0, e, 0, 0, m_tono, m_tono2, 1);
    mideDock(l);
    l.capturar(); // las cápsulas van sobre esto
    m_ca = nullptr;
    // Son las cápsulas del inicio: aquí no llevan su botón y al desbloquear se estiran para hacerle lugar
    if (!panelVisible() || !m_panel.izq) capsulaUsuario(l, 1, 0, m_cap.v);
    if (!panelVisible() || m_panel.izq) capsulaEstado(l, 1, 0, m_cap.v);
    // La hora, la fecha y el botón van en una tarjeta que al desbloquear se vuelve la burbuja de Ajustes
    const float k = m_tar.v;
    const R g = tarjetaBloqueo();
    burbuja(l, g, lim(k), 1);
    const float q = 1 - curva(k, 0, .13f); // la hora espera a la tarjeta, y al desbloquear se va primero
    if (q < .01f) return;
    const C c = letra(q);
    const std::string n = con.abierto() ? con.nombreAbierto() : "";
    const float cx = g.x + g.w / 2, alza = n.empty() ? 0 : 38, en = g.h / 524, cy = g.y + g.h / 2; // al encogerse, todo se junta
    const size_t esp = s.hora.find(' '); // "1:05 p. m.": los números, grandes; lo demás, chico y sobre la misma línea
    const std::string num = s.hora.substr(0, esp), mm = esp == std::string::npos || !ampm ? "" : s.hora.substr(esp + 1);
    const float an = l.ancho(num, F192), am = mm.empty() ? 0 : l.ancho(mm, F30) + 14, xh = cx - (an + am) / 2;
    l.texto(num, xh, cy - (84 + alza) * en, F192, c);
    if (am > 0) l.texto(mm, xh + an + 14, cy - (84 + alza) * en + 59, F30, c);
    l.texto(s.fecha, cx - l.ancho(s.fecha, F30) / 2, cy + (56 - alza) * en, F30, c);
    if (!n.empty()) {
        const std::string p = recorta(l, "En pausa: " + n, F20m, 620);
        const float w = l.ancho(p, F20m) + 52;
        l.caja({cx - w / 2, cy + 86 * en - 25, w, 50}, realce(q), 25);
        l.texto(p, cx - w / 2 + 26, cy + 86 * en, F20m, c);
    }
    const bool tinta = c.r < .5f; // como el de jugar
    const char* bt = "Desbloquear";
    const float bw = 11 + 32 + 12 + l.ancho(bt, F20) + 24, bx = cx - bw / 2, by = cy + 190 * en - 27;
    const C fondo = alfa(tinta ? kTinta : kBlanco, q), let = alfa(tinta ? kBlanco : C{.043f, .059f, .086f, 1}, q);
    l.caja({bx, by, bw, 54}, fondo, 27);
    tecla(l, "A", bx + 27, by + 27, 32, let, fondo);
    l.texto(bt, bx + 55, by + 27, F20, let);
}
R Ui::tarjetaBloqueo() const { // de la tarjeta (0) a la burbuja de Ajustes (1)
    const R fin = m_rG;
    if (std::fabs(m_tar.v - 1) < .002f) return fin;
    if (m_tar.v > 1) { const float c = (m_tar.v - 1) * 70; return {fin.x - c / 2, fin.y - c / 2, fin.w + c, fin.h + c}; } // el rebote, ya burbuja
    const R ini{56, 100, 1168, 524}; // la misma que la de un juego
    if (m_tar.v >= 0) return mez(ini, fin, m_tar.v);
    const float x = -m_tar.v * 220, y = -m_tar.v * 130; // al rebotar crece parejo, sin tocar las cápsulas
    return {ini.x - x, ini.y - y, ini.w + 2 * x, ini.h + 2 * y};
}

void Ui::burbuja(Lienzo& l, R g, float k, float a) {
    vidrio(l, g, std::min(g.h / 2, mez(40, 24, k)), mez(.48f, .36f, k), 0, a);
    if (const float ic = curva(k, .55f, 1); ic > .01f) l.icono("gear", g.x + g.w / 2, g.y + g.h / 2, 34 * std::min(g.w, g.h) / 48, letra(a * ic));
}

void Ui::tocar(float x, float y) {
    if (m_lanza > 0) return;
    if (m_bloq) { if (tocaDesbloquea && m_bloqE.v > .9f) desbloquear(); return; } // ya puesta: un toque mientras aparece no cuenta
    if (const ZonaBarra* b = barraEn(x, y)) { const ZonaBarra z = *b; ponBarra(z, x); con.sonido("navigation"); return; }
    if (m_det && !m_panel.abierto && !m_menu.abierto && !m_tec.abierto && !m_bloq && sel() < static_cast<int>(m_t.size())) {
        const Ficha3& t = m_t[static_cast<size_t>(sel())];
        const bool pistas = y >= 632 && x >= 800; // Elegir y Volver
        if (!pistas && !dentro({t.x.v, t.y.v, t.w.v, t.h.v}, x, y)) { m_edita = false; return opciones(Boton::B); } // fuera de la tarjeta: salir
    }
    for (auto it = m_zonas.rbegin(); it != m_zonas.rend(); ++it)
        if (dentro(it->r, x, y)) {
            const auto f = it->f;
            if (f) f();
            return;
        }
}
const Ui::ZonaBarra* Ui::barraEn(float x, float y) const {
    if (m_bloq || m_tec.abierto) return nullptr;
    const Panel* p = m_menu.abierto ? &m_menu : &m_panel;
    if (p->abierto)
        for (const auto& b : m_barras)
            if (b.p == p && dentro(b.r, x, y)) return &b;
    return nullptr;
}
void Ui::ponBarra(const ZonaBarra& b, float x) {
    if (b.i >= static_cast<int>(b.p->f.size())) return;
    b.p->i = b.i;
    tocaBarra(b.p, b.i);
    const Fila f = b.p->f[static_cast<size_t>(b.i)];
    const float q = lim((x - b.x) / b.w);
    if (f.pon) return f.pon(q);
    if (!f.num || !f.cambia) return;
    for (int k = 0; k < 40; ++k) { // a pasos, hasta el más cercano
        const float antes = f.num() - q * 100;
        if (std::fabs(antes) < .5f) return;
        f.cambia(antes < 0 ? 1 : -1);
        const float ahora = f.num() - q * 100;
        if (std::fabs(ahora) >= std::fabs(antes)) { if (ahora != antes) f.cambia(antes < 0 ? -1 : 1); return; }
    }
}
void Ui::dedoBaja(float x, float y) {
    suelta();
    m_g = Gesto::Toque;
    m_g0x = m_gx = x;
    m_g0y = m_gy = y;
    m_gvx = m_gvy = m_gt = 0;
    m_gelP = m_bloq || m_tec.abierto ? 0 : m_menu.abierto || m_panel.abierto ? 2 : m_det ? 0 : 1;
    m_gel.t = 1;
    m_panel.vel = 0; // un toque detiene la lista
    if (const ZonaBarra* b = barraEn(x, y)) m_gBarra = *b;
    else m_gBarra = {};
}
void Ui::dedoMueve(float x, float y, float dt) {
    if (m_g == Gesto::Nada || m_g == Gesto::Muerto) return;
    if (m_lanza > 0) { m_g = Gesto::Nada; return; }
    if (dt > 0) {
        m_gvx = mez(m_gvx, (x - m_gx) / dt, .4f);
        m_gvy = mez(m_gvy, (y - m_gy) / dt, .4f);
    }
    m_gx = x;
    m_gy = y;
    const float dx = x - m_g0x, dy = y - m_g0y, n = static_cast<float>(lista().size());
    const float lejos_ = std::hypot(dx, dy), cede = m_g == Gesto::Toque || m_g == Gesto::Muerto ? 12 * (1 - std::exp(-lejos_ / 60)) / std::max(1.f, lejos_) : 0;
    m_gsx.t = dx * cede;
    m_gsy.t = dy * cede;
    if (m_g == Gesto::Toque) { // ¿qué está arrastrando?
        if (std::max(std::fabs(dx), std::fabs(dy)) < 16) {
            if ((m_gt += dt) >= .5f) mantenido();
            return;
        }
        const bool lado = std::fabs(dx) > std::fabs(dy);
        m_g = Gesto::Muerto;
        if (m_bloq || m_tec.abierto) {}
        else if (m_gBarra.p && lado) m_g = Gesto::Barra;
        else if (m_menu.abierto) {}
        else if (m_panel.abierto) {
            const R fp = finPanel();
            if (!lado && m_g0x >= fp.x && m_g0x < fp.x + fp.w) { m_g = Gesto::Lista; m_gBase = m_panel.desp + dy; m_panel.libre = true; }
            else if (lado && (dx < 0) == m_panel.izq && !m_panel.grande) m_g = Gesto::Panel;
        } else if (m_det) { if (dy > 0 && !lado) { m_g = Gesto::Nada; return opciones(Boton::B); } }
        else if (m_g0y >= 630) { if (lado && m_g0x >= 100 && m_g0x < 112 + m_dockAncho) { m_g = Gesto::Dock; m_dockDed = x; } }
        else if (n > 0 && lado && !m_todo) m_g = Gesto::Fila;
        else if (n > 0 && !lado && m_todo) m_g = Gesto::Todo;
        else if (n > 0 && !lado && dy < 0) { m_g = Gesto::Muerto; verTodo(); return; } // hacia arriba: ver todo
        if (m_g == Gesto::Fila || m_g == Gesto::Todo) {
            for (auto& t : m_t) t.salto = Salto::No;
            m_suave = 0;
            m_gBase = m_g == Gesto::Fila ? sel() + dx / 240 : m_arriba + dy / 172; // sin el brinco de los primeros píxeles
        }
    }
    switch (m_g) {
        case Gesto::Barra: ponBarra(m_gBarra, x); break;
        case Gesto::Lista: m_panel.desp = std::clamp(m_gBase - dy, 0.f, m_panel.tope); break;
        case Gesto::Panel: m_panel.e.fija(std::clamp(1 - std::fabs(dx) / 420 * ((dx < 0) == m_panel.izq), .3f, 1.f)); break;
        case Gesto::Dock:
            m_dockDed = x; // al soltarla se queda en la más cercana
            break;
        case Gesto::Fila: {
            m_pos = m_gBase - dx / 240;
            const int q = std::clamp(static_cast<int>(std::lround(m_pos)), 0, static_cast<int>(n) - 1);
            if (q != sel()) { sel() = q; con.sonido("navigation"); }
            colocar();
            break;
        }
        case Gesto::Todo: {
            const float tope = std::max(0, (static_cast<int>(n) - 1) / 6 - 2);
            m_pos = m_gBase - dy / 172;
            if (m_pos < -.75f && m_arriba == 0) { m_g = Gesto::Muerto; verTodo(); break; } // más abajo del principio: se cierra
            m_pos = m_pos < 0 ? m_pos * .35f : m_pos > tope ? tope + (m_pos - tope) * .35f : m_pos;
            colocar();
            break;
        }
        default: break;
    }
}
void Ui::mantenido() {
    if (m_bloq || m_tec.abierto || m_menu.abierto || m_panel.abierto || m_det || m_vuelve > 0) return;
    const int n = static_cast<int>(m_t.size());
    for (int k = -1; k < n; ++k) { // la elegida va encima
        const int i = k < 0 ? sel() : k;
        if (i >= n) continue;
        const Ficha3& t = m_t[static_cast<size_t>(i)];
        if (t.a.v < .5f || !dentro({t.x.v, t.y.v, t.w.v, t.h.v}, m_g0x, m_g0y)) continue;
        if (lista()[static_cast<size_t>(i)].tipo == Tipo::Sistema) return;
        m_g = Gesto::Muerto; // al soltarlo ya no hace nada
        sel() = i;
        m_det = true; m_edita = false; m_di = 0; m_tira = 1;
        con.sonido("show_modal");
        colocar();
        return;
    }
}
void Ui::dedoSube() {
    const Gesto g = m_g;
    m_g = Gesto::Nada;
    m_gel.t = m_gsx.t = m_gsy.t = 0;
    const float dx = m_gx - m_g0x;
    switch (g) {
        case Gesto::Toque: tocar(m_g0x, m_g0y); break;
        case Gesto::Muerto: if (m_bloq) tocar(m_g0x, m_g0y); break; // en el bloqueo, deslizar desbloquea igual que tocar
        case Gesto::Barra: con.sonido("navigation"); break;
        case Gesto::Dock: {
            int q = 0;
            for (int i = 1; i < 3; ++i) if (m_dockDed >= m_dockX[i]) q = i;
            if (q != m_p) pagina_(q - m_p); else colocar();
            break;
        }
        case Gesto::Lista: m_panel.vel = std::fabs(m_gvy) > 60 ? std::clamp(-m_gvy, -2600.f, 2600.f) : 0; break;
        case Gesto::Panel:
            if (std::fabs(dx) > 90 || std::fabs(m_gvx) > 700) { m_panel.abierto = false; m_panel.e.t = 0; con.sonido("hide_modal"); }
            else m_panel.e.t = 1;
            break;
        case Gesto::Fila: { // con impulso, unas cuantas más
            const int n = static_cast<int>(lista().size());
            const int q = std::clamp(static_cast<int>(std::lround(m_pos - std::clamp(m_gvx * .22f / 240, -5.f, 5.f))), 0, std::max(0, n - 1));
            if (q != sel()) { sel() = q; con.sonido("navigation"); }
            colocar();
            break;
        }
        case Gesto::Todo: {
            const int n = static_cast<int>(lista().size()), tope = std::max(0, (n - 1) / 6 - 2);
            m_arriba = std::clamp(static_cast<int>(std::lround(m_pos - std::clamp(m_gvy * .2f / 172, -3.f, 3.f))), 0, tope);
            const int f = std::clamp(sel() / 6, m_arriba, m_arriba + 2); // lo elegido siempre a la vista
            sel() = std::clamp(f * 6 + sel() % 6, 0, std::max(0, n - 1));
            colocar();
            break;
        }
        default: break;
    }
}

// ---------------------------------------------------------------- tiempo

void Ui::paso(float dt) {
    m_reloj += dt;
    m_fm = std::min(1.f, m_fm + dt / .45f);
    m_par.paso(dt, 40, 1);
    m_dv.paso(dt);
    if (quietud) m_casP = kCasPFin;
    else if (!panelVisible()) m_casP = 0;
    else if (!m_panel.abierto) m_casP = std::max(0.f, m_casP - dt * 13); // igual que la información de un juego
    else if (m_panel.e.v > .3f) m_casP = std::min(kCasPFin, m_casP + dt);
    if (quietud) m_casM = kCasMFin;
    else if (!m_menu.abierto) m_casM = std::max(0.f, m_casM - dt * 13);
    else if (std::min(m_menu.e.v, m_menu.b.v) > .86f || m_casM > 0) m_casM = std::min(kCasMFin, m_casM + dt); // cuando la tarjeta ya casi llegó
    if (quietud || !panelVisible()) m_bat.fija(m_bat.t);
    else m_bat.paso(dt, 300, 1);
    if (quietud) { m_dv.fija(m_dv.t); m_cas = m_dv.t > 0 ? kCasFin : 0; }
    else if (m_dv.t <= 0) m_cas = std::max(0.f, m_cas - dt * 13); // al cerrar se van primero, para dejarle el lugar al título
    else if (m_dv.v > .62f) m_cas = std::min(kCasFin, m_cas + dt); // y al abrir esperan a que el título llegue arriba
    m_nombre.paso(dt, 300, 1);
    const bool ded = m_g == Gesto::Dock;
    if (ded && m_dockListo) { // la gota sigue al dedo; en las orillas cede un poco
        const float x = m_dockDed - m_lw.t / 2, a = m_dockX[0], b = m_dockX[2] + m_dockW[2] - m_lw.t;
        m_lx.t = x < a ? a - (a - x) * .18f : x > b ? b + (x - b) * .18f : x;
        int i = 0;
        for (int k = 1; k < 3; ++k) if (m_dockDed >= m_dockX[k]) i = k;
        m_lw.t = m_dockW[i];
    }
    m_lx.paso(dt, ded ? 900 : 190, ded ? 1 : .76f);
    m_lw.paso(dt, 220, .85f);
    m_lev.t = !quietud && (enDock() || std::fabs(m_lx.v - m_lx.t) > 7 || std::fabs(m_lx.s) > 70) ? 1 : 0;
    m_lev.paso(dt, m_lev.t > 0 ? 520 : 210, m_lev.t > 0 ? .8f : .95f);
    const float dtodo = dt;
    for (Panel* p : {&m_panel, &m_menu}) { // a lo ancho un poco antes que a lo alto
        dt = std::min(dtodo, 1 / 45.f); // si la consola se atrasó al abrirlo, no se adelanta de golpe
        const bool va = p->e.t > .5f;
        p->b.t = p->e.t;
        if (quietud) { p->e.fija(p->e.t); p->b.fija(p->e.t); }
        else if (p == &m_panel && m_g == Gesto::Panel) { p->b.fija(p->e.v); p->tirado = true; }
        else { if (p == &m_panel) { // b: el ancho; e: el alto. Uno va adelante y el otro lo persigue, y así arranca y llega suave
            Muelle &va1 = va ? p->b : p->e, &va2 = va ? p->e : p->b; // al abrir se ensancha y baja; al cerrar sube y se angosta
            const float meta = p->e.t;
            va1.paso(dt, va ? 260 : 300, 1);
            va2.t = va1.quieto(.0008f) ? meta : va1.v;
            va2.paso(dt, va ? 130 : 230, va ? .7f : .72f);
            va2.t = meta;
        }
        else { p->e.paso(dt, va ? 250 : 300, va ? .74f : .95f); p->b.paso(dt, va ? 185 : 300, va ? .77f : .95f); } }
        if (p->e.quieto(.0008f) && m_g != Gesto::Panel) p->tirado = false;
        if (p == &m_panel) { if (quietud) p->g.fija(p->g.t); else p->g.paso(dt, 230, .86f); }
        pasoFoco(p->fo, dt);
    }
    dt = dtodo;
    if (!m_det) m_foD.hay = false;
    pasoFoco(m_foD, dt);
    m_gel.paso(dt, m_gel.t > 0 ? 340 : 260, .5f);
    m_gsx.paso(dt, 320, .45f);
    m_gsy.paso(dt, 320, .45f);
    m_barT = std::max(0.f, m_barT - dt);
    m_barL.t = m_g == Gesto::Barra || m_barT > 0 ? 1 : 0;
    m_barL.paso(dt, m_barL.t > 0 ? 420 : 260, m_barL.t > 0 ? .62f : 1);
    m_barV.paso(dt, 700, 1);
    if (m_g != Gesto::Lista && m_panel.vel != 0) { // sigue un poco al soltarla
        m_panel.desp += m_panel.vel * dt;
        m_panel.vel *= std::exp(-dt * 4.5f);
        if (std::fabs(m_panel.vel) < 8 || m_panel.desp < 0 || m_panel.desp > m_panel.tope) m_panel.vel = 0;
    }
    m_avisoE.paso(dt, 230, m_avisoE.t > 0 ? .66f : 1);
    m_claro.paso(dt, 60, 1);
    if (m_cual == kAdaptativo) adaptar();
    const float va = quietud ? 1 : 1 - std::exp(-dt * (m_cual == kAdaptativo ? 4.5f : 8));
    m_tono = mez(m_tono, m_tonoT, va);
    m_tono2 = mez(m_tono2, m_tono2T, va);
    if (m_cual == kAdaptativo) { // cada tarjeta, con el color de su juego
        const auto& li = lista();
        for (size_t k = 0; k < m_t.size() && k < li.size(); ++k) {
            C c[2] = {{.42f, .47f, .55f, 1}, {.42f, .47f, .55f, 1}};
            con.colores(li[k], c);
            Ficha3& t = m_t[k];
            const C a = aVidrio(c[0]), b = aVidrio(c[1]);
            const bool nueva = t.tonoDe != static_cast<std::uint64_t>(li[k].id);
            t.tono = nueva ? a : mez(t.tono, a, va);
            t.tono2 = nueva ? b : mez(t.tono2, b, va);
            t.tonoDe = static_cast<std::uint64_t>(li[k].id);
        }
    }
    m_bloqE.paso(dt, 50, 1);
    if (m_bloq) m_cap.fija(curva(1 - m_bloqE.v, .05f, .9f)); // siguen al dedo
    else if (quietud) m_cap.fija(1);
    else { m_cap.t = 1; m_cap.paso(dt, 95, .42f); } // y al soltarse rebotan
    if (m_bloq && m_crece) {
        m_tar.t = 0;
        m_tar.paso(dt, 95, .56f);
        if (m_tar.quieto(.0015f) && m_bloqE.quieto(.004f)) m_crece = false;
    } else if (m_bloq) m_tar.fija(curva(1 - m_bloqE.v, 0, .92f));
    else if (quietud) m_tar.fija(1);
    else { m_tar.t = 1; m_tar.paso(dt, 80, .76f); } // es grande: con menos rebote basta
    m_tec.e.paso(dt, 300, 1);
    if (m_avisoT > 0 && (m_avisoT -= dt) <= 0) m_avisoE.t = 0;
    if (m_vuelve > 0) m_vuelve = std::max(0.f, m_vuelve - dt / .55f);
    if (m_lanza > 0) {
        m_lanza = std::min(1.f, m_lanza + dt / .85f);
        if (m_lanza >= 1 && !m_lanzado) {
            m_lanzado = true;
            if (!(m_reanuda ? con.reanudar() : con.lanzar(m_lanzaE))) regresar();
        }
    }
    const bool lento = m_reloj < m_suave;
    const float K = lento ? 110.f : 210.f, Z = lento ? 1.f : .78f;
    const int s = sel();
    if (m_g == Gesto::Fila || m_g == Gesto::Todo) { // pegadas al dedo
        const float q = 1 - std::exp(-dt * 38);
        for (auto& t : m_t) {
            for (Muelle* m : {&t.x, &t.y, &t.w, &t.h, &t.o, &t.m, &t.cw, &t.ch, &t.wh}) { m->v += (m->t - m->v) * q; m->s = 0; }
            t.a.fija(t.a.t);
        }
        return;
    }
    if (m_t.empty() || s >= static_cast<int>(m_t.size())) return;
    Ficha3& ft = m_t[static_cast<size_t>(s)];
    const bool lista_ = std::fabs(ft.y.v - ft.y.t) < 9 && std::fabs(ft.h.v - ft.h.t) < 26;
    bool espera = false;
    for (const auto& t : m_t) espera |= t.salto == Salto::Sale && t.x.v < 1180 && t.y.v < H;
    for (int i = 0; i < static_cast<int>(m_t.size()); ++i) {
        Ficha3& t = m_t[static_cast<size_t>(i)];
        Muelle* todos[] = {&t.x, &t.y, &t.w, &t.h, &t.o, &t.m, &t.cw, &t.ch, &t.wh};
        auto pegada = [&] {
            t.x.s = 0;
            t.x.v = i < s ? ft.x.v - (s - i) * 212 : ft.x.v + ft.w.v + 22 + (i - s - 1) * 212;
        };
        auto fijar = [&] { for (Muelle* q : todos) q->fija(q->t); };
        auto fuera = [&] { return t.x.v > W + 20 || t.x.v + t.w.v < -20; };
        if (t.salto == Salto::Entra) {
            if ((t.a.v < .04f || fuera()) && lista_) {
                fijar();
                t.x.v = t.x.t + 1320;
                t.a.fija(1);
                t.salto = Salto::No;
            } else if (!fuera()) { t.a.t = 0; pegada(); }
        } else if (t.salto == Salto::Sale) {
            const float x = t.x.t;
            t.x.t = t.hx;
            t.x.paso(dt, 170, 1);
            t.x.t = x;
            if (fuera() || t.y.v > H) { fijar(); t.a.v = 0; t.a.s = 0; t.a.t = 1; t.salto = Salto::Pega; }
        } else if (t.salto == Salto::Pega) {
            if (i == s) t.salto = Salto::No;
            else {
                pegada();
                if (std::fabs(t.x.v - t.x.t) < 1 && !espera) { t.x.v = t.x.t; t.salto = Salto::No; }
            }
        } else if (!espera) for (Muelle* q : todos) q->paso(dt, K, Z);
        t.a.paso(dt, 420, 1);
    }
}

// ---------------------------------------------------------------- dibujo

float Ui::abrir() const { // cuánto va de la tarjeta a la pantalla completa
    const float t = lim(m_lanza > 0 ? m_lanza / .9f : m_vuelve);
    return t < .5f ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3.f) / 2;
}

void Ui::dibujaTarjeta(Lienzo& l, int i, float abre) {
    Ficha3& t = m_t[static_cast<size_t>(i)];
    const Elem& e = lista()[static_cast<size_t>(i)];
    const bool f = i == sel();
    R r{t.x.v, t.y.v, t.w.v, t.h.v};
    if (m_lanza > 0 || m_vuelve > 0) // las demás se hacen a un lado
        if (abre <= 0) {
            const float q = abrir();
            for (size_t k = 0; k < m_t.size(); ++k)
                if (lista()[k].id == m_lanzaE.id) r.x += (r.x < m_t[k].x.v ? -420.f : 420.f) * q;
        }
    t.cara = {r.x + t.m.v, r.y + t.m.v, t.cw.v, t.ch.v};
    r = mez(r, {0, 0, W, H}, abre);
    t.cara = mez(t.cara, r, abre);
    if (r.x > W + 40 || r.x + r.w < -40 || r.y > H + 40 || r.y + r.h < -40 || t.a.v < .01f) return;
    const float o = lim(t.o.v), D = f ? lim(m_dv.v) : 0, wh = lim(t.wh.v), a = lim(t.a.v);
    const float pl = 1 - abre; // las esquinas se enderezan al llenar la pantalla
    const bool suyo = m_cual == kAdaptativo && t.tonoDe == static_cast<std::uint64_t>(e.id);
    const C t1 = m_tono, t2 = m_tono2;
    if (suyo) { m_tono = t.tono; m_tono2 = t.tono2; } // su cristal, con su color; lo demás, con el del elegido
    vidrio(l, r, (31 + o * 9) * pl, .2f + .22f * o + .06f * D, 0, a, wh);
    if (suyo) { m_tono = t1; m_tono2 = t2; }
    if (f && m_nombre.v > .02f && !m_det)
        l.contorno({r.x - 6, r.y - 6, r.w + 12, r.h + 12}, {1, 1, 1, a * lim(m_nombre.v) * (t.salto == Salto::No ? 1.f : 0.f)}, 37, 3.5f);
    const bool vert = verticales && !m_todo;
    const Tex c = con.cuadrada(e);
    const float tenue = e.oculto && m_p == 1 ? mez(.38f, 1, std::max(D, abre)) : 1; // los ocultos se distinguen
    const float rad = (24 + o * 4) * pl;
    const Tex al = vert && e.tipo != Tipo::Sistema ? con.soloAlta(e) : nullptr;
    if (al) l.imagen(al, t.cara, rad, a * tenue);
    else if (vert && c) { // sin carátula: su icono, sobre él mismo difuminado
        l.caja(t.cara, {.16f, .19f, .27f, .9f * a}, rad);
        l.imagen(c, t.cara, rad, .32f * a * tenue);
        l.caja(t.cara, {0, 0, 0, .22f * a}, rad);
        const float z = t.cara.w * .74f;
        l.imagen(c, {t.cara.x + (t.cara.w - z) / 2, t.cara.y + (t.cara.h - z) / 2, z, z}, z * .16f, a * tenue);
    } else if (c) l.imagen(c, t.cara, rad, a * tenue);
    else {
        l.caja(t.cara, {.16f, .19f, .27f, .9f * a}, rad);
        const std::string letra = e.nombre.empty() ? "?" : e.nombre.substr(0, largo(static_cast<unsigned char>(e.nombre[0])));
        l.texto(letra, t.cara.x + (t.cara.w - l.ancho(letra, F33)) / 2, t.cara.y + t.cara.h / 2, F33, {1, 1, 1, .85f * a * tenue});
    }
    if (e.tipo == Tipo::Sistema) {
        const char* ic = e.accion == "album" ? "photo" : e.accion == "ajustes" ? "gear" : e.accion == "usuarios" ? "friends"
                       : e.accion == "controles" ? "pad" : "news";
        l.icono(ic, t.cara.x + t.cara.w / 2, t.cara.y + t.cara.h / 2, t.cara.w * .4f, {1, 1, 1, a});
    }
    if (D > .01f)
        if (const Tex al = con.alta(e)) l.imagen(al, t.cara, rad, D);
    if (abre > 0) { // por dentro aparece su fondo y, mientras crece, todo se va a negro
        const float q = suave(abre / .45f);
        if (const Tex p = con.paisaje(e)) l.imagen(p, r, (31 + o * 9) * pl, q);
        else l.caja(r, {.05f, .06f, .1f, q}, (31 + o * 9) * pl);
        l.caja(r, {0, 0, 0, negro(abre)}, (31 + o * 9) * pl);
    }
    if (abre > .25f) return;
    if (!f && e.fijo && !m_todo) l.caja({t.cara.x + t.cara.w - 22, t.cara.y + 12, 10, 10}, {1, 1, 1, .95f * a}, 5);
    if (abre <= 0) zona(r, [this, i, f] {
        if (m_det) return;
        if (f) boton(Boton::A);
        else { sel() = i; con.sonido("navigation"); colocar(); }
    });
    const float ia0 = lim((o - .12f) / .3f) * lim(1 - abre * 4) * a, ia = ia0;
    if (!f && (ia < .01f || m_todo || m_det)) return;
    const C txt = letra(1, wh);
    const bool tinta = txt.r < .5f; // letras oscuras sobre cristal claro
    if (const float iaV = vert ? ia * (1 - D) : 0; iaV > .01f) { // vertical: bajo la carátula
        const float x = r.x + 16, w = r.w - 32, y0 = t.cara.y + t.cara.h + 10;
        const std::string bt = wh > .5f ? "Continuar" : e.tipo == Tipo::Juego ? "Jugar" : "Abrir";
        const C osc{.043f, .059f, .086f, 1}, fondo = tinta ? kTinta : kBlanco, let = tinta ? kBlanco : osc;
        const R b{x, y0 + 64, w, 46};
        l.recorte(&r);
        const std::string hs = horas(e);
        corre(l, e.nombre, x, y0 + (hs.empty() ? 30 : 15), F24, alfa(txt, iaV), w, f, false); // sin tiempo, el nombre baja a su lugar
        if (!hs.empty()) l.texto(recorta(l, hs, F18, w), x, y0 + 43, F18, alfa(txt, .8f * iaV));
        const float q = iaV * controles(), bw = 28 + 10 + l.ancho(bt, F20), bx = b.x + (b.w - bw) / 2;
        l.caja(f ? gel(b) : b, alfa(fondo, q), 23 + (f ? m_gel.v * 5 : 0));
        tecla(l, "A", bx + 14, b.y + 23, 28, alfa(let, q), alfa(fondo, q));
        l.texto(bt, bx + 38, b.y + 23, F20, alfa(let, q));
        l.recorte(nullptr);
        if (f) { m_rJugar = b; zona(b, [this] { boton(Boton::A); }); }
    }
    if (const float ia = vert ? ia0 * D : ia0; ia > .01f) {
        constexpr float ancho = 322;
        const float E = 1 - (1 - D) * (1 - D); // el título se adelanta a la tarjeta
        const auto nombre = renglones(l, e.nombre, F33, ancho, 3);
        const size_t nr = std::clamp<size_t>(nombre.size(), 1, 3) - 1; // en la información, más renglones van más juntos
        constexpr float kSube[] = {30, 14, 6}, kBoton[] = {58, 38, 32}, kHoras[] = {23, 17, 15};
        const bool pausa = wh > .5f;
        const std::string bt = pausa ? "Continuar" : e.tipo == Tipo::Juego ? "Jugar" : "Abrir";
        const std::string hs = recorta(l, horas(e, true), F18, ancho);
        const bool oculto = horas(e).empty(); // en el inicio no se ve; al abrir las opciones aparece mientras el botón baja
        const float sinHoras = oculto ? 24 * (1 - E) : 0, verHoras = oculto ? E : 1;
        const float alto = nombre.size() * 36.f + 10 + 26 + 22 + 54 - sinHoras;
        const float x = t.cara.x + t.cara.w + 26 + 22 * D;
        const float y0 = std::max(r.y + 6, mez(r.y + (r.h - alto) / 2, (D > 0 && m_dv.t > 0 ? t.y.t : r.y) + kSube[nr], E)), y = y0 + nombre.size() * 36.f + mez(58, kBoton[nr], E) - sinHoras;
        const float bw = 11 + 32 + 12 + l.ancho(bt, F20) + 24;
        const bool opaco = D < .5f || m_di == 0;
        const C osc{.043f, .059f, .086f, 1};
        const C fondo = opaco ? (tinta ? kTinta : kBlanco) : tinta ? C{.063f, .082f, .122f, .15f} : C{1, 1, 1, .19f};
        const C let = opaco ? (tinta ? kBlanco : osc) : txt;
        if (f) m_rJugar = {x, y, bw, 54};
        if (m_cas > 0 && abre <= 0 && m_di == 0) {
            if (D < .995f) m_foD.hay = false; // mientras sube va pegado al botón
            dibujaFoco(l, foco(m_foD, {x - 5, y - 5, bw + 10, 64}), 32, ia * lim(m_cas / .2f));
        }
        auto pinta = [&](float q) {
            float yy = y0;
            for (const auto& n : nombre) { l.texto(n, x, yy + 18, F33, alfa(txt, q)); yy += 36; }
            if (verHoras > .01f) l.texto(hs, x, yy + mez(23, kHoras[nr], E), F18, alfa(txt, .94f * q * verHoras));
            q *= controles(); // tras el bloqueo no hay botones
            l.caja(gel({x, y, bw, 54}), alfa(fondo, q), 27 + m_gel.v * 5);
            tecla(l, "A", x + 27, y + 27, 32, alfa(let, q), alfa(opaco ? fondo : tinta ? kBlanco : osc, q));
            l.texto(bt, x + 55, y + 27, F20, alfa(let, q));
        };
        if (D < .01f && t.w.v < 663.5f) { // la tarjeta lo va descubriendo conforme crece, con la orilla suave
            constexpr int n = 6;
            const float fin = std::floor(r.x + r.w - 6), paso = std::max(1.f, std::round(8 * lim((1 - o) * 5))), ini = fin - n * paso, izq = std::floor(x - 8);
            float ancho_ = bw;
            for (const auto& q : nombre) ancho_ = std::max(ancho_, l.ancho(q, F33));
            for (int k = 0; k <= n; ++k) {
                const float xa = k ? ini + (k - 1) * paso : izq, xb = k ? xa + paso : ini;
                const R z{std::max(izq, xa), r.y, xb - std::max(izq, xa), r.h};
                if (z.w < 1 || z.x > x + ancho_ + 4) continue;
                l.recorte(&z);
                pinta(ia * (1 - static_cast<float>(k) / (n + 1)));
                l.recorte(nullptr);
            }
        } else pinta(ia);
        if (f) zona({x, y, bw, 54}, [this] { if (m_det) { m_di = 0; m_edita = false; } boton(Boton::A); });
    }
    if (f && m_cas > 0 && abre <= 0) {
        const bool corta = t.w.v < 1167 || t.h.v < 523;
        if (corta) l.recorte(&r);
        dibujaOpciones(l, t, txt, wh);
        if (corta) l.recorte(nullptr);
    }
}

void Ui::dibujaOpciones(Lienzo& l, const Ficha3& t, C txt, float) {
    const Elem* e = actual();
    if (!e) return;
    auto llega = [&](int k) { return suave((m_cas - .04f * k) / .24f); }; // uno tras otro
    float a = llega(0), baja = (1 - a) * 16;
    const Ficha fi = con.ficha(*e);
    // Versión, tamaño y lugar, arriba a la derecha
    float der = t.x.v + t.w.v - 36;
    const std::pair<const char*, std::string> datos[] = {{"Guardado en", fi.lugar}, {"Tamaño", fi.tam}, {"Versión", fi.version}};
    for (const auto& [n, v] : datos) {
        const std::string s = v.empty() ? "—" : recorta(l, v, F21, 170);
        const float w = std::max(l.ancho(n, F16), l.ancho(s, F21));
        der -= w;
        l.texto(n, der, 144 + baja, F16, alfa(txt, .92f * a));
        l.texto(s, der, 169 + baja, F21, alfa(txt, a));
        der -= 36;
    }
    static const char* const nombres[] = {"", "Miniatura", "Carátula", "Fondo", "Cambiar nombre", "Fijar al inicio", "Mostrar en Juegos", "Mostrar en Homebrew", "Restablecer apariencia", "Borrar de la consola"};
    const bool tinta = txt.r < .5f;
    const auto o = ops(*e);
    const C relleno = tinta ? C{.063f, .082f, .122f, 1} : C{1, 1, 1, 1};
    // Las tres imágenes de la tarjeta, como se ven en cada lugar
    const bool muchas = o.size() > 9; // con una fila más, las imágenes ceden un poco de alto
    const float ty = (renglones(l, e->nombre, F33, 322, 3).size() > 2 ? 312 : 290) - (muchas ? 6 : 0); // un título de tres renglones pide más lugar
    const float alto = muchas ? 92 : 106, ancho[3] = {243, 211, 279}, foto[3] = {86, 57, 136};
    float tx = 431;
    const float yl = ty + alto + 8, pl = std::min(52.f, (614 - yl) / (static_cast<int>(o.size()) - 4));
    if (m_di > 0) { // el marco de lo elegido va debajo de todo
        R q{431, yl + (m_di - 4) * pl, 757, pl - 2};
        if (m_di <= 3) { q = {431, ty, ancho[m_di - 1], alto}; for (int i = 1; i < m_di; ++i) q.x += ancho[i - 1] + 12; }
        m_rFoco = q;
        dibujaFoco(l, foco(m_foD, q), 22, llega(m_di));
    }
    for (int i = 1; i <= 3; ++i) {
        const Op q = o[static_cast<size_t>(i)];
        a = llega(i); baja = (1 - a) * 16;
        const R r{tx, ty + baja, ancho[i - 1], alto};
        const bool foco = m_di == i, edita = foco && m_edita;
        l.caja(r, alfa(relleno, (edita ? .24f : .07f) * a), 22);
        if (edita) l.contorno(r, alfa(txt, a), 22, 3);
        const float fh = alto - 20;
        const R im{r.x + 10, r.y + 10, foto[i - 1] * fh / 86, fh};
        if (const Tex t2 = q == Miniatura ? con.cuadrada(*e) : q == Caratula ? con.alta(*e) : con.paisaje(*e)) l.imagen(t2, im, 13, a);
        else l.caja(im, {.16f, .19f, .27f, .9f * a}, 13);
        const float x = im.x + im.w + 12, w = r.x + r.w - 8 - x;
        l.texto(nombres[q], x, r.y + alto / 2 - 15, F20m, alfa(txt, a));
        const std::string v = con.aparienciaTexto(*e, arte(q));
        if (edita) {
            const std::string n = recorta(l, v, F16, w - 36);
            l.texto("‹", x, r.y + alto / 2 + 14, F24, alfa(txt, a));
            l.texto(n, x + 16, r.y + alto / 2 + 15, F16, alfa(txt, a));
            l.texto("›", x + 16 + l.ancho(n, F16) + 8, r.y + alto / 2 + 14, F24, alfa(txt, a));
            zona({r.x, r.y, r.w / 2, r.h}, [this] { boton(Boton::Izq); });
            zona({r.x + r.w / 2, r.y, r.w / 2, r.h}, [this] { boton(Boton::Der); });
        } else {
            l.texto(recorta(l, v, F16, w), x, r.y + alto / 2 + 15, F16, alfa(txt, .9f * a));
            zona(r, [this, i] { m_edita = false; m_di = m_tira = i; boton(Boton::A); });
        }
        tx += r.w + 12;
    }
    const float y0 = ty + alto + 8, paso = std::min(52.f, (614 - y0) / (static_cast<int>(o.size()) - 4));
    for (int i = 4; i < static_cast<int>(o.size()); ++i) {
        const Op q = o[static_cast<size_t>(i)];
        a = llega(i); baja = (1 - a) * 16;
        const R r{431, y0 + (i - 4) * paso + baja, 757, paso - 2};
        const float cy = r.y + r.h / 2, d = r.x + r.w - 18;
        if (q == Borrar) esmerilRojo(l, r, a);
        l.texto(nombres[q], r.x + 18, cy, F20m, q == Borrar ? alfa(kBlanco, a) : alfa(txt, a));
        zona(r, [this, i] { m_edita = false; m_di = i; boton(Boton::A); });
        if (q == Fijar) interruptor(l, d, cy, e->fijo, txt, a);
        if (q == EnJuegos) interruptor(l, d, cy, e->enJuegos, txt, a);
        if (q == EnHomebrew) interruptor(l, d, cy, !e->oculto, txt, a);
    }
}

float Ui::capsulaUsuario(Lienzo& l, float a, float sube, float pista, bool cristal) {
    const std::string yo = con.usuario();
    const float lw = std::max(26.f, l.ancho("L", F14) + 14), w = 22 + l.ancho(yo, F20) + mez(22, 13 + lw + 13, pista);
    const float g = m_bloqE.v > .005f ? std::clamp(m_cap.s * -.45f, -4.f, 4.f) : 0; // al estirarse adelgaza y al rebotar engorda
    if (cristal) vidrio(l, m_rU = {56, 32 + sube - g / 2, w, 48 + g}, 24 + g / 2, .36f, 0, a);
    l.texto(yo, 78, 56 + sube + sube20(yo), F20, letra(a));
    if (pista > .01f) teclaEn(l, "L", 56 + w - 13 - lw / 2, 56 + sube, 26, a * curva(pista, .65f, .9f), true); // al desbloquear, sale de la orilla que se estira
    return w;
}
void Ui::capsulaEstado(Lienzo& l, float a, float sube, float pista, bool cristal, float bat) {
    const Estado e = con.estado();
    const C c = letra(a);
    const float lw = std::max(26.f, l.ancho("L", F14) + 14), ini = mez(20, 20 + lw + 14, pista);
    const float bw = l.ancho(e.bateria, F18), cw = ini + 24 + 14 + bw + 14 + 31 + 20, x = W - 56 - cw, cy = 56 + sube;
    const float g = m_bloqE.v > .005f ? std::clamp(m_cap.s * -.45f, -4.f, 4.f) : 0;
    if (cristal) vidrio(l, m_rE = {x, 32 + sube - g / 2, cw, 48 + g}, 24 + g / 2, .36f, 0, a);
    if (cristal) m_rG = {x - 12 - 48, 32 + sube, 48, 48}; // Ajustes: una burbuja con el engrane a su izquierda
    // Bloqueada, la burbuja es la tarjeta del bloqueo (la dibuja él); abierto Ajustes, es su panel.
    if (const float ga = cristal && m_bloqE.v <= .005f && !(panelVisible() && m_panel.grande) ? a * curva(pista, .65f, .9f) : 0; ga > .01f) {
        burbuja(l, tarjetaBloqueo(), lim(m_tar.v), ga); // (recién desbloqueada, todavía llegando)
        if (ga > .5f && !m_bloq && !panelVisible()) zona(m_rG, [this] { con.sonido("activation"); con.abrirAjustes(); });
    }
    m_respira = cristal && ((e.descarga >= 0 && e.descarga < 1) || (e.nueva && e.descarga < 0));
    if (cristal && (e.descarga >= 0 || e.nueva)) { // la actualización: dos destellos si hay una nueva; respira mientras baja; ya lista, azul fija
        const R b = {m_rE.x + 1.5f, m_rE.y + 1.5f, m_rE.w - 3, m_rE.h - 3};
        const std::uint64_t ms = con.milis(), f = ms % 2400, sube = f < 1200 ? f : 2400 - f, n = ms % 2500; // igual que la luz de HOME: mismo reloj y misma forma
        const float pulso = e.descarga < 0 ? ((n < 120 || (n >= 260 && n < 380)) ? 1.f : 0.f) : (8 + 247.f * sube / 1200) / 255, az = e.descarga >= 1 ? .62f : .16f + .34f * pulso;
        l.caja(m_rE, {.16f, .48f, 1, az * a}, m_rE.h / 2);
        l.contorno(b, {.62f, .80f, 1, (e.descarga >= 1 ? .7f : .2f + .3f * pulso) * a}, b.h / 2, 1.5f);
    }
    if (pista > .01f) teclaEn(l, "R", x + 20 + lw / 2, cy, 26, a * curva(pista, .65f, .9f), true);
    wifi(l, x + ini + 12, cy, 38, c, e);
    if (bat > .01f) {
        l.texto(e.bateria, x + ini + 38, cy, F18, alfa(c, bat));
        bateria(l, x + ini + 52 + bw, cy, e, alfa(c, bat));
    }
    if (pista > .9f && cristal && !m_bloq) zona({x, 32, cw, 48}, [this] { boton(Boton::Rr); });
}
void Ui::dibujaArriba(Lienzo& l) {
    const Estado e = con.estado();
    const bool hay = panelVisible(), bl = m_bloqE.v > .005f; // mientras un panel está abierto, su cápsula es él; al desbloquear, las pone el bloqueo
    const float w = capsulaUsuario(l, bl || (hay && m_panel.izq) ? 0 : 1, 0, m_cap.v);
    zona({56, 32, w, 48}, [this] { boton(Boton::L); });
    const float xh = 56 + w + 26;
    l.texto(e.hora, xh, 56, F30, kBlanco);
    l.texto(e.fecha, xh + l.ancho(e.hora, F30) + 18, 57, F18, {1, 1, 1, .9f * (1 - lim(m_nombre.v))});
    if (m_nombre.v > .02f)
        if (const Elem* q = actual()) {
            const std::string n = recorta(l, q->nombre, F24, 420);
            l.texto(n, (W - l.ancho(n, F24)) / 2, 56, F24, {1, 1, 1, lim(m_nombre.v)});
        }
    capsulaEstado(l, bl ? 0 : hay && !m_panel.izq && !m_panel.grande ? 0 : 1, 0, m_cap.v); // con Ajustes, en su lugar: Ajustes sale de la burbuja
}

static const char* const kPestanas[3] = {"Juegos", "Homebrew", "Sistema"};
void Ui::mideDock(Lienzo& l) {
    if (m_dockListo) return;
    float x = 111;
    for (int i = 0; i < 3; ++i) { m_dockX[i] = x; m_dockW[i] = i == 1 && sinHomebrew ? 0 : l.ancho(kPestanas[i], F20m) + 48; x += m_dockW[i]; }
    m_dockAncho = x + 5 - 106;
    m_dockListo = true;
    m_lx.fija(m_dockX[m_p]);
    m_lw.fija(m_dockW[m_p]);
}
void Ui::dock(Lienzo& l, R r, float a) { // lo que lleva dentro la barra, que sigue a su cristal mientras se forma
    if (a < .01f) return;
    const float dx = r.x + r.w / 2 - 106 - m_dockAncho / 2, dy = r.y + r.h / 2 - 666;
    const float lev = lim(m_lev.v, 0, 1.15f);
    if (lev < .99f) vidrio(l, {m_lx.v + dx, 643 + dy, m_lw.v, 46}, 23, .06f, .13f, a * (1 - lim(lev)));
    for (int i = 0; i < 3; ++i) {
        if (m_dockW[i] < 1) continue; // (oculta)
        const float cerca = lim(1 - std::fabs(m_dockX[i] + m_dockW[i] / 2 - m_lx.v - m_lw.v / 2) / (m_dockW[i] * .9f));
        l.texto(kPestanas[i], m_dockX[i] + 24 + dx, 666 + dy, F20m, letra(a * (.80f + .20f * cerca)));
    }
    if (lev > .01f) { // la gota: más alta que la barra, se aplana al correr
        const float st = std::min(38.f, std::fabs(m_lx.s) * .035f), w = m_lw.v + 12 * lev + st, h = 46 + 24 * lev - st * .34f;
        l.lente({m_lx.v + dx + (m_lw.v - w) / 2, 666 + dy - h / 2, w, h}, h / 2, 1 + .17f * lev, lev, a * lim(lev * 3));
    }
}
void Ui::dibujaAbajo(Lienzo& l) {
    const C osc{.043f, .059f, .086f, 1}, chip{1, 1, 1, .9f};
    mideDock(l);
    const float a = lim(1 - m_dv.v * 1.6f) * (m_panel.grande && panelVisible() ? 1 - lim(m_panel.g.v) : 1); // Ajustes en grande: abajo solo B y A
    if (a > .01f) {
        const R r{106, 638, m_dockAncho, 56}; // (bloqueada, queda atrás del cristal del bloqueo)
        vidrio(l, r, 28, .36f, 0, a);
        dock(l, r, a);
        tecla(l, "ZL", 75, 666, 26, alfa(chip, a), alfa(osc, a), true);
        tecla(l, "ZR", 106 + m_dockAncho + 31, 666, 26, alfa(chip, a), alfa(osc, a), true);
        zona({50, 640, 52, 52}, [this] { if (!m_det) boton(Boton::ZL); });
        zona({106 + m_dockAncho + 6, 640, 52, 52}, [this] { if (!m_det) boton(Boton::ZR); });
        for (int i = 0; i < 3; ++i)
            if (m_dockW[i] >= 1) zona({m_dockX[i], 638, m_dockW[i], 56}, [this, i] { if (!m_det && i != m_p) pagina_(i - m_p); });
    }
    struct Pista { const char* k; const char* t; bool no; Boton b; };
    const Elem* e = actual();
    const std::string menos = m_p == 1 ? verOcultos ? "Sin ocultos" : "Ver ocultos" : recorta(l, con.nombreMenos(), F18, 160);
    const bool aj = m_panel.grande && m_panel.abierto;
    const std::vector<Pista> p = aj ? std::vector<Pista>{{"B", "Cancelar", false, Boton::B}, {"A", "Confirmar", false, Boton::A}} : m_det ? (m_edita ? std::vector<Pista>{{"‹", "", false, Boton::Izq}, {"›", "Cambiar imagen", false, Boton::Der}, {"A", "Listo", false, Boton::A}} : std::vector<Pista>{{"A", "Elegir", false, Boton::A}, {"B", "Volver", false, Boton::B}})
        : std::vector<Pista>{{"X", "Cerrar", !con.abierto(), Boton::X}, {"Y", m_todo ? "Ver fila" : "Ver todo", false, Boton::Y},
                             {"−", menos.c_str(), m_p == 1 && !ocultos, Boton::Menos}, {"+", "Opciones", !e || e->tipo == Tipo::Sistema, Boton::Mas}};
    float x = W - 56;
    for (auto it = p.rbegin(); it != p.rend(); ++it) {
        const float w = 28 + 9 + l.ancho(it->t, F18), al = it->no ? .45f : 1.f;
        x -= w;
        tecla(l, it->k, x + 14, 666, 28, {1, 1, 1, al}, {.043f, .059f, .086f, al});
        l.texto(it->t, x + 37, 666, F18, {1, 1, 1, al});
        if (it->b == Boton::X) m_rX = {x - 8, 642, w + 16, 48};
        zona({x - 8, 640, w + 16, 52}, [this, b = it->b] { boton(b); });
        x -= 22;
    }
}

// Un texto que no cabe: el elegido se recorre dentro de su espacio para leerse completo; los demás terminan en "…".
void Ui::corre(Lienzo& l, const std::string& s0, float x, float cy, Fuente f, C c, float w, bool elegida, bool traduce) {
    const std::string s = traduce ? idioma::ver(s0) : s0;
    const float an = l.ancho(s, f);
    if (an <= w + .5f) { l.texto(s, x, cy, f, c); return; }
    if (!elegida || w < 20) { l.texto(recorta(l, s, f, w), x, cy, f, c); return; }
    const std::size_t clave = std::hash<std::string>{}(s);
    auto [it, nuevo] = m_corren.try_emplace(clave, m_reloj, m_reloj);
    if (!nuevo && m_reloj - it->second.second > .3f) it->second.first = m_reloj; // volvió a elegirse: empieza otra vez
    it->second.second = m_reloj;
    if (m_corren.size() > 24) // los que ya no se ven
        for (auto k = m_corren.begin(); k != m_corren.end();) k = m_reloj - k->second.second > 1 ? m_corren.erase(k) : std::next(k);
    constexpr float vel = 42, quieto = 1.3f, va = .35f; // px/s; pausa al principio y al final; lo que tarda en volver
    const float sobra = an - w, ida = sobra / vel, ciclo = quieto + ida + quieto + va;
    const float t = std::fmod(m_reloj - it->second.first, ciclo);
    float dx = 0, al = 1;
    if (t < quieto) dx = 0;
    else if (t < quieto + ida) { const float u = (t - quieto) / ida; dx = sobra * u * u * (3 - 2 * u); }
    else if (t < quieto + ida + quieto) dx = sobra;
    else { dx = sobra; al = 1 - lim((t - quieto - ida - quieto) / va); } // se desvanece y aparece desde el principio
    if (t < .25f && m_reloj - it->second.first > ciclo) al = lim(t / .25f);
    const R z{x, cy - 24, w, 48};
    l.recorte(&z);
    l.texto(s, x - dx, cy, f, alfa(c, al));
    l.recorte(nullptr);
}

void Ui::dibujaFila(Lienzo& l, Panel& p, int i, R r, float a) {
    const Fila& f = p.f[static_cast<size_t>(i)];
    const bool elegida = p.i == i && (&p == &m_lado ? m_panel.enLado : &p == &m_panel ? !(m_panel.grande && m_panel.enLado) : true);
    if (f.grupo) { l.texto(f.nombre, r.x + 18, r.y + r.h - 13, F16, letra(.62f * a)); return; }
    if (f.parrafo) {
        float y = r.y + 19;
        for (const auto& t : renglones(l, f.nombre, F18, r.w - 36, 40)) { l.texto(t, r.x + 18, y, F18, letra(.82f * a)); y += 26; }
        return;
    }
    if (f.cabeza) { // la canción: su nombre grande (corre si no cabe), el artista y cuánto va
        const float x = r.x + 10, w = r.w - 20, bat = m_panel.izq ? 0 : lim(m_bat.v);
        corre(l, f.nombre, x, r.y + 28, F24, letra(a), w - 100 * bat, true, false); // (a la derecha, la batería)
        if (!f.sub.empty()) corre(l, f.sub, x, r.y + 58, F18, letra(.75f * a), w, true, false);
        if (f.progreso) {
            const float v = f.progreso();
            const R b{x, r.y + 82, w, 6};
            l.caja(b, letra(.2f * a), 3);
            if (v >= 0) l.caja({b.x, b.y, std::max(6.f, b.w * lim(v)), b.h}, letra(a), 3);
            if (f.dice) {
                const std::string t = f.dice();
                const auto k = t.find(" / ");
                const std::string i0 = k == std::string::npos ? t : t.substr(0, k), i1 = k == std::string::npos ? std::string() : t.substr(k + 3);
                l.texto(i0, x, r.y + 104, F16, letra(.7f * a));
                if (!i1.empty()) l.texto(i1, x + w - l.ancho(i1, F16), r.y + 104, F16, letra(.7f * a));
            }
        }
        return;
    }
    const float cy = r.y + r.h / 2, d = r.x + r.w - 18;
    const C base = letra(a);
    C txt = base;
    if (f.activa) { // esmerilado blanco: el usuario que juega
        l.caja(r, {.91f, .925f, .95f, .88f * a}, 22);
        l.contorno(r, {1, 1, 1, .85f * a}, 22, 1.5f);
        txt = alfa(kTinta, a);
    }
    if (f.llena && f.progreso) { // la descarga: se va llenando la cápsula entera
        const float v = f.progreso();
        if (v >= 0) {
            l.caja(r, {1, 1, 1, .13f * a}, 22); // el fondo, como un botón del panel: cristal blanco sobre el tema
            const R q{r.x, r.y, std::max(44.f, r.w * lim(v)), r.h}; // lo que va: cristal esmerilado azul, como el camino de la actualización
            l.caja(q, {.16f, .48f, 1, .5f * a}, 22);
            l.contorno(q, {.62f, .80f, 1, .75f * a}, 22, 1.5f);
        }
    }
    float x = r.x + 18;
    if (f.roja) {
        esmerilRojo(l, r, a);
        txt = alfa(kBlanco, a);
    }
    if (f.azul && f.azul() && !(f.llena && f.progreso && f.progreso() >= 0)) { // el camino a la actualización (llenándose, el azul es lo que va)
        if (!f.activa) l.caja(r, {.16f, .48f, 1, .34f * a}, 22);
        l.contorno(r, {.62f, .80f, 1, .75f * a}, 22, 1.5f);
    }
    if (f.pinta && f.num) { // barra ancha, pintada con los colores que da
        const float v = lim(f.num() / 100.f), bw = r.w - 36, by = r.y + 52;
        l.texto(f.nombre, x, r.y + 25, F20m, txt);
        if (f.dice) { const std::string s = f.dice(); l.texto(s, d - l.ancho(s, F18), r.y + 25, F18, alfa(txt, .92f)); }
        l.contorno({x - 2, by - 2, bw + 4, 22}, alfa(txt, .5f), 11, 1.5f);
        constexpr int n = 79;
        for (int k = 0; k < n; ++k) { // las puntas, redondas
            const float w = bw / n, m = std::min<float>(k + .5f, n - k - .5f) * w, q = m < 9 ? 9 - std::sqrt(81 - (9 - m) * (9 - m)) : 0;
            l.caja({x + k * w, by + q, w + .6f, 18 - 2 * q}, alfa(f.pinta((k + .5f) / n), a), 0);
        }
        const float px = x + 9 + (bw - 18) * v;
        l.caja({px - 14, by - 5, 28, 28}, alfa(kBlanco, a), 14);
        l.caja({px - 10.5f, by - 1.5f, 21, 21}, alfa(f.pinta(v), a), 10.5f);
        zona(r, [this, &p, i] { p.i = i; });
        m_barras.push_back({{r.x, r.y + 34, r.w, r.h - 34}, &p, i, x, bw});
        return;
    }
    if (f.ancha) {
        const R im{x - 4, cy - 27, 96, 54};
        l.caja(im, {.45f, .5f, .6f, .35f * a}, 12);
        if (f.foto) l.imagen(f.foto, im, 12, a);
        x += 106;
    } else if (f.foto || f.redonda) {
        if (f.foto) l.imagen(f.foto, {x, cy - 24, 48, 48}, 24, a);
        else l.caja({x, cy - 24, 48, 48}, {.45f, .5f, .6f, a}, 24);
        l.contorno({x - 2, cy - 26, 52, 52}, alfa(txt, .7f), 26, 2);
        x += 62;
    }
    if (f.tono >= 0) {
        const Tono& t = tono(f.tono);
        const bool dos = f.tono == kAutomatico || f.tono == kTransOscuro || f.tono == kAdaptativo;
        l.caja({x, cy - 15, 30, 30}, alfa(f.tono == kAdaptativo ? C{.10f, .45f, .85f, 1} : dos ? tono(kOscuro).muestra : f.tono == kPersonalizado ? m_propio : t.muestra, (f.tono == kTransparente ? .35f : 1.f) * a), 15);
        if (dos) l.caja({x + 7, cy - 8, 16, 16}, alfa(t.muestra, a), 8);
        l.contorno({x - 1, cy - 16, 32, 32}, alfa(txt, .75f), 16, 2);
        x += 46;
    }
    float der = d;
    const float bl = f.pon ? 210.f : 150.f;
    if (f.clase == Fila::Barra && f.num) {
        barra(l, d, cy, bl, f.num(), alfa(txt, 1 / std::max(.01f, a)), a);
        der -= bl + 14;
        if (m_barP == &p && m_barI == i) { // la gota: aumenta la barra donde va
            const float v = lim(f.num() / 100.f), g = lim(m_barL.v, 0, 1.2f);
            if (g < .03f) m_barV.fija(v);
            m_barV.t = v;
            const float st = std::min(20.f, std::fabs(m_barV.s) * 14), w = (46 + st) * g, h = (32 - st * .4f) * g;
            if (g > .05f) l.lente({d - bl + bl * m_barV.v - w / 2, cy - h / 2, w, h}, h / 2, 1 + .35f * g, lim(g), a * lim(g * 2));
        }
        if (f.cambia) m_barras.push_back({{d - bl - 14, r.y, bl + 32, r.h}, &p, i, d - bl, bl});
    }
    if (f.clase == Fila::Interruptor && f.si) { interruptor(l, d, cy, f.si(), alfa(txt, 1 / std::max(.01f, a)), a); der -= 68; }
    if (f.progreso) { // la descarga: cuánto va, y una barra fina abajo
        const float v = f.progreso();
        if (v >= 0) {
            const std::string t = f.dice ? f.dice() : v >= 1 ? "Lista" : std::to_string(static_cast<int>(v * 100)) + " %"; // (la música dice su tiempo)
            l.texto(t, d - l.ancho(t, F18), f.llena ? cy : cy - 6, F18, alfa(txt, .92f));
            der -= l.ancho(t, F18) + 14;
            if (!f.llena) {
                const R b{x, r.y + r.h - 13, d - x, 5};
                l.caja(b, alfa(txt, .18f), 2.5f);
                l.caja({b.x, b.y, std::max(5.f, b.w * lim(v)), b.h}, {.45f, .70f, 1, a}, 2.5f);
            }
        }
    }
    if ((f.clase == Fila::Valor || f.clase == Fila::Dato) && f.dice) {
        const std::string v = idioma::ver(f.dice());
        const float vw = std::min(190.f, l.ancho(v, F18));
        corre(l, v, d - vw, cy, F18, alfa(txt, .92f), vw, elegida);
        der -= vw + 14;
    }
    if (f.sub.empty()) corre(l, f.nombre, x, f.progreso && !f.llena ? cy - 6 : cy, F20m, txt, der - x, elegida); // con barra: un poco arriba
    else {
        corre(l, f.nombre, x, cy - 12, F20m, txt, der - x, elegida);
        corre(l, f.sub, x, cy + 13, F16, alfa(txt, .9f), der - x, elegida);
    }
    zona(r, [this, &p, i, d] {
        p.i = i;
        Fila& g = p.f[static_cast<size_t>(i)];
        (void)d;
        if (g.clase != Fila::Dato) pulsaFila(p);
    });
}

void Ui::dibujaBoton(Lienzo& l, Panel& p, int i, R r, float a) {
    const Fila& f = p.f[static_cast<size_t>(i)];
    const bool si = f.si && f.si();
    const C c = si ? alfa(kTinta, a) : letra(a);
    if (f.roja) esmerilRojo(l, {r.x - 5, r.y - 5, r.w + 10, r.h + 10}, a); // apagar: también de botón, en rojo
    else if (f.azul && f.azul()) { l.caja(gel(r, 2), {.16f, .48f, 1, .45f * a}, 22); l.contorno(gel(r, 2), {.62f, .80f, 1, .75f * a}, 22, 1.5f); } // el camino a la actualización
    else l.caja(gel(r, 2), si ? C{.95f, .96f, .98f, .94f * a} : C{1, 1, 1, .13f * a}, 22);
    const bool dice = r.w > 150; // con lugar, también su nombre
    const float wt = dice ? l.ancho(f.nombre, F20m) + 12 : 0, x = r.x + (r.w - 39 - wt) / 2;
    if (std::string(f.icono) != "wifi") l.icono(f.icono, x + 19.5f, r.y + r.h / 2, 39, c);
    else if (si) wifi(l, x + 19.5f, r.y + r.h / 2, 56, c, con.estado()); // (ese dibujo trae margen)
    else l.icono("wifi", x + 19.5f, r.y + r.h / 2 - 56 / 24.f, 56, c);
    if (dice) l.texto(f.nombre, x + 39 + 12, r.y + r.h / 2, F20m, c);
    zona(r, [this, &p, i] { p.i = i; pulsaFila(p); });
}

void Ui::dibujaPanel(Lienzo& l) { // la cápsula de su esquina se abre hasta ser el panel
    const float ev = m_panel.e.v;
    if (!panelVisible()) { m_copiaP = -1; return; }
    l.capa(1);
    if (m_copiaP < 0 || !escenaQuieta() || m_reloj - m_copiaP > .5f) { l.capturar(); m_copiaP = m_reloj; } // solo si algo cambió atrás
    if (m_panel.abierto) zona({0, 0, W, H}, [this] { m_panel.abierto = false; m_panel.e.t = 0; con.sonido("hide_modal"); });
    const R de = m_panel.grande ? m_rG : m_panel.izq ? m_rU : m_rE, fin = finPanel(); // Ajustes nace de su burbuja
    const bool gr = m_panel.grande;
    constexpr float kLado = 314; // la columna de las secciones (la línea, un poco a la derecha)
    const float x = gr ? fin.x + kLado + 2 : fin.x; // donde empieza lo de la derecha (crece junto con el cristal)
    const float cw = gr ? fin.x + fin.w - 24 - (x + 24) : 352;
    const bool cab = !gr && !m_panel.f.empty() && m_panel.f.front().cabeza; // la canción va donde el título
    const float tit = fin.y + 46, top = cab ? fin.y + 18 : fin.y + 76, bot = fin.y + fin.h; // título, primer renglón y piso
    // Un solo cristal: es la cápsula, que se ensancha un poco antes de bajar hasta ser el panel, y al cerrar vuelve a serlo.
    const float an = m_panel.tirado ? ev : m_panel.b.v, f0 = lim(ev), sale = std::max(0.f, ev - 1);
    R r;
    if (m_panel.tirado) { // con el dedo no se encoge: se va hacia su lado, y la cápsula regresa a su lugar
        const float q = lim((.5f - ev) / .5f);
        r = {mez(m_panel.izq ? -420.f : W + 20.f, fin.x, f0), fin.y, fin.w, fin.h};
        if (q > .01f) m_panel.izq ? void(capsulaUsuario(l, q, 0, true)) : capsulaEstado(l, q, 0, true);
        vidrio(l, r, 36, .5f, 0, 1);
    } else {
        const float k = lim(an), baja = std::min({0.f, ev, an});
        r = {mez(de.x, fin.x, k), mez(de.y, fin.y, f0), mez(de.w, fin.w, k), mez(de.h, fin.h, f0)};
        const float gx = sale * 160 + baja * 200, gy = sale * 300 + baja * 130; // el rebote se reparte a los dos lados
        r = {r.x - gx / 2, r.y - gy / 2, r.w + gx, r.h + gy};
        vidrio(l, r, std::min(r.h / 2, mez(24, 36, lim(f0 * 3))), .36f, 0, 1, 0, 0, k);
        const float t = lim(1 - an * 3.2f);
        if (t > .01f && m_panel.izq) capsulaUsuario(l, t, 0, true, false);
        else if (t > .01f && gr) burbuja(l, m_rG, 1, t); // la burbuja se vuelve Ajustes
        else if (t > .01f) capsulaEstado(l, t, 0, true, false, 1 - m_bat.v);
    }
    if (m_panel.abierto) zona(fin, nullptr);
    const float bat = m_panel.izq ? 0 : lim(m_bat.v);
    auto laBateria = [&] { // la de la cápsula: no se desvanece, se muda a la esquina y regresa al cerrar
        if (bat < .01f) return;
        const Estado es = con.estado();
        const float bw = l.ancho(es.bateria, F18), der = m_panel.tirado ? r.x + r.w - 34 : mez(W - 76, fin.x + fin.w - 34, an), y = m_panel.tirado ? 74 : mez(56, 74, an);
        l.texto(es.bateria, der - 45 - bw, y, F18, letra(bat));
        bateria(l, der - 31, y, es, letra(bat));
    };
    // El título va montado en el cristal; lo demás ya está en su lugar y aparece uno tras otro, como en la información de un juego
    const float e = m_panel.tirado ? 1 : lim((an - .45f) / .4f), dx = r.x - fin.x, dy = r.y - fin.y - (1 - f0) * 18; // (el título baja desde el renglón de la cápsula)
    const float lx = m_panel.tirado ? dx : 0, ly = m_panel.tirado ? dy : 0; // con el dedo sí va montado
    auto lleva = [&](R q) { return R{q.x + lx, q.y + ly, q.w, q.h}; };
    if (e < .005f) { laBateria(); l.capa(0); return; }
    const bool corta = r.w < fin.w - 1 || r.h < fin.h - 1 || !m_panel.g.quieto(.0008f); // creciendo: lo de adentro no se sale del cristal
    if (corta) l.recorte(&r);
    auto llega = [&](size_t k) { return suave((m_casP - .04f * std::min<size_t>(k, 14)) / .24f); };
    if (!cab) l.texto(recorta(l, m_panel.titulo, F24, cw - 22 - 100 * bat), x + 34 + dx, tit + dy, F24, letra(e));
    float y = top, foco0 = 0, foco1 = 0;
    constexpr float kFija = 56;
    float altoFijo = 0; // las fijas, abajo
    for (const Fila& f : m_panel.f) if (f.fija) altoFijo += kFija + (f.separa ? 20 : 0);
    float yf = bot - 16 - altoFijo;
    bool focoFijo = false;
    const float alto = bot - 20 - y - altoFijo;
    float techo = top; // arriba de aquí, lo fijo arriba: lo que se recorre empieza abajo
    std::vector<R> rs;
    int botones = 0;
    int grupos = 0, separan = 0;
    int parrafos = 0;
    for (const Fila& f : m_panel.f) { botones += f.icono != nullptr; grupos += f.grupo; separan += f.separa; parrafos += f.parrafo; }
    std::vector<int> ini, cnt;
    renglones(m_panel.f, ini, cnt);
    auto anchoBoton = [&](size_t i) { return (cw - 10.f * static_cast<float>(cnt[i] - 1)) / static_cast<float>(cnt[i]); }; // cuatro: cuadrados; menos: más anchos
    float altoBotones = 0;
    for (size_t i = 0; i < m_panel.f.size(); ++i)
        if (ini[i] == static_cast<int>(i)) altoBotones += std::min(anchoBoton(i), 80.5f) + 10 + (i == 0 || !m_panel.f[i - 1].icono ? 6 : 0);
    const float titulos = grupos * 36.f + separan * 20.f;
    const float simple = std::clamp((alto - altoBotones - titulos) / std::max<size_t>(1, m_panel.f.size() - botones - grupos - parrafos) - .5f, grupos ? 45.f : 51.f, parrafos ? 51.f : 57.f); // que quepan sin recorrer (con párrafos se recorre igual)
    for (size_t i = 0; i < m_panel.f.size(); ++i) {
        const Fila& f = m_panel.f[i];
        if (f.fija) {
            if (f.separa) yf += 20;
            rs.push_back({x + 24, yf, cw, kFija});
            if (static_cast<int>(i) == m_panel.i) focoFijo = true;
            yf += kFija;
            continue;
        }
        if (f.arriba && static_cast<int>(i) == m_panel.i) focoFijo = true;
        if (f.separa) y += 20;
        if (f.icono) {
            const bool primero = ini[i] == static_cast<int>(i), ultimo = static_cast<int>(i) + 1 - ini[i] == cnt[i];
            const float bw = anchoBoton(i), bh = std::min(bw, 80.5f);
            if (primero && (i == 0 || !m_panel.f[i - 1].icono)) y += 6;
            rs.push_back({primero ? x + 24 : rs.back().x + rs.back().w + 10, y, bw, bh});
            if (static_cast<int>(i) == m_panel.i) { foco0 = y; foco1 = y + bh; }
            if (ultimo) y += bh + 10;
            if (f.arriba) techo = y;
            continue;
        }
        const float h = f.parrafo ? 12 + 26.f * static_cast<float>(renglones(l, f.nombre, F18, cw - 36, 40).size()) : f.cabeza ? 112 : f.grupo ? 36 : f.pinta ? 88 : f.ancha ? 66 : f.foto || f.redonda ? 76 : !f.sub.empty() ? 70 : simple;
        rs.push_back({x + 24, y, cw, h});
        if (static_cast<int>(i) == m_panel.i) { foco0 = y; foco1 = y + h; }
        y += h + ((f.foto || f.redonda) && !f.ancha ? 6 : 0) + (f.grupo && &f != &m_panel.f.back() && (&f + 1)->ancha ? 8 : 0);
        if (f.arriba) techo = y;
    }
    m_panel.tope = std::max(0.f, y - top - alto);
    if (m_panel.libre) m_panel.desp = std::clamp(m_panel.desp, 0.f, m_panel.tope);
    else if (!focoFijo) {
        if (foco1 - m_panel.desp > top + alto) m_panel.desp = foco1 - top - alto;
        if (foco0 - m_panel.desp < techo) m_panel.desp = foco0 - techo;
        if (std::none_of(m_panel.f.begin(), m_panel.f.begin() + std::min<std::ptrdiff_t>(m_panel.i, static_cast<std::ptrdiff_t>(m_panel.f.size())), [](const Fila& f) { return f.clase != Fila::Dato; })
            && foco1 <= top + alto) m_panel.desp = 0; // lo primero que se elige: que se vea también lo que lleva arriba
    }
    const float piso = std::min(bot, r.y + r.h) - 12 - altoFijo;
    auto visto = [&](const R& q, bool fija = false) { // en las orillas se desvanece
        if (fija) return e;
        if (techo > top && techo + ly - q.y > 0) return e * (1 - lim((techo + ly - q.y) / 10)); // debajo de lo fijo arriba: se va enseguida, sin asomarse
        const float sale = std::max({0.f, techo - 6 + ly - q.y, q.y + q.h - piso});
        return e * (1 - lim(sale / (q.h * .4f)));
    };
    std::vector<R> ls; // grande: las secciones
    if (gr) {
        float yl = top + 10; // un poco abajo, que el título respire
        constexpr float kFila = 44; // todas a la misma distancia, sin hueco entre grupos
        for (const Fila& f : m_lado.f) { const float h = f.grupo ? 0 : kFila; ls.push_back({fin.x + 24, yl, kLado - 48, h}); yl += h; }
    }
    if (gr && m_panel.enLado && m_lado.i >= 0 && m_lado.i < static_cast<int>(ls.size())) {
        R q = lleva(ls[static_cast<size_t>(m_lado.i)]);
        m_rFoco = q;
        const float g = 5.5f;
        R z = foco(m_panel.fo, {q.x - g, q.y - g, q.w + 2 * g, q.h + 2 * g});
        if (e > .02f) dibujaFoco(l, z, 22 + g, e);
    } else if (m_panel.i < static_cast<int>(rs.size()) && m_panel.f[static_cast<size_t>(m_panel.i)].clase != Fila::Dato) {
        const Fila& f = m_panel.f[static_cast<size_t>(m_panel.i)];
        R q = rs[static_cast<size_t>(m_panel.i)];
        const float g = f.icono ? 4.5f : f.activa ? 5.5f : 0, dp = f.fija || f.arriba ? 0 : m_panel.desp;
        q.y -= dp;
        const float en = llega(static_cast<size_t>(m_panel.i)), v = visto(lleva(q), f.fija || f.arriba) * en;
        m_rFoco = q;
        R z = foco(m_panel.fo, {q.x - g, q.y + dp - g, q.w + 2 * g, q.h + 2 * g}); // sin contar lo recorrido
        z.y -= dp;
        z = lleva(z);
        z.y += (1 - en) * 16;
        if (v > .02f) dibujaFoco(l, z, 22 + g, v);
    } else m_panel.fo.hay = false;
    const bool hayArriba = techo > top;
    R lista{r.x, techo + ly - 4, r.w, std::max(0.f, r.y + r.h - (techo + ly - 4))}; // lo que se recorre no pasa arriba de lo fijo
    if (corta) { const float y1 = std::min(lista.y + lista.h, r.y + r.h); lista.y = std::max(lista.y, r.y); lista.h = std::max(0.f, y1 - lista.y); }
    for (size_t i = 0; i < rs.size(); ++i) {
        R q = rs[i];
        const bool fija = m_panel.f[i].fija || m_panel.f[i].arriba;
        if (!fija) q.y -= m_panel.desp;
        const bool recorta = hayArriba && !fija;
        struct Suelta { Lienzo& l; bool si; ~Suelta() { if (si) l.recorte(nullptr); } } suelta{l, false};
        const float en = llega(i);
        q = lleva(q);
        const float v = visto(q, fija) * en;
        q.y += (1 - en) * 16;
        if (v < .02f) continue;
        if (recorta) { l.recorte(&lista); suelta.si = true; }
        if (m_panel.f[i].separa && q.y > 130) l.caja({q.x + 10, q.y - 11, q.w - 20, 1}, letra(.2f * v), 0);
        if (m_panel.f[i].icono) dibujaBoton(l, m_panel, static_cast<int>(i), q, v);
        else dibujaFila(l, m_panel, static_cast<int>(i), q, v);
    }
    if (gr) {
        l.texto("Ajustes", fin.x + 34 + dx, tit + dy, F30, letra(e));
        l.caja({x + 4, fin.y + 24, 1, fin.h - 48}, letra(.16f * e), 0);
        for (size_t k = 0; k < ls.size(); ++k)
            if (!m_lado.f[k].grupo) dibujaFila(l, m_lado, static_cast<int>(k), lleva(ls[k]), e);
    }
    if (corta) l.recorte(nullptr);
    laBateria();
    l.capa(0);
}

void Ui::dibujaMenu(Lienzo& l) {
    const float ev = m_menu.e.v, bv = m_menu.b.v;
    if (ev < .004f && bv < .004f) { m_copiaM = -1; return; }
    const auto t = renglones(l, m_menu.titulo, F24, 396, 7);
    const float h = 28 + t.size() * 31.f + 16 + m_menu.f.size() * 58.f + 22, w = 460;
    const R r{(W - w) / 2, (H - h) / 2, w, h}, &de = m_menu.de; // nace de lo que la abrió
    l.caja({0, 0, W, H}, {0, 0, 0, .35f * lim(ev)}, 0);
    l.capa(2);
    if (m_copiaM < 0 || !escenaQuieta() || !m_menu.e.quieto(.004f) || !m_panel.e.quieto(.004f) || !m_panel.fo.y.quieto() || m_reloj - m_copiaM > .5f) { l.capturar(); m_copiaM = m_reloj; }
    if (m_menu.abierto) zona({0, 0, W, H}, [this] { m_menu.abierto = false; m_menu.e.t = 0; con.sonido("hide_modal"); });
    const float vw = std::max(40.f, mez(de.w, w, ev)), vh = std::max(40.f, mez(de.h, h, bv));
    const float cx = mez(de.x + de.w / 2, W / 2, ev), cy = mez(de.y + de.h / 2, H / 2, bv);
    const R ya{cx - vw / 2, cy - vh / 2, vw, vh};
    vidrio(l, ya, mez(std::min(de.h, 48.f) / 2, 36, lim(bv)), .5f, .02f, lim(ev * 6));
    if (m_menu.abierto) zona(r, nullptr);
    l.capa(0);
    if (m_casM <= 0) return;
    const bool corta = vw < w - 1 || vh < h - 1;
    if (corta) l.recorte(&ya);
    // Va montado en la tarjeta y aparece uno tras otro, como en los paneles
    auto llega = [&](size_t k) { return suave((m_casM - .05f * std::min<size_t>(k, 6)) / .22f); };
    const float dx = cx - W / 2, dy = cy - H / 2;
    float y = r.y + 28;
    for (const auto& s : t) { l.texto(s, r.x + 32 + dx, y + 15 + dy + (1 - llega(0)) * 12, F24, letra(llega(0))); y += 31; }
    y += 16;
    if (!m_menu.f.empty()) {
        const float g = m_menu.f[static_cast<size_t>(m_menu.i)].activa ? 5.5f : 0;
        const float en = llega(static_cast<size_t>(m_menu.i) + 1);
        R z = foco(m_menu.fo, {r.x + 22 - g, y + m_menu.i * 58.f - g, w - 44 + 2 * g, 58 + 2 * g});
        z.x += dx;
        z.y += dy + (1 - en) * 12;
        if (en > .02f) dibujaFoco(l, z, 22 + g, en);
    }
    for (size_t i = 0; i < m_menu.f.size(); ++i, y += 58)
        if (const float en = llega(i + 1); en > .02f) dibujaFila(l, m_menu, static_cast<int>(i), {r.x + 22 + dx, y + dy + (1 - en) * 12, w - 44, 58}, en);
    if (corta) l.recorte(nullptr);
}

void Ui::entibiar(Lienzo& l) { // los textos de los dos paneles se preparan antes de abrirlos: hacerlo a media animación la atora
    if (panelVisible() || m_bloq || m_menu.abierto || !escenaQuieta() || (m_tibias >= 12 && m_reloj - m_tibio < .5f)) return;
    m_tibio = m_reloj;
    ++m_tibias;
    auto uno = [&](const std::string& s, Fuente f) { if (!s.empty()) l.texto(s, -3000, 0, f, {1, 1, 1, .01f}); };
    uno("Panel rápido", F24);
    uno("Usuarios", F24);
    for (const auto& v : {con.panelRapido(), con.panelUsuarios()})
        for (const Fila& f : v) {
            uno(f.nombre, F20m);
            uno(f.sub, F16);
            if (f.dice && !f.pinta) uno(f.dice(), F18);
            if (f.icono) l.icono(f.icono, -3000, 0, 8, {1, 1, 1, 0}); // se lee de la tarjeta ahora, no al abrir el panel
        }
}

void Ui::dibujar(Lienzo& l) {
    m_zonas.clear();
    m_barras.clear();
    const Elem* e = actual();
    const Elem* ab = m_bloqE.v > .005f && vista == Bloqueo::Juego ? elemAbierto() : nullptr; // bloqueada: la imagen del juego abierto
    const Tex nuevo = vista == Bloqueo::Foto && (m_bloq || m_bloqE.v > .6f) ? con.foto() : ab && con.paisaje(*ab) ? con.paisaje(*ab)
                    : fotoInicio ? con.foto() : e ? con.paisaje(*e) : nullptr;
    if (nuevo && nuevo != m_fb) {
        m_fa = m_fb ? m_fb : nuevo;
        m_fb = nuevo;
        m_fm = quietud || m_bloqE.v > .998f ? 1 : 0;
    }
    const float mez_ = m_fm * m_fm * (3 - 2 * m_fm);
    l.fondo(m_fa, m_fb, mez_, m_par.v, .30f);
    if (m_ca != m_fa || m_cb != m_fb || m_cm != mez_ || std::fabs(m_cp - m_par.v) > .00005f || !m_claro.quieto(.004f) || !m_fb) {
        l.capturar();
        m_ca = m_fa; m_cb = m_fb; m_cm = mez_; m_cp = m_par.v;
    }
    if (m_bloqE.v > .998f && vista != Bloqueo::Inicio) return dibujaBloqueo(l); // solo el bloqueo
    const bool abriendo = m_lanza > 0 || m_vuelve > 0;
    int cual = -1; // la que se abre va encima de todo
    if (abriendo)
        for (size_t i = 0; i < m_t.size(); ++i)
            if (lista()[i].id == m_lanzaE.id) cual = static_cast<int>(i);
    const int s = sel();
    for (int i = 0; i < static_cast<int>(m_t.size()); ++i)
        if (i != s && i != cual) dibujaTarjeta(l, i);
    if (s < static_cast<int>(m_t.size())) { if (s != cual) dibujaTarjeta(l, s); }
    else {
        const char* v = m_p == 0 ? "No hay juegos instalados" : ocultos ? "Todo está oculto. Presiona − para verlo" : "No hay apps en la carpeta switch de la tarjeta SD";
        l.texto(v, (W - l.ancho(v, F24)) / 2, 342, F24, kBlanco);
    }
    if (m_bloqE.v > .005f) { // tras el bloqueo, solo el fondo y las tarjetas; esto llega al irse sus cápsulas
        Tenue t(l, controles());
        dibujaArriba(t);
        dibujaAbajo(t);
    } else {
        dibujaArriba(l);
        dibujaAbajo(l);
    }
    entibiar(l);
    const bool atras = !m_bloq && panelVisible(); // recién desbloqueada con un panel ya abierto: lo que queda del bloqueo va detrás
    if (atras) dibujaBloqueo(l);
    dibujaPanel(l);
    dibujaTeclado(l);
    dibujaMenu(l);
    if (m_avisoE.v > .01f) {
        const float q = m_avisoE.v, a = lim((q - .45f) / .5f); // el cristal se forma y luego aparece el texto
        const std::string t = recorta(l, m_aviso, F20m, 900);
        const float w = l.ancho(t, F20m) + 52, x = m_det ? 56 : (W - w) / 2, y = (m_det ? 640.f : 566.f) + (1 - q) * 22, vw = w * mez(.5f, 1, q), vh = 52 * mez(.72f, 1, q);
        const C c = letra(a);
        vidrio(l, {x + (w - vw) / 2, y + 26 - vh / 2, vw, vh}, vh / 2, .74f, 0, lim(q * 2.2f));
        l.texto(t, x + 26, y + 26, F20m, c);
    }
    if (abriendo) {
        if (cual >= 0) dibujaTarjeta(l, cual, std::max(.0001f, abrir()));
        else { // su tarjeta no está en esta página
            const float q = abrir();
            const R r = mez(R{490, 210, 300, 300}, R{0, 0, W, H}, q);
            const float al = lim(q * 6), rad = 40 * (1 - q);
            if (const Tex p = con.paisaje(m_lanzaE)) l.imagen(p, r, rad, al);
            else l.caja(r, {.05f, .06f, .1f, al}, rad);
            l.caja(r, {0, 0, 0, negro(q)}, rad);
        }
        if (m_lanza >= .9f) l.caja({0, 0, W, H}, {0, 0, 0, 1}, 0); // ya llena la pantalla
    }
    if (!atras) dibujaBloqueo(l);
    if (brilloSim < 100) l.caja({0, 0, W, H}, {0, 0, 0, (100 - brilloSim) / 100.f * .65f}, 0);
}

} // namespace noua

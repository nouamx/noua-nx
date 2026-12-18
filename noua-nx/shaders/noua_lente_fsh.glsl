// noua nx: una gota de cristal transparente. En medio aumenta lo que tiene debajo; en la orilla lo dobla hacia adentro
// y separa los colores.
// tex: un pedazo de la pantalla (region) tal como se ve, sin desenfocar.
#version 460

layout (location = 0) in vec2 fragUV;    // el punto de la pantalla, en píxeles lógicos
layout (location = 1) in vec4 fragColor;
layout (binding = 0) uniform sampler2D tex;

layout (std140, binding = 1) uniform FsUniforms {
    int useTexture;
    float alfa;
    float zoom;
    float dobla;    // 0..1: cuánto deforma la orilla
    vec4 rect;      // x, y, ancho, alto
    vec4 region;    // lo que cubre tex
    vec4 forma;     // radio
};

layout (location = 0) out vec4 outColor;

float sd(vec2 p) {
    vec2 q = abs(p) - rect.zw * 0.5 + forma.x;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - forma.x;
}
vec3 ver(vec2 p) { return texture(tex, clamp((p - region.xy) / region.zw, vec2(0.002), vec2(0.998))).rgb; }

void main() {
    vec2 centro = rect.xy + rect.zw * 0.5, p = fragUV - centro;
    float d = sd(p);
    float a = 1.0 - smoothstep(-0.7, 0.7, d);
    float sombra = 0.30 * dobla * exp(-max(sd(p - vec2(0.0, 5.0)), 0.0) / 7.0) * (1.0 - a);
    if (a + sombra < 0.004) discard;
    vec2 n = normalize(vec2(sd(p + vec2(0.5, 0.0)) - sd(p - vec2(0.5, 0.0)),
                            sd(p + vec2(0.0, 0.5)) - sd(p - vec2(0.0, 0.5))) + vec2(1e-5));
    float bisel = min(17.0, 0.30 * min(rect.z, rect.w));
    float u = 1.0 - clamp(-d / bisel, 0.0, 1.0);
    float e = u * u * (1.6 - 0.6 * u);
    vec2 base = centro + p / zoom, k = -n * vec2(30.0, 13.0) * e * dobla; // a lo alto menos: si no, se asoma el texto al revés
    vec3 c;
    if (u > 0.0) { // los colores se separan al doblarse
        c = vec3(0.0);
        c.r = 0.5 * (ver(base + k * 1.22).r + ver(base + k * 1.12).r);
        c.g = 0.5 * (ver(base + k * 1.04).g + ver(base + k * 0.96).g);
        c.b = 0.5 * (ver(base + k * 0.86).b + ver(base + k * 0.76).b);
    } else c = ver(base);
    c = c * (1.0 + 0.10 * dobla) + 0.035 * dobla;
    // la luz del canto
    float li = dot(n, normalize(vec2(-0.45, -0.89)));
    float filo = smoothstep(1.9, 0.5, -d);
    c += dobla * (filo * (0.16 + 0.62 * pow(abs(li), 2.4)) + 0.10 * u * u * abs(li));
    c += dobla * 0.07 * smoothstep(0.35, 0.6, u) * smoothstep(0.85, 0.6, u) * max(abs(li) - 0.5, 0.0) * 2.0;
    float total = a + sombra * (1.0 - a);
    outColor = vec4(clamp(c, 0.0, 1.0) * a / max(total, 0.001), total * alfa) * fragColor;
}

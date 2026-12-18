// noua nx: cristal esmerilado con refracción en el borde, brillo y sombra.
// tex: lo de atrás, ya desenfocado; nitida: lo mismo sin desenfocar (para la lente del borde).
#version 460

layout (location = 0) in vec2 fragUV;    // el punto de la pantalla, en píxeles lógicos
layout (location = 1) in vec4 fragColor;
layout (binding = 0) uniform sampler2D tex;
layout (binding = 1) uniform sampler2D nitida;

layout (std140, binding = 1) uniform FsUniforms {
    int useTexture;
    float alfa;
    float luz;
    float blanco;
    vec4 rect;      // x, y, ancho, alto
    vec4 forma;     // radio, tinte, transparencia (0..1), liso (0..1: sin nada detrás, solo el color del tema)
    vec4 tono;      // el color del tema y cuánto pinta el cristal
    vec4 tono2;     // el que lo acompaña: el borde y una esquina
};

layout (location = 0) out vec4 outColor;

float sd(vec2 p) {
    vec2 q = abs(p) - rect.zw * 0.5 + forma.x;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - forma.x;
}
vec2 uv(vec2 p) { return clamp(p / vec2(1280.0, 720.0), vec2(0.001), vec2(0.999)); }

void main() {
    vec2 p = fragUV - rect.xy - rect.zw * 0.5;
    float d = sd(p);
    float a = 1.0 - smoothstep(-0.7, 0.7, d);
    float sombra = 0.30 * exp(-max(sd(p - vec2(0.0, 8.0)), 0.0) / 13.0) * (1.0 - a);
    if (a + sombra < 0.004) discard;

    vec2 n = vec2(sd(p + vec2(0.5, 0.0)) - sd(p - vec2(0.5, 0.0)),
                  sd(p + vec2(0.0, 0.5)) - sd(p - vec2(0.0, 0.5))) + vec2(1e-5);
    n = normalize(n);
    float w = min(30.0, 0.42 * min(rect.z, rect.w));
    float e = 1.0 - smoothstep(0.0, w, -d);
    e *= e;
    vec2 k = -n * e * 46.0;
    vec3 c = texture(tex, uv(fragUV + k)).rgb;
    vec3 lente = vec3(texture(nitida, uv(fragUV + k * 1.25)).r,
                      texture(nitida, uv(fragUV + k * 1.10)).g,
                      texture(nitida, uv(fragUV + k * 0.95)).b);
    c = mix(c, texture(nitida, uv(fragUV + k)).rgb, forma.z * (1.0 - blanco)); // transparente: se ve lo de atrás, sin esmerilar
    c = mix(c, lente, e * 0.7);
    float L = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(L), c, mix(1.35, 1.08, forma.z * (1.0 - blanco)));
    c = mix(c, mix(vec3(0.035, 0.05, 0.085), mix(tono.rgb, tono2.rgb, 0.6 * smoothstep(-0.25, 0.6, p.x / rect.z + p.y / rect.w * 0.35)), tono.a), forma.y * (1.0 - blanco));
    if (forma.w > 0.0) { // dos luces suaves y un grano muy fino
        vec2 s = fragUV / vec2(1280.0, 720.0);
        vec2 l1 = (s - vec2(0.16, 0.02)) * vec2(1.5, 1.0), l2 = (s - vec2(0.92, 1.02)) * vec2(1.5, 1.0);
        float g2 = exp(-dot(l2, l2) * 1.7), lz = 0.62 * exp(-dot(l1, l1) * 2.0) + 0.42 * g2;
        float grano = fract(sin(dot(floor(fragUV), vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
        c = mix(c, mix(tono.rgb, tono2.rgb, min(1.0, 1.15 * g2)) * (0.62 + 0.85 * lz) + vec3(0.05 * lz + grano * 0.016), forma.w);
    }
    c = mix(c, vec3(0.90, 0.915, 0.94), blanco * 0.78);
    c += vec3(luz);
    float li = dot(n, normalize(vec2(-0.6, -0.8)));
    float canto = 1.0 - smoothstep(0.6, 2.2, -d);
    vec3 brillo = mix(vec3(1.0), tono2.rgb / max(max(tono2.r, max(tono2.g, tono2.b)), 0.01), tono.a * 0.5 * (1.0 - blanco));
    c += brillo * (canto * (0.16 + 0.6 * pow(abs(li), 3.0)) + e * 0.10 * max(li, 0.0));

    float total = a + sombra * (1.0 - a);
    outColor = vec4(clamp(c, 0.0, 1.0) * a / max(total, 0.001), total * alfa) * fragColor;
}

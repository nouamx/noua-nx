#!/usr/bin/env python3
"""Crea los sonidos de noua nx, calculados desde cero: no usa ninguna grabación.
uso: sonidos.py <carpeta> [vidrio|seco]
Son golpes suaves de vidrio en re mayor pentatónica; abrir sube y cerrar baja."""
import array, math, os, sys, wave

HZ = 44100
N = {n: 440 * 2 ** (k / 12) for n, k in dict(D5=-7, A5=12 - 12, B5=2, D6=5, E6=7, Fs6=9, A6=12, B6=14, D7=17).items()}

def lienzo(s): return [0.0] * int(s * HZ)

def vidrio(x, en, f, vol, cae, brillo=1.0):
    """Una nota: la fundamental dura y los armónicos del vidrio se apagan enseguida."""
    i0 = int(en * HZ)
    for r, a, c in ((1, 1, 1), (1.003, .35, .9), (2.0, .16 * brillo, .5), (2.756, .20 * brillo, .28), (5.404, .07 * brillo, .12)):
        if f * r > 15000: continue
        w = 2 * math.pi * f * r / HZ
        for i in range(min(len(x) - i0, int(cae * c * 7 * HZ))):
            t = i / HZ
            x[i0 + i] += vol * a * math.sin(w * i) * min(1, t / .0025) * math.exp(-t / (cae * c))

def sala(x, mezcla, corre=0):
    """Un eco corto de cuarto pequeño."""
    s = [0.0] * len(x)
    for d, g in ((1117, .62), (1277, .60), (1423, .58), (1559, .55)):
        d += corre; b = [0.0] * d; lp = 0.0
        for i, v in enumerate(x):
            y = b[i % d]; lp += .45 * (y - lp); b[i % d] = v + g * lp; s[i] += y * .25
    for d in (241 + corre, 83 + corre):
        b = [0.0] * d
        for i, v in enumerate(s):
            y = b[i % d]; w = v + .6 * y; b[i % d] = w; s[i] = y - .6 * w
    return [a + mezcla * e for a, e in zip(x, s)]

def guarda(ruta, canales, pico):
    m = max(max(map(abs, c)) for c in canales); n = len(canales[0]); fin = int(.03 * HZ) if n > .15 * HZ else int(.012 * HZ)
    d = array.array('h')
    for i in range(n):
        for c in canales: d.append(round(c[i] / m * pico * 32767 * min(1, (n - 1 - i) / fin)))
    if sys.byteorder == 'big': d.byteswap()
    with wave.open(ruta, 'wb') as w: w.setnchannels(len(canales)); w.setsampwidth(2); w.setframerate(HZ); w.writeframes(d.tobytes())

def crear(a):
    os.makedirs(a, exist_ok=True); g = lambda n, c, p: guarda(os.path.join(a, n + '.wav'), c, p)
    x = lienzo(.09); vidrio(x, 0, N['D6'], 1, .014, .8); g('navigation', [x], .36)
    x = lienzo(.26); vidrio(x, 0, N['A5'], .6, .03, .6); vidrio(x, .045, N['E6'], .7, .035, .6); g('tab_transition', [sala(x, .25)], .44)
    x = lienzo(.42); vidrio(x, 0, N['D6'], 1, .06); vidrio(x, .012, N['A6'], .45, .05); g('activation', [sala(x, .35)], .42)
    x = lienzo(.80); vidrio(x, 0, N['A5'], .8, .07); vidrio(x, .085, N['E6'], 1, .13); vidrio(x, .085, N['A6'], .25, .09, .5); g('confirm', [sala(x, .45)], .46)
    x = lienzo(.14); vidrio(x, 0, N['B5'], .7, .016, .7); vidrio(x, .045, N['E6'], 1, .02, .7); g('toggle_on', [x], .48)
    x = lienzo(.14); vidrio(x, 0, N['E6'], .7, .016, .5); vidrio(x, .045, N['B5'], 1, .02, .4); g('toggle_off', [x], .46)
    def panel(notas, dura, cae, suave):
        x = lienzo(dura)
        for k, n in enumerate(notas): vidrio(x, k * .042, N[n], (.6, .7, .9)[k] * suave, cae, .7)
        return [sala(x, .5), sala(x, .5, 23)]
    g('show_modal', panel(('D5', 'A5', 'E6'), .70, .08, 1), .54)
    g('hide_modal', panel(('E6', 'A5', 'D5'), .48, .05, .9), .48)
    i, d = lienzo(1.5), lienzo(1.5) # la firma de noua nx: cuatro notas que se abren a los lados
    for k, (n, izq) in enumerate((('D5', .8), ('A5', .35), ('E6', .7), ('Fs6', .5))):
        t = k * .095; cae = .10 + .05 * k
        vidrio(i, t, N[n], izq * (.8 + .08 * k), cae); vidrio(d, t, N[n], (1.15 - izq) * (.8 + .08 * k), cae)
    g('launch_game', [sala(i, .6), sala(d, .6, 23)], .80)

def golpe(x, en, f, vol, cae, baja=1.5):
    """Un toque seco: empieza agudo, cae enseguida a su tono y se apaga."""
    i0 = int(en * HZ); fase = 0.0
    for i in range(min(len(x) - i0, int(cae * 8 * HZ))):
        t = i / HZ; fase += 2 * math.pi * f * (1 + (baja - 1) * math.exp(-t / .004)) / HZ
        x[i0 + i] += vol * (math.sin(fase) + .22 * math.sin(2 * fase)) * min(1, t / .0008) * math.exp(-t / cae)

def crear_seco(a):
    os.makedirs(a, exist_ok=True)
    def g(n, dura, notas, p, eco=0):
        x = lienzo(dura)
        for q in notas: golpe(x, *q)
        guarda(os.path.join(a, n + '.wav'), [sala(x, eco)] if eco else [x], p)
    g('navigation', .06, [(0, 1480, 1, .007)], .42)
    g('tab_transition', .13, [(0, 990, .7, .010), (.038, 1480, 1, .012)], .46)
    g('activation', .16, [(0, 740, .8, .014), (.030, 1110, 1, .022)], .50)
    g('confirm', .34, [(0, 880, .8, .018), (.070, 1320, 1, .045)], .52, .15)
    g('show_modal', .26, [(0, 660, .7, .014), (.034, 880, .8, .014), (.068, 1320, 1, .026)], .50, .12)
    g('hide_modal', .24, [(0, 1320, .8, .014), (.034, 880, .8, .014), (.068, 660, 1, .022)], .46, .12)
    g('launch_game', .75, [(0, 587, .8, .03), (.080, 880, .8, .03), (.160, 1175, .9, .04), (.260, 1760, 1, .09)], .68, .25)
    g('toggle_on', .11, [(0, 1110, .7, .009), (.040, 1660, 1, .013)], .48)
    g('toggle_off', .11, [(0, 1660, .7, .009), (.040, 1110, 1, .013)], .46)

if __name__ == '__main__':
    if len(sys.argv) not in (2, 3) or sys.argv[2:] not in ([], ['vidrio'], ['seco']): sys.exit(__doc__)
    (crear_seco if sys.argv[2:] == ['seco'] else crear)(sys.argv[1])

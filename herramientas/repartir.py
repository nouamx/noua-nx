#!/usr/bin/env python3
"""Reparte nouaNX a la consola por la red de casa. Déjalo abierto mientras actualizas; Ctrl+C lo cierra.
uso: python3 repartir.py [noua-nx-X.Y.Z.zip]   (sin nada: el más nuevo de entrega/)"""
import glob, hashlib, hmac, http.server, json, os, re, socket, sys, threading, zipfile

PUERTO = 48211
AQUI = os.path.dirname(os.path.abspath(__file__))

def version(f):
    m = re.search(r'noua-nx-(\d+(?:\.\d+)*)\.zip$', f)
    return tuple(map(int, m[1].split('.'))) if m else ()

zips = sys.argv[1:2] or sorted((z for z in glob.glob(AQUI + '/../entrega/noua-nx-*.zip') if version(z)), key=version)
if not zips or not version(zips[-1]): sys.exit('No encontré ningún noua-nx-X.Y.Z.zip')
Z = zips[-1]
V = 'v' + '.'.join(map(str, version(Z)))
DATOS = open(Z, 'rb').read()
CLAVE = zipfile.ZipFile(Z).read('switch/noua-nx/clave-ota.txt').strip()
SHA = hashlib.sha256(DATOS).hexdigest()
def novedades(): # las de esta versión, del LEEME que va en el paquete
    try: t = zipfile.ZipFile(Z).read('switch/noua-nx/LEEME.txt').decode('utf-8', 'replace')
    except KeyError: return ''
    m = re.search(r'^NOVEDADES DE ' + re.escape(V[1:]) + r'\n(.*?)(?:\n\s*\n|\Z)', t, re.S | re.M)
    return m[1].strip() if m else ''
NOTAS = novedades()
try: NOTAS = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'publicar', 'notas.md'), encoding='utf-8').read() # lo que dirá GitHub: el resumen y, tras <!-- detalle -->, lo completo
except OSError: pass
FIRMA = hmac.new(CLAVE, f'{V}\n{len(DATOS)}\n{SHA}'.encode(), 'sha256').hexdigest()

class Pagina(http.server.BaseHTTPRequestHandler):
    timeout = 60
    def log_message(self, *a): pass
    def do_GET(self):
        if self.path == '/noua-nx.json':
            ip = self.connection.getsockname()[0]
            d = json.dumps({'tag_name': V, 'body': NOTAS, 'firma': FIRMA, 'assets': [{'name': f'noua-nx-{V[1:]}.zip', 'size': len(DATOS),
                'digest': 'sha256:' + SHA, 'browser_download_url': f'http://{ip}:{PUERTO}/noua-nx.zip'}]}).encode()
            print(f'La consola {self.client_address[0]} preguntó por la versión nueva', flush=True)
        elif self.path == '/noua-nx.zip': d = DATOS
        else: return self.send_error(404)
        m = re.fullmatch(r'bytes=(\d+)-', self.headers.get('Range', ''))
        n = int(m[1]) if m and int(m[1]) < len(d) else 0
        self.send_response(206 if n else 200)
        if n: self.send_header('Content-Range', f'bytes {n}-{len(d) - 1}/{len(d)}')
        self.send_header('Content-Length', str(len(d) - n))
        self.end_headers()
        try:
            self.wfile.write(d[n:])
            if d is DATOS: print(f'Se envió {V} a la consola', flush=True)
        except OSError: pass # la consola primero solo mira la dirección

def contesta():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(('', PUERTO))
    while True:
        m, de = s.recvfrom(64)
        if m == b'noua-nx?': s.sendto(b'noua-nx!', de)

class Servidor(http.server.ThreadingHTTPServer):
    daemon_threads = True
    def handle_error(self, *a): pass

if __name__ == '__main__':
    srv = Servidor(('', PUERTO), Pagina)
    threading.Thread(target=contesta, daemon=True).start()
    ip = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try: ip.connect(('192.168.0.1', 9)); mia = ip.getsockname()[0]
    except OSError: mia = '?'
    print(f'Repartiendo nouaNX {V} en {mia}. En la consola: Ajustes > Acerca de la consola > Actualizaciones > Buscar actualización', flush=True)
    try: srv.serve_forever()
    except KeyboardInterrupt: pass

#!/bin/bash
# vista/pruebas/ota.sh <carpeta de trabajo>
set -e
D="$(cd "$(dirname "$0")/../.." && pwd)"; T="$1"; rm -rf "$T/web" "$T/paq"; mkdir -p "$T/web" "$T/paq"; cd "$T"
python3 -I - "$T" <<'P'
import hmac,sys,os,zipfile,hashlib,json
T=sys.argv[1]; W=T+'/web/'
def z(n,fs):
    with zipfile.ZipFile(W+n,'w') as a:
        for i,(k,v) in enumerate(fs.items()): a.writestr(k,v,zipfile.ZIP_STORED if i%2 else zipfile.ZIP_DEFLATED)
S='atmosphere/contents/0100000000001000/exefs.nsp'; M='switch/noua-nx/bin/menu/main'
base={S:b'servicio nuevo',M:(b'0123456789abcdef'*18750),M+'.npdm':b'npdm','switch/noua-nx/nuevo.txt':b'hola','config/ajeno.txt':b'no','LEEME.txt':b'x','switch/noua-nx/../../mal.txt':b'mal'}
z('noua-nx.zip',base); z('noua-nx-inc.zip',{S:b'a'})
def j(n,f,sha=None,u=None,**k):
    d=open(W+f,'rb').read(); a={'name':f,'size':k.get('tam',len(d)),'browser_download_url':'http://127.0.0.1:8931/'+(u or f),'digest':'sha256:'+(sha or hashlib.sha256(d).hexdigest())}
    if k.get('sin'): a['digest']=None
    f_=hmac.new(b'k'*64,('v2.0.0\n%d\n%s'%(a['size'],(a['digest'] or '')[7:])).encode(),'sha256').hexdigest() if not k.get('otra') else 'f'*64
    json.dump({'firma':f_,'tag_name':'v2.0.0','assets':[{'name':'otro.txt'},a]},open(W+n,'w'))
j('bien.json','noua-nx.zip'); j('sinrango.json','noua-nx.zip',u='norango/noua-nx.zip'); j('salto.json','noua-nx.zip',u='redir/noua-nx.zip'); j('firma.json','noua-nx.zip',otra=1); j('huella.json','noua-nx.zip',sha='0'*64); j('sinhuella.json','noua-nx.zip',sin=1); j('incompleto.json','noua-nx-inc.zip'); j('corto.json','noua-nx.zip',tam=999999)
open(W+'basura.json','w').write('<html>')
P
cat > srv.py <<'P'
import http.server,os,re,sys
W=sys.argv[1]
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s,*a): pass
    def do_GET(s):
        if s.path.startswith('/redir/'): s.send_response(302); s.send_header('Location','/'+os.path.basename(s.path)); s.send_header('Content-Length','5'); s.end_headers(); s.wfile.write(b'salto'); return
        nr=s.path.startswith('/norango/'); f=W+'/'+os.path.basename(s.path)
        if not os.path.exists(f): s.send_error(404); return
        d=open(f,'rb').read(); r=s.headers.get('Range'); n=0
        if r and not nr: n=int(re.match(r'bytes=(\d+)',r)[1]); s.send_response(206); s.send_header('Content-Range',f'bytes {n}-{len(d)-1}/{len(d)}')
        else: s.send_response(200)
        s.send_header('Content-Length',str(len(d)-n)); s.end_headers(); s.wfile.write(d[n:])
http.server.ThreadingHTTPServer(('127.0.0.1',8931),H).serve_forever()
P
python3 -I srv.py "$T/web" & P=$!; trap "kill $P" EXIT; sleep 1
J="$(dirname "$(dirname "$(ls -d ${XMAKE_GLOBALDIR:-/nada}/.xmake/packages/n/nlohmann_json/*/*/include/nlohmann/json.hpp | head -1)")")"
clang++ -std=c++20 -g -fsanitize=address,undefined -Wall -I"$D/noua-nx/comun/include" -I"$J" "$D/vista/pruebas/ota.cpp" "$D/noua-nx/menu/src/Ota.cpp" -lcurl -lz -o ota
./ota "$T/tarjeta" http://127.0.0.1:8931/ "$T/web"

# A local stand-in for ws.audioscrobbler.com/2.0/ (tests/test_lastfm.cpp): checks every api_sig like Last.fm does and
# answers auth.getToken, auth.getSession (first "not authorized yet", then a session), updateNowPlaying and scrobble.
import hashlib, json, sys, urllib.parse
from http.server import BaseHTTPRequestHandler, HTTPServer
KEY, SECRET = sys.argv[2], sys.argv[3]
polls = 0
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_POST(self):
        global polls
        body = self.rfile.read(int(self.headers['Content-Length'])).decode()
        p = dict(urllib.parse.parse_qsl(body, keep_blank_values=True))
        sig = ''.join(k + p[k] for k in sorted(p) if k not in ('format', 'callback', 'api_sig')) + SECRET
        if p.get('api_sig') != hashlib.md5(sig.encode()).hexdigest() or p.get('api_key') != KEY or p.get('format') != 'json':
            out = {'error': 13, 'message': 'Invalid method signature supplied'}
        elif p['method'] == 'auth.getToken': out = {'token': 'tok123'}
        elif p['method'] == 'auth.getSession':
            polls += 1
            out = {'error': 14, 'message': 'Unauthorized Token'} if polls < 2 else {'session': {'name': 'tester', 'key': 'sk1', 'subscriber': 0}}
        elif p.get('sk') != 'sk1': out = {'error': 9, 'message': 'Invalid session key'}
        elif p['method'] == 'track.updateNowPlaying': out = {'nowplaying': {}}
        elif p['method'] == 'track.scrobble':
            n = sum(1 for k in p if k.startswith('artist['))
            out = {'scrobbles': {'@attr': {'accepted': n, 'ignored': 0}}}
        else: out = {'error': 3, 'message': 'Invalid Method'}
        print('mock:', p['method'], {k: v for k, v in p.items() if k not in ('api_key', 'api_sig', 'sk', 'format', 'method')}, '->', out, flush=True)
        b = json.dumps(out).encode(); self.send_response(200); self.send_header('Content-Type', 'application/json'); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
HTTPServer(('127.0.0.1', int(sys.argv[1])), H).serve_forever()

#!/usr/bin/env python3
"""Design canvas for the iFruit app: every page of layout.py side by side in a browser, with the radio's real songs
and covers, rebuilt a second after layout.py changes (the page reloads by itself).

  python3 tools/canvas.py                       # build once: build/canvas/index.html
  python3 tools/canvas.py --serve 8765          # build, serve on http://localhost:8765 and rebuild on every change
  python3 tools/canvas.py --radio 192.168.1.50  # take the songs, playlists and covers from this console's radio
  python3 tools/canvas.py --en                  # the English screens (default: Spanish)

The data is kept in build/canvas/data.json and the covers in build/canvas/img, so it works with the console off.
Without either it shows sample songs.

It draws with FruitBasket's own preview (FruitBasket/sdk/tools/render.py): the bytes the console gets, with each
page's values set the way app.c sets them. Colours and fonts are matched by eye, so it is close, not exact: check the
final design on the PS5 once."""
import argparse, hashlib, html, io, json, os, re, subprocess, sys, threading, time, urllib.parse, urllib.request
import http.server, functools
sys.dont_write_bytecode = True   # (it imports layout.py: no __pycache__ next to it)

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))          # phone/
sys.path.insert(0, os.path.join(HERE, 'FruitBasket/sdk/tools'))
sys.path.insert(0, os.path.join(HERE, 'FruitBasket/sdk/layout'))
import render as R                                                          # noqa: E402
from phonekit import ui                                                     # noqa: E402

OUT = os.path.join(HERE, 'build', 'canvas')
# in the game an element hidden by a Visible binding takes no room (seen on the PS5: Explore's tiles sit right under
# the header while the list is hidden); the SDK preview keeps its room
_takes_space = R.Layout.takes_space
def takes_space(self, e):
    if any(m == 'Visible' and p in self.values and not R.bool_of(c, self.values[p]) for m, p, c in e.bindings): return False
    return _takes_space(self, e)
R.Layout.takes_space = takes_space
# colours the SDK preview doesn't know yet (by eye, from the PS5)
R.STYLE_MAP.setdefault('COLOR_PHONE_OS_RED', dict(color='#f2162f', guess='by eye: the red of the progress bar on the PS5'))
IMG = os.path.join(OUT, 'img')
PAGE, PAGE2 = ui.PAGE(), ui.PAGE2()
INT = {i: ui.INT(i) for i in (0, 1, 2, 4, 5, 6)}
TEXT = {i: ui.TEXT(i) for i in range(10)}
LIB = dict(home=0, playlists=1, search=2, podcasts=3, history=4, stations=5)
TILES_KIND = {'home', 'playlists', 'podcasts', 'stations'}
QUEUE_ROWS, LIBRARY_ROWS, LIBRARY_TILES = 9, 7, 9        # (layout.py QUEUE_ROWS, LIST_ROWS, NGRID)

# ---- data: the radio's answers, cached ----------------------------------------------------------------------------
def get(base, path, timeout=30):
    with urllib.request.urlopen(base + path, timeout=timeout) as r: return r.read()

def stations():
    src = open(os.path.join(HERE, 'build', 'stations_gen.h'), encoding='utf-8').read()
    return [dict(id=i, title=t, artist=a) for i, t, a in re.findall(r'\{"([^"]+)", "([^"]+)", "([^"]+)"\}', src)]

def fetch(radio):
    base = 'http://%s:9201' % radio
    first = json.loads(get(base, '/api/phone?off=0&n=1', 8))
    cur = max(0, first['q'].get('cur', 0))
    phone = json.loads(get(base, '/api/phone?off=%d&n=%d' % (cur, QUEUE_ROWS), 8))
    data = dict(phone=phone, ip=radio, when=time.strftime('%Y-%m-%d %H:%M'))
    for key, path, field in (('home', '/api/account/home', 'playlists'), ('playlists', '/api/account/playlists', 'playlists'),
                             ('history', '/api/status', 'history'), ('search', '/api/search?q=reggae', 'songs'),
                             ('podcasts', '/api/podcasts?q=musica', 'podcasts')):
        try: data[key] = json.loads(get(base, path))[field] or []
        except Exception as e: print('radio %s: %s' % (path, e), file=sys.stderr); data[key] = []
    try:
        raw = get(base, '/api/phone/cover', 8)
        if len(raw) == 65536: save_rgba(raw, 'cover')
    except Exception as e: print('radio cover: %s' % e, file=sys.stderr)
    return data

SAMPLE = dict(phone=dict(title='Legalize It', artist='Peter Tosh', name='Reggae Esencial', state='Reproduciendo',
                         paused=False, stopped=False, track=True, shuffle=True, endless=True, notify=False, volume=100,
                         tpos=36, tlen=271, account=dict(signed_in=True),
                         q=dict(station=False, total=78, cur=0, off=0, rows=[dict(id='', title='Song %d' % (i + 1), artist='Artist')
                                                                             for i in range(QUEUE_ROWS)])),
              home=[dict(id='', title='Playlist %d' % (i + 1), subtitle='Artists') for i in range(10)])

def load_data(radio):
    path = os.path.join(OUT, 'data.json')
    if radio:
        try:
            data = fetch(radio); json.dump(data, open(path, 'w'), ensure_ascii=False, indent=1); return data
        except Exception as e: print('the radio at %s did not answer (%s): using the saved data' % (radio, e), file=sys.stderr)
    if os.path.exists(path): return json.load(open(path))
    return SAMPLE

# ---- pictures: covers (square, like the radio crops them) and the app's own glyphs ---------------------------------
def save_rgba(raw, name):
    from PIL import Image
    n = int((len(raw) // 4) ** 0.5)
    Image.frombytes('RGBA', (n, n), raw).save(os.path.join(IMG, name + '.png'))

def cover(row):
    """build/canvas/img/<hash>.png for a song (YouTube thumbnail, centre square) or a playlist cover URL; None: none."""
    vid, url = row.get('id') or '', row.get('thumb') or ''
    if re.fullmatch(r'[\w-]{11}', vid): src = 'https://i.ytimg.com/vi/%s/mqdefault.jpg' % vid
    elif url.startswith('https://'): src = url
    else: return None
    name = hashlib.sha1(src.encode()).hexdigest()[:16] + '.png'
    path = os.path.join(IMG, name)
    if not os.path.exists(path):
        try:
            from PIL import Image
            im = Image.open(io.BytesIO(urllib.request.urlopen(src, timeout=15).read())).convert('RGB')
            w, h = im.size; s = min(w, h)
            im.crop(((w - s) // 2, (h - s) // 2, (w + s) // 2, (h + s) // 2)).resize((256, 256)).save(path)
        except Exception as e:
            print('cover %s: %s' % (src, e), file=sys.stderr); return None
    return 'img/' + name

def app_pictures():
    """(texture -> (png, mask?), the row cover textures): the pictures layout.py gives the app. Its glyphs are white
    masks the element tints; the cover is a picture."""
    import importlib.util
    spec = importlib.util.spec_from_file_location('layout_canvas', os.path.join(HERE, 'layout.py'))
    mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
    for n, fn in mod.app.page_list(): mod.app.app_screen(n, fn)   # (the pages ask for their pictures as they are built)
    from PIL import Image
    out = {}
    for tex, src, corner, fit in mod.app.pictures:
        if isinstance(src, tuple): src = src[1]
        if src is None: continue
        im = src if hasattr(src, 'save') else Image.open(src)
        name = 'pic_%s.png' % tex
        im.convert('RGBA').save(os.path.join(IMG, name))
        out[tex] = ('img/' + name, tex != mod.ART)
    return out, list(mod.ROW_PICS)

QR_C = r'''#include <stdio.h>
#include "qrcodegen.h"
int main(int c, char **v) {
    uint8_t qr[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX];
    if (c < 2 || !qrcodegen_encodeText(v[1], tmp, qr, qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true)) return 1;
    int n = qrcodegen_getSize(qr);
    for (int y = 0; y < n; y++) { for (int x = 0; x < n; x++) putchar(qrcodegen_getModule(qr, x, y) ? '1' : '0'); putchar('\n'); }
    return 0;
}
'''
def qr_png(text):
    """img/qr.png: text's QR code as the radio makes it (vendor/qrcodegen), on a 128 x 128 picture like the phone's."""
    vendor = os.path.join(HERE, '..', 'vendor', 'qrcodegen')
    exe = os.path.join(OUT, 'qrgen')
    if not os.path.exists(exe):
        src = os.path.join(OUT, 'qrgen.c'); open(src, 'w').write(QR_C)
        subprocess.run(['cc', '-O2', '-I', vendor, '-o', exe, src, os.path.join(vendor, 'qrcodegen.c')], check=True)
    rows = subprocess.run([exe, text], capture_output=True, text=True, check=True).stdout.split()
    from PIL import Image
    n = len(rows) + 8; im = Image.new('L', (n, n), 255)
    for y, line in enumerate(rows):
        for x, ch in enumerate(line):
            if ch == '1': im.putpixel((x + 4, y + 4), 0)
    im.resize((128, 128), Image.NEAREST).save(os.path.join(IMG, 'qr.png'))
    return 'img/qr.png'

PLAY_SVG = ("data:image/svg+xml,%3Csvg xmlns=%27http://www.w3.org/2000/svg%27 viewBox=%270 0 100 100%27%3E"
            "%3Cpolygon points=%2726,14 26,86 86,50%27 fill=%27white%27/%3E%3C/svg%3E")   # the game's audio_play

# ---- the canvas: one phone per state ------------------------------------------------------------------------------
def scenarios(d, es):
    t = (lambda en, sp: sp if es else en)
    p = d['phone']; q = p.get('q', {})
    playing = p.get('track') and not p.get('paused') and not p.get('stopped')
    base_state = (1 if playing else 0) | (2 if p.get('shuffle') else 0) | (4 if p.get('endless') else 0) | \
                 (8 if p.get('notify') else 0) | (16 if p.get('track') else 0)
    def pos(cur, total):
        if total <= 0: return ' '
        if 0 <= cur < total: return t('%d of %d', '%d de %d') % (cur + 1, total)
        return t('%d in all', '%d en total') % total
    common = {0: p.get('title') or 'Miami YTRadio', 1: p.get('artist', ''), 3: p.get('name', ''), 4: p.get('state', ''),
              5: t('Pause', 'Pausar') if playing else t('Play', 'Reproducir'),
              2: '%d:%02d / %d:%02d' % (p.get('tpos', 0) // 60, p.get('tpos', 0) % 60, p.get('tlen', 0) // 60, p.get('tlen', 0) % 60)}
    ints = {0: p.get('tpos', 0) * 1000, 1: p.get('tlen', 0) * 1000, 4: 1 | (2 if d.get('addnext') else 0), 5: 200,
            6: p.get('volume', 100)}
    out = []
    out.append(dict(title=t('Now playing', 'Suena'), page=0, focus='BTN_TOGGLE_P0', state=base_state | (1 << 5),
                    texts={6: '%d %%' % p.get('volume', 100)}, rows=[], ints=ints))
    qrows = []
    for i, r in enumerate(q.get('rows', [])[:QUEUE_ROWS]):
        a = q.get('off', 0) + i
        sub = ('%s · %s' % (t('Now playing', 'Sonando'), r.get('artist', ''))) if a == q.get('cur') else r.get('artist', '')
        qrows.append((r.get('title', ''), sub, cover(r)))
    out.append(dict(title=t('Queue', 'Cola'), page=1, focus='LIST_Radio_R0_P1', state=base_state | (1 << 5), rows=qrows,
                    texts={6: pos(0, q.get('total', 0)),
                           7: t('Cross plays it · or pick one to move it', 'X lo pone · o elige uno para moverlo')}, ints=ints))
    titles = dict(home=t('Suggested for you', 'Sugerencias para ti'), playlists=t('Your playlists', 'Tus playlists'),
                  search=t('Search', 'Buscar'), podcasts='Podcasts', history=t('Played recently', 'Escuchado hace poco'),
                  stations=t('GTA stations', 'Emisoras de GTA'))
    lists = dict(d)
    lists['stations'] = stations()
    # the GTA stations: a line per game
    games = []
    for st in lists['stations']:
        if st['artist'] not in games: games.append(st['artist'])
    srows, shelves = [], {}
    for r, game in enumerate(games[:3]):
        mine = [st for st in lists['stations'] if st['artist'] == game]
        shelves[r] = '%s  ·  %s' % (game, t('%d stations', '%d emisoras') % len(mine))
        srows += [(st['title'], game, cover(dict(id=st['id']))) for st in mine[:3]]
    out.append(dict(title=t('Explore · GTA stations', 'Explorar · Emisoras de GTA'), page=2, focus='TILE_R0_P2',
                    state=base_state | ((LIB['stations'] + 1) << 5) | 256, rows=srows, shelves=shelves,
                    texts={6: ' ', 7: t('Plays now', 'Suena ya')}, ints=ints))
    for kind in ('home', 'playlists', 'podcasts', 'history', 'search'):
        items = lists.get(kind) or []
        if not items and kind not in ('home',): continue
        tiles = kind in TILES_KIND
        vis = LIBRARY_TILES if tiles else LIBRARY_ROWS
        rows = [(it.get('title', ''), it.get('artist') or it.get('subtitle', ''),
                 cover(dict(id=it.get('id') if kind in ('stations', 'history', 'search') else '', thumb=it.get('thumb'))))
                for it in items[:vis]]
        head = titles[kind] + (': reggae' if kind == 'search' else '')
        out.append(dict(title='%s · %s' % (t('Explore', 'Explorar'), titles[kind]), page=2,
                        focus='TILE_R0_P2' if tiles else 'LIST_Radio_R0_P2',
                        state=base_state | ((LIB[kind] + 1) << 5) | (256 if tiles else 0), rows=rows,
                        texts={6: '%s  ·  %s' % (head, pos(0, len(items))), 7: t('Plays now', 'Suena ya')}, ints=ints))
    # a playlist opened from the grid: its songs (the queue's, as a sample: the radio can't list a playlist yet)
    pl = next((it for it in (d.get('playlists') or []) + (d.get('home') or []) if it.get('title') == p.get('name')), None) \
        or next(iter(d.get('home') or []), {})
    out.append(dict(title=t('Explore · a playlist', 'Explorar · una playlist'), page=2, focus='BTN_PLAY_ALL_P2',
                    state=base_state | ((LIB['playlists'] + 1) << 5), rows=qrows[:LIBRARY_ROWS],
                    extra={8: cover(dict(thumb=pl.get('thumb')))},
                    texts={6: p.get('name') or pl.get('title', ''), 7: 'Playlist  ·  %s' % t('%d songs', '%d canciones') % q.get('total', 0)},
                    ints={**ints, 4: ints[4] | 4}))
    signed = (p.get('account') or {}).get('signed_in')
    url = 'http://%s:9201' % (d.get('ip') or '192.168.1.50')
    out.append(dict(title=t('Settings', 'Ajustes'), page=3, focus='BTN_LOGIN_P3', state=base_state | (1 << 5), rows=[],
                    extra={0: qr_png(url)},
                    texts={6: t('Connected', 'Conectada') if signed else t('Not connected', 'Sin conectar'), 7: url}, ints=ints))
    for s in out: s['texts'] = {**common, **s['texts']}
    return out

def draw(root, sc, pics, row_pics):
    """One phone's HTML for a scenario."""
    R.TEXTS.clear(); R.INTS.clear()
    values = {PAGE: sc['page'], PAGE2: sc['page'], INT[2]: sc['state']}
    for i, v in sc['ints'].items(): values[INT[i]] = v
    for i in (0, 1): R.INTS[INT[i]] = sc['ints'][i]
    for i, s in sc['texts'].items(): R.TEXTS[TEXT[i]] = s
    rowcover = {}
    for i in range(32):
        r = sc['rows'][i] if i < len(sc['rows']) else None
        values[ui.ROW(i, 'icon')] = i + 2 if r else 0
        values[ui.ROW(i, 'value')] = 0
        R.TEXTS[ui.ROW(i, 'title')] = r[0] if r else ''
        R.TEXTS[ui.ROW(i, 'subtitle')] = r[1] if r else ''
        if r and i < len(row_pics) and r[2]: rowcover[row_pics[i]] = r[2]
    for r, title in (sc.get('shelves') or {}).items():
        values[ui.ROW(29 + r, 'icon')] = 1; R.TEXTS[ui.ROW(29 + r, 'title')] = title
    for i, url in (sc.get('extra') or {}).items():
        if url: rowcover[row_pics[i]] = url
    values[ui.LIST_COUNT()] = len(sc['rows']); values[ui.LIST_FOCUS()] = 0
    focused = next((e for e in root.walk() if e.focusable and e.name == sc['focus']), None)
    L = R.Layout(focused, values)
    W, H = R.CANVAS
    L.measure(root, W, H); L.arrange(root, 0, 0, W, H)
    body, used = [], set()

    orig = R.emit
    def emit(e, L_, debug, pxy, out, used_, depth=0):
        start = len(out)
        orig(e, L_, debug, pxy, out, used_, depth)
        if e.type != 'UIImage' or len(out) == start or not L_.shown(e): return
        tex = next((R.tex_of(c, L_.values[p]) for m, p, c in e.bindings if m == 'TiledTextureId' and p in L_.values), None) \
            or R.strval(e.node, 'TiledTextureId')
        col = R.color_of(e.color) if e.color else None
        flip = ';transform:scaleX(-1)' if R.attrs(e.node).get('FlipHorizontal') else ''
        if tex in rowcover or (tex == 'audio_mix_haitian' and os.path.exists(os.path.join(IMG, 'cover.png'))):
            url = rowcover.get(tex) or 'img/cover.png'
            css = 'background:url(%s) center/cover;border-radius:10px' % url
        elif tex == 'audio_play' or tex in pics and pics[tex][1]:
            url = PLAY_SVG if tex == 'audio_play' else pics[tex][0]
            css = "background:%s;-webkit-mask:url('%s') center/contain no-repeat;mask:url('%s') center/contain no-repeat" % (
                col or '#fff', url, url)
        elif tex in pics:
            css = 'background:url(%s) center/cover' % pics[tex][0]
        else: return
        line = out[start].replace(' ph"', '"').replace('class="el t-UIImage ph', 'class="el t-UIImage')
        line = re.sub(r'<span>.*?</span>$', '', line)
        out[start] = line.replace('" style="', '" style="%s%s;' % (css, flip), 1)
    R.emit = emit
    try: emit(root, L, False, (0, 0), body, used)
    finally: R.emit = orig
    return '\n'.join(body), used

PAGE_HTML = """<!doctype html><html lang="es"><head><meta charset="utf-8"><title>Miami YTRadio · canvas</title>
<style>%(fonts)s
:root{color-scheme:dark}
body{margin:0;background:#0e0f12;color:#c9ccd3;font:14px/1.4 system-ui,sans-serif}
header{padding:14px 22px;display:flex;gap:18px;align-items:baseline;border-bottom:1px solid #23252b;position:sticky;top:0;background:#0e0f12;z-index:5}
header b{font-size:17px;color:#fff} header span{color:#7d828c}
#grid{display:flex;flex-wrap:wrap;gap:28px;padding:24px 22px}
figure{margin:0} figcaption{margin:0 0 8px;color:#fff;font-weight:600}
.phone{width:%(sw)spx;height:%(sh)spx;position:relative;border-radius:22px;overflow:hidden;box-shadow:0 0 0 3px #2b2d33,0 12px 40px rgba(0,0,0,.6)}
.screen{position:absolute;left:0;top:0;width:%(W)spx;height:%(H)spx;transform:scale(%(s)s);transform-origin:0 0;background:#000;overflow:hidden}
.el{position:absolute;box-sizing:border-box;white-space:pre;overflow:visible}
.t-UIText{text-rendering:geometricPrecision}
.mt,.mf{position:absolute;left:0;top:0;height:100%%} .mt{width:100%%}
.ph{background:repeating-linear-gradient(45deg,rgba(255,255,255,.25) 0 6px,rgba(0,0,0,.15) 6px 12px);font-size:20px;color:#000}
.focused{outline:0}
</style></head><body>
<header><b>Miami YTRadio · canvas</b><span>%(info)s</span></header>
<div id="grid">%(phones)s</div>
<script>
let v=%(stamp)s;setInterval(async()=>{try{const r=await fetch('stamp.txt?'+Date.now());const n=+(await r.text());if(n&&n!==v)location.reload()}catch(e){}},1000);
</script></body></html>"""

def build(args, data):
    work = os.path.join(OUT, 'screen')
    r = subprocess.run([sys.executable, os.path.join(HERE, 'layout.py'), work], cwd=HERE, capture_output=True, text=True)
    if r.returncode:
        err = html.escape((r.stderr or r.stdout)[-3000:])
        open(os.path.join(OUT, 'index.html'), 'w').write(PAGE_HTML % dict(fonts='', sw=0, sh=0, W=0, H=0, s=1,
            info='layout.py failed', phones='<pre style="color:#f88">%s</pre>' % err, stamp=int(time.time())))
        return False
    top, t = R.rbf_parse(open(os.path.join(work, 'rbf', 'screen.rbf' if args.en else 'screen_v1.rbf'), 'rb').read())
    node = [n for n in t if n[0] == 'S'][0]
    pics, row_pics = app_pictures()
    phones, used = [], set()
    W, H = R.CANVAS; s = args.scale
    for sc in scenarios(data, not args.en):
        root = R.El(node, node[1] if node[1] != 'Item' else R.attrs(node).get('type'))
        body, u = draw(root, sc, pics, row_pics); used |= u
        phones.append('<figure><figcaption>%s</figcaption><div class="phone"><div class="screen">%s</div></div></figure>'
                      % (html.escape(sc['title']), body))
    stamp = int(time.time() * 1000)
    info = 'datos de %s · generado %s · se recarga solo al cambiar layout.py' % (data.get('when', 'ejemplo'), time.strftime('%H:%M:%S'))
    open(os.path.join(OUT, 'index.html'), 'w').write(PAGE_HTML % dict(
        fonts=R.font_faces(used), sw=R.fmt(W * s), sh=R.fmt(H * s), W=W, H=H, s=s, info=html.escape(info),
        phones='\n'.join(phones), stamp=stamp))
    open(os.path.join(OUT, 'stamp.txt'), 'w').write(str(stamp))
    return True

def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--radio', help="the console's address: take the songs and covers from its radio")
    ap.add_argument('--en', action='store_true', help='the English screens (default: Spanish)')
    ap.add_argument('--serve', type=int, metavar='PORT', help='serve the canvas and rebuild it when layout.py changes')
    ap.add_argument('--scale', type=float, default=0.36)
    args = ap.parse_args()
    os.makedirs(IMG, exist_ok=True)
    data = load_data(args.radio)
    build(args, data); print('canvas: %s' % os.path.join(OUT, 'index.html'), flush=True)
    if not args.serve: return
    class Quiet(http.server.SimpleHTTPRequestHandler):
        def log_message(self, *a): pass
    handler = functools.partial(Quiet, directory=OUT)
    srv = http.server.ThreadingHTTPServer(('127.0.0.1', args.serve), handler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    print('serving http://localhost:%d' % args.serve, flush=True)
    watch = [os.path.join(HERE, 'layout.py'), os.path.join(HERE, 'FruitBasket/sdk/layout/phonekit/ui.py')]
    last = [os.path.getmtime(p) for p in watch]
    while True:
        time.sleep(0.5)
        now = [os.path.getmtime(p) for p in watch]
        if now != last:
            last = now; t0 = time.time()
            ok = build(args, data)
            print('%s rebuilt in %.1f s%s' % (time.strftime('%H:%M:%S'), time.time() - t0, '' if ok else ' (layout.py failed)'), flush=True)

if __name__ == '__main__':
    main()

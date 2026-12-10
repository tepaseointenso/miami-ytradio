#!/usr/bin/env python3
"""Builds src/stations.h: the song list of each full radio station of the web page's GTA Radios tab, read from the
pinned comment of its YouTube video (GTARadioSoundtracks: lines like "01. 0:00:08 Hall and Oates — Out of Touch"),
else from its description (GameSound HUB: "0:00:15 James Brown — The Payback"), else from its chapters (talk stations:
one per show, shown as the song).
The radio uses it to show the song really playing inside a station recording (wheel and web page).
Needs yt-dlp. Run: python3 tools/make_stations.py [--refresh]   (IDs are read from src/web_ui.h, the GAMES table)
Stations already in src/stations.h keep their list (so a comment edited on YouTube does not change them); only the new
ones are read. --refresh reads every station again."""
import json, os, re, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ui = open(os.path.join(ROOT, 'src', 'web_ui.h'), encoding='utf8').read()
games = ui[ui.index('const GAMES='):ui.index('];', ui.index('const GAMES=')) + 2]
meta = {}                                     # id -> (station name, game), in the web page's order
for gm in re.finditer(r"\['(GTA [^']+)',\[(.*?)\]\]", games, re.S):
    for name, vid in re.findall(r"\['((?:[^'\\]|\\.)+)','([A-Za-z0-9_-]{11})'", gm.group(2)):
        meta[vid] = (re.sub(r"\\(.)", r"\1", name), gm.group(1))
ids = list(meta)
UNC = lambda x: re.sub(r'\\(.)', r'\1', x)
known = {}                                    # id -> [(sec, artist, title)] already in src/stations.h
if '--refresh' not in sys.argv:
    try:
        old = open(os.path.join(ROOT, 'src', 'stations.h'), encoding='utf8').read()
    except OSError:
        old = ''
    for vid, tab in re.findall(r' \{"([A-Za-z0-9_-]{11})", "(?:[^"\\]|\\.)*", "(?:[^"\\]|\\.)*", (\w+), \d+\},', old):
        m = re.search(r'static const StationSong ' + tab + r'\[\] = \{\n(.*?)\};', old, re.S) if tab != 'nullptr' else None
        known[vid] = [(int(a), UNC(b), UNC(c)) for a, b, c in
                      re.findall(r' \{(\d+), "((?:[^"\\]|\\.)*)", "((?:[^"\\]|\\.)*)"\},', m.group(1))] if m else []
TS = re.compile(r'(?<![\d:])(?:(\d{1,2}):)?(\d{1,2}):(\d{2})(?![\d:])')

def info(vid, tmp):
    try:
        return json.load(open(os.path.join(tmp, vid + '.info.json'), encoding='utf8'))
    except OSError:
        return {}

def pinned(vid, tmp):
    subprocess.run(['yt-dlp', '--skip-download', '--write-comments', '--no-warnings', '-q',
                    '--extractor-args', 'youtube:comment_sort=top;max_comments=60,all,0',
                    '-o', os.path.join(tmp, '%(id)s'), 'https://www.youtube.com/watch?v=' + vid], check=False)
    try:
        d = json.load(open(os.path.join(tmp, vid + '.info.json'), encoding='utf8'))
    except OSError:
        return None
    best, best_n = None, 0
    for c in d.get('comments') or []:      # the pinned tracklist; else the comment with the most timestamped lines
        text = c.get('text', '')
        lst = songs(text)
        n = sum(1 for e in lst if e[1]) if len(lst) and sum(1 for e in lst if e[1]) * 10 >= len(lst) * 7 else 0   # 70% "artist - title" lines
        if (c.get('is_pinned') or c.get('author_is_uploader')) and n >= (1 if c.get('author_is_uploader') else 5):
            return text                    # the channel's own tracklist, even of one song (GTA 1, GTA 2, London)
        if n > best_n:
            best, best_n = text, n
    return best if best_n >= 6 else None

def songs(text):
    out = []
    for line in text.splitlines():
        m = TS.search(line)
        if not m:
            continue
        h, mi, sec_ = m.groups()
        sec = int(h or 0) * 3600 + int(mi) * 60 + int(sec_)
        rest = (line[:m.start()] + ' ' + line[m.end():])
        rest = re.sub(r'^\s*\d+[.)]\s*', '', rest.strip())          # "01." numbering
        rest = re.sub(r'^[\s\-–—:|]+|[\s\-–—:|]+$', '', rest).strip()
        if not rest or len(rest) > 120:
            continue
        parts = re.split(r'\s+[-–—]+\s*|\s*[-–—]+\s+', rest, maxsplit=1)
        artist, title = parts if len(parts) == 2 else ('', rest)
        out.append((sec, artist.strip(), title.strip()))
    out.sort()
    dedup = []
    for e in out:
        if not dedup or e[0] != dedup[-1][0]:
            dedup.append(e)
    return dedup

def c(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'

rows, tables = [], []
with tempfile.TemporaryDirectory() as tmp:
    for vid in ids:
        if known.get(vid):                 # a station without a list is read again
            lst = known[vid]
        else:
          text = pinned(vid, tmp)
          lst = songs(text) if text else []
          d = info(vid, tmp)
          if len(lst) < 6:                   # the description's tracklist
            ds = songs(d.get('description') or '')
            if sum(1 for e in ds if e[1]) >= 6:
                lst = ds
          if len(lst) < 3 and d.get('chapters'):   # a talk station: its shows
            lst = [(int(ch['start_time']), '', ch['title'].strip()) for ch in d['chapters'] if ch.get('title')]
          print(f'{vid}: {len(lst)} songs', file=sys.stderr)
        if not lst:                        # no list anywhere: still a station (name, game, wheel), no song shown
            rows.append(f' {{"{vid}", {c(meta[vid][0])}, {c(meta[vid][1])}, nullptr, 0}},')
            continue
        name = 'st_' + re.sub(r'[^A-Za-z0-9]', '_', vid)
        tables.append(f'static const StationSong {name}[] = {{\n' +
                      ''.join(f' {{{s}, {c(a)}, {c(t)}}},\n' for s, a, t in lst) + '};')
        rows.append(f' {{"{vid}", {c(meta[vid][0])}, {c(meta[vid][1])}, {name}, {len(lst)}}},')

with open(os.path.join(ROOT, 'src', 'stations.h'), 'w', encoding='utf8') as f:
    f.write('#pragma once\n// generated by tools/make_stations.py from the pinned comments of the GTA Radios videos: '
            'the songs inside each\n// station recording (start second, artist, title)\n'
            'struct StationSong{unsigned sec;const char *artist,*title;};\n'
            'struct StationList{const char *id,*name,*game;const StationSong *songs;unsigned n;};\n')
    f.write('\n'.join(tables) + '\n')
    f.write('static const StationList STATIONS[] = {\n' + '\n'.join(rows) + '\n};\n')
print(f'{sum(1 for r in rows if not r.endswith(", 0},"))} of {len(ids)} stations with a song list', file=sys.stderr)

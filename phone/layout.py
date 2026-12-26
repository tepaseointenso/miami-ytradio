"""Miami YTRadio on the iFruit phone: a FruitBasket app (FruitBasket/docs/apps.md) that controls the radio payload.
A dark music player in the style of today's streaming apps: a big cover, the title on the left, a thin red progress
bar, round transport keys with a white play button, chips and tiles. English, and Spanish as the variant (app.c picks
it from the radio's language: phone_variant).

Pages: 0 Now playing, 1 Queue, 2 Explore, 3 Settings, 4 a playlist's songs (opened from Explore). Values, set by app.c:
  INT(0) milliseconds played, INT(1) the song's length in ms (the home card's bar and the times),
  INT(2) bits: 0 playing (the card's button), 1 shuffle, 2 endless radio, 3 song notices, 4 a song is loaded,
         5..7 Explore's lit button (app.c LIB_* + 1), 8 Explore shows cover tiles (playlists, suggestions, podcasts,
         GTA stations), not its list
  INT(4) the radio answers, INT(5) the volume's maximum, INT(6) the volume
  TEXT(0) title, TEXT(1) artist (also the card's), TEXT(3) the playlist or station, TEXT(4) a message,
  TEXT(6) by page: the volume (N %) / the queue's counter ("3 de 29") / Explore's list and counter / the sign-in,
  TEXT(7) by page: the queue's hint / Explore: where a picked song goes. Texts 8, 9 and ints 5, 6 are not relied on:
  FruitBasket keeps them in a game model it sometimes fails to make for a game session (the volume bar is INT 5, 6).
List rows: 8 on screen in the queue, 6 in Explore's list, 3 tiles in Explore's row of covers; app.c scrolls them a row
(a tile) at a time. Each has its own cover picture (slots row0..row7, app.c phone_list_row icon i + 1): FruitBasket
lends an app 12 pictures of 128 x 128, the other 4 are icons (the Queue and Settings tabs are drawn with shapes)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / 'FruitBasket/sdk/layout'))

from phonekit import App, look
from phonekit.ui import (
    FPAGE,
    CENTER, FILL, INT, NAV2, PAGE, TEXT, LP, ITEM, LIST_FOCUS, ROW, V, adjustable, bind_if, icon_map, merge, S, _set_bool, bind, bind_alpha, bind_meter, bind_text, event, focus_binding,
    focus_event, focusable, image, label, list_view, marquee, meter, nav, page_link, panel, rect, row_nav, selectable, stack, switch,
)

PLAYER, QUEUE, LIBRARY, SETTINGS, PLAYLIST = range(5)   # (PLAYLIST: opened from Explore, Circle goes back to it)
ES = False                                    # the Spanish variant is being built
def tr(en, es): return es if ES else en

# ---- the look: black pages, near-black cards, white text, red accents ----
BG, CARD, HILITE = 'COLOR_PURE_BLACK', 'COLOR_BACKGROUND_XDARK', 'COLOR_GRAY_XDARK'
INK, GRAY, DIM = 'COLOR_PURE_WHITE', 'COLOR_TEXT_LIGHT_EMPHASIS_MEDIUM', 'COLOR_TEXT_LIGHT_EMPHASIS_LOW'
RED, KEY = 'COLOR_PHONE_OS_RED', 'COLOR_GRAY_MID'
W, X = 864, 44                                # the page's width, its side margin
CW = W - 2 * X                                # the content's width
TAB_H = look.TAB_H
STATE = INT(2)
def bits(b, on=True): return {v: 100 for v in range(512) if bool(v & b) == on}
def lit(kind): return {v: 100 for v in range(512) if (v >> 5) & 7 == kind + 1}   # Explore's button for app.c's LIB_<kind>
PLAYING, SHUFFLE, ENDLESS, NOTIFY, TILES = 1, 2, 4, 8, 256   # (TILES: the highest bit, so STATE >= 256 tests it)
# the cover's texture, also the home widget's picture: a spare 256 x 256 one (radio_mudclub is FruitBasket's own picture's)
ART = 'audio_mix_haitian'

app = App(
    name='Miami YTRadio', slug='miami_ytradio', glyph='NOTIFICATION_HEADPHONES',
    author='tepaseointenso', version='2.1', card=True, card_art=ART, card_controls=True,
    description='YouTube Music on the radio: now playing, queue, playlists, search and podcasts on your iFruit',
    changes='A new look like a real music app, with the cover on the home screen. English and Spanish',
    requires=[('Miami YTRadio', 'github.com/tepaseointenso/miami-ytradio')],
    game='01.002.001',
    title=' ', header_style='WIDGET_HEADER_TEXT', header_color=INK, header_text_color=INK, header_bg=BG,
    background=BG, credits_color=GRAY, footer_height=TAB_H, tab_hotkey=4,
    parents={PLAYLIST: LIBRARY}, focus_first=('BTN_PLAY_ALL',),   # (a playlist opens on Play)
)
COVER = app.picture(str(ROOT.parent / 'assets/app-icon0.png'), 256, tex=ART, slot='cover')


# ---- drawn icons: white masks, tinted where they are used ----
def glyph(kind):
    from PIL import Image, ImageDraw
    S = 512; im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im); w = (255, 255, 255, 255); L = 36
    if kind == 'now':           # a play triangle in a ring
        d.ellipse((56, 56, 456, 456), outline=w, width=L)
        d.polygon([(206, 150), (206, 362), (372, 256)], fill=w)
    elif kind == 'queue':       # list lines, the first with a play mark
        d.polygon([(60, 90), (60, 210), (160, 150)], fill=w)
        for y, x in ((150, 200), (256, 60), (362, 60)):
            d.rounded_rectangle((x, y - 20, 452, y + 20), 20, fill=w)
    elif kind == 'explore':     # a compass
        d.ellipse((56, 56, 456, 456), outline=w, width=L)
        d.polygon([(330, 182), (290, 290), (182, 330), (222, 222)], fill=w)
    elif kind == 'settings':    # three sliders
        for y, x in ((130, 330), (256, 170), (382, 290)):
            d.line([(70, y), (442, y)], fill=w, width=L)
            d.ellipse((x - 48, y - 48, x + 48, y + 48), fill=w)
    elif kind == 'shuffle':     # two crossing arrows
        d.line([(60, 150), (180, 150), (330, 362), (390, 362)], fill=w, width=L, joint='curve')
        d.line([(60, 362), (180, 362), (330, 150), (390, 150)], fill=w, width=L, joint='curve')
        for y in (150, 362): d.polygon([(380, y - 60), (380, y + 60), (460, y)], fill=w)
    elif kind == 'radio':       # a loop: the radio goes on by itself
        d.arc((70, 120, 300, 392), 40, 320, fill=w, width=L)
        d.arc((212, 120, 442, 392), 220, 140, fill=w, width=L)
        d.polygon([(270, 92), (270, 200), (340, 146)], fill=w)
    elif kind == 'like':        # a thumb up
        d.rounded_rectangle((60, 220, 150, 450), 18, fill=w)
        d.polygon([(180, 230), (260, 70), (310, 80), (300, 210), (430, 210), (450, 250), (410, 440), (180, 440)], fill=w)
    elif kind == 'note':        # a song: a note on a dark square
        d.rounded_rectangle((0, 0, S - 1, S - 1), 64, fill=(48, 48, 48, 255))
        d.ellipse((140, 300, 250, 390), fill=w); d.rectangle((226, 120, 256, 350), fill=w)
        d.polygon([(226, 110), (372, 160), (372, 220), (256, 180)], fill=w)
    return im
def pic(kind): return app.picture(glyph(kind), 128, fit=True)
ROWS = 9                                      # cover slots: the queue's rows, Explore's list, its 3 x 3 grid of covers
ROW_PICS = [app.picture(glyph('note'), 128, fit=True, slot='row%d' % i) for i in range(ROWS)]   # a note until the cover comes
QUEUE_ROWS, LIST_ROWS = 9, 7                   # rows on screen: the queue's, Explore's song list's (the last slot: the playlist's cover)
# INT(4) bits: 0 the radio answers, 1 a picked song plays after the current one (Settings)
FLAGS = INT(4)
ENABLED, ADDNEXT = 1, 2
def fbits(b, on=True): return {v: 100 for v in range(8) if bool(v & b) == on}
RING_ON = 16   # app.c: a grid tile's icon + 16 = the selected tile (its white ring; FLAGS above 7 misbehaves, PS5 2026-12-16)


@app.variant
def spanish(on):
    global ES
    ES = on


spanish(False)


# ---- the top bar: the logo and the app's name on the player, the page's title on the others ----
def header():
    n = app.current_page
    if n == PLAYER:
        logo = panel('PAN_Logo', [rect('RECT_Logo', color=RED, radius=18, lp=FILL()),
                                  image('IMG_Logo', 'audio_play', CENTER(34, 34, m=(6, 0, 0, 0)), color=INK)],
                     LP(64, 46, ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(X, 0, 0, 0)))
        return [logo, label('TXT_Title', 'Miami YT Music', 'WIDGET_HEADER_TEXT',
                            LP(ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(X + 82, 0, 0, 0)), color=INK, size=46)]
    title = {QUEUE: tr('Up next', 'A continuación'), LIBRARY: tr('Explore', 'Explorar'), SETTINGS: tr('Settings', 'Ajustes'),
             PLAYLIST: tr('Explore', 'Explorar')}[n]
    return [label('TXT_Title', title, 'WIDGET_HEADER_TEXT', LP(ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(X, 0, 0, 0)),
                  color=INK, size=52)]


app.header_items = header


def drawn_icon(kind, c):
    """The Queue tab's icon (three lines and a play mark) or the Settings tab's (three sliders), made of shapes."""
    def bar(n, w, h, x, y, r=3): return rect('RECT_%s' % n, color=c, radius=r, lp=LP(w, h, ha='HALIGN_LEFT', va='VALIGN_TOP', m=(x, y, 0, 0)))
    if kind == 'explore':     # four rounded squares (the collections)
        return [bar('E%d' % k, 24, 24, 10 + 30 * (k % 2), 10 + 30 * (k // 2), 7) for k in range(4)]
    if kind == 'queue':
        return [bar('Q1', 46, 6, 8, 16), bar('Q2', 46, 6, 8, 32), bar('Q3', 26, 6, 8, 48),
                image('IMG_TabPlay', 'audio_play', LP(30, 30, ha='HALIGN_LEFT', va='VALIGN_TOP', m=(40, 38, 0, 0)), color=c)]
    return [bar('S1', 60, 5, 8, 18), bar('S2', 60, 5, 8, 36), bar('S3', 60, 5, 8, 54),
            bar('K1', 18, 18, 18, 11, 9), bar('K2', 18, 18, 44, 29, 9), bar('K3', 18, 18, 28, 47, 9)]


# ---- the tab bar: an icon over a name; the page's tab white, the others gray ----
def footer():
    tabs = ((tr('Playing', 'Suena'), 'now'), (tr('Queue', 'Cola'), 'queue'), (tr('Explore', 'Explorar'), 'explore'),
            (tr('Settings', 'Ajustes'), 'settings'))
    w = W // len(tabs); items = []
    for i, (name, kind) in enumerate(tabs):
        def face(on):
            c = INK if on else KEY
            box = LP(76, 76, ha='HALIGN_CENTER', m=(0, 14, 0, 0))
            if kind == 'now': icon = image('IMG_Tab', 'audio_play', box, color=c)   # (the game's play icon: one picture less)
            elif kind in ('queue', 'settings', 'explore'): icon = panel('PAN_TabIcon', drawn_icon(kind, c), box)   # (shapes: no picture)
            else: icon = image('IMG_Tab', pic(kind), box, color=c)
            return [icon,
                    label('TXT_Tab', name, 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_CENTER', va='VALIGN_BOTTOM', m=(0, 0, 0, 8)),
                          color=c, size=28)]
        on = panel('PAN_On', face(True), FILL(), binding=bind_alpha(PAGE(), {i: 100, PLAYLIST: 100} if i == LIBRARY else {i: 100}, default=0))
        items.append(panel('TAB_%d' % i, [rect('RECT_Hilite', color=HILITE, radius=28, lp=FILL(m=(16, 6, 16, 6)),
                                               binding=focus_binding())] + face(False) + [on], LP(w, TAB_H), page_link(i)[:2] + [OFF_ROWS()]))
    bar = stack('STACK_Tabs', items, LP(ha='HALIGN_CENTER'), horizontal=True, padding=0, behaviors=[row_nav(restore=True)])
    return [panel('PAN_TabBar', [rect('RECT_TabBg', color=BG, lp=FILL()), rect('RECT_TabTop', color=HILITE, lp=LP(h=3)), bar],
                  LP(h=TAB_H, va='VALIGN_BOTTOM'))]


app.footer_items = footer


# ---- pieces ----
# The selector on something that is not a list row or a tile: app.c then takes no row's Cross. The game leaves the tiles
# phone_list_focus moved the selector away from half focused: Cross anywhere, on any page, pressed them too (PS5 2026-12-26)
def OFF_ROWS(): return focus_event('OFF_ROWS')
def round_btn(ev, d, content, bg=None, adjust=False):
    """A round key: a gray disc while it has focus, an optional disc of colour bg behind the content."""
    k = [rect('RECT_Hi', color=HILITE, radius=d // 2, lp=FILL(), binding=focus_binding())]
    if bg: k.append(rect('RECT_Bg', color=bg, radius=(d - 28) // 2, lp=CENTER(d - 28, d - 28)))
    beh = [focusable(), selectable(event(ev))] + ([adjustable(ev)] if adjust else [])
    return panel('BTN_' + ev, k + content, LP(d, d, va='VALIGN_CENTER'), beh)
def toggle_glyph(name, kind, bit, size=60):
    """An icon white-ish while a STATE bit is off, red (with a dot under it) while it's on."""
    return [image('IMG_%sOff' % name, pic(kind), CENTER(size, size), color=GRAY, binding=bind_alpha(STATE, bits(bit, False), default=0)),
            image('IMG_%sOn' % name, pic(kind), CENTER(size, size), color=RED, binding=bind_alpha(STATE, bits(bit), default=0)),
            rect('RECT_%sDot' % name, color=RED, radius=5, lp=LP(10, 10, ha='HALIGN_CENTER', va='VALIGN_BOTTOM', m=(0, 0, 0, 14)),
                 binding=bind_alpha(STATE, bits(bit), default=0))]
def skip_glyph(back):
    tri = image('IMG_Tri', 'audio_play', CENTER(62, 62), color=INK, flip=back)
    bar = rect('RECT_Bar' + ('Prev' if back else 'Next'), color=INK, radius=5, lp=CENTER(12, 56))
    return [stack('STACK_Glyph', [bar, tri] if back else [tri, bar], CENTER(), horizontal=True, padding=0)]
def play_glyph():
    pause = stack('STACK_Pause', [rect('RECT_PauseBar' + k, color=BG, radius=6, lp=CENTER(22, 70),
                                       binding=bind_alpha(STATE, bits(PLAYING), default=0)) for k in 'LR'],
                  CENTER(), horizontal=True, padding=22)
    play = image('IMG_Play', 'audio_play', CENTER(86, 86, m=(12, 0, 0, 0)), color=BG,
                 binding=bind_alpha(STATE, bits(PLAYING, False), default=0))
    return [pause, play]
def chip(ev, text_, w, h=80):
    """A small rounded button: a gray chip, white while it has focus (black text then)."""
    return panel('BTN_' + ev, [rect('RECT_Chip', color=HILITE, radius=h // 2, lp=FILL()),
                               rect('RECT_ChipHi', color=INK, radius=h // 2, lp=FILL(), binding=focus_binding()),
                               label('TXT_Chip', text_, 'WIDGET_SUBHEADER_TEXT', CENTER(), color=GRAY, size=30),
                               label('TXT_ChipHi', text_, 'WIDGET_SUBHEADER_TEXT', CENTER(), color=BG, size=30, binding=focus_binding())],
                 LP(w, h, va='VALIGN_CENTER'), [focusable(), selectable(event(ev))])
def pill(ev, text_, w, h=64, kind=None, size=26, light=False):
    """A rounded button: dark, a white ring around it while it has focus; kind: Explore's choice it shows (white
    while lit, black text); light: always white (the main action)."""
    k = [rect('RECT_Ring', color=INK, radius=h // 2, lp=FILL(), binding=focus_binding()),
         rect('RECT_Gap', color=BG, radius=h // 2 - 3, lp=FILL(m=(3, 3, 3, 3)), binding=focus_binding()),
         rect('RECT_Pill', color=INK if light else CARD, radius=h // 2 - 6, lp=FILL(m=(6, 6, 6, 6)))]
    k.append(label('TXT_Pill', text_, 'WIDGET_SUBHEADER_TEXT', CENTER(), color=BG if light else INK, size=size))
    if kind is not None:
        on = lambda: bind_alpha(STATE, lit(kind), default=0)
        k += [rect('RECT_PillOn', color=INK, radius=h // 2 - 6, lp=FILL(m=(6, 6, 6, 6)), binding=on()),
              label('TXT_PillOn', text_, 'WIDGET_SUBHEADER_TEXT', CENTER(), color=BG, size=size, binding=on())]
    return panel('BTN_' + ev, k, LP(w, h, va='VALIGN_CENTER'), [focusable(), selectable(event(ev)), OFF_ROWS()])
def heading(name, text_=' ', binding=None, top=28, size=40, color=INK):
    return label(name, text_, 'WIDGET_HEADER_TEXT', LP(CW, ha='HALIGN_LEFT', m=(X, top, 0, 8)), color=color, size=size,
                 binding=binding, behaviors=[marquee()])
def note(name, slot, top=6, size=28, color=GRAY):
    return label(name, ' ', 'WIDGET_SUBHEADER_TEXT', LP(CW, ha='HALIGN_LEFT', m=(X, top, 0, 0)), color=color, size=size,
                 binding=bind_text(TEXT(slot)), wrap=True)
def list_head(name, left, right=None, size=36, color=INK, top=20):
    """Over a list: a text slot on the left (what it shows), optionally the counter's slot on the right."""
    k = [label('TXT_%sWhat' % name, ' ', 'WIDGET_SUBHEADER_TEXT', LP(CW - (230 if right is not None else 0), ha='HALIGN_LEFT', va='VALIGN_CENTER'),
               color=color, size=size, binding=bind_text(TEXT(left)), wrap=size < 30, ellipsis=size >= 30)]
    if right is not None:
        k.append(label('TXT_%sCount' % name, ' ', 'WIDGET_SUBHEADER_TEXT', LP(220, ha='HALIGN_RIGHT', va='VALIGN_CENTER'), color=INK,
                       size=28, halign='RIGHT', binding=bind_text(TEXT(right))))
    return panel('PAN_' + name, k, LP(CW, 64, ha='HALIGN_CENTER', m=(0, top, 0, 6)))
def songs(empty, rows=QUEUE_ROWS, row_h=124):
    """The page's list: a cover, the title, the artist; Cross plays the row. Down on the last row (Up on the first)
    moves the list a row (app.c)."""
    return list_view('LIST_Radio', rows=rows, icons=ROW_PICS, chevron=False, w=CW, row_h=row_h, gap=4,
                     bg=BG, focus_bg=HILITE, size=34, sub_size=28, sub_color=GRAY, empty=empty)


# ---- Now playing ----
@app.screen
def player():
    A = 600
    source = stack('STACK_Source', [
        label('TXT_From', tr('PLAYING FROM', 'REPRODUCIENDO DESDE'), 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_CENTER'),
              color=GRAY, size=24, halign='CENTER'),
        label('TXT_Station', ' ', 'WIDGET_SUBHEADER_TEXT', LP(CW, ha='HALIGN_CENTER'), color=INK, size=30, halign='CENTER',
              behaviors=[marquee()], binding=bind_text(TEXT(3)))], LP(ha='HALIGN_CENTER', m=(0, 12, 0, 0)), padding=0)
    art = panel('PAN_Art', [rect('RECT_ArtBg', color=CARD, radius=24, lp=FILL()), image('IMG_Cover', COVER, CENTER(A, A))],
                LP(A, A, ha='HALIGN_CENTER', m=(0, 24, 0, 0)))
    like = round_btn('LIKE', 100, [image('IMG_Like', pic('like'), CENTER(50, 50), color=INK)])
    titles = stack('STACK_Titles', [
        label('TXT_Track', ' ', 'WIDGET_HEADER_TEXT', LP(CW - 120, ha='HALIGN_LEFT'), color=INK, size=48,
              behaviors=[marquee()], binding=bind_text(TEXT(0))),
        label('TXT_Artist', ' ', 'WIDGET_SUBHEADER_TEXT', LP(CW - 120, ha='HALIGN_LEFT'), color=GRAY, size=34,
              behaviors=[marquee()], binding=bind_text(TEXT(1)))], LP(CW - 120, va='VALIGN_CENTER'), padding=2)
    head = stack('ROW_Head', [titles, like], LP(CW, ha='HALIGN_CENTER', m=(0, 28, 0, 0)), horizontal=True, padding=20,
                 behaviors=[row_nav()])
    bar = meter('METER_Track', CW, 8, color=RED, binding=bind_meter(INT(0), INT(1)), lp=LP(CW, 8, ha='HALIGN_CENTER', m=(0, 18, 0, 0)))
    times = panel('PAN_Times', [
        label('TXT_Elapsed', ' ', 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_LEFT'), color=GRAY, size=26, binding=bind('RawText', INT(0), time=True)),
        label('TXT_Length', ' ', 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_RIGHT'), color=GRAY, size=26, halign='RIGHT',
              binding=bind('RawText', INT(1), time=True))], LP(CW, ha='HALIGN_CENTER', m=(0, 8, 0, 0)))
    transport = stack('ROW_Transport', [
        round_btn('SHUFFLE', 110, toggle_glyph('Shuffle', 'shuffle', SHUFFLE)),
        round_btn('PREV', 130, skip_glyph(True)),
        round_btn('TOGGLE', 200, play_glyph(), bg=INK),
        round_btn('NEXT', 130, skip_glyph(False)),
        round_btn('ENDLESS', 110, toggle_glyph('Endless', 'radio', ENDLESS)),
    ], LP(ha='HALIGN_CENTER', m=(0, 10, 0, 0)), horizontal=True, padding=14, behaviors=[row_nav(restore=True)])
    message = label('TXT_State', ' ', 'WIDGET_SUBHEADER_TEXT', LP(CW, ha='HALIGN_CENTER', m=(0, 6, 0, 0)), color=GRAY, size=26,
                    halign='CENTER', wrap=True, binding=bind_text(TEXT(4)))
    # the volume: a card like the song's bar, Left / Right (or Cross: louder) move it
    VH, NW, PW = 100, 190, 120                    # the card's height, the name's and the percentage's widths
    BW = CW - 2 * 36 - NW - PW
    volume = panel('BTN_VOLUME', [
        rect('RECT_Vol', color=CARD, radius=VH // 2, lp=FILL()),
        rect('RECT_VolHi', color=HILITE, radius=VH // 2, lp=FILL(), binding=focus_binding()),
        label('TXT_VolName', tr('Volume', 'Volumen'), 'WIDGET_SUBHEADER_TEXT', LP(NW, ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(36, 0, 0, 0)),
              color=GRAY, size=30),
        meter('METER_Volume', BW, 8, color=INK, binding=bind_meter(INT(6), INT(5)),
              lp=LP(BW, 8, ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(36 + NW, 0, 0, 0))),
        label('TXT_Volume', ' ', 'WIDGET_SUBHEADER_TEXT', LP(PW, ha='HALIGN_RIGHT', va='VALIGN_CENTER', m=(0, 0, 36, 0)), color=INK,
              size=30, halign='RIGHT', binding=bind_text(TEXT(6))),
    ], LP(CW, VH, ha='HALIGN_CENTER'), [focusable(), selectable(event('VOLUME')), adjustable('VOLUME')])
    vol = stack('STACK_Volume', [volume], LP(ha='HALIGN_CENTER', m=(0, 18, 0, 24)), padding=0, behaviors=[nav(None)])
    return stack('STACK_Player', [source, art, head, bar, times, transport, message, vol], LP(), padding=0)


# ---- Up next: where the songs come from and the counter, the moves, the list ----
@app.page(QUEUE)
def queue():
    W4 = (CW - 3 * 10) // 4
    top = panel('PAN_QueueTop', [
        label('TXT_QueueFrom', ' ', 'WIDGET_SUBHEADER_TEXT', LP(CW - 200, ha='HALIGN_LEFT', va='VALIGN_TOP'), color=INK, size=32,
              ellipsis=True, binding=bind_text(TEXT(3))),
        label('TXT_QueueCount', ' ', 'WIDGET_SUBHEADER_TEXT', LP(190, ha='HALIGN_RIGHT', va='VALIGN_TOP', m=(0, 4, 0, 0)), color=GRAY,
              size=28, halign='RIGHT', binding=bind_text(TEXT(6))),
        label('TXT_QueueHint', ' ', 'WIDGET_SUBHEADER_TEXT', LP(CW, ha='HALIGN_LEFT', va='VALIGN_TOP', m=(0, 46, 0, 0)), color=GRAY,
              size=24, ellipsis=True, binding=bind_text(TEXT(7)))], LP(CW, 80, ha='HALIGN_CENTER', m=(0, 8, 0, 0)))
    moves = stack('ROW_QueueEdit', [
        pill('QUEUE_NOW', tr('Playing', 'Actual'), W4), pill('QUEUE_UP', tr('Up', 'Subir'), W4),
        pill('QUEUE_DOWN', tr('Down', 'Bajar'), W4), pill('QUEUE_REMOVE', tr('Remove', 'Quitar'), W4),
    ], LP(ha='HALIGN_CENTER', m=(0, 12, 0, 0)), horizontal=True, padding=10, behaviors=[row_nav()])
    return stack('STACK_Queue', [
        top, moves,
        stack('STACK_QueueList', [songs(tr('The queue is empty', 'La cola está vacía'), row_h=114)], LP(m=(0, 10, 0, 0)), padding=0),
    ], LP(), padding=0)


# ---- Explore: a search bar, the choices as pills, then covers (collections) or a list (songs); a playlist opens on its songs ----
NCOLS, NGRID = 3, 9
@app.page(LIBRARY)
def library():
    # the search bar: a magnifier drawn with shapes, Cross opens the keyboard (a YouTube link there plays it)
    SH = 84
    lens = [rect('RECT_Lens', color=GRAY, radius=17, lp=LP(34, 34, ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(34, 0, 0, 6))),
            rect('RECT_LensIn', color=CARD, radius=11, lp=LP(22, 22, ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(40, 0, 0, 6))),
            rect('RECT_LensGrip', color=GRAY, radius=3, lp=LP(7, 16, ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(64, 26, 0, 0)))]
    search = panel('BTN_SEARCH', [
        rect('RECT_Ring', color=INK, radius=SH // 2, lp=FILL(), binding=focus_binding()),
        rect('RECT_Gap', color=BG, radius=SH // 2 - 3, lp=FILL(m=(3, 3, 3, 3)), binding=focus_binding()),
        rect('RECT_Bar', color=CARD, radius=SH // 2 - 6, lp=FILL(m=(6, 6, 6, 6)))] + lens + [
        label('TXT_Search', tr('Search songs or paste a link', 'Busca canciones o pega un enlace'), 'WIDGET_SUBHEADER_TEXT',
              LP(ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(96, 0, 24, 0)), color=GRAY, size=30, ellipsis=True)],
        LP(CW, SH), [focusable(), selectable(event('SEARCH')), OFF_ROWS()])
    # app.c LIB_*: 0 suggestions, 1 playlists, 2 search, 3 podcasts, 4 recent, 5 GTA stations
    W5 = (CW - 4 * 8) // 5
    pills = stack('ROW_Pills', [
        pill('HOME', tr('For you', 'Para ti'), W5, kind=0), pill('PLAYLISTS', 'Playlists', W5, kind=1),
        pill('PODCASTS', 'Podcasts', W5, kind=3), pill('HISTORY', tr('Recent', 'Recientes'), W5, kind=4),
        pill('STATIONS', 'GTA', W5, kind=5)], LP(ha='HALIGN_CENTER'), horizontal=True, padding=8, behaviors=[row_nav()])
    # (no Visible binding on this block: the SDK puts the selector on a page's first button only if it can't be hidden.
    # With one, the selector stayed on the page before, unseen, and Cross pressed that page's button, PS5 2026-12-26)
    browse = stack('STACK_Browse', [
        stack('STACK_SearchBar', [search], LP(ha='HALIGN_CENTER', m=(0, 8, 0, 0)), padding=0, behaviors=[nav(None)]),
        stack('STACK_PillRow', [pills], LP(ha='HALIGN_CENTER', m=(0, 14, 0, 0)), padding=0, behaviors=[nav(None)]),
        stack('STACK_LibHead', [list_head('LibraryHead', 6, size=30, top=14)], LP(), padding=0)],
        LP(), padding=0)
    return stack('STACK_Library', [
        browse,
        stack('STACK_LibraryList', [songs(tr('Pick a button above to see music here', 'Elige un botón de arriba para ver música aquí'), LIST_ROWS)],
              LP(m=(0, 8, 0, 0)), padding=0, binding=bind_if('Visible', STATE, TILES, op='LESS')),
        cover_grid(),
    ], LP(), padding=0)


# ---- a playlist (or podcast): back, its cover, name and size, play all / shuffle, its songs ----
@app.page(PLAYLIST)
def playlist():
    CV = 232
    info = stack('STACK_PlInfo', [
        label('TXT_PlName', ' ', 'WIDGET_HEADER_TEXT', LP(CW - CV - 28, ha='HALIGN_LEFT'), color=INK, size=38, ellipsis=True,
              binding=bind_text(TEXT(6))),
        label('TXT_PlSub', ' ', 'WIDGET_SUBHEADER_TEXT', LP(CW - CV - 28, ha='HALIGN_LEFT', m=(0, 6, 0, 0)), color=GRAY, size=26,
              ellipsis=True, binding=bind_text(TEXT(7))),
        stack('ROW_PlPlay', [pill('PLAY_ALL', tr('Play', 'Reproducir'), 236, 72, light=True, size=28),
                             pill('SHUFFLE_ALL', tr('Shuffle', 'Aleatorio'), 236, 72, size=28)],
              LP(ha='HALIGN_LEFT', m=(-6, 34, 0, 0)), horizontal=True, padding=4, behaviors=[row_nav()])],
        LP(CW - CV - 28, va='VALIGN_TOP'), padding=0)
    detail = stack('STACK_Playlist', [
        stack('ROW_PlBack', [pill('BACK', '‹  ' + tr('Explore', 'Explorar'), 230, 60, size=26)],
              LP(ha='HALIGN_LEFT', m=(X - 6, 4, 0, 0)), padding=0, behaviors=[nav(None)]),
        stack('ROW_PlHead', [panel('PAN_PlCover', [rect('RECT_PlCoverBg', color=CARD, radius=16, lp=FILL()),
                                                   image('IMG_PlCover', ROW_PICS[NGRID - 1], FILL())], LP(CV, CV)), info],
              LP(CW, ha='HALIGN_CENTER', m=(0, 14, 0, 0)), horizontal=True, padding=28)],
        LP(), padding=0)
    return stack('STACK_PlaylistPage', [
        detail,
        stack('STACK_PlaylistSongs', [songs(' ', LIST_ROWS)], LP(m=(0, 8, 0, 0)), padding=0),
    ], LP(), padding=0)
def cover_grid():
    """Explore's covers, 3 x 3 (YouTube Music's grid): the list's rows 0..8 as square tiles, the title and the second
    line under each. Same rows as the list (list_view's), so app.c fills them the same way. The selector goes from
    line to line, as down a list; Left / Right (EV_TILE) move app.c's ring along the line. Down on the last line (Up on
    the first) moves the grid a line. Shown while STATE's TILES bit is set, the list while not.
    The GTA stations: a line per game (the header names the game of the selected line); Left / Right move along the
    game's stations, Down / Up past the edge go to the next / previous game."""
    G, RW = 16, 12                               # between tiles, the selected tile's ring
    TS = (CW - (NCOLS - 1) * G) // NCOLS
    lines = []
    for r in range(NGRID // NCOLS):
        out = []
        for c in range(NCOLS):
            i = r * NCOLS + c
            icon, title, sub = ROW(i, 'icon'), ROW(i, 'title'), ROW(i, 'subtitle')
            pics = list(ROW_PICS) + [ROW_PICS[0]] * (RING_ON - len(ROW_PICS)) + list(ROW_PICS)   # (+ RING_ON: the same cover)
            b = merge(S('BindingSet', S('LinkRequests', icon_map(icon, pics))), bind_if('Visible', icon, 2, op='GREATER_EQUAL'))
            hi = rect('RECT_TileHi', color=INK, radius=22, lp=LP(TS, TS, ha='HALIGN_CENTER', va='VALIGN_TOP'),
                      binding=bind_if('Visible', icon, RING_ON + 1, op='GREATER_EQUAL'))
            _set_bool(hi, 'Visible', False)
            kids = [hi,
                    rect('RECT_TileBg', color=CARD, radius=14, lp=LP(TS - 2 * RW, TS - 2 * RW, ha='HALIGN_CENTER', m=(0, RW, 0, 0))),
                    image('IMG_Cover', ROW_PICS[0], LP(TS - 2 * RW, TS - 2 * RW, ha='HALIGN_CENTER', m=(0, RW, 0, 0)), binding=b),
                    label('TXT_TileTitle', ' ', 'WIDGET_SUBHEADER_TEXT', LP(TS - 20, ha='HALIGN_LEFT', m=(10, TS - 2, 0, 0)), color=INK,
                          size=27, binding=bind_text(title), ellipsis=True),
                    label('TXT_TileSub', ' ', 'WIDGET_SUBHEADER_TEXT', LP(TS - 20, ha='HALIGN_LEFT', m=(10, TS + 34, 0, 0)), color=GRAY,
                          size=23, binding=bind_text(sub), ellipsis=True)]
            p = panel('TILE_R%d' % i, kids, LP(TS, TS + 72), binding=bind_if('Visible', icon, 0, op='GREATER'))
            _set_bool(p, 'Visible', False); out.append(p)
        # one button a line, Left / Right as on the volume bar: tiles as buttons in lines (navigables in a navigable) lost
        # the selector or their column, whatever the flags (five layouts tried on the PS5, 2026-12-26). Still there, and in
        # list_view too: the first Down into a list the selector was never in lands on no row, the next one does
        beh = [focusable(), selectable('PHONE_ROW_%d' % r), adjustable(event('TILE')),
               ITEM('uiFocusedScriptEventBehavior', V('Name', 'focus'), V('EventChannel', 'CELLPHONE'), V('HashParameter', 'PHONE_ROWF_%d' % r))]
        # (Left / Right only on this page: a line the selector left hidden would keep them on every other page)
        line = panel('LINE_Tiles%d' % r, [stack('ROW_Tiles%d' % r, out, LP(ha='HALIGN_LEFT'), horizontal=True, padding=G)], LP(CW, TS + 72), beh,
                     binding=merge(bind_if('Visible', ROW(r * NCOLS, 'icon'), 0, op='GREATER'),
                                   bind_if('BehaviorSet.Behaviors.adjust.Enabled', FPAGE(), LIBRARY)))
        _set_bool(line, 'Visible', False); lines.append(line)
    grid = stack('LIST_Tiles', lines, LP(CW, ha='HALIGN_CENTER', m=(0, 4, 0, 0)), padding=6,
                 behaviors=[nav(None), ITEM('uiSetFocusOnNavigableBehavior', V('Name', 'listFocus'))],
                 binding=bind('BehaviorSet.Behaviors.listFocus.FocusIndex', LIST_FOCUS()))
    return stack('STACK_Tiles', [grid], LP(), padding=0, binding=bind_if('Visible', STATE, TILES, op='GREATER_EQUAL'))


# ---- Settings ----
@app.page(SETTINGS)
def settings():
    def row(ev, text_, sub=None, toggle=None, sep=True, flag=False):
        h = 132 if sub else 104
        k = [rect('RECT_Hi', color=HILITE, lp=FILL(), binding=focus_binding()),
             label('TXT_Row', text_, 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_LEFT', va='VALIGN_TOP' if sub else 'VALIGN_CENTER',
                                                                 m=(36, 26 if sub else 0, 140, 0)), color=INK, size=34)]
        if sub: k.append(label('TXT_Sub', sub, 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_LEFT', va='VALIGN_BOTTOM', m=(36, 0, 140, 24)),
                               color=GRAY, size=26, ellipsis=True))
        if toggle: k.append(switch(ev, lambda: bind_alpha(FLAGS, fbits(toggle), default=0) if flag else bind_alpha(STATE, bits(toggle), default=0), on_color=RED,
                                   lp=LP(104, 60, ha='HALIGN_RIGHT', va='VALIGN_CENTER', m=(0, 0, 32, 0))))
        else: k.append(label('TXT_Chevron', '›', 'WIDGET_HEADER_TEXT', LP(ha='HALIGN_RIGHT', va='VALIGN_CENTER', m=(0, 0, 36, 0)),
                             color=DIM, size=52))
        if sep: k.append(rect('RECT_Sep', color=HILITE, lp=LP(h=3, va='VALIGN_BOTTOM', m=(36, 0, 0, 0))))
        return panel('BTN_' + ev, k, LP(h=h), [focusable(), selectable(event(ev))])
    def card(name, rows):
        return panel('PAN_' + name, [rect('RECT_Card', color=CARD, radius=28, lp=FILL()),
                                     stack('GRP_' + name, rows, LP(), padding=0, behaviors=[nav(None)])], LP(CW, ha='HALIGN_CENTER'))
    account = card('Account', [
        row('LOGIN', tr('Connect with YouTube', 'Conectar con YouTube'), sub=tr('Your playlists, likes and history', 'Tus playlists, me gusta e historial')),
        row('LOGOUT', tr('Sign out', 'Cerrar sesión'), sep=False),
    ])
    radio = card('Radio', [
        row('ENDLESS', tr('Endless radio', 'Radio sin fin'), sub=tr('Similar songs when the list ends', 'Temas parecidos al acabar la lista'),
            toggle=ENDLESS),
        row('NOTIFY', tr('Song notices', 'Avisos de canción'), sub=tr('The song\'s name on screen', 'El nombre del tema en pantalla'),
            toggle=NOTIFY),
        row('ADDNEXT', tr('Play picks next', 'Poner a continuación'),
            sub=tr('A song you pick plays after the current one', 'El tema que elijas suena después del actual'), toggle=ADDNEXT, sep=False, flag=True),
    ])
    # the radio's web page: a QR code to open it from a phone (row 0's picture: app.c paints the code there on this
    # page) and its address on this console (TEXT 7)
    QS, TW_ = 236, CW - 236 - 3 * 28
    web = panel('PAN_Web', [
        rect('RECT_Card', color=CARD, radius=28, lp=FILL()),
        rect('RECT_QrBg', color=INK, radius=16, lp=LP(QS, QS, ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(28, 0, 0, 0))),
        image('IMG_Qr', ROW_PICS[0], LP(QS - 20, QS - 20, ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(38, 0, 0, 0))),
        stack('STACK_WebText', [
            label('TXT_WebTitle', tr('Set it up from your phone', 'Configúrala desde el móvil'), 'WIDGET_HEADER_TEXT', LP(TW_, ha='HALIGN_LEFT'),
                  color=INK, size=32, wrap=True),
            label('TXT_WebSub', tr('Scan the code or open:', 'Escanea el código o abre:'), 'WIDGET_SUBHEADER_TEXT',
                  LP(TW_, ha='HALIGN_LEFT', m=(0, 14, 0, 0)), color=GRAY, size=26, wrap=True),
            label('TXT_WebUrl', ' ', 'WIDGET_SUBHEADER_TEXT', LP(TW_, ha='HALIGN_LEFT', m=(0, 6, 0, 0)), color=INK, size=30,
                  binding=bind_text(TEXT(7)))], LP(TW_, ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(QS + 56, 0, 0, 0)), padding=0),
    ], LP(CW, QS + 44, ha='HALIGN_CENTER', m=(0, 0, 0, 24)))
    return stack('STACK_SettingsPage', [
        heading('SEC_Account', tr('YouTube account', 'Cuenta de YouTube'), top=20, size=32, color=GRAY),
        account, note('TXT_Account', 6, top=12, size=28, color=RED),
        heading('SEC_Radio', 'Radio', size=32, color=GRAY), radio,
        heading('SEC_Web', tr('Web page', 'Página web'), size=32, color=GRAY), web,
    ], LP(), padding=0)


if __name__ == '__main__':
    app.main()

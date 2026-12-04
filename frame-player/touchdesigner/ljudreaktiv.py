# Ljudreaktivt nätverk för TouchDesigner
# ------------------------------------------------------------
# Bygger ett komplett nätverk som reagerar på mikrofonen:
#   bas      -> ringens storlek + feedback-zoom + ljusstyrka
#   mellan   -> färgskifte
#   diskant  -> rotation + brusdetaljer
#
# KÖR SÅ HÄR
#   1. Öppna TouchDesigner (nytt projekt går bra).
#   2. Öppna Textport: Dialogs -> Textport and DATs  (Alt/Option+T)
#   3. Klistra in raden nedan och tryck Enter:
#        exec(open('/Users/linuseklund/Desktop/SAMSUNG APP/ljudreaktiv.py').read())
#   4. Gå in i komponenten /project1/ljudreaktiv (dubbelklicka) för att se nätverket.
#   5. Justera känsligheten i  /project1/ljudreaktiv/kanslighet  (Constant CHOP).
#   6. Helskärm till TV:n: välj  /project1/ljudreaktiv/fonster  och tryck "Open"
#      (eller kör: op('/project1/ljudreaktiv/fonster').par.winopen.pulse() i Textport).
#
# Skriptet kan köras flera gånger – det ersätter den gamla versionen.
# ------------------------------------------------------------

BREDD, HOJD = 1920, 1080          # byt till 3840, 2160 för 4K
NAMN = 'ljudreaktiv'

parent_comp = op('/project1') or root
gammal = parent_comp.op(NAMN)
if gammal:
    gammal.destroy()

base = parent_comp.create(baseCOMP, NAMN)
base.nodeX, base.nodeY = 0, -400
saknade = []


def setp(o, namn, varde=None, expr=None):
    """Sätter en parameter om den finns (tål skillnader mellan TD-versioner).
    namn kan vara en lista med alternativa parameternamn."""
    namnlista = namn if isinstance(namn, (list, tuple)) else [namn]
    p = None
    for n in namnlista:
        p = getattr(o.par, n, None)
        if p is not None:
            break
    if p is None:
        saknade.append('%s.%s' % (o.name, namnlista[0]))
        return
    if expr is not None:
        p.expr = expr
    else:
        try:
            p.val = varde
        except Exception:
            saknade.append('%s.%s=%r' % (o.name, namn, varde))


def ny(typ, namn, x, y, inn=None):
    o = base.create(typ, namn)
    o.nodeX, o.nodeY = x, y
    if inn is not None:
        for i, src in enumerate(inn if isinstance(inn, (list, tuple)) else [inn]):
            o.inputConnectors[i].connect(src)
    return o


def upplosning(top):
    setp(top, 'outputresolution', 'custom')
    setp(top, 'resolutionw', BREDD)
    setp(top, 'resolutionh', HOJD)


# ============ LJUD ============
mic = ny(audiodeviceinCHOP, 'mic', -1400, 400)
setp(mic, 'active', True)

kansl = ny(constantCHOP, 'kanslighet', -1400, 150)
setp(kansl, 'name0', 'gain')
setp(kansl, 'value0', 6.0)       # höj om bilden reagerar för lite

band = {
    #  namn       filtertyp   frekvens  efterklang (lag ned, s)
    'bas':     ('lowpass',   150,   0.25),
    'mellan':  ('bandpass',  1000,  0.4),
    'diskant': ('highpass',  4000,  0.3),
}

y = 500
for namn, (ftyp, freq, lag_ned) in band.items():
    flt = ny(audiofilterCHOP, namn + '_filter', -1150, y, mic)
    setp(flt, 'filter', ftyp)
    setp(flt, ['cutoff', 'cutofffrequency', 'freq'], freq)

    ana = ny(analyzeCHOP, namn + '_rms', -950, y, flt)
    setp(ana, 'function', 'rmspower')

    mth = ny(mathCHOP, namn + '_gain', -750, y, ana)
    setp(mth, 'chanop', 'max')    # slå ihop vänster/höger
    setp(mth, 'gain', expr="op('kanslighet')['gain']")

    lim = ny(limitCHOP, namn + '_limit', -550, y, mth)
    setp(lim, 'type', 'clamp')
    setp(lim, 'min', 0)
    setp(lim, 'max', 1)

    lag = ny(lagCHOP, namn + '_lag', -350, y, lim)
    setp(lag, 'lag1', 0.02)       # snabb attack
    setp(lag, 'lag2', lag_ned)    # mjuk avklingning

    ut = ny(nullCHOP, namn, -150, y, lag)
    ut.viewer = True
    y -= 160

B = "op('bas')[0]"
M = "op('mellan')[0]"
D = "op('diskant')[0]"

# ============ BILD ============
brus = ny(noiseTOP, 'brus', -1150, -400)
upplosning(brus)
setp(brus, 'mono', False)
setp(brus, 'period', 2.5)
setp(brus, 'harmon', expr='2 + int(%s * 4)' % D)
setp(brus, 'amp', expr='0.35 + %s * 0.6' % B)
setp(brus, 'tz', expr='absTime.seconds * 0.15')

ring = ny(circleTOP, 'ring', -1150, -650)
upplosning(ring)
setp(ring, 'radiusx', expr='0.12 + %s * 0.25' % B)
setp(ring, 'radiusy', expr='0.12 + %s * 0.25' % B)
setp(ring, 'softness', 0.03)
setp(ring, 'borderwidth', expr='0.004 + %s * 0.02' % B)
setp(ring, 'fillalpha', 0)
setp(ring, 'bgalpha', 0)

kalla = ny(compositeTOP, 'kalla', -900, -500, [brus, ring])
setp(kalla, 'operand', 'add')

# Feedback-slinga: tidigare bild zoomas/roteras och tonas ut.
fb = ny(feedbackTOP, 'feedback', -650, -750, kalla)
zoom = ny(transformTOP, 'zoom', -450, -750, fb)
setp(zoom, 'sx', expr='1.005 + %s * 0.04' % B)
setp(zoom, 'sy', expr='1.005 + %s * 0.04' % B)
setp(zoom, 'rotate', expr='%s * 3' % D)
setp(zoom, 'extend', 'zero')
fade = ny(levelTOP, 'fade', -250, -750, zoom)
setp(fade, 'opacity', 0.9)

mix = ny(compositeTOP, 'mix', -650, -500, [kalla, fade])
setp(mix, 'operand', 'add')
setp(fb, 'top', mix.path)

farg = ny(hsvadjustTOP, 'farg', -400, -500, mix)
setp(farg, 'hueoffset', expr='(absTime.seconds * 0.02 + %s * 0.5) %% 1' % M)
setp(farg, 'saturationmult', 1.3)

niva = ny(levelTOP, 'niva', -200, -500, farg)
setp(niva, 'brightness1', expr='0.85 + %s * 0.6' % B)
setp(niva, 'gamma1', 1.1)

ut = ny(nullTOP, 'OUT', 0, -500, niva)
ut.viewer = True

# ============ FÖNSTER (helskärm till TV) ============
fonster = ny(windowCOMP, 'fonster', 0, -750)
setp(fonster, 'winop', ut.path)
setp(fonster, 'winw', BREDD)
setp(fonster, 'winh', HOJD)
setp(fonster, 'borders', False)
setp(fonster, 'justifyoffsetto', 'center')
setp(fonster, 'size', 'fill')
setp(fonster, 'monitor', 1)       # 0 = Macens skärm, 1 = TV via HDMI/AirPlay

# Visa utgången i komponentens ruta i nätverket
setp(base, 'opviewer', ut.path)
base.viewer = True

print('\n✔ Ljudreaktivt nätverk byggt i', base.path)
print('  Gå in i komponenten för att se det. Känslighet: %s/kanslighet' % base.path)
print('  Helskärm: op(%r).par.winopen.pulse()' % fonster.path)
if saknade:
    print('  (Parametrar som inte fanns i din TD-version och hoppades över: %s)' % ', '.join(saknade))

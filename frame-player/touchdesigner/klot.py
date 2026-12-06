# "Klot" – ljudreaktivt, mjukt klot för TouchDesigner
# ------------------------------------------------------------
# Inspirerat av skärminspelningen: ett mjukt, halvgenomskinligt klot mot vit bakgrund –
# ytterst en mjölkig gloria, sedan ett mörkt rosa/vinrött skal och i mitten glödande
# rosa/vita bubblor som rör sig om varandra.
#
#   bas      -> klotet pulserar, bubblorna växer och lyser upp
#   mellan   -> bubblorna rör sig fortare, skuggan i skalet vandrar
#   diskant  -> vit gnistrande kant på bubblorna + glöd
#
# KÖR SÅ HÄR
#   1. Lägg låten (helst .wav eller .mp3) i mappen SAMSUNG APP på skrivbordet och skriv
#      in filnamnet i LAT nedan (eller ändra sökvägen).
#   2. Öppna TouchDesigner (nytt projekt går bra).
#   3. Öppna Textport: Dialogs -> Textport and DATs  (Alt/Option+T)
#   4. Klistra in raden nedan och tryck Enter:
#        exec(open('/Users/linuseklund/Desktop/SAMSUNG APP/klot.py').read())
#   5. Dubbelklicka på /project1/klot för att se nätverket. Låten spelas direkt.
#
# SPELA IN FILMEN (lika lång som låten)
#   Kör i Textport:   op('/project1/klot/spela_in').run()
#   Låten startas om från början och allt spelas in till  SAMSUNG APP/klot.mov.
#   Inspelningen stoppas automatiskt när låten är slut.
#   Tips: stäng av "Realtime" (knappen uppe i TD:s verktygsrad) under inspelningen så
#   tappas inga bildrutor, även om datorn inte hinner rendera i realtid.
#   Obs! Gratisversionen av TouchDesigner (Non-Commercial) begränsar upplösningen till
#   1280×1280 – för 1920×1080 eller 4K behövs en betald licens.
#
# Skriptet kan köras flera gånger – det ersätter den gamla versionen.
# ------------------------------------------------------------

BREDD, HOJD = 1920, 1080          # 3840, 2160 för 4K
MAPP = '/Users/linuseklund/Desktop/SAMSUNG APP/'
LAT = MAPP + '1-04_Always_Something_Better.m4a'
LAT_LANGD = 370                   # sekunder (används för att stoppa inspelningen)
UT_FIL = MAPP + 'klot.mov'
NAMN = 'klot'
S = HOJD / 1080.0                 # skalfaktor för pixelmått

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
        return False
    if expr is not None:
        p.expr = expr
    else:
        try:
            p.val = varde
        except Exception:
            saknade.append('%s.%s=%r' % (o.name, namnlista[0], varde))
            return False
    return True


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


def cirkel(namn, x, y, radie, farg, alfa=1.0, cx='0', cy='0', radie_expr=None):
    """Cirkel med genomskinlig bakgrund. radie/cx/cy i pixlar (vid 1080p), som uttryck."""
    c = ny(circleTOP, namn, x, y)
    upplosning(c)
    pix = setp(c, 'units', 'pixels')
    k = S if pix else S / HOJD          # utan 'units' räknas det som andel av höjden
    r_expr = radie_expr or str(radie)
    for p in ('radiusx', 'radiusy'):
        setp(c, p, expr='(%s) * %r' % (r_expr, k))
    setp(c, 'centerx', expr='(%s) * %r' % (cx, k))
    setp(c, 'centery', expr='(%s) * %r' % (cy, k))
    for i, kanal in enumerate('rgb'):
        setp(c, ['fillcolor' + kanal, 'fill' + kanal], farg[i])
    setp(c, 'fillalpha', alfa)
    setp(c, 'bgalpha', 0)
    setp(c, 'borderwidth', 0)
    setp(c, 'softness', 0)
    return c


def blur(namn, x, y, inn, storlek):
    b = ny(blurTOP, namn, x, y, inn)
    setp(b, 'size', storlek * S)
    setp(b, 'extend', 'zero')
    return b


def over(namn, x, y, topp, botten):
    return ny(overTOP, namn, x, y, [topp, botten])


# ============ LJUD ============
lat = ny(audiofileinCHOP, 'lat', -1600, 500)
setp(lat, 'file', LAT)
setp(lat, 'play', True)
setp(lat, 'repeat', 'off')
hor = ny(audiodeviceoutCHOP, 'hogtalare', -1400, 650, lat)
setp(hor, 'active', True)

kansl = ny(constantCHOP, 'kanslighet', -1600, 250)
setp(kansl, 'name0', 'gain')
setp(kansl, 'value0', 6.0)       # höj om bilden reagerar för lite

band = {
    #  namn       filtertyp   frekvens  efterklang (lag ned, s)
    'bas':     ('lowpass',   150,   0.35),
    'mellan':  ('bandpass',  1000,  0.6),
    'diskant': ('highpass',  4000,  0.25),
}
y = 500
for namn, (ftyp, freq, lag_ned) in band.items():
    flt = ny(audiofilterCHOP, namn + '_filter', -1350, y, lat)
    setp(flt, 'filter', ftyp)
    setp(flt, ['cutoff', 'cutofffrequency', 'freq'], freq)
    ana = ny(analyzeCHOP, namn + '_rms', -1150, y, flt)
    setp(ana, 'function', 'rmspower')
    mth = ny(mathCHOP, namn + '_gain', -950, y, ana)
    setp(mth, 'chanop', 'max')
    setp(mth, 'gain', expr="op('kanslighet')['gain']")
    lim = ny(limitCHOP, namn + '_limit', -750, y, mth)
    setp(lim, 'type', 'clamp')
    setp(lim, 'min', 0)
    setp(lim, 'max', 1)
    lag = ny(lagCHOP, namn + '_lag', -550, y, lim)
    setp(lag, 'lag1', 0.03)
    setp(lag, 'lag2', lag_ned)
    ut = ny(nullCHOP, namn, -350, y, lag)
    ut.viewer = True
    y -= 160

# Mellanregistret driver bubblornas egen "klocka" så att de rör sig fortare när det spelar.
fart = ny(mathCHOP, 'fart', -150, 340, base.op('mellan'))
setp(fart, 'gain', 1.4)
setp(fart, 'postoff', 0.25)       # grundfart + musik
tid = ny(speedCHOP, 'tid', 50, 340, fart)
ny(nullCHOP, 'klocka', 250, 340, tid)

B = "op('bas')[0]"
M = "op('mellan')[0]"
D = "op('diskant')[0]"
T = "op('klocka')[0]"
A = "absTime.seconds"

# ============ BILD ============
X0 = -1600
# 1) Mjölkig gloria ytterst.
gloria = cirkel('gloria', X0, -300, 0, (0.90, 0.88, 0.90), 0.95,
                radie_expr='330 + 12 * %s' % B)
gloria_b = blur('gloria_blur', X0 + 200, -300, gloria, 45)

# 2) Vinrött skal (mjuk gradient mot mitten).
skal = cirkel('skal', X0, -480, 0, (0.62, 0.24, 0.33), 1.0, radie_expr='258 + 10 * %s' % B)
skal_b = blur('skal_blur', X0 + 200, -480, skal, 70)

# 3) Mörk skugga i skalet som långsamt vandrar runt.
skugga = cirkel('skugga', X0, -660, 0, (0.30, 0.10, 0.16), 0.85, radie_expr='190',
                cx='60 * cos(%s * 0.25 + %s * 0.6)' % (A, T),
                cy='70 * sin(%s * 0.21 + %s * 0.5)' % (A, T))
skugga_b = blur('skugga_blur', X0 + 200, -660, skugga, 80)

# 4) Ljus rosa kärna.
karna = cirkel('karna', X0, -840, 0, (0.93, 0.60, 0.63), 0.95, radie_expr='120 + 25 * %s' % B)
karna_b = blur('karna_blur', X0 + 200, -840, karna, 45)

lager = over('skal_over_gloria', X0 + 450, -400, skal_b, gloria_b)
lager = over('skugga_over', X0 + 650, -500, skugga_b, lager)
lager = over('karna_over', X0 + 850, -600, karna_b, lager)

# 5) Bubblor i mitten: rosa/vita, rör sig om varandra, växer på basen.
bubbel_farger = [
    (1.00, 0.94, 0.93), (0.98, 0.66, 0.70), (0.95, 0.52, 0.58),
    (1.00, 0.80, 0.78), (0.90, 0.45, 0.52), (1.00, 0.90, 0.88),
]
bubblor = None
for i, farg in enumerate(bubbel_farger):
    w1, w2 = 0.31 + 0.07 * i, 0.23 + 0.05 * i
    ph = i * 1.7
    r = 34 + 7 * (i % 3)
    c = cirkel('bubbla%d' % i, X0, -1050 - 150 * i, 0, farg, 0.9,
               radie_expr='%d + 18 * %s' % (r, B),
               cx='62 * sin(%s * %r + %r) + 25 * sin(%s * %r)' % (T, w1, ph, A, 0.13 + 0.02 * i),
               cy='55 * cos(%s * %r + %r) + 20 * cos(%s * %r)' % (T, w2, ph * 1.3, A, 0.11 + 0.03 * i))
    # vit kant som gnistrar med diskanten
    setp(c, 'borderwidth', expr='(1.5 + 5 * %s) * %r' % (D, S))
    for kanal in 'rgb':
        setp(c, ['bordercolor' + kanal, 'border' + kanal], 1.0)
    setp(c, 'borderalpha', expr='0.35 + 0.65 * %s' % D)
    setp(c, 'softness', 2 * S)
    if bubblor is None:
        bubblor = c
    else:
        bubblor = over('bubblor%d' % i, X0 + 250, -1050 - 150 * i, c, bubblor)
bubblor_b = blur('bubblor_mjuk', X0 + 450, -1100, bubblor, 6)

glod = blur('glod', X0 + 650, -1250, bubblor_b, 35)
glod_niva = ny(levelTOP, 'glod_niva', X0 + 850, -1250, glod)
setp(glod_niva, 'opacity', expr='0.5 + 0.8 * %s + 0.4 * %s' % (B, D))

klot = over('bubblor_over', X0 + 1050, -700, bubblor_b, lager)
klot = ny(compositeTOP, 'med_glod', X0 + 1250, -800, [klot, glod_niva])
setp(klot, 'operand', 'screen')

# Hela klotet pulserar och vickar lite.
form = ny(transformTOP, 'puls', X0 + 1450, -800, klot)
setp(form, 'sx', expr='1 + 0.035 * %s + 0.015 * sin(%s * 0.7)' % (B, A))
setp(form, 'sy', expr='1 + 0.035 * %s + 0.015 * cos(%s * 0.6)' % (B, A))
setp(form, 'rotate', expr='%s * 4 %% 360' % A)
setp(form, 'extend', 'zero')

# Vit bakgrund.
vit = ny(constantTOP, 'vit', X0 + 1450, -1050)
upplosning(vit)
for kanal in 'rgb':
    setp(vit, 'color' + kanal, 1.0)
setp(vit, ['alpha', 'colora'], 1.0)

bild = over('klot_pa_vitt', X0 + 1650, -900, form, vit)
ut = ny(nullTOP, 'OUT', X0 + 1850, -900, bild)
ut.viewer = True

# ============ INSPELNING ============
inspelning = ny(moviefileoutTOP, 'inspelning', X0 + 2050, -900, ut)
setp(inspelning, 'file', UT_FIL)
setp(inspelning, 'type', 'movie')
setp(inspelning, ['audiochop', 'audio'], lat.path)
setp(inspelning, 'record', False)

spela_in = base.create(textDAT, 'spela_in')
spela_in.nodeX, spela_in.nodeY = X0 + 2050, -1150
spela_in.text = (
    "lat = op('lat')\n"
    "ins = op('inspelning')\n"
    "lat.par.cuepulse.pulse()\n"
    "lat.par.play = True\n"
    "ins.par.record = True\n"
    "run(\"op('%s').par.record = False\", delayFrames=int(%d * me.time.rate))\n"
    "print('Spelar in till', ins.par.file.eval(), '– stoppar automatiskt efter %d s')\n"
    % (inspelning.path, LAT_LANGD, LAT_LANGD))

# ============ FÖNSTER (helskärm till TV) ============
fonster = ny(windowCOMP, 'fonster', X0 + 2050, -650)
setp(fonster, 'winop', ut.path)
setp(fonster, 'winw', BREDD)
setp(fonster, 'winh', HOJD)
setp(fonster, 'borders', False)
setp(fonster, 'justifyoffsetto', 'center')
setp(fonster, 'size', 'fill')
setp(fonster, 'monitor', 1)       # 0 = Macens skärm, 1 = TV via HDMI/AirPlay

setp(base, 'opviewer', ut.path)
base.viewer = True

print('\n✔ Klotet byggt i', base.path)
print('  Låt:', LAT)
print('  Spela in filmen: op(%r).run()' % spela_in.path)
print('  Helskärm: op(%r).par.winopen.pulse()' % fonster.path)
if saknade:
    print('  (Parametrar som inte fanns i din TD-version och hoppades över: %s)' % ', '.join(saknade))

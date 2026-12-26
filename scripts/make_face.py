#!/usr/bin/env python3
"""Builds the pedal face (bundle/crypta.lv2/modgui and modgui.ttl) from Crypta's own artwork.

The original draws each knob as a still sprite with its inner disc turning on top, so that the
lighting stays put. The same is done here: everything that never moves goes into one background
image, and only the discs, levers and needles are elements that mod-ui or the face script moves.

Needs Pillow and numpy."""
import json
import os

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

from parameters import PARAMETERS

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
ART = os.path.join(ROOT, 'artwork')
BUNDLE = os.path.join(ROOT, 'bundle', 'crypta.lv2')
OUT = os.path.join(BUNDLE, 'modgui')
URI = 'urn:mod-cookbook:crypta'

SCALE = 0.9                             # artwork units -> CSS pixels
DETAIL = 1.5                            # image pixels per CSS pixel
LEFT, TOP, RIGHT, BOTTOM = 66, 68, 1198, 782    # the plate within its picture
CORNER = 54

# Centre and radius of the brushed face within each knob's picture, measured. The layout file's
# centre is that of knob and shadow together, and a disc turned around it wobbles.
FACES = {'knob': (73.8, 76.3, 40.0), 'selector': (88.0, 125.0, 32.0)}

GOLD = {'wordmark': ((217, 174, 98), 0.94), 'caption': ((201, 160, 90), 0.80),
        'section': ((201, 160, 90), 0.95), 'control': ((205, 165, 98), 0.95)}

layout = json.load(open(os.path.join(ART, 'layout-manifest.json')))
sprites = layout['sprites']
names = {p.symbol: p.name for p in PARAMETERS}


# The noise gate's row, drawn in to make room for its needle.
GATE_ROW = {'gateThreshold': 150, 'gateRatio': 214, 'gateAttack': 278, 'gateRelease': 342, 'gateEnabled': 392}

# The slots the tubes sit behind: their centres, and where they start and end.
VENTS = {'left': ((159, 185, 211, 236, 261, 286), 498, 676), 'right': ((977, 1002, 1027, 1052, 1078, 1103), 499, 677)}
VENT_MARGIN = 14                        # how far around the slots the light may spill

# Who made the port, in the free corner under the right-hand tubes. The logo goes to the left of the words,
# scaled to fit its box, and the two are centred together. It is near-black, so it's drawn in the lettering's gold.
CREDIT = ('PORTED BY', 'HLG AUDIO LABS')
CREDIT_CENTRE = (1040, 724)
CREDIT_LOGO = 'hlg_logo.png'
CREDIT_LOGO_BOX = (64, 40)
CREDIT_GAP = 10

# Crypta had these two needles before its photoreal plate, and its engine still measures them.
REDUCTION_METERS = [
    {'id': 'meterGate', 'type': 'vu', 'label': 'GATE', 'cx': 447, 'cy': 350, 'size': 70, 'label_y': 397},
    {'id': 'meterComp', 'type': 'vu', 'label': 'COMP', 'cx': 1080, 'cy': 350, 'size': 84, 'label_y': 404},
]


def adjust_layout():
    """Moves lettering that collides on the original: the input meter's label with NOISE GATE, and
    the mid and high rows' labels with the vents. Then makes room for what the port adds."""
    for control in layout['controls']:
        control['cx'] = GATE_ROW.get(control['id'], control['cx'])
        if control['id'] == 'irEnabled':
            control['cy'] = 708
        control['label_y'] = control['cy'] + control['size'] / 2 + 13
        if control['type'] == 'vu':
            control['label_y'] = control['cy'] - control['size'] / 2 - 12
        if control['cy'] == 468:
            control['cy'] = 463
            control['label_y'] = 498
    layout['controls'] += REDUCTION_METERS


def art(name):
    return Image.open(os.path.join(ART, name)).convert('RGBA')


def css(x):
    """Whole pixels, because mod-ui rounds element sizes."""
    return int(round(x * SCALE))


class Plate:
    def __init__(self):
        self.k = SCALE * DETAIL
        size = (css(RIGHT - LEFT), css(BOTTOM - TOP))
        self.size = size
        self.image = art('plate_crypta.png').crop((LEFT, TOP, RIGHT, BOTTOM)).resize(
            (int(size[0] * DETAIL), int(size[1] * DETAIL)), Image.LANCZOS)

    def at(self, x, y):
        return (x - LEFT) * self.k, (y - TOP) * self.k

    def sprite(self, image, x, y, anchor, scale):
        scaled = image.resize([max(1, round(v * scale * self.k)) for v in image.size], Image.LANCZOS)
        px, py = self.at(x, y)
        self.image.alpha_composite(scaled, (round(px - anchor[0] * scale * self.k),
                                            round(py - anchor[1] * scale * self.k)))

    def text_width(self, text, em, spacing, weight):
        font = ImageFont.truetype(os.path.join(ROOT, 'fonts', 'EBGaramond-%s.ttf' % weight), em * self.k)
        return sum(font.getlength(c) for c in text) / self.k + spacing * em * (len(text) - 1)

    def text(self, text, x, y, em, spacing, weight, style):
        """Letterspaced, centred on its capitals, with a soft shadow just below."""
        font = ImageFont.truetype(os.path.join(ROOT, 'fonts', 'EBGaramond-%s.ttf' % weight), em * self.k)
        gap = spacing * em * self.k
        width = sum(font.getlength(c) for c in text) + gap * (len(text) - 1)
        cx, cy = self.at(x, y)
        baseline = cy + 0.325 * em * self.k
        mask = Image.new('L', self.image.size, 0)
        draw = ImageDraw.Draw(mask)
        left = cx - width / 2
        for c in text:
            draw.text((left, baseline), c, font=font, fill=255, anchor='ls')
            left += font.getlength(c) + gap
        (colour, alpha) = GOLD[style]
        for ink, strength, drop in (((0, 0, 0), 0.6, round(self.k)), (colour, alpha, 0)):
            layer = Image.new('RGBA', self.image.size, ink + (0,))
            layer.putalpha(ImageChops.offset(mask, 0, drop).point(lambda v: int(v * strength)))
            self.image.alpha_composite(layer)

    def rule(self, rule):
        layer = Image.new('RGBA', self.image.size, (0, 0, 0, 0))
        draw = ImageDraw.Draw(layer)
        for ink, shift in (((201, 160, 90, 89), 1), ((16, 16, 14, 204), 0)):
            draw.line([self.at(rule['x1'] + shift, rule['y1']), self.at(rule['x2'] + shift, rule['y2'])],
                      fill=ink, width=max(1, round(self.k)))
        self.image.alpha_composite(layer)


def credit(plate):
    lines = [(CREDIT[0], 8.2, 0.24, 'caption'), (CREDIT[1], 10.6, 0.14, 'section')]
    words = max(plate.text_width(text, em, spacing, 'SemiBold') for text, em, spacing, _ in lines)
    x, y = CREDIT_CENTRE
    shape = art(CREDIT_LOGO).getchannel('A')
    colour, strength = GOLD['section']
    logo = Image.new('RGBA', shape.size, colour + (0,))
    logo.putalpha(shape.point(lambda v: int(v * strength)))
    scale = min(CREDIT_LOGO_BOX[0] / logo.width, CREDIT_LOGO_BOX[1] / logo.height)
    width = logo.width * scale
    left = x - (width + CREDIT_GAP + words) / 2
    plate.sprite(logo, left + width / 2, y, (logo.width / 2, logo.height / 2), scale)
    x = left + width + CREDIT_GAP + words / 2
    for (text, em, spacing, style), drop in zip(lines, (-8, 7)):
        plate.text(text, x, y + drop, em, spacing, 'SemiBold', style)


def disc(sprite, face):
    """The part of a knob that turns, with a feathered edge that melts into the still part."""
    cx, cy, radius = face
    half = int(np.ceil(radius)) + 1
    size = 4 * half                     # twice the original's pixels, for a smooth edge
    crop = sprite.transform((size, size), Image.AFFINE, (0.5, 0, cx - half, 0, 0.5, cy - half), Image.BICUBIC)
    pixels = np.array(crop).astype(np.float32)
    y, x = (np.mgrid[0:size, 0:size] + 0.5) / 2 - half
    pixels[..., 3] *= np.clip((radius - np.hypot(x, y)) / (0.12 * radius), 0, 1)
    return Image.fromarray(pixels.astype(np.uint8)), half


def soften(values, radius):
    """Gaussian blur in floating point: Pillow's works in 256 steps, which shows as rings in faint light."""
    reach = int(3 * radius) + 1
    kernel = np.exp(-0.5 * (np.arange(-reach, reach + 1) / radius) ** 2)
    kernel /= kernel.sum()
    for axis in (0, 1):
        values = np.apply_along_axis(np.convolve, axis, np.pad(values, reach), kernel, 'same')[reach:-reach, reach:-reach]
    return values


def tube_glow(plate, slots, top, bottom):
    """Dims the tubes on the plate to their idle state and returns the light that a loud note adds,
    as a picture to fade in over them, with its box in artwork units."""
    left, right = slots[0] - 8 - VENT_MARGIN, slots[-1] + 8 + VENT_MARGIN
    box = (left, top - VENT_MARGIN, right, bottom + VENT_MARGIN)
    corner = [round(v) for v in plate.at(box[0], box[1])]
    end = [round(v) for v in plate.at(box[2], box[3])]
    area = plate.image.crop(corner + end).convert('RGB')

    openings = Image.new('L', area.size, 0)
    draw = ImageDraw.Draw(openings)
    for x in slots:
        a, b = plate.at(x - 8, top), plate.at(x + 8, bottom)
        draw.rounded_rectangle([a[0] - corner[0], a[1] - corner[1], b[0] - corner[0], b[1] - corner[1]],
                               radius=8 * plate.k, fill=255)
    inside = np.asarray(openings.filter(ImageFilter.GaussianBlur(plate.k))).astype(np.float32) / 255

    # What glows is what is already orange.
    pixels = np.asarray(area).astype(np.float32) / 255
    heat = np.clip(pixels[..., 0] - pixels[..., 2], 0, 1) * inside
    light = (1.1 * soften(heat, plate.k) + 0.8 * soften(heat, 3 * plate.k) + 0.9 * soften(heat, 10 * plate.k)) * (0.35 + 0.65 * inside)

    # Fade to nothing before the edge of the picture.
    y, x = np.mgrid[0:area.height, 0:area.width]
    edge = np.minimum(np.minimum(x, area.width - 1 - x), np.minimum(y, area.height - 1 - y)) / (VENT_MARGIN * plate.k)
    light *= np.clip(edge, 0, 1)

    alpha = np.clip(light, 0, 0.92)
    glow = np.stack([np.full_like(light, 255), 70 + 110 * np.clip(light, 0, 1.4) / 1.4,
                     10 + 90 * np.clip(light - 0.7, 0, 1), 255 * alpha], axis=-1).astype(np.uint8)

    idle = (pixels * (1 - 0.45 * inside[..., None]) * 255).astype(np.uint8)
    plate.image.paste(Image.fromarray(idle), corner)
    return Image.fromarray(glow), box


def lever_strip(sprite, width):
    """off | on. As in the original, off is the lever-up picture upside down and a little darker."""
    height = round(width * sprite.height / sprite.width)
    up = sprite.resize((width, height), Image.LANCZOS)
    down = np.array(up.transpose(Image.FLIP_TOP_BOTTOM)).astype(np.float32)
    down[..., :3] *= 0.82
    return Image.fromarray(down.astype(np.uint8)), up


def save_png(image, name):
    image.quantize(256, method=Image.FASTOCTREE).save(os.path.join(OUT, name), optimize=True)


def main():
    os.makedirs(OUT, exist_ok=True)
    adjust_layout()
    plate = Plate()
    knob, selector, vu = art('sprite_knob.png'), art('sprite_selector.png'), art('sprite_vu_dial.png')
    elements, rules = [], []

    def place(name, x, y, width, height):
        rules.append('.crypta{{{cns}}} .%s { left: %gpx; top: %gpx; width: %dpx; height: %dpx; }' % (
            name, round((x - LEFT) * SCALE - width / 2, 1), round((y - TOP) * SCALE - height / 2, 1), width, height))

    for rule in layout['rules']:
        plate.rule(rule)

    for side, (slots, top, bottom) in VENTS.items():
        glow, box = tube_glow(plate, slots, top, bottom)
        glow.save(os.path.join(OUT, 'glow-%s.png' % side), optimize=True)     # all its colours: few would show as rings
        place('crypta-glow-' + side, (box[0] + box[2]) / 2, (box[1] + box[3]) / 2, css(box[2] - box[0]), css(box[3] - box[1]))
        rules.append('.crypta{{{cns}}} .crypta-glow-%s { background-image: url(/resources/glow-%s.png{{{ns}}}); }' % (side, side))
        elements.append('<div class="crypta-glow crypta-glow-%s"></div>' % side)

    hit = 40                            # levers are small, so their touch area is larger
    for control in layout['controls']:
        kind, symbol = control['type'], control['id']
        x, y, size = control['cx'], control['cy'], control['size']
        name = 'crypta-' + symbol.lower()
        port = 'mod-role="input-control-port" mod-port-symbol="%s"' % symbol

        if kind in ('knob', 'selector'):
            image, face = knob if kind == 'knob' else selector, FACES[kind]
            scale = size / (2.0 * sprites[kind]['knobRadius'])
            plate.sprite(image, x, y, face[:2], scale)
            width = 2 * round(disc(image, face)[1] * scale * SCALE)
            place(name, x, y, width, width)
            elements.append('<div class="crypta-%s %s" title="%s" mod-widget-rotation="%d" %s></div>' % (
                kind, name, names[symbol], control['sweep'], port))
            if kind == 'selector':
                # A click picks the position under it, from three zones across knob and marks.
                options = next(p.options for p in PARAMETERS if p.symbol == symbol)
                zone = css(1.6 * size)
                for i, option in enumerate(options):
                    zone_x = x + (i - 1) * zone / SCALE / len(options)
                    place('%s-%d' % (name, i), zone_x, y - 0.25 * size, zone // len(options) + 1, zone)
                    elements.append('<div class="crypta-zone %s-%d" title="%s: %s" crypta-pick="%s" crypta-value="%d"></div>'
                                    % (name, i, names[symbol], option, symbol, i))
        elif kind == 'toggle':
            place(name, x, y, hit, hit)
            role = 'mod-role="bypass"' if symbol == 'bypass' else 'mod-widget="switch" ' + port
            elements.append('<div class="crypta-lever %s" title="%s" %s></div>' % (
                name, names.get(symbol, 'Bypass'), role))
        else:
            info = sprites['vu']
            scale = size / info['contentDiameter']
            plate.sprite(vu, x, y, (vu.width / 2, vu.height / 2), scale)
            width = css(vu.width * scale)
            place(name, x, y, width, width)
            elements.append('<div class="crypta-vu %s"><div class="crypta-needle crypta-shadow"></div>'
                            '<div class="crypta-needle"></div></div>' % name)
            pivot, length = info['pivotYFrac'], info['needleLengthFrac']
            rules.append('.crypta{{{cns}}} .%s .crypta-needle { left: %.1fpx; top: %.1fpx; width: %.1fpx; height: %.1fpx; }' % (
                name, width * (info['pivotXFrac'] - 0.012), width * (pivot - length), width * 0.024, width * length * 1.12))

    # The cabinet's name, between its two controls, and the list that opens above it.
    place('crypta-cabinet', 905, 657, css(108), css(24))
    place('crypta-cabinets', 1005, 510, css(330), css(262))
    names['cabinet'] = 'Cabinet'
    models = next(p.options for p in PARAMETERS if p.symbol == 'cabinet')
    choices = ''.join('<div class="crypta-choice" crypta-pick="cabinet" crypta-value="%d">%s</div>' % (i, option)
                      for i, option in enumerate(models[:-1]))

    # Lettering last: the selector's picture is wide enough to cover its neighbours' labels.
    for control in layout['controls']:
        plate.text(control['label'], control['cx'], control['label_y'], 9.6, 0.09, 'SemiBold', 'control')
    for label in layout['labels']:
        em, spacing, weight = {'wordmark': (26, 0.42, 'SemiBold'), 'caption': (9.6, 0.5, 'SemiBold'),
                               'section': (11.4, 0.26, 'SemiBold')}[label['style']]
        plate.text(label['text'], label['cx'], label['cy'], em, spacing, weight, label['style'])

    credit(plate)

    plate.image.convert('RGB').save(os.path.join(OUT, 'background.jpg'), quality=90, optimize=True)
    save_png(disc(knob, FACES['knob'])[0], 'knob.png')
    save_png(disc(selector, FACES['selector'])[0], 'selector.png')

    # The lever pictures sit in the middle of the touch area.
    lever = art('sprite_toggle_up.png')
    toggle = next(c for c in layout['controls'] if c['type'] == 'toggle')
    scale = 2 * SCALE * toggle['size'] / lever.height
    strip = Image.new('RGBA', (4 * hit, 2 * hit), (0, 0, 0, 0))
    for i, picture in enumerate(lever_strip(lever, round(lever.width * scale))):
        strip.alpha_composite(picture, (2 * hit * i + hit - picture.width // 2, hit - picture.height // 2))
    save_png(strip, 'lever.png')

    width, height = plate.size
    values = dict(
        WIDTH=width, HEIGHT=height, CORNER=css(CORNER), HIT=hit, JACKS=css(300),
        ELEMENTS='\n    '.join(elements), RULES='\n'.join(rules),
        CHOICES=choices, CUSTOM=len(models) - 1, MODELS=json.dumps(models), URI=URI,
        PIVOT='%.2f' % (100 / 1.12),
        TICKS=json.dumps(layout['vuTicks']))
    for template, target in (('icon.html', 'icon-crypta.html'), ('stylesheet.css', 'stylesheet-crypta.css'),
                             ('script.js', 'script-crypta.js')):
        text = open(os.path.join(ROOT, 'scripts', 'face', template)).read()
        for key, value in values.items():
            text = text.replace('@%s@' % key, str(value))
        open(os.path.join(OUT, target), 'w').write(text)

    listed = [c['id'] for c in layout['controls'] if c['id'] in names] + ['cabinet']
    ports = ' ,\n        '.join('[ lv2:index %d ; lv2:symbol "%s" ; lv2:name "%s" ]' % (i, s, names[s])
                                 for i, s in enumerate(listed))
    open(os.path.join(BUNDLE, 'modgui.ttl'), 'w').write('''@prefix lv2:    <http://lv2plug.in/ns/lv2core#> .
@prefix modgui: <http://moddevices.com/ns/modgui#> .

<%s>
    modgui:gui [
        modgui:resourcesDirectory <modgui> ;
        modgui:iconTemplate <modgui/icon-crypta.html> ;
        modgui:stylesheet <modgui/stylesheet-crypta.css> ;
        modgui:javascript <modgui/script-crypta.js> ;
        modgui:screenshot <modgui/screenshot-crypta.png> ;
        modgui:thumbnail <modgui/thumbnail-crypta.png> ;
        modgui:brand "Basilica Audio" ;
        modgui:label "Crypta" ;
        modgui:monitoredOutputs [ lv2:symbol "inputLevel" ] , [ lv2:symbol "outputLevel" ] ,
            [ lv2:symbol "gateReduction" ] , [ lv2:symbol "compReduction" ] ;
        modgui:port
        %s
    ] .
''' % (URI, ports))


main()

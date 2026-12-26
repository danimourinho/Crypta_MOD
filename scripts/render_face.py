#!/usr/bin/env python3
"""Renders the face's screenshot and thumbnail in headless Chromium, with every control at its
default. (The playbook's own render_face.py only knows filmstrip knobs, not turning ones.)

Needs playwright and Pillow."""
import io
import json
import math
import os
import re
import sys

from PIL import Image
from playwright.sync_api import sync_playwright

from parameters import PARAMETERS

FACE = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'bundle', 'crypta.lv2', 'modgui'))

SCRIPT = '''
const travel = %s;
for (const el of document.querySelectorAll('[mod-port-symbol]')) {
    const t = travel[el.getAttribute('mod-port-symbol')];
    const sweep = parseFloat(el.getAttribute('mod-widget-rotation'));
    if (sweep)
        el.style.transform = `rotate(${sweep * (t - 0.5)}deg)`;
    else
        el.classList.add(t > 0.5 ? 'on' : 'off');
}
document.querySelector('.crypta-cabinet span').textContent = '8x10 Cone';
for (const el of document.querySelectorAll('.crypta-glow'))
    el.style.opacity = GLOW;
const needles = %s;
for (const dial in needles)
    for (const el of document.querySelectorAll(dial + ' .crypta-needle'))
        el.style.transform = `rotate(${needles[dial]}deg)`;
'''


def travel(p):
    """Position in the control's range, 0 to 1, as mod-ui works it out."""
    if p.kind == 'log':
        return math.log(p.default / p.minimum) / math.log(p.maximum / p.minimum)
    return (p.default - p.minimum) / float(p.maximum - p.minimum)


def render(scale=1, glow=0.6):
    read = lambda name: open(os.path.join(FACE, name)).read().replace('{{{cns}}}', '').replace('{{{ns}}}', '')
    html = re.sub(r'\{\{#([\w.]+)\}\}.*?\{\{/\1\}\}', '', read('icon-crypta.html'), flags=re.S)
    css = read('stylesheet-crypta.css').replace('/resources/', 'file://%s/' % FACE)
    script = SCRIPT % (json.dumps({p.symbol: travel(p) for p in PARAMETERS}),
                       json.dumps({'.crypta-meterinput': -24.5, '.crypta-meteroutput': 5, '.crypta-metergate': 17.5,
                                   '.crypta-metercomp': 2}))
    script = script.replace('GLOW', str(glow))
    page_file = os.path.join('/tmp', 'crypta-face-%d.html' % os.getpid())
    open(page_file, 'w').write('<style>body{margin:0;background:transparent;font-family:sans-serif}%s</style>%s<script>%s</script>'
                               % (css, html, script))
    with sync_playwright() as pw:
        browser = pw.chromium.launch(args=['--allow-file-access-from-files'])
        page = browser.new_page(viewport={'width': 1200, 'height': 800}, device_scale_factor=scale)
        page.goto('file://' + page_file, wait_until='networkidle')
        page.wait_for_timeout(300)
        shot = page.query_selector('.mod-pedal').screenshot(omit_background=True)
        browser.close()
    os.unlink(page_file)
    return Image.open(io.BytesIO(shot)).convert('RGBA')


def main():
    if len(sys.argv) > 1:
        # A big one to look at, with the tubes as bright as you like.
        render(2, float(sys.argv[2]) if len(sys.argv) > 2 else 0.6).save(sys.argv[1])
        return
    face = render()
    for name, limit in (('screenshot', (720, 720)), ('thumbnail', (256, 64))):
        image = face.copy()
        image.thumbnail(limit, Image.LANCZOS)
        image.quantize(256, method=Image.FASTOCTREE).save(os.path.join(FACE, name + '-crypta.png'), optimize=True)


main()

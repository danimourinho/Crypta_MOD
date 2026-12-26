#!/usr/bin/env python3
"""Behaviour tests for the built plugin, run by the playbook's tools/check.sh on the native build
and on the Duo build under qemu."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.environ.get('PB_TOOLS', ''), os.path.join(HERE, '..', 'scripts')]
import struct
import tempfile

import numpy as np
from lv2test import Plugin, check, done, db, max_step, rms, thd, tick_count
from parameters import PARAMETERS

SR = 48000
LATENCY = 61
defaults = {p.symbol: p.default for p in PARAMETERS}
p = Plugin(order=[q.symbol for q in PARAMETERS] + ['lv2_enabled'], defaults=dict(defaults, lv2_enabled=1), atom_in=1, atom_out=1)
LOW, HIGH = ({q.symbol: getattr(q, end) for q in PARAMETERS if q.kind != 'meter'} for end in ('minimum', 'maximum'))


def bass(sr=SR, seconds=3.0, level=0.2):
    """Plucked notes around the bottom of a bass, with harmonics and soft attacks."""
    t = np.arange(int(sr * seconds)) / sr
    y = np.zeros_like(t)
    for i, f in enumerate((41.2, 55.0, 82.4, 61.7)):
        u = np.maximum(0, t - 0.05 - 0.7 * i)
        envelope = np.minimum(1, u / 0.005) ** 2 * np.exp(-u / 0.3)
        y += envelope * sum(np.sin(2 * np.pi * f * h * u) / h ** 1.4 * np.exp(-u * h * 0.3) for h in range(1, 16))
    return level * y


def sine(f, level, seconds=1.0, sr=SR):
    t = np.arange(int(sr * seconds)) / sr
    return level * np.sin(2 * np.pi * f * t) * np.minimum(1, t / 0.01)


# Bypass
x = bass()
y = p.run(x, lv2_enabled=0)[:, 0]
check('bypass is the input, untouched', np.abs(y[LATENCY:] - x[:-LATENCY]).max() < 1e-6)
x = sine(110, 0.2, 1.0)
y = p.run(x, events=[(24000, 'lv2_enabled', 0), (36000, 'lv2_enabled', 1)])[:, 0]
steady = max_step(y[12000:23000])
check('bypass switches without a click', max_step(y[23000:]) < 1.3 * steady, '%.4f / %.4f' % (max_step(y[23000:]), steady))

# Levels
x = bass()
y = p.run(x)[:, 0]
check('default loudness is close to bypass', abs(db(rms(y) / rms(x))) < 3, '%+.1f dB' % db(rms(y) / rms(x)))
y = p.run(x, midDrive=0, highBlend=0)[:, 0]          # distorted attacks are bright enough to look like ticks
check('no ticks on bass notes', tick_count(y, SR) == 0)
check('silence in, silence out', np.abs(p.run(np.zeros(SR))).max() < 1e-6)

# Character
for engine in (0, 1):
    for voicing in (0, 1, 2):
        y = p.run(sine(1000, 0.1), driveEngine=engine, highVoicing=voicing, highDrive=100, inputGain=12)[:, 0]
        distortion = thd(y[24000:], SR, 1000)
        check('engine %d voicing %d distorts' % (engine, voicing), distortion > (5 if voicing == 2 else 10), '%.0f %%' % distortion)
clean = p.run(sine(50, 0.1), lowCompThreshold=0)[:, 0]
check('lows stay clean', thd(clean[24000:], SR, 50) < 2, '%.2f %%' % thd(clean[24000:], SR, 50))
y = p.run(sine(110, 0.5), outputClip=1, clipCeiling=-12, inputGain=24, outputGain=0)[:, 0]
check('safety clip holds its ceiling', db(np.abs(y).max()) < -11.9, '%.1f dB' % db(np.abs(y).max()))

hum = 0.0005 * np.random.default_rng(2).standard_normal(SR)
shut = rms(p.run(hum, gateEnabled=1, gateThreshold=-40)[24000:, 0])
free = rms(p.run(hum)[24000:, 0])
check('gate silences hum', db(shut / free) < -40, '%.0f dB' % db(shut / free))

# Changing settings while playing: no step far beyond the sound's own
x = sine(110, 0.2, 1.0)
for name, start, value in (('driveEngine', 1, 0), ('irEnabled', 0, 1), ('eqEnabled', 0, 1), ('outputGain', -3.26, 6),
                           ('lowGrowl', 0, 1), ('midLevel', 0, -24), ('highBlend', 100, 0)):
    extra = dict(eqPeak1Gain=12, lowGrowlAmount=100)
    changed = p.run(x, events=[(24000, name, value)], **dict(extra, **{name: start}))[:, 0]
    own = max(max_step(changed[12000:23000]), max_step(changed[36000:]))
    check('no click changing %s' % name, max_step(changed[23500:30000]) < 1.6 * own,
          '%.4f / %.4f' % (max_step(changed[23500:30000]), own))
y = p.run(x, irEnabled=1, events=[(24000, 'cabinet', 2)])[:, 0]
check('no click changing cabinet', max_step(y[23500:30000]) < 1.6 * max_step(y[12000:23000]))

# Meters
for level in (-6, -20):
    y, shown = p.run(sine(1000, 10 ** (level / 20.0), 3.0), trace='inputLevel')
    check('input meter reads %d dB' % level, abs(shown[-1] - level) < 0.6, '%.2f' % shown[-1])

y, shown = p.run(hum, gateEnabled=1, gateThreshold=-40, trace='gateReduction')
check('gate meter shows a closed gate', shown[-1] > 18, '%.2f' % shown[-1])
y, shown = p.run(sine(60, 0.5, 2.0), lowCompThreshold=-30, lowCompRatio=4, trace='compReduction')
check('compressor meter shows its work', 10 < shown[-1] < 19, '%.2f' % shown[-1])
y, shown = p.run(np.zeros(SR), trace='compReduction')
check('compressor meter rests at 0', np.all(shown == 0))


# Your own cabinets
def wav(name, x, rate=SR, bits=24, channels=1):
    x = np.repeat(np.asarray(x, np.float64)[:, None], channels, 1)
    x[:, 1:] = 0
    if bits == 'float':
        tag, width, data = 3, 4, x.astype('<f4').tobytes()
    else:
        tag, width = 1, bits // 8
        whole = np.clip(np.round(x * 2 ** (bits - 1)), -2 ** (bits - 1), 2 ** (bits - 1) - 1).astype('<i4')
        data = whole.reshape(-1).view(np.uint8).reshape(-1, 4)[:, :width].tobytes()
    header = struct.pack('<HHIIHH', tag, channels, rate, rate * channels * width, channels * width, 8 * width)
    path = os.path.join(FILES.name, name)
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVEfmt ' + struct.pack('<I', 16) + header
                + b'data' + struct.pack('<I', len(data)) + data)
    return path


def aiff(name, x):
    data = np.clip(np.round(x * 32768), -32768, 32767).astype('>i2').tobytes()
    common = struct.pack('>hIh', 1, len(x), 16) + struct.pack('>HQ', 16383 + 15, 48000 << 48)
    path = os.path.join(FILES.name, name)
    with open(path, 'wb') as f:
        f.write(b'FORM' + struct.pack('>I', 46 + len(data)) + b'AIFFCOMM' + struct.pack('>I', 18) + common
                + b'SSND' + struct.pack('>III', 8 + len(data), 0, 0) + data)
    return path


def with_file(x, sets=(), restore=None, saved=None, **settings):
    os.environ['PB_FILE_URI'] = 'urn:mod-cookbook:crypta#impulse'
    os.environ['PB_FILE_SET'] = ';'.join('%d:%s' % s for s in sets)
    for key, value in (('PB_FILE_RESTORE', restore), ('PB_FILE_SAVED', saved)):
        os.environ.pop(key, None)
        if value:
            os.environ[key] = value
    return p.run(x, **dict(dict(irEnabled=1, cabinet=4), **settings))[:, 0]


def difference(a, b):
    return db(rms(a[SR // 2:] - b[SR // 2:]) / rms(b[SR // 2:]))


FILES = tempfile.TemporaryDirectory()
x = bass(seconds=2.0)
spike = np.zeros(1000)
spike[0] = 0.5
echo = spike.copy()
echo[600] = 0.4
plain = p.run(x, irEnabled=0)[:, 0]
check('Custom IR with no file passes the sound through', difference(with_file(x), plain) < -100)

one = with_file(x, restore=wav('echo.wav', echo))
check('a file changes the sound', difference(one, plain) > -20)
variants = dict(int16=wav('16.wav', echo, bits=16), int32=wav('32.wav', echo, bits=32), float32=wav('f.wav', echo, bits='float'),
                stereo=wav('stereo.wav', echo, channels=2), aiff=aiff('echo.aiff', echo),
                louder=wav('louder.wav', 1.9 * echo), padded=wav('padded.wav', np.concatenate([echo, np.zeros(50000)])))
for name, path in variants.items():
    check('same cabinet from %s' % name, difference(with_file(x, restore=path), one) < -70, '%.0f dB' % difference(with_file(x, restore=path), one))

# A cabinet recorded at 44.1 or 96 kHz must sound like the same one at 48 kHz.
def cabinet_at(rate):
    t = np.arange(int(0.05 * rate)) / rate
    return wav('%d.wav' % rate, 0.5 * np.sin(2 * np.pi * 900 * t) * np.exp(-t * 300) * (t * 4000) * np.exp(-t * 500), rate)
reference = with_file(x, restore=cabinet_at(48000))
for rate in (44100, 96000):
    result = difference(with_file(x, restore=cabinet_at(rate)), reference)
    check('%d Hz file is converted' % rate, result < -50, '%.0f dB' % result)

saved = os.path.join(FILES.name, 'saved')
picked = with_file(x, sets=[(10000, variants['int16'])], saved=saved)
check('picking a file while playing works', difference(picked, one) < -70, '%.0f dB' % difference(picked, one))
check('the file is saved with the pedalboard', open(saved).read() == variants['int16'])

tone = sine(110, 0.2, 1.0)
y = with_file(tone, restore=wav('spike.wav', spike), sets=[(20000, variants['aiff']), (20300, variants['int32']), (30000, variants['float32'])])
check('no click changing files', max_step(y[19000:]) < 1.6 * max(max_step(y[12000:19000]), max_step(y[40000:])))
y = with_file(tone, sets=[(24000, variants['aiff'])])
check('no click loading the first file', max_step(y[23000:]) < 1.6 * max(max_step(y[12000:23000]), max_step(y[36000:])))
os.environ['PB_FILE_SET'] = '24000:' + variants['int16']
y = p.run(tone, irEnabled=1, events=[(24000, 'cabinet', 4)])[:, 0]
check('no click picking a file on the plate', max_step(y[23000:]) < 1.6 * max(max_step(y[12000:23000]), max_step(y[36000:])))
os.environ['PB_FILE_SET'] = ''
y = p.run(tone, irEnabled=1, events=[(24000, 'cabinet', 4)])[:, 0]
check('no click choosing Custom IR without a file', max_step(y[23000:]) < 1.6 * max(max_step(y[12000:23000]), max_step(y[36000:])))

garbage = os.path.join(FILES.name, 'garbage.wav')
whole = open(variants['int16'], 'rb').read()
for name, content in (('missing', None), ('empty', b''), ('text', b'hello' * 100), ('header only', whole[:44]),
                      ('no channels', whole[:22] + b'\0\0' + whole[24:]), ('endless chunk', whole[:16] + b'\xff' * 4 + whole[20:]),
                      ('silent', whole[:44] + bytes(2000))):
    if os.path.exists(garbage):
        os.remove(garbage)
    if content is not None:
        open(garbage, 'wb').write(content)
    y = with_file(x, restore=variants['int16'], sets=[(2000, garbage)])
    check('bad file (%s) leaves the last one playing' % name, difference(y, one) < -70)
long_one = with_file(x, restore=wav('long.wav', np.random.default_rng(3).standard_normal(90000) * 0.1 * np.exp(-np.arange(90000) / 20000)))
check('a very long file is shortened, not refused', np.isfinite(long_one).all() and difference(long_one, plain) > -30)
for key in ('PB_FILE_SET', 'PB_FILE_RESTORE', 'PB_FILE_SAVED'):
    os.environ.pop(key, None)

# Nothing breaks it
rng = np.random.default_rng(1)
for sr in (44100, 48000, 96000):
    for name, settings in (('minimum', LOW), ('maximum', HIGH)):
        y = p.run(rng.standard_normal(sr // 2), sr, **settings)
        check('every control at its %s, %d Hz' % (name, sr), np.isfinite(y).all() and np.abs(y).max() < 4000,
              'peak %.1f' % np.abs(y).max())
for i in range(12):
    settings = {q.symbol: rng.integers(q.minimum, q.maximum + 1) if q.kind in ('toggle', 'choice')
                else rng.uniform(q.minimum, q.maximum) for q in PARAMETERS if q.kind != 'meter'}
    events = [(int(s), q.symbol, rng.uniform(q.minimum, q.maximum)) for q in PARAMETERS if q.kind in ('linear', 'log')
              for s in rng.integers(0, 24000, 1)]
    y = p.run(rng.standard_normal(24000) * 0.5, events=events, **settings)
    check('random settings %d' % i, np.isfinite(y).all(), 'peak %.1f' % np.abs(y).max())
x = bass()
x[1000] = np.nan
x[2000] = np.inf
x[3000] = 1e30
y = p.run(x)[:, 0]
check('recovers from garbage input', np.isfinite(y).all() and rms(y[SR:]) > 0.01, '%.3f' % rms(y[SR:]))

done()

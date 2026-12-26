"""Crypta's controls: the one list that the C++ table, the TTL and the face are made from.

Symbols, ranges and defaults are the original plugin's. The output gain starts at the original's
Default preset, which is what a fresh instance of it loads. Port order is signal order."""
from collections import namedtuple

GROUPS = ['Input', 'Noise Gate', 'Crossover', 'Low Band', 'Drive Engine', 'Mid Band', 'High Band',
          'Cabinet', 'EQ', 'Output']

Parameter = namedtuple('Parameter', 'symbol name group kind minimum maximum default unit options')


def _knob(symbol, name, group, lo, hi, default, unit=''):
    return Parameter(symbol, name, group, 'linear', lo, hi, default, unit, ())


def _log(symbol, name, group, lo, hi, default, unit):
    return Parameter(symbol, name, group, 'log', lo, hi, default, unit, ())


def _switch(symbol, name, group, default):
    return Parameter(symbol, name, group, 'toggle', 0, 1, default, '', ())


def _choice(symbol, name, group, default, *options):
    return Parameter(symbol, name, group, 'choice', 0, len(options) - 1, default, '', options)


def _meter(symbol, name, group, lo, hi):
    return Parameter(symbol, name, group, 'meter', lo, hi, lo, 'dB', ())


PARAMETERS = [
    _knob('inputGain', 'Input Gain', 'Input', -24, 24, 0, 'dB'),

    _switch('gateEnabled', 'Gate', 'Noise Gate', 0),
    _choice('gateMode', 'Gate Mode', 'Noise Gate', 1, 'Classic', 'Modern'),
    _knob('gateThreshold', 'Gate Threshold', 'Noise Gate', -80, 0, -60, 'dB'),
    _knob('gateRatio', 'Gate Ratio', 'Noise Gate', 1, 20, 10, ':1'),
    _log('gateAttack', 'Gate Attack', 'Noise Gate', 0.1, 50, 1, 'ms'),
    _log('gateRelease', 'Gate Release', 'Noise Gate', 5, 500, 100, 'ms'),
    _knob('gateHysteresis', 'Gate Hysteresis', 'Noise Gate', 0, 12, 4, 'dB'),
    _knob('gateHold', 'Gate Hold', 'Noise Gate', 0, 500, 20, 'ms'),
    _log('gateScHpf', 'Gate SC HPF', 'Noise Gate', 20, 400, 80, 'Hz'),
    _knob('gateRange', 'Gate Range', 'Noise Gate', 6, 90, 60, 'dB'),

    _log('splitLowHz', 'Low Split', 'Crossover', 60, 400, 120, 'Hz'),
    _log('splitHighHz', 'High Split', 'Crossover', 300, 2000, 600, 'Hz'),

    _choice('lowCompDetector', 'Comp Detector', 'Low Band', 1, 'Classic Peak', 'Smooth RMS'),
    _knob('lowCompThreshold', 'Comp Threshold', 'Low Band', -60, 0, -18, 'dB'),
    _knob('lowCompRatio', 'Comp Ratio', 'Low Band', 1, 20, 2, ':1'),
    _knob('lowCompKnee', 'Comp Knee', 'Low Band', 0, 18, 6, 'dB'),
    _log('lowCompAttack', 'Comp Attack', 'Low Band', 0.1, 100, 3, 'ms'),
    _log('lowCompRelease', 'Comp Release', 'Low Band', 5, 1000, 6, 'ms'),
    _switch('lowCompAutoRelease', 'Auto Release', 'Low Band', 1),
    _switch('lowCompAutoMakeup', 'Auto Makeup', 'Low Band', 0),
    _knob('lowCompMakeup', 'Comp Makeup', 'Low Band', -12, 24, 0, 'dB'),
    _knob('lowCompMix', 'Comp Mix', 'Low Band', 0, 100, 100, '%'),
    _knob('lowLevel', 'Low Level', 'Low Band', -24, 12, 0, 'dB'),
    _switch('lowGrowl', 'Growl', 'Low Band', 0),
    _knob('lowGrowlAmount', 'Growl Amount', 'Low Band', 0, 100, 0, '%'),
    _knob('lowGrowlTone', 'Growl Tone', 'Low Band', 0, 100, 50, '%'),

    _choice('driveEngine', 'Drive Engine', 'Drive Engine', 1, 'Classic', 'Circuit'),

    _knob('midDrive', 'Mid Drive', 'Mid Band', 0, 100, 30, '%'),
    _knob('midLevel', 'Mid Level', 'Mid Band', -24, 12, 0, 'dB'),

    _log('highTightHz', 'High Tight', 'High Band', 20, 500, 100, 'Hz'),
    _choice('highVoicing', 'High Voicing', 'High Band', 0, 'Gnaw', 'Wool', 'Razor'),
    _knob('highDrive', 'High Drive', 'High Band', 0, 100, 50, '%'),
    _knob('highBias', 'High Bias', 'High Band', 0, 100, 0, '%'),
    _knob('highTone', 'High Tone', 'High Band', 0, 100, 50, '%'),
    _knob('highBlend', 'High Blend', 'High Band', 0, 100, 100, '%'),
    _knob('highLevel', 'High Level', 'High Band', -24, 12, 0, 'dB'),

    _switch('irEnabled', 'Cabinet On', 'Cabinet', 0),
    _choice('cabinet', 'Cabinet', 'Cabinet', 0, '8x10 Cone', '8x10 Edge', '1x15 Vintage', '4x10 Horn',
            'Custom IR'),
    _knob('irMix', 'Cabinet Mix', 'Cabinet', 0, 100, 100, '%'),

    _switch('eqEnabled', 'EQ', 'EQ', 0),
    _log('eqLowShelfFreq', 'Low Shelf Freq', 'EQ', 40, 400, 80, 'Hz'),
    _knob('eqLowShelfGain', 'Low Shelf Gain', 'EQ', -18, 18, 0, 'dB'),
    _log('eqPeak1Freq', 'Peak 1 Freq', 'EQ', 100, 2000, 500, 'Hz'),
    _knob('eqPeak1Gain', 'Peak 1 Gain', 'EQ', -18, 18, 0, 'dB'),
    _knob('eqPeak1Q', 'Peak 1 Q', 'EQ', 0.2, 5, 0.7),
    _log('eqPeak2Freq', 'Peak 2 Freq', 'EQ', 500, 8000, 2800, 'Hz'),
    _knob('eqPeak2Gain', 'Peak 2 Gain', 'EQ', -18, 18, 0, 'dB'),
    _knob('eqPeak2Q', 'Peak 2 Q', 'EQ', 0.2, 5, 0.7),
    _log('eqHighShelfFreq', 'High Shelf Freq', 'EQ', 2000, 16000, 5000, 'Hz'),
    _knob('eqHighShelfGain', 'High Shelf Gain', 'EQ', -18, 18, 0, 'dB'),

    _switch('outputClip', 'Safety Clip', 'Output', 0),
    _knob('clipCeiling', 'Clip Ceiling', 'Output', -12, 0, 0, 'dB'),
    _knob('outputGain', 'Output Gain', 'Output', -24, 24, -3.26, 'dB'),
    _meter('inputLevel', 'Input Level', 'Input', -60, 6),
    _meter('outputLevel', 'Output Level', 'Output', -60, 6),
    _meter('gateReduction', 'Gate Reduction', 'Noise Gate', 0, 20),
    _meter('compReduction', 'Comp Reduction', 'Low Band', 0, 20),
]

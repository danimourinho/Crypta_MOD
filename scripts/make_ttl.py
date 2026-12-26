#!/usr/bin/env python3
"""Writes the bundle's manifest.ttl, crypta.ttl and presets.ttl from parameters.py and presets/."""
import glob
import json
import os

from parameters import GROUPS, PARAMETERS

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
OUT = os.path.join(ROOT, 'bundle', 'crypta.lv2')
URI = 'urn:mod-cookbook:crypta'
VERSION = (5, 0)                        # minor, micro: d_version(1, 3, 0) in CryptaPlugin.cpp
RENDER = {'dB': '%.1f dB', 'ms': '%.1f ms', 'Hz': '%.0f Hz', '%': '%.0f %%', ':1': '%.1f:1'}

PREFIXES = '''@prefix atom:   <http://lv2plug.in/ns/ext/atom#> .
@prefix doap:   <http://usefulinc.com/ns/doap#> .
@prefix foaf:   <http://xmlns.com/foaf/0.1/> .
@prefix lv2:    <http://lv2plug.in/ns/lv2core#> .
@prefix mod:    <http://moddevices.com/ns/mod#> .
@prefix opts:   <http://lv2plug.in/ns/ext/options#> .
@prefix patch:  <http://lv2plug.in/ns/ext/patch#> .
@prefix pg:     <http://lv2plug.in/ns/ext/port-groups#> .
@prefix pprops: <http://lv2plug.in/ns/ext/port-props#> .
@prefix pset:   <http://lv2plug.in/ns/ext/presets#> .
@prefix rdf:    <http://www.w3.org/1999/02/22-rdf-syntax-ns#> .
@prefix rdfs:   <http://www.w3.org/2000/01/rdf-schema#> .
@prefix rsz:    <http://lv2plug.in/ns/ext/resize-port#> .
@prefix state:  <http://lv2plug.in/ns/ext/state#> .
@prefix units:  <http://lv2plug.in/ns/extensions/units#> .
@prefix urid:   <http://lv2plug.in/ns/ext/urid#> .
@prefix work:   <http://lv2plug.in/ns/ext/worker#> .

'''


def prefixes(body):
    """Only the ones the file uses."""
    return ''.join(line + '\n' for line in PREFIXES.splitlines()
                   if line and ' %s' % line.split()[1] in body.replace('\n', ' ')) + '\n'


def write(name, body):
    open(os.path.join(OUT, name), 'w').write(prefixes(body) + body)


def control_port(index, p):
    lines = ['a %s , lv2:ControlPort' % ('lv2:OutputPort' if p.kind == 'meter' else 'lv2:InputPort'),
             'lv2:index %d' % index, 'lv2:symbol "%s"' % p.symbol, 'lv2:name "%s"' % p.name]
    lines += ['lv2:default %g' % p.default] if p.kind != 'meter' else []
    lines += ['lv2:minimum %g' % p.minimum, 'lv2:maximum %g' % p.maximum]
    if p.kind == 'toggle':
        lines.append('lv2:portProperty lv2:toggled , lv2:integer')
    if p.kind == 'log':
        lines.append('lv2:portProperty pprops:logarithmic')
    if p.kind == 'choice':
        lines.append('lv2:portProperty lv2:enumeration , lv2:integer')
        lines.append('lv2:scalePoint ' + ' , '.join(
            '[ rdfs:label "%s" ; rdf:value %d ]' % (o, i) for i, o in enumerate(p.options)))
    if p.unit:
        lines.append('units:unit [ a units:Unit ; rdfs:label "%s" ; units:symbol "%s" ; units:render "%s" ]'
                     % (p.unit, p.unit, RENDER[p.unit]))
    lines.append('pg:group <%s#portGroup_group_%d>' % (URI, GROUPS.index(p.group) + 1))
    return lines


def plugin_ttl():
    ports = [['a lv2:InputPort , lv2:AudioPort', 'lv2:index 0', 'lv2:symbol "in"', 'lv2:name "In"'],
             ['a lv2:OutputPort , lv2:AudioPort', 'lv2:index 1', 'lv2:symbol "out"', 'lv2:name "Out"']]
    # The host sends the custom cabinet's file through these.
    ports += [['a lv2:%sPort , atom:AtomPort' % way, 'lv2:index %d' % i, 'lv2:symbol "lv2_events_%s"' % way[:-3].lower(),
               'lv2:name "Events %s"' % way, 'rsz:minimumSize 2048', 'atom:bufferType atom:Sequence',
               'atom:supports patch:Message', 'lv2:designation lv2:control']
              for i, way in ((2, 'Input'), (3, 'Output'))]
    ports += [control_port(i + 4, p) for i, p in enumerate(PARAMETERS)]
    ports.append(['a lv2:InputPort , lv2:ControlPort', 'lv2:index %d' % len(ports), 'lv2:symbol "lv2_enabled"',
                  'lv2:name "Enabled"', 'lv2:default 1', 'lv2:minimum 0', 'lv2:maximum 1',
                  'lv2:portProperty lv2:toggled , lv2:integer', 'lv2:designation lv2:enabled'])
    groups = ''.join('''<%s#portGroup_group_%d>
    a pg:InputGroup ;
    lv2:index %d ;
    lv2:name "%s" ;
    lv2:symbol "group_%d" .

''' % (URI, i + 1, i, name, i + 1) for i, name in enumerate(GROUPS))
    return groups + '''<%s#impulse>
    a lv2:Parameter ;
    rdfs:label "Custom IR" ;
    rdfs:comment "WAV or AIFF file for the Custom IR cabinet" ;
    mod:fileTypes "cabsim" ;
    rdfs:range atom:Path .

<%s>
    a lv2:Plugin , lv2:DistortionPlugin , doap:Project ;
    doap:name "Crypta" ;
    doap:license <http://spdx.org/licenses/AGPL-3.0-only.html> ;
    doap:homepage <https://github.com/basilica-audio/Crypta> ;
    doap:maintainer [ foaf:name "Basilica Audio" ] ;
    mod:brand "Basilica Audio" ;
    mod:label "Crypta" ;
    rdfs:comment """Ported by HLG Audio Labs.

Three-band bass processor: the lows stay clean and tight under their own compressor while the mids and highs are driven separately, from warm edge to fuzz.

SPLIT LOW and SPLIT HIGH set where the bands meet. VOICING picks the high band's distortion: Gnaw, Wool or Razor. Noise gate, growl for the lows, 4-band EQ, four modelled bass cabinets and a safety clip are built in, and the cabinet also takes your own impulse responses: click its name on the plate. Settings that aren't on the plate, such as the drive engine and the growl, are in the plugin's settings.

The original Crypta is by Yves Vogl / Basilica Audio, https://github.com/basilica-audio/Crypta. This is not an official Basilica Audio release.""" ;
    lv2:minorVersion %d ;
    lv2:microVersion %d ;
    lv2:optionalFeature lv2:hardRTCapable ;
    lv2:requiredFeature opts:options , urid:map , work:schedule ;
    lv2:extensionData opts:interface , state:interface , work:interface ;
    patch:writable <%s#impulse> ;
    lv2:port %s .
''' % ((URI, URI) + VERSION + (URI, ' , '.join('[\n        %s\n    ]' % ' ;\n        '.join(p) for p in ports),))


def presets():
    """Every control but bypass is written out, so that a preset always sounds the same."""
    found = [json.load(open(f)) for f in glob.glob(os.path.join(ROOT, 'presets', '*.json'))]
    for preset in sorted(found, key=lambda p: (p['name'] != 'Default', p['name'])):
        values = {p.symbol: p.default for p in PARAMETERS if p.kind != 'meter'}
        values['outputGain'] = 0
        unknown = set(preset['parameters']) - set(values)
        assert not unknown, '%s: %s' % (preset['name'], unknown)
        values.update(preset['parameters'])
        slug = ''.join(c if c.isalnum() else '-' for c in preset['name'].lower())
        yield '%s#preset-%s' % (URI, slug), preset['name'], values


def main():
    os.makedirs(OUT, exist_ok=True)
    write('crypta.ttl', plugin_ttl())

    manifest = '''<%s>
    a lv2:Plugin , lv2:DistortionPlugin ;
    lv2:binary <crypta_dsp.so> ;
    rdfs:seeAlso <crypta.ttl> , <modgui.ttl> .
''' % URI
    body = ''
    for uri, name, values in presets():
        manifest += '''
<%s>
    a pset:Preset ;
    lv2:appliesTo <%s> ;
    rdfs:label "%s" ;
    rdfs:seeAlso <presets.ttl> .
''' % (uri, URI, name)
        body += '<%s>\n    a pset:Preset ;\n    lv2:appliesTo <%s> ;\n    rdfs:label "%s" ;\n    lv2:port %s .\n\n' % (
            uri, URI, name,
            ' ,\n        '.join('[ lv2:symbol "%s" ; pset:value %g ]' % v for v in values.items()))
    write('manifest.ttl', manifest)
    write('presets.ttl', body)


main()

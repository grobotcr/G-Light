#!/usr/bin/env python3
"""Convierte la biblioteca de perfiles de QLC+ (Apache 2.0) en el índice compacto de G-Light.

Uso: python3 tools/build_library.py <carpeta resources/fixtures de QLC+> Assets/library.json.gz
Cada modo queda como: letras de canal (D R G B W X), nombres de canal y valores por defecto
(por ejemplo el obturador abierto), para que la luz encienda sin tocar canales manuales.
"""
import gzip, json, re, sys, xml.etree.ElementTree as ET
from pathlib import Path

NS = '{http://www.qlcplus.org/FixtureDefinition}'
PRESET = {
    'IntensityMasterDimmer': 'D', 'IntensityDimmer': 'D',
    'IntensityRed': 'R', 'IntensityGreen': 'G', 'IntensityBlue': 'B', 'IntensityWhite': 'W',
}
COLOUR = {'Red': 'R', 'Green': 'G', 'Blue': 'B', 'White': 'W'}
OPEN = re.compile(r'\b(open|on|light on|no strobe|shutter open|lamp on)\b', re.I)
CLOSED = re.compile(r'(clos|blackout|off\b|no light|dark)', re.I)


def tag(e, name):
    return e.find(NS + name)


def channel_info(ch):
    name = ch.get('Name', '').strip()
    preset = ch.get('Preset', '')
    letter = PRESET.get(preset)
    group = tag(ch, 'Group')
    gtext = (group.text or '').strip() if group is not None else ''
    colour = tag(ch, 'Colour')
    if letter is None and gtext == 'Intensity':
        c = (colour.text or '').strip() if colour is not None else ''
        if c in COLOUR:
            letter = COLOUR[c]
        elif re.search(r'dimmer|intensity|master', name, re.I) and not re.search(r'fine', name, re.I):
            letter = 'D'
    if letter is None:
        letter = 'X'
    default = 0
    is_shutter = gtext == 'Shutter' or preset.startswith('Shutter') or re.search(r'shutter|strobe', name, re.I)
    if letter == 'X' and is_shutter:
        caps = ch.findall(NS + 'Capability')
        first = caps[0] if caps else None
        first_closed = first is not None and (CLOSED.search(first.text or '') or first.get('Preset') == 'ShutterClose')
        for cap in caps:
            text = cap.text or ''
            if cap.get('Preset') == 'ShutterOpen' or (OPEN.search(text) and not CLOSED.search(text)):
                default = int(cap.get('Min', '0'))
                break
        if default == 0 and first_closed and caps:
            default = 0  # no se encontró un rango abierto claro: se deja en 0
    return name, letter, default


def parse(path):
    root = ET.parse(path).getroot()
    man = (tag(root, 'Manufacturer').text or '').strip()
    model = (tag(root, 'Model').text or '').strip()
    kind = (tag(root, 'Type').text or '').strip() if tag(root, 'Type') is not None else ''
    chans = {}
    for ch in root.findall(NS + 'Channel'):
        n, l, d = channel_info(ch)
        chans[n] = (l, d)
    modes = []
    for m in root.findall(NS + 'Mode'):
        items = sorted(m.findall(NS + 'Channel'), key=lambda c: int(c.get('Number', '0')))
        if not items or len(items) > 512:
            continue
        if [int(c.get('Number', '-1')) for c in items] != list(range(len(items))):
            continue
        names = [(c.text or '').strip() for c in items]
        letters = ''.join(chans.get(n, ('X', 0))[0] for n in names)
        defaults = [chans.get(n, ('X', 0))[1] for n in names]
        modes.append([m.get('Name', ''), letters, names, defaults if any(defaults) else 0])
    if not modes or not man or not model:
        return None
    return [man, model, kind, modes]


def main():
    src, out = Path(sys.argv[1]), Path(sys.argv[2])
    items, failed = [], 0
    for f in sorted(src.rglob('*.qxf')):
        try:
            r = parse(f)
            if r:
                items.append(r)
        except Exception:
            failed += 1
    items.sort(key=lambda r: (r[0].lower(), r[1].lower()))
    data = json.dumps({'source': 'QLC+ fixture library (Apache License 2.0) https://github.com/mcallegari/qlcplus',
                       'fixtures': items}, ensure_ascii=False, separators=(',', ':')).encode('utf-8')
    out.write_bytes(gzip.compress(data, 9))
    print(f'{len(items)} luminarias, {failed} con error, {len(data)//1024} KB -> {out.stat().st_size//1024} KB comprimido')


if __name__ == '__main__':
    main()

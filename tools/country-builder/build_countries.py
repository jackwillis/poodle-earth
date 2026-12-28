#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Build strict GPOL v1 from the pinned Natural Earth 110m country ZIP (stdlib only)."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import unicodedata
import zipfile
import zlib

# Reviewed names shown in place of the source's ADMIN.
NAMES_FILE = Path(__file__).resolve().parents[2] / 'data/country-names.json'

SOURCE_SHA = '0f243aeac8ac6cf26f0417285b0bd33ac47f1b5bdb719fd3e0df37d03ea37110'

def vector(point):
    lon, lat = map(math.radians, point)
    return (math.cos(lat)*math.sin(lon), math.sin(lat), math.cos(lat)*math.cos(lon))
def dot(a,b): return sum(x*y for x,y in zip(a,b))
def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def area(points):
    vs=list(map(vector,points)); a=vs[0]
    result=sum(2*math.atan2(dot(a,cross(b,c)),1+dot(a,b)+dot(b,c)+dot(c,a)) for b,c in zip(vs[1:],vs[2:]))
    return (result+2*math.pi)%(4*math.pi)-2*math.pi

def encode(countries):
    """Input: [(ASCII name, [(hole flag, parent ring-local index, [(lon,lat),...])])]."""
    cr=bytearray();rr=bytearray();pp=bytearray();text=bytearray();rings=0;points=0
    for name,parts in countries:
        title=name.encode('ascii')
        if not 1<=len(title)<=95 or any(c<32 or c>126 for c in title): raise ValueError('name')
        cr+=struct.pack('<IIII',rings,len(parts),len(text),len(title));text+=title
        for hole,parent,raw in parts:
            coords=[]
            for lon,lat in raw:
                if not math.isfinite(lon+lat) or not -180.000000001<=lon<=180.000000001 or not -90<=lat<=90: raise ValueError('coordinate')
                q=(round(max(-180,min(180,lon))*1000000),round(lat*1000000))
                if not coords or q!=coords[-1]: coords.append(q)
            if coords and coords[-1]==coords[0]: coords.pop()
            if len(coords)<3: raise ValueError('short ring')
            if area([(x/1e6,y/1e6) for x,y in coords])<0: coords.reverse()
            first=struct.unpack_from('<I',cr,len(cr)-16)[0]
            rr+=struct.pack('<IIII',points,len(coords),int(hole),first+parent if hole else rings)
            pp+=b''.join(struct.pack('<ii',*p) for p in coords)
            points+=len(coords);rings+=1
    if not 1<=len(countries)<=4096 or rings>65536 or points>1000000 or len(text)>1048576: raise ValueError('limits')
    header=struct.pack('<4sHHIIIIII',b'GPOL',1,0,len(countries),rings,points,len(text),0,0)
    result=bytearray(header+cr+rr+pp+text)
    struct.pack_into('<I',result,28,zlib.crc32(result[32:],zlib.crc32(result[:28])))
    return bytes(result)

def read_dbf(data):
    n=struct.unpack_from('<I',data,4)[0];header,row=struct.unpack_from('<HH',data,8)
    fields=[];start=1
    for i in range(32,header-1,32):
        name=data[i:i+11].rstrip(b'\0').decode('ascii');length=data[i+16];fields.append((name,start,length));start+=length
    if start!=row or header+n*row>len(data): raise ValueError('DBF bounds')
    result=[]
    for i in range(n):
        record=data[header+i*row:header+(i+1)*row]
        if record[0]!=32: raise ValueError('deleted DBF record')
        result.append({name:record[pos:pos+length].decode('utf-8').strip(' \0') for name,pos,length in fields})
    return result

def unique_keys(pairs):
    if len({key for key, _ in pairs}) != len(pairs):
        raise ValueError('repeated key in a reviewed file')
    return dict(pairs)

def read_reviewed(path):
    """A reviewed JSON file. An object that gives a key twice is refused, at any depth: Python would keep
    the last value and drop the other without a word."""
    return json.loads(Path(path).read_text(encoding='utf-8'), object_pairs_hook=unique_keys)

def packed_name(name):
    """A name as the pack holds it: ASCII, with accents dropped."""
    return unicodedata.normalize('NFKD', name).encode('ascii', 'ignore').decode()

def display_names(records, document):
    """The name shown for each DBF record, as the pack holds it. Every reviewed entry must match exactly
    one record and change its name, and no two records may end with the same name."""
    if document.get('format') != 'Poodle Earth country names, version 1':
        raise ValueError('country names: format')
    shown = [packed_name(record['ADMIN']) for record in records]
    named = set()
    for entry in document['names']:
        if set(entry) != {'admin', 'ne_id', 'wikidata', 'name', 'reason', 'review'} or \
                not all(str(value).strip() for value in entry.values()):
            raise ValueError(f'country names: fields of {entry.get("admin")!r}')
        found = [i for i, record in enumerate(records)
                 if (record['ADMIN'], record['NE_ID'], record['WIKIDATAID']) ==
                    (entry['admin'], str(entry['ne_id']), entry['wikidata'])]
        if len(found) != 1 or found[0] in named:
            raise ValueError(f'country names: {entry["admin"]!r} does not match one record')
        name = packed_name(entry['name'])
        if not name.strip() or name == packed_name(entry['admin']):
            raise ValueError(f'country names: {entry["name"]!r} leaves no name or changes nothing in the pack')
        named.add(found[0])
        shown[found[0]] = name
    owners = {}
    for record, name in zip(records, shown):
        if name in owners:
            raise ValueError(f'country names: {owners[name]!r} and {record["ADMIN"]!r} would both be {name!r}')
        owners[name] = record['ADMIN']
    return shown

def read_source(path, attributes=None):
    reviewed=read_reviewed(NAMES_FILE)
    raw=open(path,'rb').read()
    if hashlib.sha256(raw).hexdigest()!=SOURCE_SHA: raise ValueError('source hash mismatch')
    with zipfile.ZipFile(path) as z:
        base='ne_110m_admin_0_countries';dbf=read_dbf(z.read(base+'.dbf'));shp=z.read(base+'.shp')
    if struct.unpack_from('<II',shp,28)!=(1000,5): raise ValueError('expected Polygon shapefile')
    names=display_names(dbf,reviewed)
    result=[];offset=100
    while offset<len(shp):
        _,words=struct.unpack_from('>II',shp,offset);offset+=8;record=shp[offset:offset+words*2];offset+=words*2
        if len(record)!=words*2 or struct.unpack_from('<I',record)[0]!=5: raise ValueError('record')
        n,p=struct.unpack_from('<II',record,36);starts=list(struct.unpack_from('<'+'I'*n,record,44))+[p]
        if len(record)!=44+4*n+16*p: raise ValueError('length')
        coords=[struct.unpack_from('<dd',record,44+4*n+16*i) for i in range(p)]
        rings=[];exterior=None
        for a,b in zip(starts,starts[1:]):
            points=coords[a:b]
            # ESRI exterior clockwise / holes counterclockwise, in source planar coordinates.
            signed=sum(x*v-u*y for (x,y),(u,v) in zip(points,points[1:]))
            hole=signed>0
            if not hole: exterior=len(rings)
            if exterior is None: raise ValueError('hole before exterior')
            rings.append((hole,exterior,points))
        row = dbf[len(result)]
        if attributes is not None:
            attributes.append(row)
        result.append((names[len(result)],rings))
    if len(result)!=len(dbf): raise ValueError('record count')
    return result

def label_anchor(parts, preferred):
    """Preserve the editorial point when it is on land, otherwise sample interior clearance."""
    def local(ring, origin):
        return [(origin + (x - origin + 180) % 360 - 180, y) for x, y in ring]

    def inside(point, ring):
        x, y = point
        return sum((v > y) != (w > y) and x < u + (t - u) * (y - v) / (w - v)
                   for (u, v), (t, w) in zip(ring, ring[1:] + ring[:1])) % 2

    def land(point, index, rings):
        return inside(point, rings[index]) and not any(
            hole and parent == index and inside(point, rings[j])
            for j, (hole, parent, _) in enumerate(parts))

    rings = [local(ring, preferred[0]) for _, _, ring in parts]
    for i, (hole, _, _) in enumerate(parts):
        if not hole and land(preferred, i, rings):
            return preferred

    index = max((i for i, (hole, _, _) in enumerate(parts) if not hole),
                key=lambda i: abs(area(parts[i][2])))
    origin = parts[index][2][0][0]
    rings = [local(ring, origin) for _, _, ring in parts]
    ring = rings[index]
    xs, ys = zip(*ring)
    lo, hi, bottom, top = min(xs), max(xs), min(ys), max(ys)
    scale = math.cos(math.radians((bottom + top) / 2))

    def clearance(point):
        x, y = point
        best = math.inf
        for j, (hole, parent, _) in enumerate(parts):
            if j != index and (not hole or parent != index):
                continue
            boundary = rings[j]
            for (u, v), (t, w) in zip(boundary, boundary[1:] + boundary[:1]):
                dx, dy = (t - u) * scale, w - v
                px, py = (x - u) * scale, y - v
                length = dx * dx + dy * dy
                f = max(0, min(1, (px * dx + py * dy) / length)) if length else 0
                best = min(best, (px - f * dx)**2 + (py - f * dy)**2)
        return best

    sample = ((lo + (hi-lo)*(x+.5)/24, bottom + (top-bottom)*(y+.5)/24)
              for x in range(24) for y in range(24))
    point = max((p for p in sample if land(p, index, rings)), key=clearance, default=None)
    if point is None:
        raise ValueError('no interior sample for country label')
    return (point[0] + 180) % 360 - 180, point[1]


def label_source(countries, attributes, pack):
    rows = ['// SPDX-License-Identifier: GPL-3.0-or-later',
            '// Copyright (c) 2026 Jack Willis',
            '// Generated by build_countries.py --labels from the pinned Natural Earth ZIP.',
            f'constexpr std::uint32_t kLabelEdition = 0x{struct.unpack_from("<I", pack, 28)[0]:08x};',
            'constexpr Anchor kCountryAnchors[] = {']
    for (_, parts), fields in zip(countries, attributes, strict=True):
        lon, lat = label_anchor(parts, (float(fields['LABEL_X']), float(fields['LABEL_Y'])))
        rows.append(f'    {{{round(lat*10000)}, {round(lon*10000)}, {int(fields["LABELRANK"])}}},')
    return '\n'.join(rows + ['};', ''])


FACT_FIELDS = {'region': 'SUBREGION'}


def facts_source(attributes, pack, review):
    """C++ table of reviewed facts by GPOL row, from the parsed review file (a dict).

    Every reviewed row must name the DBF record at that position exactly (ADMIN, NE_ID and
    WIKIDATAID), and the review must be for this pack's row count and CRC. Anything else fails.
    """
    crc = struct.unpack_from('<I', pack, 28)[0]
    edition = review.get('edition', {})
    if edition.get('count') != len(attributes) or edition.get('crc32') != f'0x{crc:08x}':
        raise ValueError('review edition does not match this pack')
    if review.get('source', {}).get('sha256') != SOURCE_SHA:
        raise ValueError('review source does not match the pinned ZIP')
    lines = ['// SPDX-License-Identifier: GPL-3.0-or-later',
             '// Copyright (c) 2026 Jack Willis',
             '// Generated by build_countries.py --facts from the pinned Natural Earth ZIP and',
             '// data/country-facts-review.json. Only reviewed rows appear.',
             f'constexpr std::uint32_t kFactsEdition = 0x{crc:08x};',
             f'constexpr std::uint32_t kFactsCountryCount = {len(attributes)};',
             'constexpr FactsRow kCountryFacts[] = {']
    previous = -1
    rows = review.get('rows')
    if not isinstance(rows, list) or not rows:
        raise ValueError('review has no rows')
    for entry in rows:
        row = entry.get('row')
        if not isinstance(row, int) or isinstance(row, bool) or not previous < row < len(attributes):
            raise ValueError(f'review row {row!r} is out of order, repeated or out of range')
        previous = row
        record = attributes[row]
        for key, field in (('admin', 'ADMIN'), ('ne_id', 'NE_ID'), ('wikidata', 'WIKIDATAID')):
            if str(entry.get(key)) != record[field]:
                raise ValueError(f'review row {row}: {key} {entry.get(key)!r} is not {record[field]!r}')
        shown = entry.get('show')
        if not isinstance(shown, list) or not shown or len(set(shown)) != len(shown) or \
                any(name not in FACT_FIELDS for name in shown):
            raise ValueError(f'review row {row}: unknown or empty show list')
        values = []
        for name in FACT_FIELDS:
            value = record[FACT_FIELDS[name]] if name in shown else ''
            if name in shown and not 1 <= len(value) <= 40:
                raise ValueError(f'review row {row}: {name} is empty or too long')
            if any(not 32 <= ord(c) <= 126 or c in '"\\' for c in value):
                raise ValueError(f'review row {row}: {name} is not plain ASCII')
            values.append(f'"{value}"')
        title = packed_name(record['ADMIN'])
        lines.append(f'    {{{row}, {", ".join(values)}}}, // {title}')
    return '\n'.join(lines + ['};', ''])



MAP_NAME_FORMS = 3  # the array size in src/data/countries.cpp


def words(name):
    return ' %s ' % ' '.join(''.join(c if c.isalnum() else ' ' for c in packed_name(name).lower()).split())


def map_names_source(attributes, shown, pack, document):
    """C++ table of each listed country's map names by GPOL row, longest first, and the leading rank.

    `shown` holds the pack's names. An entry must name its DBF record exactly, a name taken from a
    source field must equal it, and a name that also occurs in another country's names must say why
    it may be used. Formal names and search aliases are checked and left out of the table.
    """
    if document.get('format') != 'Poodle Earth country map names, version 1':
        raise ValueError('map names: format')
    rank = document.get('leading_label_rank')
    if not isinstance(rank, int) or isinstance(rank, bool) or not 0 <= rank <= 10:
        raise ValueError('map names: leading_label_rank')

    def checked(name, record, admin):
        if not isinstance(name, dict) or set(name) != {'text', 'source'}:
            raise ValueError(f'map names: {admin!r} has a name without text and source')
        text, source = name['text'], name['source']
        if not isinstance(text, str) or not 1 <= len(text) <= 95 or text != text.strip() or \
                any(not 32 <= ord(c) <= 126 or c in '"\\' for c in text):
            raise ValueError(f'map names: {text!r} is not plain ASCII')
        if source == 'ABBREV initials':
            wanted = record['ABBREV'].replace('.', '').replace(' ', '')
        elif source in ('ADMIN', 'NAME', 'NAME_EN', 'FORMAL_EN'):
            wanted = packed_name(record[source])
        elif isinstance(source, str) and source[:1] == '#' and source[1:].isdigit():
            wanted = text
        else:
            raise ValueError(f'map names: unknown source {source!r}')
        if text != wanted:
            raise ValueError(f'map names: {source} of {admin!r} is {wanted!r}, not {text!r}')
        return text

    entries = {}
    aliases = {}
    known = [{words(shown[i]), words(record['ADMIN']), words(record['FORMAL_EN'])}
             for i, record in enumerate(attributes)]
    for entry in document['names']:
        admin = entry.get('admin')
        if set(entry) - {'ambiguity'} != {'admin', 'ne_id', 'wikidata', 'ordinary', 'short', 'formal', 'aliases'}:
            raise ValueError(f'map names: fields of {admin!r}')
        found = [i for i, record in enumerate(attributes)
                 if (record['ADMIN'], record['NE_ID'], record['WIKIDATAID']) ==
                    (admin, str(entry['ne_id']), entry['wikidata'])]
        if len(found) != 1 or found[0] in entries:
            raise ValueError(f'map names: {admin!r} does not match one record')
        row, record = found[0], attributes[found[0]]
        forms = [checked(name, record, admin) for name in [entry['ordinary'], *entry['short']]]
        if len(forms) > MAP_NAME_FORMS or any(len(b) >= len(a) for a, b in zip(forms, forms[1:])):
            raise ValueError(f'map names: {admin!r} needs at most {MAP_NAME_FORMS} names, each shorter than the last')
        if forms == [shown[row]]:
            raise ValueError(f'map names: {admin!r} changes nothing')
        if entry['formal'] is not None:
            checked(entry['formal'], record, admin)
        for alias in entry['aliases']:
            if not isinstance(alias, str) or not words(alias).strip() or words(alias) in aliases:
                raise ValueError(f'map names: alias {alias!r} is empty or given twice')
            aliases[words(alias)] = row
        entries[row] = forms, entry.get('ambiguity')
        known[row].update(words(form) for form in forms)
    if not entries:
        raise ValueError('map names: no names')
    for row, (forms, reason) in entries.items():
        shared = [form for form in forms for other, names in enumerate(known)
                  if other != row and any(words(form) in name for name in names)]
        if shared and not str(reason or '').strip():
            raise ValueError(f'map names: {shared[0]!r} also occurs in another country\'s names')
        if reason is not None and not shared:
            raise ValueError(f'map names: {forms[0]!r} is not ambiguous')
    for alias, row in aliases.items():
        if any(other != row and alias in names for other, names in enumerate(known)):
            raise ValueError(f'map names: alias {alias.strip()!r} is another country\'s name')
    lines = ['// SPDX-License-Identifier: GPL-3.0-or-later',
             '// Copyright (c) 2026 Jack Willis',
             '// Generated by build_countries.py --map-names from the pinned Natural Earth ZIP and',
             "// data/country-map-names.json. Rows not listed use the pack's name.",
             f'constexpr std::uint32_t kMapNamesEdition = 0x{struct.unpack_from("<I", pack, 28)[0]:08x};',
             f'constexpr int kLeadingCountryRank = {rank};',
             'constexpr MapNames kCountryMapNames[] = {']
    for row in sorted(entries):
        forms = entries[row][0]
        lines.append('    {%d, {%s}, %d},' % (row, ', '.join(f'"{form}"' for form in forms), len(forms)))
    return '\n'.join(lines + ['};', ''])


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('source')
    parser.add_argument('output')
    parser.add_argument('--labels')
    parser.add_argument('--facts', nargs=2, metavar=('REVIEW', 'OUTPUT'))
    parser.add_argument('--map-names', nargs=2, metavar=('REVIEW', 'OUTPUT'))
    args = parser.parse_args()
    review = read_reviewed(args.facts[0]) if args.facts else None
    map_names = read_reviewed(args.map_names[0]) if args.map_names else None
    attributes = []
    countries = read_source(args.source, attributes)
    data = encode(countries)
    if args.labels:
        with open(args.labels, 'w', encoding='ascii') as output:
            output.write(label_source(countries, attributes, data))
    if args.facts:
        table = facts_source(attributes, data, review)
        with open(args.facts[1], 'w', encoding='ascii') as output:
            output.write(table)
    if args.map_names:
        table = map_names_source(attributes, [name for name, _ in countries], data, map_names)
        with open(args.map_names[1], 'w', encoding='ascii') as output:
            output.write(table)
    with open(args.output, 'wb') as output:
        output.write(data)
    print(len(data), hashlib.sha256(data).hexdigest())

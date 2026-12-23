#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
import importlib.util
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('builder',ROOT/'tools/places-builder/build_places.py')
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
assert m.encode([(1,'Front',0,0),(2,'Back',150,0)])==(ROOT/'tests/data/places.gplc').read_bytes()
records=m.source(ROOT/'data/wikidata-cities-20261101.json')
assert len(records)==19 and all(r[0]!=3139 for r in records)
assert m.encode([(1,'Front',0,0,0),(2,'Back',150,0,3)],2)==(ROOT/'tests/data/places-v2.gplc').read_bytes()
assert m.encode(records)==(ROOT/'tests/data/cities-starter19.gplc').read_bytes()
# The bundled pack: population >= 1,000,000, at most 30 per country, from the pinned large snapshot.
large=m.large_source(ROOT/'data/wikidata-cities-large-20261102.json')
assert 300<=len(large)<=500 and len(large)<=4096, len(large)
assert m.encode(large,2)==(ROOT/'data/cities.gplc').read_bytes()
assert [sum(r[4]==t for r in large) for t in range(4)]==[27,42,44,189]
assert len({r[0] for r in large})==len(large)
names={r[1] for r in large}
assert {'Shanghai','London','Cairo','Sao Paulo'} & {m.ascii_name(n).decode() for n in names}
# Berlin (Q64) comes from the pinned include response and replaces East Berlin (Q56037), which the
# large response returns; the rest of the selection is what the large response alone gives.
import json
lr=json.loads((ROOT/'data/wikidata-cities-large-20261102.json').read_bytes())['results']['bindings']
inc=json.loads((ROOT/'data'/m.INCLUDE_NAME).read_bytes())['results']['bindings']
assert [b['item']['value'].rsplit('/',1)[1] for b in inc]==['Q64']
assert any(b['item']['value'].endswith('/Q56037') for b in lr) and 56037 in m.EXCLUDED
assert [r[1:] for r in large if r[0]==64]==[('Berlin',13.383333333,52.516666666,2)]
assert not [r for r in large if r[0]==56037]
assert [r for r in large if r[0]!=64]==m.select_large(lr)
import hashlib,shutil,tempfile
with tempfile.TemporaryDirectory() as d:
    shutil.copy(ROOT/'data/wikidata-cities-large-20261102.json',d)
    target=Path(d)/'wikidata-cities-large-20261102.json'
    # A changed include response fails its hash.
    (Path(d)/m.INCLUDE_NAME).write_bytes((ROOT/'data'/m.INCLUDE_NAME).read_bytes()+b' ')
    try:m.large_source(target)
    except ValueError as e:assert 'include hash' in str(e)
    else:raise AssertionError('changed include response accepted')
    # An include response that repeats an item of the large response is refused, even when pinned.
    repeat=json.dumps({'results':{'bindings':lr[:1]}}).encode()
    (Path(d)/m.INCLUDE_NAME).write_bytes(repeat)
    pinned=m.INCLUDE_SHA;m.INCLUDE_SHA=hashlib.sha256(repeat).hexdigest()
    try:m.large_source(target)
    except ValueError as e:assert 'repeats' in str(e)
    else:raise AssertionError('repeated item accepted')
    finally:m.INCLUDE_SHA=pinned
# A display-name override changes the shown text of its own record and nothing else.
bindings=__import__('json').loads((ROOT/'data/wikidata-cities-large-20261102.json').read_bytes())['results']['bindings']
label={int(b['item']['value'].rsplit('/Q',1)[1]):b['itemLabel']['value'] for b in bindings}
assert m.DISPLAY_NAMES=={116170766:('Madrid city','Madrid')}
assert all(label[q]==source for q,(source,_) in m.DISPLAY_NAMES.items())
overrides=m.DISPLAY_NAMES;m.DISPLAY_NAMES={}
plain=m.select_large(bindings+inc);m.DISPLAY_NAMES=overrides
assert [r for r in large if r[0] not in overrides]==[r for r in plain if r[0] not in overrides]
assert [r[1:] for r in large if r[0]==116170766]==[('Madrid',-3.68760088,40.40841191,2)]
assert [r[1:] for r in plain if r[0]==116170766]==[('Madrid city',-3.68760088,40.40841191,2)]
m.DISPLAY_NAMES={116170766:('Madrid',' Madrid')}
try:m.select_large(bindings)
except ValueError:pass
else:raise AssertionError('override applied to a record whose source label differs')
m.DISPLAY_NAMES=overrides
raw=__import__('json').loads((ROOT/'data/wikidata-cities-large-20261102.json').read_bytes())['results']['bindings']
# The snapshot returns a second item for Tokyo and for Cali (see EXCLUDED). Without the exclusion
# both items of each pair are selected and the pack draws the city twice; with it, only the item
# for the settlement remains. Other same-name places are not affected by this check.
pairs={1490:7473516,51103:23696223}
assert {7473516,23696223}<=m.EXCLUDED
kept=m.EXCLUDED;m.EXCLUDED=kept-set(pairs.values())
unfiltered={r[0] for r in m.select_large(raw)};m.EXCLUDED=kept
assert set(pairs)|set(pairs.values())<=unfiltered
chosen={r[0] for r in large}
assert set(pairs)<=chosen and not set(pairs.values())&chosen
# No country contributes more than the cap: China would otherwise supply about half the pack.
china=[b for b in raw if b['country']['value'].endswith('/Q148') and float(b['pop']['value'])>=m.MIN_POPULATION]
assert len(china)>m.PER_COUNTRY
chosen={r[0] for r in large}
assert sum(1 for b in china if int(b['item']['value'].rsplit('/Q',1)[1]) in chosen)==m.PER_COUNTRY
# The largest city of a capped country is kept, the smallest dropped.
china.sort(key=lambda b:(-float(b['pop']['value']),int(b['item']['value'].rsplit('/Q',1)[1])))
assert int(china[0]['item']['value'].rsplit('/Q',1)[1]) in chosen and int(china[-1]['item']['value'].rsplit('/Q',1)[1]) not in chosen
# Transliteration is explicit: letters NFKD leaves behind are mapped, anything else is an error.
assert m.ascii_name('Diyarbak\u0131r')==b'Diyarbakir' and m.ascii_name('Th\u1ee7 \u0110\u1ee9c')==b'Thu Duc'
assert m.ascii_name('S\u00e3o Paulo')==b'Sao Paulo' and m.ascii_name('\u00c5lesund')==b'Alesund'
for bad in ['\u5317\u4eac','\u0e01']:
    try:m.ascii_name(bad)
    except ValueError:pass
    else:raise AssertionError('untransliterated name accepted')
for records in [[(1,'Bad',181,0)],[(0,'Bad',0,0)],[(1,'Bad\0',0,0)],[(1,'A',0,0),(1,'B',1,1)]]:
    try:m.encode(records)
    except ValueError:pass
    else:raise AssertionError('accepted invalid input')
def row(q,name,pop,country=None,coord='Point(1 2)'):
    r={'item':{'value':'http://www.wikidata.org/entity/Q%d'%q},'itemLabel':{'value':name},'coord':{'value':coord},'pop':{'value':str(pop)}}
    if country:r['country']={'value':'http://www.wikidata.org/entity/Q%d'%country}
    return r
M=m.MIN_POPULATION
picked=m.select_large([row(10,'AtMin',M,1),row(11,'BelowMin',M-1,2),row(3139,'Dept',5*M,3),
    row(20,'Dup',M+1,4),row(20,'Dup',4*M,4),row(30,'NoCountryA',M),row(31,'NoCountryB',M),row(12,'Mid',2*M,5)])
assert [r[0] for r in picked]==[20,12,10,30,31],picked
assert [r[4] for r in picked]==[2,3,3,3,3]
assert [m.tier_of(p) for p in (M,2499999,2500000,4999999,5000000,9999999,10000000)]==[3,3,2,2,1,1,0]
assert m.encode([(1,'A',0,0,2)],2)[24+20]==2
for bad in [[(1,'A',0,0,4)],[(1,'A',0,0)],[(1,'A',0,0,-1)]]:
    try:m.encode(bad,2)
    except ValueError:pass
    else:raise AssertionError('accepted invalid tier')
assert [r[1] for r in picked][0]=='Dup'
# A repeated Q keeps its largest population; and the one record per Q is what is counted against the cap.
capped=m.select_large([row(100+i,'C%d'%i,M+i,7) for i in range(m.PER_COUNTRY+3)])
assert len(capped)==m.PER_COUNTRY and capped[0][0]==100+m.PER_COUNTRY+2 and capped[-1][0]==103
try:m.encode([(1,'A',0,0,0)],1)
except ValueError:pass
else:raise AssertionError('v1 accepted a tier')
assert m.ascii_name(' Pad ')==b'Pad'
# Cities without a country each count as their own country, so the cap never merges them.
loose=m.select_large([row(500+i,'L%d'%i,M+i) for i in range(m.PER_COUNTRY+3)])
assert len(loose)==m.PER_COUNTRY+3
print('ok')

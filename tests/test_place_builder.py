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
import hashlib,json
# The bundled pack: the capped selection below, plus the reviewed additions (#429) and capitals (#151).
pack=m.large_source(ROOT/'data/wikidata-cities-large-20261102.json')
assert m.encode(pack,2)==(ROOT/'data/cities.gplc').read_bytes()
assert len(pack)==384 and [sum(r[4]==t for r in pack) for t in range(4)]==[27,45,81,231]
assert hashlib.sha256(m.encode(pack,2)).hexdigest()=='1f2fd3df07bb1b77f12e05b7ca16d148178a0c245e4a562f431d0f5a10b28fed'
# The capped selection: population >= 1,000,000, at most 30 per country, from the pinned large
# snapshot. It is byte for byte the pack that shipped before the additions, so none was displaced.
large=m.capped_source(ROOT/'data/wikidata-cities-large-20261102.json')
assert 300<=len(large)<=500 and len(large)<=4096, len(large)
assert hashlib.sha256(m.encode(large,2)).hexdigest()=='beda7b6ad31d5f3c6a851b1f14c472f27e24b6484fb7f9eb81b9dab0d7d2d475'
assert len(large)==302 and [r[:4] for r in pack[:302]]==[r[:4] for r in large]
# The classes come from Natural Earth's MIN_ZOOM, with the one exception below (#38). Population is only the floor.
classes_raw=(ROOT/'data'/m.CLASSES_NAME).read_bytes();classes=m.read_classes(classes_raw)
assert [m.class_of(z) for z in (1.7,2.7,2.8,3.7,3.8,4.0,4.1,None)]==[0,0,1,1,2,2,3,3]
shown={r[1]:r[4] for r in pack}
assert {n:shown[n] for n in ('Cairo','Giza','New Cairo','Shobra Elkhema','Paris','Delhi','Shenzhen')}=={
    'Cairo':0,'Giza':3,'New Cairo':3,'Shobra Elkhema':3,'Paris':0,'Delhi':0,'Shenzhen':3}
# One reviewed exception: Delhi takes the rank of New Delhi, which the atlas does not show apart.
assert {r[0]:(r[1],r[4]) for r in pack}=={**classes,1353:('Delhi',0)} and classes[1353]==('Delhi',2)
def classes_stop(message,change):
    d=json.loads(classes_raw);change(d['cities'])
    try:m.with_classes(pack,m.read_classes(json.dumps(d).encode()))
    except ValueError as e:assert message in str(e),e
    else:raise AssertionError('accepted: '+message)
classes_stop('run rank_cities.py again',lambda c:c.pop())                      # a city without a rank
classes_stop('run rank_cities.py again',lambda c:c[0].update(name='New York')) # an old name
classes_stop('run rank_cities.py again',lambda c:c.append(dict(c[0],item='Q999999999')))
classes_stop('twice',lambda c:c.append(c[0]))
classes_stop('fields',lambda c:c[0].update(note='x'))
classes_stop('match',lambda c:c[0].update(min_zoom=None))
classes_stop('match',lambda c:c[0].update(match='guess'))
for zoom in ('1',True,-1,21,float('nan')):classes_stop('zoom',lambda c:c[0].update(min_zoom=zoom))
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
import shutil,tempfile
with tempfile.TemporaryDirectory() as d:
    shutil.copy(ROOT/'data/wikidata-cities-large-20261102.json',d)
    target=Path(d)/'wikidata-cities-large-20261102.json'
    # A changed include response fails its hash.
    (Path(d)/m.INCLUDE_NAME).write_bytes((ROOT/'data'/m.INCLUDE_NAME).read_bytes()+b' ')
    try:m.capped_source(target)
    except ValueError as e:assert 'include hash' in str(e)
    else:raise AssertionError('changed include response accepted')
    # An include response that repeats an item of the large response is refused, even when pinned.
    repeat=json.dumps({'results':{'bindings':lr[:1]}}).encode()
    (Path(d)/m.INCLUDE_NAME).write_bytes(repeat)
    pinned=m.INCLUDE_SHA;m.INCLUDE_SHA=hashlib.sha256(repeat).hexdigest()
    try:m.capped_source(target)
    except ValueError as e:assert 'repeats' in str(e)
    else:raise AssertionError('repeated item accepted')
    finally:m.INCLUDE_SHA=pinned
# The reviewed additions: exactly the approved items, by Q number and name.
approved={65:'Los Angeles',90:'Paris',340:'Montreal',1335:'Montevideo',1348:'Kolkata',1352:'Chennai',
    1353:'Delhi',1354:'Dhaka',1486:'Buenos Aires',1741:'Vienna',1781:'Budapest',1899:'Kyiv',3616:'Tehran',
    3624:'Addis Ababa',3630:'Jakarta',3692:'Riyadh',3838:'Kinshasa',5806:'Mecca',8646:'Hong Kong',
    23430:'Ulaanbaatar',35765:'Osaka'}
added=pack[302:323];capitals=pack[323:]
assert {r[0]:r[1] for r in added}==approved and len(added)==21
# What the additions repeat in the pack: nothing. (Names already shared by shipped cities may stay.)
shown=[m.ascii_name(r[1]) for r in pack]
assert all(shown.count(m.ascii_name(n))==1 for n in approved.values())
# The identity response names the same items, and its best-rank population is the one used.
def rows(name):return json.loads((ROOT/'data'/name).read_bytes())['results']['bindings']
def q(b):return int(b['item']['value'].rsplit('/Q',1)[1])
identity_raw=(ROOT/'data/wikidata-cities-reviewed-identity-20261225.json').read_bytes()
assert hashlib.sha256(identity_raw).hexdigest()=='85b0b2a59ab438593fde233fb0784516fc937733e01e9ce4ca54c6365c5e16eb'
identity={}
for b in rows('wikidata-cities-reviewed-identity-20261225.json'):identity.setdefault(q(b),[]).append(b)
reviewed=rows(m.REVIEWED_NAME)
assert set(identity)==set(approved)=={q(b) for b in reviewed} and len(reviewed)==21
for b in reviewed:
    seen=identity[q(b)]
    assert all(s['label']['value']==b['itemLabel']['value'] and s['description']['value'] for s in seen)
    assert max(float(s['pop']['value']) for s in seen)==float(b['pop']['value']) and 'year' in seen[0]
# Hong Kong is in the large response too, past the cap; it is the same record there. The others are not.
both=[b for b in lr if q(b) in approved]
assert [q(b) for b in both]==[8646] and not [r for r in large if r[0]==8646]
assert all(both[0][k]['value']==b[k]['value'] for b in reviewed if q(b)==8646 for k in ('coord','pop','country'))
# With the cap, the additions would displace shipped cities. That is why they are outside it.
squeezed={r[0] for r in m.select_large(lr+inc+[b for b in reviewed if q(b)!=8646])}
assert sorted(r[1] for r in large if r[0] not in squeezed)==['Aurangabad','Guwahati','Navi Mumbai']
def refused(message,bindings,selected=large):
    try:m.add_reviewed(selected,bindings)
    except ValueError as e:assert message in str(e),e
    else:raise AssertionError('accepted: '+message)
def changed(**values):return [dict(reviewed[0],**{k:{'value':v} for k,v in values.items()})]+reviewed[1:]
assert [r[:4] for r in m.add_reviewed(large,reviewed)]==[r[:4] for r in pack[:323]]
refused('not added',changed(pop='999999'))                 # under the floor
refused('not added',changed(item='http://www.wikidata.org/entity/Q3139')) # an excluded item
refused('already selected',[b for b in lr if q(b)==large[0][0]])
refused('repeats a name',changed(itemLabel=large[0][1]))
refused('repeats a name',changed(itemLabel=reviewed[1]['itemLabel']['value']))
with tempfile.TemporaryDirectory() as d:
    for name in ('wikidata-cities-large-20261102.json',m.INCLUDE_NAME):shutil.copy(ROOT/'data'/name,d)
    (Path(d)/m.REVIEWED_NAME).write_bytes((ROOT/'data'/m.REVIEWED_NAME).read_bytes()+b' ')
    try:m.large_source(Path(d)/'wikidata-cities-large-20261102.json')
    except ValueError as e:assert 'reviewed hash' in str(e)
    else:raise AssertionError('changed reviewed response accepted')
# The national capitals (#151): exactly the approved items. Wikidata names each as the only current capital of
# one country, the one in the entry. For Managua that is the item of the city, not of the municipality.
capital_rows=rows(m.CAPITALS_NAME)
assert {q(b) for b in capital_rows}=={r[0] for r in capitals}=={q_ for q_,e in m.CURATION.items() if e['response']=='capitals'}
assert len(capitals)==len(capital_rows)==61
names_capital={}
capital_identity_raw=(ROOT/'data/wikidata-capitals-identity-20270102.json').read_bytes()
assert hashlib.sha256(capital_identity_raw).hexdigest()=='0c4438cfd7ebd4104b7579fb902146fe24bac52e171d0c595b245222597f3cc3'
for b in rows('wikidata-capitals-identity-20270102.json'):
    assert b['capital']['value']==b['item']['value']                             # no second capital
    names_capital.setdefault(q(b),set()).add(b['country']['value'].rsplit('/',1)[1]) # Athens has two statements
names_capital[3274]=names_capital.pop(131546626)
assert names_capital=={q_:{e['expect']['country']} for q_,e in m.CURATION.items() if e['response']=='capitals'}
assert len({c for (c,) in names_capital.values()})==61
# They need no population, unlike the large cities, but a repeated name still needs a decision.
assert sum(float(b['pop']['value'])<m.MIN_POPULATION for b in capital_rows)==59
before=pack[:323]
assert [r[:4] for r in m.add_reviewed(before,capital_rows,0)]==[r[:4] for r in pack]
refused('not added',capital_rows,before)
def repeat(change,message):
    kept=m.CURATION;m.CURATION={**kept,3070:dict(kept[3070])};change(m.CURATION[3070])
    try:m.add_reviewed(before,capital_rows,0)
    except ValueError as e:assert message in str(e),e
    else:raise AssertionError('accepted: '+message)
    finally:m.CURATION=kept
repeat(lambda e:e.pop('shares_name'),'repeats a name')
repeat(lambda e:e.update(shares_name='Q60'),'repeats a name')
try:m.add_reviewed([r for r in before if r[0]!=16553],capital_rows,0)
except ValueError as e:assert 'shares_name had no effect' in str(e),e
else:raise AssertionError('a useless shares_name accepted')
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
# The reviewed decisions come from data/city-curation.json. Its entries are written out here so that a
# change to the file is also a change to this test.
import copy
curation_raw=(ROOT/'data/city-curation.json').read_bytes()
document=json.loads(curation_raw);entries=m.read_curation(curation_raw)
assert entries==m.CURATION and len(entries)==88
assert m.EXCLUDED=={3139,7473516,23696223,56037}
assert {q for q,e in entries.items() if e['action']=='add'}==set(approved)|{64}|{r[0] for r in capitals}
assert {q:e['instead'] for q,e in entries.items() if 'instead' in e}=={7473516:'Q1490',23696223:'Q51103',56037:'Q64'}
def stops(message,call,*args):
    try:call(*args)
    except ValueError as e:assert message in str(e),e
    else:raise AssertionError('accepted: '+message)
def at(d,item):return next(e for e in d['entries'] if e['item']==item)
def file_stops(message,change):
    d=copy.deepcopy(document);change(d);stops(message,m.read_curation,json.dumps(d).encode())
# A file that is not well formed, or that decides one item twice.
file_stops('format',lambda d:d.update(format='version 2'))
file_stops('more than one entry',lambda d:d['entries'].append(dict(d['entries'][0])))
file_stops('more than one entry',lambda d:d['entries'].append(dict(at(d,'Q116170766'),name='Madrid (Spain)')))
file_stops('more than one entry',lambda d:d['entries'].append({**at(d,'Q65'),'action':'exclude','response':'large'}))
stops('repeated key',m.read_curation,curation_raw.replace(b'"name": "Madrid"',b'"name": "Madrid", "name": "Toledo"'))
for item in ('Q0','64','Q64 ','Q-1',64,None):file_stops('item',lambda d:at(d,'Q64').update(item=item))
file_stops('action',lambda d:at(d,'Q64').update(action='move'))
file_stops('fields',lambda d:at(d,'Q64').update(latitude=1))
file_stops('fields',lambda d:at(d,'Q64').update(name='Berlin'))
file_stops('fields',lambda d:at(d,'Q64').pop('reason'))
file_stops('no reason or review',lambda d:at(d,'Q64').update(reason=' '))
file_stops('response',lambda d:at(d,'Q64').update(response='large'))
file_stops('response',lambda d:at(d,'Q56037').update(response='include'))
file_stops('expect',lambda d:at(d,'Q64')['expect'].pop('country'))
file_stops('instead',lambda d:at(d,'Q56037').update(instead='Q56037'))
file_stops('fields',lambda d:at(d,'Q56037').update(rank_as=at(d,'Q1353')['rank_as']))
for bad_rank in (None,{'item':'Q987','name':'New Delhi'},{'item':'Q1353','name':'Delhi','min_zoom':2.1},{'item':'Q987','name':'New Delhi','min_zoom':'2'}):
    file_stops('rank_as',lambda d:at(d,'Q1353').update(rank_as=bad_rank))
file_stops('shares_name',lambda d:at(d,'Q3070').update(shares_name='Q3070'))
file_stops('fields',lambda d:at(d,'Q56037').update(shares_name='Q64'))
file_stops('instead is excluded too',lambda d:at(d,'Q56037').update(instead='Q7473516'))
for name in ('',' Madrid','Madrid city','x'*96,7):file_stops('name',lambda d:at(d,'Q116170766').update(name=name))
file_stops('untransliterated',lambda d:at(d,'Q116170766').update(name='\u5317\u4eac'))
# A file that is well formed but does not fit the responses.
responses={'starter':rows('wikidata-cities-20261101.json'),'large':lr,'include':inc,'reviewed':reviewed,'capitals':capital_rows}
for response,bindings_ in responses.items():m.check_response(entries,response,bindings_)
def entry(which,**changes):
    d=copy.deepcopy(document);at(d,which).update(changes);return m.read_curation(json.dumps(d).encode())
stops('Q999999999 is not in the large response',m.check_response,entry('Q7473516',item='Q999999999'),'large',lr)
# A Q number that belongs to another place in the same response: here Beijing in place of East Berlin.
stops('Q956: the large response has',m.check_response,entry('Q56037',item='Q956'),'large',lr)
stops('Q56037',m.check_response,entry('Q56037',expect={'label':'East Berlin','country':'Q183'}),'large',lr)
stops('Q65',m.check_response,entry('Q65',expect={'label':'Los Angeles','country':'Q142'}),'reviewed',reviewed)
# The upstream label or country changed since the review.
def upstream(bindings_,item,key,value):
    return [dict(b,**{key:{'value':value}}) if q(b)==item else b for b in bindings_]
stops('Q56037',m.check_response,entries,'large',upstream(lr,56037,'itemLabel','Berlin'))
stops('Q7473516',m.check_response,entries,'large',upstream(lr,7473516,'country','http://www.wikidata.org/entity/Q183'))
stops('Q3139',m.check_response,entries,'starter',upstream(responses['starter'],3139,'itemLabel','Nice'))
# An addition nobody reviewed, or an entry left behind when its item goes.
without={k:v for k,v in entries.items() if k!=90}
stops('Q90 is in the reviewed response without an entry',m.check_response,without,'reviewed',reviewed)
stops('Q90 is not in the reviewed',m.check_response,entries,'reviewed',[b for b in reviewed if q(b)!=90])
# Every entry has to show in the pack that comes out.
m.check_effect(entries,pack)
gone=lambda *items:[r for r in pack if r[0] not in items]
stops('Q90: add had no effect',m.check_effect,entries,gone(90))
stops('Q116170766: rename had no effect',m.check_effect,entries,gone(116170766))
stops('Q116170766: not renamed',m.check_effect,entries,[(r[0],'Madrid city',*r[2:]) if r[0]==116170766 else r for r in pack])
stops('Q7473516: exclude had no effect',m.check_effect,entries,pack+[(7473516,'Tokyo',139.7,35.6,0)])
stops('Q1490 is not in the pack',m.check_effect,entries,gone(1490))
# An exclusion of a city that the rules leave out already changes nothing, so it is refused. The entries
# are judged together, on the real response: China has more cities over the floor than the limit.
def excluding(*items,base=entries):
    labels={q(b):b for b in lr}
    return {**base,**{i:{'action':'exclude','item':'Q%d'%i,'response':'large','reason':'Test.','review':'#53',
        'expect':{'label':labels[i]['itemLabel']['value'],'country':labels[i]['country']['value'].rsplit('/',1)[1]}} for i in items}}
def exclusions(changed_entries,bindings_=lr+inc):
    m.check_exclusions(changed_entries,'large',lambda out:m.select_large(bindings_,excluded=out))
ranked=list(dict.fromkeys(q(b) for b in china))
last,over=ranked[m.PER_COUNTRY-1:m.PER_COUNTRY+1]
exclusions(entries)
stops('Q1011201: exclude had no effect',exclusions,excluding(1011201)) # Yuyao, over the limit
exclusions(excluding(last))
stops('Q%d: exclude had no effect'%over,exclusions,excluding(over))
# Another exclusion can bring the 31st city in, so excluding both is two decisions. A useful entry
# does not hide a useless one, and two useless ones do not hide each other.
exclusions(excluding(last,over))
stops('Q1011201: exclude had no effect',exclusions,excluding(last,1011201))
stops('had no effect',exclusions,excluding(over,1011201))
# An addition inside the limit can push the 30th city out, and then its exclusion does nothing.
pushed=lr+inc+[{**next(b for b in lr if q(b)==ranked[0]),'item':{'value':'http://www.wikidata.org/entity/Q999999999'}}]
stops('Q%d: exclude had no effect'%last,exclusions,excluding(last),pushed)
# A name that differs from its label only by what the pack folds away is no change either.
def renaming(label,name):
    d=copy.deepcopy(document);at(d,'Q116170766').update(name=name,expect={'label':label,'country':'Q29'})
    return m.read_curation(json.dumps(d).encode())
stops('name',renaming,'S\u00e3o Paulo','Sao Paulo')
renaming('S\u00e3o Paulo','St Paul');renaming('\u5317\u4eac','Beijing')
# A taken rank that leaves the city in its own class changes nothing.
stops('Q1353: rank_as had no effect',m.with_classes,pack,classes,entry('Q1353',rank_as={'item':'Q987','name':'New Delhi','min_zoom':4.0}))
# The build itself makes these checks.
def build_stops(message,changed_entries,build=m.large_source,response='wikidata-cities-large-20261102.json'):
    kept=m.CURATION;m.CURATION=changed_entries
    try:stops(message,build,ROOT/'data'/response)
    finally:m.CURATION=kept
build_stops('Q90 is in the reviewed response without an entry',without)
build_stops('Q1011201: exclude had no effect',excluding(1011201))
build_stops('Q56037',entry('Q56037',expect={'label':'East Berlin','country':'Q183'}))
build_stops('Q64 is in the include response without an entry',{k:v for k,v in entries.items() if k!=64})
build_stops('Q999999999 is not in the pack',entry('Q56037',instead='Q999999999'))
build_stops('Q3139',entry('Q3139',expect={'label':'Nice'}),m.source,'wikidata-cities-20261101.json')
print('ok')

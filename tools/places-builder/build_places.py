#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Build GPLC v1 from the pinned Wikidata structured-data snapshot; stdlib only."""
import argparse
import hashlib
import json
import math
import os
import re
import struct
import unicodedata
import zlib
SOURCE_SHA='cbd362a13849bbd00b78d43c29937a383e79796524f87d754f2b8e179cc3c9da'
LARGE_SHA='88958f1d3f969c3d2423f299e2c460b397ff1af7dd3c61273d0a3098d569b98f'
# Reviewed additions (query: cities-include.sparql), retained next to the large snapshot and merged
# into it before selection; they pass the same population floor and per-country cap.
INCLUDE_NAME='wikidata-cities-include-20261206.json'
INCLUDE_SHA='b654153da4582deaf125b8d3c3c78ef51eb8e8dc5f7371a2a2d98e61a450f663'
# Large cities reviewed one by one and approved on 2026-12-25 (query: cities-reviewed.sparql, #429).
# They pass the same population floor and are added after the selection, outside the per-country cap,
# so they displace no city. A response whose items are not all added is refused.
REVIEWED_NAME='wikidata-cities-reviewed-20261225.json'
REVIEWED_SHA='787539c5220ab53d2eff7ec47633b9770c035077962ee3193305c363b289cdb5'
# National capitals reviewed one by one and approved on 2027-01-02 (query: capitals.sparql, #151). They are
# added like the large cities above, but need no population: most are under the floor.
CAPITALS_NAME='wikidata-capitals-20270102.json'
CAPITALS_SHA='f1582e3d3be58f7702be9072b449d4c4cf9c43ff2e672c1bb5abd3ea1ef0d472'
# Selection rule for the large snapshot (query: cities-large.sparql, population >= 1,000,000 there).
MIN_POPULATION=1000000
PER_COUNTRY=30
# The size class (tier) of a bundled city: the last Natural Earth MIN_ZOOM in class 0, 1 and 2; later, or
# no zoom, is class 3. The cuts are Natural Earth's own steps, so no city of equal rank is split off. They
# decide which cities are marked and named at which zoom. rank_cities.py writes the zooms.
CLASSES_NAME='city-classes.json'
CLASS_ZOOMS=(2.7,3.7,4.0)
def class_of(zoom):
    if zoom is None:return len(CLASS_ZOOMS)
    return next((i for i,last in enumerate(CLASS_ZOOMS) if zoom<=last),len(CLASS_ZOOMS))
def read_classes(raw):
    """Q number -> (name, class), from the bytes of the class file."""
    document=json.loads(raw,object_pairs_hook=unique_keys)
    if document.get('format')!='Poodle Earth city classes, version 1':raise ValueError('classes: format')
    classes={}
    for entry in document['cities']:
        if set(entry)!={'item','name','min_zoom','match'}:raise ValueError('classes: fields')
        qid=qid_of(entry['item']);zoom=entry['min_zoom']
        if qid in classes:raise ValueError('classes: Q%d twice'%qid)
        if (zoom is None)!=(entry['match'] in ('none','more than one')) or entry['match'] not in ('none','more than one','item','name'):raise ValueError('classes: Q%d: match'%qid)
        if zoom is not None and not (type(zoom) in (int,float) and 0<=zoom<=20):raise ValueError('classes: Q%d: zoom'%qid)
        classes[qid]=(entry['name'],class_of(zoom))
    return classes
def with_classes(cities,classes,curation={}):
    """The cities with their classes. The file must list exactly these cities under these names, so a
    changed catalog cannot ship with an old ranking. An entry's rank_as takes the place of the city's own rank."""
    listed={q:name for q,(name,_) in classes.items()};shown={r[0]:r[1] for r in cities}
    if listed!=shown:
        raise ValueError('classes: run rank_cities.py again: %s'%sorted(q for q in listed.keys()|shown.keys() if listed.get(q)!=shown.get(q))[:5])
    ranks={q:c for q,(_,c) in classes.items()}
    for qid,entry in curation.items():
        if 'rank_as' not in entry:continue
        taken=class_of(entry['rank_as']['min_zoom'])
        if ranks.get(qid,taken)==taken:raise ValueError('curation: Q%d: rank_as had no effect'%qid)
        ranks[qid]=taken
    return [(*r[:4],ranks[r[0]]) for r in cities]
# Population tiers, for a selection that no ranking file covers: the smallest population that still belongs
# to tier 0, 1 and 2; anything else (down to MIN_POPULATION) is tier 3.
TIER_FLOORS=(10000000,5000000,2500000)
def tier_of(population):
    for tier,floor in enumerate(TIER_FLOORS):
        if population>=floor:return tier
    return len(TIER_FLOORS)
# Letters that NFKD does not decompose into ASCII plus a combining mark.
TRANSLIT={'\u0131':'i','\u0110':'D','\u0111':'d','\u00d8':'O','\u00f8':'o','\u0141':'L','\u0142':'l','\u00df':'ss','\u00c6':'AE','\u00e6':'ae','\u0152':'OE','\u0153':'oe'}
def ascii_name(name):
    folded=unicodedata.normalize('NFKD',''.join(TRANSLIT.get(c,c) for c in name))
    kept=''.join(c for c in folded if unicodedata.category(c)[0]!='M')
    if not kept.isascii():raise ValueError('untransliterated character in %r'%name)
    return kept.encode('ascii').strip()
# The reviewed decisions about single cities: which items to leave out, show under another name or
# add, and what the retained response says about each. Every entry must fit its response and take
# effect in the pack; one that does neither stops the build.
CURATION_NAME='city-curation.json'
ENTRY_FIELDS={'exclude':{'instead'},'rename':{'name','rank_as'},'add':{'rank_as','shares_name'}}
ADDITION_RESPONSES={'include','reviewed','capitals'}
def qid_of(text):
    if not isinstance(text,str) or not re.fullmatch(r'Q[1-9][0-9]*',text):raise ValueError('curation: item %r'%(text,))
    return int(text[1:])
def unique_keys(pairs):
    if len({k for k,_ in pairs})!=len(pairs):raise ValueError('curation: repeated key')
    return dict(pairs)
def same_text(name,label):
    """Whether the pack would show the label as this name anyway. It holds folded ASCII, so an entry that
    only drops the accents of its label changes nothing. A label that cannot be folded needs its name."""
    try:return ascii_name(name)==ascii_name(label)
    except ValueError:return False
def read_curation(raw):
    """Q number -> entry, from the bytes of the curation file. One entry per item, so two decisions
    about the same item cannot disagree."""
    document=json.loads(raw,object_pairs_hook=unique_keys)
    if document.get('format')!='Poodle Earth city curation, version 1':raise ValueError('curation: format')
    entries={}
    for entry in document['entries']:
        qid=qid_of(entry.get('item'));action=entry.get('action')
        def bad(what):return ValueError('curation: Q%d: %s'%(qid,what))
        if qid in entries:raise bad('more than one entry')
        if action not in ENTRY_FIELDS:raise bad('action %r'%(action,))
        required={'action','item','response','expect','reason','review'}|({'name'} if action=='rename' else set())
        if not required<=set(entry)<=required|ENTRY_FIELDS[action]:raise bad('fields')
        if (entry['response'] in ADDITION_RESPONSES)!=(action=='add') or entry['response'] not in ADDITION_RESPONSES|{'starter','large'}:raise bad('response %r'%(entry['response'],))
        if not all(isinstance(entry[k],str) and entry[k].strip() for k in ('reason','review')):raise bad('no reason or review')
        expect=entry['expect']
        if not isinstance(expect,dict) or set(expect)!=({'label'} if entry['response']=='starter' else {'label','country'}):raise bad('expect')
        if not isinstance(expect['label'],str) or not expect['label']:raise bad('expected label')
        if 'country' in expect:qid_of(expect['country'])
        if action=='rename':
            name=entry['name']
            if not isinstance(name,str) or name!=name.strip() or not 1<=len(ascii_name(name))<=95 or same_text(name,expect['label']):raise bad('name %r'%(name,))
        if 'instead' in entry and qid_of(entry['instead'])==qid:raise bad('instead')
        if 'rank_as' in entry:
            source=entry['rank_as']
            if not isinstance(source,dict) or set(source)!={'item','name','min_zoom'} or qid_of(source['item'])==qid:raise bad('rank_as')
            if not isinstance(source['name'],str) or not source['name'] or type(source['min_zoom']) not in (int,float) or not 0<=source['min_zoom']<=20:raise bad('rank_as')
        if 'shares_name' in entry and qid_of(entry['shares_name'])==qid:raise bad('shares_name')
        entries[qid]=entry
    for qid,entry in entries.items():
        other=entries.get(qid_of(entry['instead'])) if 'instead' in entry else None
        if other and other['action']=='exclude':raise ValueError('curation: Q%d: instead is excluded too'%qid)
    return entries
def check_response(entries,response,bindings):
    """Every entry reviewed against this response still describes it, and it adds nothing unreviewed."""
    rows={}
    for row in bindings:rows.setdefault(int(row['item']['value'].rsplit('/Q',1)[1]),[]).append(row)
    for qid,entry in entries.items():
        if entry['response']!=response:continue
        if qid not in rows:raise ValueError('curation: Q%d is not in the %s response'%(qid,response))
        for row in rows[qid]:
            found={'label':row['itemLabel']['value']}
            if 'country' in row:found['country']=row['country']['value'].rsplit('/',1)[1]
            if found!=entry['expect']:raise ValueError('curation: Q%d: the %s response has %r, reviewed %r'%(qid,response,found,entry['expect']))
    if response in ADDITION_RESPONSES:
        extra=sorted(q for q in rows if entries.get(q,{}).get('response')!=response)
        if extra:raise ValueError('curation: Q%d is in the %s response without an entry'%(extra[0],response))
def check_exclusions(entries,response,select):
    """Every exclusion reviewed against this response takes something out. select(excluded) is the
    selection when those items are left out. Each entry is judged with every other entry in force,
    because the limit per country makes them depend on each other: an exclusion of the 31st city of a
    country does nothing, until another entry takes out one of the first 30."""
    excluded={q for q,e in entries.items() if e['action']=='exclude'}
    for qid in sorted(excluded):
        if entries[qid]['response']==response and qid not in {r[0] for r in select(excluded-{qid})}:
            raise ValueError('curation: Q%d: exclude had no effect, the rules leave it out already'%qid)
def check_effect(entries,selected):
    """Every entry shows in the finished pack."""
    names={r[0]:r[1] for r in selected}
    for qid,entry in entries.items():
        if (qid in names)!=(entry['action']!='exclude'):raise ValueError('curation: Q%d: %s had no effect'%(qid,entry['action']))
        if entry['action']=='rename' and names[qid]!=entry['name']:raise ValueError('curation: Q%d: not renamed'%qid)
        if 'instead' in entry and qid_of(entry['instead']) not in names:raise ValueError('curation: Q%d: %s is not in the pack'%(qid,entry['instead']))
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','data',CURATION_NAME),'rb') as file:
    CURATION=read_curation(file.read())
EXCLUDED={q for q,e in CURATION.items() if e['action']=='exclude'}
# Q number -> (label in the response, name shown). Only the shown text changes; the item,
# coordinates, population and tier stay those of the same record.
DISPLAY_NAMES={q:(e['expect']['label'],e['name']) for q,e in CURATION.items() if e['action']=='rename'}
def encode(records,version=1):
    """Version 2 records are (qid, name, lon, lat, tier); version 1 records have no tier."""
    if version not in (1,2):raise ValueError('version')
    table=bytearray();text=bytearray();previous=0
    if not 1<=len(records)<=4096:raise ValueError('count')
    for qid,name,lon,lat,*extra in sorted(records):
        if len(extra)!=(version==2):raise ValueError('tier')
        tier=extra[0] if version==2 else 0
        if not 0<=tier<=len(TIER_FLOORS):raise ValueError('tier')
        title=ascii_name(name)
        if not previous<qid<=0xffffffff or not 1<=len(title)<=95 or any(c<32 or c>126 for c in title):raise ValueError('record')
        if not math.isfinite(lon+lat) or not -180<=lon<=180 or not -90<=lat<=90:raise ValueError('coordinate')
        table+=struct.pack('<IiiIII',qid,round(lon*1e6),round(lat*1e6),len(text),len(title),tier);text+=title;previous=qid
    header=struct.pack('<4sHHIIII',b'GPLC',version,0,len(records),len(text),0,0)
    result=bytearray(header+table+text)
    struct.pack_into('<I',result,20,zlib.crc32(result[24:],zlib.crc32(result[:20])))
    return bytes(result)
def source(path):
    raw=open(path,'rb').read()
    if hashlib.sha256(raw).hexdigest()!=SOURCE_SHA:raise ValueError('source hash')
    records={};bindings=json.loads(raw)['results']['bindings']
    check_response(CURATION,'starter',bindings)
    for row in bindings:
        qid=int(row['item']['value'].rsplit('/Q',1)[1])
        if qid in EXCLUDED:continue
        m=re.fullmatch(r'Point\(([-+0-9.eE]+) ([-+0-9.eE]+)\)',row['coord']['value'])
        if not m:raise ValueError('coordinate syntax')
        record=(qid,row['itemLabel']['value'],*map(float,m.groups()))
        if qid not in records or record<records[qid]:records[qid]=record
    return list(records.values())
def large_source(path):
    """Every city in the bundled pack, with its class."""
    cities=bundled_cities(path)
    with open(os.path.join(os.path.dirname(path),CLASSES_NAME),'rb') as file:return with_classes(cities,read_classes(file.read()),CURATION)
def bundled_cities(path):
    """Which cities the bundled pack holds: the capped selection, then the reviewed additions."""
    pack=capped_source(path)
    for response,name,sha,floor in (('reviewed',REVIEWED_NAME,REVIEWED_SHA,MIN_POPULATION),('capitals',CAPITALS_NAME,CAPITALS_SHA,0)):
        raw=open(os.path.join(os.path.dirname(path),name),'rb').read()
        if hashlib.sha256(raw).hexdigest()!=sha:raise ValueError('%s hash'%response)
        bindings=json.loads(raw)['results']['bindings']
        check_response(CURATION,response,bindings)
        pack=add_reviewed(pack,bindings,floor)
    check_effect(CURATION,pack)
    return pack
def add_reviewed(selected,bindings,floor=MIN_POPULATION):
    added=select_large(bindings,None,floor=floor)
    if len(added)!=len({b['item']['value'] for b in bindings}):raise ValueError('reviewed city not added')
    if {r[0] for r in added}&{r[0] for r in selected}:raise ValueError('reviewed city already selected')
    # A repeated name needs a decision: the entry says which city it shares the name with.
    for r in added:
        same={o[0] for o in selected+added if o[0]!=r[0] and ascii_name(o[1])==ascii_name(r[1])}
        allowed=CURATION.get(r[0],{}).get('shares_name')
        if same!=({qid_of(allowed)} if allowed else set()):raise ValueError('reviewed city repeats a name' if same else 'shares_name had no effect')
    return selected+added
def capped_source(path):
    """Cities with population >= MIN_POPULATION, at most PER_COUNTRY per country by population, from
    the large snapshot plus the reviewed include response retained beside it."""
    raw=open(path,'rb').read()
    if hashlib.sha256(raw).hexdigest()!=LARGE_SHA:raise ValueError('source hash')
    extra=open(os.path.join(os.path.dirname(path),INCLUDE_NAME),'rb').read()
    if hashlib.sha256(extra).hexdigest()!=INCLUDE_SHA:raise ValueError('include hash')
    bindings=json.loads(raw)['results']['bindings'];added=json.loads(extra)['results']['bindings']
    if {b['item']['value'] for b in bindings}&{b['item']['value'] for b in added}:raise ValueError('include repeats a large item')
    check_response(CURATION,'large',bindings);check_response(CURATION,'include',added)
    check_exclusions(CURATION,'large',lambda excluded:select_large(bindings+added,excluded=excluded))
    return select_large(bindings+added)
def select_large(bindings,per_country=PER_COUNTRY,excluded=None,floor=MIN_POPULATION):
    """per_country None: no cap. excluded None: the items the curation file excludes."""
    if excluded is None:excluded=EXCLUDED
    rows={}
    for row in bindings:
        qid=int(row['item']['value'].rsplit('/Q',1)[1])
        if qid in excluded:continue
        m=re.fullmatch(r'Point\(([-+0-9.eE]+) ([-+0-9.eE]+)\)',row['coord']['value'])
        if not m:raise ValueError('coordinate syntax')
        pop=float(row['pop']['value'])
        country=row['country']['value'] if 'country' in row else row['item']['value']
        item=(-pop,qid,row['itemLabel']['value'],*map(float,m.groups()),country)
        if qid not in rows or item<rows[qid]:rows[qid]=item
    taken={};chosen=[]
    for negative,qid,name,lon,lat,country in sorted(rows.values()):
        if -negative<floor or per_country is not None and taken.get(country,0)>=per_country:continue
        if qid in DISPLAY_NAMES:
            if name!=DISPLAY_NAMES[qid][0]:raise ValueError('display name source label %r'%name)
            name=DISPLAY_NAMES[qid][1]
        taken[country]=taken.get(country,0)+1;chosen.append((qid,name,lon,lat,tier_of(-negative)))
    return chosen
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('snapshot');p.add_argument('output');p.add_argument('--large',action='store_true',help='select from the large population snapshot');a=p.parse_args()
    data=encode((large_source if a.large else source)(a.snapshot),2 if a.large else 1);open(a.output,'wb').write(data);print(len(data),hashlib.sha256(data).hexdigest())

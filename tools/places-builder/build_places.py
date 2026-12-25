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
# Selection rule for the large snapshot (query: cities-large.sparql, population >= 1,000,000 there).
MIN_POPULATION=1000000
PER_COUNTRY=30
# GPLC v2 population tiers: the smallest population that still belongs to tier 0, 1 and 2; anything
# else (down to MIN_POPULATION) is tier 3. They decide which cities are named at which zoom.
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
# Q3139: the inspected starter response included this French department; it is not a city.
# Q7473516 and Q23696223: the large snapshot returns each of these alongside the item for the same
# settlement, under the same English label and country, so the pack drew one city twice. Wikidata
# records each as located in (P131) the item that is kept: Q7473516 is the Tokyo special wards
# inside Tokyo (Q1490), and Q23696223 is a settlement item inside Cali (Q51103).
# Q56037: East Berlin, dissolved in 1990, with a 1989 population; Q64 Berlin from the include
# response replaces it (a different entity, not a relabelling).
EXCLUDED={3139,7473516,23696223,56037}
# Reviewed display names: Q number -> (English label in the pinned response, name shown). Only the
# shown text changes; the item, coordinates, population and tier stay those of the same record.
# Q116170766 is the city of Madrid ("capital and largest city of Spain", located in the municipality
# Q2807); its English label carries a disambiguating "city".
DISPLAY_NAMES={116170766:('Madrid city','Madrid')}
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
    records={}
    for row in json.loads(raw)['results']['bindings']:
        qid=int(row['item']['value'].rsplit('/Q',1)[1])
        if qid in EXCLUDED:continue
        m=re.fullmatch(r'Point\(([-+0-9.eE]+) ([-+0-9.eE]+)\)',row['coord']['value'])
        if not m:raise ValueError('coordinate syntax')
        record=(qid,row['itemLabel']['value'],*map(float,m.groups()))
        if qid not in records or record<records[qid]:records[qid]=record
    return list(records.values())
def large_source(path):
    """Every city in the bundled pack: the capped selection, then the reviewed additions."""
    raw=open(os.path.join(os.path.dirname(path),REVIEWED_NAME),'rb').read()
    if hashlib.sha256(raw).hexdigest()!=REVIEWED_SHA:raise ValueError('reviewed hash')
    return add_reviewed(capped_source(path),json.loads(raw)['results']['bindings'])
def add_reviewed(selected,bindings):
    added=select_large(bindings,None)
    if len(added)!=len({b['item']['value'] for b in bindings}):raise ValueError('reviewed city not added')
    if {r[0] for r in added}&{r[0] for r in selected}:raise ValueError('reviewed city already selected')
    names=[ascii_name(r[1]) for r in selected+added]
    if any(names.count(ascii_name(r[1]))>1 for r in added):raise ValueError('reviewed city repeats a name')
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
    return select_large(bindings+added)
def select_large(bindings,per_country=PER_COUNTRY):
    """per_country None: no cap."""
    rows={}
    for row in bindings:
        qid=int(row['item']['value'].rsplit('/Q',1)[1])
        if qid in EXCLUDED:continue
        m=re.fullmatch(r'Point\(([-+0-9.eE]+) ([-+0-9.eE]+)\)',row['coord']['value'])
        if not m:raise ValueError('coordinate syntax')
        pop=float(row['pop']['value'])
        country=row['country']['value'] if 'country' in row else row['item']['value']
        item=(-pop,qid,row['itemLabel']['value'],*map(float,m.groups()),country)
        if qid not in rows or item<rows[qid]:rows[qid]=item
    taken={};chosen=[]
    for negative,qid,name,lon,lat,country in sorted(rows.values()):
        if -negative<MIN_POPULATION or per_country is not None and taken.get(country,0)>=per_country:continue
        if qid in DISPLAY_NAMES:
            if name!=DISPLAY_NAMES[qid][0]:raise ValueError('display name source label %r'%name)
            name=DISPLAY_NAMES[qid][1]
        taken[country]=taken.get(country,0)+1;chosen.append((qid,name,lon,lat,tier_of(-negative)))
    return chosen
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('snapshot');p.add_argument('output');p.add_argument('--large',action='store_true',help='select from the large population snapshot');a=p.parse_args()
    data=encode((large_source if a.large else source)(a.snapshot),2 if a.large else 1);open(a.output,'wb').write(data);print(len(data),hashlib.sha256(data).hexdigest())

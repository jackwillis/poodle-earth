# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
# Research helper (2026-12-06 opportunity investigation): rebuild the city selection from the pinned
# snapshot, with and without excluding the duplicate Tokyo and Cali items, and report tier counts,
# pack size and hash, and the countries that dominate tier 0. Usage: python3 -I city_tiers.py <repo root>
import sys, json, collections, hashlib, importlib.util
ROOT=sys.argv[1] if len(sys.argv)>1 else '.'
spec=importlib.util.spec_from_file_location('bp',ROOT+'/tools/places-builder/build_places.py');bp=importlib.util.module_from_spec(spec);spec.loader.exec_module(bp)
snap=ROOT+'/data/wikidata-cities-large-20261102.json'
rows=json.load(open(snap))['results']['bindings']
country={int(r['item']['value'].rsplit('/Q',1)[1]):r.get('country',{}).get('value','?').rsplit('/',1)[-1] for r in rows}
def run(extra):
    bp.EXCLUDED=set(bp.EXCLUDED)|extra
    ch=bp.select_large(rows); data=bp.encode(ch,2)
    tiers=collections.Counter(t for *_,t in ch)
    t0=[c for c in ch if c[4]==0]; cc=collections.Counter(country[c[0]] for c in t0)
    return len(ch),[tiers[i] for i in range(4)],len(data),hashlib.sha256(data).hexdigest()[:12],cc.most_common(2),[c[1] for c in t0]
base=run(set())
print('base',base[:5]); print('pack sha matches shipped:',hashlib.sha256(open(ROOT+'/data/cities.gplc','rb').read()).hexdigest()[:12]==base[3])
print('tier0 names',base[5])
print('dedup',run({7473516,23696223})[:5])

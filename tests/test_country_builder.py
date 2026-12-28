#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
import importlib.util
from pathlib import Path
import struct
import zlib
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('builder',ROOT/'tools/country-builder/build_countries.py')
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
data=m.encode([('Date line',[(False,0,[(170,-10),(-170,-10),(-170,10),(170,10)])]),('North pole',[(False,0,[(-135,80),(-45,80),(45,80),(135,80)])]),('Hole country',[(False,0,[(20,-10),(40,-10),(40,10),(20,10)]),(True,0,[(28,-3),(32,-3),(32,3),(28,3)])])])
assert data==(ROOT/'tests/data/countries.gpol').read_bytes()
assert struct.unpack_from('<I',data,28)[0]==zlib.crc32(data[32:],zlib.crc32(data[:28]))
for name,rings in [('Bad\0',[(False,0,[(0,0),(1,0),(0,1)])]),('Bad',[(False,0,[(0,0),(1,0)])]),('Bad',[(False,0,[(float('nan'),0),(1,0),(0,1)])])]:
    try:m.encode([(name,rings)])
    except ValueError:pass
    else:raise AssertionError('accepted invalid fixture')

# --facts: a reviewed-row table bound to the pack's CRC, checked against the DBF identity fields.
import copy
crc=struct.unpack_from('<I',data,28)[0]
attrs=[{'ADMIN':'Date line','NE_ID':'11','WIKIDATAID':'Q1','SUBREGION':'Polynesia'},
       {'ADMIN':'North pole','NE_ID':'12','WIKIDATAID':'Q2','SUBREGION':'Arctic'},
       {'ADMIN':'Hole country','NE_ID':'13','WIKIDATAID':'Q3','SUBREGION':'Middle Africa'}]
review={'source':{'sha256':m.SOURCE_SHA},'edition':{'count':3,'crc32':f'0x{crc:08x}'},
        'rows':[{'row':0,'admin':'Date line','ne_id':11,'wikidata':'Q1','show':['region']},
                {'row':2,'admin':'Hole country','ne_id':13,'wikidata':'Q3','show':['region']}]}
table=m.facts_source(attrs,data,review)
assert table==m.facts_source(copy.deepcopy(attrs),data,copy.deepcopy(review))
assert f'constexpr std::uint32_t kFactsEdition = 0x{crc:08x};' in table
assert 'constexpr std::uint32_t kFactsCountryCount = 3;' in table
assert '    {0, "Polynesia"}, // Date line\n    {2, "Middle Africa"}, // Hole country\n};' in table
assert 'Arctic' not in table  # an unreviewed row is left out
def rejects(change, records=attrs):
    bad=copy.deepcopy(review);change(bad)
    try:m.facts_source(records,data,bad)
    except ValueError:pass
    else:raise AssertionError('accepted invalid review')
rejects(lambda r:r['edition'].update(crc32=f'0x{crc^1:08x}'))   # another edition
rejects(lambda r:r['edition'].update(count=4))
rejects(lambda r:r['source'].update(sha256='0'*64))
rejects(lambda r:r['rows'][0].update(wikidata='Q9'))              # identity must match the record
rejects(lambda r:r['rows'][0].update(admin='Date Line'))
rejects(lambda r:r['rows'][0].update(ne_id=12))
rejects(lambda r:r['rows'].reverse())                             # rows ascending
rejects(lambda r:r['rows'].append(dict(r['rows'][1])))            # no repeats
rejects(lambda r:r['rows'][1].update(row=3))                      # in range
rejects(lambda r:r['rows'][0].update(row=False))
rejects(lambda r:r.update(rows=[]))
rejects(lambda r:r['rows'][0].update(show=[]))
rejects(lambda r:r['rows'][0].update(show=['population']))        # only known fields
rejects(lambda r:r['rows'][0].update(show=['region','region']))
for value in ['', 'x'*41, 'Sud\u00e9', 'Say "hi"', 'back\\slash']:
    records=copy.deepcopy(attrs);records[0]['SUBREGION']=value
    rejects(lambda r:None,records)

# Reviewed names: the committed file, then every way an entry can fail to describe its record.
import json
names=m.read_reviewed(m.NAMES_FILE)
assert [(e['admin'],e['name']) for e in names['names']]==[('United Republic of Tanzania','Tanzania')]
records=[{'ADMIN':'Kenya','NE_ID':'1','WIKIDATAID':'Q114'},
         {'ADMIN':'United Republic of Tanzania','NE_ID':'1159321337','WIKIDATAID':'Q924'}]
assert m.display_names(records,names)==['Kenya','Tanzania']
def refuses(change,rows=records):
    bad=copy.deepcopy(names);change(bad)
    try:m.display_names(rows,bad)
    except ValueError:pass
    else:raise AssertionError('accepted a name that does not fit')
refuses(lambda n:None,records[:1])                               # the record is gone
refuses(lambda n:None,records+records[1:])                       # two records match
for field,value in [('ADMIN','Tanzania, United Republic of'),('NE_ID','2'),('WIKIDATAID','Q1')]:
    refuses(lambda n:None,[records[0],{**records[1],field:value}])  # the source changed
refuses(lambda n:n['names'].append(dict(n['names'][0],name='TZ')))  # two names for one record
refuses(lambda n:n['names'][0].update(name='Kenya'))             # another country's name
refuses(lambda n:n['names'][0].update(name='United Republic of Tanzania'))  # changes nothing
# The pack drops accents, so names are compared as the pack holds them.
refuses(lambda n:n['names'][0].update(name='K\u00e9nya'))
refuses(lambda n:n['names'][0].update(name='Ke\u0301nya'))
refuses(lambda n:n['names'][0].update(name='Kenya'),[{**records[0],'ADMIN':'K\u00e9nya'},records[1]])
refuses(lambda n:n['names'][0].update(name='Unit\u00e9d Republic of Tanzania'))  # changes nothing in the pack
refuses(lambda n:n['names'][0].update(name='\u0416'))              # nothing is left of it
# Two entries cannot give one name either, and the order of the entries does not matter.
other=dict(names['names'][0],admin='Kenya',ne_id=1,wikidata='Q114',name='T\u00e1nzania')
for at in (0,1):refuses(lambda n:n['names'].insert(at,other))
# A name that another entry has freed can be used, in either order.
for at in (0,1):
    both=copy.deepcopy(names);both['names'][0]['name']='Kenya';both['names'].insert(at,dict(other,name='Uganda'))
    assert m.display_names(records,both)==['Uganda','Kenya']
assert m.packed_name("C\u00f4te d'Ivoire")=="Cote d'Ivoire"
refuses(lambda n:n['names'][0].update(reason=' '))
refuses(lambda n:n['names'][0].pop('review'))
refuses(lambda n:n['names'][0].update(note='x'))
refuses(lambda n:n.update(format='2'))

# A key given twice is refused wherever it is, in both reviewed files that the builder reads. Each case
# puts a second value in front of the real one, so the last value alone would pass every other check.
import tempfile
def repeats(path,key,at=0):
    text=path.read_text(encoding='utf-8');mark=json.dumps(key)+':';i=-1
    for _ in range(at+1):i=text.index(mark,i+1)
    with tempfile.TemporaryDirectory() as d:
        bad=Path(d)/path.name;bad.write_text(text[:i]+mark+' "TZ", '+text[i:],encoding='utf-8')
        assert json.loads(bad.read_text(encoding='utf-8'))==json.loads(text)
        try:m.read_reviewed(bad)
        except ValueError as e:assert 'repeated key' in str(e),e
        else:raise AssertionError(f'accepted a second {key} in {path.name}')
for key in ('format','names'):repeats(m.NAMES_FILE,key)
for key in ('admin','ne_id','wikidata','name','reason','review'):  # the last one is the entry's own key
    repeats(m.NAMES_FILE,key,m.NAMES_FILE.read_text(encoding='utf-8').count(json.dumps(key)+':')-1)
facts=ROOT/'data/country-facts-review.json'
for key in ('edition','crc32','sha256','rows','wikidata','show'):repeats(facts,key)
MAP=ROOT/'data/country-map-names.json'
for key in ('leading_label_rank','names','wikidata','short'):repeats(MAP,key)
# The build itself refuses such a file, before it opens the source.
import subprocess,sys
with tempfile.TemporaryDirectory() as d:
    bad=Path(d)/'reviewed.json';bad.write_text('{"format": "1", "format": "2"}',encoding='utf-8')
    kept=m.NAMES_FILE;m.NAMES_FILE=bad
    try:m.read_source(Path(d)/'absent.zip')
    except ValueError as e:assert 'repeated key' in str(e),e
    else:raise AssertionError('built from an ambiguous names file')
    finally:m.NAMES_FILE=kept
    done=subprocess.run([sys.executable,m.__file__,str(Path(d)/'absent.zip'),str(Path(d)/'out'),'--facts',
                         str(bad),str(Path(d)/'facts')],capture_output=True,text=True)
    assert done.returncode and 'repeated key' in done.stderr,done.stderr

# Map names (#342): the shipped table holds the reviewed file's names, and nothing else gets through.
import re
document=m.read_reviewed(MAP)
table=(ROOT/'src/data/country_map_names.inc').read_text(encoding='ascii')
made=[re.findall(r'"([^"]*)"',line) for line in table.splitlines() if line.startswith('    {')]
assert sorted(made)==sorted([[n['text'] for n in [e['ordinary'],*e['short']]] for e in document['names']])
assert f"kLeadingCountryRank = {document['leading_label_rank']};" in table
pack=(ROOT/'data/countries.gpol').read_bytes()
assert f"kMapNamesEdition = 0x{struct.unpack_from('<I',pack,28)[0]:08x};" in table

def rec(admin,number,**more):
    return {'ADMIN':admin,'NE_ID':str(number),'WIKIDATAID':f'Q{number}','NAME':admin,'NAME_EN':admin,'ABBREV':'','FORMAL_EN':'',**more}
nations=[rec('Freedonia',1,NAME='Freed.',ABBREV='F.R. D.',FORMAL_EN='Republic of Freedonia'),
         rec('Republic of Sylvania',2,NAME='Sylvania'),rec('Democratic Republic of Sylvania',3)]
def entry(at,ordinary,short=(),formal=None,aliases=(),**more):
    r=nations[at]
    return {'admin':r['ADMIN'],'ne_id':int(r['NE_ID']),'wikidata':r['WIKIDATAID'],'ordinary':dict(zip(('text','source'),ordinary)),
            'short':[dict(zip(('text','source'),n)) for n in short],
            'formal':formal and dict(zip(('text','source'),formal)),'aliases':list(aliases),**more}
base={'format':document['format'],'leading_label_rank':3,'names':[
    entry(1,('Sylvania','NAME'),ambiguity='The other one is always written in full.'),
    entry(0,('Freedonia','ADMIN'),[('Freed.','NAME'),('FRD','ABBREV initials')],('Republic of Freedonia','FORMAL_EN'),['Duckland'])]}
def build(d,rows=nations):return m.map_names_source(rows,[r['ADMIN'] for r in rows],data,d)
out=build(base)
assert '    {{"Freedonia", "Freed.", "FRD"}, 0, 3},\n    {{"Sylvania"}, 1, 1},\n' in out and 'kLeadingCountryRank = 3;' in out
assert 'Duckland' not in out and 'Republic' not in out          # aliases and formal names are not map names
def drops(change,rows=nations):
    bad=copy.deepcopy(base);change(bad)
    try:build(bad,rows)
    except (ValueError,KeyError):pass
    else:raise AssertionError('accepted a bad map name')
def first(change):return lambda d:change(d['names'][1])
drops(lambda d:d.update(format='2'));drops(lambda d:d.update(names=[]));drops(lambda d:d.update(leading_label_rank=True))
drops(first(lambda e:e.update(note='x')));drops(first(lambda e:e.pop('formal')))
for key,value in [('admin','Fredonia'),('ne_id',9),('wikidata','Q9')]:drops(first(lambda e:e.update({key:value})))
drops(lambda d:d['names'].append(copy.deepcopy(d['names'][1])))                  # one country twice
drops(first(lambda e:e['short'][0].update(text='Free.')))                        # not what the source says
drops(first(lambda e:e['short'][1].update(text='F.R.D')))
drops(first(lambda e:e['short'][1].update(source='made up')));drops(first(lambda e:e['formal'].update(text='Freedonia')))
drops(first(lambda e:e['short'].reverse()))                                      # not longest first
drops(first(lambda e:e['short'].append({'text':'F','source':'#342'})))           # more than the table holds
drops(first(lambda e:e.update(short=[])))                                        # changes nothing
for text in ('','F\u00e9','a"b',' F'):drops(first(lambda e:e['short'][1].update(text=text,source='#342')))
drops(lambda d:d['names'][0].pop('ambiguity'));drops(lambda d:d['names'][0].update(ambiguity=' '))  # shared, no reason
drops(first(lambda e:e.update(ambiguity='none')))                                # a reason with nothing shared
drops(first(lambda e:e['short'][0].update(text='Sylvania',source='#342')))       # another country's name
drops(first(lambda e:e.update(aliases=['Duckland','duckland'])));drops(first(lambda e:e.update(aliases=['Sylvania'])))
print('ok')

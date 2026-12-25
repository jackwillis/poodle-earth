# City coverage and country-boundary candidates

Research for #52 and #137. Codex, 2026-12-11. This is a geometric diagnostic, not an approved geographic relationship dataset or a change to release scope.

## Inputs and results

At main `e18026c58a166c77dd5bd814d1f6be49880a1730`, GPLC contains 302 cities, GPOL contains 177 country/territory records, 11 city points match no country, and 88 records receive at least one match. At tag `v0.1.4`, GPLC contains 304 cities, 11 points match no country and 88 records receive at least one match. The country packs were byte-identical. The picker used for both comparisons came from the pinned main commit.

| Cumulative tiers | City rows | Country records with a hit | Unmatched city points |
| --- | ---: | ---: | ---: |
| 0 | 27 | 8 | 1 |
| 0–1 | 69 | 26 | 2 |
| 0–2 | 112 | 47 | 2 |
| 0–3 | 302 | 88 | 11 |

Tiers govern display priority; actual visibility depends on camera, zoom, collision handling and font metrics. The pack contains 17 tier-0 points falling within the China record. Population tiers are not vetted population facts.

A separate exact-segment diagnostic found 313 pairs of country records with one or more shared segments. Of the 89 records without a city-point match, 75 had a shared-segment candidate and 14 did not. Exact endpoint matching may miss adjacency where boundaries have different vertex splits. Shared segments and point containment are not proof of administrative relationships, legal boundaries or appropriate editorial links. Generalized coastlines, point placement and disputed areas require review. These counts do not measure user demand or onscreen label coverage.

Examples: Laos had no matched city and shared segments with Vietnam, Myanmar, Thailand, Cambodia and China. Vietnam had eight city hits. Iceland had neither a matched city nor a shared-segment candidate. Istanbul and Algiers were among unmatched points; this alone does not establish erroneous coordinates.

The existing [atlas audit](../reports/recommendation.md) uses source identifiers and is not directly comparable to the polygon hit count. PR #333 documents the limitations of existing country and city facts.

## Reproduce city hits

On a host with Git, CMake and a C++20 compiler, check out the pinned main in an isolated directory. Save the following as `/tmp/poodle-coverage.cpp`. Build the project normally and link the probe against its portable static core, or compile the listed source files directly:

```sh
g++ -std=c++20 -O2 -Iinclude /tmp/poodle-coverage.cpp src/core/geometry.cpp src/core/countries.cpp src/data/countries.cpp src/data/places.cpp src/data/crc32.cpp -o /tmp/poodle-coverage
git show v0.1.4:data/cities.gplc > /tmp/poodle-release-cities.gplc
git show v0.1.4:data/countries.gpol > /tmp/poodle-release-countries.gpol
cmp data/countries.gpol /tmp/poodle-release-countries.gpol
/tmp/poodle-coverage data/countries.gpol /tmp/poodle-release-cities.gplc data/cities.gplc
```

```cpp
#include "globe/places.hpp"
#include <fstream>
#include <iostream>
#include <algorithm>
using namespace globe;
std::vector<uint8_t> read(const char* f){
 std::ifstream in(f,std::ios::binary);
 return {std::istreambuf_iterator<char>(in),{}};
}
int main(int argc,char** argv){
 auto a=read(argv[1]);
 auto countries=Countries::parse(a.data(),a.size()).value();
 auto scene=CountryScene::create(countries).value();
 for(int f=2;f<argc;f++){
 auto b=read(argv[f]);
 auto cities=Places::parse(b.data(),b.size()).value();
 std::cout<<argv[f]<<" "<<cities.count()<<" cities, "<<countries.count()<<" countries\n";
 for(int tier=0;tier<4;tier++){
 std::vector<int> counts(countries.count());
 int outside=0,n=0;
 for(unsigned i=0;i<cities.count();i++){
 if(cities.tier(i)>tier) continue;
 ++n;
 auto h=scene.pick(cities.point(i));
 if(h) counts[*h]++;
 else {outside++;if(tier==3) std::cout<<cities.name(i)<<" | ";}
 }
 std::cout<<"\ntiers through "<<tier<<" n="<<n<<" unmatched="<<outside<<" zero="<<std::count(counts.begin(),counts.end(),0)<<" one="<<std::count(counts.begin(),counts.end(),1)<<"\n";
 for(unsigned j=0;j<counts.size();j++){
 auto name=countries.name(j);
 if(name=="Laos"||name=="Vietnam"||name=="China"||name=="United States of America"||name=="Italy")
 std::cout<<name<<" "<<counts[j]<<"  ";
 }
 std::cout<<"\n";
 }
 }
}
```

The probe expects valid packs and uses the checked-in parser and picker. Country and city CRC-32 values were respectively `0867e231`, `e74d1191` (release cities), and `5fe9bbe2` (main cities).

## Reproduce shared-segment candidates

This separate Python 3 script reads GPOL as little-endian records and counts shared exact endpoints. It is intended for the pinned, valid pack, not arbitrary untrusted input.

```python
import collections
import struct
from pathlib import Path

data = Path("data/countries.gpol").read_bytes()
countries_count, rings_count, points_count, text_size = struct.unpack_from("<4I", data, 8)
text = data[-text_size:]
countries = [
    (text[offset:offset + length].decode("ascii"), first, count)
    for first, count, offset, length in struct.iter_unpack(
        "<4I", data[32:32 + countries_count * 16]
    )
]
ring_start = 32 + countries_count * 16
point_start = ring_start + rings_count * 16
rings = list(struct.iter_unpack("<4I", data[ring_start:point_start]))
points = list(struct.iter_unpack("<ii", data[point_start:-text_size]))
owners = collections.defaultdict(set)
for name, first, count in countries:
    for start, length, hole, parent in rings[first:first + count]:
        part = points[start:start + length]
        for a, b in zip(part, part[1:] + part[:1]):
            if a != b:
                owners[tuple(sorted((a, b)))].add(name)
pairs = collections.Counter(
    tuple(sorted(names)) for names in owners.values() if len(names) == 2
)
print("pairs", len(pairs))
print("single-segment pairs", sum(count == 1 for count in pairs.values()))
print("records with candidates", len(set().union(*pairs)))
```

To reproduce the 75/14 cross-tab, modify the C++ probe to print every country record with a zero city-hit count at tier 3, then intersect those record names with the set of names in the Python script's `pairs`. Names are only used here to tally the pinned edition, not as a durable identity or semantic join.

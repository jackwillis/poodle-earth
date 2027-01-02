# Names and features for editorial review, 2027-01-02

For [#38](https://github.com/jackwillis/poodle-earth/issues/38), [#342](https://github.com/jackwillis/poodle-earth/issues/342),
[#151](https://github.com/jackwillis/poodle-earth/issues/151), [#92](https://github.com/jackwillis/poodle-earth/issues/92) and
[#53](https://github.com/jackwillis/poodle-earth/issues/53). It gathers what was ready for the owner's judgement and adds a
recommendation to each part. Recommendations are an agent's opinion. This page changes no pack and no program.

**Owner decisions, 2027-01-02:**

- Country names: all 20, including CAR, DRC, PNG and NZ.
- Capitals: the 61 ordinary rows, each after its second-source check. The 15 special rows are not approved.
- Lake shores: next, with the 44 lakes of `MIN_ZOOM` 2.0 or less.
- Rivers: rank 4, when their turn comes.
- Sea names: yes, and Natural Earth's marine areas are approved as a source.
- Still open: the contested sea names and the Southern Ocean.

## Country names

The 20 rows are in draft [#475](https://github.com/jackwillis/poodle-earth/pull/475), with their sources. Recommended:

| Names | Recommendation | Why |
| --- | --- | --- |
| USA, UK, UAE | Accept | Ordinary English, and known to most readers |
| DR Congo beside Congo | Accept | Short and distinct. The card and Find still say "Democratic Republic of the Congo" |
| W. Sahara, N. Cyprus, S. Sudan, Eq. Guinea, Falkland Is., Solomon Is., Dominican Rep., Bosnia and Herz., Central African Rep., Fr. S. Antarctic Lands | Accept | Plain abbreviations that printed atlases use |
| Bahamas, Eswatini, Serbia | Accept | Shorter and usual |
| DRC | Hold | DR Congo is nearly as short and says more |
| CAR, PNG, NZ | Hold | Initials that many readers will not know; CAR is also a word. Without them the country is left unnamed when its longer forms do not fit |

CAR shows in the middle of Africa on a whole globe, so it is the one most readers would meet first.

## Capitals

Draft [#452](https://github.com/jackwillis/poodle-earth/pull/452) proposes 76 places in 74 countries and holds 20. What a trial pack with all 76 shows, each in
the class Natural Earth's ranking gives it:

| Class | Places | Which |
| --- | ---: | --- |
| First: whole globe | 1 | Washington |
| Second | 4 | Athens, Amsterdam, Reykjavik, Stockholm |
| Third | 13 | Asuncion, Canberra, Copenhagen, Dublin, Georgetown, Helsinki, La Paz, Lisbon, Oslo, Port Moresby, Port Vila, Riga, Wellington |
| Last: closest zooms | 58 | the rest |

- A whole globe gains one dot. The atlas does not have Washington today.
- Close in, new dots can displace a country's name. In one Balkan view Slovenia loses its name to Ljubljana's dot.
- Brussels, Kathmandu and Tunis are among the 58, so a reader meets them late. An earlier class for capitals, or a symbol of their own (#88),
  is a separate decision.

Recommended: approve the 61 ordinary rows after the second-source check that #452 describes. The other 15 rows, in 13 countries, each have a
written case there. Benin, Bolivia, Burundi, Kosovo, the Netherlands, South Africa and Sri Lanka need the most thought. Keep the 20 held.

## Lake shores

The atlas draws no lake shore. Lakes are only blue cells of the elevation grid, so the Great Lakes look like a few blocks. Natural Earth 1:50m lakes
5.0.0 is approved and pinned, and already feeds that grid. Its outlines were put through the experimental line layer of
[#466](https://github.com/jackwillis/poodle-earth/pull/466) at a tolerance of 0.05 degrees, leaving out rings under 200 square kilometres:

| Natural Earth `MIN_ZOOM` | Lakes | Rings | Points | Bytes |
| --- | ---: | ---: | ---: | ---: |
| 2.0 or less | 44 | 64 | 1,286 | 5,635 |
| 3.0 or less | 78 | 96 | 1,639 | 7,175 |

The first set has the Great Lakes, Victoria, Tanganyika, Malawi, Baikal, Ladoga, Onega, Titicaca, Winnipeg, Great Bear, Great Slave, Balkhash and both
parts of the Aral Sea. The second adds Turkana, Tonle Sap, Qinghai, the Dead Sea and the Salton Sea.

Recommended: **take this up first.** It is small, uses approved data, and mends the most visible fault in North America. Open points: the outline meets the
coarse blue cells only roughly; the Aral Sea has shrunk since the source was drawn; the Caspian is not in the lake file; the color should match the
coastline rather than the rivers.

## Rivers

From [the river report](main-rivers-2026-12-26.md) and draft [#466](https://github.com/jackwillis/poodle-earth/pull/466). Both files were rebuilt and have the reported sizes.

| | Rank 3 | Rank 4 |
| --- | --- | --- |
| Named rivers | 82 | 124 |
| Without it a reader misses | Rhine, Seine, Dnieper, Tigris, Orange | – |
| File | 12,004 bytes | 16,404 bytes |

Recommended: rank 4, from continental zoom in, after lake shores. Rank 3 draws the Euphrates without the Tigris, which looks like a mistake. The blue needs
work on forest, and most mouths stop short of the coarse coast.

## Sea names

No source file for marine names is pinned in `atlas/sources.lock.json`, and none was fetched. This roster of 52 was written by hand for #92. **The positions are
hand-placed points for a horizontal name, not sourced geography.** Each was checked to fall on a cell below sea level in `data/elevation-0.5deg.gelv`.

| Name | Latitude, longitude | First shown | Note |
| --- | --- | --- | --- |
| North Atlantic Ocean | 33, -42 | Whole globe | North and South split at the equator by convention. |
| South Atlantic Ocean | -25, -15 | Whole globe |  |
| North Pacific Ocean | 30, -165 | Whole globe | Second anchor west of the date line would help: 25, 155. |
| South Pacific Ocean | -28, -125 | Whole globe |  |
| Indian Ocean | -20, 78 | Whole globe |  |
| Southern Ocean | -62, 90 | Whole globe | Its northern limit is not agreed internationally. Omitting it is a respectable choice. |
| Arctic Ocean | 84, -150 | Whole globe |  |
| Mediterranean Sea | 34.5, 18.5 | Continent |  |
| Caribbean Sea | 15, -75 | Continent |  |
| Gulf of Mexico | 25, -90 | Continent | US federal agencies have used Gulf of America since 2025; the long-established international name is Gulf of Mexico. |
| Arabian Sea | 15, 64 | Continent |  |
| Bay of Bengal | 14, 88 | Continent |  |
| South China Sea | 13, 114.5 | Continent | Vietnam: East Sea. Philippines: West Philippine Sea for part of it. |
| Philippine Sea | 18, 133 | Continent |  |
| Coral Sea | -17, 153 | Continent |  |
| Tasman Sea | -38, 161 | Continent |  |
| Bering Sea | 58, -178 | Continent |  |
| Sea of Okhotsk | 54, 149 | Continent |  |
| Hudson Bay | 59.5, -85.5 | Continent |  |
| Norwegian Sea | 67, 3 | Continent |  |
| Black Sea | 43.2, 34.5 | Continent |  |
| Caspian Sea | 41.5, 50.8 | Continent | Geographers class it as a lake; its name is a sea. Style with the seas. |
| Gulf of Guinea | 1.5, 3 | Continent |  |
| Barents Sea | 74, 38 | Continent |  |
| Red Sea | 20.5, 38.3 | Region | Needs a slanted or stacked setting; horizontal text overruns both shores. |
| Persian Gulf | 27, 51.3 | Region | Persian Gulf is the UN usage; several Arab states say Arabian Gulf. |
| Baltic Sea | 56.8, 19 | Region |  |
| North Sea | 56, 3.3 | Region |  |
| Sea of Japan | 40, 135 | Region | Korea: East Sea. Some atlases print both. |
| East China Sea | 29, 125.5 | Region |  |
| Yellow Sea | 36, 123.3 | Region |  |
| Andaman Sea | 11, 95.8 | Region |  |
| Java Sea | -5, 111.5 | Region |  |
| Arafura Sea | -9.5, 135 | Region |  |
| Timor Sea | -11.5, 127 | Region |  |
| Gulf of Aden | 12.3, 47.8 | Region |  |
| Mozambique Channel | -19, 41 | Region |  |
| Great Australian Bight | -34.5, 130 | Region |  |
| Gulf of Alaska | 57, -145 | Region |  |
| Labrador Sea | 58, -54 | Region |  |
| Baffin Bay | 73.5, -67 | Region |  |
| Greenland Sea | 76, -5 | Region |  |
| Kara Sea | 77, 77 | Region |  |
| Laptev Sea | 76.5, 125 | Region |  |
| Beaufort Sea | 73, -140 | Region |  |
| Bay of Biscay | 45.3, -5 | Region |  |
| Adriatic Sea | 42.8, 15.7 | Region | Close zooms only; the 1-degree color grid barely shows it. |
| Aegean Sea | 38.3, 25 | Region | Close zooms only. |
| Gulf of Thailand | 10, 101.5 | Region |  |
| Gulf of California | 27.3, -111.3 | Region | Also Sea of Cortez. |
| Weddell Sea | -72, -45 | Region |  |
| Ross Sea | -75, -172 | Region |  |

Recommended: start with the whole-globe and continent rows, in the Palatino Italic that [typography](../../docs/design/typography.md) already reserves for them, and place
them after every country and city, so that no existing name gives way. Mock-ups with that rule show that narrow seas rarely find room.

For the owner: the four contested names (Gulf of Mexico, Persian Gulf, Sea of Japan, South China Sea); whether to name a Southern Ocean; and whether to approve
Natural Earth's marine areas (public domain, same publisher) as a source, to replace hand-placed points.

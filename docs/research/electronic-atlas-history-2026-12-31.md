# Poodle Earth — CD-ROM atlases, geographic hypermedia, and offline reference
**Research note — 2026-12-31**

**Status:** Exploratory research for [#392](https://github.com/jackwillis/poodle-earth/issues/392), with storage questions related to #72 and #48. No ADR, implementation assignment, source approval, or release commitment. Historical figures and source reading status must be interpreted with the limitations below.

Repository: https://github.com/jackwillis/poodle-earth

### How to read this

Start with the synthesis and the three proposed investigations. The [annotated references](references.md) are a reading queue. Citation keys are intentionally stable and could become BibTeX keys later.

Evidence labels:
- **Documented:** a project note, primary technical description, specification, patent disclosure, or contemporary account says this. It need not be independently validated.
- **Measured/reported:** numerical results, with the method or reporting context stated. Simulations, specifications, and experiments are distinguished.
- **Inference:** an interpretation or proposed transfer to Poodle Earth, not an established project decision.

## 1. Central synthesis

Poodle Earth has the opportunity to be more than a renderer with a directory of geographic names. Its offline-first and low-resource constraints are compatible with a carefully edited geographic reference work, in which the globe is both an object of study and an index into other information.

Three complementary traditions survive in the historical material:

1. The **atlas information system**: an organized set of views and comparisons, with geographic thematic and temporal structure, not just a general-purpose GIS.
2. The **geographic hypermedia system**: maps as navigation interfaces to text, images, related places, and non-spatial material with geographic associations.
3. The **CD-ROM reference system**: curated content, indexing, predictable response, persistent local availability, and deliberate presentation under severe hardware limitations.

**Inference:** The strongest product idea is not to reproduce Encarta or add an encyclopedia indiscriminately. It is to combine an editorial atlas with a modest collection of native, linked information objects, where an exploration can be resumed, retraced, and understood. This fits Poodle Earth's existing ambition to be a useful geographic instrument and a friendly reference work.

A useful organizing distinction:

| Layer | Question |
|---|---|
| Cartographic | What is visible, at what scale, and with what visual priority? |
| Reference | What can I learn about this place or phenomenon? |
| Navigation | How did I get here; what can I visit next; how do I return? |
| Production | Who supplied these facts, how were they edited, and how can the release be reproduced? |
| Distribution | How can optional material be found and read from a slow or absent medium? |

These are related, but a new storage format should not prematurely determine the content model or user interface.

## 2. Existing Poodle Earth research and constraints

**Documented:** The project's [CD-ROM atlas architecture working note](cd-rom-atlas-architecture.md) describes an embedded base Earth, optional external detail and regional content, automatic memory budgets rather than a startup mode chooser, read-only distribution, no I/O during drag, and graceful fallback. Its resource/edition milestones are exploratory rather than authorization to implement all features. The exact pack format, indexing and sizes remain open.

**Documented:** [Product direction](../design/product-direction-2026-11-10.md) and [geographic workstation and scripting](../design/geographic-workstation-and-scripting.md) support a GUI-first atlas that can become progressively programmable. An interpreter need not be present on every platform. These are useful constraints against turning an initial reference feature into a generalized GIS or an ambitious hypermedia runtime.

**Documented:** [ADR 0003, atlas production boundary](../adr/0003-atlas-production-boundary.md), and [draft ADR 0005, entity identity and navigation](../adr/0005-entity-identity-and-navigation.md), are relevant architectural anchors. The dossier does not adopt new ADR language.

**Documented:** The [progressive-detail evidence note](progressive-detail-evidence.md) is the most important engineering baseline for optical media. At its recorded checkpoint it did not yet establish runtime CD-ROM load times. The physical hybrid disc proof in [#343](https://github.com/jackwillis/poodle-earth/issues/343) is evidence of distribution and installation, not random-access performance while exploring.

Related tracking: [#72 optical media](https://github.com/jackwillis/poodle-earth/issues/72), [#48 external files](https://github.com/jackwillis/poodle-earth/issues/48), [#31 formats](https://github.com/jackwillis/poodle-earth/issues/31), [#50 editions](https://github.com/jackwillis/poodle-earth/issues/50). Check current tracker status before using these as work assignments.

## 3. Historical landscape: what the predecessors actually offer

### Atlas as an information system

**Documented — `ormeling1995`:** Ferjan Ormeling's 1995 atlas information systems paper distinguishes view-oriented, interactive, and analytical electronic atlases. Comparison and an organizing framework are especially relevant: a reader may compare places, themes, times, or mapped information against reality. An electronic atlas need not merely simulate a paper atlas or expose every analytical option of a GIS.

**Inference:** A small Poodle Earth edition could include a few deliberate comparisons, such as Wisconsin population distribution versus physical geography, rather than an indiscriminate layer catalog. A reference entry should not force a reader to lose their geographic context.

**Documented — barSieber1999:** The Atlas of Switzerland research describes geographic preprocessing and generalization together with multimedia cartography, thematic design, geographic referencing, and map-object identification. A contemporary launch report identifies approximately 250 topics and 600 maps. This represents a mature, large editorial effort, not a suitable immediate scope target.

### Maps as indexes into linked information

**Documented — glushko1989:** A compact-disc encyclopedia project transformed printed material into hypertext without discarding its existing editorial structure. It used a book index and hierarchy, cross-references, structured searching, and navigation between matches. The paper reports 1,138 entries, roughly 20 MB of text, 150 MB of graphics, and 40 MB of indexes. Those figures describe that project, not a required index-to-content ratio.

**Documented, abstract only — geoanchor1997:** GeoAnchor treated the map as an evolving index to a geographic hyperbase, including non-spatial nodes that inherit geographic associations. The abstract also describes weighting information for multi-scale presentation. Obtain the full paper before treating its implementation as established.

**Documented — hypercard1987 and voyager1993:** HyperCard encouraged exploration through linked cards and stacks; Voyager's electronic books brought editing aids such as searching and annotation into a constrained computer environment (a contemporary account describes HyperCard 2.1 and 2 MB RAM).

**Inference:** Different reference entries — a city, watershed, historical event, photographic exhibit, or comparative table — can relate to the same place without all being interchangeable geographic entities. Curated links and a small searchable hierarchy may provide more value per byte and per engineering hour than an arbitrary graph language. Treat the globe as one useful entry point, not the sole navigation interface.

### Encarta, and alternatives to Encarta

**Documented — marvin1998:** Microsoft patent US5781195 describes a globe drawing system with refinement during idle/nonmoving periods, reduced detail during movement, indexed contiguous blocks of geographic data, spatial neighborhood caching, interruptible work, and layers of geographic drawing information. It describes a preferred implementation and is evidence of ideas and intent, not proof that all mechanisms shipped in every Encarta edition.

**Documented — flora2004:** US6714215 describes discoverable media associated with map positions, including nearby previews and selection. A later patent proceeding preserves evidence of an Encarta Interactive World Atlas 2000 screenshot. The research interest is the general interaction of geographic context and associated media, not replication of proprietary interface assets.

**Reported — microsoft1997:** Microsoft's 1997 Virtual Globe launch material advertised a Windows 95 baseline of 486DX/50, 8 MB RAM, 2x CD-ROM, 29 MB disk space, and 640×480 display (16 MB recommended), along with approximately 1.2 million place names, statistical maps and tables, map pins, and favorites. These are publisher specifications and feature claims, not measured responsiveness. The earlier 1996 product and patent refer to different name totals; do not assume matching definitions or compare coverage directly.

**Documented — pcw1997:** A contemporary comparative review considered Encarta, 3D Atlas, Attica, Compton, Small Blue Planet, and other world atlases. It offers evidence of different priorities: thematic and educational exhibits, modularity, accessible gazetteers, cultural/statistical coverage, and user notes. Reviewers also found tradeoffs in map quality and magnification. No single product was excellent at everything.

**Inference:** Historical products are useful as a comparative design space. The product question is what combination of geographic browsing, reference browsing, comparative maps, and personal records is worth doing particularly well.

### A much earlier system: BBC Domesday

**Documented/reported — domesday1987:** The BBC Domesday system combined photos, prose, maps and statistical material on interactive videodiscs (LV-ROM, **not an ordinary CD-ROM**). Its technical account describes hierarchical geographic selection, keyword searching, a trackerball, BCPL software, national and community discs, and a machine with 128 KB RAM. It reports roughly 30 million words, 9,000 local areas of 4 × 3 km, and around 21,000 statistical datasets. These are reported system-scale figures, not Poodle Earth performance measurements.

**Documented — holdsworth2005:** The later preservation literature on Domesday highlights dependence on specialized readers and software.

**Inference:** Offline availability today is not the same as long-term recoverability. Open documentation, reproducible builders, explicit editions and separable source assets matter even for a small GPL atlas. A hybrid physical disc is both a charming distribution mechanism and an opportunity to test independence from present-day infrastructure.

## 4. Navigation, discovery, and evidence against the obvious design

Adding more linked material can create more opportunities to become lost.

- **Documented — nielsen1995:** Hypertext orientation depends on navigation aids including coherent structure, visible location, history and bookmarks. These are not decorative affordances.
- **Reported — scan1995:** An historical evaluation summarized in *Scan* reported that 65% of respondents found Encarta easier than print, 46% identified limited quantity of information, and only 11% found it more fun; information presentation was rated 4.14/5 versus navigation 3.23/5. These are results from one historical evaluation, not population-wide estimates. Sample and methodology should be re-read before stronger use.
- **Documented — shneiderman1996:** The information-seeking framework encompasses overview, zoom, filter, details, relating information, history, and extraction. It is broader than a slogan about zooming.
- **Documented — maceachren1994:** Cartographic visualization distinguishes private exploration from public communication, known from unknown information, and levels of interactivity.
- **Documented — been2006:** Dynamic map-labeling research explicitly considers consistency across changing views. Merely choosing an optimal static layout at each instant is not necessarily enough. Applicability to this spherical renderer requires testing.

**Inference:** Don't assume that a feature-rich interface, automatic links, countless names, or hover-driven previews yield learning. A user may need a searchable place list, a visible parent region, a stable selection, and back/forward before optional rich media or recommendations. Do not confuse navigational history, which records a journey, with curated links, which express editorial relationships.

Design questions worth preserving:
- What makes an atlas entry useful in the absence of the internet?
- Which relationships are editorial links, which are geographic containment, which are merely associations, and which are identity?
- Can an explorer compare two places without fighting a single selection state?
- Can a user follow a curated path, wander, and return to the path?
- Is the same entry easy to find both through a map and through an index?
- Does moving the globe preserve the distinction between current view and chosen place?
- How should optional regional content behave when its disc is absent?
- Can search results survive a change of edition without quietly changing meaning?

## 5. Optical-media engineering: what we know and do not know

**Measured/reported — Poodle Earth progressive-detail evidence:** The December evidence note (code checkpoint `7c6c8a2`) reports a roughly 301 ms quarter-degree terrain decode on the G4 under NetBSD (about 290 ns per cell), host-produced compressed terrain of roughly 0.41 MB for that grid, and an estimated drawing workspace around 57.1 MB for the quarter-degree grid. The note discusses a 32 MiB guard and the then-observed Classic partition targets around 12–24 MiB. These are different measurements, not additive descriptions of a single configuration. Refer to the original note for exact distinctions.

The same note modeled optical access rather than physically measuring it, using 22 settled views and 399 moving frames, nominal 4x and 8x media, a 1 MiB cache, and different patch sizes. At its modeled 4x settings (150 ms seek, 600 KB/s) it reports:

| Patch size in cells | Modeled seeks over trace | Read volume | Median settled load | Maximum settled load |
|---:|---:|---:|---:|---:|
| 16 | 270 | 354 KB | 2.4 s | 3.4 s |
| 32 | 127 | 393 KB | 1.3 s | 1.9 s |
| 64 | 77 | 532 KB | 0.7 s | 1.2 s |
| 128 | 46 | 813 KB | 0.5 s | 1.0 s |

**Measured/model result:** Morton ordering worsened seeks roughly 1.6–1.9 times relative to the row-order layout on that specific workload. Cache benefit was limited for a predominantly non-revisiting journey. Neither is a universal result about spatial indexes.

**Documented — waterloo1988, marvin1998:** Historical CD-ROM engineering and the Microsoft disclosure support attention to seeks, physical locality and prefetch. A small index or a compact representation is not a complete solution if each user action produces many random reads.

**Inference:** A simplified per-read model is access time ≈ seek overhead + bytes / transfer rate + decode time. With 150 ms and 600 KB/s, one seek is about the time needed to transfer 90 KB. This motivates measuring tradeoffs between reading extra bytes and issuing extra seeks; it does not prescribe a block size.

**Documented, abstracts only — bookstein1992, bell1993:** Text compression and full-text indexing research explored compact searchable storage and direct/random access. Bell et al. report an indexed compressed collection around half the original text size in their experimental context, with memory tradeoffs. Read the full papers before applying their numbers to modern atlas content.

**Inference:** Keep maps responsive with a base representation, defer refinement until settled, and measure atlas entries as their own access workload. A text lookup, gallery visit, and terrain refinement may favor different physical groupings. Avoid a single premature index format. Disk layout is part of the interaction design, not merely packaging.

## 6. Connection with the entity-identity investigation

A geographic reference system becomes more valuable over time when old favorites, annotations, links, and saved itineraries continue to mean what their authors intended. It also becomes more dangerous when a wrong match is silently presented as continuity.

Candidate rules for further identity research (proposals only):
- Give atlas entities project-owned stable IDs; treat upstream identifiers as scoped concordances rather than promises of permanent equivalence.
- Distinguish continuity of the same place from geographic succession or a related entity.
- Prefer unresolved, retired, or explicit candidate states to a silent redirect when the relationship is uncertain.
- Preserve the original anchor in a saved reference even if a verified redirect is followed.
- Concentrate expensive reconciliation and evidence in the modern builder; evaluate a compact lookup/exception table for runtime.
- Validate on successive releases and deliberate ambiguous cases, not just a few clean examples.

**Documented:** Who's On First has lifecycle and significant-event rules. Overture documents its own stability policy and limitations in tracing splits and merges. Wikidata merges can produce redirects and can be undone. OSM element identity is not a guaranteed permanent real-world place identity. Natural Earth introduced stable IDs in v4.1. These are overlapping strategies, not equivalent guarantees. Sources: `wofLifecycle`, `gersStability`, `wikidataMerge`, `osmIDs`, `naturalEarth41`.

**Reported:** Overture's November 2026 release notes give 1,958,051 removed records and an 88,418,121 denominator in the relevant reported place figures (roughly 2.21% as a simple ratio). This is an illustrative ratio of reported counts, not a validated churn rate or measurement of true real-world identity loss. Verify denominator semantics when reusing it quantitatively. [Release notes](https://docs.overturemaps.org/blog/2026/11/18/release-notes/).

**Measured — `acheson2019`:** A cross-source gazetteer matching study in the dissertation reported example rule-based precision/recall of 87.6%/78.8% and 91.4%/67.7%, and a best random-forest F1 of 0.902. The studied natural features and Swiss/GeoNames sources are not two consecutive Poodle Earth releases. These results illustrate the potential gap between a plausible matching rule and safe automatic identity resolution, not a transferable release failure rate.

**Inference:** A hypermedia entry that refers to a place is not necessarily itself that place. Geographic identity, content identity, and navigation history should not be fused. A future reference-work prototype can expose this boundary before a permanent format is selected.

## 7. Three next investigations — decision-changing results

These are candidate research experiments, not assignments or accepted feature scope.

### A. An atlas as a reference work (recommended first)

Read Ormeling, Glushko, and (obtain full text) GeoAnchor; compare Atlas of Switzerland with the BBC Domesday navigation descriptions. Draft a tiny Wisconsin edition of roughly 8–12 editorial entries on places and related geographic phenomena. No production implementation required. Use a simple paper or clickable prototype with a globe, index, entries, related links, and back/history. Try four tasks: answer a factual question, discover a related place, compare two places, and return to a prior context.

**Design-changing observations:** If people cannot complete tasks without relying on full-text search or constantly restarting, improve the information structure and navigation first. If a few curated links and a simple index suffice, avoid a general hypermedia engine. If non-place entries repeatedly require distinct anchors or multiple places, separate content objects explicitly from geographic entities. Record failures, not just enthusiasm.

### B. Optical-disc access on a real G4 (owner authorization required)

Compare a small number of candidate arrangements using the existing settled-view trace plus two reference workloads (journey through nearby entries and distant random lookups). Only with separately authorized hardware access, distinguish on the same hardware and medium cold versus warm access and measure wall-clock first useful content, total time, bytes, seeks or their best available proxy, and peak memory. Compare small contiguous regional bundles, larger bundles, and a deliberately scattered baseline. Run with physical CD and local disk. Keep drag free from media access. No compression format decision yet.

**Design-changing observations:** If seeks dominate and scattering harms real interaction, co-locate material used together and precompute simple indexes. If decode or graphics dominates instead, prioritize bounded representations. If larger bundles repeatedly exceed the Classic budget, constrain the maximum working set regardless of their modeled latency benefit. If coarse and refined data cannot coexist within the budget, preserve a useful coarse fallback rather than require a hard drive.

### C. Historical interaction and continuity

Get Encarta manuals/contemporary demonstrations and the full GeoAnchor paper; distinguish patent disclosure from an observed shipping feature. Construct a task-oriented comparison of historic atlases rather than a screenshot collage. Include a saved-reference migration example with one rename, one split, one upstream deletion, and an absent optional content pack. Evaluate an explicit unresolved state and distinguish content links from geographic identity.

**Design-changing observations:** If users interpret a redirect as a claim of identity, expose the event or require explicit confirmation for ambiguous changes. If optional packs can disappear without rendering the user's history incomprehensible, the saved anchor record may remain very small. If historical features actively impeded orientation, use that evidence to reject attractive but distracting interface ideas.

## 8. Scope and limitations

This is a selective literature checkpoint, not a systematic review, current issue-state reconciliation, legal analysis, or comprehensive gazetteer study. Some sources were available only as abstracts or leads and are marked in the [reference register](references.md). Recheck publication metadata, cited passages, and quantitative methods before formal publication. Historical hardware specifications and simulated access timings are not hardware acceptance. No implementation, source adoption, milestone or accepted design decision follows from this note. The existing [reading list on #392](https://github.com/jackwillis/poodle-earth/issues/392#issuecomment-8082523343) gives complementary evidence on inquiry and navigation.

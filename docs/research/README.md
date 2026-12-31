# Research index

Two things are hard to find from the document list alone: finished research that was never merged, and
questions that already have an experiment designed for them. This page points to both. It decides
nothing. An issue owns each topic, and nothing here is approved for implementation.

Research documents that are on `main` are listed in the [documentation index](../README.md).
Rendering and presentation experiments (EXP-01 to EXP-09, X0, X1a, X1b, X-AF1) have their own
[registry](rendering-experiment-program.md), and are not repeated here.

## Reading and historical research

- [Electronic atlas history and geographic hypermedia, 2026-12-31](electronic-atlas-history-2026-12-31.md): historical precedents, optical-media evidence and candidate experiments for #392, #72 and #48; no implementation authorized.
- [Annotated research references](references.md): stable citation keys, source links, relevance and reading limits. This is a bibliography, not the issue tracker or data-source approval list.

## Finished research kept on closed pull requests

Each pull request was closed without merging. The links go to the exact commit. "Synthetic" means
invented test data, not real geography.

GitHub currently serves the commits of a closed pull request, but a normal clone does not fetch them,
and nothing guarantees that they stay available. To get one, run `git fetch origin refs/pull/N/head`
with the number in the Report column.
The conclusions worth keeping are written out [below](#conclusions-to-keep), so that they do not
depend on those commits.

| Question | What was found | Limits | Standing | Report | Owner |
| --- | --- | --- | --- | --- | --- |
| How should several data packs combine into one atlas? | A single edition sealed by its publisher is simplest. A manifest adds only an explicit choice of packs. No measured need for a package manager. | Synthetic, host only | Experiment to reuse | [report](https://github.com/jackwillis/poodle-earth/blob/badf347/docs/research/composition-ade-experiment-2026-11-16.md) ([#179](https://github.com/jackwillis/poodle-earth/issues/179)), [background](https://github.com/jackwillis/poodle-earth/blob/ce4035f/docs/research/composable-atlas-bazaar-and-experiments-2026-11-16.md) ([#177](https://github.com/jackwillis/poodle-earth/issues/177)) | [#52](https://github.com/jackwillis/poodle-earth/issues/52), [#31](https://github.com/jackwillis/poodle-earth/issues/31) |
| What must stay the same when a reader changes edition? | Identity must not depend on which editions are installed. Installation order must not set priority. Conflicts and missing sources must be reported. | Synthetic; tests are not in CI | Experiment to reuse | [report](https://github.com/jackwillis/poodle-earth/blob/f6a453d/docs/research/edition-selection-semantics-2026-11-16.md) ([#182](https://github.com/jackwillis/poodle-earth/issues/182)), [open points](https://github.com/jackwillis/poodle-earth/issues/52#issuecomment-7146178721) | [#52](https://github.com/jackwillis/poodle-earth/issues/52) |
| Which responsibilities do publishing, combining and reading have? | Three logical roles. Three competing models stay open. | Synthesis, no experiment | Recorded on the owner | [note](https://github.com/jackwillis/poodle-earth/blob/33aca9e/docs/research/atlas-publication-composition-runtime.md) ([#207](https://github.com/jackwillis/poodle-earth/issues/207)) | [#52](https://github.com/jackwillis/poodle-earth/issues/52) |
| Can the atlas formats carry real Wisconsin data? | Yes. Keep specialized layers; the differences are in meaning, not byte layout. Two predictions failed. | Host only. Source licences unresolved: the county history has conflicting terms | Experiment to reuse | [report](https://github.com/jackwillis/poodle-earth/blob/7fecddd/atlas/research/wi_data/report.md) ([#187](https://github.com/jackwillis/poodle-earth/issues/187)) | [#52](https://github.com/jackwillis/poodle-earth/issues/52), [#53](https://github.com/jackwillis/poodle-earth/issues/53) |
| When may a card show a population? | Proposed rule: only for a reviewed entity with one preferred claim, a year and a known definition. | Ten synthetic cases, written by the same author. First run at that commit on 2026-12-25: no violations | Recorded on the owner | [note](https://github.com/jackwillis/poodle-earth/blob/8f051ef/atlas/reports/facts-contract-pilot.md) ([#191](https://github.com/jackwillis/poodle-earth/issues/191)) | [#137](https://github.com/jackwillis/poodle-earth/issues/137) |
| How should portable packs be distributed? | Build once, let each system's package only install the files. | Waits for external pack loading ([#48](https://github.com/jackwillis/poodle-earth/issues/48)) | Recorded on the owner; staging script to reuse | [note](https://github.com/jackwillis/poodle-earth/blob/7722453/docs/research/portable-atlas-distribution.md) ([#206](https://github.com/jackwillis/poodle-earth/issues/206)) | [#50](https://github.com/jackwillis/poodle-earth/issues/50) |
| Does a card fit beside the globe at 640×480? | The sidebar is readable: 25 rows, where a sourced card needs 11 to 13. | Host mock-ups. Written for the multi-window plan that [#404](https://github.com/jackwillis/poodle-earth/issues/404) replaced; the measurements still apply | Measurements kept below; layout advice superseded | [note](https://github.com/jackwillis/poodle-earth/blob/21bcb1b/docs/design/workspace-usability-experiment-148.md) ([#186](https://github.com/jackwillis/poodle-earth/issues/186)) | [#404](https://github.com/jackwillis/poodle-earth/issues/404) |
| What should the pointer promise? | Proposed priority table. A selected country makes the whole globe show the pointing hand. | Not implemented | Input to the next slice | [note](https://github.com/jackwillis/poodle-earth/blob/99d2923/docs/design/cursor-affordance-contract.md) ([#244](https://github.com/jackwillis/poodle-earth/issues/244)) | [#242](https://github.com/jackwillis/poodle-earth/issues/242) |
| Which platforms could share an FLTK front end? | A dependency map and test gates. | Nothing was built. Frontend policy has moved since: read [#183](https://github.com/jackwillis/poodle-earth/issues/183) first | Recorded on the owner | [note](https://github.com/jackwillis/poodle-earth/blob/6a5ae99/docs/research/fltk-portability-dependency-model.md) ([#236](https://github.com/jackwillis/poodle-earth/issues/236)) | [#183](https://github.com/jackwillis/poodle-earth/issues/183) |
| Which of 71 platform scenarios are worth pursuing? | 106 candidate routes, none with full evidence. The next step is real cost data, not more modelling. | The costs are invented inputs to the model, not estimates | Experiment to reuse, once real costs exist | [model](https://github.com/jackwillis/poodle-earth/blob/0cda391/research/platform-strategy/README.md) ([#239](https://github.com/jackwillis/poodle-earth/issues/239)), [coverage](https://github.com/jackwillis/poodle-earth/blob/c7bcec2/research/platform-strategy/COVERAGE.md) ([#241](https://github.com/jackwillis/poodle-earth/issues/241)) | [#247](https://github.com/jackwillis/poodle-earth/issues/247) |
| Would a faster reciprocal square root help on the G4? | No gain shown for a whole render, and no drawing bug found. The current code stays. | Host measurements | Settled; harness to reuse | [record](https://github.com/jackwillis/poodle-earth/blob/5153b1f/docs/research/rsqrt-experiment-145.md) ([#180](https://github.com/jackwillis/poodle-earth/issues/180)) | [#145](https://github.com/jackwillis/poodle-earth/issues/145) |
| Should PowerPC builds turn off fused multiply-add? | No. It costs about 2.6% per drag frame, and it cannot by itself make G4 pixels equal host pixels. | G4 under NetBSD | Settled | [result](https://github.com/jackwillis/poodle-earth/pull/387#issuecomment-7797101315) ([#387](https://github.com/jackwillis/poodle-earth/issues/387)) | [#145](https://github.com/jackwillis/poodle-earth/issues/145) |
| Should names during a drag also refresh on a timer? | No. Short gaps rose from 17 to 33. Every fourth frame was kept. | Host replay | Settled | [result](https://github.com/jackwillis/poodle-earth/pull/355#issuecomment-8006378374) ([#355](https://github.com/jackwillis/poodle-earth/issues/355)) | [#346](https://github.com/jackwillis/poodle-earth/issues/346) |
| Can anti-aliasing quality be judged with certified error bounds? | The mathematics exists. No scoring was authorized. | Paused; CI fails at these commits | Historical | [#195](https://github.com/jackwillis/poodle-earth/issues/195), [#196](https://github.com/jackwillis/poodle-earth/issues/196), [#202](https://github.com/jackwillis/poodle-earth/issues/202) | [#25](https://github.com/jackwillis/poodle-earth/issues/25) |

The Python tests of four of these still pass at the linked commits, run on Linux x86-64 with Python
3.15.3 on 2026-12-25: data packs (21 tests), edition changes (73), Wisconsin data (40, one skipped
because it needs downloaded sources) and the platform model (17).

### Conclusions to keep

None of these is an accepted design. They are the results that later work should start from.

**Combining data packs and editions** (synthetic data, host only; [#179](https://github.com/jackwillis/poodle-earth/issues/179), [#182](https://github.com/jackwillis/poodle-earth/issues/182))
- Installing or listing packs in a different order must never change an answer.
- Priority between sources is an explicit choice by the reader, for each kind of data. Without one,
  sources that disagree give "unresolved", with every candidate listed. They never give a silent winner.
- A matching name or position never joins two records. Only a reviewed link does.
- A source that contradicts itself is rejected when the pack is built.
- A saved reference keeps the entity's identity, plus a readable hint. A wrong hint never changes the target.
- The cost: adding an overlapping edition can make a known value unresolved until the reader ranks it.

**Adding statistical and historical layers** (real Wisconsin samples, host only; [#187](https://github.com/jackwillis/poodle-earth/issues/187))
- Geometry dominates size in every design, so a general-purpose store saves nothing there. It took
  2.3 to 4.4 times the space of a specialized layer for dense statistics.
- The hard part is meaning: missing-value codes, dates with an end point, and boundaries that were
  proposed but never adopted. Each format must handle these explicitly.
- Full-resolution county history is too detailed to load as it is: 1.16 MB for the largest shape.
  Simplify the shapes before planning such a layer.

**Reading a card in the sidebar** (computed layouts and mock data, no Mac; [#186](https://github.com/jackwillis/poodle-earth/issues/186))
- At 640×480 the sidebar shows 25 rows. The longest facts card needs 13 with a very wide font.
- Height runs out before width. Put the source line last and keep fact lines under about 60 characters.
- Raised in review and still open: if Information is hidden, a first selection should visibly do something.

The CI strategy in [#250](https://github.com/jackwillis/poodle-earth/issues/250) was closed as out of date. [#164](https://github.com/jackwillis/poodle-earth/issues/164#issuecomment-8083945318) holds the ideas that remain.

## Questions with an experiment already designed

Start from the linked comment. Each says what to compare and what to hold fixed.

| Question | Design | Related |
| --- | --- | --- |
| Which city dots and names should a view show? | [#38, comparison of six rules](https://github.com/jackwillis/poodle-earth/issues/38#issuecomment-8080771956) | [#88](https://github.com/jackwillis/poodle-earth/issues/88), [#153](https://github.com/jackwillis/poodle-earth/issues/153); interim proposal in draft [#336](https://github.com/jackwillis/poodle-earth/issues/336) |
| Capitals for country names, and city names left of their dot: what is lost or gained? | [#38, host counts](https://github.com/jackwillis/poodle-earth/issues/38#issuecomment-8043280316). The comparison by eye is still to do | [#342](https://github.com/jackwillis/poodle-earth/issues/342) |
| What should Back return to after the reader has wandered? | [Counterexample](https://github.com/jackwillis/poodle-earth/pull/436#issuecomment-8081517937) and [candidate rule](https://github.com/jackwillis/poodle-earth/pull/436#issuecomment-8082461732) on draft [#436](https://github.com/jackwillis/poodle-earth/issues/436) | [#378](https://github.com/jackwillis/poodle-earth/issues/378), [#296](https://github.com/jackwillis/poodle-earth/issues/296) |
| What should the reader see when memory is short? | [#56, four outcomes and the faults to inject](https://github.com/jackwillis/poodle-earth/issues/56#issuecomment-8082461505), with an [observed case](https://github.com/jackwillis/poodle-earth/issues/56#issuecomment-8081517622) | [#114](https://github.com/jackwillis/poodle-earth/issues/114), [#58](https://github.com/jackwillis/poodle-earth/issues/58) |
| Is a browser front end practical? | [#178, sequence](https://github.com/jackwillis/poodle-earth/issues/178#issuecomment-7720076423) and [first result: the core runs under Node](https://github.com/jackwillis/poodle-earth/issues/178#issuecomment-8057431746) | [#256](https://github.com/jackwillis/poodle-earth/issues/256) |
| Which platform next, and what counts as supported? | [#247, reader journey and proposed support levels](https://github.com/jackwillis/poodle-earth/issues/247#issuecomment-8082636143) | [#183](https://github.com/jackwillis/poodle-earth/issues/183), [#253](https://github.com/jackwillis/poodle-earth/issues/253) |
| Does the atlas prompt a second question? | [#392, an open-ended reader session](https://github.com/jackwillis/poodle-earth/issues/392#issuecomment-8082462586) | [#404](https://github.com/jackwillis/poodle-earth/issues/404) |

Sources on revisiting pages, map lettering, information foraging and older electronic atlases, with
what each one does and does not show, are in the
[reading list on #392](https://github.com/jackwillis/poodle-earth/issues/392#issuecomment-8082523343).

## Adding to this page

Add a row when finished research is closed without merging and nothing on `main` holds its conclusion.
Routine decisions and comments need no row. Give the result, its limits and a link to an exact commit
or comment. Remove a question when its issue records an answer. Do not copy status here.

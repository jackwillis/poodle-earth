# ADR 0008 — Shared dispatch for retained globe frames

**Status** · Proposed, 2026-12-14. The owner approved trying shared dispatch with Classic and X11 in principle. ADR acceptance is pending review under [#256](https://github.com/jackwillis/poodle-earth/issues/256).
**Scope** · Revisit only [ADR 0002 D6](0002-rendering-shared-code-and-usability.md#decisions).

## Proposed decision

Allow Classic and X11 to share a small, allocation-free dispatch function when the same decisions
about invalidation and retained presentation recur in both adapters. The evidence threshold is two
real callers with a common contract. Keep `Model`, `Msg`, `update()` and the existing portable
rendering helpers. Each adapter interprets the returned values and owns the event loop, clocks,
wake deadlines, work budgets, upload throttle, surface allocation and locking, fonts, and pixel
submission. D6 continues to rule out a coordinator or host-interface class. This proposal leaves
rendering, terrain inventory policy, pack replacement, and release scheduling to their own work.

The first decision worth sharing is which frame can replace the retained one. Classic has an
existing GWorld and X11 has an existing XImage. A shared rule is useful only if both can enforce it
with those surfaces and preserve their native scheduling. The earlier X11 fix shows the value of
the rule and is also evidence that a small adapter-local fix can suffice.
[Owner direction on #256](https://github.com/jackwillis/poodle-earth/issues/256#issuecomment-7686694567),
[X11 held-Expose fix #262](https://github.com/jackwillis/poodle-earth/pull/262).

## Dispatch today

Source baseline is main `8c4a6287b3c309a04d004ca1bc2e6a94f86e9076`. Open PRs are evidence for the
next slices. The table describes main.

| Decision or action | Classic | X11 |
| --- | --- | --- |
| Route input and execute `Effects` | Toolbox events and pointer sampling feed `Application::apply`. It runs `update()`, follows focus with `reshow()`, compares generation, cancels the runner and queued submission on change, and forces redraw if leaving an old Refine view. Starts a requested job with the embedded terrain scene, re-ticks after `Resize`, converts the wake delay to a deadline, queues redraw and handles pick. | X events feed `App::apply`. `Repaint` returns early. The main path does the same update, focus, generation/cancel and old-Refine redraw checks. It starts a job with `packs_.for_model()`, re-ticks on redraw from `Resize` or `RegisterElevation`, queues redraw, handles pick, arms the wake and syncs native UI. The `Effects::present_only` branch is bypassed by the early `Repaint` return. |
| Turn or run refinement | The loop calls `render_moving()` then converts and copies the full moving frame. Foreground work is sliced between Toolbox events. A refinement band marks presentation dirty. When eligible, `present_step()` captures a complete GWorld and then submits rows on later turns. | `present()` renders the moving frame and uploads it. The loop runs bounded runner steps between X events. `present_refine()` suppresses or throttles upload, setting `upload_dirty_`. `upload()` composes and packs the whole XImage, then submits rows with `XPutImage`. |
| Pause, uncover, change an overlay | `updateEvt` brackets a copy with `BeginUpdate`/`EndUpdate`. The copy can convert live pixels in the foreground when there is no submission pending, including during a hold. Night and other `reshow()` paths can also convert live pixels. | Last `Expose` calls `apply(Repaint{})`. When held it resends the packed XImage if valid and no redraw is pending. Ordinary unheld Expose can reconvert. Overlay `reshow()` calls `upload()` without the hold check and can overwrite the retained image. |
| Release and finish | Mouse-up calls `apply(PointerUp{})`, then requests a capture if dirty, past Moving and no redraw is queued. Finished outcomes go through `apply(RefinementFinished{generation, level})` before the loop requests the final snapshot. | Button release calls `apply(PointerUp{})`, then uploads if dirty, past Moving and no redraw is queued. The finished path can flush eligible dirty pixels before dispatching the completion and starting a successor. |
| Pick and resize | A delayed `Effects::pick` calls `overlays_.click`, shows the card and feeds `PickResolved` back through `apply`. `buffers()` prepares a framebuffer and GWorld before quiescing old work and installing them. A refused grow leaves the current view. | The same pick flow updates the information window. `make_buffers()` prepares framebuffer and XImage before quiescing old work and installing them. On refusal the window manager may have resized the outer window. The old globe stays at its accepted size and may be clipped. |

[Classic dispatch and pick](https://github.com/jackwillis/poodle-earth/blob/8c4a6287b3c309a04d004ca1bc2e6a94f86e9076/src/platform/os9/main.cpp#L755-L816),
[Classic loop and update events](https://github.com/jackwillis/poodle-earth/blob/8c4a6287b3c309a04d004ca1bc2e6a94f86e9076/src/platform/os9/main.cpp#L224-L428),
[Classic capture and replacement](https://github.com/jackwillis/poodle-earth/blob/8c4a6287b3c309a04d004ca1bc2e6a94f86e9076/src/platform/os9/main.cpp#L488-L554),
[X11 dispatch and pick](https://github.com/jackwillis/poodle-earth/blob/8c4a6287b3c309a04d004ca1bc2e6a94f86e9076/src/platform/x11/main.cpp#L406-L481),
[X11 refinement and upload](https://github.com/jackwillis/poodle-earth/blob/8c4a6287b3c309a04d004ca1bc2e6a94f86e9076/src/platform/x11/main.cpp#L665-L897),
[X11 expose and release](https://github.com/jackwillis/poodle-earth/blob/8c4a6287b3c309a04d004ca1bc2e6a94f86e9076/src/platform/x11/main.cpp#L1111-L1157),
[X11 replacement](https://github.com/jackwillis/poodle-earth/blob/8c4a6287b3c309a04d004ca1bc2e6a94f86e9076/src/platform/x11/main.cpp#L341-L382).

`Effects` already carries the redraw, one-shot wake delay, refine request, pick, repaint and quit
signals. The model checks a completion against its active generation and level. `RefineRunner`
owns the job and reports its original identity and finished/aborted outcome. Its `ZoomPreview`
maintains a separate render cache. Cancellation can keep a partial zoom source. That cache and the
working `Framebuffer` are inputs to rendering. `ShownFrame` composes a temporary presentation
source with raster overlays and progress, then restores any rows it borrowed. A retained native
capture is produced from that source and has its own lifetime. Classic directly supplies its
one scene while X11 registers its loaded grids, so job comparisons must control the model
inventory and the renderer's available scene independently. [Core effects](../../include/globe/app.hpp),
[Update](../../src/core/app.cpp), [Runner](../../src/render/refine_runner.cpp),
[Composition](../../src/render/shown_frame.cpp), [Classic terrain setup](https://github.com/jackwillis/poodle-earth/blob/8c4a6287b3c309a04d004ca1bc2e6a94f86e9076/src/platform/os9/main.cpp#L175-L183),
[X11 registration](https://github.com/jackwillis/poodle-earth/blob/8c4a6287b3c309a04d004ca1bc2e6a94f86e9076/src/platform/x11/main.cpp#L122-L126).

## Smallest shared interface

Keep gesture thresholds, the accepted viewport, camera, selection and refinement progression in
`Model` and `update()`. Extend the dispatch boundary with value inputs for the presentation
observations the model cannot see. These signatures are a sketch of two entry points to the same
policy. Both return values, with no callbacks or resource handles.

```text
dispatch(Model&, Msg, PresentationFacts) -> { Effects, cancel_refinement, presentation }
present_intent(const Model&, PresentationRequest, PresentationFacts) -> presentation

PresentationRequest = Uncover | OverlayChanged | MovingFrameReady | RefinementFrameReady
presentation       = Keep | ReplayApproved | RequestCapture
```

- `dispatch` calls `update()` once. A generation change requests runner cancellation and promotes
  redraw if the previous stage was Refine. Reuse `Effects` for start, wake and pick. Consume
  `present_only` as `Uncover`. Derive the hold-to-release decision from the before/after model and
  the pending frame and overlay facts. A queued moving redraw takes precedence over capturing old
  working pixels. A compatible, dirty frame makes a paused release request a capture even when its
  job already finished. An eligible overlay-only change can also request a capture.
- `PresentationFacts` is a by-value view of adapter state. It needs the installed surface epoch,
  the optional approved capture stamp, a compatible working frame's identity and readiness,
  whether a redraw is queued, and requested versus applied overlay revisions. A capture stamp
  identifies the surface epoch, the captured view generation, the composition revision, and a
  capture serial within that surface. A ready refinement band can offer a full composable frame.
  Completion of the terrain job is a separate fact.
- `present_intent` decides capture eligibility and source. A freshly rendered moving frame may
  replace the retained capture during the hold. Held refinement stays offscreen. Held uncover
  replays the last complete capture of the installed surface, even if a newer view is pending.
  With no valid capture it leaves the background visible. An ordinary unheld uncover can retain
  the adapter's current refresh behavior by requesting an eligible capture, using retained pixels
  if needed until that refresh is possible. An overlay request changes the requested setting
  immediately and leaves composition pending during the hold, per [#263](https://github.com/jackwillis/poodle-earth/issues/263#issuecomment-7686695026).
  If another moving frame is captured while held, use the last applied overlay settings. On
  release, the first eligible capture takes the latest requested settings.

Apply the plan in dependency order. Quiesce an obsolete job before another start or retirement
of borrowed storage. Record a redraw before servicing a capture or pick that depends on the view.
Start only the requested generation/level against the installed resources. Preserve the resize
clock anchor by feeding a timestamped `Tick` through normal dispatch after an accepted resize
or registration that needs its first time sample. The adapter supplies that timestamp, installs
the single wake deadline, and decides when to do bounded work or submit pixels. A synchronous
pick can immediately return `PickResolved`. A deferred pick must carry the generation and a
request identity, so a newer click or invalidating input can discard its result before dispatch.
Pick resolution and card presentation keep their existing adapter entry points.

In `Application::apply` and `App::apply`, this lifts the update/generation/old-stage comparison,
the decision to cancel and redraw, and the duplicate post-release decision. Route Classic
`updateEvt` and X11 `Repaint` through the same uncover rule. Route both `reshow()` paths, including
focus changes, and both refinement presentation paths through the eligibility rule. Remove the
bypassed X11 repaint arm when its callers have migrated. Do this at the native call sites rather
than adding a second effect interpreter. The adapters still call `runner_.start`, resolve picks,
manage dirty rows, and translate capture and replay intents to native operations.

### Approval, failure, and view values

Approval means a complete, eligible capture in the **currently installed** native surface.
Window submission may follow in slices. Start conversion only when the candidate still matches
the current view, surface and eligible overlay settings. Commit a new stamp after successful
conversion of the complete capture. Submitting the approved pixels leaves the stamp and refinement
job alone. Classic uncover can blit approved pixels without advancing the row-submission
cursor. Keep the GWorld or XImage immutable while slices of that capture still need its bytes.
Recheck eligibility before a delayed capture writes and reject stale completion reports.

For resize, prepare native storage first. Refusal preserves the old accepted viewport, epoch,
approval, wake and job. On success quiesce old readers, install the candidate, advance the epoch
and clear approval, then dispatch the accepted `Resize` before the next event or capture. A blank
new surface cannot replay the old capture. A failed capture makes no new approval. Retain an old
stamp only if the native owner can still vouch for those bytes. Treat inaccessible or potentially
overwritten pixels as unavailable and retry on a later eligible event, without spinning. Any
completion tied to a retired surface or obsolete job is discarded. A cancelled/aborted runner
outcome never becomes `RefinementFinished`.

Take view inputs from the model at the decision point. The first slice needs the accepted camera
and viewport, generation, hold/stage, style identity, and focus/overlay settings. Use the same
typed built-in cartographic style across motion and refinement. Detail may change while palette,
feature strokes and font-role intent stay consistent. Track layer compatibility with the inputs
that layer actually reads. Terrain consumes the view and terrain/style state. Night and measure
consume the compatible base view and applied overlay settings, with a supplied wall-time sample
when required. Label placement consumes the displayed view, dot geometry, label toggles and a
native font-metrics revision. Draw a label result only with the view it was computed for, and
retain a compatible ready result across refinement steps. A separately drawn layer must follow
the retained capture's identity on replay. Keep role resolution, measurement and cadence native.
[#25 style direction](https://github.com/jackwillis/poodle-earth/issues/25#issuecomment-7717824246),
[#346 cadence experiment](https://github.com/jackwillis/poodle-earth/issues/346),
[prompt labels #345](https://github.com/jackwillis/poodle-earth/pull/345),
[drag labels #347](https://github.com/jackwillis/poodle-earth/pull/347).

## Acceptance replay

Feed both adapter dispatch paths the same normalized input times, camera and viewport, terrain
inventory and scene, and synthetic readiness/capture observations. Compare semantic `Effects`
and presentation actions at checkpoints. Instrument capture and readback separately, with distinct
fixture values for live, retained and visible pixels. The expected sequence follows the contract.

| Input or observation | Assert |
| --- | --- |
| **Turn.** Start from an approved frame. Press, move inside slop, then turn past slop. | Press and inside-slop move preserve render generation and approval. The actual turn increments generation, cancels the obsolete job if present, requests a redraw, and approves the complete moving capture `M` on the current surface. |
| **Pause**, with the button still down. Fire the applicable ticks. | `Moving → Settle → Refine` follows the model delays. One start for the current generation/level. Feed a ready refinement band with working pixels different from `M`. Approval and displayed globe remain `M`, even if the current job finishes before release. |
| **Uncover**, toggle Night during the hold, then uncover again. | Both uncovers replay `M`, including its original overlay composition, with zero live conversions and no change to the job, generation, progress or wake. The requested Night setting changes immediately. Multiple toggles coalesce to the latest request. The composition revision on `M` stays put. |
| **Release** after a paused refinement. Run once with work still active and once after it finishes. | Hold clears and generation is preserved. Start and moving-render counts stay fixed. The next eligible complete capture uses the current compatible refined pixels and latest requested overlay. Only successful capture replaces `M`; native submission follows. The active job, if any, continues. |
| **Late result** from the view before the turn. Inject it while the current job is active, then again after release. | Stale generation has no effect on job progression, progress, wake, capture or approval. Also inject a wrong-level result and duplicate the valid completion. Only the first current generation/level completion advances or settles the model. A cancelled or aborted result never publishes. |

Additional cases cover release before the pause threshold with ordinary graticule restoration,
an expired versus superseded delayed pick, overlay
changes with zero new bands, refused resize, successful replacement before the first capture,
failed capture with intact versus inaccessible retained bytes, and stale work after replacement.
At the moving-to-refining boundary, assert that the style identity is stable and that only layers
compatible with the captured view can be submitted. A zoom at its clamp and a render-neutral
command preserve generation, job, wake and approval under the separately reviewed
[#13 contract and PR #352](https://github.com/jackwillis/poodle-earth/pull/352).
Use negative controls that route held uncover through live conversion, skip the pending overlay on
release, and accept an obsolete completion. The corresponding independent assertions should fail.
Compare frame identities, compatible layers and job requests. Allow native row counts, wall-clock
cadence, and glyph rasterization to vary. A normalized replay proves decision parity for the fixture.

### Follow-up replay — country label continuity at refinement start

Present a final moving frame with a country label that remains enabled and fits the same displayed
view. Hold the camera, viewport, style and font metrics fixed. Enter refinement and offer a first
eligible refined frame while deliberately delaying replacement label placement through at least one
presentation. Assert that the plan still supplies the compatible moving-frame label on every
presentation before the replacement is ready. A refined presentation with a blank label step fails
the replay. Then make a replacement placement with a different label set ready and assert that the
next eligible presentation uses the new set. As a negative control, clear the old
placement on entry to Refine and verify that the continuity assertion fails. At the native boundary,
compare successive window presentations to check that pixel submission carries or redraws the label.

Track this separately under #256. Confirm the affected build and trace the last moving frame
through the first refined presentations to establish the cause. This follow-up can proceed
independently of the retained-frame fixes. [Label flash observation](https://github.com/jackwillis/poodle-earth/issues/256#issuecomment-7717827167).

## Migration and decision gate

1. **Classic retained repaint.** Review [#267 / PR #354](https://github.com/jackwillis/poodle-earth/pull/354)
   independently. Its draft uses the existing GWorld and covers blank surfaces, failed locks,
   release and replacement with a host fixture. Cross-build Classic and request a separate
   owner-run OS 9 check for actual Toolbox event delivery, `LockPixels`, `CopyBits` and names.
   Record operations that end the drag as separate traces.
2. **X11 held overlay.** Under [#263](https://github.com/jackwillis/poodle-earth/issues/263), keep
   requested overlays pending through the hold. Use a real key event and independent Xvfb window
   readback at depths 16 and 24. Compare against the prior approved pixels and the post-release
   composition. Exercise held early/mid/finished refinement and a blank surface. This PR can
   prove the rule with adapter-local code on top of the merged #262 expose fix.
3. **Compare shared dispatch with the two adapter-local implementations.** After the Classic and
   X11 fixes, run the normalized replay against both real adapter paths. Try the value-level function
   on both callers in one extraction PR. Compare replay, X11 readback and Classic cross-builds on
   the adapter-local and extracted revisions. Review which decisions about invalidation, capture
   eligibility and release the function removes, and verify that each adapter keeps its native
   ordering. Resolve any deterministic regression before moving on.
4. **Decide after the G4 comparison.** An owner-run G4 A/B on the same OS, display depth, viewport,
   edition and app partition should record revisions and artifact hashes, observed motion/refinement
   continuity, event turn and capture/copy times, release-to-first eligible presentation, and peak
   memory including resize. Cross-builds establish buildability. Keep the extraction only if it
   removes duplicated decisions, preserves native ordering, and passes the G4 comparison.

**When to keep adapter-local dispatch.** Prefer the local fixes plus the common replay if they
leave only a few clear branches, or if the extraction introduces duplicated bookkeeping, native
special-case flags, an additional full-frame surface, or ordering changes to accommodate one loop.
An inability to preserve the retained image or a reproducible regression in G4 responsiveness or
peak memory is a reason to keep local dispatch. A shared predicate remains an option if eligibility
is the only repeated decision. A third frontend or agreement between mocks alone is insufficient
evidence for a broader interface. Jack decides on the D6 amendment before any extraction lands.

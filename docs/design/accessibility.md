# Accessibility and interaction reference

Status: design guidance, 2026-12-28. It is not an ADR, a release gate or a claim that Poodle Earth
conforms to any standard. The six [reader journeys](reader-journeys.md) turn it into tasks. The
[audit of 2026-12-28](../accessibility-audit-2026-12-28.md) says what the program did on that date.

Accessibility here is not a feature or a separate mode. It is part of how the atlas is designed, how
its state is represented, and whether different readers can do the same tasks on each platform.

How to read the labels:

- **[Decision]** was made by Jack on 2026-12-28.
- **[Guidance]** says what a cited source says. WCAG is a web standard, and W3C calls its reading for
  other software, WCAG2ICT, informative and "not a standard" [1]. It guides us; it does not bind us.
- **[History]** is a period convention for one platform. It describes that platform, not ours.
- **[Study]** is a research finding, with its size.
- **[Project]** is our own inference or proposal, open to change.

## Decisions

- **Escape never quits.** It cancels an operation, closes something temporary or leaves a tool. An idle
  Escape does not clear the selection. The future workspace gets its own Clear Selection action.
- **Quitting is deliberate** and uses the platform's own command. No plain letter quits.
- **A modified key is not the plain key.** Ctrl, Alt, Command and Super combinations never fall through.
- **Right explores eastward and Left westward**, provisionally. Today Right turns the globe and shows
  the west. The change waits for the wider design of movement and zoom.
- **Computed geographic observations are welcome** when their meaning, source and limits are clear.
- **Equivalent across platforms** means the same capabilities and the same application meaning. It does
  not mean the same widgets or the same keys.

[Pull request #480](https://github.com/jackwillis/poodle-earth/pull/480) carries out the first three on
X11, in Find as well as on the globe, and is on `main` since 2026-12-30. Classic already never quits on a plain key. The rest belongs to the
[workspace design](https://github.com/jackwillis/poodle-earth/issues/404).

## 1. Principles

1. **One meaning, several routes.** [Project] A place can be reached by its marker, by Find, by a
   list, from a related place and from its card. All arrive at the same selection and the same words.
2. **The map is one view of the atlas.** [Project] Drawing is a presentation of shared facts. If a
   fact exists only as pixels, some readers cannot have it, and no test can check it.
3. **Never one cue alone.** [Guidance] WCAG 1.4.1 [2]. [History] Apple, 1992: "you shouldn't use color
   as the only means of communicating important information" and "Always design for black and white
   first and then colorize that design" [3]. The same applies to sound, hover and motion.
4. **Modes are visible.** [History] "there must be a clear visual indicator of the current mode, and
   the indicator should be near the object most affected by the mode" [4].
5. **Escape means "let me out of here."** [Decision] The words are Apple's [3]. It never means "quit".
6. **Actions can be reversed.** [History] "actions on the computer are generally reversible" [5].
7. **Improve the ordinary route first.** [Project] Large targets, clear labels and a list of nearby
   places help everyone. Avoid a separate "accessible mode" that then goes untested.
8. **Slow machines are a reason, not a synonym.** [Project] Supporting a 1999 computer serves people
   who own one. It is not disability access, and the two are reported separately.

## 2. Words we use

Keep these apart in code, design and tests.

| Term | Meaning | How it should show |
| --- | --- | --- |
| Hover | the pointer is over something | temporary name; never the only route to that name |
| Keyboard focus | where the next key goes | frame around the control or the globe |
| Highlighted row | the row Return would choose | inverted row |
| Preview | shown for consideration, not chosen | differs from a selection by shape or words |
| Selection | the place the atlas is about | mark on the map, name in text, card |
| Active tool | what a click or Return will do | named in text, near the globe |

WCAG also separates focus from selection: the ARIA practices say the selected state must be "visually
distinct from the focus indicator" [6].

## 3. Recommendations

### Keyboard

- Every task works without a pointer [Guidance: 2.1.1 [1]; GNOME: "every action should also be possible
  with the keyboard" [7]; History: "a mouse method and an alternative keyboard method" [8]].
- Tab and Shift-Tab move between regions; arrows move within one. A native toolkit's own order wins
  where there is one. [Project]
- Focus is always visible (2.4.7 [1]) and returns to a sensible place when a pane closes [6].
- Choose shortcuts by the character typed, not by the unshifted key. Then `?` works on every layout
  that can type it. [Project]
- A plain-letter shortcut can be set off by a slip or by speech input. WCAG 2.1.4 asks for a way to turn
  it off, remap it, or limit it to when its part has focus [9]. For us, letters act only when the globe
  or its toolbar has focus. [Project]
- One arrow press moves by a fraction of the view, so that the old and new views overlap. [Project]
- The controls list is itself operable by keyboard, including scrolling.

### Pointer

- Anything done by dragging has a single-pointer alternative. WCAG 2.5.7 uses this example: a map that
  can be dragged also "has up/down/left/right buttons" [10]. Keyboard access does not meet that point.
- Controls aim for 24x24 CSS pixels or more (2.5.8 [11]); Apple lists 28x28 points as the macOS default
  and 20x20 as the minimum [12]. Convert to the platform's own units.
- Map markers are exempt from the size rule because their position is the information, but W3C "strongly"
  encourages another way to do the same thing [11]. For us: Find, plus a "nearby places" list
  when several markers are within reach of the pointer.
- Use the system's double-click time where there is one. Do not add new timed gestures. [Project]
- Act on release, and let the reader back out by moving away (2.5.2).

### Text and marks on the map

- Text: 4.5:1, or 3:1 when large (1.4.3 [13]). Marks needed to understand the map: 3:1 (1.4.11 [14]).
- **Check against the ground actually beneath the text, in every look.** A label crosses sea, forest and
  borders. An average is not enough; report the share of text pixels below the line.
- A thin outline counts as part of the letter; a wide one counts as background [13]. A one-sided
  one-pixel shadow protects one side only. An outline all round is the safer default. [Project]
- Selection uses at least two of: outline with a dark or light edge, pattern, shape, a name in text.
  Orange on Map greens and blue has a luminance contrast of about 1.0 to 1.3, so hue does the work
  there; the dotted fill and the pointer's black edge are what survive in gray.
- About 8 percent of men have a color-vision impairment [15].
- Let readers choose text size and how many labels show. [Project] WCAG2ICT asks software to work with
  the platform's text sizing as far as the platform provides it (1.4.4 [1]).

### State, feedback and dismissal

- Selection, active tool and "still drawing" are stated in words somewhere stable, such as a status line.
- Say what a tool is waiting for: "Measure: choose the first point."
- One press of Escape undoes one step: close a menu or list, hide help, cancel a preview, leave the
  tool. Then nothing. [Decision] for the principle; the order is [Project].
- An empty or unavailable result says why and what to do next. Find already does this well.
- Hiding Information, once that exists, keeps the selection named elsewhere.
- Name an unavailable feature and its reason. Do not simply leave it out.

### Motion

- No essential information depends on movement. Every animated change has an instant form with the same
  result.
- Follow the system's reduced-motion setting where one exists; elsewhere offer a preference if we add
  motion. WCAG 2.3.3 is level AAA [16] and WCAG2ICT does not cover it, so this is a choice.
- After settling, nothing moves on its own.

### Words

- Answer the obvious question first: what it is, where it is, what is around it. Sources come after.
- Mark what is sourced, what is worked out and what is unknown.
- Avoid "click" where the action has another route: "choose a point".

## 4. A map without the picture

[Study] A framework for judging text maps found that tables and turn-by-turn directions "fail to meet"
its 15 criteria for equivalent purpose, while audio maps, text-adventure maps and audio descriptions
met them [17]. Its authors include people who make one of the products it favors, so treat the ranking
with care. The criteria are the useful part: a reader needs general information, spatial information and
spatial relationships.
[Study] Five screen-reader users tried generated descriptions of the current map view: four finished the
tasks. They asked for search, comparison between regions and a data table [18].
[Study] Work with 13 blind and low-vision readers on charts names three things to design: structure,
navigation and description [19].

**So speech is not enough.** Reading today's cards aloud would give a name, coordinates and source
notes. It would not say what country Lagos is in or what is near it.

| Kind of object | Shared core should provide | Without the picture |
| --- | --- | --- |
| City | name, kind, position, containing country, nearest cities with distance and direction | Find, card, list |
| Country or region | name, label point, neighbors with direction, cities inside, rough extent | list, card, neighbor links |
| Any point | coordinates, country or sea, nearest places | "Describe this point" for the view's center |
| River or boundary | name, which places it passes or separates, in order | an ordered list |
| Coordinate line | its value, the countries it crosses in order | an ordered list |
| Measurement | both ends, distance, bearing, state of completion | card, with ends set from Find |
| Several places | count, members, which is current | object list, each with Remove |
| Inquiry result | the question, the count, the items, what was not covered | result list |
| The view | center, span, main places in view | "What is in view" text |

A local experiment worked out several of these from the installed packs with no new data. Nobody has
reviewed the results. The next section says what a card may claim about them.

**Core and native split** [Project]

- Core: identities, selection, active tool, view, relationships, card and description text, and what
  Escape cancels.
- Native: focus, key decoding, menus, text entry, scrolling, system settings (contrast, motion,
  double-click time), speech and the accessibility interface.

## 5. Four kinds of geographic statement

This section is conceptual. It adds no data, query or format.

Distances, directions, neighbors and nearby places are another way through the atlas, and they need no
picture. They also differ in how far a reader can trust them. Four kinds should stay distinguishable in
a card, a list or a spoken description:

| Kind | Example | Who answers for it | What the reader is told |
| --- | --- | --- | --- |
| Source fact | a city's coordinates and name | the dataset | the source and its date |
| Reviewed knowledge | "part of East Africa" | an editor of this project | that it was reviewed, and from what |
| Computed observation | "441 km south-east of Nairobi" | the arithmetic, over records the atlas holds | that it was worked out, and from which records |
| Reader's own object | a pin, a line, a saved list | the reader | that it is theirs, never drawn as an atlas record |

**A computed observation says what was computed, not what it suggests.** Three examples from the
installed data:

- "Inside the outline drawn for Kenya" is an observation. "In Kenya" is a claim about the world, and near
  a disputed or coarse border the two differ. 311 of the 323 cities fall inside a country outline. The
  other 12 are coastal cities that the simplified coast leaves outside.
- "Nearest city *in this atlas*" is an observation. "Nearest city" is false wherever the atlas leaves one
  out, and it leaves out most.
- Shared outline edges give good neighbors but bad coasts. In a separate experiment, computed neighbors
  agreed with a finer source on 310 pairs and differed on seven, and 29 of the agreed pairs carry a line
  marked as disputed or otherwise not ordinary. Computing "landlocked" from the same shapes wrongly
  includes Bosnia and Herzegovina, and leaves out Kazakhstan because the Caspian looks like sea. That
  list has to be written by a person.

How this could serve each part of the program: [Project]

- **Descriptions and cards:** lead with the plain answer, then say which kind it is. A reader who hears
  the card needs that in words, because a font or color will not carry it.
- **Object browser:** the same list for every reader, holding atlas places, reader's objects and
  measurements, each named with its kind.
- **Inquiry tools:** a result is a list with its question, its catalog and what it could not cover. It can
  be read, counted and stepped through without the globe.
- **Teaching:** the difference between "the map shows" and "it is so" is itself worth showing.

Related: [entity and navigation contract](entity-navigation-contract.md),
[data licensing](../licensing-policy.md), facts on cards
([#137](https://github.com/jackwillis/poodle-earth/issues/137)) and Back
([#378](https://github.com/jackwillis/poodle-earth/issues/378)).

## 6. Platforms

| Platform | What exists | What it means for us |
| --- | --- | --- |
| Classic Mac OS 8 to 9 | No system accessibility interface known. Easy Access (Sticky Keys, Mouse Keys) and CloseView magnifier [20]. One commercial screen reader, OutSpoken [20]. Speech Manager, present only on some systems; test with `Gestalt` [21] | Use real menus and controls. Built-in text descriptions matter most here. Speech is an option to detect, never to assume |
| X11 with Xlib (December 2026) | Nothing is exposed automatically. In our test a GTK button appeared on the accessibility bus with its name and role; Poodle Earth did not appear | A screen reader gets nothing. Needs a toolkit, or a hand-made AT-SPI tree |
| FLTK | Visible focus and keyboard navigation [22]. No accessibility interface found in its 1.4 manual or issue tracker | Better keyboard use, no screen-reader gain. Weigh this in the FLTK decision |
| GTK 4 | Maps roles, states and properties to AT-SPI; custom widgets must supply their own [23] | Strong for lists and cards; the globe still needs our text |
| Mac OS X Tiger, native | Accessibility architecture since 10.2 [24]; VoiceOver since 10.4 [25] | Standard controls should help. Behavior of custom Carbon views unverified |
| Tiger's Classic environment | Unknown whether VoiceOver sees Classic windows | Test before saying anything |
| Windows | UI Automation; custom controls need providers [26]. Older versions use Active Accessibility | Native controls first |
| Browser, canvas | A canvas is one bitmap. The HTML standard asks for focusable elements inside it for each interactive part [27] | Put lists, cards and Find in HTML beside the canvas |
| AccessKit library | One tree for Windows, macOS and AT-SPI, with a C interface; written in Rust [28] | Possible for modern builds only. A dependency decision for Jack |

Software without a platform accessibility interface is close to what W3C calls closed functionality. There,
the advice is to provide the information another way, "such as functions built into the software that
behave like assistive technology" [1].

Period conventions are worth following on the platform they come from. A missing accessibility interface
on an old system limits what we can offer there. It is not a reason to leave the same task out elsewhere.

## 7. Checking

General rules for choosing tests are in [testing and code analysis](../testing-and-analysis.md). What a
check of this kind can show depends on which of these it is:

| Kind | Examples | Where it belongs |
| --- | --- | --- |
| Deterministic behavior | what a key does; what Escape cancels; that Find's text is not read as shortcuts | CTest. `x11_keys` ([#480](https://github.com/jackwillis/poodle-earth/pull/480)) and `x11_find_typing` are examples |
| Behavior that needs a real server, window manager or layout | which window has the keyboard; `?` on a German layout | a script run by hand after a change to keys or focus: `tests/x11_live_keys.py` (#480). The [testing catalog](../testing-and-analysis.md) says what it needs |
| Picture measurements | contrast of label pixels; color-vision simulation; what is covered at 640x480 | by hand when a look, a font or a window size changes. The numbers inform a choice; no limit has been agreed |
| Judgement | is the tool obvious; is the wording clear | design review, written down as opinion |
| Native facilities | Classic menus and focus; VoiceOver; the X accessibility bus | on that platform only. A pass on Linux says nothing about Classic |
| Readers | can someone do the task, and would they want to | people, including people with disabilities. Nothing above replaces this |

Two checks would be worth adding when shared state allows it. Neither needs a window, and both serve every
front end:

- a table of what Escape cancels from each combination of open list, tool and selection;
- one journey done by pointer, by keyboard and through Find, ending in the same shared state.

**No new required CI check is proposed.** `x11_keys` takes under a second in the existing test run.
Window-manager, layout and picture checks would add packages, minutes and fragile limits, and would mostly
repeat what the in-process tests already protect.

Each check needs a control that must pass and a fault it must catch. A first version of the live key
script had three checks that could not fail, because it looked for Find under the wrong window name; a
control that Find is seen when open is what exposed it.

## 8. Limits of this reference

- Apple's current guideline text was read through its data file. The 1992 edition was read as scanned text;
  quoted wording may differ slightly from print.
- The accessible-map paper [17] was read as an abstract only.
- Nothing here was tried with a screen reader, on a Mac, or by a reader with a disability.

## Sources

1. W3C, WCAG2ICT, Group Note, 11 December 2025. https://www.w3.org/TR/wcag2ict-22/ (covers levels A and AA)
2. Use of Color. https://www.w3.org/WAI/WCAG22/Understanding/use-of-color.html
3. Apple, *Macintosh Human Interface Guidelines*, 1992: Design for Black and White First, p. 263; Escape key, about p. 277. https://www.vintageapple.org/macprogramming/pdf/Macintosh_Human_Interface_Guidelines_1992.pdf
4. The same book, 1996 HTML edition, "Modelessness" (page 27 of the set). Developer CD archive on discmaster.textfiles.com, `higuidelines-27.html`
5. The same edition, "Forgiveness", `higuidelines-24.html`
6. ARIA Authoring Practices, keyboard interface. https://www.w3.org/WAI/ARIA/apg/practices/keyboard-interface/
7. GNOME HIG, keyboard. https://developer.gnome.org/hig/guidelines/keyboard.html
8. Apple 1996 edition, "People With a Physical Disability", `higuidelines-41.html`
9. Character Key Shortcuts. https://www.w3.org/WAI/WCAG22/Understanding/character-key-shortcuts.html
10. Dragging Movements. https://www.w3.org/WAI/WCAG22/Understanding/dragging-movements.html
11. Target Size (Minimum). https://www.w3.org/WAI/WCAG22/Understanding/target-size-minimum.html
12. Apple HIG, Accessibility. https://developer.apple.com/design/human-interface-guidelines/accessibility
13. Contrast (Minimum). https://www.w3.org/WAI/WCAG22/Understanding/contrast-minimum.html
14. Non-text Contrast. https://www.w3.org/WAI/WCAG22/Understanding/non-text-contrast.html
15. Jenny and Kelso, 2007, *Cartographic Perspectives* 58. https://cartographicperspectives.org/index.php/journal/article/view/cp58-jenny-kelso
16. Animation from Interactions. https://www.w3.org/WAI/WCAG22/Understanding/animation-from-interactions.html
17. Map Equivalent-Purpose Framework, arXiv:2512.05310. https://arxiv.org/abs/2512.05310
18. AltGeoViz, arXiv:2406.13853. https://arxiv.org/abs/2406.13853
19. Zong et al., 2022, *Computer Graphics Forum*. https://vis.csail.mit.edu/pubs/rich-screen-reader-vis-experiences/
20. TidBITS, 26 February 2001. https://tidbits.com/2001/02/26/accessibility-on-the-mac-access-solutions/
21. Inside Macintosh: Sound, Speech Manager. https://dev.os9.ca/techpubs/mac/Sound/Sound-187.html
22. FLTK 1.4, `Fl` class. https://www.fltk.org/doc-1.4/classFl.html
23. GTK 4 accessibility. https://docs.gtk.org/gtk4/section-accessibility.html
24. Apple, Accessibility Programming Guide for OS X. https://developer.apple.com/library/archive/documentation/Accessibility/Conceptual/AccessibilityMacOSX/
25. VoiceOver, Wikipedia (secondary source). https://en.wikipedia.org/wiki/VoiceOver
26. UI Automation providers. https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-providersoverview
27. HTML standard, canvas. https://html.spec.whatwg.org/multipage/canvas.html
28. AccessKit. https://github.com/AccessKit/accesskit

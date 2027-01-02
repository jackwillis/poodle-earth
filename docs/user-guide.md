# Poodle Earth user guide

Poodle Earth is an offline globe for PowerPC Classic Macs, Linux and NetBSD. This guide
describes v0.1.6. Published versions are on the [releases page](https://github.com/jackwillis/poodle-earth/releases). The sections up to
[Memory and troubleshooting](#memory-and-troubleshooting) describe the Classic Mac edition;
[Linux and NetBSD](#linux-and-netbsd) lists what differs there.

## Install from StuffIt

1. Download the `.sit` archive from the release page. Matching source and checksums are available on the same page.
2. Transfer the archive intact to the Mac and expand it with **StuffIt Expander**.
   The package contains the Poodle Earth application, ReadMe, two License files
   (the GPL split for SimpleText) and DataCredit. Keep these together in a folder
   on a writable Macintosh disk.
3. Double-click **Poodle Earth** in Finder. No installer or network is needed.

Expand on the Mac and copy in Finder so the application's **resource fork** and
Finder information survive. Extracting only the data fork through an ordinary
ISO reader, Unix copy or file-sharing path that discards Mac metadata can leave
an application that Finder will not launch. Transfer the archive rather than an
unwrapped application when that path is uncertain.

## Install from an ISO or CD

Download the hybrid ISO from the [releases page](https://github.com/jackwillis/poodle-earth/releases).
The [CD guide](os9-cd-image.md) describes the format and test evidence.

1. In a compatible **PowerPC** Mac emulator, attach the image to the virtual
   **CD-ROM drive**. Start your existing Mac OS guest; this disc contains the app
   and notices, not a bootable system or an OS installer.
2. Open the Poodle Earth CD volume in the guest's Finder.
3. Make a folder on the guest's writable hard disk. Drag **Poodle Earth**, ReadMe,
   both License files and DataCredit into it in Finder, then launch the copy.
   Finder uses the HFS view and preserves both forks; StuffIt is unnecessary.

Copying to disk is the recommended installation path. On CD the memory settings
in Get Info are read-only; they become editable on the hard-disk copy after quit.

## Turn, zoom and select

| Action | Control |
| --- | --- |
| Turn the globe | Drag, or use arrow keys |
| Center and zoom in | Double-click a point |
| Zoom | `+` or `=`, `-`, or Page Up / Page Down |
| Reset the view | `R` |
| Align north up | `N` |
| Switch north-up / trackball dragging | `T` |
| Switch Map / Relief | Sidebar, View menu, or plain `S` |
| Toggle graticule / borders | `G` / `B` |
| Find a country or city | Edit > Find or Command-F |
| Toggle country names | View > Country Names |
| Toggle city names | View > City Names |
| Toggle night side | `D` |
| Measure | `M`, then click two points on the globe |
| Copy the selected information | Edit > Copy or Command-C |
| Preferences | Edit > Preferences or Command-comma |
| Quit | File > Quit or Command-Q |

Click a country or nearby city to show its information card. A selected country
has an orange outline and dither fill. A click on the sea clears selection.
While moving, the app draws simpler lines; after stopping, terrain fills in
progressively and country and city names appear. Country names follow the globe
while you drag it, and city names return after you let go. Allow refinement to finish before judging the
final image.

![Laos outlined on the Relief globe, with its country information in the sidebar](../site/images/os9-country-selected.png)

Map colors land by biome class over a blue sea. Relief uses elevation tinting.
Night shading uses the Mac's clock and time-zone settings; check those if the
terminator seems misplaced. Measurement shows a great-circle distance and
bearing, rather than a road route. Edit > Preferences selects metric or imperial
units. Preferences are held for the session and are not saved to disk. The UI
is English-only; place names are ASCII.

### Find a place

Find lists every country and city in the atlas in alphabetical order. Type part of
a name to narrow the list, then press Return or double-click a row. The globe turns
to center the place at the current zoom, and its information card opens.

- The arrow keys and Page Up / Page Down move through the list. Tab changes between
  all places, countries and cities. Escape closes Find.
- A city row shows coordinates, which tell places with similar names apart.
- Find knows one name for each place, the one its list shows: "United States" works
  and "USA" does not. The map writes some countries shorter, such as DR Congo; type
  "Congo" to find it. Type names without accents.
- The atlas holds 177 countries and territories and 384 cities. Most cities of
  under one million people are missing, apart from 61 national capitals. Amsterdam and San Francisco are not there.
- A whole globe marks only the largest cities; zoom in to see and click smaller ones. A city you
  choose is marked at any zoom.
- A chosen country is outlined. A chosen city has a small orange pointer beside its
  dot. Click the sea to clear either one.
- On the Classic Mac, Find closes when you choose a place, so the place is in view.
  Open it again to see the same search. On Linux and NetBSD it stays open.

## Scale, compass and controls help

The released application has a distance scale calibrated at the map center and a compass rose
that follows the view's north. The scale follows the units preference and stays
visible during movement. It is a local scale on a globe, not a constant distance
for every point in the picture.

Press `H` or `?`, or choose Apple menu > Controls, to show the current shortcut
list in the information pane. Escape hides it. The list includes Command-key
alternatives: for example `G` and Command-G both toggle the graticule. `S` and
`H` are plain keys only; window closing, quitting, Preferences and copying use
Command-W, Command-Q, Command-comma and Command-C. Plain Q and Escape do not
quit on Classic. Command-= also zooms in.

![Controls list in the information pane beside a globe with night shading](images/os9/controls-night-side.png)

The screenshots show a November 17, 2026 development build on Mac OS 9.2.2,
before country labels shipped. [Screenshot details](images/os9/README.md).

## Memory and troubleshooting

- **Small window or refused enlargement:** quit the app, select its hard-disk
  copy in Finder, and open File > Get Info > Memory. The default preferred size
  is 24 MB and minimum is 12 MB. Raise Preferred if enough RAM is available.
  Window size is bounded by available application memory. A refused enlargement is
  explained once per session.
- **Application will not open:** confirm the guest is PowerPC, copy again using
  Finder or re-expand the `.sit` on the Mac, and check free memory. The original
  v0.1.0 has an AppearanceLib dependency that fails on Mac OS 8.1;
  newer releases use QuickDraw cursors. See [Mac OS compatibility notes](https://github.com/jackwillis/poodle-earth/issues/174)
  if you're using an older system.
- **Wheel does nothing:** Classic has no native scroll-wheel input here; use
  Page Up / Page Down or `+` / `-`. A wheel driver may map to those keys.
- **Unfinished globe edge in v0.1.0:** turn or zoom to repaint.
- **Missing island, country or city:** this compact atlas uses 1:110 million-scale
  outlines, one-degree terrain and 384 cities. Being large or famous does not mean a
  city is included. It is not a street atlas.

## Linux and NetBSD

Install the Linux archive by following its `INSTALL.txt`, or the NetBSD 11.1 package for
your architecture with `pkg_add`. Then run `poodle-earth` in an X11 session.

The X11 edition shares the core but has its own toolbar window. Choose Map or
Relief in the sidebar, or press `S` to switch. It accepts mouse-wheel zoom, and
F2 restores the hidden toolbar. `F` or `/` opens Find, and `H` or `?` shows the
controls list. A key pressed with Ctrl, Alt or Super never does what it does alone, in
Find either. Escape backs out of one thing at a time: it closes Find when Find has
the keyboard, hides the controls list, or stops measuring. It never quits and never
clears the selection. To quit, press Ctrl-Q, use the toolbar's Quit button or close the
globe window. Through v0.1.6, plain Q and Escape quit. Do not use
Classic's Command-key instructions as an X11 shortcut reference. See
[Contributing](../CONTRIBUTING.md) for builds and test evidence.

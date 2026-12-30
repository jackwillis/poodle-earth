# Website maintenance

From the repository root, run `python3 -m http.server 8000 --bind 127.0.0.1 --directory site`
and open <http://127.0.0.1:8000/>. To exercise a project subpath, serve the
repository root with `python3 -m http.server 8000 --bind 127.0.0.1` and open
<http://127.0.0.1:8000/site/>. The stylesheet, optional script and screenshot URLs are relative to the page. The site has no
build step or app-build dependency.

The homepage uses three unmodified captures from the published v0.1.6 Classic
PowerPC application running in Systemless 0.146.0: Tokyo selected, Find and Relief.
They show released application behaviour; Systemless supplies its own Toolbox,
fonts and window chrome. Captions name the runtime. Capture settings, build
identity and image hashes are in [Systemless capture provenance](images/systemless-v016/README.md).

One older **bare Mac OS 9.2.2 capture** remains beside the project account to show
the native Macintosh appearance. It was captured on a Power Mac G4 on 2026-11-17
with Command-Shift-3, then converted losslessly from PICT to PNG. The full-screen
masters, crop boxes and provenance are in [images/os9/README.md](images/os9/README.md).
Its caption identifies the November development build, before country labels and Find.
Keep these environments distinct; Systemless is not native Mac OS.

The page makes no font requests. Reading text uses a local stack led by Charter
and Charis (including the older Charis SIL family name); headings and practical
information use a stack led by DejaVu Sans and Bitstream Vera Sans. Both include
alternatives for other systems and end with generic serif/sans-serif fallbacks.
Keep the layout flexible: installed fonts and line breaks vary between computers.

The Leckerli One wordmark is an inline SVG of outlined glyphs with an accessible
title. It contains no font data and needs no installed font. The outlines were
rendered from Leckerli One Regular by Gesine Todt, Google Fonts blob
`2295d297a1f67a18872ec7e9810379d764c2df60`; see the
[font source and notices](https://github.com/google/fonts/tree/main/ofl/leckerlione).
The source font is not bundled. Preserve the SVG title and viewBox when editing.

The homepage uses a restrained editorial layout: ordinary links, descriptive
headings, real application images, practical downloads and a short project account.
Keep captions and coverage limitations accurate; proposed features belong in
the tracker, not the published capability descriptions.

The existing Pages source is **GitHub Actions**. Changes under `site/` merged
to `main` trigger **Publish website** automatically. A manual run from `main`
is also available when authorized. The workflow uploads `site/`, including the
coverage output assembled by its packaging job; keep that workflow intact.

Confirm the account site's custom-domain configuration, the repository
name and the actual URL in Pages settings. As part of
[#124](https://github.com/jackwillis/poodle-earth/issues/124), sweep the GitHub links
in `site/index.html` and test the final asset URLs. Add the public website link
to the root README once the live URL works.
See [GitHub Pages publishing sources](https://docs.github.com/en/pages/getting-started-with-github-pages/configuring-a-publishing-source-for-your-github-pages-site).

Use the [release checklist](release-checklist.md) and its proposed website
steps in [PR #154](https://github.com/jackwillis/poodle-earth/pull/154). For each
new release, update the platform download links, version and release notes link,
corresponding source archive, tagged ReadMe/license/credits links, and tested
compatibility and shipped features together. Use the asset URLs from the
actual release. Check the live download and source archive as a visitor.

To change a screenshot, retain the original capture and record its runtime, build and any crop in the relevant provenance document. For native Mac OS images use `docs/images/os9/`. Then
give each figure an intrinsic width and height, descriptive alt text and a caption naming the OS.
Use additional figures only if they show distinct features. Later native Mac OS and X11 captures can replace these views without changing the layout. Keep the selected-city, Find and Relief subjects, capture settled frames, and name the actual environment in each caption. Run an authorized local capture session separately; this website change requires no hardware access.


The layout uses a shared spacing rhythm: 20px reading text on 30px leading and
15px steps at the default root size; below 620px it uses 18/27 with 13.5px steps.
The broad page is capped at 76rem; longer prose has a 32em reading measure.
Italic captions follow the natural image edge without reserved empty figure space.
Allow line wrapping and image dimensions to take precedence over strict grid alignment.

Atlas figures are ordinary links to the original PNGs. `site/lightbox.js` adds a
native modal dialog only when supported. It uses the image alt text and caption,
moves focus to a Close button, supports Escape and restores focus to the image
link. Modified clicks retain ordinary link behaviour. Without JavaScript or
`showModal`, the original image opens normally. Do not replace the links with
script-only controls. Keep visible focus, the labelled dialog and its Close button;
keep animations absent and honour reduced-motion and forced-colour preferences.

Before publication, check keyboard opening/closing and focus return, normal image
links without JavaScript, narrow-page reflow, image aspect ratios and unchanged
release links. Browser accessibility-tree checks are useful evidence but do not
replace assistive-technology and cross-browser testing.

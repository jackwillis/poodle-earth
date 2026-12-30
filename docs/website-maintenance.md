# Website maintenance

From the repository root, run `python3 -m http.server 8000 --bind 127.0.0.1 --directory site`
and open <http://127.0.0.1:8000/>. To exercise a project subpath, serve the
repository root with `python3 -m http.server 8000 --bind 127.0.0.1` and open
<http://127.0.0.1:8000/site/>. The stylesheet and screenshot URLs are relative to the page. The site has no
build step or app-build dependency.

The images in `site/images/` are cropped copies of **bare Mac OS 9.2.2 captures** from the
Power Mac G4 (2026-11-17, Command-Shift-3, 1280×960), converted from PICT to PNG without
scaling. They are PNG, not JPEG: the app draws flat 16-bit colour, and lossless PNG is smaller than
JPEG at quality 85-90 and keeps the text crisp. The full-screen masters, crop boxes and
provenance are in [images/os9/README.md](images/os9/README.md). Captions identify Mac OS 9.2.2 and the November 2026 development build,
which predates country labels and Find. Full build details live in that README. Do not mix in Tiger Classic
captures or headless renders without saying so.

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

To change a screenshot, keep the master in `docs/images/os9/`, record the crop in its README, and
give each figure an intrinsic width and height, descriptive alt text and a caption naming the OS.
Use additional figures only if they show distinct features. Current-release
Classic and Unix captures, including Find, should replace or supplement the
older views when available; keep each capture’s actual environment labelled.

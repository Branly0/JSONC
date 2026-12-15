# Document sources

The Word documents and the slides in `docs/` are generated from the files in this folder.
To change a document, edit its Markdown source here and rebuild, so that the source and
the Word file stay the same. (Small last-minute changes, such as filling in the report's
title page, can be made directly in Word.)

| Source | Becomes |
|---|---|
| `GUIDE.md` + `JSM.md` | `docs/JSONC_Guide.docx` (JSM.md is its Appendix A) |
| `QUIZ.md` | `docs/JSONC_Quiz.docx` |
| `REPORT.md` | `docs/JSONC_Report.docx` (the title page is written in `build_docs.js`) |
| `build_slides.js` | `docs/JSONC_Defence_Slides.pptx` (the slide text and notes are in the script) |
| `make_figs.py` | `docs/figures/*.svg`, the figures and the logo (then converted to PNG) |

## Rebuilding

Needs Node.js (any recent version) and, for the figures, Python 3 and LibreOffice.

```sh
cd docs/source
npm install                      # once: installs docx and pptxgenjs into node_modules/
node build_docs.js               # all three Word files (or: node build_docs.js report)
node build_slides.js             # the slides
python3 make_figs.py             # the figures as SVG
(cd ../figures && soffice --headless --convert-to png *.svg)
```

`make_figs.py` also draws the logo: `jsonc_logo.svg` (mark and name, for white pages) and
`jsonc_logo_mark.svg` (the mark on the slides' dark blue). LibreOffice draws a light
1-pixel edge around a converted PNG, which shows on the dark slide, so after converting,
trim it from the mark (needs Pillow: `pip install Pillow`):

```sh
cd ../figures && python3 -c "from PIL import Image; im = Image.open('jsonc_logo_mark.png'); w, h = im.size; im.crop((2, 2, w - 2, h - 2)).save('jsonc_logo_mark.png')"
```

The slide colours come from the deck's theme. After rebuilding the slides, set the theme
colours (Design > Variants > Colors in PowerPoint) to: dark 1B263B, front end 2E7D6B,
middle end 5B4B8A, back end C0582B, highlight E0A526, grey 5C6773; or change the slides in
PowerPoint directly instead of rebuilding them.

## Markdown that the converter understands

Headings (`#` to `####`), paragraphs, `**bold**`, `*italic*`, `` `code` ``, links, bullet
and numbered lists (one level), tables, fenced code blocks, `<details>` answer boxes,
images with a width in centimetres (`![caption](../figures/x.png){width=15}`),
`<!-- pagebreak -->`, and `[[placeholders]]`, which are highlighted in yellow.

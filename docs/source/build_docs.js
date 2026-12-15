#!/usr/bin/env node
/*
 * Builds the Word documents in docs/ from the Markdown sources in this folder:
 *   GUIDE.md + JSM.md (as Appendix A)  -> docs/JSONC_Guide.docx
 *   QUIZ.md                            -> docs/JSONC_Quiz.docx
 *   REPORT.md (+ a title page)         -> docs/JSONC_Report.docx
 *
 * Usage (from the repository root):
 *   cd docs/source && npm install && node build_docs.js
 *
 * It understands the small part of Markdown these files use: headings, paragraphs,
 * **bold**, *italic*, `code`, [links](url), lists, tables, fenced code, images with
 * {width=CM}, <details> answer boxes, <!-- pagebreak --> and [[placeholders]], which
 * are highlighted so they are easy to find and fill in.
 */
"use strict";
const fs = require("fs");
const path = require("path");
const {
  Document, Packer, Paragraph, TextRun, ExternalHyperlink, Table, TableRow, TableCell,
  WidthType, ShadingType, BorderStyle, AlignmentType, LevelFormat, ImageRun, PageBreak, HeightRule,
  Footer, Header, PageNumber, VerticalAlign, TableLayoutType,
} = require("docx");

const HERE = __dirname;
const OUT = path.join(HERE, "..");

// ---------------------------------------------------------------- look
const FONT = "Calibri", MONO = "Courier New";
const INK = "1B263B", MUTED = "5C6773", ACCENT = "2E7D6B", LINK = "1F5F8B";
const RULE = "C9D1D9", HEAD_FILL = "E6ECF0", CODE_FILL = "F4F6F8", ANSWER_FILL = "EEF6F3";
const A4 = { width: 11906, height: 16838 };

// ---------------------------------------------------------------- block parser
function parseBlocks(md, baseDir) {
  const lines = md.replace(/\r/g, "").split("\n");
  let i = 0;
  function parse(stopAt) {
    const blocks = [];
    while (i < lines.length) {
      const line = lines[i];
      if (stopAt && stopAt.test(line)) return blocks;
      if (/^\s*$/.test(line)) { i++; continue; }
      if (/^<!--\s*pagebreak\s*-->/.test(line)) { blocks.push({ type: "pagebreak" }); i++; continue; }
      if (/^<!--/.test(line)) { while (i < lines.length && !/-->/.test(lines[i])) i++; i++; continue; }
      if (/^---+\s*$/.test(line)) { i++; continue; }
      let m;
      if ((m = /^(#{1,4})\s+(.*)$/.exec(line))) { blocks.push({ type: "h", level: m[1].length, text: m[2] }); i++; continue; }
      if ((m = /^```(\w*)/.exec(line))) {
        const code = []; i++;
        while (i < lines.length && !/^```/.test(lines[i])) code.push(lines[i++]);
        i++; blocks.push({ type: "code", lines: code }); continue;
      }
      if (/^<details>/.test(line)) {
        const sm = /<summary>(.*?)<\/summary>/.exec(line);
        i++;
        const inner = parse(/^<\/details>/);
        i++;
        blocks.push({ type: "details", summary: sm ? sm[1] : "Answer", blocks: inner });
        continue;
      }
      if ((m = /^!\[(.*)\]\((.*?)\)(\{width=([\d.]+)\})?\s*$/.exec(line))) {
        blocks.push({ type: "img", alt: m[1], src: path.resolve(baseDir, m[2]), width: m[4] ? parseFloat(m[4]) : 15 });
        i++; continue;
      }
      if (/^\|/.test(line)) {
        const rows = [];
        while (i < lines.length && /^\|/.test(lines[i])) rows.push(lines[i++]);
        const split = (r) => r.replace(/\\\|/g, "\u0000").replace(/^\||\|\s*$/g, "").split("|")
          .map((c) => c.replace(/\u0000/g, "|").trim());
        const header = split(rows[0]);
        const body = rows.slice(2).map(split);
        blocks.push({ type: "table", header, rows: body });
        continue;
      }
      if ((m = /^(\s*)([-*]|\d{1,3}\.)\s+(.*)$/.exec(line))) {
        const ordered = /\d/.test(m[2]);
        const items = [];
        while (i < lines.length) {
          const l = lines[i];
          const im = /^(\s*)([-*]|\d{1,3}\.)\s+(.*)$/.exec(l);
          if (im && im[1].length === 0) { items.push(im[3]); i++; continue; }
          if (/^\s+\S/.test(l) && items.length) { items[items.length - 1] += " " + l.trim(); i++; continue; }
          break;
        }
        blocks.push({ type: "list", ordered, items });
        continue;
      }
      // paragraph: until blank line or another block start
      const para = [line.trim()]; i++;
      while (i < lines.length && !/^\s*$/.test(lines[i]) && !/^(#{1,4}\s|```|\||<details>|<\/details>|!\[|\s*([-*]|\d{1,3}\.)\s)/.test(lines[i])) {
        para.push(lines[i].trim()); i++;
      }
      blocks.push({ type: "p", text: para.join(" ") });
    }
    return blocks;
  }
  return parse(null);
}

// ---------------------------------------------------------------- inline parser
function inline(text, base = {}) {
  // base: {size, bold, italic, color, font}
  const runs = [];
  let buf = "";
  const flush = (st) => { if (buf) { runs.push(run(buf, st)); buf = ""; } };
  const run = (t, st) => new TextRun({
    text: t, bold: st.bold, italics: st.italic, size: st.size, color: st.color,
    font: st.font, highlight: st.highlight,
  });
  function walk(s, st) {
    let k = 0;
    while (k < s.length) {
      const c = s[k];
      if (c === "`") {
        const e = s.indexOf("`", k + 1);
        if (e > k) {
          flush(st);
          runs.push(run(s.slice(k + 1, e), { ...st, font: MONO, size: st.size ? st.size - 2 : 19, color: st.color || "3A2E5C" }));
          k = e + 1; continue;
        }
      }
      if (s.startsWith("[[", k)) {
        const e = s.indexOf("]]", k + 2);
        if (e > k) { flush(st); walk(s.slice(k + 2, e), { ...st, highlight: "yellow" }); flush({ ...st, highlight: "yellow" }); k = e + 2; continue; }
      }
      if (c === "[") {
        const m = /^\[([^\]]+)\]\(([^)\s]+)\)/.exec(s.slice(k));
        if (m) {
          flush(st);
          if (/^https?:/.test(m[2])) {
            const inner = inline(m[1], { ...st, color: LINK });
            runs.push(new ExternalHyperlink({ link: m[2], children: inner.map((r) => r) }));
          } else {
            walk(m[1], st); flush(st);
          }
          k += m[0].length; continue;
        }
      }
      if (s.startsWith("**", k)) {
        const e = s.indexOf("**", k + 2);
        if (e > k) { flush(st); walk(s.slice(k + 2, e), { ...st, bold: true }); flush({ ...st, bold: true }); k = e + 2; continue; }
      }
      if (c === "*" && s[k + 1] && s[k + 1] !== " " && s[k + 1] !== "*") {
        const e = s.indexOf("*", k + 1);
        if (e > k && s[e - 1] !== " ") { flush(st); walk(s.slice(k + 1, e), { ...st, italic: true }); flush({ ...st, italic: true }); k = e + 1; continue; }
      }
      buf += c; k++;
    }
    flush(st);
  }
  walk(text, base);
  // ExternalHyperlink children were built by a nested call; flatten nothing else.
  return runs;
}

// ---------------------------------------------------------------- renderer
function pngSize(file) {
  const b = fs.readFileSync(file);
  return { w: b.readUInt32BE(16), h: b.readUInt32BE(20), data: b };
}

// The JSONC logo, width in cm, for the first page of each document.
function logoPara(cm, after = 240) {
  const { w, h, data } = pngSize(path.join(OUT, "figures", "jsonc_logo.png"));
  const px = (cm / 2.54) * 96;
  return new Paragraph({ spacing: { after }, children: [new ImageRun({ type: "png", data,
    transformation: { width: Math.round(px), height: Math.round((px * h) / w) },
    altText: { title: "JSONC logo", description: "JSONC logo: curly braces around three chevrons", name: "jsonc_logo.png" } })] });
}

class Renderer {
  constructor(opts) {
    this.width = opts.textWidth;      // DXA available for text
    this.listInstance = 0;
    this.bodySize = opts.bodySize || 22;
    this.keepWithCode = opts.keepWithCode !== false;
  }

  blocks(list, width = this.width) {
    const out = [];
    list.forEach((b, k) => {
      const next = list[k + 1];
      // a paragraph that introduces a box (a question, "Try it:") stays on the same page as the box
      if (b.type === "p" && next && (next.type === "details" || (next.type === "code" && this.keepWithCode))) b.keepNext = true;
      out.push(...this.block(b, width));
    });
    return out;
  }

  block(b, width) {
    switch (b.type) {
      case "h": return [this.heading(b)];
      case "p": return [this.paragraph(b.text, b.keepNext)];
      case "pagebreak": return [new Paragraph({ children: [new PageBreak()] })];
      case "code": return [this.code(b.lines, width), this.spacer()];
      case "list": return this.list(b);
      case "table": return [this.table(b, width), this.spacer()];
      case "details": return [this.details(b, width), this.spacer()];
      case "img": return this.image(b, width);
      default: return [];
    }
  }

  spacer() { return new Paragraph({ spacing: { before: 0, after: 80 }, children: [] }); }

  heading(b) {
    const style = { 1: "Title", 2: "Heading1", 3: "Heading2", 4: "Heading3" }[b.level];
    return new Paragraph({ style, children: inline(b.text) });
  }

  paragraph(text, keepNext) {
    if (/^\*(Table|Figure) \d+\./.test(text) && /\*$/.test(text)) {
      return new Paragraph({ style: "Caption", keepNext: true, children: inline(text.slice(1, -1)) });
    }
    if (/^\[\d+\] /.test(text)) {
      return new Paragraph({ style: "Reference", children: inline(text) });
    }
    return new Paragraph({ keepNext: !!keepNext, children: inline(text) });
  }

  list(b) {
    const ref = b.ordered ? "numbers" : "bullets";
    const instance = ++this.listInstance;
    return b.items.map((t, idx) => new Paragraph({
      numbering: { reference: ref, level: 0, instance },
      spacing: { after: idx === b.items.length - 1 ? 120 : 40 },
      children: inline(t),
    }));
  }

  code(lines, width) {
    const paras = lines.map((l) => new Paragraph({
      spacing: { before: 0, after: 0, line: 240 },
      children: [new TextRun({ text: l.length ? l : " ", font: MONO, size: 16, color: "1B263B" })],
    }));
    return this.box(paras, width, CODE_FILL, RULE, { top: 80, bottom: 80, left: 140, right: 100 }, lines.length <= 40);
  }

  box(children, width, fill, border, margins, cantSplit = false) {
    const bd = { style: BorderStyle.SINGLE, size: 4, color: border };
    return new Table({
      width: { size: width, type: WidthType.DXA },
      columnWidths: [width],
      layout: TableLayoutType.FIXED,
      rows: [new TableRow({
        cantSplit,
        children: [new TableCell({
          width: { size: width, type: WidthType.DXA },
          shading: { fill, type: ShadingType.CLEAR, color: "auto" },
          borders: { top: bd, bottom: bd, left: bd, right: bd },
          margins,
          children,
        })],
      })],
    });
  }

  details(b, width) {
    const inner = width - 260;
    const kids = [new Paragraph({ spacing: { after: 60 }, children: [new TextRun({ text: b.summary, bold: true, color: ACCENT, size: 18 })] })];
    for (const x of b.blocks) {
      const r = this.block(x, inner);
      kids.push(...r);
    }
    // a cell must end with a paragraph; drop a trailing spacer table issue
    if (!(kids[kids.length - 1] instanceof Paragraph)) kids.push(new Paragraph({ children: [] }));
    return this.box(kids, width, ANSWER_FILL, "B9D8CC", { top: 80, bottom: 60, left: 130, right: 130 }, true);
  }

  table(b, width) {
    const ncol = b.header.length;
    const all = [b.header, ...b.rows];
    const plain = (s) => s.replace(/\*\*|`|\*/g, "").replace(/\[([^\]]+)\]\([^)]+\)/g, "$1");
    const weights = [], minW = [];
    for (let c = 0; c < ncol; c++) {
      const lens = all.map((r) => plain(r[c] || "").length);
      const max = Math.max(...lens), avg = lens.reduce((a, x) => a + x, 0) / lens.length;
      weights.push(0.45 * Math.min(max, 90) + 0.55 * Math.min(avg * 1.4, 90) + 5);
      // never split a word: the column must hold its longest word (about 105 DXA a character at 9 pt)
      const word = Math.max(...all.map((r, ri) => Math.max(0, ...plain(r[c] || "").split(/\s+/).map((w) => w.length * (ri === 0 ? 1.12 : 1)))));
      minW.push(Math.round(word * 105 + 200));
    }
    const tot = weights.reduce((a, x) => a + x, 0);
    let cols = weights.map((w, c) => Math.max(minW[c], Math.round((w / tot) * width)));
    // give back the extra width taken by minimums, from the columns that can spare it
    for (let pass = 0; pass < 5; pass++) {
      const over = cols.reduce((a, x) => a + x, 0) - width;
      if (over <= 0) break;
      const spare = cols.map((x, c) => Math.max(0, x - minW[c]));
      const sp = spare.reduce((a, x) => a + x, 0);
      if (sp <= 0) break;
      cols = cols.map((x, c) => x - Math.round((over * spare[c]) / sp));
    }
    const scale = width / cols.reduce((a, x) => a + x, 0);
    cols = cols.map((x) => Math.floor(x * scale));
    cols[cols.length - 1] += width - cols.reduce((a, x) => a + x, 0);
    const bd = { style: BorderStyle.SINGLE, size: 4, color: RULE };
    const borders = { top: bd, bottom: bd, left: bd, right: bd };
    const mk = (cells, head) => new TableRow({
      tableHeader: head,
      cantSplit: true,
      children: cols.map((w, c) => new TableCell({
        width: { size: w, type: WidthType.DXA },
        borders,
        shading: head ? { fill: HEAD_FILL, type: ShadingType.CLEAR, color: "auto" } : undefined,
        margins: { top: 50, bottom: 50, left: 90, right: 90 },
        verticalAlign: VerticalAlign.TOP,
        children: [new Paragraph({
          spacing: { before: 0, after: 0, line: 252 },
          children: inline(cells[c] || "", { size: 18, bold: head ? true : undefined }),
        })],
      })),
    });
    return new Table({
      width: { size: width, type: WidthType.DXA },
      columnWidths: cols,
      layout: TableLayoutType.FIXED,
      rows: [mk(b.header, true), ...b.rows.map((r) => mk(r, false))],
    });
  }

  image(b, width) {
    const { w, h, data } = pngSize(b.src);
    let cm = b.width;
    const maxCm = (width / 1440) * 2.54;
    if (cm > maxCm) cm = maxCm;
    const px = (cm / 2.54) * 96;
    return [
      new Paragraph({
        alignment: AlignmentType.CENTER, keepNext: true, spacing: { before: 120, after: 60 },
        children: [new ImageRun({ type: "png", data, transformation: { width: Math.round(px), height: Math.round((px * h) / w) },
          altText: { title: b.alt, description: b.alt, name: path.basename(b.src) } })],
      }),
      new Paragraph({ style: "Caption", alignment: AlignmentType.CENTER, spacing: { after: 200 }, children: inline(b.alt) }),
    ];
  }
}

// ---------------------------------------------------------------- document shell
function styles(bodySize) {
  const h = (size, before, after, color = INK) => ({
    run: { font: FONT, size, bold: true, color },
    paragraph: { spacing: { before, after }, keepNext: true, keepLines: true },
  });
  return {
    default: {
      document: { run: { font: FONT, size: bodySize, color: "1F2933" }, paragraph: { spacing: { after: 120, line: 264 } } },
      title: { run: { font: FONT, size: 44, bold: true, color: INK }, paragraph: { spacing: { before: 0, after: 200 }, keepNext: true } },
      heading1: h(32, 360, 140),
      heading2: h(26, 240, 100),
      heading3: h(23, 200, 80, ACCENT),
    },
    paragraphStyles: [
      { id: "Caption", name: "Caption", basedOn: "Normal", next: "Normal",
        run: { font: FONT, size: 18, italics: true, color: MUTED }, paragraph: { spacing: { before: 60, after: 80 } } },
      { id: "Reference", name: "Reference", basedOn: "Normal", next: "Normal",
        run: { font: FONT, size: 19 }, paragraph: { spacing: { after: 60 }, indent: { left: 567, hanging: 567 } } },
    ],
  };
}

function numbering() {
  return {
    config: [
      { reference: "bullets", levels: [{ level: 0, format: LevelFormat.BULLET, text: "•", alignment: AlignmentType.LEFT,
        style: { paragraph: { indent: { left: 540, hanging: 270 } } } }] },
      { reference: "numbers", levels: [{ level: 0, format: LevelFormat.DECIMAL, text: "%1.", alignment: AlignmentType.LEFT,
        style: { paragraph: { indent: { left: 540, hanging: 360 } } } }] },
    ],
  };
}

function footer() {
  return new Footer({ children: [new Paragraph({ alignment: AlignmentType.CENTER,
    children: [new TextRun({ children: [PageNumber.CURRENT], size: 18, color: MUTED })] })] });
}
function header(text) {
  return new Header({ children: [new Paragraph({ alignment: AlignmentType.RIGHT,
    children: [new TextRun({ text, size: 16, color: MUTED })] })] });
}

async function write(doc, name) {
  const buf = await Packer.toBuffer(doc);
  const file = path.join(OUT, name);
  fs.writeFileSync(file, buf);
  console.log("wrote", path.relative(process.cwd(), file), Math.round(buf.length / 1024) + " KB");
}

function read(name) { return fs.readFileSync(path.join(HERE, name), "utf8"); }

// ---------------------------------------------------------------- the three documents
async function guide() {
  const margin = 1134; // 2 cm
  const width = A4.width - 2 * margin;
  const r = new Renderer({ textWidth: width, bodySize: 21 });
  let md = read("GUIDE.md");
  // JSM.md becomes Appendix A: its title becomes a level-2 heading, its sections level 3.
  let jsm = read("JSM.md").replace(/^# .*$/m, "## Appendix A. The JSM machine reference")
    .replace(/^## /gm, "### ").replace(/^### Appendix A/m, "## Appendix A");
  jsm = jsm.replace(/^### (Load values|Arithmetic and logic|Jumps|Procedures and activation records|JSON output)$/gm, "#### $1");
  const blocks = parseBlocks(md + "\n\n<!-- pagebreak -->\n\n" + jsm, HERE);
  const title = blocks.shift();
  const children = [
    logoPara(4.2),
    new Paragraph({ style: "Title", children: inline(title.text) }),
    new Paragraph({ spacing: { after: 240 }, children: [new TextRun({ text: "JSONC Compiler · CENP4111 Compiler Design · Group 10, Topic T10", color: MUTED, size: 22 })] }),
    ...r.blocks(blocks),
  ];
  const doc = new Document({
    creator: "JSONC project", title: "JSONC Compiler: the complete guide",
    styles: styles(21), numbering: numbering(),
    sections: [{ properties: { page: { size: A4, margin: { top: margin, bottom: margin, left: margin, right: margin } } },
      headers: { default: header("JSONC Compiler — the complete guide") }, footers: { default: footer() }, children }],
  });
  await write(doc, "JSONC_Guide.docx");
}

async function quiz() {
  const margin = 1134;
  const width = A4.width - 2 * margin;
  const r = new Renderer({ textWidth: width, bodySize: 21 });
  const blocks = parseBlocks(read("QUIZ.md"), HERE);
  const title = blocks.shift();
  const children = [
    logoPara(4.2),
    new Paragraph({ style: "Title", children: inline(title.text) }),
    new Paragraph({ spacing: { after: 240 }, children: [new TextRun({ text: "JSONC Compiler · CENP4111 Compiler Design · questions with answers", color: MUTED, size: 22 })] }),
    ...r.blocks(blocks),
  ];
  const doc = new Document({
    creator: "JSONC project", title: "JSONC Compiler: defence preparation quiz",
    styles: styles(21), numbering: numbering(),
    sections: [{ properties: { page: { size: A4, margin: { top: margin, bottom: margin, left: margin, right: margin } } },
      headers: { default: header("JSONC Compiler — defence preparation quiz") }, footers: { default: footer() }, children }],
  });
  await write(doc, "JSONC_Quiz.docx");
}

async function report() {
  const margin = 1418; // 2.5 cm
  const width = A4.width - 2 * margin;
  const r = new Renderer({ textWidth: width, bodySize: 22, keepWithCode: false });
  const blocks = parseBlocks(read("REPORT.md"), HERE);
  blocks.shift(); // "# JSONC Compiler": the title page replaces it
  const C = (text, opts = {}) => new Paragraph({ alignment: AlignmentType.CENTER, spacing: { after: opts.after ?? 120 },
    children: inline(text, { size: opts.size || 24, bold: opts.bold, color: opts.color || INK }) });
  const bd = { style: BorderStyle.SINGLE, size: 4, color: RULE };
  const cell = (text, w, head) => new TableCell({
    width: { size: w, type: WidthType.DXA }, borders: { top: bd, bottom: bd, left: bd, right: bd },
    shading: head ? { fill: HEAD_FILL, type: ShadingType.CLEAR, color: "auto" } : undefined,
    margins: { top: 80, bottom: 80, left: 100, right: 100 }, verticalAlign: VerticalAlign.CENTER,
    children: [new Paragraph({ alignment: head ? AlignmentType.CENTER : AlignmentType.LEFT,
      children: [new TextRun({ text, size: 22, bold: head || undefined, color: INK })] })],
  });
  // The members table is left empty on purpose: the group fills it in Word.
  const memberCols = [700, 3900, 2000, 1800];
  const memberRow = (vals, head) => new TableRow({ height: { value: 460, rule: HeightRule.ATLEAST }, cantSplit: true,
    children: vals.map((v, i) => cell(v, memberCols[i], head)) });
  const members = new Table({ alignment: AlignmentType.CENTER, width: { size: 8400, type: WidthType.DXA },
    columnWidths: memberCols, layout: TableLayoutType.FIXED,
    rows: [memberRow(["No.", "Name", "Matricule", "Participation (/10)"], true),
      ...[1, 2, 3].map((n) => memberRow([String(n), "", "", ""], false))] });
  const logo = pngSize(path.join(OUT, "figures", "jsonc_logo.png"));
  const logoPx = (6.2 / 2.54) * 96;
  const titlePage = [
    new Paragraph({ alignment: AlignmentType.CENTER, spacing: { after: 420 }, children: [new ImageRun({ type: "png", data: logo.data,
      transformation: { width: Math.round(logoPx), height: Math.round((logoPx * logo.h) / logo.w) },
      altText: { title: "JSONC logo", description: "JSONC logo: curly braces around three chevrons", name: "jsonc_logo.png" } })] }),
    C("The University of Bamenda", { size: 30, bold: true, after: 80 }),
    C("College of Technology (COLTECH)", { size: 24, after: 60 }),
    C("Department of Computer Engineering", { size: 24, after: 520 }),
    C("CENP4111 · Compiler Design", { size: 24, color: MUTED, after: 300 }),
    C("JSONC Compiler", { size: 56, bold: true, after: 160 }),
    C("A compiler for a JSON-based configuration language,", { size: 28, after: 40 }),
    C("from Flex and Bison to register-machine code", { size: 28, after: 300 }),
    C("Project report · Group 10 · Topic T10", { size: 24, color: ACCENT, bold: true, after: 560 }),
    C("Group members", { size: 22, bold: true, after: 120 }),
    members,
    C("", { after: 480 }),
    C("Academic year 2026/2027", { size: 22, after: 60 }),
    C("Repository: https://github.com/Branly0/JSONC", { size: 22, color: MUTED }),
  ];
  const doc = new Document({
    creator: "JSONC project", title: "JSONC Compiler: project report",
    styles: styles(22), numbering: numbering(),
    sections: [
      { properties: { page: { size: A4, margin: { top: margin, bottom: margin, left: margin, right: margin } } }, children: titlePage },
      { properties: { page: { size: A4, margin: { top: margin, bottom: margin, left: margin, right: margin }, pageNumbers: { start: 1 } } },
        headers: { default: header("JSONC Compiler — project report") }, footers: { default: footer() }, children: r.blocks(blocks) },
    ],
  });
  await write(doc, "JSONC_Report.docx");
}

function noBorders() {
  const n = { style: BorderStyle.NONE, size: 0, color: "FFFFFF" };
  return { top: n, bottom: n, left: n, right: n, insideHorizontal: n, insideVertical: n };
}

(async () => {
  const which = process.argv.slice(2);
  const jobs = { guide, quiz, report };
  for (const [name, fn] of Object.entries(jobs)) if (!which.length || which.includes(name)) await fn();
})().catch((e) => { console.error(e); process.exit(1); });

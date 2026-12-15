#!/usr/bin/env node
/*
 * Builds the 7-slide defence deck: docs/JSONC_Defence_Slides.pptx
 * Usage: cd docs/source && npm install && node build_slides.js [path/to/apply_theme.js]
 * Colours match the figures: green = front end, purple = middle end, orange = back end.
 * The speaker notes of each slide hold what to say and the live-demo commands.
 */
"use strict";
const path = require("path");
const pptxgen = require("pptxgenjs");

const FIG = path.join(__dirname, "..", "figures");
const OUT = path.join(__dirname, "..", "JSONC_Defence_Slides.pptx");

const THEME = {
  name: "JSONC",
  headFontFace: "Calibri",
  bodyFontFace: "Calibri",
  colors: {
    dk1: "1B263B", lt1: "FFFFFF", dk2: "26344D", lt2: "F4F6F8",
    accent1: "2E7D6B", accent2: "5B4B8A", accent3: "C0582B", accent4: "E0A526",
    accent5: "5C6773", accent6: "1F5F8B", hlink: "1F5F8B", folHlink: "5B4B8A",
  },
};
const HEX = THEME.colors;
const MONO = "Courier New";

const pres = new pptxgen();
pres.layout = "LAYOUT_WIDE"; // 13.33 x 7.5 in
pres.title = "JSONC Compiler: defence";
pres.theme = { headFontFace: THEME.headFontFace, bodyFontFace: THEME.bodyFontFace };
const C = pres.SchemeColor;

// ------------------------------------------------------------------ layouts
pres.defineSlideMaster({
  title: "DARK",
  background: { color: HEX.dk1 },
  objects: [
    { placeholder: { options: { name: "title", type: "title", x: 0.7, y: 2.25, w: 6.6, h: 1.0, fontSize: 54, bold: true,
      color: C.background1, valign: "top", align: "left", margin: 0 }, text: "" } },
    { placeholder: { options: { name: "body", type: "body", x: 0.7, y: 3.3, w: 6.4, h: 0.95, fontSize: 22,
      color: C.background2, valign: "top", align: "left", margin: 0 }, text: "" } },
  ],
});
pres.defineSlideMaster({
  title: "CONTENT",
  background: { color: HEX.lt1 },
  margin: [0.5, 0.6, 0.6, 0.6],
  objects: [
    { placeholder: { options: { name: "title", type: "title", x: 0.6, y: 0.72, w: 12.1, h: 0.85, fontSize: 34, bold: true,
      color: C.text1, valign: "middle", align: "left", margin: 0 }, text: "" } },
    { text: { text: "JSONC Compiler · CENP4111 Compiler Design · Group 10", options: { x: 0.6, y: 7.0, w: 6, h: 0.3,
      fontSize: 10, color: C.accent5, margin: 0 } } },
  ],
  slideNumber: { x: 12.2, y: 7.0, w: 0.5, h: 0.3, fontSize: 10, color: HEX.accent5, align: "right" },
});

// ------------------------------------------------------------------ helpers
function pill(slide, text, color, x = 0.6, y = 0.3) {
  const w = 0.34 + text.length * 0.125;
  slide.addShape(pres.shapes.ROUNDED_RECTANGLE, { x, y, w, h: 0.34, rectRadius: 0.17, fill: { color }, line: { color },
    objectName: "stage-pill" });
  slide.addText(text, { x, y, w, h: 0.34, fontSize: 11, bold: true, color: C.background1, align: "center", valign: "middle",
    margin: 0, isTextBox: true, charSpacing: 1, objectName: "stage-pill-text" });
}

function codePanel(slide, lines, x, y, w, opts = {}) {
  const size = opts.size || 13;
  const lineH = (size * 1.3) / 72;
  const h = opts.h || lines.length * lineH + 0.36;
  slide.addShape(pres.shapes.ROUNDED_RECTANGLE, { x, y, w, h, rectRadius: 0.08,
    fill: { color: opts.dark ? HEX.dk2 : HEX.lt2 }, line: { color: opts.dark ? "3A4A66" : "C9D1D9", width: 0.75 },
    objectName: opts.name || "code-panel" });
  const norm = lines.map((l) => (typeof l === "string" ? { text: l } : l));
  slide.addText(norm.map((l, i) => ({ text: l.text,
      options: { color: l.color || (opts.dark ? "E8EEF2" : HEX.dk1), bold: l.bold === true, breakLine: i < norm.length - 1 } })),
    { x: x + 0.18, y: y + 0.14, w: w - 0.3, h: h - 0.28, fontFace: MONO, fontSize: size, valign: "top", margin: 0,
      lineSpacingMultiple: 1.0, isTextBox: true, objectName: (opts.name || "code-panel") + "-text" });
  return h;
}

function stat(slide, big, label, x, y, w, color, opts = {}) {
  slide.addText(big, { x, y, w, h: opts.bigH || 0.8, fontSize: opts.bigSize || 40, bold: true, color, margin: 0,
    valign: "bottom", isTextBox: true, objectName: "stat-value" });
  slide.addText(label, { x, y: y + (opts.bigH || 0.8) + 0.04, w, h: opts.labelH || 0.6, fontSize: opts.labelSize || 14,
    color: opts.labelColor || C.text1, margin: 0, valign: "top", isTextBox: true, objectName: "stat-label" });
}

// ------------------------------------------------------------------ 1. title
pres.addSection({ title: "Opening" });
{
  const s = pres.addSlide({ masterName: "DARK", sectionTitle: "Opening" });
  s.addImage({ path: path.join(FIG, "jsonc_logo_mark.png"), x: 0.7, y: 0.55, w: 0.8, h: 0.8,
    altText: "JSONC logo: curly braces around three chevrons", objectName: "logo" });
  s.addText([
    { text: "The University of Bamenda", options: { fontSize: 15, bold: true, color: C.background1, breakLine: true } },
    { text: "College of Technology · Department of Computer Engineering", options: { fontSize: 12, color: "C9D1D9" } },
  ], { x: 1.7, y: 0.55, w: 5.3, h: 0.8, margin: 0, valign: "middle", isTextBox: true, objectName: "school" });
  s.addText("CENP4111 Compiler Design · Group 10 · Topic T10", { x: 0.7, y: 1.75, w: 6.3, h: 0.4, fontSize: 16, bold: true,
    color: C.accent4, margin: 0, isTextBox: true, objectName: "course-line" });
  s.addText("JSONC Compiler", { placeholder: "title" });
  s.addText("From a JSON-based configuration language to register-machine code", { placeholder: "body" });
  s.addText("JSON can only hold constants. JSONC adds expressions, references and run-time parameters, and jsonc compiles them through every classic stage into code for a register machine.",
    { x: 0.7, y: 4.45, w: 6.0, h: 1.3, fontSize: 16, color: "C9D1D9", margin: 0, valign: "top", isTextBox: true,
    objectName: "problem" });
  s.addText("Academic year 2026/2027 · github.com/Branly0/JSONC", { x: 0.7, y: 6.45, w: 6.3, h: 0.4, fontSize: 14,
    color: C.accent4, margin: 0, isTextBox: true, objectName: "year-repo" });
  codePanel(s, [
    { text: "{", color: "E8EEF2" },
    { text: '  "port": num($port) + 1,', color: "E8EEF2" },
    { text: '  "url": "http://" + $host + ":" + str(@port),', color: "E8EEF2" },
    { text: '  "big": @port > 1000 && $env == "prod"', color: "E8EEF2" },
    { text: "}", color: "E8EEF2" },
    { text: " ", color: "E8EEF2" },
    { text: "$ jsonc --run running_example.jsonc \\", color: HEX.accent4 },
    { text: "    -D port=8080 -D host=example.org -D env=prod", color: HEX.accent4 },
    { text: "{", color: "9FD8C4" },
    { text: '  "port": 8081,', color: "9FD8C4" },
    { text: '  "url": "http://example.org:8081",', color: "9FD8C4" },
    { text: '  "big": true', color: "9FD8C4" },
    { text: "}", color: "9FD8C4" },
  ], 7.25, 1.3, 5.5, { dark: true, size: 12, name: "running-example" });
  s.addNotes(
`About 1 minute.
"Our topic is a compiler for a JSON-like configuration language. Plain JSON can only hold constants: a port that also appears in a URL must be written twice. JSONC adds four things: comments, expressions, references to other keys with @, and run-time parameters with $.
The compiler, jsonc, checks the file, translates it through every classic stage into assembly for a small register machine we designed, JSM, and a virtual machine in the same program runs it and prints plain JSON.
On the right: port is a parameter plus one, url joins strings, and big uses && on a reference. Given port 8080, host and env, the program prints the JSON at the bottom."
Demo (optional, here or at the end):
  build/jsonc --run tests/valid/running_example.jsonc -D port=8080 -D host=example.org -D env=prod`);
}

// ------------------------------------------------------------------ 2. language and decisions
pres.addSection({ title: "Design" });
{
  const s = pres.addSlide({ masterName: "CONTENT", sectionTitle: "Design" });
  pill(s, "DESIGN", HEX.dk1);
  s.addText("The language and the four decisions", { placeholder: "title" });
  const M = (t) => ({ text: t, options: { fontFace: MONO, fontSize: 14 } });
  const T = (t) => ({ text: t, options: { fontSize: 15 } });
  const items = [
    ["Comments", [M("// line"), T(" and "), M("/* block */")]],
    ["Expressions", [M("+ - * / % < == && || ?:"), T(" on 8 precedence levels")]],
    ["References", [M("@server.ports[1]"), T(": the value of another key")]],
    ["Parameters", [M("$env"), T(", given at run time; "), M("num()"), T(" and "), M("str()"), T(" convert")]],
  ];
  s.addText("JSONC = JSON +", { x: 0.6, y: 1.85, w: 5.4, h: 0.45, fontSize: 20, bold: true, color: C.text1, margin: 0,
    isTextBox: true, objectName: "lang-head" });
  items.forEach(([h, d], i) => {
    const y = 2.45 + i * 0.95;
    s.addShape(pres.shapes.OVAL, { x: 0.6, y: y + 0.06, w: 0.5, h: 0.5, fill: { color: C.accent1 }, line: { color: C.accent1 },
      objectName: "lang-badge" });
    s.addText(String(i + 1), { x: 0.6, y: y + 0.06, w: 0.5, h: 0.5, fontSize: 18, bold: true, color: C.background1,
      align: "center", valign: "middle", margin: 0, isTextBox: true, objectName: "lang-badge-num" });
    s.addText([{ text: h, options: { bold: true, breakLine: true, fontSize: 17, color: HEX.dk1 } },
      ...d.map((r) => ({ text: r.text, options: { ...r.options, color: HEX.accent5 } }))],
      { x: 1.3, y, w: 4.9, h: 0.8, margin: 0, valign: "top", isTextBox: true, objectName: "lang-item" });
  });
  s.addText("Every JSON file is also a valid JSONC file.", { x: 0.6, y: 6.3, w: 5.4, h: 0.4, fontSize: 14, italic: true,
    color: C.accent5, margin: 0, isTextBox: true, objectName: "lang-note" });

  const cards = [
    ["Semantic rules", "Strict", "Duplicate keys, type mismatches and circular references are errors", HEX.accent1],
    ["IR", "Both", "A typed tree for checking and folding; three-address code for the CFG and registers", HEX.accent2],
    ["Target", "Register machine + VM", "The only target where spills, Sethi-Ullman and frames all do real work", HEX.accent3],
    ["Language", "Expressions added", "Run-time parameters force real code: nothing to optimise in plain JSON", HEX.accent4],
  ];
  cards.forEach(([label, choice, why, col], i) => {
    const x = 6.55 + (i % 2) * 3.15, y = 1.85 + Math.floor(i / 2) * 2.45;
    s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x, y, w: 2.95, h: 2.2, rectRadius: 0.1, fill: { color: C.background2 },
      line: { color: "D5DCE3", width: 0.75 }, objectName: "decision-card" });
    s.addShape(pres.shapes.OVAL, { x: x + 0.2, y: y + 0.22, w: 0.22, h: 0.22, fill: { color: col }, line: { color: col },
      objectName: "decision-dot" });
    s.addText(label, { x: x + 0.52, y: y + 0.15, w: 2.3, h: 0.36, fontSize: 13, color: C.accent5, bold: true, margin: 0,
      valign: "middle", isTextBox: true, objectName: "decision-label" });
    s.addText(choice, { x: x + 0.2, y: y + 0.55, w: 2.6, h: 0.5, fontSize: 19, bold: true, color: C.text1, margin: 0,
      valign: "top", isTextBox: true, objectName: "decision-choice" });
    s.addText(why, { x: x + 0.2, y: y + 1.1, w: 2.6, h: 1.0, fontSize: 13, color: C.text1, margin: 0, valign: "top",
      isTextBox: true, objectName: "decision-why" });
  });
  s.addNotes(
`About 1.5 minutes.
"JSONC is JSON plus comments, expressions on eight precedence levels, references to other keys and run-time parameters. Every JSON file is still valid JSONC.
The brief left four decisions open; each was compared with its options before coding.
Semantic rules: strict. RFC 8259 leaves duplicate keys undefined, and in a configuration file they are almost always a mistake.
IR: both. A tree is the right shape for types, folding and Sethi-Ullman; a flat instruction list is the right shape for basic blocks, the CFG and register allocation. GCC and LLVM also use more than one IR.
Target: our own register machine plus a VM. With C as the target, gcc would redo register allocation; a stack machine has no registers at all.
Expressions: without computation there is nothing to optimise; parameters are only known at run time, so real code must be generated."`);
}

// ------------------------------------------------------------------ 3. pipeline
{
  const s = pres.addSlide({ masterName: "CONTENT", sectionTitle: "Design" });
  pill(s, "ARCHITECTURE", HEX.dk1);
  s.addText("Ten stages, one direction", { placeholder: "title" });
  s.addImage({ path: path.join(FIG, "fig_pipeline.png"), x: 0.9, y: 1.75, w: 11.5, h: 11.5 * 345 / 1000,
    altText: "The ten stages of the compiler, from the scanner to the virtual machine", objectName: "pipeline-figure" });
  const stats = [
    ["5,168", "lines of C, Flex and Bison in 16 source files", HEX.accent1],
    ["1 header", "per stage in include/: the contract between stages", HEX.accent2],
    ["7 options", "each prints one stage, from --tokens to --stats", HEX.accent3],
  ];
  stats.forEach(([b, l, col], i) => stat(s, b, l, 0.9 + i * 4.0, 5.85, 3.6, col, { bigSize: 30, bigH: 0.5, labelSize: 13, labelH: 0.6 }));
  s.addNotes(
`About 1 minute.
"Each stage reads the previous stage's data structure and produces a new one. The front end, in green, depends on the source language; the middle end, in purple, depends on neither the syntax nor the machine; the back end, in orange, depends on the target.
The driver runs the stages in order and stops after any stage that reports errors, so later stages never see bad input. Exit codes: 0 success, 1 rejected input, 2 usage error, 3 runtime error.
Every stage has its own option to print its output, which is how each stage was tested before the next was written."
Demo: build/jsonc --help`);
}

// ------------------------------------------------------------------ 4. front end
pres.addSection({ title: "Front end" });
{
  const s = pres.addSlide({ masterName: "CONTENT", sectionTitle: "Front end" });
  pill(s, "FRONT END", HEX.accent1);
  s.addText("Grammar, LALR(1) parser and exact errors", { placeholder: "title" });
  s.addText("Bison grammar (excerpt)", { x: 0.6, y: 1.8, w: 6, h: 0.35, fontSize: 14, bold: true, color: C.accent5, margin: 0,
    isTextBox: true, objectName: "grammar-head" });
  codePanel(s, [
    "members : STRING ':' value",
    "        | members ',' STRING ':' value",
    { text: "        | error              /* recovery */", color: HEX.accent1 },
    { text: "        | members ',' error ;", color: HEX.accent1 },
    " ",
    "%left  '+' '-'          /* 8 lines of */",
    "%left  '*' '/' '%'      /* precedence */",
    "%precedence '!' UMINUS",
  ], 0.6, 2.2, 6.0, { size: 14, name: "grammar" });
  const st = [
    ["29 → 65", "Flex rules → DFA states\n(188 NFA states between)"],
    ["95", "LALR(1) states"],
    ["224 / 0", "conflicts resolved by\nprecedence / unresolved"],
  ];
  st.forEach(([b, l], i) => stat(s, b, l, 0.6 + i * 2.05, 4.85, 1.95, HEX.accent1,
    { bigSize: 26, bigH: 0.5, labelSize: 12, labelH: 0.75 }));
  s.addText("One run reports every independent error, each at its line:column", { x: 7.0, y: 1.8, w: 5.8, h: 0.35, fontSize: 14,
    bold: true, color: C.accent5, margin: 0, isTextBox: true, objectName: "errors-head" });
  codePanel(s, [
    { text: "$ jsonc --check bad.jsonc", color: HEX.accent5 },
    "bad.jsonc:5:3: error: unexpected",
    "  string, expecting '}' or ','",
    "bad.jsonc:6:14: error: unexpected ']'",
    "bad.jsonc:7:12: error: unexpected ','",
  ], 7.0, 2.2, 5.75, { size: 14, name: "errors" });
  s.addText([
    { text: "Panic mode: ", options: { bold: true } },
    { text: "pop to the nearest object or array, skip to the next , or closing bracket, continue.", options: { breakLine: true } },
    { text: "Lexical errors ", options: { bold: true } },
    { text: "(bad escape, 01) recover too; an unterminated comment or 1,001 levels of nesting stop at once.", options: { breakLine: true } },
    { text: "Rejected is rejected: ", options: { bold: true } },
    { text: "a repaired tree never reaches semantic analysis." },
  ], { x: 7.0, y: 4.0, w: 5.75, h: 2.6, fontSize: 14, color: C.text1, margin: 0, valign: "top", paraSpaceAfter: 8,
    isTextBox: true, objectName: "recovery-points" });
  s.addNotes(
`About 2 minutes: this is the main topic.
"The scanner has 29 Flex rules. Flex joins them into one NFA of 188 states and turns it into a DFA of 65 states. Longest match and first-rule-wins explain everything: <= is one token, true is a keyword, and 01 is caught by a catch-all rule and reported as an invalid number.
The parser is LALR(1), built by Bison: 95 states. The expression rules are ambiguous on purpose; eight precedence lines resolve 224 shift/reduce conflicts, and none are left unresolved. Lists use left recursion so the stack stays small.
Errors: every message has the line and column of the first token that cannot fit; Bison lists what it expected, which is the FOLLOW set of that state. With panic-mode recovery, the parser pops back to the nearest object or array and skips to the next comma or closing bracket, so a file with three mistakes gives three messages in one run."
Demo:
  build/jsonc --tokens tests/valid/comments.jsonc | head
  build/jsonc --ast tests/valid/running_example.jsonc
  build/jsonc --check tests/invalid/syn_recovery_multiple_errors.jsonc
If asked: build/parser.output, state 73, shows how '*' after 'expr + expr' is shifted.`);
}

// ------------------------------------------------------------------ 5. middle end
pres.addSection({ title: "Middle end" });
{
  const s = pres.addSlide({ masterName: "CONTENT", sectionTitle: "Middle end" });
  pill(s, "MIDDLE END", HEX.accent2);
  s.addText("Meaning, types and control flow", { placeholder: "title" });
  const pts = [
    ["Duplicate keys", "a hash table per object: O(n); both positions reported"],
    ["Types", "no implicit conversion: 1 + \"x\" is an error, str(1) + \"x\" is not"],
    ["References", "resolved through the symbol tables; cycles found by depth-first search"],
    ["Limits", "1,000 nesting levels; 100,000 operations after expanding references"],
  ];
  pts.forEach(([h, d], i) => {
    const y = 1.85 + i * 0.98;
    s.addShape(pres.shapes.OVAL, { x: 0.6, y: y + 0.08, w: 0.2, h: 0.2, fill: { color: C.accent2 }, line: { color: C.accent2 },
      objectName: "check-dot" });
    s.addText([{ text: h, options: { bold: true, breakLine: true, fontSize: 17 } }, { text: d, options: { fontSize: 15 } }],
      { x: 0.95, y, w: 5.2, h: 0.88, color: C.text1, margin: 0, valign: "top", isTextBox: true, objectName: "check-item" });
  });
  s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x: 0.6, y: 5.85, w: 5.6, h: 0.85, rectRadius: 0.08, fill: { color: "ECE8F5" },
    line: { color: "ECE8F5" }, objectName: "lowering-band" });
  s.addText("checked AST → typed IR (a DAG) → three-address code → basic blocks, CFG, liveness",
    { x: 0.8, y: 5.85, w: 5.3, h: 0.85, fontSize: 14, bold: true, color: C.accent2, margin: 0, valign: "middle",
      isTextBox: true, objectName: "lowering-text" });
  s.addImage({ path: path.join(FIG, "fig_cfg.png"), x: 6.55, y: 1.8, w: 6.2, h: 6.2 * 470 / 900,
    altText: "Control-flow graph of the running example: three basic blocks created by &&", objectName: "cfg-figure" });
  s.addText("--cfg on the running example: && becomes a jump, so the procedure has three basic blocks.",
    { x: 6.55, y: 5.15, w: 6.2, h: 0.5, fontSize: 12, italic: true, color: C.accent5, margin: 0, isTextBox: true,
      objectName: "cfg-caption" });
  s.addNotes(
`About 1.5 minutes.
"A grammar only checks shape. Semantic analysis finds what the grammar cannot: duplicate keys, with a hash-table symbol table per object, so checking is linear; type errors, because there are no implicit conversions; references, resolved through the symbol tables, with cycles found by a depth-first search with three states. Limits stop a 'billion laughs' input that doubles at every key.
The checked tree becomes a typed IR. References become pointers to the shared value, so it is a DAG. That is lowered to three-address code, one procedure per object or array. && and || become jumps, which is why this procedure has three basic blocks. Liveness on the CFG feeds dead-code elimination and register allocation."
Demo:
  build/jsonc --check tests/invalid/sem_duplicate_key_nested.json
  build/jsonc --check tests/invalid/sem_ref_cycle.jsonc
  build/jsonc --tac tests/valid/running_example.jsonc
  build/jsonc --cfg tests/valid/running_example.jsonc`);
}

// ------------------------------------------------------------------ 6. optimisation and back end
pres.addSection({ title: "Back end" });
{
  const s = pres.addSlide({ masterName: "CONTENT", sectionTitle: "Back end" });
  pill(s, "OPTIMISATION AND BACK END", HEX.accent3);
  s.addText("Fewer instructions, fewer spills", { placeholder: "title" });
  const progs = ["arithmetic", "common_subexpr.", "short_circuit", "running_example", "config_example"];
  s.addChart(pres.charts.BAR, [
    { name: "-O0", labels: progs, values: [77, 35, 57, 46, 108] },
    { name: "-O1", labels: progs, values: [45, 19, 39, 38, 94] },
  ], {
    x: 0.6, y: 1.75, w: 6.0, h: 4.3, barDir: "bar", barGapWidthPct: 60,
    chartColors: ["B8C2CC", HEX.accent3],
    showTitle: true, title: "JSM instructions without (-O0) and with (-O1) optimisation", titleFontSize: 13,
    titleColor: HEX.dk1, titleFontFace: "+mn-lt",
    showValue: true, dataLabelPosition: "outEnd", dataLabelFontSize: 11, dataLabelColor: HEX.dk1, dataLabelFontFace: "+mn-lt",
    catAxisLabelFontSize: 11, catAxisLabelColor: HEX.dk1, catAxisLabelFontFace: "+mn-lt",
    valAxisHidden: true, valGridLine: { style: "none" }, catGridLine: { style: "none" },
    showLegend: true, legendPos: "b", legendFontSize: 11, legendFontFace: "+mn-lt", legendColor: HEX.dk1,
    catAxisOrientation: "maxMin", objectName: "chart-optimisation",
  });
  s.addChart(pres.charts.BAR, [
    { name: "left to right", labels: ["3", "4", "5", "6", "8"], values: [5, 4, 3, 2, 0] },
    { name: "Sethi-Ullman order", labels: ["3", "4", "5", "6", "8"], values: [5, 0, 0, 0, 0] },
  ], {
    x: 6.9, y: 1.75, w: 5.85, h: 4.3, barDir: "col", barGapWidthPct: 70,
    chartColors: ["B8C2CC", HEX.accent2],
    showTitle: true, title: "Spilled temporaries by number of registers (-r)", titleFontSize: 13,
    titleColor: HEX.dk1, titleFontFace: "+mn-lt",
    showValue: true, dataLabelPosition: "outEnd", dataLabelFontSize: 11, dataLabelColor: HEX.dk1, dataLabelFontFace: "+mn-lt",
    catAxisLabelFontSize: 12, catAxisLabelColor: HEX.dk1, catAxisLabelFontFace: "+mn-lt",
    valAxisHidden: true, valGridLine: { style: "none" }, catGridLine: { style: "none" },
    showLegend: true, legendPos: "b", legendFontSize: 11, legendFontFace: "+mn-lt", legendColor: HEX.dk1,
    objectName: "chart-sethi-ullman",
  });
  s.addText([
    { text: "6 optimisations: ", options: { bold: true } },
    { text: "IR constant folding · local value numbering (CSE, copies) · unreachable code · jumps · dead code · peephole", options: { breakLine: true } },
    { text: "Back end: ", options: { bold: true } },
    { text: "linear-scan allocation · activation records (enter / leave / call / ret) · a VM runs the code" },
  ], { x: 0.6, y: 6.2, w: 12.15, h: 0.7, fontSize: 14, color: C.text1, margin: 0, valign: "top", paraSpaceAfter: 4,
    isTextBox: true, objectName: "backend-summary" });
  s.addNotes(
`About 1.5 minutes.
"The brief asks for at least two meaning-preserving optimisations; we have six. Constant folding on the IR uses the same evaluator as the VM, so a folded value is exactly what the program would compute, and it only applies identities true for every double: x + 0 is NOT folded, because -0 + 0 is +0. Local value numbering removes repeated computations: in the running example @port is computed once instead of three times. Then unreachable code, jumps and dead code, repeated until nothing changes, and a peephole pass.
Right: Sethi-Ullman labels say how many registers each subtree needs; evaluating the hungrier side first removes every spill with 4 to 6 registers. With 3 no order avoids spills, with 8 both orders fit.
Registers are allocated by linear scan. Each object or array is a procedure, so every call gets an activation record with enter, leave, call and ret."
Demo:
  build/jsonc --stats tests/valid/sethi_ullman.jsonc > /dev/null
  build/jsonc --no-sethi-ullman --stats tests/valid/sethi_ullman.jsonc > /dev/null
  build/jsonc -O0 --tac tests/valid/common_subexpressions.jsonc   (then without -O0)
  build/jsonc tests/valid/config_example.jsonc   (look for enter / leave / call / ret)`);
}

// ------------------------------------------------------------------ 7. results
pres.addSection({ title: "Results" });
{
  const s = pres.addSlide({ masterName: "DARK", sectionTitle: "Results" });
  s.addText("Tested, measured, done", { x: 0.7, y: 0.6, w: 12, h: 0.9, fontSize: 40, bold: true, color: C.background1,
    margin: 0, isTextBox: true, objectName: "results-title" });
  const st = [
    ["91", "tests pass: 24 valid, 61 invalid,\n6 runtime", HEX.accent4],
    ["0", "memory errors or leaks\n(valgrind, all 91 tests)", "9FD8C4"],
    ["3.4 s", "to compile and run a 2.8 MB file\n(62,203 procedures, 0 spills)", "C9B8F0"],
    ["6", "optimisations, checked by\ndifferential testing", "F2B79C"],
  ];
  st.forEach(([b, l, col], i) => stat(s, b, l, 0.7 + i * 3.05, 1.75, 2.85, col,
    { bigSize: 48, bigH: 0.9, labelSize: 14, labelH: 0.8, labelColor: "D5DCE3" }));
  const rows = [
    ["Acceptance target", "nested JSON gives a correct AST; malformed input is rejected at its exact line:column, with every independent error in one run"],
    ["Hardest parts", "exact positions (inside strings, at end of file); keeping optimisations meaning-preserving (-0, NaN, runtime errors); a quadratic VM loader found by profiling"],
    ["Next steps", "SSA and global value numbering; a graph-colouring allocator for comparison; loops in the language"],
  ];
  rows.forEach(([h, d], i) => {
    const y = 4.0 + i * 0.95;
    s.addText(h, { x: 0.7, y, w: 2.7, h: 0.8, fontSize: 16, bold: true, color: C.accent4, margin: 0, valign: "top",
      isTextBox: true, objectName: "result-label" });
    s.addText(d, { x: 3.5, y, w: 9.2, h: 0.85, fontSize: 15, color: "E8EEF2", margin: 0, valign: "top", isTextBox: true,
      objectName: "result-text" });
  });
  s.addText("Questions?", { x: 0.7, y: 6.85, w: 4, h: 0.4, fontSize: 16, bold: true, color: C.background1, margin: 0,
    isTextBox: true, objectName: "questions" });
  s.addNotes(
`About 1 minute, then questions.
"91 tests pass: valid programs are compiled, run and compared with outputs checked against an independent oracle, Python's json module; every valid test is also run with optimisation off, with 3 and 16 registers and without Sethi-Ullman order, and must give the same output. Invalid inputs must fail at the exact line and column. Valgrind finds no memory errors or leaks on any test, including every error path.
A 2.8 MB file compiles and runs in 3.4 seconds. Profiling showed that the VM loader had been quadratic; hash tables fixed it.
The acceptance targets are met. The hardest parts were exact error positions and keeping every optimisation meaning-preserving. With more time: SSA form and global value numbering, graph-colouring allocation, and loops in the language. Thank you."
Demo: make test   (about 5 seconds)
Timing plan for 10 minutes: slides 1-3 about 3.5 min, slide 4 about 2 min, slides 5-6 about 3 min, slide 7 about 1 min; keep about 1 minute for a live demo if time allows.`);
}

(async () => {
  await pres.writeFile({ fileName: OUT });
  const themeJs = process.argv[2];
  if (themeJs) {
    const { applyTheme } = require(themeJs);
    await applyTheme(OUT, THEME);
  }
  console.log("wrote", OUT);
})().catch((e) => { console.error(e); process.exit(1); });

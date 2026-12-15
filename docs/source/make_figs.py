#!/usr/bin/env python3
"""Draws the figures of the report and the slides as SVG files in docs/figures/.

The numbers and listings in them come from real compiler output (see the captions in the
report). To turn them into the PNG files the documents use:
    cd docs/figures && soffice --headless --convert-to png *.svg
"""
import html, os

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "figures")
INK, MUTED, GRID = "#1B263B", "#5C6773", "#C9D1D9"
FRONT, MIDDLE, BACK, ACCENT = "#2E7D6B", "#5B4B8A", "#C0582B", "#E0A526"
FRONT_T, MIDDLE_T, BACK_T, NEUTRAL_T = "#E3F1EC", "#ECE8F5", "#F8E6DE", "#F4F6F8"
SANS, MONO = "Carlito", "DejaVu Sans Mono"
S = 3  # output scale


def esc(t):
    return html.escape(t, quote=True)


def svg(w, h, body, bg="#FFFFFF"):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w*S}" height="{h*S}" viewBox="0 0 {w} {h}">'
            f'<defs><marker id="arr" markerWidth="8" markerHeight="8" refX="7" refY="4" orient="auto" markerUnits="userSpaceOnUse">'
            f'<path d="M0,0 L8,4 L0,8 z" fill="{INK}"/></marker>'
            f'<marker id="arrm" markerWidth="8" markerHeight="8" refX="7" refY="4" orient="auto" markerUnits="userSpaceOnUse">'
            f'<path d="M0,0 L8,4 L0,8 z" fill="{MUTED}"/></marker></defs>'
            f'<rect width="{w}" height="{h}" fill="{bg}"/>{body}</svg>')


def text(x, y, t, size=13, fill=INK, anchor="middle", font=SANS, weight="normal", style="normal"):
    t = esc(t).replace(" ", "\u00a0") if font == MONO else esc(t)
    return (f'<text x="{x}" y="{y}" text-anchor="{anchor}" font-family="{font}" font-size="{size}" '
            f'font-weight="{weight}" font-style="{style}" fill="{fill}">{t}</text>')


def box(x, y, w, h, fill, stroke, rx=8, sw=1.6):
    return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"/>'


def line(x1, y1, x2, y2, color=INK, arrow=True, sw=1.6, dash=None):
    m = ' marker-end="url(#arr)"' if arrow and color == INK else (' marker-end="url(#arrm)"' if arrow else "")
    d = f' stroke-dasharray="{dash}"' if dash else ""
    return f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{color}" stroke-width="{sw}"{d}{m}/>'


def path(d, color=INK, arrow=True, sw=1.6):
    m = ' marker-end="url(#arr)"' if arrow else ""
    return f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{sw}"{m}/>'


figs = {}

# ------------------------------------------------------------------ 1. pipeline
def pipeline():
    W, H = 1000, 345
    b = []
    stages = [  # (name, file, data out, colour, tint)
        ("Scanner", "lexer.l (Flex)", "tokens", FRONT, FRONT_T),
        ("Parser", "parser.y (Bison)", "AST", FRONT, FRONT_T),
        ("Semantic analysis", "sema.c, symtab.c", "checked", FRONT, FRONT_T),
        ("Typed IR + folding", "ir.c", "IR (DAG)", MIDDLE, MIDDLE_T),
        ("TAC generation", "tac.c", "TAC", MIDDLE, MIDDLE_T),
        ("CFG + optimiser", "cfg.c, opt.c", "better TAC", MIDDLE, MIDDLE_T),
        ("Register allocation", "regalloc.c", "reg. map", BACK, BACK_T),
        ("Code generation", "codegen.c", "JSM assembly", BACK, BACK_T),
        ("Virtual machine", "vm.c", "JSON output", BACK, BACK_T),
    ]
    bw, bh, gap = 180, 62, 76
    x0 = 40
    rows = [stages[:4], stages[4:8], stages[8:]]
    # Row 1 left->right, row 2 right->left? Keep simple: 3 rows of left->right with return arrows.
    ys = [85, 185, 285]
    xs = [x0 + i * (bw + gap) for i in range(4)]
    for r, row in enumerate(rows):
        for i, (name, f, out, col, tint) in enumerate(row):
            x, y = xs[i], ys[r] - bh / 2
            b.append(box(x, y, bw, bh, tint, col))
            b.append(text(x + bw / 2, y + 25, name, 16, INK, weight="bold"))
            b.append(text(x + bw / 2, y + 46, f, 12.5, MUTED, font=MONO))
            # output label + arrow to next
            last_in_row = i == len(row) - 1
            if not last_in_row:
                ax1, ax2 = x + bw + 4, x + bw + gap - 4
                b.append(line(ax1, ys[r], ax2, ys[r]))
                b.append(text((ax1 + ax2) / 2, ys[r] - 8, out, 11, MUTED, font=MONO))
            elif r < 2:
                # wrap to next row start
                yb = y + bh
                d = f"M{x + bw/2},{yb + 2} L{x + bw/2},{yb + 18} L{xs[0] + bw/2},{yb + 18} L{xs[0] + bw/2},{ys[r+1] - bh/2 - 4}"
                b.append(path(d))
                b.append(text((x + bw / 2 + xs[0] + bw / 2) / 2, yb + 14, out, 11, MUTED, font=MONO))
            else:
                b.append(line(x + bw + 4, ys[r], x + bw + 56, ys[r]))
                b.append(text(x + bw + 62, ys[r] + 5, "JSON", 14, INK, "start", MONO))
    # source arrow into first box
    b.append(text(xs[0] + bw / 2, 22, "source .jsonc", 14, INK, font=MONO))
    b.append(line(xs[0] + bw / 2, 29, xs[0] + bw / 2, ys[0] - bh / 2 - 4))
    # legend
    lx, ly = 540, 277
    for k, (lab, col, tint) in enumerate([("front end", FRONT, FRONT_T), ("middle end", MIDDLE, MIDDLE_T), ("back end", BACK, BACK_T)]):
        b.append(box(lx + k * 150, ly, 22, 16, tint, col, rx=3))
        b.append(text(lx + k * 150 + 30, ly + 13, lab, 14, INK, "start"))
    b.append(text(lx, ly + 44, "Each stage reads the previous stage's data structure.", 13, MUTED, "start", style="italic"))
    return svg(W, H, "".join(b))

figs["fig_pipeline"] = pipeline()

# ------------------------------------------------------------------ 2. AST
def tree_fig(nodes, edges, W, H, title=None, label_fn=None):
    b = []
    for (a, c) in edges:
        xa, ya = nodes[a][0], nodes[a][1]
        xc, yc = nodes[c][0], nodes[c][1]
        b.append(line(xa, ya + 16, xc, yc - 16, MUTED, False, 1.4))
    for k, n in nodes.items():
        x, y, lab, kind = n[0], n[1], n[2], n[3]
        col, tint = {"c": (FRONT, FRONT_T), "o": (MIDDLE, MIDDLE_T), "l": (BACK, BACK_T)}[kind]
        w = max(70, 9.2 * len(lab) + 22)
        b.append(box(x - w / 2, y - 16, w, 32, tint, col, rx=7))
        b.append(text(x, y + 5, lab, 14, INK, font=MONO))
        if label_fn and len(n) > 4:
            b.append(f'<circle cx="{x + w/2 + 2}" cy="{y - 16}" r="11" fill="{ACCENT}" stroke="{INK}" stroke-width="1"/>')
            b.append(text(x + w / 2 + 2, y - 11.5, str(n[4]), 13, INK, weight="bold"))
    if title:
        b.append(text(20, 26, title, 14, MUTED, "start", MONO))
    return svg(W, H, "".join(b))

def ast():
    W, H = 1050, 360
    n = {
        "obj": (480, 70, "OBJECT 1:1", "c"),
        "m1": (250, 135, 'MEMBER "port" 2:3', "c"),
        "m2": (707, 135, 'MEMBER "big" 4:3', "c"),
        "add": (250, 200, "BINARY + 2:22", "o"),
        "call": (160, 265, "CALL num 2:11", "o"),
        "param": (160, 330, "PARAM $port 2:15", "l"),
        "one": (350, 265, "NUMBER 1 2:24", "l"),
        "and": (707, 200, "BINARY && 4:23", "o"),
        "gt": (545, 265, "BINARY > 4:16", "o"),
        "eq": (870, 265, "BINARY == 4:31", "o"),
        "ref": (470, 330, "REF @port 4:10", "l"),
        "k": (620, 330, "NUMBER 1000", "l"),
        "env": (790, 330, "PARAM $env", "l"),
        "prod": (950, 330, 'STRING "prod"', "l"),
    }
    e = [("obj", "m1"), ("obj", "m2"), ("m1", "add"), ("add", "call"), ("call", "param"), ("add", "one"),
         ("m2", "and"), ("and", "gt"), ("and", "eq"), ("gt", "ref"), ("gt", "k"), ("eq", "env"), ("eq", "prod")]
    return tree_fig(n, e, W, H + 10, None)

figs["fig_ast"] = ast()

# ------------------------------------------------------------------ 3. Sethi-Ullman
def su():
    W, H = 900, 300
    n = {
        "sub": (230, 60, "-", "o", 2),
        "a": (120, 140, "num($a)", "l", 1),
        "mul": (340, 140, "*", "o", 2),
        "b": (250, 220, "num($b)", "l", 1),
        "c": (430, 220, "num($c)", "l", 1),
    }
    e = [("sub", "a"), ("sub", "mul"), ("mul", "b"), ("mul", "c")]
    body = tree_fig(n, e, W, H, None, label_fn=True)
    extra = []
    tx = 540
    extra.append(text(tx, 52, "Labels (orange): registers needed", 15, INK, "start", weight="bold"))
    extra.append(text(tx, 80, "leaf = 1", 14, INK, "start", MONO))
    extra.append(text(tx, 102, "b * c: 1 and 1 are equal  → 2", 14, INK, "start", MONO))
    extra.append(text(tx, 124, "a - (b*c): 1 and 2 differ → 2", 14, INK, "start", MONO))
    extra.append(text(tx, 162, "Evaluate the higher label first:", 15, INK, "start", weight="bold"))
    extra.append(text(tx, 188, "b * c first, then a  → 2 registers", 14, FRONT, "start", MONO))
    extra.append(text(tx, 210, "a first (left to right) → 3", 14, BACK, "start", MONO))
    extra.append(text(tx, 248, "Measured with 2 registers for temporaries:", 13, MUTED, "start", style="italic"))
    extra.append(text(tx, 268, "0 spills / 19 instr.  vs  1 spill / 21 instr.", 13, MUTED, "start", style="italic"))
    return body.replace("</svg>", "".join(extra) + "</svg>")

figs["fig_sethi_ullman"] = su()

# ------------------------------------------------------------------ 4. CFG
def cfg():
    W, H = 900, 470
    b = []
    def block(x, y, w, title, lines, col, tint):
        h = 30 + 19 * len(lines) + 8
        b.append(box(x, y, w, h, tint, col, rx=6))
        b.append(text(x + 12, y + 21, title, 14, INK, "start", weight="bold"))
        for i, l in enumerate(lines):
            b.append(text(x + 12, y + 44 + 19 * i, l, 13, INK, "start", MONO))
        return h
    b0 = ['begin object', 'key "port"', 't0 = param "port"', 't1 = num(t0)', 't2 = 1', 't3 = t1 + t2',
          'emit t3', '...  (key "url": 7 more)', 't20 = 1000', 't21 = t3 > t20', 't15 = t21', 'iffalse t21 goto L0']
    h0 = block(40, 20, 330, "B0   instructions 0-20", b0, MIDDLE, MIDDLE_T)
    b1 = ['t22 = param "env"', 't23 = "prod"', 't24 = t22 == t23', 't15 = t24']
    h1 = block(520, 120, 300, "B1   instructions 21-24", b1, MIDDLE, MIDDLE_T)
    b2 = ['L0:', 'emit t15', 'end object']
    y2 = 340
    h2 = block(430, y2, 260, "B2   instructions 25-27", b2, MIDDLE, MIDDLE_T)
    # edges
    b.append(path(f"M370,{20 + h0 - 30} L470,{20 + h0 - 30} L470,170 L516,170"))
    b.append(text(445, 160, "fall through", 13, MUTED, "end", style="italic"))
    b.append(text(445, 176, "(left side true)", 13, MUTED, "end", style="italic"))
    b.append(path(f"M205,{20 + h0} L205,{y2 + 40} L426,{y2 + 40}"))
    b.append(text(215, y2 + 14, "jump to L0 (left side false:", 13, MUTED, "start", style="italic"))
    b.append(text(215, y2 + 31, "skip the right side)", 13, MUTED, "start", style="italic"))
    b.append(path(f"M670,{120 + h1} L670,{y2 - 4}"))
    b.append(line(690, y2 + h2 / 2, 760, y2 + h2 / 2))
    b.append(text(768, y2 + h2 / 2 + 5, "exit", 14, INK, "start"))
    b.append(text(560, 40, '"big": @port > 1000 && $env == "prod"', 13, MUTED, "start", MONO))
    b.append(text(560, 60, "build/jsonc --cfg running_example.jsonc", 12, MUTED, "start", MONO))
    return svg(W, H, "".join(b))

figs["fig_cfg"] = cfg()

# ------------------------------------------------------------------ 5. activation records
def frames():
    W, H = 900, 300
    b = []
    b.append(text(30, 30, "Source", 15, INK, "start", weight="bold"))
    src = ['{', '  "a": 1,', '  "b": [2, { "c": 3 }]', '}']
    for i, l in enumerate(src):
        b.append(text(30, 58 + 20 * i, l, 14, INK, "start", MONO))
    b.append(text(330, 30, "Call stack at its deepest point", 15, INK, "start", weight="bold"))
    stack = [("main", "entry: calls p1, then halt", NEUTRAL_T, INK),
             ("p1  object at 1:1", "return address, slot count, its slots", BACK_T, BACK),
             ("p2  array at 3:8", "return address, slot count, its slots", BACK_T, BACK),
             ("p3  object at 3:12", "running now: fp = this frame (top of stack)", BACK_T, BACK)]
    for i, (n, d, tint, col) in enumerate(stack):
        y = 50 + 52 * i
        b.append(box(330, y, 330, 44, tint, col, rx=5))
        b.append(text(345, y + 19, n, 14, INK, "start", MONO, "bold"))
        b.append(text(345, y + 37, d, 12.5, MUTED, "start"))
    b.append(text(690, 70, "Each call = one", 14, INK, "start"))
    b.append(text(690, 90, "activation record:", 14, INK, "start"))
    b.append(text(690, 118, "call    push frame", 13, INK, "start", MONO))
    b.append(text(690, 138, "enter K reserve K slots", 13, INK, "start", MONO))
    b.append(text(690, 158, "leave   free the slots", 13, INK, "start", MONO))
    b.append(text(690, 178, "ret     pop, go back", 13, INK, "start", MONO))
    b.append(line(310, 60, 310, 250, MUTED, True, 1.4))
    b.append(text(302, 268, "newer calls", 12, MUTED, "middle", style="italic"))
    return svg(W, H, "".join(b))

figs["fig_activation"] = frames()

# ------------------------------------------------------------------ 6. logo
# Curly braces for JSON; between them, three chevrons for the compiler's three stages, in
# the stage colours used everywhere else (lighter, so that they show on the dark tile).
FRONT_L, MIDDLE_L, BACK_L = "#4DB89C", "#9D8FD6", "#E8804F"


def mark(x, y, size):
    """The square logo mark, drawn in a 120 x 120 box and scaled to size."""
    k = size / 120
    left = "M36,28 Q26,28 26,38 L26,52 Q26,60 17,60 Q26,60 26,68 L26,82 Q26,92 36,92"
    right = "M84,28 Q94,28 94,38 L94,52 Q94,60 103,60 Q94,60 94,68 L94,82 Q94,92 84,92"
    st = 'fill="none" stroke-linecap="round" stroke-linejoin="round"'
    b = [f'<rect width="120" height="120" rx="26" fill="{INK}"/>',
         f'<path d="{left}" stroke="#FFFFFF" stroke-width="7" {st}/>',
         f'<path d="{right}" stroke="#FFFFFF" stroke-width="7" {st}/>']
    for x0, col in ((43, FRONT_L), (54.5, MIDDLE_L), (66, BACK_L)):
        b.append(f'<polyline points="{x0},47 {x0 + 11},60 {x0},73" stroke="{col}" stroke-width="6.5" {st}/>')
    return f'<g transform="translate({x},{y}) scale({k})">{"".join(b)}</g>'


def logo():
    """Mark and wordmark side by side, for white pages."""
    W, H = 340, 120
    word = (f'<text x="142" y="77" font-family="{SANS}" font-size="66" font-weight="bold" fill="{INK}">'
            f'JSON<tspan fill="{BACK}">C</tspan></text>')
    tag = text(144, 104, "J S O N\u00a0\u00a0\u00a0C O M P I L E R", 15.5, MUTED, "start")
    return svg(W, H, mark(0, 0, 120) + word + tag)


figs["jsonc_logo"] = logo()
figs["jsonc_logo_mark"] = svg(120, 120, mark(0, 0, 120), bg=INK)  # for dark backgrounds


for name, data in figs.items():
    with open(os.path.join(OUT, name + ".svg"), "w") as f:
        f.write(data)
print(" ".join(n + ".svg" for n in figs))

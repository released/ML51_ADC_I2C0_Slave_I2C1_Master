"""Export the maintained Markdown guide, including its small DAG flowcharts.

Requires the locally installed markdown-it-py. The flowchart subset deliberately
rejects unsupported syntax instead of emitting an incomplete diagram.
"""
import argparse
from collections import defaultdict
import hashlib
import html
import json
from pathlib import Path
import re
import textwrap

from markdown_it import MarkdownIt


def flowchart_svg(source):
    lines = source.strip().splitlines()
    if lines[0].strip() not in ("flowchart LR", "flowchart TD"):
        raise ValueError("Unsupported flowchart direction")
    horizontal = lines[0].strip().endswith("LR")
    nodes, edges = {}, []
    token = r'([A-Za-z][A-Za-z0-9]*)(?:\["([^"]+)"\])?'
    for line in lines[1:]:
        match = re.fullmatch(rf"\s*{token}\s*-->\s*{token}\s*", line)
        if not match:
            raise ValueError(f"Unsupported flowchart line: {line}")
        a, a_label, b, b_label = match.groups()
        for key, label in ((a, a_label), (b, b_label)):
            if label is not None:
                if key in nodes and nodes[key] != label:
                    raise ValueError("Conflicting node labels")
                nodes[key] = label
        edges.append((a, b))
    if set(sum(([a, b] for a, b in edges), [])) != set(nodes):
        raise ValueError("Flowchart contains an undefined node")
    rank = {key: 0 for key in nodes}
    for _ in range(len(nodes)):
        changed = False
        for a, b in edges:
            if rank[b] <= rank[a]:
                rank[b] = rank[a] + 1
                changed = True
        if not changed:
            break
    else:
        raise ValueError("Flowchart must be acyclic")
    layers = defaultdict(list)
    for key in nodes:
        layers[rank[key]].append(key)
    longest = max(map(len, layers.values()))
    ranks = max(rank.values()) + 1
    node_w, node_h = (280, 90) if horizontal else (224, 112)
    gap_x, gap_y, margin = (44, 32, 16) if horizontal else (24, 48, 16)
    cols, rows = (ranks, longest) if horizontal else (longest, ranks)
    width = cols * node_w + (cols - 1) * gap_x + 2 * margin
    height = rows * node_h + (rows - 1) * gap_y + 2 * margin
    positions = {}
    for layer, keys in layers.items():
        for i, key in enumerate(keys):
            if horizontal:
                x = margin + layer * (node_w + gap_x)
                y = margin + i * (node_h + gap_y) + (longest - len(keys)) * (node_h + gap_y) / 2
            else:
                x = margin + i * (node_w + gap_x) + (longest - len(keys)) * (node_w + gap_x) / 2
                y = margin + layer * (node_h + gap_y)
            positions[key] = x, y
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" role="img" aria-label="Flowchart" viewBox="0 0 {width} {height}">',
           '<defs><marker id="arrow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse"><path d="M 0 0 L 10 5 L 0 10 z" fill="#47657b"/></marker></defs>']
    for a, b in edges:
        ax, ay = positions[a]
        bx, by = positions[b]
        if horizontal:
            start, end = (ax + node_w, ay + node_h / 2), (bx, by + node_h / 2)
        else:
            start, end = (ax + node_w / 2, ay + node_h), (bx + node_w / 2, by)
        svg.append(f'<path d="M {start[0]} {start[1]} L {end[0]} {end[1]}" stroke="#47657b" stroke-width="2.5" fill="none" marker-end="url(#arrow)"/>')
    for key, label in nodes.items():
        x, y = positions[key]
        svg.append(f'<rect x="{x}" y="{y}" width="{node_w}" height="{node_h}" rx="10" fill="#edf4f8" stroke="#47657b" stroke-width="2"/>')
        wrapped = textwrap.wrap(label, width=25 if horizontal else 20)
        if len(wrapped) > 4:
            raise ValueError("Flowchart label too tall")
        for i, line in enumerate(wrapped):
            baseline = y + node_h / 2 + (i - (len(wrapped) - 1) / 2) * 25 + 7
            svg.append(f'<text x="{x + node_w / 2}" y="{baseline}" text-anchor="middle" font-family="Arial,sans-serif" font-size="21" fill="#14334a">{html.escape(line)}</text>')
    svg.append("</svg>")
    return '<figure class="flowchart">' + "".join(svg) + "</figure>"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parent.parent)
    args = parser.parse_args()
    root = args.root.resolve()
    source = root / "docs/PROJECT_GUIDE.md"
    markdown = source.read_text(encoding="utf-8")
    renderer = MarkdownIt("commonmark", {"html": False}).enable("table")
    original_fence = renderer.renderer.rules["fence"]

    def fence(tokens, idx, options, env):
        if tokens[idx].info.strip() == "mermaid":
            return flowchart_svg(tokens[idx].content)
        return original_fence(tokens, idx, options, env)

    renderer.renderer.rules["fence"] = fence
    css = """
    body{font-family:'Microsoft JhengHei',sans-serif;color:#152f40;line-height:1.65;margin:32px auto;padding:0 24px;max-width:1000px}
    h1{font-size:28px}h2{font-size:21px;margin-top:26px;border-bottom:1px solid #bdd0da;padding-bottom:5px}
    table{border-collapse:collapse;width:100%;font-size:14px}th,td{border:1px solid #bdd0da;padding:7px 9px;text-align:left;vertical-align:top}
    th{background:#edf4f8}a{color:#145d87}code{font-family:Consolas,monospace;font-size:.92em;overflow-wrap:anywhere}
    .flowchart{margin:18px 0}.flowchart svg{display:block;width:100%;height:auto}li{margin:4px 0}
    @media print{@page{size:A4 portrait;margin:14mm}body{margin:0;padding:0;max-width:none;font-size:10.5pt;line-height:1.55}
    h1{font-size:20pt}h2{font-size:14pt;break-after:avoid-page;page-break-after:avoid}
    h3{break-after:avoid-page;page-break-after:avoid}
    table{font-size:9pt}th,td{padding:5px 6px}tr,.flowchart,pre{break-inside:avoid-page;page-break-inside:avoid}
    .flowchart{break-before:avoid-page;page-break-before:avoid}.flowchart svg{max-height:225mm}p,li{orphans:2;widows:2}}
    """
    digest = hashlib.sha256(source.read_bytes()).hexdigest()
    title = html.escape(re.search(r"^#\s+(.+)$", markdown, re.MULTILINE).group(1))
    tokens = renderer.parse(markdown)
    seen = {}
    for index, token in enumerate(tokens):
        if token.type == "heading_open":
            label = tokens[index + 1].content
            slug = re.sub(r"[^\w\s-]", "", label.lower()).replace(" ", "-")
            count = seen.get(slug, 0)
            seen[slug] = count + 1
            token.attrSet("id", slug + ("-" + str(count) if count else ""))
    rendered = renderer.renderer.render(tokens, renderer.options, {})
    document = f'<!doctype html><html lang="zh-Hant"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="source-sha256" content="{digest}"><title>{title}</title><style>{css}</style></head><body>{rendered}</body></html>'
    target = root / "docs/PROJECT_GUIDE.html"
    target.write_text(document, encoding="utf-8")
    print(json.dumps({"source_sha256": digest, "html": str(target), "embedded_diagrams": document.count('<svg ')}, ensure_ascii=True))


if __name__ == "__main__":
    main()

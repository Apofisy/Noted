"""Builds the website's Help pages (docs/help) and checks every link on the site.

    python scripts/make-help.py

The words are in scripts/help.txt. Edit that file and run this again.

In help.txt:
    === Group name                  a heading in the side menu
    --- page-name | Page title      a page in that group
    ## Heading                      a heading inside the page
    - item    1. item               lists
    | cell | cell |                 a table, first row is the heading
    > words                         a tip box
    ![caption](name)                the picture help/media/name.png
    !clip[caption](name)            the silent clip help/media/name.mp4
                                    (both are left out while the file does not exist)
    !tour[caption](noted-tour)      the narrated video, from the site's video folder
    **bold**   `Ctrl+N`   [words](other-page.html)
"""
import html
import pathlib
import re
import sys
from html.parser import HTMLParser

ROOT = pathlib.Path(__file__).resolve().parent.parent
# --docs FOLDER builds another copy of the site, for looking at changes before they go into docs
DOCS = pathlib.Path(sys.argv[sys.argv.index("--docs") + 1]).resolve() if "--docs" in sys.argv else ROOT / "docs"
OUT = DOCS / "help"


def inline(words):
    words = html.escape(words, quote=False)
    keys = []

    def keep(match):
        keys.append(match.group(1))
        return f"\0{len(keys) - 1}\0"

    words = re.sub(r"`([^`]+)`", keep, words)
    words = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", words)
    words = re.sub(r"\[([^\[\]]+)\]\(([^)\s]+)\)", r'<a href="\2">\1</a>', words)
    return re.sub("\0(\\d+)\0", lambda m: f"<kbd>{keys[int(m.group(1))]}</kbd>", words)


def slug(words):
    return re.sub(r"[^a-z0-9]+", "-", words.lower()).strip("-")


def media(kind, caption, name):
    file = f"media/{name}.{'mp4' if kind else 'png'}"
    if not (OUT / file).is_file():
        return ""
    words = html.escape(caption)
    if kind:
        show = (f'<video src="{file}" poster="media/{name}.jpg" controls muted loop playsinline class="clip" '
                f'preload="none" aria-label="{words}"></video>')
    else:
        head = (OUT / file).read_bytes()[16:24]  # a PNG says its width and height here
        width, height = int.from_bytes(head[:4], "big"), int.from_bytes(head[4:], "big")
        show = f'<a href="{file}"><img src="{file}" width="{width}" height="{height}" alt="{words}" loading="lazy"></a>'
    return f"<figure>{show}<figcaption>{words}</figcaption></figure>"


def tour(caption, name):
    # only in a copy of the site that has the new pictures, so an older video never appears with these words
    if not (OUT / "media").is_dir() or not (DOCS / "video" / f"{name}.mp4").is_file():
        return ""
    words = html.escape(caption)
    return (f'<figure><video src="../video/{name}.mp4" poster="../video/poster.jpg" controls playsinline '
            f'preload="metadata" aria-label="{words}"></video><figcaption>{words}</figcaption></figure>')


def body(lines):
    out, open_tag = [], None

    def switch(tag):
        nonlocal open_tag
        if open_tag != tag:
            if open_tag:
                out.append(f"</{open_tag}>")
            if tag:
                out.append(f"<{tag}>")
            open_tag = tag

    for line in lines:
        step = re.match(r"\d+\. (.*)", line)
        shown = re.match(r"!(clip)?\[(.*)\]\(([a-z0-9-]+)\)$", line)
        intro = re.match(r"!tour\[(.*)\]\(([a-z0-9-]+)\)$", line)
        if intro:
            switch(None)
            out.append(tour(*intro.groups()))
        elif shown:
            switch(None)
            out.append(media(*shown.groups()))
        elif not line.strip():
            switch(None)
        elif line.startswith("## "):
            switch(None)
            out.append(f'<h2 id="{slug(line[3:])}">{inline(line[3:])}</h2>')
        elif line.startswith("- "):
            switch("ul")
            out.append(f"<li>{inline(line[2:])}</li>")
        elif step:
            switch("ol")
            out.append(f"<li>{inline(step.group(1))}</li>")
        elif line.startswith("|"):
            head = open_tag != "table"
            switch("table")
            cell = "th" if head else "td"
            out.append("<tr>" + "".join(f"<{cell}>{inline(c.strip())}</{cell}>"
                                        for c in line.strip("|").split("|")) + "</tr>")
        elif line.startswith("> "):
            switch(None)
            out.append(f'<p class="tip">{inline(line[2:])}</p>')
        else:
            switch(None)
            out.append(f"<p>{inline(line)}</p>")
    switch(None)
    return "\n".join(out)


def read():
    groups = []
    for line in (ROOT / "scripts" / "help.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith("=== "):
            groups.append((line[4:], []))
        elif line.startswith("--- "):
            name, title = (part.strip() for part in line[4:].split("|", 1))
            groups[-1][1].append((name, title, []))
        elif groups and groups[-1][1]:
            groups[-1][1][-1][2].append(line)
    return groups


def menu(groups, current):
    out = []
    for group, pages in groups:
        here = any(name == current for name, _, _ in pages)
        state = ' open class="here"' if here else ""
        out.append(f"<details{state}><summary>{html.escape(group)}</summary><ul>")
        for name, title, _ in pages:
            mark = ' aria-current="page"' if name == current else ""
            out.append(f'<li><a href="{name}.html"{mark}>{html.escape(title)}</a></li>')
        out.append("</ul></details>")
    return "\n".join(out)


PAGE = """<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title} - Noted help</title>
<meta name="description" content="Noted help: {title}.">
<link rel="icon" type="image/png" href="../favicon.png">
<link rel="stylesheet" href="help.css">
</head>
<body>
<!-- Built by scripts/make-help.py from scripts/help.txt. Change that file, not this one. -->
<nav class="top">
  <a class="logo" href="../index.html"><img src="../logo.png" alt="">Noted <span>Help</span></a>
  <a href="../index.html">Website</a>
  <a class="btn" href="../index.html#download">Download</a>
</nav>
<div class="layout">
  <aside>
    <details class="drawer" open>
      <summary>Help topics</summary>
      {menu}
    </details>
  </aside>
  <main>
    <p class="crumb">{group}</p>
    <h1>{title}</h1>
    {body}
    <div class="pager">{pager}</div>
  </main>
</div>
<script>
const narrow = matchMedia("(max-width: 800px)");
const fold = () => document.querySelector(".drawer").open = !narrow.matches;
fold();
narrow.addEventListener("change", fold);
if (!matchMedia("(prefers-reduced-motion: reduce)").matches) {{
  const seen = new IntersectionObserver(all => all.forEach(e => e.isIntersecting ? e.target.play().catch(() => {{}}) : e.target.pause()), {{ threshold: 0.4 }});
  document.querySelectorAll("video.clip").forEach(v => seen.observe(v));
}}
</script>
</body>
</html>
"""


def build(groups):
    OUT.mkdir(exist_ok=True)
    flat = [(group, name, title, lines) for group, pages in groups for name, title, lines in pages]
    names = [name for _, name, _, _ in flat]
    if len(names) != len(set(names)):
        sys.exit("Two pages have the same name in help.txt")
    for old in OUT.glob("*.html"):
        old.unlink()
    for i, (group, name, title, lines) in enumerate(flat):
        pager = ""
        if i:
            pager += f'<a href="{flat[i - 1][1]}.html">← {html.escape(flat[i - 1][2])}</a>'
        if i + 1 < len(flat):
            pager += f'<a class="next" href="{flat[i + 1][1]}.html">{html.escape(flat[i + 1][2])} →</a>'
        page = PAGE.format(title=html.escape(title), group=html.escape(group), menu=menu(groups, name),
                           body=body(lines), pager=pager)
        (OUT / f"{name}.html").write_text(page, encoding="utf-8", newline="\n")
    (OUT / "index.html").write_text(
        '<!DOCTYPE html>\n<meta charset="utf-8">\n<title>Noted help</title>\n'
        f'<meta http-equiv="refresh" content="0; url={names[0]}.html">\n'
        f'<a href="{names[0]}.html">Noted help</a>\n', encoding="utf-8", newline="\n")
    return len(flat)


class Links(HTMLParser):
    def __init__(self):
        super().__init__()
        self.links, self.ids = [], set()

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if attrs.get("id"):
            self.ids.add(attrs["id"])
        for key in ("href", "src", "poster"):
            if attrs.get(key):
                self.links.append(attrs[key])


def check():
    """Every link between the site's own files must lead somewhere. Returns (checked, broken)."""
    pages = {}
    for path in DOCS.rglob("*.html"):
        parser = Links()
        parser.feed(path.read_text(encoding="utf-8"))
        pages[path.resolve()] = parser
    checked, broken = 0, []
    for path, parser in pages.items():
        for link in parser.links:
            if re.match(r"[a-z]+:", link):
                continue
            checked += 1
            file, _, anchor = link.partition("#")
            target = (path.parent / file.split("?")[0]).resolve() if file else path
            if not target.is_file() or (anchor and target in pages and anchor not in pages[target].ids):
                broken.append(f"{path.relative_to(DOCS)} -> {link}")
    return checked, broken


if __name__ == "__main__":
    count = build(read())
    checked, broken = check()
    print(f"{count} help pages, {checked} links checked, {len(broken)} broken")
    for line in broken:
        print("  " + line)
    sys.exit(1 if broken else 0)

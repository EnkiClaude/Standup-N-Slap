#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Converts a Markdown document to a standalone, printable HTML page (for the release zips).

    python3 tools/md_to_html.py in.md out.html

Needs the `markdown` package (pip install markdown). Links to other .md files are pointed at .html.
"""
import re
import sys

import markdown

CSS = """
body { font: 15px/1.5 -apple-system, "Segoe UI", Roboto, Helvetica, Arial, sans-serif; color: #2b211b;
       max-width: 52em; margin: 2em auto; padding: 0 1.2em; }
h1, h2, h3 { color: #5a3d1e; line-height: 1.2; }
h1 { border-bottom: 2px solid #e2a93b; padding-bottom: .2em; }
h2 { margin-top: 1.8em; border-bottom: 1px solid #e8dccb; padding-bottom: .15em; }
table { border-collapse: collapse; margin: .8em 0; width: 100%; font-size: 14px; }
th, td { border: 1px solid #e0d3c0; padding: .35em .6em; text-align: left; vertical-align: top; }
th { background: #f5ecdf; }
code, pre { font-family: Menlo, Consolas, monospace; font-size: 13px; background: #f7f1e8; }
code { padding: .1em .3em; border-radius: 3px; }
pre { padding: .8em; overflow-x: auto; border-radius: 4px; }
pre code { padding: 0; }
a { color: #9a6a1c; }
hr { border: 0; border-top: 1px solid #e8dccb; margin: 2em 0; }
@media print { body { margin: 0; max-width: none; font-size: 12px; } a { color: inherit; } }
"""


LIST_ITEM = re.compile(r"^\s*([-*+]|\d+\.)\s")


def separate_lists(text):
    """GitHub starts a list right after a paragraph line; Python-Markdown needs a blank line first."""
    out, fence = [], False
    for line in text.splitlines():
        if line.lstrip().startswith("```"):
            fence = not fence
        prev = out[-1] if out else ""
        if (not fence and LIST_ITEM.match(line) and prev.strip() and not LIST_ITEM.match(prev)
                and not prev.startswith((" ", "\t", "|"))):
            out.append("")
        out.append(line)
    return "\n".join(out) + "\n"


def main(src, dst):
    text = separate_lists(open(src, encoding="utf-8").read())
    text = re.sub(r"\]\(([^)#:]+)\.md(#[^)]*)?\)", lambda m: f"]({m.group(1)}.html{m.group(2) or ''})", text)
    title = next((line[2:].strip() for line in text.splitlines() if line.startswith("# ")), "Standup-N-Slap")
    body = markdown.markdown(text, extensions=["tables", "fenced_code", "sane_lists"])
    with open(dst, "w", encoding="utf-8") as f:
        f.write(f"<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">\n"
                f"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
                f"<title>{title}</title>\n<style>{CSS}</style></head>\n<body>\n{body}\n</body></html>\n")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])

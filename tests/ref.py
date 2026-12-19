#!/usr/bin/env python3
"""Эталонный однопоточный подсчёт: ref.py FILE... (вывод в формате logstat)."""
import re
import sys
from collections import Counter

LINE = re.compile(
    rb'[^ \t]+[ \t]+[^ \t]+[ \t]+[^ \t]+[ \t]+\[[^\]]*\][ \t]+'
    rb'"((?:\\.|[^"\\])*)"[ \t]+[0-9]+[ \t]+(-|[0-9]+)[ \t]+"((?:\\.|[^"\\])*)"',
    re.S,
)
URL = re.compile(rb"[^ \t]*[ \t]*")

lines = malformed = total = 0
urls, refs = Counter(), Counter()
for path in sys.argv[1:]:
    with open(path, "rb") as f:
        for raw in f:
            line = raw.rstrip(b"\r\n")
            if not line:
                continue
            lines += 1
            m = LINE.match(line)
            if not m:
                malformed += 1
                continue
            req, size, ref = m.groups()
            size = 0 if size == b"-" else int(size)
            p = URL.match(req).end()
            url = req if p == len(req) else re.match(rb"[^ \t]*", req[p:]).group(0)
            urls[url or b"-"] += size
            total += size
            if ref not in (b"", b"-"):
                refs[ref] += 1

out = sys.stdout.buffer
out.write(b"Files processed:   %d\n" % len(sys.argv[1:]))
out.write(b"Lines:             %d\n" % lines)
out.write(b"Malformed lines:   %d\n" % malformed)
out.write(b"Total bytes sent:  %d\n" % total)
for title, c, unit in (
    (b"Top 10 URLs by traffic", urls, b"bytes"),
    (b"Top 10 referers", refs, b"hits "),
):
    out.write(b"\n%s:\n" % title)
    top = sorted(c.items(), key=lambda kv: (-kv[1], kv[0]))[:10]
    if not top:
        out.write(b"  (none)\n")
    for i, (k, v) in enumerate(top, 1):
        out.write(b"%3d. %15d %s  %s\n" % (i, v, unit, k))

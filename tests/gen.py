#!/usr/bin/env python3
"""Генератор тестовых логов в формате combined: gen.py DIR SEED."""
import os
import random
import sys

out_dir, seed = sys.argv[1], int(sys.argv[2])
rnd = random.Random(seed)

urls = ["/"] + ["/page/%d?q=%d" % (i, i * 7) for i in range(400)] + [
    "/static/app.js", "/img/logo.png", "/api/v1/items", "/download/big.iso",
]
refs = ["-"] * 30 + [""] + ["https://site%d.example/path/%d" % (i % 37, i) for i in range(150)] + [
    "https://www.google.com/", "http://yandex.ru/search/?text=a b",
]
methods = ["GET", "POST", "HEAD", "PUT"]


def record():
    host = "%d.%d.%d.%d" % tuple(rnd.randrange(256) for _ in range(4))
    url = rnd.choice(urls[: rnd.choice([5, 50, len(urls)])])
    kind = rnd.random()
    if kind < 0.01:
        request = "-"
    elif kind < 0.02:
        request = 'GET /q?x=\\"quoted\\" HTTP/1.1'
    elif kind < 0.03:
        request = "GARBAGE\\x16\\x03\\x01"
    else:
        request = "%s %s HTTP/1.1" % (rnd.choice(methods), url)
    size = "-" if rnd.random() < 0.05 else str(int(rnd.expovariate(1 / 20000)))
    ref = rnd.choice(refs[: rnd.choice([40, len(refs)])])
    ua = "Mozilla/5.0 (X11; Linux x86_64) test/%d" % rnd.randrange(10)
    return '%s - %s [16/Dec/2026:13:%02d:%02d +0300] "%s" %d %s "%s" "%s"' % (
        host, rnd.choice(["-", "user"]), rnd.randrange(60), rnd.randrange(60),
        request, rnd.choice([200, 200, 304, 404, 500]), size, ref, ua,
    )


def junk():
    return rnd.choice([
        "",
        "garbage line without structure",
        '1.2.3.4 - - [date] "GET / HTTP/1.1" 200',
        '1.2.3.4 - - [date] "GET / HTTP/1.1" 200 abc "-" "ua"',
        '1.2.3.4 - - [unterminated "GET / HTTP/1.1" 200 1 "-" "ua"',
        '1.2.3.4 - - [d] "unterminated request 200 1 "-',
    ])


def write(name, nlines, crlf=False, final_newline=True, long_lines=False):
    lines = []
    for i in range(nlines):
        if rnd.random() < 0.002:
            lines.append(junk())
        elif long_lines and i % 500 == 0:
            lines.append(record().replace("/page/", "/page/" + "L" * 70000 + "/", 1))
        else:
            lines.append(record())
    sep = "\r\n" if crlf else "\n"
    data = sep.join(lines) + (sep if final_newline else "")
    with open(os.path.join(out_dir, name), "w", newline="") as f:
        f.write(data)


os.makedirs(out_dir, exist_ok=True)
write("access.log", 250000, long_lines=True)
write("access.log.1", 20000, crlf=True)
write("access.log.2", 3000, final_newline=False)
write("other.log", 1)
open(os.path.join(out_dir, "empty.log"), "w").close()

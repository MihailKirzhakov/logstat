#!/bin/sh
set -u

BIN=$(realpath "${1:-build/logstat}")
HERE=$(cd "$(dirname "$0")" && pwd)
TMP=$(mktemp -d /tmp/logstat-test.XXXXXX)
FAILS=0

cleanup() {
    chmod -R u+rwx "$TMP" 2>/dev/null
    rm -rf "$TMP"
}
trap cleanup EXIT

ok()   { echo "ok   - $1"; }
fail() { echo "FAIL - $1"; FAILS=$((FAILS + 1)); }

# expect DESC CODE PATTERN CMD... — код выхода и подстрока в stderr
expect() {
    desc=$1 want=$2 pattern=$3
    shift 3
    "$@" >"$TMP/out" 2>"$TMP/err"
    code=$?
    if [ "$code" -eq "$want" ] && grep -q -- "$pattern" "$TMP/err"; then
        ok "$desc (exit $code)"
    else
        fail "$desc: exit $code (want $want), stderr: $(cat "$TMP/err")"
    fi
}

python3 -I "$HERE/gen.py" "$TMP/logs" 42 || exit 1
python3 -I "$HERE/ref.py" "$TMP"/logs/* >"$TMP/want" || exit 1
echo "# data: $(du -sh "$TMP/logs" | cut -f1), $(cat "$TMP"/logs/* | wc -l) lines"

for t in 1 2 3 8 64; do
    if "$BIN" "$TMP/logs" "$t" >"$TMP/got" 2>"$TMP/err" && cmp -s "$TMP/want" "$TMP/got"; then
        ok "statistics match reference, $t threads"
    else
        fail "statistics differ, $t threads: $(cat "$TMP/err")"
        diff "$TMP/want" "$TMP/got" | head -20
    fi
done

mkdir "$TMP/extra" && cp "$TMP/logs/access.log.2" "$TMP/extra/"
mkdir "$TMP/extra/subdir" "$TMP/extra/.hidden.log.d"
cp "$TMP/logs/access.log.1" "$TMP/extra/subdir/"
cp "$TMP/logs/access.log.1" "$TMP/extra/.hidden.log"
mkfifo "$TMP/extra/fifo"
python3 -I "$HERE/ref.py" "$TMP/extra/access.log.2" >"$TMP/want"
if "$BIN" "$TMP/extra" 4 >"$TMP/got" 2>"$TMP/err" && cmp -s "$TMP/want" "$TMP/got"; then
    ok "subdirs, hidden files and fifos are skipped"
else
    fail "skip non-log entries: $(cat "$TMP/err")"
fi

mkdir "$TMP/empty"
expect "empty directory" 0 "no readable log files" "$BIN" "$TMP/empty" 4
if grep -q "^Total bytes sent:  0$" "$TMP/out" && grep -q "(none)" "$TMP/out"; then
    ok "empty directory prints zero statistics"
else
    fail "empty directory output: $(cat "$TMP/out")"
fi

expect "missing directory" 1 "No such file or directory" "$BIN" "$TMP/nope" 2
expect "file instead of directory" 1 "Not a directory" "$BIN" "$TMP/logs/other.log" 2

if [ "$(id -u)" -eq 0 ]; then
    echo "skip - permission tests (running as root)"
else
    mkdir "$TMP/noperm" && chmod 000 "$TMP/noperm"
    expect "unreadable directory" 1 "Permission denied" "$BIN" "$TMP/noperm" 2

    mkdir "$TMP/partial"
    cp "$TMP/logs/access.log.1" "$TMP/logs/access.log.2" "$TMP/partial/"
    chmod 000 "$TMP/partial/access.log.1"
    python3 -I "$HERE/ref.py" "$TMP/partial/access.log.2" >"$TMP/want"
    expect "unreadable file is reported" 1 "access.log.1: Permission denied" \
        "$BIN" "$TMP/partial" 4
    if cmp -s "$TMP/want" "$TMP/out"; then
        ok "statistics of readable files are still printed"
    else
        fail "partial statistics differ"
    fi
fi

expect "no arguments" 2 "usage" "$BIN"
expect "zero threads" 2 "invalid thread count" "$BIN" "$TMP/logs" 0
expect "negative threads" 2 "invalid thread count" "$BIN" "$TMP/logs" -3
expect "non-numeric threads" 2 "invalid thread count" "$BIN" "$TMP/logs" 4x
expect "too many threads" 2 "invalid thread count" "$BIN" "$TMP/logs" 100000

if [ "$FAILS" -eq 0 ]; then
    echo "all tests passed"
else
    echo "$FAILS test(s) failed"
fi
[ "$FAILS" -eq 0 ]

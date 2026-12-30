#!/usr/bin/env bash
# Generic privacy (PII) and forbidden binary blob checker.
# Contains NO real personal identifiers. For extra private terms, place them
# one per line in .privacy-denylist.local (gitignored) or set EXTRA_DENYLIST_FILE.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="${1:-$(cd "$SCRIPT_DIR/.." && pwd)}"

if [ ! -d "$ROOT_DIR" ]; then
    echo "ERROR: Directory not found: $ROOT_DIR" >&2
    exit 2
fi

ROOT_REAL="$(realpath "$ROOT_DIR")"
SELF_REAL="$(realpath "$0")"

DENYLIST_FILE="${EXTRA_DENYLIST_FILE:-}"
if [ -z "$DENYLIST_FILE" ] && [ -f "$ROOT_REAL/.privacy-denylist.local" ]; then
    DENYLIST_FILE="$ROOT_REAL/.privacy-denylist.local"
fi
DENYLIST_REAL=""
if [ -n "$DENYLIST_FILE" ] && [ -f "$DENYLIST_FILE" ]; then
    DENYLIST_REAL="$(realpath "$DENYLIST_FILE")"
fi

VIOLATIONS=0

# 1) Forbidden binary/archive extensions and filenames
echo "=== [1/4] Forbidden file name / extension check ==="
while IFS= read -r -d '' f; do
    rel="${f#"$ROOT_REAL"/}"
    base="$(basename "$f")"
    case "$rel" in
        *.ko|*.o|*.bin|*.img|*.asm|*.zip|*.tgz|*.tar.gz|*.pcap|*/test_ghs|*/test_vdsl2|test_ghs|test_vdsl2)
            echo "FAIL [EXTENSION]: $rel"
            VIOLATIONS=$((VIOLATIONS + 1))
            ;;
    esac
    case "$base" in
        tc3162_dmt.ko|ecnt-dmt-612|ecnt-dmt-612.*)
            echo "FAIL [FORBIDDEN_NAME]: $rel"
            VIOLATIONS=$((VIOLATIONS + 1))
            ;;
    esac
    case "$rel" in
        ecnt-dmt-612/*|*/ecnt-dmt-612/*)
            echo "FAIL [FORBIDDEN_DIR]: $rel"
            VIOLATIONS=$((VIOLATIONS + 1))
            ;;
    esac
done < <(find "$ROOT_REAL" -path "$ROOT_REAL/.git" -prune -o -type f -print0)

# 2) ELF magic (\x7fELF) check
echo "=== [2/4] ELF magic check ==="
while IFS= read -r -d '' f; do
    rel="${f#"$ROOT_REAL"/}"
    magic="$(LC_ALL=C dd if="$f" bs=4 count=1 2>/dev/null | od -An -tx1 | tr -d ' \n' || true)"
    if [ "$magic" = "7f454c46" ]; then
        echo "FAIL [ELF]: $rel"
        VIOLATIONS=$((VIOLATIONS + 1))
    fi
done < <(find "$ROOT_REAL" -path "$ROOT_REAL/.git" -prune -o -type f -print0)

# 3) Generic PII patterns (no real personal values embedded)
echo "=== [3/4] Generic PII pattern check ==="
GENERIC_REGEX='(/home/[A-Za-z0-9._-]+|C:\\Users\\|C:/Users/|BEGIN [A-Z ]*PRIVATE KEY|AAAAC3Nza|@gmail\.com|@hotmail\.com|@yahoo\.com|@outlook\.com|(^|[^0-9])192\.168\.1\.([2-9]|[1-9][0-9]|1[0-9]{2}|2[0-4][0-9]|25[0-4])([^0-9]|$)|(^|[^0-9])100\.(6[4-9]|[7-9][0-9]|1[01][0-9]|12[0-7])\.[0-9]{1,3}\.[0-9]{1,3}([^0-9]|$)|id_ed25519|id_rsa)'
MAC_REGEX='(^|[^0-9a-fA-F:])([0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}([^0-9a-fA-F:]|$)'

while IFS= read -r -d '' f; do
    f_real="$(realpath "$f")"
    if [ "$f_real" = "$SELF_REAL" ] || { [ -n "$DENYLIST_REAL" ] && [ "$f_real" = "$DENYLIST_REAL" ]; }; then
        continue
    fi
    rel="${f#"$ROOT_REAL"/}"

    # Generic patterns
    hits="$(grep -niIE "$GENERIC_REGEX" "$f" 2>/dev/null || true)"
    if [ -n "$hits" ]; then
        while IFS= read -r line; do
            echo "FAIL [PII]: $rel:$line"
            VIOLATIONS=$((VIOLATIONS + 1))
        done <<< "$hits"
    fi

    # MAC addresses excluding 00:00:00:00:00:00 and ff:ff:ff:ff:ff:ff
    mac_hits="$(grep -niIE "$MAC_REGEX" "$f" 2>/dev/null || true)"
    if [ -n "$mac_hits" ]; then
        while IFS= read -r line; do
            non_trivial="$(printf '%s\n' "$line" | grep -oiE '([0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}' | grep -viE '^(00:00:00:00:00:00|ff:ff:ff:ff:ff:ff)$' || true)"
            if [ -n "$non_trivial" ]; then
                echo "FAIL [MAC]: $rel:$line"
                VIOLATIONS=$((VIOLATIONS + 1))
            fi
        done <<< "$mac_hits"
    fi
done < <(find "$ROOT_REAL" -path "$ROOT_REAL/.git" -prune -o -type f -print0)

# 4) Optional local denylist (.privacy-denylist.local or EXTRA_DENYLIST_FILE)
echo "=== [4/4] Optional local denylist check ==="
if [ -n "$DENYLIST_REAL" ]; then
    CLEAN_LIST="$(mktemp)"
    trap 'rm -f "$CLEAN_LIST"' EXIT
    grep -vE '^[[:space:]]*(#|$)' "$DENYLIST_REAL" > "$CLEAN_LIST" || true
    if [ -s "$CLEAN_LIST" ]; then
        echo "Using local denylist: $DENYLIST_FILE ($(wc -l < "$CLEAN_LIST") entries)"
        while IFS= read -r -d '' f; do
            f_real="$(realpath "$f")"
            if [ "$f_real" = "$SELF_REAL" ] || [ "$f_real" = "$DENYLIST_REAL" ]; then
                continue
            fi
            rel="${f#"$ROOT_REAL"/}"
            dhits="$(grep -niIFf "$CLEAN_LIST" "$f" 2>/dev/null || true)"
            if [ -n "$dhits" ]; then
                while IFS= read -r line; do
                    echo "FAIL [DENYLIST]: $rel:$line"
                    VIOLATIONS=$((VIOLATIONS + 1))
                done <<< "$dhits"
            fi
        done < <(find "$ROOT_REAL" -path "$ROOT_REAL/.git" -prune -o -type f -print0)
    else
        echo "Local denylist is empty (skipped)."
    fi
else
    echo "No local denylist configured (optional: .privacy-denylist.local or EXTRA_DENYLIST_FILE)."
fi

if [ "$VIOLATIONS" -eq 0 ]; then
    echo "PASS: 0 violations found ($ROOT_REAL)."
    exit 0
else
    echo "FAIL: Total $VIOLATIONS violation(s) found!" >&2
    exit 1
fi

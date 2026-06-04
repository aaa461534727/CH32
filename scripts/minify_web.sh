#!/bin/bash
# minify_web.sh - Simple HTML/CSS/JS minifier for embedded web pages
# Removes comments, excessive whitespace, and blank lines

SRC_DIR="$1"
DST_DIR="$2"
HTML_INCLUDE_LIST="$3"

if [ -z "$SRC_DIR" ] || [ -z "$DST_DIR" ]; then
    echo "Usage: $0 <src_dir> <dst_dir>"
    exit 1
fi

mkdir -p "$DST_DIR"
rm -f "$DST_DIR"/*

copy_and_minify_html() {
    local f="$1"
    local name
    name=$(basename "$f")
    sed -e 's/<!--.*-->//g' \
        -e 's/^[[:space:]]*//' \
        -e 's/[[:space:]]*$//' \
        -e '/^$/d' \
        -e 's/>[[:space:]]\+</></g' \
        "$f" | tr -s ' ' > "$DST_DIR/$name"
    echo "  Minified $name"
}

# Process HTML files
if [ -n "$HTML_INCLUDE_LIST" ]; then
    for name in $HTML_INCLUDE_LIST; do
        f="$SRC_DIR/$name"
        [ -f "$f" ] || continue
        copy_and_minify_html "$f"
    done
else
    for f in "$SRC_DIR"/*.html; do
        [ -f "$f" ] || continue
        copy_and_minify_html "$f"
    done
fi

# Process CSS files
for f in "$SRC_DIR"/*.css; do
    [ -f "$f" ] || continue
    name=$(basename "$f")
    # Remove CSS comments, multiple spaces, newlines
    sed -e 's|/\*[^*]*\*\+\([^/*][^*]*\*\+\)*/||g' \
        -e 's/^[[:space:]]*//' \
        -e 's/[[:space:]]*$//' \
        -e '/^$/d' \
        "$f" | tr -d '\n' | tr -s ' ' > "$DST_DIR/$name"
    echo "  Minified $name"
done

# Process JS files
for f in "$SRC_DIR"/*.js; do
    [ -f "$f" ] || continue
    name=$(basename "$f")
    # Remove single-line JS comments, multiple spaces, blank lines
    sed -e 's|//.*$||g' \
        -e 's/^[[:space:]]*//' \
        -e 's/[[:space:]]*$//' \
        -e '/^$/d' \
        "$f" | tr -d '\n' | tr -s ' ' > "$DST_DIR/$name"
    echo "  Minified $name"
done

# Copy JSON files as-is (already compact)
for f in "$SRC_DIR"/*.json; do
    [ -f "$f" ] || continue
    name=$(basename "$f")
    cp "$f" "$DST_DIR/$name"
done

echo "Minification complete."

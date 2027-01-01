#!/bin/sh
# Folder to be copied to the storage of the reader: tools/package.sh <build folder> <target>
set -eu
cd "$(dirname "$0")/.."
own="$2/applications/postoj"
mkdir -p "$own"
cp assets/Postoj.app "$2/applications/Postoj.app"
cp "$1/postoj" assets/icon.bmp assets/icon_f.bmp assets/cacert.pem LICENSE THIRD-PARTY-LICENSES "$own/"
# The reader lists every file of these types as a book, also from the folder applications.
books=$(find "$2/applications" -type f | grep -iE '\.(txt|epub|pdf|fb2|html?|zip|tar|gz|md|rtf|docx?|mobi|prc|azw3?|djvu?|chm|cb[rz]|tcr|acsm)$' || true)
if [ -n "$books" ]; then
    echo "error: these would be shown among the books: $books" >&2
    exit 1
fi
chmod 755 "$2/applications/Postoj.app" "$own/postoj"

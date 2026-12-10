#!/bin/bash
set -euo pipefail

cd "$(dirname "$0")"
mapfile -t catalogs < <(find translations -maxdepth 1 -type f -name '*.ts' -print | sort)
if ((${#catalogs[@]} == 0)); then
    echo "No helper translation catalogs found in translations/" >&2
    exit 1
fi
lupdate main.cpp configdialog.cpp configdialog.h -no-obsolete -ts "${catalogs[@]}"
echo "Updated helper translation catalogs."

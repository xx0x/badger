#!/usr/bin/env bash
# Rebuild the full manual PDF from markdown (requires pandoc + weasyprint).
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root/manuals"

pandoc badger-full-manual-en.md -s \
  --metadata pagetitle=badger-full-manual-en \
  --css ../utils/markdown-to-pdf/style.css \
  --pdf-engine=weasyprint \
  -o badger-full-manual-en.pdf

echo "Built $root/manuals/badger-full-manual-en.pdf"

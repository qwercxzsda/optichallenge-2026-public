#!/bin/sh
# Rasterize the print-quality export from Microsoft PowerPoint. No redrawing.
set -eu
cd "$(dirname "$0")"
slides=../../reports/algorithm-figures.pdf
page=0
for diagram in slice trace cover slabs interval-sweep overhang reverse-lookup \
    nfp-table packed-nfp before-exit after-exit blocker-count counter-planes \
    diagonal-scan crane-cycle alns target-bay compactness
do
    page=$((page + 1))
    pdftoppm -f "$page" -l "$page" -singlefile -r 144 -png "$slides" "$diagram"
done
# The remaining four PNGs are original embedded figures from the shorter presentation.

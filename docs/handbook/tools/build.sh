#!/usr/bin/env bash
# Build the definitive handbook without writing LaTeX intermediates beside the
# sources. All outputs go to logs/handbook/.
set -euo pipefail
cd "$(dirname "$0")/.."
out_dir="$(realpath ../..)/logs/handbook"
mkdir -p "$out_dir"
for pass in 1 2; do
    pdflatex -interaction=nonstopmode -halt-on-error \
        -output-directory="$out_dir" main.tex >"$out_dir/pass${pass}.stdout" 2>&1 \
        || { tail -40 "$out_dir/pass${pass}.stdout" >&2; exit 1; }
done
echo "Handbook built: $out_dir/main.pdf"

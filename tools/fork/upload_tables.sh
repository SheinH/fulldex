#!/usr/bin/env bash
# Run once on your own PC, and again when the layout or the table tools change.
# Makes SoulSilver and HeartGold's tables (addresses only, no game code) from your ROM and puts
# them in a draft release of your fork, for .github/workflows/fork-release.yml. The ROM stays here.
#
#   tools/fork/upload_tables.sh your-soulsilver-us.nds [owner/repo]
set -euo pipefail
ROM="${1:?usage: tools/fork/upload_tables.sh your-soulsilver-us.nds [owner/repo]}"
[ "$(dd if="$ROM" bs=1 skip=12 count=4 2>/dev/null)" = IPGE ] ||
    { echo "error: $ROM is not Pokemon SoulSilver (US, game code IPGE)" >&2; exit 1; }
ROM="$(cd "$(dirname "$ROM")" && pwd)/$(basename "$ROM")"
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
REPO="${2:-$(git remote get-url origin | sed -E 's#^.*github\.com[:/]##; s#\.git$##')}"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
python3 tools/recomp.py --rom "$ROM" --layout layouts/soulsilver-us.json melonDS/src "$WORK/gen"
python3 tools/apps.py --layout layouts/soulsilver-us.json "$WORK/gen"
python3 tools/soulsilver/tables_only.py "$WORK/gen" "$WORK/build-gen-tables"
tar -czf "$WORK/tables.tar.gz" -C "$WORK" build-gen-tables

gh release view build-inputs -R "$REPO" >/dev/null 2>&1 ||
    gh release create build-inputs -R "$REPO" --draft --title "Build inputs" \
        --notes "SoulSilver and HeartGold's tables (addresses only) for the fork release workflow. Keep as a draft."
gh release upload build-inputs -R "$REPO" "$WORK/tables.tar.gz" --clobber
echo "Uploaded. Now run: gh workflow run fork-release.yml -R $REPO"

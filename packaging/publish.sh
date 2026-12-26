#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Input: one stable tag from a tested checkout, with GH_TOKEN in Actions.
# Output: a GitHub release with both scripts, or failure before promotion.
set -euo pipefail
cd "$(dirname "$0")/.."
make -s check-version
version=$(<VERSION)
tag="v$version"
if [[ $# != 1 || $1 != "$tag" ]]; then
    echo "Expected stable tag $tag matching VERSION." >&2
    exit 1
fi

# A delayed run for an older tag must never move the permanent links back.
published=$(gh api --paginate 'repos/{owner}/{repo}/releases?per_page=100' \
    --jq '.[] | select(.draft == false and .prerelease == false) | .tag_name')
while read -r previous; do
    [[ $previous =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]] || continue
    if dpkg --compare-versions "${previous#v}" ge "$version"; then
        echo "Stable release $previous already exists at or above $tag." >&2
        exit 1
    fi
done <<< "$published"

notes=$(mktemp)
trap 'rm -f -- "$notes"' EXIT
awk -v heading="## $version" '
    /^## / { active = ($0 == heading); next }
    active { print }
' CHANGELOG.md > "$notes"
grep -q '[^[:space:]]' "$notes" || { echo "Missing notes for $tag." >&2; exit 1; }

# With file arguments gh stages both assets on a draft before publishing.
gh release create "$tag" --verify-tag --latest --title "KTileLock $tag" \
    --notes-file "$notes" install.sh uninstall.sh

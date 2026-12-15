#!/bin/bash
#
# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

# Downloads the publicly available corpora into data_downloads/.
#
# Currently only Universal NER (UNER) v2, https://github.com/UniversalNER,
# where every corpus lives in its own UNER_* repository. Each one is cloned
# into data_downloads/UNER/<repository name>.
#
# Everything is first downloaded into data_downloads.tmp/, which is renamed
# to data_downloads/ only once all downloads have succeeded, so a failed run
# never leaves behind a data_downloads/ that looks complete.

set -euo pipefail

TARGET=data_downloads
TMP="$TARGET.tmp"

UNER_ORG=UniversalNER

# Used only when the list cannot be obtained from the GitHub API.
UNER_FALLBACK_REPOS="
UNER_Cebuano-GJA
UNER_Chinese-GSD
UNER_Chinese-GSDSIMP
UNER_Chinese-PUD
UNER_Croatian-SET
UNER_Czech-PUD
UNER_English-EWT
UNER_English-PUD
UNER_German-PUD
UNER_Greek_GDT
UNER_Hebrew-HTB
UNER_Indonesian-CSUI
UNER_Indonesian-GSD
UNER_Indonesian-PUD
UNER_Japanese-PUD
UNER_Korean-PUD
UNER_Maghrebi_Arabic_French-Arabizi
UNER_Norwegian-NDT
UNER_Portuguese-Bosque
UNER_Portuguese-PUD
UNER_Romanian-LegalNERo
UNER_Russian-PUD
UNER_Slovak-SNK
UNER_Slovenian_SSJ
UNER_Swedish-Lines
UNER_Swedish-PUD
UNER_Swedish-Talbanken
UNER_Tagalog-TRG
UNER_Tagalog-Ugnayan
"

if [ -e "$TARGET" ]; then
  echo "$TARGET already exists, remove it first to download again." >&2
  exit 1
fi

# List the UNER_* repositories of the organization using the GitHub API.
uner_repos() {
  local page=1 json names all=""
  while :; do
    json=$(curl -fsSL "https://api.github.com/orgs/$UNER_ORG/repos?per_page=100&page=$page") || return 1
    names=$(printf "%s" "$json" | grep -o '"name": *"UNER_[^"]*"' | sed 's/.*"\(UNER_[^"]*\)"$/\1/' || true)
    [ -z "$names" ] && break
    all="$all$names"$'\n'
    page=$((page + 1))
  done
  [ -n "$all" ] && printf "%s" "$all" | sort -u
}

if ! repos=$(uner_repos); then
  echo "Could not list $UNER_ORG repositories using the GitHub API, using the built-in list." >&2
  repos=$(printf "%s" "$UNER_FALLBACK_REPOS" | sed '/^$/d')
fi

rm -rf "$TMP"
mkdir -p "$TMP/UNER"

for repo in $repos; do
  echo "Downloading $repo" >&2
  git clone --quiet --depth 1 "https://github.com/$UNER_ORG/$repo" "$TMP/UNER/$repo"
  echo "$repo $(git -C "$TMP/UNER/$repo" rev-parse HEAD)" >> "$TMP/UNER/VERSIONS"
done

# Licensing: publicly available does not mean freely licensed. Every UNER
# corpus has its own license, so record what each one says and warn.
licensing="$TMP/UNER/LICENSING.txt"
cat > "$licensing" <<EOF
LICENSING OF THE UNER CORPORA
=============================

Publicly available does not mean freely licensed. Every UNER corpus has its
own license, given in its LICENSE.txt (or, when missing, by the Universal
Dependencies treebank it was annotated on; see https://github.com/UniversalDependencies).
Most are CC BY-SA (ShareAlike), some are CC BY-NC-SA (NonCommercial).
Check the licenses of the corpora you use before using or distributing the
data or models trained on it, especially for any commercial use.

Known exception: UNER_Greek_GDT has no LICENSE.txt; its source treebank
UD_Greek-GDT is CC BY-NC-SA 3.0 (NonCommercial).

Automatic check of each corpus' LICENSE.txt at download time:

EOF
for repo in $repos; do
  dir="$TMP/UNER/$repo"
  license=$(find "$dir" -maxdepth 1 -type f -iname 'licen[cs]e*' -print -quit)
  if [ -z "$license" ]; then
    flag="NO LICENSE FILE - see the source UD treebank"
  else
    flag=$(grep -m1 -oiE 'attribution[-a-z ]*[0-9.]+|CC BY[-A-Z]* [0-9.]+' "$license" || true)
    flag="${flag:-license not recognized}"
    if grep -qiE 'noncommercial|non-commercial|by-nc' "$license"; then flag="NONCOMMERCIAL: $flag"; fi
    if grep -qiE 'noderivatives|no derivatives|-nd' "$license"; then flag="NODERIVATIVES: $flag"; fi
  fi
  printf "%-40s %s\n" "$repo" "$flag" >> "$licensing"
done

mv "$TMP" "$TARGET"
echo "Downloaded $(echo "$repos" | wc -l) UNER corpora into $TARGET/UNER." >&2

echo >&2
echo "WARNING: the UNER corpora are publicly available, but not all freely licensed." >&2
echo "Corpora that need attention (details in $TARGET/UNER/LICENSING.txt):" >&2
grep -E 'NONCOMMERCIAL|NODERIVATIVES|NO LICENSE|not recognized' "$TARGET/UNER/LICENSING.txt" | sed 's/^/  /' >&2 || true

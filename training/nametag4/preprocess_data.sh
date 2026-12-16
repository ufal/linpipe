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

# Preprocesses the corpora from data_downloads/ and data_licensed/ into
# data_preprocessed/, in formats readable by LinPipe.
#
# Everything is first written into data_preprocessed.tmp/, which is renamed
# to data_preprocessed/ only once all preprocessing has succeeded, so a failed
# run never leaves behind a data_preprocessed/ that looks complete.

set -euo pipefail

DOWNLOADS=data_downloads
LICENSED=data_licensed
TARGET=data_preprocessed
TMP="$TARGET.tmp"

if [ -e "$TARGET" ]; then
  echo "$TARGET already exists, remove it first to preprocess again." >&2
  exit 1
fi

# The downloaded corpora are required; create them with download_data.sh
# (or `make download`).
if [ ! -d "$DOWNLOADS" ]; then
  echo "$DOWNLOADS/ does not exist, create it first with download_data.sh (or \`make download\`)." >&2
  exit 1
fi

# The privately licensed corpora are optional: they are copied or symlinked
# into data_licensed/ manually, and not everyone has them. Without them,
# only the downloaded corpora are preprocessed.
if [ -d "$LICENSED" ]; then
  HAVE_LICENSED=1
else
  HAVE_LICENSED=0
  echo "WARNING: $LICENSED/ does not exist, preprocessing only the corpora in $DOWNLOADS/." >&2
  echo "         To include the privately licensed corpora, copy or symlink them into $LICENSED/." >&2
fi

rm -rf "$TMP"
mkdir -p "$TMP"

# Universal NER (UNER) corpora: data_downloads/UNER/UNER_<Language>-<Treebank>/
# into data_preprocessed/<language>-UNER_<Language>-<Treebank>-uner/.
if [ -d "$DOWNLOADS/UNER" ]; then
  python3 scripts/preprocess_uner.py --target_dir="$TMP" "$DOWNLOADS"/UNER/UNER_*/
else
  echo "WARNING: $DOWNLOADS/UNER/ does not exist, skipping the UNER corpora." >&2
fi

if [ "$HAVE_LICENSED" = 1 ]; then
  # Czech Named Entity Corpus 2.0: data_licensed/cnec/Czech_Named_Entity_Corpus_2.0/
  # into data_preprocessed/czech-CNEC2.0-conll/.
  if [ -d "$LICENSED/cnec/Czech_Named_Entity_Corpus_2.0" ]; then
    python3 scripts/preprocess_cnec2.0.py --target_dir="$TMP" "$LICENSED/cnec/Czech_Named_Entity_Corpus_2.0"
  else
    echo "WARNING: $LICENSED/cnec/Czech_Named_Entity_Corpus_2.0/ does not exist, skipping CNEC 2.0." >&2
  fi
fi

mv "$TMP" "$TARGET"
echo "Preprocessed data written into $TARGET/." >&2

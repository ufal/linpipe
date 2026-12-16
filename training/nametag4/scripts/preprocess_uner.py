#!/usr/bin/env python3
#
# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Preprocess Universal NER (UNER) corpora into the LinPipe CoNLL format.

Every UNER corpus (https://github.com/UniversalNER) is a directory with
`<lang>_<treebank>-ud-{train,dev,test}.iob2` files in a 5-column format:

    ID  FORM  NER-LABEL  SECOND-ANNOTATOR-LABEL  ANNOTATOR

Each corpus is converted into `<target_dir>/<language>-UNER_<Language>-<Treebank>-uner/`
with `{train,dev,test}.conll` files, containing the form and the NER label in
the BIO (IOB2) encoding separated by a tab, one token per line and an empty
line after every sentence. The lowercased English language name comes first,
so that the preprocessed corpora sort by language; the `UNER_` prefix denotes
the source collection, the `-uner` suffix the UNER tagset (PER, LOC, ORG). The
license file of the corpus is copied alongside the data.

Changes made to the data:
- every `# newdoc` comment is replaced by a `-DOCSTART-<TAB>O` line followed
  by an empty line (unless `--no-docstarts` is given); a file without any
  `# newdoc` starts with a single `-DOCSTART-`, so it forms one document.
  Note that in many UNER corpora, `# newdoc` marks 30-sentence annotation
  batches (`batch-0000`, ...) rather than the original documents;
- all other comments are dropped;
- OTH entities are replaced by O, because OTH is annotated inconsistently and
  is not part of the official UNER tagset (https://aclanthology.org/2024.naacl-long.243/);
- the label `-` (unannotated token) is replaced by O;
- a span starting with I- is changed to start with B-, as the BIO encoding requires;
- Windows line endings and repeated empty lines are normalized;
- irregular corpus names are normalized (UNER_Greek_GDT -> greek-UNER_Greek-GDT-uner).

Corpora with several languages (UNER_Norwegian-NDT has both Bokmål and
Nynorsk) are split into one output corpus per language.
"""

import argparse
import collections
import dataclasses
import os
import re
import shutil
import sys

UNER_COLUMNS = 5
LABEL_COLUMN = 2
ALLOWED_LABELS = {"O"} | {f"{prefix}-{label}" for prefix in "BI" for label in ["PER", "LOC", "ORG", "OTH"]}
REPLACED_BY_O = {"B-OTH", "I-OTH", "-"}
DOCSTART = "-DOCSTART-\tO"

# `<lang>_<treebank>-ud-<split>.iob2`; UNER_Romanian-LegalNERo has a single
# `ro_legalnero.iob2` file without a split, which is used as the test set.
FILENAME_RE = re.compile(r"^(?P<lang>[a-z]+)_(?P<treebank>[a-z0-9]+)(?:-ud-(?P<split>train|dev|test))?\.iob2$")
SPLITS = ["train", "dev", "test"]

# Language names of the codes in corpora with several languages.
LANGUAGE_VARIANTS = {"nob": "Norwegian_Bokmaal", "nno": "Norwegian_Nynorsk"}


@dataclasses.dataclass
class Statistics:
    documents: int = 0
    sentences: int = 0
    tokens: int = 0
    entities: int = 0
    replaced: collections.Counter = dataclasses.field(default_factory=collections.Counter)
    i_to_b: int = 0


def corpus_name(directory: str) -> str:
    """Return `Language-Treebank` for a `UNER_Language-Treebank` directory."""
    name = os.path.basename(os.path.normpath(directory)).removeprefix("UNER_")
    if "-" not in name:  # irregular names such as UNER_Greek_GDT
        name = "-".join(name.rsplit("_", 1))
    return name


def convert(source: str, target: str, docstarts: bool) -> Statistics:
    """Convert one UNER .iob2 file to a LinPipe .conll file."""
    stats = Statistics()
    with open(source, "r", encoding="utf-8", newline="") as source_file, \
         open(target, "w", encoding="utf-8", newline="\n") as target_file:
        sentence, previous = [], "O"

        def end_sentence():
            nonlocal sentence, previous
            if sentence:
                print(*sentence, sep="\n", end="\n\n", file=target_file)
                stats.sentences += 1
            sentence, previous = [], "O"

        def start_document():
            end_sentence()
            print(DOCSTART, end="\n\n", file=target_file)
            stats.documents += 1

        for number, line in enumerate(source_file, start=1):
            line = line.rstrip("\r\n")
            if line.startswith("#"):
                if docstarts and line.startswith("# newdoc"):
                    start_document()
                continue
            if not line.strip():
                end_sentence()
                continue
            if docstarts and not stats.documents:  # a file without any `# newdoc`
                start_document()

            columns = line.split("\t")
            if len(columns) != UNER_COLUMNS:
                raise ValueError(f"{source}:{number}: expected {UNER_COLUMNS} columns, got {len(columns)}: {line!r}")
            form, label = columns[1], columns[LABEL_COLUMN]
            if label not in ALLOWED_LABELS | REPLACED_BY_O:
                raise ValueError(f"{source}:{number}: unknown label {label!r}")

            if label in REPLACED_BY_O:
                stats.replaced[label] += 1
                label = "O"
            if label.startswith("I-") and previous[2:] != label[2:]:
                stats.i_to_b += 1
                label = "B-" + label[2:]
            stats.entities += label.startswith("B-")
            stats.tokens += 1

            sentence.append(f"{form}\t{label}")
            previous = label
        end_sentence()
    return stats


def preprocess_corpus(directory: str, target_dir: str, docstarts: bool) -> None:
    """Preprocess one UNER corpus directory into one or more output corpora."""
    name = corpus_name(directory)
    language, treebank = name.split("-", 1)

    # Find the files and group them by language.
    files = collections.defaultdict(dict)
    for filename in sorted(os.listdir(directory)):
        if not filename.endswith(".iob2"):
            continue
        match = FILENAME_RE.match(filename)
        if not match:
            raise ValueError(f"Unexpected UNER file name {os.path.join(directory, filename)}")
        split = match["split"] or "test"
        if not match["split"]:
            print(f"UNER_{name}: {filename} has no split in its name, using it as the test set", file=sys.stderr)
        if split in files[match["lang"]]:
            raise ValueError(f"UNER_{name}: two {split} files for language {match['lang']}")
        files[match["lang"]][split] = filename
    if not files:
        raise ValueError(f"No .iob2 files found in {directory}")

    for lang, splits in sorted(files.items()):
        if len(files) > 1:
            corpus_language = LANGUAGE_VARIANTS.get(lang, f"{language}_{lang}")
            corpus = f"UNER_{corpus_language}-{treebank}"
        else:
            corpus_language, corpus = language, f"UNER_{name}"
        output_name = f"{corpus_language.lower()}-{corpus}-uner"
        output_dir = os.path.join(target_dir, output_name)
        os.makedirs(output_dir)

        for split in SPLITS:
            if split not in splits:
                continue
            stats = convert(os.path.join(directory, splits[split]), os.path.join(output_dir, f"{split}.conll"), docstarts)
            changes = [f"{label} -> O: {count}" for label, count in sorted(stats.replaced.items())]
            changes += [f"I- -> B-: {stats.i_to_b}"] if stats.i_to_b else []
            print(f"{output_name}/{split}.conll: {stats.documents} documents, {stats.sentences} sentences,"
                  f" {stats.tokens} tokens, {stats.entities} entities" + (f" ({', '.join(changes)})" if changes else ""),
                  file=sys.stderr)

        for filename in os.listdir(directory):
            if filename.lower().startswith(("license", "licence")):
                shutil.copy(os.path.join(directory, filename), output_dir)


def main(argv: list[str] | None = None) -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("corpora", nargs="+", type=str, help="UNER corpus directories, e.g., data_downloads/UNER/UNER_English-EWT.")
    parser.add_argument("--target_dir", required=True, type=str, help="Directory to write the preprocessed corpora into.")
    parser.add_argument("--docstarts", default=True, action=argparse.BooleanOptionalAction,
                        help="Mark document starts with -DOCSTART- (default: %(default)s).")
    args = parser.parse_args(argv)

    for directory in args.corpora:
        preprocess_corpus(directory, args.target_dir, args.docstarts)


if __name__ == "__main__":
    main()

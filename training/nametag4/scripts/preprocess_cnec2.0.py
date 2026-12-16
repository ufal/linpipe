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
"""Preprocess the Czech Named Entity Corpus 2.0 into the LinPipe CoNLL format.

The Czech Named Entity Corpus 2.0 (CNEC 2.0, https://ufal.mff.cuni.cz/cnec/cnec2.0)
is distributed in the legacy Treex XML format, in the files
`named_ent_{train,dtest,etest}.treex` (optionally gzipped), which are searched
for anywhere in the given corpus directory.

The corpus is converted into `<target_dir>/czech-CNEC2.0-conll/` with
`{train,dev,test}.conll` files, containing the form and the NER label in the
BIO (IOB2) encoding separated by a tab, one token per line and an empty line
after every sentence. The lowercased English language name comes first, so
that the preprocessed corpora sort by language; the `-conll` suffix denotes
the CoNLL-2003 tagset (PER, ORG, LOC, MISC). License and README files from the
top of the corpus directory are copied alongside the data.

This replaces the NameTag 3 pipeline
    cnec2.0_treex2conll2003_nested.pl | tr " " "\\t" | sed "s/^\\s*$//" | cut -f 1,5
      | map_cnec2.0_labels_to_conll.py | iob_to_iob2.py
and performs the same three steps:

1. Read the tokens and the nested named entities from the Treex files;
   for comparability with earlier publications, entities of types outside
   CLASSES (such as `lower`) are ignored, while the entities nested in them are
   kept (see the comment at CLASSES).
2. Flatten the nested entities and map the CNEC 2.0 types to CoNLL-2003: every
   token gets the type of the outermost entity containing it, mapped by MAP;
   types in UNMAPPED (times, numbers, addresses, ...) become O, together with
   any entities nested in them.
3. Encode the entities in BIO (IOB2), i.e., every entity starts with B-.

Unlike the original pipeline, it parses the XML properly, so it also handles
XML escapes (`&amp;` is output as `&`), forms containing spaces, tokens listed
out of word order, and sentences without any entity.

Every file starts with a `-DOCSTART-<TAB>O` line followed by an empty line
(unless `--no-docstarts` is given): CNEC 2.0 has no document boundaries, so
each file forms one document, as in the other preprocessed corpora.
"""

import argparse
import collections
import dataclasses
import gzip
import os
import shutil
import sys
import xml.etree.ElementTree as ET

# Source file name and target split.
SPLITS = {"named_ent_train": "train", "named_ent_dtest": "dev", "named_ent_etest": "test"}
OUTPUT_NAME = "czech-CNEC2.0-conll"
DOCSTART = "-DOCSTART-\tO"

# The mapping of CNEC 2.0 types to CoNLL-2003 types was decided by manually
# inspecting and comparing the CoNLL-2003 English and the CNEC 2.0 training data.
MAP = {
    "P": "PER",    # e.g., Jimi Hendrix (en), Stanislav Procházka (cs)
    "pc": "MISC",  # e.g., American (en), Němec (cs)
    "pf": "PER",   # e.g., Jim (en), Stanislav (cs)
    "pp": "PER",   # e.g., God (en), svatý Václav (cs)
    "pm": "PER",   # e.g., Franklin D. Roosevelt (en), J. Alfred Prufrock (cs)
    "ps": "PER",   # e.g., Hendrix (en), Kafka (cs)
    "p_": "PER",   # PER by majority vote of the other "p" types
    "gh": "LOC",   # e.g., Taiwan Strait (en), Atlantik (cs)
    "gq": "LOC",   # e.g., Manhattan (en), Letňany (cs)
    "gs": "LOC",   # e.g., Wall Street (en), Mostecká ulice (cs)
    "gu": "LOC",   # e.g., Brussels (en), Praha (cs)
    "gl": "LOC",   # e.g., Northfield Mountains (en), Ural (cs)
    "gr": "LOC",   # e.g., Golan Heights (en), Ostravsko (cs)
    "gt": "LOC",   # e.g., Asia (en), Evropa (cs)
    "gc": "LOC",   # e.g., Finland (en), Čína (cs)
    "g_": "LOC",   # LOC by majority vote of the other "g" types
    "ia": "MISC",  # e.g., Grand Slam (en), Stanley Cup (cs)
    "if": "ORG",   # e.g., Gazprom (en), Plzeňská banka (cs)
    "ic": "ORG",   # e.g., Oklahoma State University (en), Královská akademie (cs)
    "io": "ORG",   # e.g., NATO (en), KDU-ČSL (cs)
    "i_": "ORG",   # ORG by majority vote of the other "i" types
    "oa": "MISC",  # e.g., Mission: Impossible (en), Nebezpečná rychlost (cs)
    "or": "MISC",  # e.g., Regulation No. 2913/92 (en), Zákon o státní službě (cs)
    "op": "MISC",  # e.g., Boeing (en), Opel (cs)
    "o_": "MISC",  # e.g., BSD (en), HIV (cs)
    "ms": "ORG",   # e.g., Israel Radio (en), Radio Morava (cs)
    "mn": "ORG",   # e.g., The New York Times (en), Journal of Forensic Studies (cs)
}
UNMAPPED = {
    "T",   # e.g., 1996-08-22 (en), 18. května (cs)
    "A",   # not in the English data; Ministerstvo kultury, Maltézské náměstí, Praha 118 11 (cs)
    "C",   # not in the English data; some extremely long names of artistic products (cs)
    "pd",  # e.g., Mr (en), Mgr. (cs)
    "om",  # e.g., dollar (en), Kč (cs)
    "oe",  # e.g., mm (en), kg (cs)
    "tf",  # e.g., Christmas (en), Silvestr (cs)
    "ty",  # e.g., 1983 (en), 1945 (cs)
    "tm",  # e.g., April (en), květen (cs)
    "th",  # e.g., 11.16 a.m. (en), 9.00 (cs)
    "td",  # not in the English data; 26. (cs)
    "mi",  # not in the English data; https:... (cs)
    "me",  # e.g., derivatives@reuters.com (en), wise.desk@csob.cz (cs)
    "ah",  # not in the English data; Na Perštýně 6 (cs)
    "az",  # not in the English data; 118 11 (cs)
    "at",  # not in the English data; 287 085 111 (cs)
    "nb",  # not in the English data; 13 (cs)
    "ni",  # e.g., 5. (en), 70. (cs)
    "ns",  # e.g., 6-3 (en), 1:1 (cs)
    "nc",  # e.g., 12 (en), 127 (cs)
    "no",  # e.g., 11th (en), 17. (cs)
    "na",  # e.g., 43-year-old (en), Řehák, 65. (cs)
    "n_",  # not in the English data; 7 (cs)
}


# The entity types recognized by the original CNEC 2.0 conversion (including
# some CNEC 1.1 types); entities of other types, such as the `lower` marker, are
# ignored as if they were not there, while the entities nested in them are kept.
#
# This filter is inherited from the conversion used in earlier publications on
# CNEC, and it is kept unchanged so that results remain directly comparable
# with them. It is not meant as a statement about which annotations are
# relevant: should comparability no longer be needed, revisiting it would be
# worthwhile. The ignored types are reported in the statistics, so that their
# effect stays visible.
CLASSES = {
    "A", "C", "P", "T", "ah", "at", "az", "cb", "cn", "cp", "cr", "cs", "gc", "gh", "gl", "gp", "gq", "gr", "gs", "gt",
    "gu", "g_", "ia", "ic", "if", "io", "i_", "me", "mi", "mn", "mr", "ms", "mt", "na", "nb", "nc", "ni", "nm", "no", "np",
    "nq", "ns", "nr", "nw", "n_", "oa", "oc", "oe", "om", "op", "or", "o_", "pb", "pc", "pd", "pf", "pm", "pp", "ps", "p_",
    "qc", "qo", "tc", "td", "tf", "th", "ti", "tm", "tn", "tp", "ts", "ty",
}


@dataclasses.dataclass
class Entity:
    ne_type: str
    tokens: list[int]  # token indices in word order
    outermost: "Entity"  # the outermost entity containing this one (itself if outermost)


@dataclasses.dataclass
class Statistics:
    sentences: int = 0
    tokens: int = 0
    entities: int = 0  # output entities
    no_entities: int = 0  # sentences without any CNEC entity
    ignored: collections.Counter = dataclasses.field(default_factory=collections.Counter)  # types not in CLASSES
    lost_in_unmapped: collections.Counter = dataclasses.field(default_factory=collections.Counter)
    discontinuous: int = 0
    out_of_order: int = 0


def local(tag: str) -> str:
    """Strip the XML namespace from a tag."""
    return tag.rsplit("}", 1)[-1]


def child(element: ET.Element, name: str) -> ET.Element | None:
    return next((c for c in element if local(c.tag) == name), None)


def members(element: ET.Element | None) -> list[ET.Element]:
    """Members of a PML list; a single member may be written without <LM>."""
    if element is None:
        return []
    lms = [c for c in element if local(c.tag) == "LM"]
    return lms if lms else [element]


def read_sentence(a_tree: ET.Element, n_tree: ET.Element | None, stats: Statistics) -> list[tuple[str, str]]:
    """Return the (form, CNEC label) pairs of one sentence."""
    # Tokens: all a-nodes with a form, in word order.
    nodes = [node for node in a_tree.iter() if child(node, "form") is not None]
    nodes.sort(key=lambda node: int(child(node, "ord").text))
    index = {node.get("id"): i for i, node in enumerate(nodes)}
    forms = [child(node, "form").text or "" for node in nodes]

    # Entities in document order, i.e., outer entities before the nested ones.
    entities = []

    def visit(node: ET.Element, outermost: Entity | None):
        for n_node in members(child(node, "children")):
            ne_type = child(n_node, "ne_type")
            if ne_type is None:
                continue
            if ne_type.text.strip() not in CLASSES:  # ignored, but its nested entities are kept
                stats.ignored[ne_type.text.strip()] += 1
                visit(n_node, outermost)
                continue
            a_rf = child(n_node, "a.rf")
            ids = [lm.text for lm in a_rf if local(lm.tag) == "LM"] if a_rf is not None and len(a_rf) else [a_rf.text]
            tokens = [index[id_.strip()] for id_ in ids]
            stats.out_of_order += tokens != sorted(tokens)
            tokens.sort()
            stats.discontinuous += tokens[-1] - tokens[0] + 1 != len(tokens)
            entity = Entity(ne_type.text.strip(), tokens, None)
            entity.outermost = outermost or entity
            entities.append(entity)
            visit(n_node, entity.outermost)

    if n_tree is not None:
        visit(n_tree, None)
    stats.no_entities += not entities

    # Every token gets the label of the first (i.e., outermost) entity containing
    # it; an unmapped type gives O, hiding the entities nested in it.
    labels = [None] * len(forms)
    for entity in entities:
        if entity.ne_type in MAP and entity.outermost.ne_type in UNMAPPED:
            stats.lost_in_unmapped[entity.outermost.ne_type] += 1
        for i, token in enumerate(entity.tokens):
            if labels[token] is None:
                if entity.ne_type not in MAP and entity.ne_type not in UNMAPPED:
                    raise ValueError(f"CNEC 2.0 entity type {entity.ne_type!r} in {a_tree.get('id')} is neither in MAP nor in UNMAPPED")
                mapped = MAP.get(entity.ne_type)
                labels[token] = f"{'I' if i else 'B'}-{mapped}" if mapped else "O"

    # BIO (IOB2): every entity starts with B- (discontinuous entities are split).
    previous = "O"
    for i, label in enumerate(labels):
        label = label or "O"
        if label.startswith("I-") and previous[2:] != label[2:]:
            label = "B-" + label[2:]
        labels[i] = previous = label
    stats.entities += sum(label.startswith("B-") for label in labels)
    stats.tokens += len(forms)
    stats.sentences += 1
    return list(zip(forms, labels))


def convert(source: str, target: str, docstarts: bool) -> Statistics:
    """Convert one CNEC 2.0 Treex file to a LinPipe .conll file."""
    stats = Statistics()
    with (gzip.open if source.endswith(".gz") else open)(source, "rb") as source_file:
        root = ET.parse(source_file).getroot()
    with open(target, "w", encoding="utf-8", newline="\n") as target_file:
        if docstarts:
            print(DOCSTART, end="\n\n", file=target_file)
        for trees in (element for element in root.iter() if local(element.tag) == "trees"):
            a_tree, n_tree = child(trees, "a_tree"), child(trees, "n_tree")
            if a_tree is None:
                continue
            sentence = read_sentence(a_tree, n_tree, stats)
            if sentence:
                for form, label in sentence:
                    if "\t" in form or "\n" in form:
                        raise ValueError(f"Form {form!r} contains a tab or a newline in {a_tree.get('id')}")
                    print(f"{form}\t{label}", file=target_file)
                print(file=target_file)
    return stats


def find_sources(corpus_dir: str) -> dict[str, str]:
    """Find the Treex file of every split anywhere in the corpus directory."""
    sources = {}
    for directory, _, filenames in os.walk(corpus_dir):
        for filename in filenames:
            name = filename.removesuffix(".gz").removesuffix(".treex")
            if name in SPLITS and filename.endswith((".treex", ".treex.gz")):
                if SPLITS[name] in sources:
                    raise ValueError(f"Two {filename} files found in {corpus_dir}")
                sources[SPLITS[name]] = os.path.join(directory, filename)
    missing = [name for name, split in SPLITS.items() if split not in sources]
    if missing:
        raise ValueError(f"Missing {', '.join(missing)}.treex in {corpus_dir}")
    return sources


def main(argv: list[str] | None = None) -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("corpus_dir", type=str, help="CNEC 2.0 directory, e.g., data_licensed/cnec/Czech_Named_Entity_Corpus_2.0.")
    parser.add_argument("--target_dir", required=True, type=str, help="Directory to write the preprocessed corpus into.")
    parser.add_argument("--docstarts", default=True, action=argparse.BooleanOptionalAction,
                        help="Start every file with -DOCSTART- (default: %(default)s).")
    args = parser.parse_args(argv)

    sources = find_sources(args.corpus_dir)
    output_dir = os.path.join(args.target_dir, OUTPUT_NAME)
    os.makedirs(output_dir)

    for split in ["train", "dev", "test"]:
        stats = convert(sources[split], os.path.join(output_dir, f"{split}.conll"), args.docstarts)
        notes = [f"{stats.no_entities} sentences without entities"]
        notes += [f"ignored non-entity types: {', '.join(f'{t} {c}x' for t, c in sorted(stats.ignored.items()))}"] if stats.ignored else []
        notes += [f"{count} PER/ORG/LOC/MISC entities dropped inside unmapped {ne_type}"
                  for ne_type, count in sorted(stats.lost_in_unmapped.items())]
        notes += [f"{stats.discontinuous} discontinuous entities split"] if stats.discontinuous else []
        notes += [f"{stats.out_of_order} entities with tokens listed out of word order"] if stats.out_of_order else []
        print(f"{OUTPUT_NAME}/{split}.conll: {stats.sentences} sentences, {stats.tokens} tokens, {stats.entities} entities"
              f" ({'; '.join(notes)})", file=sys.stderr)

    for filename in os.listdir(args.corpus_dir):
        if filename.lower().startswith(("license", "licence", "readme")) and os.path.isfile(os.path.join(args.corpus_dir, filename)):
            shutil.copy(os.path.join(args.corpus_dir, filename), output_dir)


if __name__ == "__main__":
    main()

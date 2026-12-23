# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Tests of the linpipe.training.nametag4.reader module."""

import contextlib
import io
import os
import tempfile
import unittest

import linpipe

from linpipe.training.nametag4 import reader
from linpipe.training.nametag4.dataset import NameTag4Dataset

from test_nametag4_dataset import make_wordpiece_tokenizer

CONLL = """-DOCSTART-\tO

John\tB-PER
Smith\tI-PER
sleeps\tO

in\tO
New\tB-LOC
York\tI-LOC

-DOCSTART-\tO

Mary\tB-PER\textra column
"""


class TestReader(unittest.TestCase):
    def setUp(self) -> None:
        self.directory = tempfile.TemporaryDirectory()

    def tearDown(self) -> None:
        self.directory.cleanup()

    def write(self, name: str, content: str) -> str:
        path = os.path.join(self.directory.name, name)
        with open(path, "w", encoding="utf-8") as file:
            file.write(content)
        return path

    def read(self, *args, **kwargs) -> list[linpipe.Corpus]:
        with contextlib.redirect_stderr(io.StringIO()):
            return reader.read(*args, **kwargs)

    @staticmethod
    def words(document: linpipe.Document) -> list[str]:
        tokens = document.create_view("layer_name=words")
        return [tokens.token(i) for i in range(tokens.num_tokens())]

    @staticmethod
    def labels(document: linpipe.Document) -> list[str]:
        ner = document.create_view("layer_name=ner")
        return [ner.label(i) for i in range(ner.num_tokens())]

    def test_documents_sentences_and_labels(self) -> None:
        corpus, = self.read(self.write("train.conll", CONLL), "conll")
        first, second = corpus.documents()
        self.assertEqual(self.words(first), "John Smith sleeps in New York".split())
        self.assertEqual(self.labels(first), ["B-PER", "I-PER", "O", "O", "B-LOC", "I-LOC"])
        self.assertEqual(first.create_view("plain_text").text(), "John Smith sleeps\nin New York")
        self.assertEqual((self.words(second), self.labels(second)), (["Mary"], ["B-PER"]))

        ner = first.create_view("layer_name=ner")
        self.assertEqual((ner.tagset(), ner.span_encoding()), ("conll", "BIO"))

    def test_file_without_docstart_is_one_document(self) -> None:
        corpus, = self.read(self.write("a.conll", "Mary\tB-PER\n\nworks\tO\n"))
        document, = corpus.documents()
        self.assertEqual(self.words(document), ["Mary", "works"])
        self.assertEqual(document.create_view("layer_name=ner").tagset(), "")

    def test_nested_labels(self) -> None:
        corpus, = self.read(self.write("a.conll", "Bank\tB-ORG\nof\tI-ORG\nChina\tI-ORG|B-LOC\n"))
        document, = corpus.documents()
        self.assertEqual(document.create_view("layer_name=ner").span_encoding(), "NESTED_BIO")
        self.assertEqual(self.labels(document), ["B-ORG", "I-ORG", "I-ORG|B-LOC"])

    def test_without_labels(self) -> None:
        for content in ["Mary\nworks\n", "Mary\tB-PER\nworks\tO\n"]:  # gold labels are ignored too
            corpus, = self.read(self.write("test.conll", content), labels=False)
            document, = corpus.documents()
            self.assertEqual(self.words(document), ["Mary", "works"])
            self.assertEqual([layer.name() for layer in document.layers()], ["text", "words"])

        with self.assertRaisesRegex(ValueError, r"test\.conll:2: no label after the form 'works'"):
            self.read(self.write("test.conll", "Mary\tB-PER\nworks\n"))

    def test_several_files_and_tagsets(self) -> None:
        paths = [self.write(f"{name}.conll", f"{name}\tB-PER\n") for name in ["a", "b"]]
        corpora = self.read(",".join(paths), "conll,uner")
        self.assertEqual([self.words(corpus.documents()[0]) for corpus in corpora], [["a"], ["b"]])
        self.assertEqual([corpus.documents()[0].create_view("layer_name=ner").tagset() for corpus in corpora],
                         ["conll", "uner"])
        with self.assertRaisesRegex(ValueError, "Got 1 tagsets for 2 files"):
            self.read(paths, ["conll"])

    def test_dataset_reads_the_corpora(self) -> None:
        corpora = self.read(self.write("train.conll", CONLL), "conll")
        with contextlib.redirect_stderr(io.StringIO()):
            dataset = NameTag4Dataset(corpora, make_wordpiece_tokenizer())
        self.assertEqual(len(dataset), 2)
        self.assertEqual([dataset.mappings.decode_label(label) for label in dataset[0][1]],
                         ["B-PER", "I-PER", "O", "O", "B-LOC", "I-LOC"])


if __name__ == "__main__":
    unittest.main()

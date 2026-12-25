# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Tests of the ConllevalSpanF1 metric of the linpipe.training.evaluation module."""

import shutil
import unittest
from unittest import mock

from linpipe.training.evaluation import ConllevalSpanF1, Evaluation, SpanF1
from linpipe.training.evaluation.metrics import conlleval_span_f1

from documents import make_corpus, make_document

SENTENCE = "John Smith met Mary in New York at Google .".split()
SHORT = "Prague is big .".split()


@unittest.skipUnless(shutil.which("perl"), "Perl is needed to run the conlleval script")
class TestConllevalSpanF1(unittest.TestCase):
    def test_equals_span_f1_on_flat_spans(self) -> None:
        gold = make_corpus(
            make_document(SENTENCE, spans=[(0, 2, "PER"), (3, 4, "PER"), (5, 7, "LOC"), (8, 9, "ORG")]),
            make_document(SHORT, spans=[(0, 1, "LOC")]))
        system = make_corpus(  # a correct, a wrong type, a wrong boundary, a missed, and an extra entity
            make_document(SENTENCE, spans=[(0, 2, "PER"), (3, 4, "ORG"), (5, 6, "LOC"), (9, 10, "MISC")]),
            make_document(SHORT))

        conlleval = ConllevalSpanF1(values=ConllevalSpanF1.VALUES).evaluate(gold, system)
        span_f1 = SpanF1(values=SpanF1.VALUES).evaluate(gold, system)
        for value in ["f1", "precision", "recall"]:
            self.assertAlmostEqual(conlleval[f"conlleval_{value}"], span_f1[f"span_{value}"], places=4)
        self.assertAlmostEqual(conlleval["conlleval_recall"], 1 / 5, places=4)
        # The tags of 9 of the 14 tokens are correct: the wrong type, the wrong boundary, the missed
        # entities "Google" and "Prague", and the extra entity "." cost one token each.
        self.assertAlmostEqual(conlleval["conlleval_accuracy"], 9 / 14, places=4)

    def test_labeled_tokens_in_bio_and_iob(self) -> None:
        words = "John Smith Mary met".split()
        gold = make_corpus(make_document(words, ner=["I-PER", "I-PER", "B-PER", "O"], ner_encoding="IOB"))
        system = make_corpus(make_document(words, ner=["B-PER", "I-PER", "B-PER", "O"], ner_encoding="BIO"))
        self.assertEqual(ConllevalSpanF1(selectors="layer_name=ner").evaluate(gold, system), {"conlleval_f1": 1.0})

    def test_words_are_not_mistaken_for_boundaries(self) -> None:
        # Were the word "-X-" a sentence boundary of conlleval, it would split the first gold entity in two.
        words = "the -X- party and -DOCSTART- ltd".split()
        gold = make_corpus(make_document(words, spans=[(0, 3, "ORG"), (4, 6, "ORG")]))
        system = make_corpus(make_document(words, spans=[(0, 3, "ORG")]))
        self.assertAlmostEqual(ConllevalSpanF1().evaluate(gold, system)["conlleval_f1"], 2 / 3, places=4)

    def test_documents_end_entities(self) -> None:
        # In IOB, the I-PER at the end of a document and the one at the start of the next are two entities.
        gold = make_corpus(make_document("met John".split(), ner=["O", "I-PER"], ner_encoding="IOB"),
                           make_document("Mary left".split(), ner=["I-PER", "O"], ner_encoding="IOB"))
        system = make_corpus(make_document("met John".split(), spans=[(1, 2, "PER")]),
                             make_document("Mary left".split(), spans=[(0, 1, "PER")]))
        metric = ConllevalSpanF1(gold_selectors="layer_name=ner", system_selectors="labeled_token_spans")
        self.assertEqual(metric.evaluate(gold, system), {"conlleval_f1": 1.0})

    def test_empty_corpora_and_no_entities(self) -> None:
        self.assertEqual(ConllevalSpanF1().evaluate(make_corpus(), make_corpus()), {"conlleval_f1": 0.0})
        corpus = make_corpus(make_document(SHORT))
        self.assertEqual(ConllevalSpanF1(values=ConllevalSpanF1.VALUES).evaluate(corpus, corpus),
                         {"conlleval_f1": 0.0, "conlleval_precision": 0.0, "conlleval_recall": 0.0,
                          "conlleval_accuracy": 1.0})

    def test_names_next_to_span_f1(self) -> None:
        corpus = make_corpus(make_document(SHORT, spans=[(0, 1, "LOC")]))
        result = Evaluation([SpanF1(), ConllevalSpanF1(), ConllevalSpanF1("ner")]).evaluate(corpus, corpus)
        self.assertEqual(result, {"span_f1": 1.0, "conlleval_f1": 1.0, "ner": 1.0})

    def test_errors(self) -> None:
        nested = make_corpus(make_document(SENTENCE, spans=[(4, 7, "LOC"), (5, 7, "LOC")]))
        with self.assertRaisesRegex(ValueError, "document 0: .* conlleval evaluates only flat spans"):
            ConllevalSpanF1().evaluate(nested, nested)

        corpus = make_corpus(make_document(SHORT, tags=["PROPN", "AUX", "ADJ", "PUNCT"],
                                           ner=["B-LOC|B-GPE", "O", "O", "O"], ner_encoding="NESTED_BIO"))
        for selectors, encoding in [("layer_name=ner", "NESTED_BIO"), ("layer_name=tags", "NONE")]:
            with self.subTest(encoding), self.assertRaisesRegex(ValueError, f"'{encoding}', but conlleval needs"):
                ConllevalSpanF1(selectors=selectors).evaluate(corpus, corpus)

        corpus = make_corpus(make_document(SHORT, spans=[(0, 1, "LOC")]))
        with mock.patch.object(conlleval_span_f1, "CONLLEVAL", "/nonexistent/conlleval"), \
                self.assertRaisesRegex(RuntimeError, "conlleval script failed"):
            ConllevalSpanF1().evaluate(corpus, corpus)


class TestConllevalSpanF1WithoutPerl(unittest.TestCase):
    def test_missing_perl_is_reported(self) -> None:
        corpus = make_corpus(make_document(SHORT, spans=[(0, 1, "LOC")]))
        with mock.patch.object(conlleval_span_f1.subprocess, "run", side_effect=FileNotFoundError("perl")), \
                self.assertRaisesRegex(RuntimeError, "needs Perl"):
            ConllevalSpanF1().evaluate(corpus, corpus)


if __name__ == "__main__":
    unittest.main()

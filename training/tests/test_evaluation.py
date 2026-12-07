# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Tests of the linpipe.training.evaluation module."""

import unittest
from collections.abc import Sequence
from unittest import mock

import linpipe

from linpipe.training.evaluation import (
    METRICS, Accuracy, Evaluation, EvaluationResult, SpanF1, SpanPrecision, SpanRecall, metrics)


def make_document(tokens: list[str], tags: list[str] | None = None, spans: Sequence[tuple[int, int, str]] = (),
                  prefix: str = "") -> linpipe.Document:
    """Create a document with the given tokens, their tags, and labeled spans `(start, end, label)`.

    The layers are named `text`, `words`, `tags`, `entities`, and `entity_types`,
    with the latter three prefixed by `prefix`.
    """
    document = linpipe.Document()
    text = linpipe.PlainTextLayer("text")
    text.text = " ".join(tokens)
    text = document.add_layer(text)

    words = linpipe.TokensLayer("words", text.create_view("plain_text"))
    for token in tokens:
        words.add_token(token)
    words = document.add_layer(words)

    if tags is not None:
        tags_layer = linpipe.LabeledTokensLayer(prefix + "tags", words.create_view("tokens"), "upos")
        for tag in tags:
            tags_layer.add_label(tag)
        document.add_layer(tags_layer)

    spans = sorted(spans, key=lambda span: (span[0], -span[1]))
    entities = linpipe.TokenSpansLayer(prefix + "entities", words.create_view("tokens"))
    for start, end, _ in spans:
        entities.add_span(linpipe.Range(start, end))
    entities = document.add_layer(entities)

    entity_types = linpipe.LabeledTokenSpansLayer(prefix + "entity_types", entities.create_view("token_spans"), "conll")
    for _, _, label in spans:
        entity_types.add_label(label)
    document.add_layer(entity_types)
    return document


def make_corpus(*documents: linpipe.Document) -> linpipe.Corpus:
    """Create a corpus by moving the given documents into it."""
    corpus = linpipe.Corpus()
    for document in documents:
        corpus.documents.push_back(document)
    return corpus


SENTENCE = "John Smith sleeps in New York .".split()
SENTENCE_TAGS = ["PROPN", "PROPN", "VERB", "ADP", "PROPN", "PROPN", "PUNCT"]
SHORT = "Prague is big .".split()
SHORT_TAGS = ["PROPN", "AUX", "ADJ", "PUNCT"]


class TestEvaluation(unittest.TestCase):
    def test_accuracy_is_micro_averaged(self) -> None:
        gold = make_corpus(make_document(SENTENCE, SENTENCE_TAGS), make_document(SHORT, SHORT_TAGS))
        system_tags = SENTENCE_TAGS.copy()
        system_tags[2] = "NOUN"
        system = make_corpus(make_document(SENTENCE, system_tags), make_document(SHORT, SHORT_TAGS))

        self.assertAlmostEqual(Evaluation(gold, system).evaluate("accuracy")["accuracy"], 10 / 11)
        self.assertAlmostEqual(Accuracy().evaluate(gold, system), 10 / 11)

    def test_span_metrics(self) -> None:
        gold = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "LOC")]))
        system = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "ORG"), (4, 5, "LOC")]))

        result = Evaluation(gold, system).evaluate(
            "span_precision", "span_recall", "span_f1",
            SpanF1(name="unlabeled_f1", labeled=False), SpanF1("token_spans", name="token_spans_f1"))
        self.assertAlmostEqual(result["span_precision"], 1 / 3)
        self.assertAlmostEqual(result["span_recall"], 1 / 2)
        self.assertAlmostEqual(result["span_f1"], 2 / 5)
        self.assertAlmostEqual(result["unlabeled_f1"], 4 / 5)
        self.assertAlmostEqual(result["token_spans_f1"], 4 / 5)

    def test_spans_are_multisets(self) -> None:
        gold = make_corpus(make_document(SHORT, spans=[(0, 1, "LOC")]))
        system = make_corpus(make_document(SHORT, spans=[(0, 1, "LOC"), (0, 1, "LOC")]))

        result = Evaluation(gold, system).evaluate("span_precision", "span_recall")
        self.assertAlmostEqual(result["span_precision"], 1 / 2)
        self.assertAlmostEqual(result["span_recall"], 1)

    def test_empty_corpora(self) -> None:
        result = Evaluation(make_corpus(), make_corpus()).evaluate(*METRICS)
        self.assertEqual(dict(result), {name: 0.0 for name in METRICS})

    def test_system_selectors(self) -> None:
        gold = make_corpus(make_document(SENTENCE, SENTENCE_TAGS, [(0, 2, "PER")]))
        system = make_corpus(make_document(SENTENCE, SENTENCE_TAGS, [(0, 2, "PER")], prefix="predicted_"))
        evaluation = Evaluation(gold, system)

        result = evaluation.evaluate(
            Accuracy("labeled_tokens:layer_name=tags", system_selectors="labeled_tokens:layer_name=predicted_tags"),
            SpanF1("labeled_token_spans:layer_name=entity_types",
                   system_selectors="labeled_token_spans:layer_name=predicted_entity_types"))
        self.assertEqual(dict(result), {"accuracy": 1.0, "span_f1": 1.0})

        with self.assertRaises(linpipe.LinPipeError):
            evaluation.evaluate(Accuracy("labeled_tokens:layer_name=tags"))

    def test_shared_statistics(self) -> None:
        gold = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER")]), make_document(SHORT, spans=[(0, 1, "LOC")]))
        system = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER")]), make_document(SHORT))
        statistics = metrics._SpanMetric.statistics

        with mock.patch.object(metrics._SpanMetric, "statistics", autospec=True, side_effect=statistics) as patched:
            Evaluation(gold, system).evaluate(SpanPrecision(), SpanRecall(), SpanF1())
            self.assertEqual(patched.call_count, 2)

            patched.reset_mock()
            Evaluation(gold, system).evaluate(SpanF1(), SpanF1(name="unlabeled_f1", labeled=False))
            self.assertEqual(patched.call_count, 4)

    def test_result(self) -> None:
        gold = make_corpus(make_document(SHORT, SHORT_TAGS, [(0, 1, "LOC")]))
        system = make_corpus(make_document(SHORT, SHORT_TAGS, [(0, 1, "LOC")]))

        result = Evaluation(gold, system).evaluate("span_f1", "accuracy")
        self.assertIsInstance(result, EvaluationResult)
        self.assertEqual(list(result), ["span_f1", "accuracy"])
        self.assertNotIn("span_recall", result)
        self.assertEqual(str(result), "span_f1: 100.00%, accuracy: 100.00%")

    def test_errors(self) -> None:
        with self.assertRaisesRegex(ValueError, "documents"):
            Evaluation(make_corpus(make_document(SHORT, SHORT_TAGS)), make_corpus())

        gold = make_corpus(make_document(SENTENCE, SENTENCE_TAGS), make_document(SHORT, SHORT_TAGS))
        system = make_corpus(make_document(SENTENCE, SENTENCE_TAGS), make_document("Praha is big .".split(), SHORT_TAGS))
        evaluation = Evaluation(gold, system)
        with self.assertRaisesRegex(ValueError, "document 1.*'Prague'.*'Praha'"):
            evaluation.evaluate("accuracy")
        with self.assertRaisesRegex(ValueError, "LabeledTokensView"):
            evaluation.evaluate(Accuracy("token_spans"))
        with self.assertRaisesRegex(ValueError, "No metrics"):
            evaluation.evaluate()
        with self.assertRaisesRegex(ValueError, "Unknown metric"):
            evaluation.evaluate("unknown")
        with self.assertRaisesRegex(ValueError, "unique"):
            evaluation.evaluate("accuracy", Accuracy("labeled_tokens:tagset=upos"))


if __name__ == "__main__":
    unittest.main()

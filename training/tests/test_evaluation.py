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
    Accuracy, Evaluation, EvaluationResult, Metric, SpanF1, metrics)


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

        self.assertEqual(Evaluation("accuracy").evaluate(gold, system).keys(), {"accuracy"})
        self.assertAlmostEqual(Evaluation("accuracy").evaluate(gold, system)["accuracy"], 10 / 11)
        self.assertAlmostEqual(Accuracy().evaluate(gold, system)["accuracy"], 10 / 11)

    def test_span_metrics(self) -> None:
        gold = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "LOC")]))
        system = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "ORG"), (4, 5, "LOC")]))

        result = Evaluation.evaluate_all([
            Evaluation(SpanF1(), values=["precision", "recall", "f1"]),
            Evaluation(SpanF1(labeled=False), "unlabeled"),
            Evaluation("span_f1", "token_spans", "token_spans"),
        ], gold, system)
        self.assertEqual(list(result), ["span_precision", "span_recall", "span_f1", "unlabeled_f1", "token_spans_f1"])
        self.assertAlmostEqual(result["span_precision"], 1 / 3)
        self.assertAlmostEqual(result["span_recall"], 1 / 2)
        self.assertAlmostEqual(result["span_f1"], 2 / 5)
        self.assertAlmostEqual(result["unlabeled_f1"], 4 / 5)
        self.assertAlmostEqual(result["token_spans_f1"], 4 / 5)

    def test_span_values_are_computed_in_one_pass(self) -> None:
        gold = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER")]), make_document(SHORT, spans=[(0, 1, "LOC")]))
        system = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER")]), make_document(SHORT))

        with mock.patch.object(metrics.SpanF1, "_counts", autospec=True, side_effect=metrics.SpanF1._counts) as counts:
            result = SpanF1().evaluate(gold, system, values=SpanF1.VALUES)
        self.assertEqual(counts.call_count, 2)
        self.assertEqual(list(result), ["f1", "precision", "recall"])
        self.assertAlmostEqual(result["f1"], 2 / 3)
        self.assertAlmostEqual(result["precision"], 1)
        self.assertAlmostEqual(result["recall"], 1 / 2)

    def test_spans_are_multisets(self) -> None:
        gold = make_corpus(make_document(SHORT, spans=[(0, 1, "LOC")]))
        system = make_corpus(make_document(SHORT, spans=[(0, 1, "LOC"), (0, 1, "LOC")]))

        result = SpanF1().evaluate(gold, system, values=["precision", "recall"])
        self.assertAlmostEqual(result["precision"], 1 / 2)
        self.assertAlmostEqual(result["recall"], 1)

    def test_empty_corpora(self) -> None:
        result = Evaluation.evaluate_all([Evaluation("accuracy"), Evaluation(SpanF1(), values=SpanF1.VALUES)],
                                         make_corpus(), make_corpus())
        self.assertEqual(dict(result), {"accuracy": 0.0, "span_f1": 0.0, "span_precision": 0.0, "span_recall": 0.0})

    def test_names(self) -> None:
        corpus = make_corpus(make_document(SHORT, SHORT_TAGS, [(0, 1, "LOC")]))

        self.assertEqual(Evaluation(Accuracy(), "upos").evaluate(corpus, corpus), {"upos_accuracy": 1.0})
        self.assertEqual(Evaluation(SpanF1(), "").evaluate(corpus, corpus), {"f1": 1.0})
        self.assertEqual(Evaluation(SpanF1(), "ner", values=["recall", "f1"]).value_names, ["ner_recall", "ner_f1"])

    def test_gold_and_system_selectors(self) -> None:
        gold = make_corpus(make_document(SENTENCE, SENTENCE_TAGS, [(0, 2, "PER")]))
        system = make_corpus(make_document(SENTENCE, SENTENCE_TAGS, [(0, 2, "PER")], prefix="predicted_"))

        result = Evaluation.evaluate_all([
            Evaluation(Accuracy(), gold_selectors="labeled_tokens:layer_name=tags",
                       system_selectors="labeled_tokens:layer_name=predicted_tags"),
            Evaluation("span_f1", gold_selectors="labeled_token_spans:layer_name=entity_types",
                       system_selectors="labeled_token_spans:layer_name=predicted_entity_types"),
        ], gold, system)
        self.assertEqual(dict(result), {"accuracy": 1.0, "span_f1": 1.0})

        with self.assertRaises(linpipe.LinPipeError):
            Evaluation("accuracy", selectors="labeled_tokens:layer_name=tags").evaluate(gold, system)

    def test_selectors_fallback(self) -> None:
        gold = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "LOC")]))
        system = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "ORG")], prefix="predicted_"))
        f1 = SpanF1()
        entities, predicted = "labeled_token_spans:layer_name=entity_types", "labeled_token_spans:layer_name=predicted_entity_types"

        # Both views default to `selectors`; an explicit gold or system selector overrides it for its side only.
        self.assertAlmostEqual(f1.evaluate(gold, system, "labeled_token_spans")["f1"], 1 / 2)
        with self.assertRaises(linpipe.LinPipeError):
            f1.evaluate(gold, system, entities)
        self.assertAlmostEqual(f1.evaluate(gold, system, entities, system_selectors=predicted)["f1"], 1 / 2)
        self.assertAlmostEqual(f1.evaluate(system, gold, entities, gold_selectors=predicted)["f1"], 1 / 2)
        self.assertEqual(f1.resolve_selectors(None, None, "x"), ("labeled_token_spans", "x"))
        self.assertEqual(f1.resolve_selectors("y", None, None), ("y", "y"))

    def test_metric_reused_for_different_corpora_and_layers(self) -> None:
        f1 = SpanF1()
        gold = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "LOC")]))
        perfect = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "LOC")]))
        partial = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER")]))
        self.assertAlmostEqual(f1.evaluate(gold, perfect)["f1"], 1.0)
        self.assertAlmostEqual(f1.evaluate(gold, partial)["f1"], 2 / 3)

        predicted = make_corpus(make_document(SENTENCE, spans=[(0, 2, "ORG"), (4, 6, "LOC")], prefix="predicted_"))
        self.assertAlmostEqual(f1.evaluate(gold, predicted, gold_selectors="labeled_token_spans:layer_name=entity_types",
                                           system_selectors="labeled_token_spans:layer_name=predicted_entity_types")["f1"], 1 / 2)
        self.assertAlmostEqual(f1.evaluate(gold, predicted, gold_selectors="token_spans:layer_name=entities",
                                           system_selectors="token_spans:layer_name=predicted_entities")["f1"], 1.0)

    def test_evaluation_reused_for_different_corpora(self) -> None:
        evaluation = Evaluation("span_f1", "ner")
        gold = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "LOC")]))
        self.assertAlmostEqual(evaluation.evaluate(gold, gold)["ner_f1"], 1.0)
        self.assertAlmostEqual(evaluation.evaluate(gold, make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER")])))["ner_f1"], 2 / 3)

    def test_custom_metric(self) -> None:
        class DocumentCount(Metric):
            NAME = ""
            VALUES = ("documents", "gold_tokens")
            DEFAULT_VALUES = ("documents",)
            DEFAULT_SELECTORS = ""

            def evaluate(self, gold: linpipe.Corpus, system: linpipe.Corpus, selectors: str | None = None,
                         gold_selectors: str | None = None, system_selectors: str | None = None,
                         values: Sequence[str] | None = None) -> dict[str, float]:
                results = {"documents": float(len(gold.documents)), "gold_tokens": 0.0}
                return {value: results[value] for value in self.resolve_values(values)}

        gold = make_corpus(make_document(SHORT, SHORT_TAGS), make_document(SHORT, SHORT_TAGS))
        system = make_corpus(make_document(SHORT, SHORT_TAGS), make_document(SHORT, SHORT_TAGS))
        self.assertEqual(dict(Evaluation.evaluate_all([DocumentCount(), "accuracy"], gold, system)), {"documents": 2.0, "accuracy": 1.0})

    def test_result(self) -> None:
        gold = make_corpus(make_document(SHORT, SHORT_TAGS, [(0, 1, "LOC")]))
        system = make_corpus(make_document(SHORT, SHORT_TAGS, [(0, 1, "LOC")]))

        result = Evaluation.evaluate_all(["span_f1", "accuracy"], gold, system)
        self.assertIsInstance(result, EvaluationResult)
        self.assertEqual(list(result), ["span_f1", "accuracy"])
        self.assertNotIn("span_recall", result)
        self.assertEqual(str(result), "span_f1: 100.00%, accuracy: 100.00%")

    def test_errors(self) -> None:
        with self.assertRaisesRegex(ValueError, "documents"):
            Evaluation.evaluate_all(["accuracy"], make_corpus(make_document(SHORT, SHORT_TAGS)), make_corpus())
        with self.assertRaisesRegex(ValueError, "documents"):
            Evaluation("accuracy").evaluate(make_corpus(make_document(SHORT, SHORT_TAGS)), make_corpus())

        gold = make_corpus(make_document(SENTENCE, SENTENCE_TAGS), make_document(SHORT, SHORT_TAGS))
        system = make_corpus(make_document(SENTENCE, SENTENCE_TAGS), make_document("Praha is big .".split(), SHORT_TAGS))
        with self.assertRaisesRegex(ValueError, "Accuracy on document 1.*'Prague'.*'Praha'"):
            Evaluation("accuracy").evaluate(gold, system)
        with self.assertRaisesRegex(ValueError, "LabeledTokensView"):
            Evaluation("accuracy", selectors="token_spans").evaluate(gold, system)
        with self.assertRaisesRegex(ValueError, "No metrics"):
            Evaluation.evaluate_all([], gold, system)
        with self.assertRaisesRegex(ValueError, "Unknown metric"):
            Evaluation("unknown")
        with self.assertRaisesRegex(ValueError, "Unknown values accuracy of SpanF1"):
            Evaluation("span_f1", values=["f1", "accuracy"])
        with self.assertRaisesRegex(ValueError, "No values"):
            SpanF1().evaluate(gold, system, values=[])
        with self.assertRaisesRegex(ValueError, "unique.*accuracy"):
            Evaluation.evaluate_all(["accuracy", Evaluation(Accuracy(), selectors="labeled_tokens:tagset=upos")], gold, system)
        with self.assertRaisesRegex(ValueError, "unique.*span_f1"):
            Evaluation.evaluate_all([Evaluation(SpanF1(), values=["recall", "f1"]), "span_f1"], gold, system)


if __name__ == "__main__":
    unittest.main()

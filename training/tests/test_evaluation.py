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
    Accuracy, Evaluation, Metric, SpanF1, metrics)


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
        corpus.documents().push_back(document)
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

        self.assertEqual(Accuracy().evaluate(gold, system).keys(), {"accuracy"})
        self.assertAlmostEqual(Accuracy().evaluate(gold, system)["accuracy"], 10 / 11)
        self.assertAlmostEqual(Evaluation([Accuracy()]).evaluate(gold, system)["accuracy"], 10 / 11)

    def test_span_metrics(self) -> None:
        gold = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "LOC")]))
        system = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "ORG"), (4, 5, "LOC")]))

        result = Evaluation([
            SpanF1(values=["precision", "recall", "f1"]),
            SpanF1("unlabeled", labeled=False),
            SpanF1("token_spans", "token_spans"),
        ]).evaluate(gold, system)
        self.assertEqual(list(result), ["span_precision", "span_recall", "span_f1", "unlabeled", "token_spans"])
        self.assertAlmostEqual(result["span_precision"], 1 / 3)
        self.assertAlmostEqual(result["span_recall"], 1 / 2)
        self.assertAlmostEqual(result["span_f1"], 2 / 5)
        self.assertAlmostEqual(result["unlabeled"], 4 / 5)
        self.assertAlmostEqual(result["token_spans"], 4 / 5)

    def test_span_values_are_computed_in_one_pass(self) -> None:
        gold = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER")]), make_document(SHORT, spans=[(0, 1, "LOC")]))
        system = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER")]), make_document(SHORT))

        with mock.patch.object(metrics.SpanF1, "_counts", autospec=True, side_effect=metrics.SpanF1._counts) as counts:
            result = SpanF1(values=SpanF1.VALUES).evaluate(gold, system)
        self.assertEqual(counts.call_count, 2)
        self.assertEqual(list(result), ["span_f1", "span_precision", "span_recall"])
        self.assertAlmostEqual(result["span_f1"], 2 / 3)
        self.assertAlmostEqual(result["span_precision"], 1)
        self.assertAlmostEqual(result["span_recall"], 1 / 2)

    def test_spans_are_multisets(self) -> None:
        gold = make_corpus(make_document(SHORT, spans=[(0, 1, "LOC")]))
        system = make_corpus(make_document(SHORT, spans=[(0, 1, "LOC"), (0, 1, "LOC")]))

        result = SpanF1(values=["precision", "recall"]).evaluate(gold, system)
        self.assertAlmostEqual(result["span_precision"], 1 / 2)
        self.assertAlmostEqual(result["span_recall"], 1)

    def test_empty_corpora(self) -> None:
        result = Evaluation([Accuracy(), SpanF1(values=SpanF1.VALUES)]).evaluate(make_corpus(), make_corpus())
        self.assertEqual(result, {"accuracy": 0.0, "span_f1": 0.0, "span_precision": 0.0, "span_recall": 0.0})

    def test_names(self) -> None:
        corpus = make_corpus(make_document(SHORT, SHORT_TAGS, [(0, 1, "LOC")]))

        # Without a name, the values are prefixed by the metric's NAME (none for Accuracy).
        self.assertEqual(Accuracy().evaluate(corpus, corpus), {"accuracy": 1.0})
        self.assertEqual(SpanF1().evaluate(corpus, corpus), {"span_f1": 1.0})
        self.assertEqual(SpanF1(values=["recall", "f1"]).value_names, ["span_recall", "span_f1"])
        # An explicit name keys a single value directly, and prefixes several values.
        self.assertEqual(Accuracy("upos").evaluate(corpus, corpus), {"upos": 1.0})
        self.assertEqual(SpanF1("ner").evaluate(corpus, corpus), {"ner": 1.0})
        self.assertEqual(SpanF1("ner", values=["recall"]).value_names, ["ner"])
        self.assertEqual(SpanF1("ner", values=["recall", "f1"]).value_names, ["ner_recall", "ner_f1"])
        # An empty name means no prefix at all.
        self.assertEqual(SpanF1("").evaluate(corpus, corpus), {"f1": 1.0})
        self.assertEqual(SpanF1("", values=["recall", "f1"]).value_names, ["recall", "f1"])
        self.assertEqual(Evaluation([Accuracy(), Accuracy("upos"), SpanF1("ner", values=["recall", "f1"])]).value_names,
                         ["accuracy", "upos", "ner_recall", "ner_f1"])

    def test_prefix(self) -> None:
        evaluation = Evaluation([Accuracy(), SpanF1("ner")])
        dev = make_corpus(make_document(SHORT, SHORT_TAGS, [(0, 1, "LOC")]))
        test_gold = make_corpus(make_document(SENTENCE, SENTENCE_TAGS, [(0, 2, "PER"), (4, 6, "LOC")]))
        test_system = make_corpus(make_document(SENTENCE, SENTENCE_TAGS, [(0, 2, "PER")]))

        self.assertEqual(evaluation.evaluate(dev, dev, prefix="dev:"), {"dev:accuracy": 1.0, "dev:ner": 1.0})
        result = evaluation.evaluate(test_gold, test_system, prefix="test:")
        self.assertEqual(list(result), ["test:accuracy", "test:ner"])
        self.assertAlmostEqual(result["test:ner"], 2 / 3)
        self.assertEqual(list(evaluation.evaluate(dev, dev)), ["accuracy", "ner"])

    def test_gold_and_system_selectors(self) -> None:
        gold = make_corpus(make_document(SENTENCE, SENTENCE_TAGS, [(0, 2, "PER")]))
        system = make_corpus(make_document(SENTENCE, SENTENCE_TAGS, [(0, 2, "PER")], prefix="predicted_"))

        result = Evaluation([
            Accuracy(gold_selectors="labeled_tokens:layer_name=tags", system_selectors="labeled_tokens:layer_name=predicted_tags"),
            SpanF1(gold_selectors="labeled_token_spans:layer_name=entity_types",
                   system_selectors="labeled_token_spans:layer_name=predicted_entity_types"),
        ]).evaluate(gold, system)
        self.assertEqual(result, {"accuracy": 1.0, "span_f1": 1.0})

        with self.assertRaises(linpipe.LinPipeError):
            Accuracy(selectors="labeled_tokens:layer_name=tags").evaluate(gold, system)

    def test_selectors_fallback(self) -> None:
        gold = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "LOC")]))
        system = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "ORG")], prefix="predicted_"))
        entities, predicted = "labeled_token_spans:layer_name=entity_types", "labeled_token_spans:layer_name=predicted_entity_types"

        # Both views default to `selectors`; an explicit gold or system selector overrides it for its side only.
        metric = SpanF1()
        self.assertEqual((metric.gold_selectors, metric.system_selectors), ("labeled_token_spans", "labeled_token_spans"))
        metric = SpanF1(selectors=entities, system_selectors=predicted)
        self.assertEqual((metric.gold_selectors, metric.system_selectors), (entities, predicted))

        # Only `name` and `selectors` are positional; the selectors of a single side must be given by keyword.
        with self.assertRaises(TypeError):
            SpanF1("ner", entities, predicted)
        with self.assertRaises(TypeError):
            Accuracy("upos", "labeled_tokens", "labeled_tokens")

        self.assertAlmostEqual(SpanF1().evaluate(gold, system)["span_f1"], 1 / 2)
        with self.assertRaises(linpipe.LinPipeError):
            SpanF1(selectors=entities).evaluate(gold, system)
        self.assertAlmostEqual(SpanF1(selectors=entities, system_selectors=predicted).evaluate(gold, system)["span_f1"], 1 / 2)
        self.assertAlmostEqual(SpanF1(selectors=entities, gold_selectors=predicted).evaluate(system, gold)["span_f1"], 1 / 2)

    def test_evaluation_reused_for_different_corpora(self) -> None:
        evaluation = Evaluation([SpanF1("ner")])
        gold = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER"), (4, 6, "LOC")]))
        partial = make_corpus(make_document(SENTENCE, spans=[(0, 2, "PER")]))
        self.assertAlmostEqual(evaluation.evaluate(gold, gold)["ner"], 1.0)
        self.assertAlmostEqual(evaluation.evaluate(gold, partial)["ner"], 2 / 3)

    def test_custom_metric(self) -> None:
        class DocumentCount(Metric):
            NAME = ""
            VALUES = ("documents", "gold_tokens")
            DEFAULT_VALUES = ("documents",)
            DEFAULT_SELECTORS = ""

            def compute_values(self, gold: linpipe.Corpus, system: linpipe.Corpus) -> dict[str, float]:
                return {"documents": float(len(gold.documents())), "gold_tokens": 0.0}

        class Broken(DocumentCount):
            def compute_values(self, gold: linpipe.Corpus, system: linpipe.Corpus) -> dict[str, float]:
                return {}

        gold = make_corpus(make_document(SHORT, SHORT_TAGS), make_document(SHORT, SHORT_TAGS))
        system = make_corpus(make_document(SHORT, SHORT_TAGS), make_document(SHORT, SHORT_TAGS))
        self.assertEqual(Evaluation([DocumentCount(), Accuracy()]).evaluate(gold, system), {"documents": 2.0, "accuracy": 1.0})
        self.assertEqual(DocumentCount("corpus", values=DocumentCount.VALUES).evaluate(gold, system),
                         {"corpus_documents": 2.0, "corpus_gold_tokens": 0.0})
        with self.assertRaisesRegex(ValueError, "did not compute the values documents"):
            Broken().evaluate(gold, system)

    def test_result(self) -> None:
        gold = make_corpus(make_document(SHORT, SHORT_TAGS, [(0, 1, "LOC")]))
        system = make_corpus(make_document(SHORT, SHORT_TAGS, [(0, 1, "LOC")]))

        result = Evaluation([SpanF1(), Accuracy()]).evaluate(gold, system)
        self.assertIs(type(result), dict)
        self.assertEqual(list(result), ["span_f1", "accuracy"])
        self.assertNotIn("span_recall", result)
        self.assertEqual(Evaluation.to_string(result), "span_f1: 100.00%, accuracy: 100.00%")

        logs = {"epoch": 1}
        for name in ["dev-en", "dev-de"]:
            logs |= Evaluation([Accuracy()]).evaluate(gold, system, f"{name}:")
        self.assertEqual(logs, {"epoch": 1, "dev-en:accuracy": 1.0, "dev-de:accuracy": 1.0})
        self.assertEqual(Evaluation.to_string({"dev:a": 0.5, "dev:b": 0.12345}), "dev:a: 50.00%, dev:b: 12.35%")

    def test_errors(self) -> None:
        with self.assertRaisesRegex(ValueError, "documents"):
            Evaluation([Accuracy()]).evaluate(make_corpus(make_document(SHORT, SHORT_TAGS)), make_corpus())
        with self.assertRaisesRegex(ValueError, "documents"):
            Accuracy().evaluate(make_corpus(make_document(SHORT, SHORT_TAGS)), make_corpus())

        gold = make_corpus(make_document(SENTENCE, SENTENCE_TAGS), make_document(SHORT, SHORT_TAGS))
        system = make_corpus(make_document(SENTENCE, SENTENCE_TAGS), make_document("Praha is big .".split(), SHORT_TAGS))
        with self.assertRaisesRegex(ValueError, "Accuracy on document 1.*'Prague'.*'Praha'"):
            Accuracy().evaluate(gold, system)
        with self.assertRaisesRegex(ValueError, "LabeledTokensView"):
            Accuracy(selectors="token_spans").evaluate(gold, system)
        with self.assertRaisesRegex(ValueError, "No metrics"):
            Evaluation([])
        with self.assertRaisesRegex(TypeError, "Metric instances.*'accuracy'"):
            Evaluation([Accuracy(), "accuracy"])
        with self.assertRaisesRegex(TypeError, "Metric instances"):
            Evaluation([Accuracy])
        with self.assertRaisesRegex(ValueError, "Unknown values accuracy of SpanF1"):
            SpanF1(values=["f1", "accuracy"])
        with self.assertRaisesRegex(ValueError, "No values"):
            SpanF1(values=[])
        with self.assertRaisesRegex(ValueError, "unique.*accuracy"):
            Evaluation([Accuracy(), Accuracy(selectors="labeled_tokens:tagset=upos")])
        with self.assertRaisesRegex(ValueError, "unique.*span_f1"):
            Evaluation([SpanF1(values=["recall", "f1"]), SpanF1()])
        with self.assertRaisesRegex(ValueError, "unique.*upos"):
            Evaluation([Accuracy("upos"), SpanF1("upos")])


if __name__ == "__main__":
    unittest.main()

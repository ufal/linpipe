# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Tests of the linpipe.training.nametag4.dataset module."""

import collections
import contextlib
import io
import os
import tempfile
import unittest
from collections.abc import Sequence

import linpipe
import minnt
import tokenizers
import torch
from tokenizers import decoders, models, pre_tokenizers, processors, trainers

from linpipe.training.nametag4.dataset import (
    IGNORE, PAD, UNKNOWN, CorporaSampler, NameTag4Dataset, NameTag4Mappings, NameTag4TransformedDataset,
    NestedSpanF1, decode_nested_bio, encode_nested_bio)
from linpipe.training.evaluation import Evaluation, SpanF1

from documents import make_corpus, make_document

TEXTS = ["John Smith sleeps in New York .", "Prague is big .", "Mary works for Google in London ."]


def make_wordpiece_tokenizer() -> tokenizers.Tokenizer:
    """A tiny BERT-like WordPiece tokenizer, adding `[CLS] ... [SEP]`."""
    tokenizer = tokenizers.Tokenizer(models.WordPiece(unk_token="[UNK]"))
    tokenizer.pre_tokenizer = pre_tokenizers.Whitespace()
    tokenizer.train_from_iterator(TEXTS * 10, trainers.WordPieceTrainer(
        vocab_size=60, special_tokens=["[PAD]", "[UNK]", "[CLS]", "[SEP]"], show_progress=False))
    tokenizer.post_processor = processors.BertProcessing(("[SEP]", 3), ("[CLS]", 2))
    return tokenizer


def make_byte_level_tokenizer() -> tokenizers.Tokenizer:
    """A tiny RoBERTa-like byte-level BPE tokenizer without `add_prefix_space`, adding `<s> ... </s>`."""
    tokenizer = tokenizers.Tokenizer(models.BPE(unk_token="<unk>"))
    tokenizer.pre_tokenizer = pre_tokenizers.ByteLevel(add_prefix_space=False)
    tokenizer.decoder = decoders.ByteLevel()
    tokenizer.train_from_iterator(TEXTS * 10, trainers.BpeTrainer(
        vocab_size=300, special_tokens=["<s>", "<pad>", "</s>", "<unk>"],
        initial_alphabet=pre_tokenizers.ByteLevel.alphabet(), show_progress=False))
    tokenizer.post_processor = processors.RobertaProcessing(("</s>", 2), ("<s>", 0))
    return tokenizer


class TestNameTag4Dataset(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.tokenizer = make_wordpiece_tokenizer()

    def dataset(self, corpora: Sequence[linpipe.Corpus], **kwargs) -> NameTag4Dataset:
        with contextlib.redirect_stderr(io.StringIO()):
            return NameTag4Dataset(corpora, self.tokenizer, **kwargs)

    def labels(self, dataset: NameTag4Dataset, index: int = 0) -> list[str]:
        return [dataset.mappings.decode_label(label) for label in dataset[index][1]]

    def test_bio_labels(self) -> None:
        dataset = self.dataset([make_corpus(make_document(
            "John Smith sleeps in New York .".split(), ner=["B-PER", "I-PER", "O", "O", "B-LOC", "I-LOC", ""]))])
        self.assertEqual(len(dataset), 1)
        self.assertEqual(dataset[0][0], "John Smith sleeps in New York .".split())
        self.assertEqual(self.labels(dataset), ["B-PER", "I-PER", "O", "O", "B-LOC", "I-LOC", "O"])
        self.assertEqual(list(dataset.mappings.labels), ["O", "B-PER", "I-PER", "B-LOC", "I-LOC"])

    def test_iob_and_invalid_bio_become_bio(self) -> None:
        expected = ["B-PER", "I-PER", "O", "B-PER", "B-PER"]
        for encoding, ner, selectors in [
            ("IOB", ["I-PER", "I-PER", "O", "I-PER", "B-PER"], "layer_name=ner"),
            ("BIO", ["I-PER", "I-PER", "O", "I-PER", "B-PER"], "labeled_tokens:span_encoding=BIO"),
        ]:
            with self.subTest(encoding=encoding):
                document = make_document("a b c d e".split(), ner=ner, ner_encoding=encoding)
                dataset = self.dataset([make_corpus(document)], labels_selectors=selectors)
                self.assertEqual(self.labels(dataset), expected)

        with self.assertRaisesRegex(ValueError, "not a valid BIO label"):
            self.dataset([make_corpus(make_document(["a"], ner=["PER"]))])

    def test_nested_spans_are_linearized(self) -> None:
        document = make_document("Bank of China .".split(), spans=[(0, 3, "ORG"), (2, 3, "LOC"), (2, 3, "LOC")])
        dataset = self.dataset([make_corpus(document)], labels_selectors="labeled_token_spans")
        self.assertEqual(self.labels(dataset), ["B-ORG", "I-ORG", "I-ORG|B-LOC|B-LOC", "O"])

    def test_same_type_crossing_spans_are_reported(self) -> None:
        document = make_document("a b c".split(), spans=[(0, 2, "PER"), (1, 3, "PER")])
        with contextlib.redirect_stderr(io.StringIO()) as stderr:
            dataset = NameTag4Dataset([make_corpus(document)], self.tokenizer, labels_selectors="labeled_token_spans")
        self.assertEqual(self.labels(dataset), ["B-PER", "I-PER|B-PER", "I-PER"])
        self.assertIn("Found 2 crossing spans of the same type", stderr.getvalue())

    def test_nested_bio_labels_are_canonicalized(self) -> None:
        document = make_document("Bank of China .".split(), ner=["B-ORG", "I-ORG", "B-LOC|I-ORG", "O"],
                                 ner_encoding="NESTED_BIO")
        self.assertEqual(self.labels(self.dataset([make_corpus(document)])), ["B-ORG", "I-ORG", "I-ORG|B-LOC", "O"])

    def test_default_labels_are_the_latest_span_encoded_layer(self) -> None:
        document = make_document("Bank of China".split(), ner=["B-ORG", "I-ORG", "I-ORG"])
        words = document.create_view("tokens")
        for name, encoding, labels in [("nested", "NESTED_BIO", ["B-ORG", "I-ORG", "I-ORG|B-LOC"]),
                                       ("upos", "NONE", ["PROPN", "ADP", "PROPN"])]:
            layer = linpipe.LabeledTokensLayer(name, words, "conll", encoding)
            for label in labels:
                layer.add_label(label)
            document.add_layer(layer)
        self.assertEqual(self.labels(self.dataset([make_corpus(document)])), ["B-ORG", "I-ORG", "I-ORG|B-LOC"])

        with self.assertRaisesRegex(ValueError, "No labeled tokens layer"):
            self.dataset([make_corpus(make_document("a b".split(), tags=["X", "Y"]))])

    def test_long_documents_are_split_at_word_boundaries(self) -> None:
        words = " ".join(TEXTS * 3).split()
        dataset = self.dataset([make_corpus(make_document(words, ner=["O"] * len(words)))], max_length=16)
        windows = dataset.windows[:, 2:].tolist()
        self.assertGreater(len(windows), 1)
        self.assertEqual(windows[0][0], 0)
        self.assertEqual(windows[-1][1], len(words))
        self.assertTrue(all(left[1] == right[0] for left, right in zip(windows, windows[1:])))
        self.assertTrue(all(len(dataset.encode(dataset[i][0])[0]) <= 16 for i in range(len(dataset))))

    def test_dev_does_not_extend_mappings(self) -> None:
        train = self.dataset([make_corpus(make_document(["Mary"], ner=["B-PER"]))])
        dev = self.dataset([make_corpus(make_document(["Mary", "Google"], ner=["B-PER", "B-ORG"]))],
                           mappings=train.mappings)
        self.assertEqual(list(train.mappings.labels), ["O", "B-PER"])
        self.assertEqual(dev[0][1].tolist(), [train.mappings.labels.index("B-PER"), UNKNOWN])

    def test_multiple_and_repeated_tagsets(self) -> None:
        conll1 = make_corpus(make_document(["Mary"], ner=["B-PER"], tagset="conll"))
        uner = make_corpus(make_document(["Mary"], ner=["B-PER"], tagset="uner"))
        conll2 = make_corpus(make_document(["Paris"], ner=["B-MISC"], tagset="conll"))
        dataset = self.dataset([conll1, uner, conll2])

        mappings = dataset.mappings
        self.assertEqual(mappings.tagsets, ["conll", "uner"])
        self.assertEqual(mappings.tagset_labels(), {"conll": ["B-PER", "B-MISC"], "uner": ["B-PER"]})
        self.assertEqual([dataset[i][2] for i in range(len(dataset))], [1, 2, 1])
        allowed = {tagset: {mappings.labels.string(j) for j in range(len(mappings.labels))
                            if dataset.tagset_masks[1 + i, j] == 0} for i, tagset in enumerate(mappings.tagsets)}
        self.assertEqual(allowed, {"conll": {"O", "conll:B-PER", "conll:B-MISC"}, "uner": {"O", "uner:B-PER"}})

        with self.assertRaisesRegex(ValueError, "Unknown tagset"):
            self.dataset([make_corpus(make_document(["Mary"], ner=["B-PER"], tagset="other"))], mappings=mappings)

    def test_corpus_names(self) -> None:
        corpora = [make_corpus(make_document(["Mary"], ner=["B-PER"])) for _ in range(4)]
        self.assertEqual(self.dataset(corpora).corpus_names, ["1", "2", "3", "4"])
        self.assertEqual(self.dataset(corpora, names=["cnec", "en", "cnec", "cnec"]).corpus_names,
                         ["cnec", "en", "cnec_2", "cnec_3"])
        with self.assertRaisesRegex(ValueError, "Got 2 names for 4 corpora"):
            self.dataset(corpora, names=["cnec", "en"])
        with self.assertRaisesRegex(ValueError, "must not contain ':'"):
            self.dataset(corpora[:1], names=["cnec:2"])
        tagsets = ["a", "b", ""]
        with self.assertRaisesRegex(ValueError, "corpora en have none"):
            self.dataset([make_corpus(make_document(["Mary"], ner=["B-PER"], tagset=tagset)) for tagset in tagsets],
                         names=["cs", "sk", "en"])

    def test_mappings_json(self) -> None:
        dataset = self.dataset([make_corpus(make_document(["Mary"], ner=["B-PER"], tagset=tagset))
                                for tagset in ["a", "b"]])
        with tempfile.TemporaryDirectory() as directory:
            path = os.path.join(directory, "mappings.json")
            dataset.mappings.save(path)
            loaded = NameTag4Mappings.load(path)
        self.assertEqual(list(loaded.labels), list(dataset.mappings.labels))
        self.assertEqual(loaded.tagsets, dataset.mappings.tagsets)
        self.assertTrue((loaded.tagset_masks() == dataset.tagset_masks).all())

        with self.assertRaisesRegex(ValueError, "do not match"):
            NameTag4Mappings.from_json({"labels": ["O", "a:B-PER"], "tagsets": {"a": ["B-PER"], "b": ["B-PER"]}})

    def test_batches(self) -> None:
        corpus = make_corpus(make_document("Mary works .".split(), ner=["B-PER", "O", "O"]),
                             make_document(["Prague"], ner=["B-LOC"]))
        dataset = self.dataset([corpus])
        (input_ids, start_token_ids, tagset_masks), labels = next(iter(
            NameTag4TransformedDataset(dataset).dataloader(batch_size=2)))

        self.assertEqual(input_ids[:, 0].tolist(), [2, 2])  # [CLS]
        self.assertEqual(start_token_ids.tolist()[1][1:], [PAD, PAD])
        self.assertEqual(labels.tolist()[1][1:], [IGNORE, IGNORE])
        self.assertEqual(tuple(tagset_masks.shape), (2, len(dataset.mappings.labels)))
        first_subwords = [dataset.tokenizer.id_to_token(input_ids[0, i].item()) for i in start_token_ids[0].tolist()]
        self.assertEqual(first_subwords, [dataset.tokenizer.encode(word, add_special_tokens=False).tokens[0]
                                          for word in ["Mary", "works", "."]])

    def test_unknown_labels_and_padding_differ(self) -> None:
        train = self.dataset([make_corpus(make_document("Mary works".split(), ner=["B-PER", "O"]))])
        dev = self.dataset([make_corpus(make_document("Mary works at Google".split(), ner=["B-PER", "O", "O", "B-ORG"]),
                                        make_document(["Mary"], ner=["B-PER"]))], mappings=train.mappings)
        (_, start_token_ids, _), labels = next(iter(NameTag4TransformedDataset(dev).dataloader(batch_size=2)))

        self.assertEqual(labels[0, 3].item(), UNKNOWN)
        self.assertEqual(labels[1, 1:].tolist(), [IGNORE, IGNORE, IGNORE])
        self.assertTrue(((labels != IGNORE) == (start_token_ids != PAD)).all())

        logits = torch.zeros(*labels.shape, len(train.mappings.labels))
        loss = torch.nn.functional.cross_entropy(logits.transpose(1, 2), labels.masked_fill(labels == UNKNOWN, IGNORE))
        self.assertTrue(torch.isfinite(loss))

        unlabeled = self.dataset([make_corpus(make_document("Mary works".split()))], mappings=train.mappings,
                                 labels_selectors=None)
        self.assertEqual(unlabeled[0][1].tolist(), [UNKNOWN, UNKNOWN])

    def test_byte_level_tokenizer_gets_prefix_space(self) -> None:
        with contextlib.redirect_stderr(io.StringIO()) as stderr:
            dataset = NameTag4Dataset([make_corpus(make_document("Mary works .".split(), ner=["B-PER", "O", "O"]))],
                                      make_byte_level_tokenizer())
        self.assertNotIn("Warning", stderr.getvalue())
        input_ids, start_token_ids = dataset.encode(dataset[0][0])
        tokens = [dataset.tokenizer.id_to_token(i) for i in input_ids]
        self.assertEqual((tokens[0], tokens[-1]), ("<s>", "</s>"))
        self.assertTrue(all(tokens[i].startswith("Ġ") for i in start_token_ids))

        with tempfile.TemporaryDirectory() as directory:
            dataset.save_tokenizer(directory)
            self.assertEqual(NameTag4Dataset.load_tokenizer("unused", directory).to_str(), dataset.tokenizer.to_str())


class TestWritingSpans(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.tokenizer = make_wordpiece_tokenizer()

    def dataset(self, max_length: int = 512) -> NameTag4Dataset:
        """Three documents: a long one with nested entities, split into several items with
        entities crossing item boundaries when `max_length` is small; one without words; and a short one."""
        words = " ".join(TEXTS * 3).split()
        ner = ["B-ORG", "I-ORG|B-LOC", "I-ORG"] + ["I-ORG"] * (len(words) - 4) + ["O"]
        corpus = make_corpus(make_document(words, ner=ner, ner_encoding="NESTED_BIO"), make_document([], ner=[]),
                             make_document(["Prague"], ner=["B-LOC"]))
        with contextlib.redirect_stderr(io.StringIO()):
            return NameTag4Dataset([corpus], self.tokenizer, max_length=max_length)

    def test_gold_predictions_evaluate_perfectly(self) -> None:
        dataset = self.dataset(max_length=16)
        self.assertGreater((dataset.windows[:, 1] == 0).sum(), 1)  # the first document is split into several items
        dataset.write_predictions(dataset[i][1] for i in range(len(dataset)))
        corpus = dataset.corpora[0]
        self.assertTrue(all(any(layer.name() == "nametag4_entity_types" for layer in document.layers())
                            for document in corpus.documents()))  # including the document without words

        predicted = corpus.documents()[0].create_view("layer_name=nametag4_entity_types")
        spans = [(predicted.token_spans_view().span(i).start(), predicted.token_spans_view().span(i).end(),
                  predicted.label(i)) for i in range(predicted.num_spans())]
        num_words = corpus.documents()[0].create_view("tokens").num_tokens()
        self.assertEqual(spans, [(0, num_words - 1, "ORG"), (1, 2, "LOC")])

        gold_selectors = dataset.prepare_gold_spans()
        self.assertEqual(gold_selectors, "layer_name=gold_entity_types")
        evaluation = Evaluation([SpanF1(gold_selectors=gold_selectors,
                                        system_selectors="layer_name=nametag4_entity_types")])
        self.assertEqual(set(evaluation.evaluate(corpus, corpus).values()), {1.0})

    def test_gold_spans_are_used_directly(self) -> None:
        document = make_document("Bank of China .".split(), spans=[(0, 3, "ORG"), (2, 3, "LOC")])
        with contextlib.redirect_stderr(io.StringIO()):
            dataset = NameTag4Dataset([make_corpus(document)], self.tokenizer, labels_selectors="labeled_token_spans")
        layers = [layer.name() for layer in document.layers()]
        self.assertEqual(dataset.prepare_gold_spans(), "labeled_token_spans")
        self.assertEqual([layer.name() for layer in document.layers()], layers)

        dataset.write_predictions([dataset[0][1]])
        evaluation = Evaluation([SpanF1(gold_selectors="labeled_token_spans",
                                        system_selectors="layer_name=nametag4_entity_types")])
        self.assertEqual(set(evaluation.evaluate(dataset.corpora[0], dataset.corpora[0]).values()), {1.0})

    def test_gold_spans_errors(self) -> None:
        corpus = make_corpus(make_document("a b".split(), tags=["X", "Y"], ner=["B-PER", "O"]))
        with contextlib.redirect_stderr(io.StringIO()):
            unlabeled = NameTag4Dataset([corpus], self.tokenizer, labels_selectors=None)
            tags = NameTag4Dataset([corpus], self.tokenizer, labels_selectors="layer_name=tags")
            labeled = NameTag4Dataset([corpus], self.tokenizer)
        with self.assertRaisesRegex(ValueError, "created without labels"):
            unlabeled.prepare_gold_spans()
        with self.assertRaisesRegex(ValueError, "do not describe spans"):
            tags.prepare_gold_spans()
        with self.assertRaisesRegex(ValueError, "must not be empty"):
            labeled.prepare_gold_spans(prefix="")
        labeled.prepare_gold_spans()
        with self.assertRaisesRegex(ValueError, "replace=True"):
            labeled.prepare_gold_spans()
        self.assertEqual(labeled.prepare_gold_spans(replace=True), "layer_name=gold_entity_types")

    def test_gold_span_encodings(self) -> None:
        flat = make_corpus(make_document(["Prague"], ner=["B-LOC"]),
                           make_document(["Prague"], ner=["I-LOC"], ner_encoding="IOB"))
        spans = make_corpus(make_document(["Prague"], spans=[(0, 1, "LOC")]))
        with contextlib.redirect_stderr(io.StringIO()):
            dataset = NameTag4Dataset([flat, self.dataset().corpora[0]], self.tokenizer)
            spans_dataset = NameTag4Dataset([spans], self.tokenizer, labels_selectors="labeled_token_spans")
            unlabeled = NameTag4Dataset([flat], self.tokenizer, labels_selectors=None)
        self.assertEqual(dataset.gold_span_encodings(0), {"BIO", "IOB"})
        self.assertEqual(dataset.gold_span_encodings(1), {"NESTED_BIO", "BIO"})
        self.assertEqual(spans_dataset.gold_span_encodings(0), {None})
        with self.assertRaisesRegex(ValueError, "created without labels"):
            unlabeled.gold_span_encodings(0)

    def test_replace_and_errors(self) -> None:
        dataset = self.dataset()
        predictions = [dataset[i][1] for i in range(len(dataset))]
        dataset.write_predictions(predictions)
        with self.assertRaisesRegex(ValueError, "replace=True"):
            dataset.write_predictions(predictions)
        dataset.write_predictions([[0] * len(prediction) for prediction in predictions], replace=True)
        self.assertEqual(dataset.corpora[0].documents()[0].create_view("layer_name=nametag4_entities").num_spans(), 0)
        layer_names = [[layer.name() for layer in document.layers()] for document in dataset.corpora[0].documents()]
        dataset.write_predictions(predictions, replace=True)
        # Replacing adds no layers, e.g., no nametag4_entities_2 by LinPipe's renaming of duplicate names.
        self.assertEqual([[layer.name() for layer in document.layers()] for document in dataset.corpora[0].documents()],
                         layer_names)

        with self.assertRaisesRegex(ValueError, "Got only"):
            dataset.write_predictions(predictions[:-1], replace=True)
        with self.assertRaisesRegex(ValueError, "more predictions"):
            dataset.write_predictions(predictions + predictions[:1], replace=True)
        with self.assertRaisesRegex(ValueError, "labels for"):
            dataset.write_predictions([prediction[:-1] for prediction in predictions], replace=True)
        with self.assertRaisesRegex(ValueError, "must not be empty"):
            dataset.write_predictions(predictions, prefix="")


class TestNestedSpanF1(unittest.TestCase):
    def test_counts(self) -> None:
        mappings = NameTag4Mappings(minnt.Vocabulary(["O", "B-PER", "I-PER", "B-LOC", "I-PER|B-LOC"]))
        gold = torch.tensor([[1, 2, 0, UNKNOWN, 3], [1, 4, 0, IGNORE, IGNORE]])
        system = torch.tensor([[1, 2, 0, 3, 3], [1, 2, 0, 0, 3]])  # the padded prediction 3 is ignored

        metric = NestedSpanF1(mappings)
        metric.update(system, gold)
        # Gold: PER(0,2), LOC(4,5); PER(0,2), LOC(1,2). System: PER(0,2), LOC(3,4), LOC(4,5); PER(0,2).
        self.assertAlmostEqual(metric.compute().item(), 2 * 3 / (4 + 4))

        logits = torch.nn.functional.one_hot(system, len(mappings.labels)).float()
        self.assertAlmostEqual(metric.reset().update(logits, gold).compute().item(), 2 * 3 / (4 + 4))
        self.assertEqual(metric.reset().compute().item(), 0.0)

    def test_duplicates_are_a_multiset(self) -> None:
        mappings = NameTag4Mappings(minnt.Vocabulary(["O", "B-PER", "B-PER|B-PER"]))
        metric = NestedSpanF1(mappings).update(torch.tensor([[2]]), torch.tensor([[1]]))
        self.assertAlmostEqual(metric.compute().item(), 2 * 1 / (1 + 2))


class TestNestedBio(unittest.TestCase):
    def test_round_trip(self) -> None:
        for name, spans in [
            ("flat", [(0, 2, "PER"), (3, 4, "LOC")]),
            ("nested", [(0, 4, "ORG"), (1, 3, "ORG"), (2, 3, "LOC")]),
            ("duplicate", [(0, 2, "PER"), (0, 2, "PER")]),
            ("crossing of different types", [(0, 2, "ORG"), (1, 3, "PER")]),
        ]:
            with self.subTest(name):
                labels = encode_nested_bio(spans, 5)
                self.assertEqual(len(labels), 5)
                self.assertEqual(decode_nested_bio(labels), (spans, 0))
        self.assertEqual(encode_nested_bio([(0, 4, "ORG"), (1, 3, "ORG"), (2, 3, "LOC")], 5),
                         ["B-ORG", "I-ORG|B-ORG", "I-ORG|I-ORG|B-LOC", "I-ORG", "O"])
        # Spans starting on the same word: the outer one first, whatever the input order.
        self.assertEqual(encode_nested_bio([(0, 1, "LOC"), (0, 3, "ORG")], 3), ["B-ORG|B-LOC", "I-ORG", "I-ORG"])

    def test_same_type_crossing_decodes_as_nested(self) -> None:
        labels = encode_nested_bio([(0, 2, "PER"), (1, 3, "PER")], 3)
        self.assertEqual(decode_nested_bio(labels), ([(0, 3, "PER"), (1, 2, "PER")], 0))

    def test_decoding_converts_iob_and_repairs(self) -> None:
        self.assertEqual(decode_nested_bio(["I-PER", "I-PER", "B-PER", "", "I-LOC"]),
                         ([(0, 2, "PER"), (2, 3, "PER"), (4, 5, "LOC")], 2))
        self.assertEqual(decode_nested_bio(["B-ORG", "I-LOC|I-ORG"]), ([(0, 2, "ORG"), (1, 2, "LOC")], 1))

    def test_invalid_input(self) -> None:
        for labels in [["PER"], ["B-"], ["B-PER|"], ["B-PER||I-PER"]]:
            with self.subTest(labels=labels), self.assertRaisesRegex(ValueError, "not a valid BIO label"):
                decode_nested_bio(labels)
        with self.assertRaisesRegex(ValueError, "contains"):
            encode_nested_bio([(0, 1, "A|B")], 1)


class TestCorporaSampler(unittest.TestCase):
    def test_weights(self) -> None:
        for sampling, expected in [
            ("proportional", [0.75, 0.25, 0.0]),
            ("uniform", [0.5, 0.5, 0.0]),
            ("temperature_probs", [0.634, 0.366, 0.0]),
        ]:
            with self.subTest(sampling=sampling):
                weights = CorporaSampler.weights([300, 100, 0], sampling, temperature=2.0)
                self.assertEqual([round(weight, 3) for weight in weights], expected)

    def test_concatenate_is_a_permutation(self) -> None:
        sampler = CorporaSampler([5, 3], "concatenate", seed=42)
        self.assertEqual(sorted(sampler), list(range(8)))

    def test_upsampling_and_epochs(self) -> None:
        sampler = CorporaSampler([100, 10], "uniform", num_samples=2000, seed=42)
        epoch1, epoch2 = list(sampler), list(sampler)
        self.assertNotEqual(epoch1, epoch2)
        counts = collections.Counter(index < 100 for index in epoch1)
        self.assertAlmostEqual(counts[False] / len(epoch1), 0.5, delta=0.05)
        self.assertEqual(set(index for index in epoch1 if index >= 100), set(range(100, 110)))


if __name__ == "__main__":
    unittest.main()

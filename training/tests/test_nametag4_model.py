# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Tests of the linpipe.training.nametag4.model module."""

import contextlib
import io
import os
import tempfile
import unittest

import torch
import transformers

from linpipe.training.evaluation import Evaluation, SpanF1
from linpipe.training.nametag4.dataset import (
    IGNORE, MASKED, UNKNOWN, NameTag4Dataset, NameTag4TransformedDataset)
from linpipe.training.nametag4.model import DEV_OBJECTIVE, NameTag4Model

from documents import make_corpus, make_document
from test_nametag4_dataset import make_wordpiece_tokenizer


class TestNameTag4Model(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.tokenizer = make_wordpiece_tokenizer()
        transformers.utils.logging.disable_progress_bar()
        # A tiny randomly initialized BERT, saved locally, so that no download is needed.
        cls.directory = tempfile.TemporaryDirectory()
        cls.hf_plm = cls.directory.name
        torch.manual_seed(42)
        config = transformers.BertConfig(vocab_size=64, hidden_size=32, num_hidden_layers=1, num_attention_heads=2,
                                         intermediate_size=64, max_position_embeddings=64, pad_token_id=0)
        transformers.BertModel(config).save_pretrained(cls.hf_plm)

    @classmethod
    def tearDownClass(cls) -> None:
        cls.directory.cleanup()

    def dataset(self, *corpora, **kwargs) -> NameTag4Dataset:
        with contextlib.redirect_stderr(io.StringIO()):
            return NameTag4Dataset(corpora, self.tokenizer, max_length=64, **kwargs)

    def model(self, dataset: NameTag4Dataset, **kwargs) -> NameTag4Model:
        torch.manual_seed(42)
        model = NameTag4Model(self.hf_plm, dataset.mappings, dropout=0.0, **kwargs)
        return model.configure_training(epochs=1, steps_per_epoch=1, device="cpu")

    def test_tagset_masks_restrict_predictions(self) -> None:
        dataset = self.dataset(make_corpus(make_document("Mary works .".split(), ner=["B-PER", "O", "O"])),
                               make_corpus(make_document(["Prague"], ner=["B-LOC"], tagset="uner")))
        model = self.model(dataset)
        (inputs, _), = NameTag4TransformedDataset(dataset).dataloader(batch_size=2)
        logits = model.eval()(*inputs)
        self.assertEqual(tuple(logits.shape), (2, 3, len(dataset.mappings.labels)))

        uner = [dataset.mappings.labels.index(label) for label in ["O", "uner:B-LOC"]]
        others = [i for i in range(len(dataset.mappings.labels)) if i not in uner]
        self.assertTrue((logits[1, :, others] < MASKED / 2).all())
        predictions = list(model.predict(NameTag4TransformedDataset(dataset).dataloader(batch_size=2),
                                         data_with_labels=True, as_numpy=True))
        self.assertEqual([len(prediction) for prediction in predictions], [3, 1])
        self.assertIn(predictions[1][0], uner)

    def test_loss_ignores_unknown_labels(self) -> None:
        train = self.dataset(make_corpus(make_document("Mary works".split(), ner=["B-PER", "O"])))
        dev = self.dataset(make_corpus(make_document("Mary works at Google".split(),
                                                     ner=["B-PER", "O", "O", "B-ORG"])), mappings=train.mappings)
        model = self.model(train)
        (inputs, labels), = NameTag4TransformedDataset(dev).dataloader(batch_size=1)
        self.assertIn(UNKNOWN, labels.tolist()[0])

        logits = model.eval()(*inputs)
        loss = model.compute_loss(logits, labels, *inputs)
        expected = torch.nn.functional.cross_entropy(
            logits.transpose(1, 2), labels.masked_fill(labels == UNKNOWN, IGNORE))
        self.assertAlmostEqual(loss.item(), expected.item(), places=5)
        with self.assertRaises((IndexError, RuntimeError)):
            model.loss(logits, labels)  # without the replacement, UNKNOWN is an invalid target

    def test_training_prediction_and_checkpoint(self) -> None:
        corpus = make_corpus(make_document("John Smith sleeps in New York .".split(),
                                           ner=["B-PER", "I-PER", "O", "O", "B-LOC|B-ORG", "I-LOC|I-ORG", "O"],
                                           ner_encoding="NESTED_BIO"),
                             make_document("Mary works for Google .".split(), ner=["B-PER", "O", "O", "B-ORG", "O"]))
        dataset = self.dataset(corpus)
        loader = NameTag4TransformedDataset(dataset).dataloader(batch_size=2)

        torch.manual_seed(42)
        model = NameTag4Model(self.hf_plm, dataset.mappings, dropout=0.0)
        model.configure_training(epochs=40, steps_per_epoch=len(loader), learning_rate=3e-3, warmup_epochs=0,
                                 device="cpu")
        with tempfile.TemporaryDirectory() as directory:
            checkpoint = os.path.join(directory, "weights.pt")
            with contextlib.redirect_stderr(io.StringIO()), contextlib.redirect_stdout(io.StringIO()):
                logs = model.fit_corpora(loader, 40, {"toy": loader}, checkpoint_path=checkpoint, console=0)
            self.assertIn(DEV_OBJECTIVE, logs)
            self.assertIn("dev_toy:span_f1", logs)
            self.assertTrue(os.path.isfile(checkpoint))
            # The model ends with the best weights, which are the saved ones.
            best = torch.load(checkpoint, weights_only=True)
            self.assertTrue(all(torch.equal(value, best[key]) for key, value in model.state_dict().items()))

            # The model memorizes the two documents, including the nested entities.
            predictions = list(model.predict(loader, data_with_labels=True, as_numpy=True))
            self.assertEqual([len(prediction) for prediction in predictions], [7, 5])
            dataset.write_predictions(predictions)
            evaluation = Evaluation([SpanF1(gold_selectors=dataset.prepare_gold_spans(),
                                            system_selectors="layer_name=nametag4_entity_types")])
            self.assertEqual(set(evaluation.evaluate(corpus, corpus).values()), {1.0})

            # The saved best weights reproduce the predictions without the pre-trained weights.
            loaded = NameTag4Model(self.hf_plm, dataset.mappings, pretrained=False)
            loaded.configure(device="cpu")
            loaded.load_weights(checkpoint)
            reloaded = list(loaded.predict(loader, data_with_labels=True, as_numpy=True))
            self.assertEqual([prediction.tolist() for prediction in reloaded],
                             [prediction.tolist() for prediction in predictions])


if __name__ == "__main__":
    unittest.main()

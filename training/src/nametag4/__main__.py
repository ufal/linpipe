# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Entry point for `python -m linpipe.training.nametag4`."""

import importlib.metadata
import os
from collections.abc import Callable, Iterable

import linpipe
import minnt
import tokenizers
import torch
import transformers

from ..evaluation import Evaluation, SpanF1
from .dataset import CorporaSampler, NameTag4Dataset, NameTag4Mappings, NameTag4TransformedDataset
from .model import NameTag4Model
from .options import parse_args
from .make_corpora import make_corpora

MAPPINGS_FILENAME = "mappings.json"
WEIGHTS_FILENAME = "weights.pt"


def oracle_predictions(dataset: NameTag4Dataset) -> list[list[int]]:
    """The gold label ids of every item, as a baseline that should evaluate perfectly.

    Labels unknown to the mappings (`UNKNOWN`) cannot be predicted, so they become the label 0,
    i.e., `O`; on data with such labels, the oracle therefore scores below 100%.
    """
    return [dataset[i][1].clip(min=0).tolist() for i in range(len(dataset))]


def all_outside_predictions(dataset: NameTag4Dataset) -> list[list[int]]:
    """The label 0, i.e., `O`, for every word, as a baseline predicting no entities."""
    return [[0] * len(dataset[i][0]) for i in range(len(dataset))]


BASELINES = {"oracle": oracle_predictions, "all_outside": all_outside_predictions}


def corpus_loaders(dataset: NameTag4Dataset, batch_size: int) -> dict[str, torch.utils.data.DataLoader]:
    """Return a loader for every corpus of the dataset, so that the corpora can be evaluated separately.

    The items of a corpus are consecutive in the dataset, so every loader goes over its range of items.
    """
    transformed, loaders, start = NameTag4TransformedDataset(dataset), {}, 0
    for i, size in enumerate(dataset.corpus_sizes):
        if size:
            loaders[str(i)] = transformed.dataloader(batch_size=batch_size, sampler=range(start, start + size))
        start += size
    return loaders


def evaluate_predictors(dataset: NameTag4Dataset, split: str,
                        predictors: dict[str, Callable[[NameTag4Dataset], Iterable]]) -> None:
    """Write the predictions of every predictor into the documents and evaluate every corpus by SpanF1.

    The predictions of every predictor are written as the `{name}_entities` and
    `{name}_entity_types` layers, so all of them are kept side by side.
    """
    gold_selectors = dataset.prepare_gold_spans()
    for name, predictor in predictors.items():
        dataset.write_predictions(predictor(dataset), prefix=f"{name}_")
        evaluation = Evaluation([SpanF1(gold_selectors=gold_selectors,
                                        system_selectors=f"layer_name={name}_entity_types")])
        for i, corpus in enumerate(dataset.corpora):
            values = evaluation.evaluate(corpus, corpus, prefix=f"{split}_{i}:{name}:")
            print(f"{split.capitalize()} corpus {i}, {name}: {Evaluation.to_string(values)}")


def main(argv: list[str] | None = None) -> None:
    args = parse_args(argv)

    print(f"NameTag 4 training with LinPipe {linpipe.Version.current().as_string()}")
    print(f"Args loaded: {args}")
    minnt.startup(args.seed, args.threads)

    tokenizer = NameTag4Dataset.load_tokenizer(args.hf_plm, load_dirname=args.load_checkpoint)
    max_length = transformers.AutoTokenizer.from_pretrained(args.hf_plm).model_max_length

    # TODO: Read args.train, args.dev and args.test into list[linpipe.Corpus].
    # Until the linpipe pipeline can be called to read input files into
    # list[linpipe.Corpus], these are dummies:
    train_corpora = make_corpora()
    dev_corpora = make_corpora()
    test_corpora = make_corpora()

    # A loaded checkpoint brings its mappings; otherwise, the training data create them.
    mappings = None
    if args.load_checkpoint:
        mappings = NameTag4Mappings.load(os.path.join(args.load_checkpoint, MAPPINGS_FILENAME))

    # Make datasets; dev and test reuse the training mappings and never extend them. Test data
    # are read with their gold labels only for --evaluate_test, as they may have none.
    train = NameTag4Dataset(train_corpora, tokenizer, mappings=mappings, max_length=max_length)
    dev = NameTag4Dataset(dev_corpora, tokenizer, mappings=train.mappings, max_length=max_length)
    test = NameTag4Dataset(test_corpora, tokenizer, mappings=train.mappings, max_length=max_length,
                           labels_selectors="" if args.evaluate_test else None)

    # Make the sampler and loaders; every dev corpus gets its own loader, to be evaluated separately.
    sampler = CorporaSampler(train.corpus_sizes, args.sampling, temperature=args.temperature, seed=args.seed,
                             num_samples=args.steps_per_epoch * args.batch_size if args.steps_per_epoch else None)
    train_loader = NameTag4TransformedDataset(train).dataloader(batch_size=args.batch_size, sampler=sampler)
    dev_loaders = corpus_loaders(dev, args.batch_size)

    # Save what prediction needs to reproduce the inputs: the mappings and the tokenizer.
    model_dir = os.path.join(args.logdir, "model")
    os.makedirs(model_dir, exist_ok=True)
    train.mappings.save(os.path.join(model_dir, MAPPINGS_FILENAME))
    train.save_tokenizer(model_dir)

    # Create, configure, and train the model.
    model = NameTag4Model(args.hf_plm, train.mappings, dropout=args.dropout, pretrained=not args.load_checkpoint)
    model.configure_training(epochs=args.epochs, steps_per_epoch=len(train_loader), learning_rate=args.learning_rate,
                             warmup_epochs=args.warmup_epochs, learning_rate_decay=args.learning_rate_decay,
                             logdir=args.logdir)
    if args.load_checkpoint:
        model.load_weights(os.path.join(args.load_checkpoint, WEIGHTS_FILENAME))
    model.fit_corpora(train_loader, args.epochs, dev_loaders,
                      checkpoint_path=os.path.join(model_dir, WEIGHTS_FILENAME) if args.save_best_checkpoint else None,
                      log_config={key: value for key, value in vars(args).items() if key != "logdir"})

    def nametag4(dataset: NameTag4Dataset) -> Iterable:
        loader = NameTag4TransformedDataset(dataset).dataloader(batch_size=args.batch_size)
        return model.predict(loader, data_with_labels=True)

    # Evaluate the model on the dev data exactly by SpanF1. The test data are evaluated, together
    # with the baselines, only with --evaluate_test; otherwise, only the predictions are written.
    evaluate_predictors(dev, "dev", {"nametag4": nametag4})
    if args.evaluate_test:
        evaluate_predictors(test, "test", {"nametag4": nametag4, **BASELINES})
    else:
        test.write_predictions(nametag4(test), prefix="nametag4_")


if __name__ == "__main__":
    main()

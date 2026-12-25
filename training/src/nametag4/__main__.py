# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Entry point for `python -m linpipe.training.nametag4`."""

import collections
import os
import shutil
import sys

import linpipe
import minnt
import torch
import transformers

from ..evaluation import ConllevalSpanF1, Evaluation, SpanF1
from .dataset import CorporaSampler, NameTag4Dataset, NameTag4Mappings, NameTag4TransformedDataset
from .logdir import create_logdir
from . import reader
from .model import NameTag4Model
from .options import parse_args

MAPPINGS_FILENAME = "mappings.json"
WEIGHTS_FILENAME = "weights.pt"
PREDICTIONS_PREFIX = "nametag4_"


def corpus_loaders(dataset: NameTag4Dataset, batch_size: int) -> dict[str, torch.utils.data.DataLoader]:
    """Return a loader for every corpus of the dataset by its name, so that the corpora can be evaluated separately.

    The items of a corpus are consecutive in the dataset, so every loader goes over its range of items.
    """
    transformed, loaders, start = NameTag4TransformedDataset(dataset), {}, 0
    for name, size in zip(dataset.corpus_names, dataset.corpus_sizes):
        if size:
            loaders[name] = transformed.dataloader(batch_size=batch_size, sampler=range(start, start + size))
        start += size
    return loaders


def predict(model: NameTag4Model, dataset: NameTag4Dataset, split: str, batch_size: int, evaluate: bool) -> None:
    """Write the predictions of the model into the documents, and optionally evaluate every corpus.

    Every corpus is evaluated by SpanF1 and, when its gold labels are flat (BIO or IOB), also by
    ConllevalSpanF1, which refuses nested entities; the latter needs Perl, without which it is skipped.
    Then the macro average of every metric over the corpora evaluated by it is printed.
    """
    loader = NameTag4TransformedDataset(dataset).dataloader(batch_size=batch_size)
    dataset.write_predictions(model.predict(loader, data_with_labels=True), prefix=PREDICTIONS_PREFIX)
    if evaluate:
        selectors = {"gold_selectors": dataset.prepare_gold_spans(),
                     "system_selectors": f"layer_name={PREDICTIONS_PREFIX}entity_types"}
        span_f1, conlleval = Evaluation([SpanF1(**selectors)]), Evaluation([ConllevalSpanF1(**selectors)])
        perl = shutil.which("perl") is not None
        if not perl:
            print(f"Warning: Perl not found, so the {split} corpora are not evaluated by conlleval", file=sys.stderr)
        scores = collections.defaultdict(list)
        for i, (name, corpus) in enumerate(zip(dataset.corpus_names, dataset.corpora)):
            prefix = f"{split}_{name}:"
            values = span_f1.evaluate(corpus, corpus, prefix=prefix)
            if perl and dataset.gold_span_encodings(i) <= {"BIO", "IOB"}:
                values |= conlleval.evaluate(corpus, corpus, prefix=prefix)
            print(f"{split.capitalize()} corpus {name}: {Evaluation.to_string(values)}")
            for key, value in values.items():
                scores[key.removeprefix(prefix)].append(value)

        macro = {f"{split}:macro_{metric}": sum(values) / len(values) for metric, values in scores.items()}
        partial = [f"{metric} over {len(values)} of {len(dataset.corpora)} corpora"
                   for metric, values in scores.items() if len(values) < len(dataset.corpora)]
        print(f"{split.capitalize()} macro average: {Evaluation.to_string(macro)}"
              + (f" ({', '.join(partial)})" if partial else ""))


def main(argv: list[str] | None = None) -> None:
    # Flush every line.
    sys.stdout.reconfigure(line_buffering=True)

    args = parse_args(argv)
    if not args.train:
        raise SystemExit("NameTag 4 training needs training data, given by --train or by the datasets of --config")

    print(f"NameTag 4 training with LinPipe {linpipe.Version.current().as_string()}")
    print(f"Args loaded: {args}")
    minnt.startup(args.seed, args.threads)

    # Every run writes into its own new directory inside --logdir, so that runs can run in parallel.
    args.logdir = create_logdir(args)

    tokenizer = NameTag4Dataset.load_tokenizer(args.hf_plm, load_dirname=args.load_checkpoint)
    max_length = transformers.AutoTokenizer.from_pretrained(args.hf_plm).model_max_length

    # Read the data, one corpus per file. Test data are read with their gold labels only for
    # --evaluate_test, as they may have none.
    # TODO: Replace the temporary reader by the LinPipe pipeline once it can read these files.
    train_corpora = reader.read(args.train, args.tagsets)
    dev_corpora = reader.read(args.dev, args.tagsets) if args.dev else []
    test_corpora = reader.read(args.test, args.tagsets, labels=args.evaluate_test) if args.test else []

    # A loaded checkpoint brings its mappings; otherwise, the training data create them.
    mappings = None
    if args.load_checkpoint:
        mappings = NameTag4Mappings.load(os.path.join(args.load_checkpoint, MAPPINGS_FILENAME))

    # Make datasets, naming the corpora by --corpus; dev and test reuse the training mappings and never extend them.
    names = args.corpus.split(",") if args.corpus else None
    train = NameTag4Dataset(train_corpora, tokenizer, mappings=mappings, names=names, max_length=max_length)
    dev, test = None, None
    if dev_corpora:
        dev = NameTag4Dataset(dev_corpora, tokenizer, mappings=train.mappings, names=names, max_length=max_length)
    if test_corpora:
        test = NameTag4Dataset(test_corpora, tokenizer, mappings=train.mappings, names=names, max_length=max_length,
                               labels_selectors="" if args.evaluate_test else None)

    # Make the sampler and loaders; every dev corpus gets its own loader, to be evaluated separately.
    sampler = CorporaSampler(train.corpus_sizes, args.sampling, temperature=args.temperature, seed=args.seed,
                             num_samples=args.steps_per_epoch * args.batch_size if args.steps_per_epoch else None)
    train_loader = NameTag4TransformedDataset(train).dataloader(batch_size=args.batch_size, sampler=sampler)
    dev_loaders = corpus_loaders(dev, args.batch_size) if dev is not None else None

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

    # Predict the dev and test data, evaluating them exactly by SpanF1: the dev data always,
    # the test data only with --evaluate_test, as they may have no gold labels.
    if dev is not None:
        predict(model, dev, "dev", args.batch_size, evaluate=True)
    if test is not None:
        predict(model, test, "test", args.batch_size, evaluate=args.evaluate_test)


if __name__ == "__main__":
    main()

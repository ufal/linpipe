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

import linpipe
import minnt
import tokenizers
import transformers

from .dataset import CorporaSampler, NameTag4Dataset, NameTag4Mappings, NameTag4TransformedDataset
from .options import parse_args
from .make_corpora import make_corpora


def main(argv: list[str] | None = None) -> None:
    args = parse_args(argv)

    print(f"NameTag 4 training with LinPipe {linpipe.Version.current().as_string()}")
    print(f"Args loaded: {args}")

    tokenizer = NameTag4Dataset.load_tokenizer(args.hf_plm, load_dirname=args.load_checkpoint)
    max_length = transformers.AutoTokenizer.from_pretrained(args.hf_plm).model_max_length

    # TODO: Read args.train, args.dev and args.test into list[linpipe.Corpus].
    # Until the linpipe pipeline can be called to read input files into
    # list[linpipe.Corpus], these are dummies:
    train_corpora = make_corpora()
    dev_corpora = make_corpora()
    test_corpora = make_corpora()

    # Make datasets; dev reuses the training mappings and never extends them.
    train = NameTag4Dataset(train_corpora, tokenizer, max_length=max_length)
    dev = NameTag4Dataset(dev_corpora, tokenizer, mappings=train.mappings, max_length=max_length)
    test = NameTag4Dataset(test_corpora, tokenizer, mappings=train.mappings, max_length=max_length)

    # Make the sampler and loaders.
    sampler = CorporaSampler(train.corpus_sizes, args.sampling, temperature=args.temperature, seed=args.seed,
                             num_samples=args.steps_per_epoch * args.batch_size if args.steps_per_epoch else None)
    train_loader = NameTag4TransformedDataset(train).dataloader(batch_size=args.batch_size, sampler=sampler)
    dev_loader = NameTag4TransformedDataset(dev).dataloader(batch_size=args.batch_size)
    test_loader = NameTag4TransformedDataset(test).dataloader(batch_size=args.batch_size)

    # TODO: make NameTag4Model
    # TODO: predict with NameTag4Model

    # Save what prediction needs to reproduce the inputs: the mappings and the tokenizer.
    model_dir = os.path.join(args.logdir, "model")
    os.makedirs(model_dir, exist_ok=True)
    train.mappings.save(os.path.join(model_dir, "mappings.json"))
    train.save_tokenizer(model_dir)


if __name__ == "__main__":
    main()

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

import linpipe
import minnt
import seqeval.metrics
import tokenizers
import torch
import transformers

from .options import parse_args
from .make_corpora import corpora


def main(argv: list[str] | None = None) -> None:
    args = parse_args(argv)

    print(f"NameTag 4 training with LinPipe {linpipe.Version.current().as_string()},"
          f" torch version {torch.__version__} and minnt version {minnt.__version__}")
    print(f"Using transformers {transformers.__version__}, tokenizers {tokenizers.__version__}"
          f" and seqeval {importlib.metadata.version(seqeval.__name__)}")
    print(f"Args loaded: {args}")

    # TODO: Read args.train, args.dev and args.test into list[linpipe.Corpus].
    # Until the linpipe pipeline can be called to read input files into
    # list[linpipe.Corpus], this is a dummy:
    train_corpora = corpora

    for c, corpus in enumerate(corpora):
        for d, document in enumerate(corpus.documents()):
            print(f"=== corpus {c}, document {d} ===")
            for layer in document.layers():
                print(layer.to_json(2))


if __name__ == "__main__":
    main()

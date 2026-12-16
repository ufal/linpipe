# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Command-line options of NameTag 4 training, optionally loaded from a TOML config.

The command-line arguments are similar as in NameTag 3. Additionally, `--config`
loads a TOML file, whose values replace the defaults; explicitly given command-line
arguments in turn override the config values. Therefore, a config can describe an
experiment, while hyperparameters can still be varied on the command line.

The TOML config may contain:
- any NameTag option as a top-level key, e.g., `epochs = 30`; the comma-separated
  options (`corpus`, `train_data`, `dev_data`, `test_data`, `tagsets`) may also be
  given as arrays of strings;
- an array of `[[datasets]]` tables, one per dataset, which is expanded into the
  positionally aligned `corpus`, `tagsets`, `train_data`, `dev_data`, and `test_data`
  options. Each table has the keys:
  - `corpus` (required): the corpus name;
  - `tagset` (optional, but then for all datasets or for none);
  - `train`, `dev`, `test` (optional): the data files, by default
    `{corpus}/{split}.conll` for every split in `dataset_splits`;
  relative paths are resolved against `data_root`. The order of the datasets is
  kept, and a dataset can be listed multiple times to upsample it;
- `data_root` (optional): the directory with the datasets;
- `dataset_splits` (optional): the splits every dataset has, by default
  `["train", "dev", "test"]`.

Example:
    ```toml
    epochs = 30
    hf_plm = "xlm-roberta-large"
    default_tagset = "none"
    tagsets_description = "Czech was trained with the conll tagset, all other languages with uner."
    data_root = "data_preprocessed"

    [[datasets]]
    corpus = "czech-CNEC2.0-conll"
    tagset = "conll"

    [[datasets]]
    corpus = "english-UNER_English-EWT-uner"
    tagset = "uner"
    ```
"""

import argparse
import difflib
import os
import tomllib
from collections.abc import Sequence
from typing import Any

DATASET_OPTIONS = ["corpus", "tagsets", "train_data", "dev_data", "test_data"]
"""The comma-separated options describing the positionally aligned datasets."""

DATASET_KEYS = {"corpus", "tagset", "train", "dev", "test"}
"""The allowed keys of a `[[datasets]]` table."""

CONFIG_ONLY_KEYS = {"datasets", "data_root", "dataset_splits"}
"""The top-level config keys that are not command-line options."""

SPLITS = ["train", "dev", "test"]
"""The data splits, corresponding to the `{split}_data` options."""


def tagset_or_none(value: str) -> str | None:
    """Convert the `none` value (case-insensitively) of `--default_tagset` to `None`."""
    return None if value.lower() == "none" else value


def create_parser() -> argparse.ArgumentParser:
    """Create the argument parser with the NameTag 3 options and `--config`."""
    parser = argparse.ArgumentParser(prog="python -m linpipe.training.nametag4")
    parser.add_argument("--batch_size", default=64, type=int, help="Batch size.")
    parser.add_argument("--best_weights_device", default="auto", choices=["auto", "gpu", "cpu", "disk"],
                        help="Where to temporarily store the best checkpoint's weights during training. 'auto' (default) keeps them on "
                             "the current model device.")
    parser.add_argument("--checkpoint_filename", default="checkpoint.weights.h5", type=str, help="Checkpoint filename.")
    parser.add_argument("--config", default=None, type=str,
                        help="TOML config with option values and datasets; explicitly given command-line arguments override it.")
    parser.add_argument("--context_type", default="split_document", choices=["max_context", "sentence", "document", "split_document"],
                        help="Context type to add to sentence.")
    parser.add_argument("--corpus", default=None, type=str,
                        help="Corpus name. If given for training, the corpus name will be saved with the model.")
    parser.add_argument("--debug_memory", default=False, action="store_true",
                        help="If enabled, GPU memory is traced during training for debugging.")
    parser.add_argument("--decoding", default="classification", choices=["classification", "seq2seq"], help="Decoding head.")
    parser.add_argument("--default_tagset", default="conll", type=tagset_or_none, choices=["conll", "uner", "onto", None],
                        help="Default tagset to use if --tagsets is used during training. Saved with the model as a fallback tagset for "
                             "dev/test data predicted later without --tagsets specified. May be set to None (pass --default_tagset=none) "
                             "during training if a --tagsets_description is provided instead, in which case no fallback tagset is stored "
                             "with the model.")
    parser.add_argument("--dev_data", default=None, type=str, help="Dev data.")
    parser.add_argument("--dropout", default=0.5, type=float, help="Dropout rate.")
    parser.add_argument("--epochs", default=10, type=int, help="Number of epochs.")
    parser.add_argument("--epochs_frozen", default=0, type=int, help="Number of pretraining epochs with frozen transformer.")
    parser.add_argument("--evaluate_test_data", default=False, action="store_true",
                        help="If enabled, a second, tab-separated column with gold data is expected. By default, only one input column is"
                             " expected.")
    parser.add_argument("--gradient_accumulation_steps", default=None, type=int,
                        help="If an int, model & optimizer variables will not be updated at every step; instead they will be updated "
                             "every gradient_accumulation_steps steps, using the average value of the gradients since the last update.")
    parser.add_argument("--keep_original_casing", default=False, action="store_true",
                        help="If enabled, turns truecasing off, i.e., keeps original casing in data.")
    parser.add_argument("--latent_dim", default=256, type=int, help="RNN decoder hidden dim.")
    parser.add_argument("--learning_rate", default=1e-4, type=float, help="Learning rate.")
    parser.add_argument("--learning_rate_decay", default="cosine", choices=["none", "cosine"], help="Learning rate decay strategy.")
    parser.add_argument("--learning_rate_frozen", default=1e-3, type=float, help="Learning rate for frozen pretraining.")
    parser.add_argument("--learning_rate_frozen_decay", default="cosine", choices=["none", "cosine"],
                        help="Learning rate decay strategy for frozen pretraining.")
    parser.add_argument("--logdir", default="logs", type=str, help="Logdir name.")
    parser.add_argument("--max_sentences_train", default=None, type=int, help="Limit number of training sentences (for debugging).")
    parser.add_argument("--max_labels_per_token", default=5, type=int, help="Maximum labels per token.")
    parser.add_argument("--max_tokenizer_length", default=None, type=int, help="Overrides the HuggingFace tokenizer model_max_length.")
    parser.add_argument("--name", default=None, type=str, help="Experiment name.")
    parser.add_argument("--hf_plm", default=None, type=str, help="HF pre-trained model name.")
    parser.add_argument("--load_checkpoint", default=None, type=str, help="Load previously saved checkpoint.")
    parser.add_argument("--lora", default=False, action="store_true", help="Parameter efficient fine-tuning with LoRA.")
    parser.add_argument("--lora_rank", default=16, type=int, help="LoRA rank.")
    parser.add_argument("--postprocess", default=False, action="store_true",
                        help="If enabled, performs a sanity check on the predicted test output to ensure entities are correctly nested "
                             "and unique.")
    parser.add_argument("--remove_optimizer_from_checkpoint", default=False, action="store_true",
                        help="If enabled, removes the optimizer from the loaded checkpoint, saves the checkpoint, and exits.")
    parser.add_argument("--sampling", default="concatenate",
                        choices=["proportional", "uniform", "concatenate", "temperature", "temperature_logits", "temperature_probs"],
                        help="Sampling strategy for multilingual datasets.")
    parser.add_argument("--save_best_checkpoint", default=False, action="store_true", help="Save best checkpoint on dev if set.")
    parser.add_argument("--seed", default=42, type=int, help="Random seed.")
    parser.add_argument("--subword_masking", default=0.0, type=float, help="Mask subwords with the given probability.")
    parser.add_argument("--steps_per_epoch", default=None, type=int, help="Steps per epoch. Default None (epoch iterates over all data).")
    parser.add_argument("--tagsets", default=None, type=str,
                        help="Specifies the tagsets corresponding to the given corpora for multitagset training, separated by commas. "
                             "During training, each tagset is applied to its respective corpus. When used in prediction mode, the output "
                             "will only include valid tags from the specified tagset(s).")
    parser.add_argument("--tagsets_config", default=None, type=str,
                        help="JSON file defining the valid tags for each tagset used with '--tagsets' during multitagset training. See "
                             "NameTag3Dataset.TAGSETS for the expected format and its default content. Only valid for training a new "
                             "model (i.e., without --load_checkpoint); if omitted, NameTag3Dataset.TAGSETS is used.")
    parser.add_argument("--tagsets_description", default=None, type=str,
                        help="Free-text description of the tagsets used for training, e.g., which tagset was applied to which language or"
                             " corpus. Providing this argument during training allows --default_tagset to be set to None instead of a "
                             "specific tagset. The description is saved with the model and printed during inference to inform the user "
                             "about the tagset selection used.")
    parser.add_argument("--temperature", default=2.0, type=float, help="Value of temperature for temperature sampling.")
    parser.add_argument("--test_data", default=None, type=str, help="Test data.")
    parser.add_argument("--time", default=False, action="store_true", help="Measure prediction time.")
    parser.add_argument("--train_data", default=None, type=str, help="Training data.")
    parser.add_argument("--transformer_weights_dtype", type=str, default=None, choices=["float32", "float16", "bfloat16"],
                        help="Override dtype for the transformer's pretrained weights. If unset, uses HuggingFace defaults (typically "
                             "float32). Use 'bfloat16' for XL/XXL on memory-constrained GPUs.")
    parser.add_argument("--threads", default=4, type=int, help="Maximum number of threads to use.")
    parser.add_argument("--warmup_epochs", default=1, type=int, help="Number of warmup epochs.")
    parser.add_argument("--warmup_epochs_frozen", default=1, type=int, help="Number of warmup epochs for frozen pretraining.")
    return parser


def parse_args(argv: Sequence[str] | None = None) -> argparse.Namespace:
    """Parse the command-line arguments, using the values from `--config` as defaults.

    Errors (in the arguments or in the config) are reported via `parser.error`,
    i.e., by printing the usage and exiting.
    """
    parser = create_parser()
    args = parser.parse_args(argv)
    if args.config is None:
        error = check_dataset_options(args)
        if error:
            parser.error(error)
        return args

    try:
        defaults = load_config(args.config, parser)
    except (OSError, tomllib.TOMLDecodeError, ValueError) as error:
        parser.error(f"cannot load config '{args.config}': {error}")

    # The datasets must come either from the config, or from the command line, never from both.
    if any(defaults.get(option) is not None for option in DATASET_OPTIONS):
        if given := [f"--{option}" for option in DATASET_OPTIONS if getattr(args, option) is not None]:
            parser.error(f"the config '{args.config}' describes the datasets, so {', '.join(given)} cannot be given")

    parser.set_defaults(**defaults)
    args = parser.parse_args(argv)
    error = check_dataset_options(args)
    if error:
        parser.error(error)
    return args


def load_config(path: str, parser: argparse.ArgumentParser) -> dict[str, Any]:
    """Load a TOML config and convert it to validated values of the parser options.

    Raises:
      OSError: if the file cannot be read.
      tomllib.TOMLDecodeError: if the file is not a valid TOML.
      ValueError: if the config contains unknown keys or invalid values.
    """
    with open(path, "rb") as config_file:
        config = tomllib.load(config_file)

    actions = {action.dest: action for action in parser._actions if action.dest not in ("help", "config")}
    if unknown := [key for key in config if key not in actions and key not in CONFIG_ONLY_KEYS]:
        raise ValueError("unknown key(s) " + ", ".join(
            key + "".join(f" (did you mean '{match}'?)" for match in difflib.get_close_matches(key, actions, n=1))
            for key in unknown))

    values = {key: convert_value(actions[key], value) for key, value in config.items() if key in actions}
    if "datasets" in config:
        if given := [key for key in DATASET_OPTIONS if key in config]:
            raise ValueError(f"'datasets' cannot be combined with {', '.join(given)}")
        values |= expand_datasets(config["datasets"], config.get("data_root", ""), config.get("dataset_splits", SPLITS))
    elif "data_root" in config or "dataset_splits" in config:
        raise ValueError("'data_root' and 'dataset_splits' can be used only with 'datasets'")
    return values


def convert_value(action: argparse.Action, value: Any) -> Any:
    """Convert a TOML value to a value of the given option, validating its type and choices."""
    key = action.dest
    if isinstance(action, (argparse._StoreTrueAction, argparse._StoreFalseAction)):
        if not isinstance(value, bool):
            raise ValueError(f"'{key}' must be a boolean, not {value!r}")
        return value

    if isinstance(value, list) and key in DATASET_OPTIONS:
        if not value or not all(isinstance(item, str) and item and "," not in item for item in value):
            raise ValueError(f"'{key}' must be a non-empty array of non-empty strings without commas")
        value = ",".join(value)
    if not isinstance(value, (str, int, float)) or isinstance(value, bool):
        raise ValueError(f"'{key}' must be a {'string' if action.type in (None, str) else 'number or string'}, not {value!r}")
    if isinstance(value, float) and action.type is int:
        raise ValueError(f"'{key}' must be an integer, not {value!r}")

    try:
        value = action.type(str(value)) if action.type is not None else str(value)
    except (TypeError, ValueError):
        raise ValueError(f"'{key}' has an invalid value {value!r}") from None
    if action.choices is not None and value not in action.choices:
        raise ValueError(f"'{key}' must be one of {', '.join(map(str, action.choices))}, not {value!r}")
    return value


def expand_datasets(datasets: Any, data_root: Any, splits: Any) -> dict[str, str | None]:
    """Expand the `[[datasets]]` tables into the positionally aligned comma-separated options."""
    if not isinstance(datasets, list) or not datasets or not all(isinstance(dataset, dict) for dataset in datasets):
        raise ValueError("'datasets' must be a non-empty array of tables, i.e., [[datasets]] sections")
    if not isinstance(data_root, str):
        raise ValueError(f"'data_root' must be a string, not {data_root!r}")
    if not isinstance(splits, list) or not all(split in SPLITS for split in splits) or len(set(splits)) != len(splits):
        raise ValueError(f"'dataset_splits' must be an array of distinct values from {', '.join(SPLITS)}, not {splits!r}")

    corpora, tagsets, files = [], [], {split: [] for split in SPLITS}
    for i, dataset in enumerate(datasets, start=1):
        if unknown := sorted(set(dataset) - DATASET_KEYS):
            raise ValueError(f"dataset {i} has unknown key(s) {', '.join(unknown)}")
        for key, value in dataset.items():
            if not isinstance(value, str) or not value or "," in value:
                raise ValueError(f"dataset {i} has an invalid '{key}' value {value!r}; a non-empty string without commas is required")
        if "corpus" not in dataset:
            raise ValueError(f"dataset {i} has no 'corpus'")
        corpus = dataset["corpus"]
        corpora.append(corpus)
        tagsets.append(dataset.get("tagset"))
        for split in SPLITS:
            if split in dataset and split not in splits:
                raise ValueError(f"dataset {i} ({corpus}) specifies '{split}', which is not in 'dataset_splits'")
            if split in splits:
                files[split].append(os.path.join(data_root, dataset.get(split, os.path.join(corpus, f"{split}.conll"))))

    if any(tagsets) and not all(tagsets):
        missing = ", ".join(corpus for corpus, tagset in zip(corpora, tagsets) if not tagset)
        raise ValueError(f"either all datasets or none must have a 'tagset', but it is missing for {missing}")

    return {
        "corpus": ",".join(corpora),
        "tagsets": ",".join(tagsets) if all(tagsets) else None,
        **{f"{split}_data": ",".join(files[split]) if split in splits else None for split in SPLITS},
    }


def check_dataset_options(args: argparse.Namespace) -> str | None:
    """Check that the given comma-separated dataset options have the same number of items.

    Returns:
      An error message, or `None` when the options are consistent.
    """
    lengths = {option: len(getattr(args, option).split(",")) for option in DATASET_OPTIONS if getattr(args, option)}
    if len(set(lengths.values())) > 1:
        return "the comma-separated dataset options must have the same number of items, but got " + ", ".join(
            f"--{option} with {length}" for option, length in lengths.items())
    return None

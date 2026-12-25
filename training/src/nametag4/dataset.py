# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The NameTag 4 dataset: LinPipe corpora as inputs and outputs of a token classification model.

The data flow is split between three classes:

- [NameTag4Dataset][] keeps the given `linpipe.Corpus` objects and, on top of them,
  only a compact index of *windows*: ranges of words of a document whose subwords
  fit into the transformer input. Every document is one item, unless it is longer
  than the transformer input; then it is split at word boundaries into several items
  of greedily maximal length. The split happens here, because the number
  of items must be known before training starts (for `__len__` and for sampling),
  and because `minnt.TransformedDataset.transform` maps one item to exactly one item.
  The dataset also keeps the per-word gold label ids (one small integer per word).
- [NameTag4TransformedDataset][] is a `minnt.TransformedDataset`, whose `transform`
  tokenizes a window into subword ids and the indices of the first subword of every
  word (`start_token_ids`), and whose `collate` pads a batch and adds the tagset masks.
- [CorporaSampler][] samples the items of the individual corpora (temperature sampling
  and others), and is passed to `NameTag4TransformedDataset.dataloader(sampler=...)`.

Label encoding:
    The model is a token classifier with exactly one label per word. Nested and
    overlapping entities are represented by linearized multilabels, the `NESTED_BIO`
    span encoding of LinPipe: the BIO labels of all entities covering a word are joined
    by `|`, ordered as LinPipe orders spans (earlier starting first, outer before inner),
    e.g., `I-ORG|B-LOC` for `China` in `[Bank of [China]LOC]ORG`; see Straková et al.,
    2019, "Neural Architectures for Nested NER through Linearization"
    (https://aclanthology.org/P19-1527/). Without nesting, the labels are plain BIO.

    Every span-encoded input is decoded to spans and encoded again by `encode_nested_bio`,
    so the model is trained on, and therefore predicts, canonical `NESTED_BIO` labels
    (plain BIO for flat data), whatever the encoding of the input:

    - IOB (IOB1) labeled tokens, where an entity starts with `I-` unless it directly
      follows an entity of the same type, are converted; only the number of changed
      labels is printed, the conversion itself is otherwise silent.
    - Invalid BIO or NESTED_BIO, i.e., an `I-` not continuing an entity of the same
      type, is repaired the same way, by starting a new entity.
    - NESTED_BIO labels in a different order (e.g., `B-LOC|B-ORG` above) are reordered.
    - Labeled token spans are encoded with all nested, overlapping, and duplicate spans.
    - The label mappings saved with the model contain the canonical labels only.

    Consequently, predictions are `NESTED_BIO` (plain BIO for flat data) even for IOB
    input data; `decode_nested_bio` converts them to spans. All the encodings describe
    the same entities, so evaluation on entities (e.g., `SpanF1`) is not affected.

    Limitations:

    - Crossing spans of the same type (e.g., `PER` on words 0-1 and `PER` on words 1-2)
      have the same encoding as nested ones (`PER` on words 0-2 containing `PER` on
      word 1), so the model learns and predicts them as nested; their number is printed.
    - Every combination of nested labels is a separate output class, so rare
      combinations are learned poorly, and combinations missing in the training data
      cannot be predicted at all (in dev and test, they become `UNKNOWN`).
    - Entity types must not contain `|`, and in the multitagset setting, tagset names
      must not contain `:`.

A batch is a pair `(input_ids, start_token_ids, tagset_masks), labels`:

- `input_ids`: `[batch, subwords]` subword ids, padded by `PAD`;
- `start_token_ids`: `[batch, words]` index of the first subword of every word in
  `input_ids`, padded by `PAD`;
- `tagset_masks`: `[batch, labels]` with 0 for the labels allowed for the corpus of the
  item and `MASKED` otherwise, to be added to the logits;
- `labels`: `[batch, words]` gold label ids; `UNKNOWN` for real words without a usable
  gold label (labels unknown to the training mappings, or data without labels), and
  `IGNORE` for padding only, so `labels != IGNORE` marks exactly the words.

The labels must not be passed to a loss directly: torch losses reject `UNKNOWN`, so
replace it by `IGNORE` first, e.g., `labels.masked_fill(labels == UNKNOWN, IGNORE)`.
Keeping the two values apart lets metrics distinguish unknown gold labels from padding.

Example:
    ```python
    train = NameTag4Dataset(train_corpora, tokenizer)
    dev = NameTag4Dataset(dev_corpora, tokenizer, mappings=train.mappings)

    sampler = CorporaSampler(train.corpus_sizes, "temperature_probs", temperature=2.0, seed=42)
    train_loader = NameTag4TransformedDataset(train).dataloader(batch_size=8, sampler=sampler)
    dev_loader = NameTag4TransformedDataset(dev).dataloader(batch_size=8)
    ```
"""

import collections
import dataclasses
import json
import math
import os
import sys
import unicodedata
from collections.abc import Iterable, Iterator, Sequence
from typing import Self

import linpipe
import minnt
import numpy as np
import tokenizers
import torch

PAD = -1
"""The padding value of `input_ids` and `start_token_ids`."""

IGNORE = -100
"""The label id of padding, which `torch.nn.CrossEntropyLoss` ignores by default."""

UNKNOWN = -2
"""The label id of real words without a usable gold label: their label is unknown to the
training mappings, or the data have no labels. Replace it by `IGNORE` before computing a loss."""

MASKED = -1e9
"""The value of the tagset mask for labels not allowed by the tagset."""

OUTSIDE = "O"
"""The label of words outside any span; shared by all tagsets."""

NESTED_SEPARATOR = "|"
"""The separator of the BIO labels of nested spans in a `NESTED_BIO` label, e.g., `I-ORG|B-LOC`."""

SPAN_ENCODINGS = ("BIO", "IOB", "NESTED_BIO")
"""The span encodings of the labeled tokens layers used as labels by default."""

MAX_CHARS_PER_WORD = 200
"""Longer words are truncated before tokenization, as in NameTag 3."""

TOKENIZATION_BATCH = 256
"""The number of documents tokenized at once when computing the windows."""

TOKENIZER_FILENAME = "tokenizer.json"
"""The file name of the tokenizer saved with a model, see `NameTag4Dataset.save_tokenizer`."""


def encode_nested_bio(spans: Sequence[tuple[int, int, str]], num_words: int) -> list[str]:
    """Encode labeled spans `(start, end, label)` as `NESTED_BIO` labels, one per word.

    The BIO labels of the spans covering a word are joined by `NESTED_SEPARATOR` in the
    order in which LinPipe keeps spans (by start ascending, then by end descending), i.e.,
    earlier starting spans first and outer spans before the spans nested in them;
    words outside any span get `OUTSIDE`. Without nesting, the labels are plain BIO.
    Empty spans are ignored.

    Raises:
      ValueError: if a span label is empty or contains `NESTED_SEPARATOR`.
    """
    parts = [[] for _ in range(num_words)]
    for start, end, label in sorted(spans, key=lambda span: (span[0], -span[1])):
        if not label or NESTED_SEPARATOR in label:
            raise ValueError(f"The span label '{label}' is empty or contains '{NESTED_SEPARATOR}'")
        for word in range(start, end):
            parts[word].append(("B-" if word == start else "I-") + label)
    return [NESTED_SEPARATOR.join(word_parts) if word_parts else OUTSIDE for word_parts in parts]


def decode_nested_bio(labels: Sequence[str]) -> tuple[list[tuple[int, int, str]], int]:
    """Decode `NESTED_BIO`, `BIO`, or `IOB` labels into labeled spans `(start, end, label)`.

    In every label, `B-X` starts a new span, and `I-X` continues the earliest still
    running span of type `X` not yet continued by the same label; an `I-X` without such
    a span starts a new span (which converts IOB and repairs invalid BIO). The empty
    label is the same as `OUTSIDE`.

    The decoding is exact for spans encoded by `encode_nested_bio`, except for crossing
    spans of the same type (e.g., `PER` on words 0-1 and `PER` on words 1-2), which have
    the same encoding as nested ones and are decoded as nested.

    Returns:
      the spans sorted as LinPipe keeps them, and the number of `I-` labels starting a new span.

    Raises:
      ValueError: if a label is not `OUTSIDE` or a `NESTED_SEPARATOR`-joined list of `B-*` and `I-*` labels.
    """
    spans, running, repaired = [], [], 0  # running spans as (start, type), in the order of the previous label
    for word, label in enumerate([*labels, OUTSIDE]):
        available, continued = list(running), []
        for part in label.split(NESTED_SEPARATOR) if label not in (OUTSIDE, "") else []:
            prefix, entity = part[:2], part[2:]
            if prefix not in ("B-", "I-") or not entity:
                raise ValueError(
                    f"The label '{label}' is not a valid BIO label or a '{NESTED_SEPARATOR}'-joined list of them")
            match = None
            if prefix == "I-":
                match = next((i for i, span in enumerate(available) if span is not None and span[1] == entity), None)
                repaired += match is None
            if match is None:
                continued.append((word, entity))
            else:
                continued.append(available[match])
                available[match] = None
        spans.extend((start, word, entity) for span in available if span is not None for start, entity in [span])
        running = continued
    spans.sort(key=lambda span: (span[0], -span[1]))
    return spans, repaired


@dataclasses.dataclass
class NameTag4Mappings:
    """The label and tagset mappings, created on the training data and reused for dev, test, and inference.

    In the multitagset setting (more than one tagset in the training data), every
    label except `OUTSIDE` is stored as `tagset:label`, so that the same label of
    different tagsets (e.g., `B-PER` of `conll` and of `uner`) gets its own output.

    The mappings can be pickled and saved together with the model.
    """
    labels: minnt.Vocabulary = dataclasses.field(default_factory=lambda: minnt.Vocabulary([OUTSIDE]))
    """The vocabulary of the labels; the label id `0` is always `OUTSIDE`."""
    tagsets: list[str] = dataclasses.field(default_factory=list)
    """The sorted distinct non-empty tagsets of the training data."""

    @property
    def multitagset(self) -> bool:
        """Whether the labels are prefixed by their tagset and masked during training and prediction."""
        return len(self.tagsets) > 1

    def tagset_id(self, tagset: str) -> int:
        """Return the id of the given tagset; `0` (all labels allowed) when not multitagset.

        Raises:
          ValueError: if the tagset is unknown in the multitagset setting.
        """
        if not self.multitagset:
            return 0
        if tagset not in self.tagsets:
            raise ValueError(f"Unknown tagset '{tagset}'; the known tagsets are {', '.join(self.tagsets)}")
        return 1 + self.tagsets.index(tagset)

    def encode_label(self, label: str, tagset: str) -> str:
        """Return the internal form of the given label of the given tagset."""
        return f"{tagset}:{label}" if self.multitagset and label != OUTSIDE else label

    def decode_label(self, label_id: int) -> str:
        """Return the label with the given id, without its tagset prefix."""
        label = self.labels.string(label_id)
        return label.partition(":")[2] if self.multitagset and label != OUTSIDE else label

    def tagset_labels(self) -> dict[str, list[str]]:
        """Return the labels (without prefixes and without `OUTSIDE`) of every tagset, in label id order.

        Without tagsets, the labels are listed under the empty tagset `""`.
        """
        result = {tagset: [] for tagset in self.tagsets}
        for label in list(self.labels)[1:]:
            if self.multitagset:
                tagset, _, label = label.partition(":")
            else:
                tagset = self.tagsets[0] if self.tagsets else ""
            result.setdefault(tagset, []).append(label)
        return result

    def to_json(self) -> dict:
        """Return a JSON-serializable description of the mappings, to be saved with the model.

        The `labels` list is the authoritative order of the model outputs; the `tagsets`
        object lists the labels of every tagset for human inspection and is verified on loading.
        """
        return {"labels": list(self.labels), "tagsets": self.tagset_labels()}

    @staticmethod
    def from_json(data: dict) -> "NameTag4Mappings":
        """Create the mappings from the result of `to_json`, verifying their consistency.

        Raises:
          ValueError: if the data are malformed or the tagsets do not match the labels.
        """
        labels, tagsets = data.get("labels"), data.get("tagsets")
        if not isinstance(labels, list) or not labels or labels[0] != OUTSIDE or len(set(labels)) != len(labels):
            raise ValueError(f"The 'labels' must be a list of distinct labels starting with '{OUTSIDE}'")
        if not isinstance(tagsets, dict):
            raise ValueError("The 'tagsets' must be an object mapping tagsets to their labels")
        mappings = NameTag4Mappings(minnt.Vocabulary(labels), sorted(tagset for tagset in tagsets if tagset))
        if mappings.tagset_labels() != tagsets:
            raise ValueError("The 'tagsets' do not match the 'labels'")
        return mappings

    def save(self, path: str) -> None:
        """Save the mappings to the given JSON file."""
        with open(path, "w", encoding="utf-8") as json_file:
            json.dump(self.to_json(), json_file, ensure_ascii=False, indent=2)

    @staticmethod
    def load(path: str) -> "NameTag4Mappings":
        """Load the mappings from the given JSON file, see `from_json`."""
        with open(path, "r", encoding="utf-8") as json_file:
            return NameTag4Mappings.from_json(json.load(json_file))

    def tagset_masks(self) -> torch.Tensor:
        """Return the `[1 + len(tagsets), len(labels)]` masks of the tagsets, indexed by the tagset ids.

        The row `0` allows all labels (no tagset); the row `1 + i` allows `OUTSIDE`
        and the labels of the tagset `tagsets[i]`.
        """
        masks = torch.zeros(1 + len(self.tagsets), len(self.labels))
        if self.multitagset:
            label_tagsets = [label.partition(":")[0] for label in self.labels]
            for i, tagset in enumerate(self.tagsets, start=1):
                for j, label_tagset in enumerate(label_tagsets):
                    if j != 0 and label_tagset != tagset:
                        masks[i, j] = MASKED
        return masks


class NameTag4Dataset(torch.utils.data.Dataset):
    """Windows of words of LinPipe corpora, with their gold labels and tagsets.

    The corpora are kept as given, the words are read from them when an item is
    requested. Additionally, the dataset keeps:
    - `windows`: an `[N, 4]` array of `(corpus, document, word_start, word_end)`,
      the corpora following each other, so that the predictions can be put back
      into the documents;
    - the gold label ids of all words, one `int32` per word; nested entities are
      represented by `NESTED_BIO` multilabels, see the module docstring.

    An item is a tuple `(words, labels, tagset_id)`: the (normalized) words of the
    window, the `int64` array of their label ids (all `UNKNOWN` without labels), and
    the tagset id of the corpus.
    """
    def __init__(
        self,
        corpora: Sequence[linpipe.Corpus],
        tokenizer: tokenizers.Tokenizer,
        *,
        mappings: NameTag4Mappings | None = None,
        tagsets: Sequence[str | None] | None = None,
        names: Sequence[str] | None = None,
        labels_selectors: str | None = "",
        tokens_selectors: str = "tokens",
        max_length: int = 512,
    ) -> None:
        """Create the dataset, tokenizing all documents once to compute the windows.

        Args:
          corpora: the corpora; the same corpus can be given several times to upsample it.
          tokenizer: the HF `tokenizers.Tokenizer` of the pre-trained model; a copy without
            truncation and padding is used.
          mappings: the mappings of the training data. When `None`, the dataset is the
            training data and creates the mappings, adding all its labels.
          tagsets: the tagsets of the individual corpora; `None` (for all corpora or an
            individual one) uses the tagset of the labels view of its documents.
          names: the names of the individual corpora, used in the logs (e.g., `dev_{name}:span_f1`);
            `None` numbers the corpora from 1. A repeated name (e.g., of a corpus given several
            times to upsample it) gets a suffix `_2`, `_3`, etc., see `corpus_names`.
          labels_selectors: the selectors of the gold labels. The default empty selectors
            choose, in every document, the latest labeled tokens layer whose span encoding
            is one of `SPAN_ENCODINGS` (`BIO`, `IOB`, or `NESTED_BIO`), as read from
            a CoNLL-like file. Otherwise, the selectors must select either
            a `LabeledTokensView`: span-encoded labels are converted to canonical
            `NESTED_BIO` labels (see "Label encoding" in the module docstring), and
            `NONE` encoded ones (e.g., `layer_name=tags`) are taken as they are; or
            a `LabeledTokenSpansView` (e.g., `labeled_token_spans`), whose spans, including
            nested, overlapping, and duplicate ones, are encoded as `NESTED_BIO` labels.
            The words are the tokens of the labels. Pass `None` for data without labels.
          tokens_selectors: the selectors of the words, used only when `labels_selectors` is `None`.
          max_length: the maximum number of subwords of an input, including special tokens.
            A `tokenizers.Tokenizer` does not know it, so pass the value of the pre-trained
            model (e.g., `model_max_length` of its `transformers` tokenizer), and use the same
            value for training, dev, test, and inference.
        """
        if tagsets is not None and len(tagsets) != len(corpora):
            raise ValueError(f"Got {len(tagsets)} tagsets for {len(corpora)} corpora")
        if names is not None and len(names) != len(corpora):
            raise ValueError(f"Got {len(names)} names for {len(corpora)} corpora")
        if names is not None and not all(name and ":" not in name for name in names):
            raise ValueError(f"Corpus names must be non-empty and must not contain ':', got {', '.join(names)}")

        self._corpora = list(corpora)
        self._corpus_names = self._unique_names(names or [str(i) for i in range(1, len(self._corpora) + 1)])
        self._labels_selectors = labels_selectors
        self._tokens_selectors = tokens_selectors
        self._training = mappings is None

        self._tokenizer = self.prepare_tokenizer(tokenizer)
        self._init_special_tokens(max_length)

        # Find the tagsets of the corpora, and in training, create the mappings.
        self._corpus_tagsets = [
            (tagsets[i] if tagsets is not None and tagsets[i] is not None else self._labels_tagset(corpus)) or ""
            for i, corpus in enumerate(self._corpora)]
        if mappings is None:
            mappings = NameTag4Mappings(tagsets=sorted(set(filter(None, self._corpus_tagsets))))
            if mappings.multitagset and any(":" in tagset for tagset in mappings.tagsets):
                raise ValueError(f"Tagset names must not contain ':', got {', '.join(mappings.tagsets)}")
        if mappings.multitagset and not all(self._corpus_tagsets):
            missing = ", ".join(name for name, tagset in zip(self._corpus_names, self._corpus_tagsets) if not tagset)
            raise ValueError(f"The multitagset model needs a tagset for every corpus, but corpora {missing} have none")
        self._mappings = mappings
        self._corpus_tagset_ids = [mappings.tagset_id(tagset) for tagset in self._corpus_tagsets]

        # Compute the windows and the label ids.
        windows, self._labels, self._label_offsets = [], [], []
        self._crossing_spans, self._unknown_labels, self._repaired_labels = 0, 0, 0
        for corpus_index, corpus in enumerate(self._corpora):
            corpus_labels, offsets = [], [0]
            documents = corpus.documents()
            for batch_start in range(0, len(documents), TOKENIZATION_BATCH):
                batch = []  # (document_index, words) of the documents of this batch
                for document_index in range(batch_start, min(batch_start + TOKENIZATION_BATCH, len(documents))):
                    document = documents[document_index]
                    tokens_view, labels_view = self._views(document)
                    words = self._words(tokens_view, 0, tokens_view.num_tokens())
                    labels = self._label_ids(labels_view, len(words), self._corpus_tagsets[corpus_index])
                    corpus_labels.append(labels)
                    offsets.append(offsets[-1] + len(labels))
                    batch.append((document_index, words))

                counts = self._subword_counts([words for _, words in batch])
                for (document_index, _), document_counts in zip(batch, counts):
                    windows.extend((corpus_index, document_index, start, end)
                                   for start, end in self._split(document_counts))
            self._labels.append(np.concatenate(corpus_labels) if corpus_labels else np.zeros(0, np.int32))
            self._label_offsets.append(np.array(offsets, np.int64))

        self._windows = np.array(windows, np.int64).reshape(-1, 4)
        self._corpus_sizes = np.bincount(self._windows[:, 0], minlength=len(self._corpora)).tolist()
        self._tagset_masks = mappings.tagset_masks()

        if self._crossing_spans:
            print(f"Found {self._crossing_spans} crossing spans of the same type, whose NESTED_BIO encoding is the same"
                  " as of nested spans; the model learns them as nested", file=sys.stderr, flush=True)
        if self._repaired_labels:
            print(f"Changed {self._repaired_labels} I- labels not continuing a span of the same type to B-"
                  " (converting IOB, or repairing invalid BIO or NESTED_BIO)", file=sys.stderr, flush=True)
        if self._unknown_labels:
            print(f"Found {self._unknown_labels} words with labels unknown to the training mappings,"
                  f" marked as UNKNOWN ({UNKNOWN})", file=sys.stderr, flush=True)

    # Properties

    @property
    def corpora(self) -> list[linpipe.Corpus]:
        """The corpora of the dataset."""
        return self._corpora

    @property
    def mappings(self) -> NameTag4Mappings:
        """The label and tagset mappings; created by the training dataset and shared by the others."""
        return self._mappings

    @property
    def windows(self) -> np.ndarray:
        """The `[N, 4]` array of the items as `(corpus, document, word_start, word_end)`."""
        return self._windows

    @property
    def corpus_names(self) -> list[str]:
        """The unique names of the corpora, from the given `names` (with `_2`, `_3`, etc. added
        to repeated ones), or the numbers of the corpora counted from 1."""
        return self._corpus_names

    @property
    def corpus_sizes(self) -> list[int]:
        """The number of items of every corpus; the items of corpus `i` follow those of corpus `i - 1`."""
        return self._corpus_sizes

    @property
    def tagset_masks(self) -> torch.Tensor:
        """The `[1 + len(mappings.tagsets), len(mappings.labels)]` tagset masks indexed by the tagset ids."""
        return self._tagset_masks

    @property
    def max_length(self) -> int:
        """The maximum number of subwords of an input, including special tokens."""
        return self._max_length

    @property
    def tokenizer(self) -> tokenizers.Tokenizer:
        """The tokenizer as used by the dataset, i.e., after `prepare_tokenizer`."""
        return self._tokenizer

    # Tokenizer loading, preparing, and saving

    @staticmethod
    def load_tokenizer(hf_plm: str, load_dirname: str | None = None) -> tokenizers.Tokenizer:
        """Load the tokenizer saved with a model, or the tokenizer of the HF pre-trained model.

        Args:
          hf_plm: the name of the HF pre-trained model, used when no tokenizer is saved in `load_dirname`.
          load_dirname: the directory of a saved model, possibly containing `TOKENIZER_FILENAME`.

        Raises:
          Exception: if the saved tokenizer exists but cannot be loaded; a corrupted model
            is reported rather than silently combined with a different tokenizer.
        """
        if load_dirname is not None:
            path = os.path.join(load_dirname, TOKENIZER_FILENAME)
            if os.path.isfile(path):
                return tokenizers.Tokenizer.from_file(path)
            print(f"No tokenizer saved in '{load_dirname}', loading '{hf_plm}' from the HF hub or the local HF cache",
                  file=sys.stderr, flush=True)
        return tokenizers.Tokenizer.from_pretrained(hf_plm)

    @staticmethod
    def prepare_tokenizer(tokenizer: tokenizers.Tokenizer) -> tokenizers.Tokenizer:
        """Return a copy of the tokenizer suitable for tokenizing pre-split words.

        - Truncation and padding are disabled, as the dataset handles the input length itself.
        - Byte-level BPE pre-tokenizers (GPT-2, RoBERTa, RobeCzech, ...) get `add_prefix_space`,
          so that every word is tokenized as if preceded by a space, as in running text;
          otherwise, the words would be split into subwords the model never saw at their positions.
          This replaces the list of models needing `add_prefix_space` in NameTag 3.

        Afterwards, the tokenization of a few pre-split words is compared with the tokenization
        of the same words as running text, and a warning is printed if they differ.
        """
        config = json.loads(tokenizer.to_str())
        config["truncation"], config["padding"] = None, None

        def add_prefix_space(node: object) -> None:
            if isinstance(node, dict):
                if node.get("type") == "ByteLevel" and "add_prefix_space" in node:
                    node["add_prefix_space"] = True
                for value in node.values():
                    add_prefix_space(value)
            elif isinstance(node, list):
                for value in node:
                    add_prefix_space(value)
        add_prefix_space(config.get("pre_tokenizer"))
        prepared = tokenizers.Tokenizer.from_str(json.dumps(config))

        words = ["Hello", "world", "from", "Prague"]
        pretokenized = prepared.encode(words, is_pretokenized=True, add_special_tokens=False).ids
        running_text = prepared.encode(" ".join(words), add_special_tokens=False).ids
        if pretokenized != running_text:
            print(f"Warning: the tokenizer tokenizes the pre-split words {words} differently than the same running text;"
                  " the subwords may not match the pre-training", file=sys.stderr, flush=True)
        return prepared

    def save_tokenizer(self, dirname: str) -> None:
        """Save the tokenizer as used by the dataset to `TOKENIZER_FILENAME` in the given directory."""
        self._tokenizer.save(os.path.join(dirname, TOKENIZER_FILENAME))

    # Writing predictions and gold spans into the documents

    def write_predictions(self, predictions: Iterable[Sequence[int] | np.ndarray | torch.Tensor], *,
                          prefix: str = "nametag4_", replace: bool = False) -> None:
        """Write the predicted labels into all documents as spans.

        The predictions are the label ids of the words of the items, in the order of the
        items, e.g., `NameTag4Model.predict(loader, data_with_labels=True)` with a loader
        without a sampler. A prediction may be longer than its item (e.g., padded); the
        extra values are ignored. The predictions of all items of a document are decoded
        together by `decode_nested_bio`, so entities may continue across items, and the
        spans are added as the `{prefix}entities` (a `TokenSpansLayer`) and
        `{prefix}entity_types` (a `LabeledTokenSpansLayer` with the tagset of the corpus)
        layers on the tokens of the item words.

        Args:
          predictions: the label ids of the words of the items.
          prefix: the prefix of the names of the added layers; must not be empty.
          replace: whether to replace existing layers of the same names, e.g., when
            predicting repeatedly; otherwise, they cause an error.

        Raises:
          ValueError: if the prefix is empty, if there are too few or too many predictions,
            if a prediction is too short, or if the layers exist and `replace` is false.
        """
        if not prefix:
            raise ValueError("The prefix of the prediction layers must not be empty, to keep them apart from gold")
        predictions, window = iter(predictions), 0
        for corpus_index, corpus in enumerate(self._corpora):
            documents = corpus.documents()
            for document_index in range(len(documents)):
                document = documents[document_index]
                tokens_view, _ = self._views(document)
                label_ids = []
                while window < len(self._windows) and self._windows[window, 0] == corpus_index \
                        and self._windows[window, 1] == document_index:
                    length = int(self._windows[window, 3] - self._windows[window, 2])
                    prediction = next(predictions, None)
                    if prediction is None:
                        raise ValueError(f"Got only {window} predictions for {len(self._windows)} items")
                    prediction = prediction.tolist() if hasattr(prediction, "tolist") else list(prediction)
                    if len(prediction) < length:
                        raise ValueError(f"The prediction of item {window} has {len(prediction)} labels"
                                         f" for {length} words")
                    label_ids.extend(prediction[:length])
                    window += 1
                if len(label_ids) != tokens_view.num_tokens():
                    raise ValueError(f"Predicted {len(label_ids)} labels for {tokens_view.num_tokens()} words")
                spans, _ = decode_nested_bio([self._mappings.decode_label(label_id) for label_id in label_ids])
                tagset = self._corpus_tagsets[corpus_index]
                self._add_spans_layers(document, tokens_view, spans, prefix, tagset, replace)
        if next(predictions, None) is not None:
            raise ValueError(f"Got more predictions than the {len(self._windows)} items")

    def gold_span_encodings(self, corpus_index: int) -> set[str | None]:
        """Return the span encodings of the gold labels of the documents of the given corpus.

        Gold labeled tokens give their span encoding (e.g., `BIO`, `IOB`, or `NESTED_BIO`, as read
        from a CoNLL-like file, or `NONE`), and gold labeled token spans, which have no span
        encoding, give `None`. For example, a corpus can be evaluated by `ConllevalSpanF1`,
        which needs flat entities, when its encodings are a subset of `{"BIO", "IOB"}`.

        Raises:
          ValueError: if the dataset was created without labels.
        """
        if self._labels_selectors is None:
            raise ValueError("The dataset was created without labels (labels_selectors=None), so it has no gold labels")
        encodings = set()
        for document in self._corpora[corpus_index].documents():
            _, labels_view = self._views(document)
            encodings.add(labels_view.span_encoding() if isinstance(labels_view, linpipe.LabeledTokensView) else None)
        return encodings

    def prepare_gold_spans(self, *, prefix: str = "gold_", replace: bool = False) -> str:
        """Make the gold labels available as labeled token spans, returning their selectors for `SpanF1`.

        LinPipe span metrics compare labeled token spans layers. Therefore:

        - When the gold labels are span-encoded labeled tokens (e.g., read from CoNLL-like
          files; always the case with the default `labels_selectors`), they are decoded
          exactly as read (including labels unknown to the mappings) into the
          `{prefix}entities` and `{prefix}entity_types` layers of every document, on the same
          tokens as `write_predictions`, and `layer_name={prefix}entity_types` is returned.
        - When the gold labels are labeled token spans (selected by explicit `labels_selectors`),
          nothing is written, and the `labels_selectors` are returned, so that the evaluation
          uses the original spans.

        Intended for dev and test data being evaluated, e.g.:
        `SpanF1(gold_selectors=dev.prepare_gold_spans(), system_selectors="layer_name=nametag4_entity_types")`.

        Args:
          prefix: the prefix of the names of the added layers; must not be empty.
          replace: whether to replace existing layers of the same names; otherwise, they cause an error.

        Returns:
          the selectors of the gold labeled token spans.

        Raises:
          ValueError: if the dataset was created without labels, if the labels are not
            span-encoded, if some documents have labeled tokens and others labeled token
            spans, if the prefix is empty, or if the layers exist and `replace` is false.
        """
        if self._labels_selectors is None:
            raise ValueError("The dataset was created without labels (labels_selectors=None), so it has no gold spans")
        if not prefix:
            raise ValueError("The prefix of the gold layers must not be empty, to keep them apart from other layers")
        documents = [(corpus_index, document, *self._views(document))
                     for corpus_index, corpus in enumerate(self._corpora) for document in corpus.documents()]
        spans_views = [isinstance(labels_view, linpipe.LabeledTokenSpansView) for *_, labels_view in documents]
        if any(spans_views):
            if not all(spans_views):
                raise ValueError("Some documents have gold labeled tokens and others gold labeled token spans")
            return self._labels_selectors

        for corpus_index, document, tokens_view, labels_view in documents:
            spans, _ = self._gold_spans(labels_view, tokens_view.num_tokens())
            tagset = self._corpus_tagsets[corpus_index]
            self._add_spans_layers(document, tokens_view, spans, prefix, tagset, replace)
        return f"layer_name={prefix}entity_types"

    # Dataset interface

    def __len__(self) -> int:
        return len(self._windows)

    def __getitem__(self, index: int) -> tuple[list[str], np.ndarray, int]:
        corpus, document, start, end = self._windows[index].tolist()
        tokens_view, _ = self._views(self._corpora[corpus].documents()[document])
        offset = self._label_offsets[corpus][document]
        labels = self._labels[corpus][offset + start:offset + end].astype(np.int64)
        return self._words(tokens_view, start, end), labels, self._corpus_tagset_ids[corpus]

    def encode(self, words: Sequence[str]) -> tuple[list[int], list[int]]:
        """Tokenize the words of an item into the subword ids and the indices of the first subword of every word.

        Every word is represented by at least one subword (the unknown token when the
        tokenizer produces none), and by at most as many subwords as fit into an input.
        """
        pieces = [[] for _ in words]
        if words:
            encoding = self._tokenizer.encode(list(words), is_pretokenized=True, add_special_tokens=False)
            for subword_id, word_id in zip(encoding.ids, encoding.word_ids):
                if word_id is not None:
                    pieces[word_id].append(subword_id)

        input_ids, start_token_ids = list(self._prefix_ids), []
        for piece in pieces:
            start_token_ids.append(len(input_ids))
            input_ids.extend(piece[:self._budget] or [self._unk_id])
        input_ids.extend(self._suffix_ids)
        assert len(input_ids) <= self._max_length, "The window does not fit; was the tokenizer changed?"
        return input_ids, start_token_ids

    # Implementation

    def _init_special_tokens(self, max_length: int) -> None:
        """Find the special tokens added around an input, the unknown token, and the subword budget."""
        plain = self._tokenizer.encode(["a"], is_pretokenized=True, add_special_tokens=False).ids
        full = self._tokenizer.encode(["a"], is_pretokenized=True, add_special_tokens=True).ids
        position = next((i for i in range(len(full) - len(plain) + 1) if full[i:i + len(plain)] == plain), None)
        if position is None:
            raise ValueError("Cannot find the special tokens added by the tokenizer")
        self._prefix_ids, self._suffix_ids = full[:position], full[position + len(plain):]

        unk_id = None
        unk_token = getattr(self._tokenizer.model, "unk_token", None)
        for token in ([unk_token] if isinstance(unk_token, str) else []) + ["<unk>", "[UNK]"]:
            if unk_id is None:
                unk_id = self._tokenizer.token_to_id(token)
        if unk_id is None and isinstance(getattr(self._tokenizer.model, "unk_id", None), int):
            unk_id = self._tokenizer.model.unk_id
        if unk_id is None:
            raise ValueError("Cannot find the unknown token of the tokenizer")
        self._unk_id = unk_id

        self._max_length = max_length
        self._budget = max_length - len(self._prefix_ids) - len(self._suffix_ids)
        if self._budget < 1:
            raise ValueError(f"The max_length {max_length} leaves no space for subwords")

    def _views(self, document: linpipe.Document) -> tuple[linpipe.TokensView, linpipe.View | None]:
        """Return the tokens view and the labels view (or `None`) of the document."""
        if self._labels_selectors is None:
            return self._create_view(document, self._tokens_selectors, linpipe.TokensView), None
        if self._labels_selectors == "":
            labels_view = self._default_labels_view(document)
            return labels_view.tokens_view(), labels_view
        labels_view = self._create_view(
            document, self._labels_selectors, linpipe.LabeledTokenSpansView, linpipe.LabeledTokensView)
        if isinstance(labels_view, linpipe.LabeledTokenSpansView):
            return labels_view.token_spans_view().tokens_view(), labels_view
        return labels_view.tokens_view(), labels_view

    @staticmethod
    def _unique_names(names: Sequence[str]) -> list[str]:
        """Add a suffix `_2`, `_3`, etc. to the repeated names, so that every name is unique."""
        unique, seen = [], collections.Counter()
        for name in names:
            seen[name] += 1
            unique.append(name if seen[name] == 1 else f"{name}_{seen[name]}")
        return unique

    @staticmethod
    def _default_labels_view(document: linpipe.Document) -> linpipe.LabeledTokensView:
        """Return the view of the latest labeled tokens layer with a span encoding from `SPAN_ENCODINGS`.

        Selectors cannot express alternatives, so the layers are tried from the latest one.
        """
        for layer in reversed(list(document.layers())):
            try:
                view = layer.create_view("labeled_tokens")
            except linpipe.LinPipeError:
                continue
            if isinstance(view, linpipe.LabeledTokensView) and view.span_encoding() in SPAN_ENCODINGS:
                return view
        raise ValueError(f"No labeled tokens layer with a span encoding from {', '.join(SPAN_ENCODINGS)} found; "
                         "pass labels_selectors, e.g., 'labeled_token_spans', or None for data without labels")

    @staticmethod
    def _create_view(document: linpipe.Document, selectors: str, *view_types: type) -> linpipe.View:
        view = document.create_view(selectors)
        if not isinstance(view, view_types):
            raise ValueError(f"The view selected by '{selectors}' is a '{view.type()}' view, "
                             f"not one of {', '.join(view_type.__name__ for view_type in view_types)}")
        return view

    def _labels_tagset(self, corpus: linpipe.Corpus) -> str:
        """Return the tagset of the labels views of the corpus, checking it is the same in all documents."""
        if self._labels_selectors is None:
            return ""
        tagsets = {self._views(document)[1].tagset() for document in corpus.documents()}
        if len(tagsets) > 1:
            raise ValueError(f"The documents of a corpus have different tagsets {', '.join(sorted(tagsets))}")
        return tagsets.pop() if tagsets else ""

    def _words(self, tokens_view: linpipe.TokensView, start: int, end: int) -> list[str]:
        """Return the words of the given range of tokens, NFC-normalized and truncated; the casing is kept."""
        return [unicodedata.normalize("NFC", tokens_view.token(i)[:MAX_CHARS_PER_WORD]) for i in range(start, end)]

    def _label_ids(self, labels_view: linpipe.View | None, num_words: int, tagset: str) -> np.ndarray:
        """Return the label ids of the words, `UNKNOWN` for unknown labels or without labels.

        Span-encoded labels and spans are converted to spans and then encoded as canonical
        `NESTED_BIO` labels, see "Label encoding" in the module docstring.
        """
        if labels_view is None:
            return np.full(num_words, UNKNOWN, np.int32)

        if isinstance(labels_view, linpipe.LabeledTokensView) and labels_view.span_encoding() == "NONE":
            labels = [labels_view.label(i) for i in range(num_words)]
        else:
            spans, repaired = self._gold_spans(labels_view, num_words)
            self._repaired_labels += repaired
            labels = encode_nested_bio(spans, num_words)
            # Crossing spans of the same type are decoded as nested ones; count the spans changed this way.
            decoded, _ = decode_nested_bio(labels)
            self._crossing_spans += sum((collections.Counter(spans) - collections.Counter(decoded)).values())

        label_ids = np.empty(num_words, np.int32)
        for i, label in enumerate(labels):
            label_id = self._mappings.labels.index(self._mappings.encode_label(label, tagset), add_missing=self._training)
            if label_id is None:
                self._unknown_labels += 1
            label_ids[i] = UNKNOWN if label_id is None else label_id
        return label_ids

    @staticmethod
    def _gold_spans(labels_view: linpipe.View, num_words: int) -> tuple[list[tuple[int, int, str]], int]:
        """Return the gold spans of span-encoded labeled tokens or of labeled token spans.

        Returns:
          the non-empty spans sorted as LinPipe keeps them, and the number of repaired labels.

        Raises:
          ValueError: for labeled tokens without a span encoding, which do not describe spans.
        """
        if isinstance(labels_view, linpipe.LabeledTokensView):
            if labels_view.span_encoding() == "NONE":
                raise ValueError("Labeled tokens without a span encoding do not describe spans")
            return decode_nested_bio([labels_view.label(i) for i in range(num_words)])
        token_spans = labels_view.token_spans_view()
        return [(span.start(), span.end(), labels_view.label(i))
                for i, span in enumerate(map(token_spans.span, range(token_spans.num_spans())))
                if span.start() < span.end()], 0

    @staticmethod
    def _add_spans_layers(document: linpipe.Document, tokens_view: linpipe.TokensView,
                          spans: Sequence[tuple[int, int, str]], prefix: str, tagset: str, replace: bool) -> None:
        """Add the spans as the `{prefix}entities` and `{prefix}entity_types` layers of the document.

        With `replace`, existing layers of these names are removed first; otherwise, they
        cause an error. LinPipe itself gives a layer whose name already exists a numeric
        suffix (e.g., `nametag4_entities_2`), so without this check, repeated writing would
        silently add layers under other names, while selectors such as
        `layer_name=nametag4_entity_types` would keep finding the old ones.
        """
        spans_name, labels_name = f"{prefix}entities", f"{prefix}entity_types"
        existing = [name for name in (labels_name, spans_name)  # the labels layer references the spans layer
                    if any(layer.name() == name for layer in document.layers())]
        if existing and not replace:
            raise ValueError(f"The document already has the layer '{existing[0]}'; pass replace=True to replace it,"
                             " or a different prefix to keep both")
        for name in existing:
            document.del_layer(f"name={name}")  # layer selectors; the `layer_` prefix is only for create_view

        spans_layer = linpipe.TokenSpansLayer(spans_name, tokens_view)
        for start, end, _ in spans:
            spans_layer.add_span(linpipe.Range(start, end))
        spans_layer = document.add_layer(spans_layer)
        labels_layer = linpipe.LabeledTokenSpansLayer(labels_name, spans_layer.create_view("token_spans"), tagset)
        for _, _, label in spans:
            labels_layer.add_label(label)
        document.add_layer(labels_layer)

    def _subword_counts(self, documents: list[list[str]]) -> list[np.ndarray]:
        """Return the number of subwords of every word, as used by `encode`."""
        encodings = self._tokenizer.encode_batch(documents, is_pretokenized=True, add_special_tokens=False)
        counts = []
        for words, encoding in zip(documents, encodings):
            word_ids = [word_id for word_id in encoding.word_ids if word_id is not None]
            counts.append(np.clip(np.bincount(np.array(word_ids, np.int64), minlength=len(words)), 1, self._budget))
        return counts

    def _split(self, counts: np.ndarray) -> Iterator[tuple[int, int]]:
        """Greedily split the words of a document into windows whose subwords fit the budget."""
        start, length = 0, 0
        for word, count in enumerate(counts):
            if length + count > self._budget:
                yield start, word
                start, length = word, 0
            length += count
        if length:
            yield start, len(counts)


class NameTag4TransformedDataset(minnt.TransformedDataset):
    """Tokenizes the items of a [NameTag4Dataset][] and collates them into padded batches.

    Use `self.dataloader(batch_size, sampler=..., ...)` to create the DataLoader, so that
    `collate` is used. With `minnt.TrainableModule.predict`, pass `data_with_labels=True`.
    The labels are padded by `IGNORE` and contain `UNKNOWN`, which must be replaced by
    `IGNORE` before a loss, see the module docstring.
    """
    dataset: NameTag4Dataset

    def transform(self, words: list[str], labels: np.ndarray, tagset_id: int) -> tuple[tuple, torch.Tensor]:
        input_ids, start_token_ids = self.dataset.encode(words)
        return (torch.tensor(input_ids), torch.tensor(start_token_ids), tagset_id), torch.from_numpy(labels)

    def collate(self, batch: list[tuple[tuple, torch.Tensor]]) -> tuple[tuple, torch.Tensor]:
        inputs, labels = zip(*batch)
        input_ids, start_token_ids, tagset_ids = zip(*inputs)
        pad = torch.nn.utils.rnn.pad_sequence
        return (
            pad(input_ids, batch_first=True, padding_value=PAD),
            pad(start_token_ids, batch_first=True, padding_value=PAD),
            self.dataset.tagset_masks[torch.tensor(tagset_ids)],
        ), pad(labels, batch_first=True, padding_value=IGNORE)


class CorporaSampler(torch.utils.data.Sampler[int]):
    """Samples the items of several corpora concatenated in one dataset, according to corpus weights.

    Each epoch, the corpus of every sample is drawn according to the weights; the
    samples of every corpus are then drawn without replacement, cycling through new
    permutations of the corpus when it is upsampled, and finally all samples are shuffled.
    """
    SAMPLINGS = ("concatenate", "proportional", "uniform", "temperature", "temperature_logits", "temperature_probs")

    def __init__(self, corpus_sizes: Sequence[int], sampling: str = "concatenate", *, temperature: float = 2.0,
                 num_samples: int | None = None, seed: int | None = None) -> None:
        """Create the sampler.

        Args:
          corpus_sizes: the number of items of the individual corpora, e.g., `NameTag4Dataset.corpus_sizes`.
          sampling: `concatenate` shuffles all items (each exactly once per epoch, unless
            `num_samples` differs); the others draw the corpora according to `weights`.
          temperature: the temperature of the temperature samplings.
          num_samples: the number of samples per epoch (e.g., `steps_per_epoch * batch_size`);
            the total number of items by default.
          seed: the seed of the sampler's generator, which keeps its state across epochs.
        """
        self.corpus_sizes = list(corpus_sizes)
        self.sampling = sampling
        self.probabilities = torch.tensor(self.weights(self.corpus_sizes, sampling, temperature), dtype=torch.float64)
        self.num_samples = sum(self.corpus_sizes) if num_samples is None else num_samples
        self.generator = torch.Generator()
        if seed is not None:
            self.generator.manual_seed(seed)
        else:
            self.generator.seed()

    @staticmethod
    def weights(corpus_sizes: Sequence[int], sampling: str, temperature: float = 2.0) -> list[float]:
        """Return the sampling probabilities of the corpora; empty corpora get 0."""
        sizes = np.array(corpus_sizes, np.float64)
        if sampling not in CorporaSampler.SAMPLINGS:
            raise ValueError(f"Unknown sampling '{sampling}', expected one of {', '.join(CorporaSampler.SAMPLINGS)}")
        if not sizes.sum():
            raise ValueError("Cannot sample from empty corpora")
        proportions = sizes / sizes.sum()
        if sampling in ("concatenate", "proportional"):
            weights = proportions
        elif sampling == "uniform":
            weights = np.ones_like(sizes)
        elif sampling in ("temperature", "temperature_logits"):
            weights = np.exp(proportions / temperature)
        else:  # temperature_probs
            weights = proportions ** (1 / temperature)
        weights = np.where(sizes > 0, weights, 0.0)
        return (weights / weights.sum()).tolist()

    def __len__(self) -> int:
        return self.num_samples

    def __iter__(self) -> Iterator[int]:
        if self.sampling == "concatenate":
            # Permutations of all items, cycled when more samples are required.
            total = sum(self.corpus_sizes)
            for start in range(0, self.num_samples, total):
                yield from torch.randperm(total, generator=self.generator)[:self.num_samples - start].tolist()
            return

        offsets = np.concatenate([[0], np.cumsum(self.corpus_sizes)]).tolist()
        choices = torch.multinomial(self.probabilities, self.num_samples, replacement=True, generator=self.generator)
        counts = torch.bincount(choices, minlength=len(self.corpus_sizes)).tolist()

        indices = []
        for corpus, count in enumerate(counts):
            size = self.corpus_sizes[corpus]
            for _ in range(math.ceil(count / size) if size else 0):
                take = min(count, size)
                indices.append(offsets[corpus] + torch.randperm(size, generator=self.generator)[:take])
                count -= take
        indices = torch.cat(indices) if indices else torch.zeros(0, dtype=torch.int64)
        yield from indices[torch.randperm(len(indices), generator=self.generator)].tolist()


class NestedSpanF1(torch.nn.Module):
    """A `minnt` metric: the micro F1 score of labeled spans decoded from the label ids of the words.

    It generalizes the span F1 of seqeval (and conlleval) to nested entities: the gold and
    predicted labels of every item are decoded by `decode_nested_bio` (so for flat BIO, an
    `I-` without a running entity starts a new one, as in seqeval's default mode), and the
    multisets of the `(start, end, type)` spans are compared, as by LinPipe's `SpanF1`.

    The words of an item are those whose gold label is not `IGNORE`. `UNKNOWN` gold labels
    are decoded as `OUTSIDE`. Compared to evaluating the documents by LinPipe's `SpanF1`
    (see `NameTag4Dataset.write_predictions`), the score is therefore approximate: entities
    crossing item boundaries are split, and gold entities with labels unknown to the
    mappings are missing. Use it for monitoring and choosing the best epoch.
    """
    def __init__(self, mappings: NameTag4Mappings) -> None:
        """Create the metric for the label ids of the given mappings."""
        super().__init__()
        self._labels = [mappings.decode_label(label_id) for label_id in range(len(mappings.labels))]
        self.reset()

    def reset(self) -> Self:
        self._correct, self._gold, self._system = 0, 0, 0
        return self

    def update(self, y: torch.Tensor, y_true: torch.Tensor) -> Self:
        """Update the counts with predictions (`[batch, words, labels]` logits or `[batch, words]` ids) and gold ids."""
        predictions = (y.argmax(dim=-1) if y.dim() == y_true.dim() + 1 else y).tolist()
        for predicted, gold in zip(predictions, y_true.tolist()):
            num_words = sum(label != IGNORE for label in gold)
            gold_spans = collections.Counter(decode_nested_bio(
                [self._labels[label] if label >= 0 else OUTSIDE for label in gold[:num_words]])[0])
            system_spans = collections.Counter(decode_nested_bio(
                [self._labels[label] for label in predicted[:num_words]])[0])
            self._correct += (gold_spans & system_spans).total()
            self._gold += gold_spans.total()
            self._system += system_spans.total()
        return self

    def compute(self) -> torch.Tensor:
        total = self._gold + self._system
        return torch.tensor(2 * self._correct / total if total else 0.0)

# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The NameTag 4 model: a pre-trained transformer with a token classification head, fine-tuned by `minnt`.

The model consumes the batches of [NameTag4TransformedDataset][], i.e., the inputs
`(input_ids, start_token_ids, tagset_masks)` and the `labels`, and predicts one label
per word: the PLM embeds the subwords, the embedding of the first subword of every word
is gathered, and a linear layer produces the logits, to which the tagset masks are added.

- Training: `configure_training` sets the optimizer, the learning rate schedule, the
  loss (with `UNKNOWN` labels replaced by `IGNORE`, see `compute_loss`), and the
  [NestedSpanF1][] metric; `fit_corpora` trains, evaluates every dev corpus separately,
  and keeps the weights of the epoch with the best macro-averaged dev span F1.
- Prediction: `minnt.TrainableModule.predict(loader, data_with_labels=True)`
  yields the predicted label ids of the words of every item, which
  [NameTag4Dataset.write_predictions][] writes into the documents as spans.
"""

import sys
from collections.abc import Iterator, Mapping
from typing import Any

import minnt
import torch
import transformers

from .dataset import IGNORE, PAD, UNKNOWN, NameTag4Mappings, NestedSpanF1

DEV_OBJECTIVE = "dev:macro_span_f1"
"""The log name of the macro-averaged span F1 of the dev corpora, used to choose the best epoch."""


class PLMLayer(torch.nn.Module):
    """A pre-trained transformer embedding the subwords, with padding given by `PAD`."""

    def __init__(self, hf_plm: str, *, pretrained: bool = True) -> None:
        """Create the PLM.

        Args:
          hf_plm: the name of the HF pre-trained model.
          pretrained: whether to load the pre-trained weights; when `False`, only the
            configuration is loaded, e.g., before loading the weights of a trained model.
        """
        super().__init__()
        if pretrained:
            self.plm = transformers.AutoModel.from_pretrained(hf_plm)
        else:
            self.plm = transformers.AutoModel.from_config(transformers.AutoConfig.from_pretrained(hf_plm))
        pad_token_id = self.plm.config.pad_token_id
        self._pad_token_id = pad_token_id if pad_token_id is not None else 0

    @property
    def hidden_size(self) -> int:
        return self.plm.config.hidden_size

    def forward(self, input_ids: torch.Tensor) -> torch.Tensor:
        """Return the `[batch, subwords, hidden]` embeddings of the `[batch, subwords]` subword ids."""
        attention_mask = input_ids != PAD
        input_ids = input_ids.masked_fill(~attention_mask, self._pad_token_id)
        return self.plm(input_ids, attention_mask=attention_mask.long()).last_hidden_state


class GatherLayer(torch.nn.Module):
    """Gathers the embedding of the first subword of every word.

    The `[batch, words]` start token ids are the indices of the first subwords; padded
    words (`PAD`) gather the first subword of the item, and are ignored by the loss.
    """

    def forward(self, embeddings: torch.Tensor, start_token_ids: torch.Tensor) -> torch.Tensor:
        indices = start_token_ids.clamp(min=0).unsqueeze(-1).expand(-1, -1, embeddings.size(-1))
        return torch.gather(embeddings, dim=1, index=indices)


class DevCorporaF1:
    """A `minnt` callback evaluating every dev corpus separately and logging their macro-averaged span F1.

    For a dev corpus `name`, its logs are added as `dev_{name}:...` (e.g., `dev_{name}:span_f1`),
    and the average of the span F1 scores of all dev corpora as `DEV_OBJECTIVE`, which
    callbacks following this one (e.g., `minnt.callbacks.KeepBestWeights`) can monitor.
    """

    def __init__(self, dev: Mapping[str, torch.utils.data.DataLoader], console: int | None = None) -> None:
        """Create the callback for the given dev corpora, each with its own loader.

        The `console` verbosity is passed to `minnt.TrainableModule.evaluate`.
        """
        if not dev:
            raise ValueError("At least one dev corpus is required")
        self._dev, self._console = dict(dev), console

    def __call__(self, module: minnt.TrainableModule, epoch: int, logs: dict[str, float]) -> None:
        scores = []
        for name, loader in self._dev.items():
            corpus_logs = module.evaluate(loader, f"dev_{name}", log_results=False, console=self._console)
            logs.update(corpus_logs)
            scores.append(corpus_logs[f"dev_{name}:span_f1"])
        logs[DEV_OBJECTIVE] = sum(scores) / len(scores)


class NameTag4Model(minnt.TrainableModule):
    """The NameTag 4 token classification model."""

    def __init__(self, hf_plm: str, mappings: NameTag4Mappings, *, dropout: float = 0.5,
                 pretrained: bool = True) -> None:
        """Create the model.

        Args:
          hf_plm: the name or the directory of the HF pre-trained model.
          mappings: the label mappings of the training data, giving the output labels.
          dropout: the dropout rate before the classification layer.
          pretrained: whether to load the pre-trained PLM weights; use `False` when
            loading the weights of a trained model afterwards.
        """
        super().__init__()
        self.mappings = mappings
        self._plm = PLMLayer(hf_plm, pretrained=pretrained)
        self._gather = GatherLayer()
        self._dropout = torch.nn.Dropout(dropout)
        self._outputs = torch.nn.Linear(self._plm.hidden_size, len(mappings.labels))

    def forward(self, input_ids: torch.Tensor, start_token_ids: torch.Tensor,
                tagset_masks: torch.Tensor) -> torch.Tensor:
        """Return the `[batch, words, labels]` logits, with the labels outside the item's tagset masked."""
        embeddings = self._plm(input_ids)
        words = self._gather(embeddings, start_token_ids)
        logits = self._outputs(self._dropout(words))
        return logits + tagset_masks.unsqueeze(1)

    # Training

    def configure_training(self, *, epochs: int, steps_per_epoch: int, learning_rate: float = 2e-5,
                           warmup_epochs: int = 1, learning_rate_decay: str = "cosine",
                           logdir: str | None = None, wandb_project: str | None = None,
                           device: torch.device | str = "auto") -> "NameTag4Model":
        """Configure the model for training, calling `minnt.TrainableModule.configure`.

        Args:
          epochs: the number of training epochs, for the learning rate schedule.
          steps_per_epoch: the number of training batches per epoch, i.e., the length of the
            training loader, for the learning rate schedule.
          learning_rate: the (maximum) learning rate of the Adam optimizer.
          warmup_epochs: the number of epochs of the linear learning rate warmup.
          learning_rate_decay: `cosine` or `none`.
          logdir: the directory of the logs; when given, TensorBoard logs are written there.
          wandb_project: when given, the logs are also sent to this W&B project.
          device: the device to train on; `auto` chooses an accelerator if available.
        """
        if learning_rate_decay not in ("cosine", "none"):
            raise ValueError(f"Unknown learning rate decay '{learning_rate_decay}', expected 'cosine' or 'none'")
        optimizer = torch.optim.Adam(self.parameters(), lr=learning_rate)
        total_steps = epochs * steps_per_epoch
        if learning_rate_decay == "none" or total_steps <= 0:
            scheduler = minnt.schedulers.NoDecay(optimizer, total_steps)
        else:
            scheduler = minnt.schedulers.CosineDecay(optimizer, total_steps, warmup=warmup_epochs * steps_per_epoch)

        loggers = []
        if logdir is not None:
            loggers.append(minnt.loggers.TensorBoardLogger(logdir))
        if wandb_project is not None:
            loggers.append(minnt.loggers.WandBLogger(project=wandb_project, dir=logdir))

        return self.configure(
            optimizer=optimizer,
            scheduler=scheduler,
            loss=minnt.losses.CategoricalCrossEntropy(dim=2, ignore_index=IGNORE),
            metrics={"span_f1": NestedSpanF1(self.mappings)},
            logdir=logdir,
            loggers=loggers,
            device=device,
        )

    def compute_loss(self, y_pred: torch.Tensor, y: torch.Tensor, *xs: torch.Tensor) -> torch.Tensor:
        """Compute the loss, ignoring the words with `UNKNOWN` labels besides the padding."""
        return self.loss(y_pred, y.masked_fill(y == UNKNOWN, IGNORE))

    def fit_corpora(self, train: torch.utils.data.DataLoader, epochs: int,
                    dev: Mapping[str, torch.utils.data.DataLoader] | None = None, *,
                    checkpoint_path: str | None = None, best_weights_device: str | None = None,
                    log_config: dict[str, Any] | None = None, console: int | None = None) -> dict[str, float]:
        """Train the model, evaluating every dev corpus separately after every epoch.

        With dev corpora, the weights of the epoch with the best `DEV_OBJECTIVE` (the
        macro-averaged span F1 of the dev corpora) are kept, restored at the end, and
        optionally also saved to `checkpoint_path` whenever they improve.

        Args:
          train: the training loader, e.g., with a `CorporaSampler`.
          epochs: the number of epochs.
          dev: the loaders of the dev corpora by their names; each is evaluated separately.
          checkpoint_path: where to save the best weights, by `minnt.TrainableModule.save_weights`;
            requires dev corpora.
          best_weights_device: the device to keep the best weights on; `None` means the model device.
          log_config: the configuration to log at the beginning of training.
          console: the console verbosity of `minnt.TrainableModule.fit`.

        Returns:
          the logs of the last epoch.
        """
        if checkpoint_path is not None and not dev:
            raise ValueError("Saving the best checkpoint requires dev corpora")
        callbacks, keep_best_weights = [], None
        if dev:
            keep_best_weights = minnt.callbacks.KeepBestWeights(DEV_OBJECTIVE, "max", best_weights_device)
            callbacks += [DevCorporaF1(dev, console), keep_best_weights]
            if checkpoint_path is not None:
                callbacks.append(minnt.callbacks.SaveBestWeights(checkpoint_path, DEV_OBJECTIVE, "max"))

        logs = self.fit(train, epochs, callbacks=callbacks, log_config=log_config or {}, console=console)

        if keep_best_weights is not None and keep_best_weights.best_state_dict is not None:
            print(f"Restoring the best weights from epoch {keep_best_weights.best_epoch}"
                  f" ({DEV_OBJECTIVE}={keep_best_weights.best_value:.4f})", file=sys.stderr, flush=True)
            self.load_state_dict(keep_best_weights.best_state_dict)
        return logs

    # Prediction

    def predict_step(self, xs: tuple[torch.Tensor, ...]) -> torch.Tensor:
        """Return the `[batch, words]` predicted label ids, so that only small tensors leave the device."""
        with torch.no_grad():
            return self(*xs).argmax(dim=-1)

    def unpack_batch(self, y: torch.Tensor, input_ids: torch.Tensor, start_token_ids: torch.Tensor,
                     tagset_masks: torch.Tensor) -> Iterator[torch.Tensor]:
        """Yield the predicted label ids of the words of every item, without padding."""
        for label_ids, starts in zip(y, start_token_ids):
            yield label_ids[starts != PAD]

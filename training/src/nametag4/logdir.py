# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Unique log directories of NameTag 4 training runs, so that several runs can run in parallel.

Every run gets its own directory inside `--logdir`, named by the start time, the Slurm
job id (or the process id outside Slurm), and a few crucial options, e.g.:

logs/nametag4-2026-12-23_105301-slurm123456-c=multilingual,plm=xlm-roberta-large,bs=8,e=10,lr=2e-05,d=0.5,s=concatenate

As in NameTag 3, but only the options in `LOGDIR_OPTIONS` are included, with fixed
abbreviations; only the last part of `hf_plm` is used, characters unsafe in file names
are replaced, and an existing directory is never reused.
"""

import argparse
import datetime
import os
import re
import sys
from collections.abc import Mapping

LOGDIR_OPTIONS = {
    "corpus": "c",
    "hf_plm": "plm",
    "batch_size": "bs",
    "epochs": "e",
    "steps_per_epoch": "spe",
    "learning_rate": "lr",
    "dropout": "d",
    "sampling": "s",
    "temperature": "t",
}
"""The options included in the log directory name, with their abbreviations, in the order of the name.

Options with the value `None` are left out, and `temperature` is included only with a temperature sampling.
"""

MAX_NAME_BYTES = 255
"""The maximum length of a path component on common file systems."""


def logdir_name(args: argparse.Namespace, *, now: datetime.datetime | None = None,
                environ: Mapping[str, str] | None = None, pid: int | None = None) -> str:
    """Return the name of the log directory of a run, without the parent directory.

    Args:
      args: the parsed options.
      now: the start time of the run; the current time by default.
      environ: the environment, for the Slurm job id; `os.environ` by default.
      pid: the process id, used outside Slurm; the current one by default.
    """
    now = now or datetime.datetime.now()
    environ = os.environ if environ is None else environ
    job_id = environ.get("SLURM_JOB_ID")
    job = f"slurm{job_id}" if job_id else f"pid{os.getpid() if pid is None else pid}"

    options = []
    for option, abbreviation in LOGDIR_OPTIONS.items():
        value = getattr(args, option, None)
        if value is None or (option == "temperature" and not str(args.sampling).startswith("temperature")):
            continue
        if option == "corpus" and len(value.split(",")) > 1:
            value = "multilingual"
        if option == "hf_plm":  # e.g., FacebookAI/xlm-roberta-large
            value = value.rstrip("/").rsplit("/", 1)[-1]
        options.append(f"{abbreviation}={_format_value(value)}")

    name = f"nametag4-{now.strftime('%Y-%m-%d_%H%M%S')}-{job}"
    if options:
        name += "-" + ",".join(options)
    return _fit(name)


def create_logdir(args: argparse.Namespace, **kwargs) -> str:
    """Create a new, unique log directory of a run inside `args.logdir`, and return its path.

    The name is given by `logdir_name` (to which `kwargs` are passed). An existing
    directory is never reused: if the name exists (e.g., two runs started in the same
    second by processes with the same id on different machines), `-2`, `-3`, ... is added.
    """
    name, counter = logdir_name(args, **kwargs), 1
    while True:
        path = os.path.join(args.logdir, _fit(name, suffix=f"-{counter}" if counter > 1 else ""))
        try:
            os.makedirs(path)
            break
        except FileExistsError:
            counter += 1
    print(f"Making logdir \"{path}\"", file=sys.stderr, flush=True)
    return path


def _fit(name: str, suffix: str = "") -> str:
    """Append the suffix to the name, cutting the end of the name to keep within `MAX_NAME_BYTES`.

    The limit is in bytes, so the encoded name is cut, and a character split by the cut is dropped.
    """
    limit = MAX_NAME_BYTES - len(suffix.encode("utf-8"))
    return name.encode("utf-8")[:limit].decode("utf-8", errors="ignore") + suffix


def _format_value(value: object) -> str:
    """Format an option value for a directory name: floats compactly, and characters unsafe in file names as `_`."""
    if isinstance(value, float):
        value = f"{value:g}"
    return re.sub(r"[^\w.+-]", "_", str(value))

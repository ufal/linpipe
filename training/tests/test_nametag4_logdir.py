# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Tests of the linpipe.training.nametag4.logdir module."""

import contextlib
import datetime
import io
import os
import tempfile
import unittest

from linpipe.training.nametag4.logdir import MAX_NAME_BYTES, create_logdir, logdir_name
from linpipe.training.nametag4.options import parse_args

NOW = datetime.datetime(2026, 12, 23, 10, 53, 1)


class TestLogdir(unittest.TestCase):
    def name(self, *argv: str, environ: dict[str, str] | None = None) -> str:
        return logdir_name(parse_args(list(argv)), now=NOW, environ=environ or {}, pid=4242)

    def test_name_with_defaults(self) -> None:
        self.assertEqual(self.name(),
                         "nametag4-2026-12-23_105301-pid4242-"
                         "plm=xlm-roberta-base,bs=8,e=10,lr=0.0001,d=0.5,s=concatenate")

    def test_slurm_job_id_replaces_the_pid(self) -> None:
        self.assertIn("-slurm123456-", self.name(environ={"SLURM_JOB_ID": "123456"}))
        self.assertNotIn("pid", self.name(environ={"SLURM_JOB_ID": "123456"}))

    def test_option_values(self) -> None:
        name = self.name("--corpus=en,cs", "--hf_plm=FacebookAI/xlm-roberta-large", "--learning_rate=2e-5",
                         "--steps_per_epoch=100", "--sampling=temperature_probs", "--temperature=1.5",
                         "--train=a,b", "--dev=a,b")
        self.assertTrue(name.endswith("-c=multilingual,plm=xlm-roberta-large,bs=8,e=10,spe=100,lr=2e-05,d=0.5,"
                                      "s=temperature_probs,t=1.5"), name)
        self.assertIn("c=czech_cnec_2", self.name("--corpus=czech cnec/2"))  # unsafe characters are replaced
        self.assertNotIn("t=", self.name("--temperature=1.5"))  # without a temperature sampling

    def test_long_names_are_cut(self) -> None:
        name = self.name("--corpus=" + "x" * 300)
        self.assertEqual(len(name.encode("utf-8")), MAX_NAME_BYTES)
        self.assertTrue(name.startswith("nametag4-2026-12-23_105301-pid4242-"))

    def test_long_names_are_cut_at_character_boundaries(self) -> None:
        for padding in range(3):  # shift the cut over the two bytes of every "č"
            name = self.name("--corpus=" + "x" * padding + "č" * 200)
            self.assertLessEqual(len(name.encode("utf-8")), MAX_NAME_BYTES)
            self.assertGreaterEqual(len(name.encode("utf-8")), MAX_NAME_BYTES - 1)
            self.assertTrue(name.endswith("č"), name[-10:])

    def test_create_logdir_never_reuses_a_directory(self) -> None:
        with tempfile.TemporaryDirectory() as directory, contextlib.redirect_stderr(io.StringIO()):
            args = parse_args([f"--logdir={directory}"])
            paths = [create_logdir(args, now=NOW, environ={}, pid=4242) for _ in range(3)]
            self.assertEqual([os.path.basename(path)[-2:] for path in paths[1:]], ["-2", "-3"])
            self.assertTrue(all(os.path.isdir(path) and os.path.dirname(path) == directory for path in paths))

            args = parse_args([f"--logdir={directory}", "--corpus=" + "x" * 300])
            paths = [create_logdir(args, now=NOW, environ={}, pid=4242) for _ in range(2)]
            self.assertTrue(all(len(os.path.basename(path).encode("utf-8")) <= MAX_NAME_BYTES for path in paths))
            self.assertTrue(paths[1].endswith("-2"))


if __name__ == "__main__":
    unittest.main()

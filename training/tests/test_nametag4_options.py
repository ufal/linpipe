# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Tests of the linpipe.training.nametag4.options module."""

import contextlib
import io
import os
import tempfile
import textwrap
import unittest

from linpipe.training.nametag4.options import parse_args


class TestNameTag4Options(unittest.TestCase):
    def setUp(self) -> None:
        self._tmpdir = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmpdir.cleanup)

    def config(self, content: str) -> str:
        path = os.path.join(self._tmpdir.name, "config.toml")
        with open(path, "w", encoding="utf-8") as config_file:
            config_file.write(textwrap.dedent(content))
        return path

    def assertParseError(self, argv: list[str], message: str) -> None:
        stderr = io.StringIO()
        with contextlib.redirect_stderr(stderr), self.assertRaises(SystemExit):
            parse_args(argv)
        self.assertIn(message, stderr.getvalue())

    def test_command_line_only(self) -> None:
        args = parse_args(["--train_data=a/train.conll,b/train.conll", "--tagsets=conll,uner", "--epochs=3"])
        self.assertEqual(args.train_data, "a/train.conll,b/train.conll")
        self.assertEqual(args.tagsets, "conll,uner")
        self.assertEqual(args.epochs, 3)
        self.assertEqual(args.learning_rate, 1e-4)
        self.assertEqual(args.default_tagset, "conll")
        self.assertIsNone(parse_args(["--default_tagset=None"]).default_tagset)

    def test_misaligned_command_line(self) -> None:
        self.assertParseError(["--train_data=a,b", "--tagsets=conll"], "--tagsets with 1, --train_data with 2")

    def test_datasets(self) -> None:
        config = self.config("""
            epochs = 30
            learning_rate = 2e-5
            evaluate_test_data = true
            default_tagset = "none"
            data_root = "data"

            [[datasets]]
            corpus = "czech-cnec2.0-conll"
            tagset = "conll"

            [[datasets]]
            corpus = "greek"
            tagset = "uner"
            train = "greek-other/train.conll"

            [[datasets]]
            corpus = "czech-cnec2.0-conll"
            tagset = "conll"
        """)
        args = parse_args([f"--config={config}", "--learning_rate=3e-5"])
        self.assertEqual(args.corpus, "czech-cnec2.0-conll,greek,czech-cnec2.0-conll")
        self.assertEqual(args.tagsets, "conll,uner,conll")
        self.assertEqual(args.train_data, ",".join(os.path.join("data", path) for path in [
            "czech-cnec2.0-conll/train.conll", "greek-other/train.conll", "czech-cnec2.0-conll/train.conll"]))
        self.assertEqual(args.dev_data.split(",")[1], os.path.join("data", "greek", "dev.conll"))
        self.assertEqual(args.epochs, 30)
        self.assertEqual(args.learning_rate, 3e-5)
        self.assertTrue(args.evaluate_test_data)
        self.assertIsNone(args.default_tagset)

    def test_dataset_splits_and_no_tagsets(self) -> None:
        config = self.config("""
            dataset_splits = ["test"]

            [[datasets]]
            corpus = "a"
            [[datasets]]
            corpus = "b"
        """)
        args = parse_args([f"--config={config}"])
        self.assertEqual(args.test_data, f"{os.path.join('a', 'test.conll')},{os.path.join('b', 'test.conll')}")
        self.assertIsNone(args.train_data)
        self.assertIsNone(args.dev_data)
        self.assertIsNone(args.tagsets)

    def test_options_as_arrays(self) -> None:
        config = self.config("""
            train_data = ["a/train.conll", "b/train.conll"]
            tagsets = ["conll", "uner"]
        """)
        args = parse_args([f"--config={config}"])
        self.assertEqual(args.train_data, "a/train.conll,b/train.conll")
        self.assertEqual(args.tagsets, "conll,uner")

    def test_errors(self) -> None:
        for content, message in [
            ("learnig_rate = 1e-5", "unknown key(s) learnig_rate (did you mean 'learning_rate'?)"),
            ("epochs = 1.5", "'epochs' must be an integer"),
            ("epochs = \"many\"", "'epochs' has an invalid value"),
            ("sampling = \"random\"", "'sampling' must be one of"),
            ("lora = \"yes\"", "'lora' must be a boolean"),
            ("data_root = \"data\"", "can be used only with 'datasets'"),
            ("tagsets = \"conll\"\n[[datasets]]\ncorpus = \"a\"", "'datasets' cannot be combined with tagsets"),
            ("[[datasets]]\ntagset = \"conll\"", "dataset 1 has no 'corpus'"),
            ("[[datasets]]\ncorpus = \"a\"\nlang = \"cs\"", "dataset 1 has unknown key(s) lang"),
            ("[[datasets]]\ncorpus = \"a,b\"", "dataset 1 has an invalid 'corpus'"),
            ("[[datasets]]\ncorpus = \"a\"\ntagset = \"conll\"\n[[datasets]]\ncorpus = \"b\"", "it is missing for b"),
            ("dataset_splits = [\"test\"]\n[[datasets]]\ncorpus = \"a\"\ntrain = \"x\"", "not in 'dataset_splits'"),
            ("train_data = [\"a\", \"b\"]\ntagsets = [\"conll\"]", "--tagsets with 1, --train_data with 2"),
            ("epochs = ", "cannot load config"),
        ]:
            with self.subTest(content=content):
                self.assertParseError([f"--config={self.config(content)}"], message)

    def test_datasets_and_command_line_conflict(self) -> None:
        config = self.config("[[datasets]]\ncorpus = \"a\"")
        self.assertParseError([f"--config={config}", "--test_data=x"], "so --test_data cannot be given")

    def test_missing_config(self) -> None:
        self.assertParseError([f"--config={os.path.join(self._tmpdir.name, 'missing.toml')}"], "cannot load config")


if __name__ == "__main__":
    unittest.main()

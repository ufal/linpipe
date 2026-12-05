#!/usr/bin/env python3

# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

"""Create a models.json index from a directory of models.

Every model is described by a model.json in a directory named as the model,
placed anywhere under the given directory. Every model.json is validated against
model.schema.json and summarized by an index entry; the entries are sorted from
the newest to the oldest (and then by name), the index timestamp is the newest
entry timestamp, and the resulting index is validated against models.schema.json.

The validation requires the scripts virtual environment, so run this script
using `scripts/venv/bin/python` (create the venv with `make -C scripts venv`).
"""

import argparse
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SCHEMA_DIRS = [ROOT / "assets" / "schemas", ROOT / "models" / "schemas"]

# The format version of the created index.
FORMAT_VERSION = 1

# The model.json keys copied to the index entries, in this order.
ENTRY_KEYS = ["name", "timestamp", "url", "class", "operations", "languages", "requirements"]


def create_validator(schema_name: str):
    try:
        import jsonschema
        import referencing
    except ImportError:
        sys.exit("The jsonschema package is required; run this script using scripts/venv/bin/python"
                 " (create the venv with make -C scripts venv)")

    schemas = {}
    for schema_dir in SCHEMA_DIRS:
        for path in schema_dir.glob("*.schema.json"):
            schemas[path.name] = json.loads(path.read_text(encoding="utf-8"))
    registry = referencing.Registry().with_resources(
        (schema["$id"], referencing.Resource.from_contents(schema)) for schema in schemas.values())

    schema = schemas[f"{schema_name}.schema.json"]
    validator_class = jsonschema.validators.validator_for(schema)
    return validator_class(schema, registry=registry, format_checker=validator_class.FORMAT_CHECKER)


def validate(validator, json_data, description: str) -> None:
    errors = sorted(validator.iter_errors(json_data), key=lambda error: list(error.absolute_path))
    if errors:
        sys.exit("\n".join(f"Invalid {description}: {error.json_path}: {error.message}" for error in errors))


def load_entry(path: pathlib.Path, models_dir: pathlib.Path, validator) -> dict:
    if path.parent == models_dir:
        sys.exit(f"The {path} must be in a model directory, not directly in {models_dir}")
    for parent in path.parent.parents:
        if parent == models_dir:
            break
        if (parent / "model.json").is_file():
            sys.exit(f"The {path} is nested in another model directory {parent}")

    config = json.loads(path.read_text(encoding="utf-8"))
    validate(validator, config, str(path))

    name = config["name"]
    if name != path.parent.name:
        sys.exit(f"The model name {name} in {path} differs from its directory name")
    if not config["url"].endswith(f"/{name}/model.json"):
        sys.exit(f"The url of {path} does not end with {name}/model.json")

    return {key: config[key] for key in ENTRY_KEYS if key in config}


def format_index(index: dict) -> str:
    entries = ",\n".join(f"    {json.dumps(entry)}" for entry in index["entries"])
    return (f"{{\n  \"format_version\": {json.dumps(index['format_version'])},\n  \"timestamp\": {json.dumps(index['timestamp'])},\n"
            f"  \"entries\": [\n{entries}\n  ]\n}}\n")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("models_dir", type=pathlib.Path, help="Directory with the models")
    parser.add_argument("-o", "--output", type=pathlib.Path, help="Output file (default: standard output)")
    args = parser.parse_args()

    model_validator = create_validator("model")
    models_validator = create_validator("models")

    entries = [load_entry(path, args.models_dir, model_validator) for path in sorted(args.models_dir.rglob("model.json"))]
    if not entries:
        sys.exit(f"No model.json found in {args.models_dir}")
    names = [entry["name"] for entry in entries]
    if duplicates := sorted({name for name in names if names.count(name) > 1}):
        sys.exit(f"Duplicate model names: {', '.join(duplicates)}")

    entries.sort(key=lambda entry: entry["name"])
    entries.sort(key=lambda entry: entry["timestamp"], reverse=True)
    index = {"format_version": FORMAT_VERSION, "timestamp": entries[0]["timestamp"], "entries": entries}

    output = format_index(index)
    validate(models_validator, json.loads(output), "index")

    if args.output:
        args.output.write_text(output, encoding="utf-8", newline="\n")
    else:
        sys.stdout.write(output)


if __name__ == "__main__":
    main()

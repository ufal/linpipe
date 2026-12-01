#!/usr/bin/env python3

# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

"""Generate the operations documentation from the C++ operation registry.

The operation descriptions in `operation_registry.cpp` are parsed directly, so
they must use only designated initializers, adjacent string literals with the
`\\n`, `\\"`, and `\\\\` escapes, and `Argument::Type` values; anything else is
reported as an error.

The output directory gets an `index.md` with the list of operations, one page
per operation, and a `SUMMARY.md` for the literate-nav plugin; any other `.md`
files in it are removed.
"""

import argparse
import html
import pathlib
import re
import sys

METAVARS = {
    "BOOL": "",
    "INT": "INT",
    "FLOAT": "FLOAT",
    "STRING": "STRING",
    "PATH": "PATH",
    "INT_LIST": "INT...",
    "FLOAT_LIST": "FLOAT...",
    "STRING_LIST": "STRING...",
    "PATH_LIST": "PATH...",
}

TOKEN_RE = re.compile(r"""
    (?P<space>\s+|//[^\n]*)
  | (?P<string>"(?:[^"\\\n]|\\.)*")
  | (?P<field>\.[a-z_]+)
  | (?P<name>[A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_][A-Za-z0-9_]*)*)
  | (?P<punct>[{}=,])
""", re.VERBOSE)


class ParseError(Exception):
    pass


class Parser:
    def __init__(self, source: str, path: str) -> None:
        self.source, self.path = source, path
        marker = "static const std::vector<OperationDescription> operations{"
        if (start := source.find(marker)) < 0:
            raise ParseError(f"{path}: cannot find '{marker}'")
        self.position = start + len(marker) - 1
        self.tokens, depth = [], 0
        while not self.tokens or depth:
            match = TOKEN_RE.match(source, self.position)
            if not match:
                self.error("unsupported syntax", self.position)
            if match.lastgroup != "space":
                self.tokens.append((match.lastgroup, match.group(), match.start()))
                depth += {"{": 1, "}": -1}.get(match.group(), 0)
            self.position = match.end()
        self.index = 0

    def error(self, message: str, offset: int) -> None:
        line = self.source.count("\n", 0, offset) + 1
        raise ParseError(f"{self.path}:{line}: {message}")

    def peek(self) -> tuple[str, str, int]:
        return self.tokens[self.index]

    def next(self, kind: str | None = None, text: str | None = None) -> str:
        token_kind, token_text, offset = self.tokens[self.index]
        if (kind and token_kind != kind) or (text and token_text != text):
            self.error(f"expected {text or kind}, found '{token_text}'", offset)
        self.index += 1
        return token_text

    def value(self):
        kind, text, offset = self.peek()
        if kind == "string":
            parts = []
            while self.peek()[0] == "string":
                parts.append(self.string(self.next()))
            return "".join(parts)
        if kind == "name":
            self.next()
            if text.startswith("Argument::Type::"):
                type = text.removeprefix("Argument::Type::")
                if type not in METAVARS:
                    self.error(f"unknown argument type '{text}'", offset)
                return type
            if text == "std::nullopt":
                return None
            if text in ("OptionDescription", "PositionalDescription"):
                return self.braced()
            self.error(f"unsupported value '{text}'", offset)
        if kind == "punct" and text == "{":
            return self.braced()
        self.error(f"unsupported value '{text}'", offset)

    def braced(self) -> dict | list:
        self.next("punct", "{")
        fields, items = {}, []
        while self.peek()[1] != "}":
            if self.peek()[0] == "field":
                field = self.next()[1:]
                self.next("punct", "=")
                fields[field] = self.value()
            else:
                items.append(self.value())
            if self.peek()[1] != "}":
                self.next("punct", ",")
        _, _, offset = self.peek()
        self.next("punct", "}")
        if fields and items:
            self.error("designated and positional initializers cannot be mixed", offset)
        return fields if fields else items

    def string(self, literal: str) -> str:
        def unescape(match: re.Match) -> str:
            if match.group(1) not in ("n", '"', "\\"):
                raise ParseError(f"{self.path}: unsupported escape '\\{match.group(1)}' in {literal}")
            return "\n" if match.group(1) == "n" else match.group(1)
        return re.sub(r"\\(.)", unescape, literal[1:-1])


def check_fields(value: dict, required: set[str], optional: set[str], what: str) -> None:
    if not isinstance(value, dict):
        raise ParseError(f"{what} must use designated initializers")
    if missing := required - value.keys():
        raise ParseError(f"{what} is missing {', '.join(sorted(missing))}")
    if unknown := value.keys() - required - optional:
        raise ParseError(f"{what} has unknown {', '.join(sorted(unknown))}")


def parse_operations(path: pathlib.Path) -> list[dict]:
    operations = Parser(path.read_text(encoding="utf-8"), str(path)).braced()
    for operation in operations:
        check_fields(operation, {"name", "help", "options"}, {"positional"}, "operation")
        for option in operation["options"]:
            check_fields(option, {"name", "type", "help"}, {"default_value"}, f"option of '{operation['name']}'")
        if operation.get("positional"):
            check_fields(operation["positional"], {"type", "help"}, set(), f"positional of '{operation['name']}'")
    return operations


def markdown(help: str) -> str:
    """Return the help text as Markdown, separating lists from preceding paragraphs."""
    lines = []
    for line in help.split("\n"):
        if line.startswith("- ") and lines and lines[-1] and not lines[-1].startswith(("- ", " ")):
            lines.append("")
        lines.append(line)
    return "\n".join(lines)


def first_paragraph(help: str) -> str:
    return " ".join(help.split("\n\n")[0].split())


def symbol(kind: str) -> str:
    return f'<code class="doc-symbol doc-symbol-heading doc-symbol-{kind}"></code>'


def heading(kind: str, name: str, id: str) -> str:
    return f"### {symbol(kind)}{html.escape(name)} {{ #{id} }}"


def signature(*parts: tuple[str, str]) -> str:
    spans = "".join(f'<span class="{css}">{html.escape(text)}</span>' if css else html.escape(text) for css, text in parts)
    return f'<div class="doc-signature highlight"><pre><span></span><code>{spans}</code></pre></div>'


def option_section(option: dict) -> str:
    name, type, default = option["name"], option["type"], option.get("default_value")
    if type == "BOOL":
        parts = [("nf", f"--[no_]{name}")]
    elif type.endswith("_LIST"):
        parts = [("nf", f"--{name}"), ("", " "), ("n", METAVARS[type])]
    else:
        parts = [("nf", f"--{name}"), ("o", "="), ("n", METAVARS[type])]
    if default is not None:
        parts += [("", " "), ("p", "(default: "), ("s", default if default else '""'), ("p", ")")]
    return "\n".join([
        heading("option", f"--{name}", f"--{name}"),
        "",
        signature(*parts),
        "",
        markdown(option["help"]),
        "",
    ])


def operation_page(operation: dict) -> str:
    name, positional = operation["name"], operation.get("positional")
    usage = f"linpipe -{name}"
    if operation["options"]:
        usage += " [options]"
    if positional:
        usage += f" [{METAVARS[positional['type']]}]"

    lines = [f"# -{name}", "", "```", usage, "```", "", markdown(operation["help"]), ""]
    if operation["options"]:
        lines += ["## Options", ""]
        lines += [option_section(option) for option in operation["options"]]
    if positional:
        metavar = METAVARS[positional["type"]]
        lines += [
            "## Positional Arguments",
            "",
            heading("positional", metavar, "positional"),
            "",
            markdown(positional["help"]),
            "",
        ]
    return "\n".join(lines)


def index_page(operations: list[dict]) -> str:
    lines = [
        "# Operations",
        "",
        "A LinPipe pipeline is a sequence of the following operations; see the",
        "[pipeline description](../user_manual/pipeline_description.md) for the syntax.",
        "",
        "| Operation | Description |",
        "| --------- | ----------- |",
    ]
    for operation in operations:
        description = first_paragraph(operation["help"]).replace("|", "\\|")
        lines.append(f"| [`-{operation['name']}`]({operation['name']}.md) | {description} |")
    return "\n".join(lines) + "\n"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("registry", type=pathlib.Path, help="Path to operation_registry.cpp")
    parser.add_argument("output", type=pathlib.Path, help="Output directory")
    args = parser.parse_args()

    try:
        operations = parse_operations(args.registry)
    except ParseError as error:
        sys.exit(f"Error: {error}")

    pages = {"index.md": index_page(operations)}
    for operation in operations:
        pages[f"{operation['name']}.md"] = operation_page(operation)
    pages["SUMMARY.md"] = "".join(f"- [{'Operations' if page == 'index.md' else '-' + page[:-3]}]({page})\n"
                                  for page in pages)

    args.output.mkdir(parents=True, exist_ok=True)
    for stale in args.output.glob("*.md"):
        if stale.name not in pages:
            stale.unlink()
    for page, content in pages.items():
        (args.output / page).write_text(content, encoding="utf-8")


if __name__ == "__main__":
    main()

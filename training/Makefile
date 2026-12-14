# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

include ../scripts/Makefile.python

VENV := venv/.requirements_installed

.PHONY: all
all:

.PHONY: sdist wheel
sdist: | $(VENV)
	venv/bin/python -m build --sdist
wheel: | $(VENV)
	venv/bin/python -m build --wheel

.PHONY: venv linpipe einstall
$(VENV): pyproject.toml
	$(PYTHON) -m venv venv
	venv/bin/pip install build
	venv/bin/python -c "import build; open('venv/requirements.txt', 'w').write(''.join(r + chr(10) for r in build.ProjectBuilder('.').build_system_requires))"
	venv/bin/pip install -r venv/requirements.txt
	venv/bin/python -c "import build; b = build.ProjectBuilder('.'); open('venv/requirements.txt', 'w').write(''.join(r + chr(10) for r in sorted(b.build_system_requires | b.get_requires_for_build('editable'))))"
	venv/bin/pip install -r venv/requirements.txt
	venv/bin/pip install --group dev
	touch $@
venv: $(VENV)
linpipe: | $(VENV)
	$(MAKE) -C ../bindings/pypi prepare
	venv/bin/pip install -Cbuild-dir= ../bindings/pypi
# TORCH chooses PyTorch backend for einstall, modifiable with `make einstall TORCH=...`. Possible values:
# - pypi: default version from PyPI
# - cpu, cu134, rocm10.0, ...: use --extra-index-url for the given backend
# - when empty, don't install PyTorch
TORCH ?= pypi
TORCH_URL = $(if $(filter-out pypi,$(TORCH)),--extra-index-url=https://download.pytorch.org/whl/$(TORCH))
# MODELS lists the models whose dependencies (extras of the same name) einstall installs,
# modifiable with `make einstall MODELS="..."`; when empty, no model dependencies are installed.
MODELS ?=
EXTRAS = $(subst $(SPACE),$(COMMA),$(strip $(if $(TORCH),torch) $(MODELS)))
COMMA := ,
SPACE := $(subst ,, )
einstall: linpipe | $(VENV)
	venv/bin/pip install $(TORCH_URL) --no-build-isolation -ve ".$(if $(EXTRAS),[$(EXTRAS)])"

.PHONY: lint
lint: | $(VENV)
	venv/bin/flake8 src

.PHONY: test
test: | $(VENV)
	venv/bin/python -m unittest discover -s tests

.PHONY: clean
clean:
	rm -rf build/ dist/ *.egg-info/

.PHONY: veryclean
veryclean: clean
	rm -rf venv/

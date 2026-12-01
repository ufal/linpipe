include ../scripts/Makefile.python

DOCS_VENV := venv/.requirements_installed

.PHONY: all
all: site

.PHONY: api
API_STUB := pyi_api/linpipe/__init__.pyi
$(API_STUB): $(wildcard ../bindings/linpipe/*.i ../bindings/python/*.i) ../bindings/python/pyi_signatures.py
	$(MAKE) -C ../bindings/python swig
	mkdir -p $(dir $@)
	cp ../bindings/python/linpipe/__init__.pyi $@
api: $(API_STUB)

.PHONY: operations
OPERATIONS_SUMMARY := src/operations/SUMMARY.md
$(OPERATIONS_SUMMARY): ../src/operations/operation_registry.cpp scripts/operations.py | $(SCRIPTS_VENV)
	$(SCRIPTS_PYTHON) scripts/operations.py $< $(dir $@)
operations: $(OPERATIONS_SUMMARY)

.PHONY: site serve
PREREQUISITIES := Makefile zensical.toml $(wildcard src/* src/*/* src/*/*/*) $(API_STUB) $(OPERATIONS_SUMMARY)
site: $(PREREQUISITIES) | $(DOCS_VENV)
	venv/bin/zensical build
	@rm -rf site/assets/images site/assets/stylesheets/classic site/partials
serve: $(PREREQUISITIES) | $(DOCS_VENV)
	venv/bin/zensical serve -f zensical.toml -a localhost:1234

.PHONY: venv
$(DOCS_VENV): requirements.txt
	$(PYTHON) -m venv venv
	venv/bin/pip install --no-cache-dir -r $<
	venv/bin/python -c "open('$@', 'w').close()"
venv: $(DOCS_VENV)

.PHONY: clean
clean:
	rm -rf site/ pyi_api/ src/operations/

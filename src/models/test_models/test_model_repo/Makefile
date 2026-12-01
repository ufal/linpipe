include ../../../../scripts/Makefile.python

models.json: $(SCRIPTS_DIR)/create_models_json.py $(wildcard */model.json) | $(SCRIPTS_VENV)
	$(SCRIPTS_PYTHON) $< . -o $@

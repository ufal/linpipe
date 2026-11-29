SCRIPTS = ../../../../scripts

models.json: $(SCRIPTS)/create_models_json.py $(wildcard */model.json)
	$(SCRIPTS)/venv/bin/python $< . -o $@

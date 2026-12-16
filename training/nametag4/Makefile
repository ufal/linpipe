# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

# NameTag 4 training directory
#
#   make             same as `make preprocess`
#   make download    create data_downloads/ with download_data.sh, if missing
#   make preprocess  create data_preprocessed/ with preprocess_data.sh, if
#                    missing (creating data_downloads/ first, if missing)

DOWNLOAD_SCRIPT   ?= ./download_data.sh
PREPROCESS_SCRIPT ?= ./preprocess_data.sh

.PHONY: all download preprocess

all: preprocess

download: data_downloads
preprocess: data_preprocessed

# Runs only when data_downloads/ does not exist.
data_downloads:
	bash $(DOWNLOAD_SCRIPT)

# Runs only when data_preprocessed/ does not exist. The "|" makes
# data_downloads an order-only prerequisite: make checks that it exists
# (and creates it if it doesn't) but ignores its timestamp, so a newer
# data_downloads/ does not cause preprocessing to run again.
data_preprocessed: | data_downloads
	bash $(PREPROCESS_SCRIPT)

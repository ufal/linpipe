// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

%{
#include "core/corpus.h"
#include "core/document.h"
#include "core/selector.h"
#include "lib/json/json.h"
#include "utils/json_utils.h"
%}

/**
 A document, i.e., a sequence of layers with unique names, from the oldest to the latest.

 The document also contains metadata, which are a JSON object.*/
class Document {
 public:
  /// Create an empty document without layers and metadata.
  Document();

  %extend {
    /**
     Add the given layer to the document.

     The layer is moved to the document, resetting the given layer to the state
     of a newly created layer. An unnamed layer is named by its type, and
     a duplicate name is made unique by appending `_2`, `_3`, ...

     The layer can reference only layers already in the document; therefore,
     the referenced layers must be added first, and the references must be set
     to the layers returned by this method, not to the original layers.

     Args:
       layer: the layer to add.

     Returns:
       a reference to the added layer, which is owned by the document and must not be modified.

     Raises:
       LinPipeError: if the layer references a layer not in the document.*/
    const Layer& add_layer(Layer& layer) { return $self->add_layer(layer.move_to_unique()); }

    /**
     Add the given layers to the document, in order.

     The layers are added as by [linpipe.Document.add_layer][], but they are removed
     from the given vector without being re-allocated, so a layer may reference the
     earlier ones, as do the layers returned by [linpipe.View.to_layer][].

     Args:
       layers: the layers to add, from the earliest one; the vector is emptied.

     Returns:
       a reference to the last added layer, which is owned by the document and must not be modified.

     Raises:
       LinPipeError: if there are no layers, or if a layer references a layer not in the document;
         then the failed layer is discarded, the earlier ones stay in the document, and the later
         ones stay in the vector.*/
    const Layer& add_layers(std::vector<std::unique_ptr<Layer>>& layers) {
      if (layers.empty()) throw LinPipeError("No layers to add to the document");
      const Layer* last = nullptr;
      while (!layers.empty()) {
        auto layer = std::move(layers.front());
        layers.erase(layers.begin());
        last = &$self->add_layer(std::move(layer));
      }
      return *last;
    }
  }

  LINPIPE_PYI_SIGNATURE(Document.get_layer(selectors: "str"=""))
  %extend {
    /**
     Return the latest layer matching the given selectors.

     Args:
       selectors: colon-separated `key=value` or `value` selectors, where a missing key means `type`;
         a literal colon is written as `::`. When empty, the latest layer is returned.

     Returns:
       a reference to the latest layer matching all the selectors, which must not be modified.

     Raises:
       LinPipeError: if no layer matches the selectors, or if the selectors are invalid.*/
    const Layer& get_layer(LINPIPE_STRING_VIEW selectors = "") { return *$self->get_layer(parse_selectors(selectors)); }
  }

  %newobject del_layer;
  %extend {
    /**
     Remove the single layer matching the given selectors from the document.

     Args:
       selectors: colon-separated `key=value` or `value` selectors, where a missing key means `type`;
         a literal colon is written as `::`.

     Returns:
       the removed layer.

     Raises:
       LinPipeError: if no layer or multiple layers match the selectors, if the selectors are invalid,
         or if the matching layer is referenced by another layer.*/
    Layer* del_layer(LINPIPE_STRING_VIEW selectors) { return $self->del_layer(parse_selectors(selectors)).release(); }
  }

  /**
   Return the layers of the document, from the oldest to the latest.

   The returned vector is meant for reading; layers should be added using
   [linpipe.Document.add_layer][] and removed using [linpipe.Document.del_layer][].

   Returns:
     a reference to the layers of the document.*/
  const std::vector<std::unique_ptr<Layer>>& layers() const;

  %newobject create_view;
  %extend {
    /**
     Create a view matching the given selectors from the latest suitable layer.

     The selectors whose key starts with `layer_` select the layer (with the prefix
     removed, e.g., `layer_name=text`), the others select the view of the layer.
     The first view matching the view selectors (see [linpipe.Layer.create_view][])
     is created from the latest layer matching the layer selectors and providing
     such a view; a view may accept any value of some selector keys (e.g., `ref`)
     and interpret it itself using the document.

     The view refers to the layer, so the document must outlive it.

     Args:
       selectors: colon-separated `key=value` or `value` selectors, where a missing key means `type`;
         a literal colon is written as `::`.

     Returns:
       the view matching all the view selectors.

     Raises:
       LinPipeError: if no layer provides a matching view, or if the selectors are invalid.*/
    View* create_view(LINPIPE_STRING_VIEW selectors) const { return $self->create_view(parse_selectors(selectors)).release(); }
  }

  %extend {
    /**
     Format the document metadata as JSON.

     Args:
       indent: the number of spaces to indent the JSON with; a compact single-line JSON is produced when negative.

     Returns:
       the JSON representation of the metadata object.*/
    std::string metadata_json(int indent = -1) const { return $self->metadata().dump(indent); }

    /**
     Replace the document metadata by the given JSON.

     Args:
       json: the JSON representation of the new metadata, which must be an object.

     Raises:
       LinPipeError: if the JSON is invalid or is not an object.*/
    void set_metadata_json(LINPIPE_STRING_VIEW json) {
      Json parsed = json_parse(json);
      json_assert_object(parsed);
      $self->metadata() = std::move(parsed);
    }
  }

  /**
   Check whether the document metadata contain the given key.

   Args:
     key: the metadata key.

   Returns:
     whether the metadata contain the key.*/
  bool has_metadata_key(LINPIPE_STRING_VIEW key) const;

  %extend {
    /**
     Return the value of the given metadata key as a string.

     Args:
       key: the metadata key.

     Returns:
       the value itself if it is a string; otherwise, its compact single-line JSON representation.

     Raises:
       LinPipeError: if the metadata do not contain the key.*/
    std::string get_metadata_key(LINPIPE_STRING_VIEW key) const {
      const Json& value = $self->get_metadata_key(key);
      return value.is_string() ? value.get<std::string>() : value.dump();
    }

    /**
     Set the given metadata key to the given string value.

     Args:
       key: the metadata key.
       value: the new value, which is always stored as a string.*/
    void set_metadata_key(LINPIPE_STRING_VIEW key, LINPIPE_STRING_VIEW value) { $self->set_metadata_key(key, std::string(value)); }

    /**
     Return the value of the given metadata key as JSON.

     Args:
       key: the metadata key.
       indent: the number of spaces to indent the JSON with; a compact single-line JSON is produced when negative.

     Returns:
       the JSON representation of the value.

     Raises:
       LinPipeError: if the metadata do not contain the key.*/
    std::string get_metadata_key_json(LINPIPE_STRING_VIEW key, int indent = -1) const { return $self->get_metadata_key(key).dump(indent); }

    /**
     Set the given metadata key to the value described by the given JSON.

     Args:
       key: the metadata key.
       json: the JSON representation of the new value.

     Raises:
       LinPipeError: if the JSON is invalid.*/
    void set_metadata_key_json(LINPIPE_STRING_VIEW key, LINPIPE_STRING_VIEW json) { $self->set_metadata_key(key, json_parse(json)); }
  }

  /**
   Remove the given key from the document metadata.

   Args:
     key: the metadata key.

   Returns:
     whether the metadata contained the key.*/
  bool del_metadata_key(LINPIPE_STRING_VIEW key);
};

LINPIPE_UNIQUE_PTR_VECTOR(Documents, Document, "A vector of documents.");

/**
 A corpus, i.e., a sequence of documents.*/
class Corpus {
 public:
  /// Create an empty corpus.
  Corpus();

  %immutable documents;
  /// The documents of the corpus.
  std::vector<std::unique_ptr<Document>> documents;
};

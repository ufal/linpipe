// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

%{
#include "core/document.h"
#include "core/selector.h"
#include "lib/json/json.h"
#include "utils/json_utils.h"
%}

/**
 A document, i.e., a sequence of layers with unique names, from the oldest to the latest.

 The document keeps its layers alive, and a layer can be in at most one document.
 The document also contains metadata, which are a JSON object.*/
class Document {
 public:
  %extend {
    /// Create an empty document without layers and metadata.
    Document() { return make_ref<Document>().release(); }
  }

  %extend {
    /**
     Add the given layer to the document.

     The layer itself is added to the document, which keeps it alive; it must not
     be modified afterwards. An unnamed layer is named by its type, and a duplicate
     name is made unique by appending `_2`, `_3`, ...

     The layer can reference only layers already in the document; therefore,
     the referenced layers must be added first.

     Args:
       layer: the layer to add.

     Returns:
       the added layer, i.e., the given one.

     Raises:
       LinPipeError: if the layer is already in a document, or if it references
         a layer not in the document.*/
    const Layer& add_layer(Layer& layer) { return $self->add_layer(Ref<Layer>(&layer)); }
  }

  LINPIPE_PYI_SIGNATURE(Document.get_layer(selectors: "str"=""))
  %extend {
    /**
     Return the latest layer matching the given selectors.

     Args:
       selectors: colon-separated `key=value` or `value` selectors, where a missing key means `type`;
         a literal colon is written as `::`. When empty, the latest layer is returned.

     Returns:
       the latest layer matching all the selectors, which must not be modified.

     Raises:
       LinPipeError: if no layer matches the selectors, or if the selectors are invalid.*/
    const Layer& get_layer(LINPIPE_STRING_VIEW selectors = "") { return *$self->get_layer(parse_selectors(selectors)); }
  }

  %extend {
    /**
     Remove the single layer matching the given selectors from the document.

     Args:
       selectors: colon-separated `key=value` or `value` selectors, where a missing key means `type`;
         a literal colon is written as `::`.

     Returns:
       the removed layer, which is no longer in any document and can be modified.

     Raises:
       LinPipeError: if no layer or multiple layers match the selectors, if the selectors are invalid,
         or if the matching layer is referenced by another layer.*/
    Ref<Layer> del_layer(LINPIPE_STRING_VIEW selectors) { return $self->del_layer(parse_selectors(selectors)); }
  }

  %extend {
    /**
     Return the layers of the document, from the oldest to the latest.

     The returned vector is the read-only vector of the document itself, so it
     reflects later changes of the document.
     Layers are added using [linpipe.Document.add_layer][] and removed using
     [linpipe.Document.del_layer][].

     Returns:
       the read-only vector of the layers of the document.*/
    RefVectorHandle<Layer, Document> layers() const { return RefVectorHandle<Layer, Document>::borrow(*$self, $self->layers(), true); }

    /**
     Create a view matching the given selectors from the latest suitable layer.

     The selectors whose key starts with `layer_` select the layer (with the prefix
     removed, e.g., `layer_name=text`), the others select the view of the layer.
     The first view matching the view selectors (see [linpipe.Layer.create_view][])
     is created from the latest layer matching the layer selectors and providing
     such a view; a view may accept any value of some selector keys (e.g., `ref`)
     and interpret it itself using the document.

     The view keeps its layer alive.

     Args:
       selectors: colon-separated `key=value` or `value` selectors, where a missing key means `type`;
         a literal colon is written as `::`.

     Returns:
       the view matching all the view selectors.

     Raises:
       LinPipeError: if no layer provides a matching view, or if the selectors are invalid.*/
    Ref<const View> create_view(LINPIPE_STRING_VIEW selectors) const { return $self->create_view(parse_selectors(selectors)); }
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

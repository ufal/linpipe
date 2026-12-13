// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

%begin %{
#define SWIG_TYPE_TABLE linpipe
%}

%include "std_string.i"
%include <typemaps/swigmacros.swg>

// String parameters and return values corresponding to std::string_view in
// C++; a language can define it as std::string_view to avoid copies, while the
// default std::string works in all languages.
#ifndef LINPIPE_STRING_VIEW
#define LINPIPE_STRING_VIEW std::string
#endif

// Signed indices (allowing negative values counting from the end) are 64-bit integers in all languages.
%apply long long { ptrdiff_t };

// Allow keyword arguments.
%feature("kwargs");

%{
#include "common.h"
using namespace linpipe;
%}

// All C++ exceptions are converted to LinPipeError in the target language.
%{
#include "utils/demangled_class_name.h"

static std::string linpipe_error_message() {
  try {
    throw;
  } catch (const LinPipeError& error) {
    return fmt::format("{} at {}:{} in {}", error.what(), error.location().file_name(), error.location().line(),
                       error.location().function_name());
  } catch (const std::exception& error) {
    return fmt::format("{}: {}", demangled_class_name(typeid(error)), error.what());
  } catch (...) {
    return "unknown exception";
  }
}
%}

// A language-specific interface file may define LINPIPE_RAISE_ERROR(message)
// raising its own LinPipeError before including this file; otherwise
// a generic runtime error prefixed with "LinPipeError: " is raised.
#ifndef LINPIPE_RAISE_ERROR
%include "exception.i"
#define LINPIPE_RAISE_ERROR(message) SWIG_exception(SWIG_RuntimeError, ("LinPipeError: " + message).c_str())
#endif
%exception {
  try {
    $action
  } catch (...) {
    LINPIPE_RAISE_ERROR(linpipe_error_message());
  }
}

// The reference-counted classes (documents, layers, views, ...) are never exposed
// as borrowed pointers: every target-language object owns a reference to its
// C++ object, which is released when the target-language object is destroyed.
// Functions returning Ref<T> or a non-const T* hand over their reference (the
// latter are the constructors returning make_ref<T>(...).release()); functions
// returning a const T*, T&, or const T& acquire a new one.
%{
#include "utils/ref.h"

// The pointer to return, owning a reference, from a function returning T& or a const T*/T&.
template <class T>
static T* linpipe_ref_acquire(const T* object) { return Ref<T>(const_cast<T*>(object)).release(); }
// The pointer to return, owning the handed over reference, from a function returning a non-const T* or Ref<T>.
template <class T>
static T* linpipe_ref_handover(T* object) { return object; }
template <class T>
static T* linpipe_ref_handover(Ref<T>& object) { return object.release(); }
template <class T>
static T* linpipe_ref_handover(SwigValueWrapper<Ref<T>>& object) { return (&object)->release(); }
%}
template <class T> class Ref;

// LINPIPE_REF_COUNTED(Type) wraps the reference-counted class Type, so that every
// function returning Type*, Type&, or Ref<Type> returns an owning Type object.
// LINPIPE_REF_COUNTED_HIERARCHY(Base, Types...) wraps the reference-counted class
// Base and its listed descendants Types, so that every function returning Base*,
// Base&, or Ref<Base> returns the listed class whose TYPE equals the object's
// type(), or Base otherwise. The language-specific parts are the typemaps defined
// by LINPIPE_REF_COUNTED_TYPEMAPS(Type) and LINPIPE_REF_COUNTED_FACTORY(Base, Types...),
// which a language-specific interface file may define before including this file;
// otherwise the generic versions below are used, which select the wrapper type in C++
// (Python, Perl, Ruby, PHP, Lua, ...). A language-specific interface file may also
// define LINPIPE_REF_COUNTED_CUSTOMIZE(Type) to add methods to Type.
#ifndef LINPIPE_REF_COUNTED_TYPEMAPS
%define LINPIPE_REF_COUNTED_TYPEMAPS(Type)
%typemap(out) Type&, const Type*, const Type& {
  %set_output(SWIG_NewPointerObj(%as_voidptr(linpipe_ref_acquire($1)), $descriptor(Type*), SWIG_POINTER_OWN | $owner | %newpointer_flags));
}
%typemap(out) Type*, Ref<Type> {
  %set_output(SWIG_NewPointerObj(%as_voidptr(linpipe_ref_handover($1)), $descriptor(Type*), SWIG_POINTER_OWN | $owner | %newpointer_flags));
}
%enddef
#endif
#ifndef LINPIPE_REF_COUNTED_FACTORY
%define %_linpipe_ref_counted_descriptor(Type)
    if (object->type() == Type::TYPE) descriptor = $descriptor(Type*);
%enddef
%define LINPIPE_REF_COUNTED_FACTORY(Base, Types...)
%typemap(out) Base&, const Base*, const Base& {
  Base* object = linpipe_ref_acquire($1);
  swig_type_info* descriptor = $descriptor(Base*);
  if (object) {
    %formacro(%_linpipe_ref_counted_descriptor, Types)
  }
  %set_output(SWIG_NewPointerObj(%as_voidptr(object), descriptor, SWIG_POINTER_OWN | $owner | %newpointer_flags));
}
%typemap(out) Base*, Ref<Base> {
  Base* object = linpipe_ref_handover($1);
  swig_type_info* descriptor = $descriptor(Base*);
  if (object) {
    %formacro(%_linpipe_ref_counted_descriptor, Types)
  }
  %set_output(SWIG_NewPointerObj(%as_voidptr(object), descriptor, SWIG_POINTER_OWN | $owner | %newpointer_flags));
}
%enddef
#endif
#ifndef LINPIPE_REF_COUNTED_CUSTOMIZE
#define LINPIPE_REF_COUNTED_CUSTOMIZE(Type)
#endif
%define LINPIPE_REF_COUNTED(Type)
%feature("unref") Type "Ref<Type>::adopt($this);";
LINPIPE_REF_COUNTED_TYPEMAPS(Type)
LINPIPE_REF_COUNTED_CUSTOMIZE(Type)
%extend Type {
  /**
   Check whether this object and the given one are the same object.

   Several target-language objects can refer to the same object, e.g., a layer
   added to a document and the layer returned by [linpipe.Document.get_layer][].

   Args:
     other: the object to compare with.

   Returns:
     whether both refer to the same object.*/
  bool same_as(const Type& other) const { return $self == &other; }

  /**
   Return the number of live objects of this class (including its descendants).

   The objects are freed when no other object or target-language object refers
   to them; the count can be used to check that no objects are leaked.

   Returns:
     the number of live objects in the whole process.*/
  static ptrdiff_t live_objects() { return Type::live_objects(); }
}
%enddef
%define LINPIPE_REF_COUNTED_HIERARCHY(Base, Types...)
LINPIPE_REF_COUNTED(Base)
LINPIPE_REF_COUNTED_FACTORY(Base, Types)
%formacro(LINPIPE_REF_COUNTED_TYPEMAPS, Types)
%enddef

// Helper for language-specific factories: the name of the listed class
// whose TYPE equals the object's type(), or Base otherwise.
%define %_linpipe_factory_name(Type)
    if ($self->type() == Type::TYPE) return #Type;
%enddef
%define LINPIPE_FACTORY_CLASS_NAME(Base, Types...)
%extend Base {
  const char* swig_factory_class_name() const {
    %formacro(%_linpipe_factory_name, Types)
    return #Base;
  }
}
%enddef

// SWIG cannot write string default values to a .pyi stub, and generates *args
// instead; methods with them must therefore state their Python signature using
// LINPIPE_PYI_SIGNATURE, which is filled in by bindings/python/pyi_signatures.py.
#ifdef SWIGPYTHON
%define LINPIPE_PYI_SIGNATURE(Signature)
%insert("stub_pyi") %{
#@signature Signature
%}
%enddef
#else
#define LINPIPE_PYI_SIGNATURE(Signature)
#endif

%include "linpipe_vector.i"

LINPIPE_VECTOR(Strings, std::string, str, "A vector of strings.");

// Views, layers, documents, and corpora refer to each other, so their typemaps precede all of them.
LINPIPE_REF_COUNTED_HIERARCHY(View, LabeledTokensView, LabeledTokenSpansView, PlainTextView, TokensView, TokenSpansView);
%typemap(pytyping) View*, View&, const View*, const View&, Ref<View> "View";
LINPIPE_REF_COUNTED_HIERARCHY(Layer, LabeledTokensLayer, LabeledTokenSpansLayer, PlainTextLayer, TokensLayer, TokenSpansLayer);
%typemap(pytyping) Layer*, Layer&, const Layer*, const Layer&, Ref<Layer> "Layer";
LINPIPE_REF_COUNTED(Document);
%typemap(pytyping) Document*, Document&, const Document*, const Document&, Ref<Document> "Document";
LINPIPE_REF_COUNTED(Corpus);
%typemap(pytyping) Corpus*, Corpus&, const Corpus*, const Corpus&, Ref<Corpus> "Corpus";

// All vectors are defined before the classes, whose methods return them.
%{
#include "core/corpus.h"
%}
class Layer;
class Document;
class Corpus;
LINPIPE_REF_VECTOR(Layers, Layer, Document, "A vector of references to layers, which keeps the layers alive.");
LINPIPE_REF_VECTOR(Documents, Document, Corpus, "A vector of references to documents, which keeps the documents alive.");

%include "linpipe_range.i"
%typemap(pytyping) Range* token_range "Range | None";
%typemap(pytyping) const Range* range "Range | None";

%include "linpipe_views.i"
%include "linpipe_layers.i"
%include "linpipe_document.i"
%include "linpipe_corpus.i"
%include "linpipe_version.i"
%include "linpipe_main.i"

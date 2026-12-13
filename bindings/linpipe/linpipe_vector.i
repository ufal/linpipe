// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

// The vectors provide the same core API in all target languages. SWIG's
// own std::vector is not used, because it provides a different API in every
// language; instead, the following minimal declaration is extended by the core
// API and by language-specific additions (e.g., the Python sequence protocol).

%feature("kwargs", "0");
namespace std {
template <class T> class vector {
 public:
  vector();
  vector(const vector& other);

  size_t size() const;
  bool empty() const;
  void clear();
  void push_back(const T& value);
};
}
%feature("kwargs");

%{
static size_t linpipe_vector_index(long long index, size_t size) {
  long long signed_size = size;
  if (index < -signed_size || index >= signed_size) throw std::out_of_range("index out of range");
  return index < 0 ? index + signed_size : index;
}

// An index for inserting, which can also be equal to the size.
static size_t linpipe_vector_insert_index(long long index, size_t size) {
  long long signed_size = size;
  if (index < -signed_size || index > signed_size) throw std::out_of_range("index out of range");
  return index < 0 ? index + signed_size : index;
}

static void linpipe_vector_nonempty(size_t size) {
  if (!size) throw std::out_of_range("vector is empty");
}

// The vectors of references are exported using RefVectorHandle, which either
// owns a vector of references, or borrows a vector stored in a reference-counted
// owner, possibly read-only, keeping the owner alive; copies of a borrowed handle
// borrow the same vector.
template <class T, class Owner>
class RefVectorHandle {
 public:
  RefVectorHandle() = default;
  explicit RefVectorHandle(std::vector<Ref<T>> owned) : owned_(std::move(owned)) {}
  static RefVectorHandle borrow(const Owner& owner, const std::vector<Ref<T>>& vector, bool read_only) {
    RefVectorHandle handle;
    handle.owner_ = Ref<const Owner>(&owner);
    handle.vector_ = const_cast<std::vector<Ref<T>>*>(&vector);
    handle.read_only_ = read_only;
    return handle;
  }
  RefVectorHandle(const RefVectorHandle& other)
      : owner_(other.owner_), owned_(other.owned_), vector_(other.borrowed() ? other.vector_ : &owned_), read_only_(other.read_only_) {}
  RefVectorHandle(RefVectorHandle&& other) noexcept
      : owner_(std::move(other.owner_)), owned_(std::move(other.owned_)), vector_(other.borrowed() ? other.vector_ : &owned_),
        read_only_(other.read_only_) {}
  RefVectorHandle& operator=(RefVectorHandle other) noexcept {
    owner_ = std::move(other.owner_);
    owned_ = std::move(other.owned_);
    vector_ = other.borrowed() ? other.vector_ : &owned_;
    read_only_ = other.read_only_;
    return *this;
  }

  const std::vector<Ref<T>>& elements() const { return *vector_; }
  std::vector<Ref<T>>& mutable_elements() {
    if (read_only_) throw LinPipeError("The vector is read-only");
    return *vector_;
  }

 private:
  bool borrowed() const { return vector_ != &owned_; }

  Ref<const Owner> owner_;
  std::vector<Ref<T>> owned_;
  std::vector<Ref<T>>* vector_ = &owned_;
  bool read_only_ = false;
};
%}

// A language-specific interface file may define LINPIPE_VECTOR_CUSTOMIZE and
// LINPIPE_REF_VECTOR_CUSTOMIZE with the same arguments as the macros below,
// which are then used to customize every vector before it is defined.
#ifndef LINPIPE_VECTOR_CUSTOMIZE
#define LINPIPE_VECTOR_CUSTOMIZE(Name, Type, PyType, Doc)
#endif
#ifndef LINPIPE_REF_VECTOR_CUSTOMIZE
#define LINPIPE_REF_VECTOR_CUSTOMIZE(Name, Type, Owner, Doc)
#endif

// LINPIPE_VECTOR(Name, Type, PyType, Doc) exports std::vector<Type> as a class
// Name documented by Doc, whose elements have the Python type PyType. The core
// API methods accessing elements are bounds-checked, and erase, get, insert, and
// set also accept negative indices counting from the end.
%define LINPIPE_VECTOR(Name, Type, PyType, Doc)
%feature("kwargs", "0");
LINPIPE_VECTOR_CUSTOMIZE(Name, Type, PyType, Doc)
%extend std::vector<Type> {
  const Type& back() const {
    linpipe_vector_nonempty($self->size());
    return $self->back();
  }
  void erase(long long index) { $self->erase($self->begin() + linpipe_vector_index(index, $self->size())); }
  const Type& front() const {
    linpipe_vector_nonempty($self->size());
    return $self->front();
  }
  const Type& get(long long index) const { return (*$self)[linpipe_vector_index(index, $self->size())]; }
  void insert(long long index, const Type& value) { $self->insert($self->begin() + linpipe_vector_insert_index(index, $self->size()), value); }
  void pop_back() {
    linpipe_vector_nonempty($self->size());
    $self->pop_back();
  }
  void set(long long index, const Type& value) { (*$self)[linpipe_vector_index(index, $self->size())] = value; }
}
%template(Name) std::vector<Type>;
%feature("kwargs");
%enddef

// LINPIPE_REF_VECTOR(Name, Type, Owner, Doc) exports RefVectorHandle<Type, Owner>,
// a vector of references to the reference-counted Type, as a class Name documented
// by Doc, with the same core API as LINPIPE_VECTOR, except for the copy constructor.
// The methods inserting elements store references to the given objects, and the
// methods returning elements return references to the stored objects; the objects
// are kept alive by the vector. A vector can also be the vector stored in an object
// of the reference-counted type Owner (e.g., the layers of a document), which it then
// keeps alive; such a vector can be read-only, in which case the methods modifying
// it raise a LinPipeError.
%feature("kwargs", "0");
template <class T, class Owner> class RefVectorHandle {
 public:
  RefVectorHandle();
};
%feature("kwargs");
%define LINPIPE_REF_VECTOR(Name, Type, Owner, Doc)
%feature("kwargs", "0");
LINPIPE_REF_VECTOR_CUSTOMIZE(Name, Type, Owner, Doc)
%extend RefVectorHandle<Type, Owner> {
  size_t size() const { return $self->elements().size(); }
  bool empty() const { return $self->elements().empty(); }
  void clear() { $self->mutable_elements().clear(); }
  Type& back() const {
    linpipe_vector_nonempty($self->elements().size());
    return *$self->elements().back();
  }
  void erase(long long index) {
    auto& elements = $self->mutable_elements();
    elements.erase(elements.begin() + linpipe_vector_index(index, elements.size()));
  }
  Type& front() const {
    linpipe_vector_nonempty($self->elements().size());
    return *$self->elements().front();
  }
  Type& get(long long index) const { return *$self->elements()[linpipe_vector_index(index, $self->elements().size())]; }
  void insert(long long index, Type& value) {
    auto& elements = $self->mutable_elements();
    elements.insert(elements.begin() + linpipe_vector_insert_index(index, elements.size()), Ref<Type>(&value));
  }
  void pop_back() {
    auto& elements = $self->mutable_elements();
    linpipe_vector_nonempty(elements.size());
    elements.pop_back();
  }
  void push_back(Type& value) { $self->mutable_elements().push_back(Ref<Type>(&value)); }
  void set(long long index, Type& value) {
    auto& elements = $self->mutable_elements();
    elements[linpipe_vector_index(index, elements.size())] = Ref<Type>(&value);
  }
}
%template(Name) RefVectorHandle<Type, Owner>;
%feature("kwargs");
%enddef

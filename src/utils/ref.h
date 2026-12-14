// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include <atomic>

#include "common.h"
#include "utils/sharded_counter.h"

namespace linpipe {

template<typename T>
class Ref;

template<typename T, typename U>
Ref<T> static_ref_cast(Ref<U> ref) noexcept;

// A base of the intrusively reference-counted objects of the hierarchy rooted at Root, which must derive from it
// directly and have a virtual destructor. The objects must have protected constructors, so that they can be
// created only by make_ref; they are deleted when the last Ref to them is destroyed, and they cannot be copied
// or moved. The number of live objects of the hierarchy is tracked, without any contention among threads.
template<typename Root>
class RefCounted {
 public:
  RefCounted(const RefCounted&) = delete;
  RefCounted(RefCounted&&) = delete;
  RefCounted& operator=(const RefCounted&) = delete;
  RefCounted& operator=(RefCounted&&) = delete;

  // The number of live objects of the hierarchy; it is exact when no objects are created or destroyed concurrently.
  static ptrdiff_t live_objects() { return ShardedCounter<RefCounted>::value(); }

 protected:
  ~RefCounted() { ShardedCounter<RefCounted>::add(-1); }

 private:
  RefCounted() noexcept { ShardedCounter<RefCounted>::add(1); }
  friend Root;
  template<typename T>
  friend class Ref;

  void ref_acquire() const noexcept {
    ref_count_.fetch_add(1, std::memory_order_relaxed);
  }
  void ref_release() const noexcept {
    static_assert(std::has_virtual_destructor_v<Root>, "The root of RefCounted hierarchy must have a virtual destructor");
    if (ref_count_.fetch_sub(1, std::memory_order_acq_rel) == 1) delete static_cast<const Root*>(this);
  }

  // Every object is born with a single reference, which is adopted by make_ref.
  mutable std::atomic<size_t> ref_count_ = 1;
};

// A shared reference to a RefCounted object, which is null when default-constructed or moved from. Because the
// count is stored in the object itself, a Ref can also be created from a raw pointer to a live object.
template<typename T>
class Ref {
 public:
  Ref() noexcept = default;
  Ref(std::nullptr_t) noexcept {}
  explicit Ref(T* ptr) noexcept : ptr_(ptr) {
    if (ptr_) ptr_->ref_acquire();
  }
  Ref(const Ref& other) noexcept : Ref(other.ptr_) {}
  Ref(Ref&& other) noexcept : ptr_(std::exchange(other.ptr_, nullptr)) {}
  template<typename U>
    requires std::convertible_to<U*, T*>
  Ref(const Ref<U>& other) noexcept : Ref(other.ptr_) {}
  template<typename U>
    requires std::convertible_to<U*, T*>
  Ref(Ref<U>&& other) noexcept : Ref(static_ref_cast<T>(std::move(other))) {}
  ~Ref() {
    if (ptr_) ptr_->ref_release();
  }

  Ref& operator=(const Ref& other) noexcept {
    if (this != &other) Ref(other).swap(*this);
    return *this;
  }
  Ref& operator=(Ref&& other) noexcept {
    Ref(std::move(other)).swap(*this);
    return *this;
  }

  T* get() const noexcept { return ptr_; }
  T& operator*() const noexcept { return *ptr_; }
  T* operator->() const noexcept { return ptr_; }
  explicit operator bool() const noexcept { return ptr_ != nullptr; }

  void reset() noexcept { Ref().swap(*this); }
  void swap(Ref& other) noexcept { std::swap(ptr_, other.ptr_); }

  // Give up the reference without releasing it and return the pointer, which must later be adopted (e.g., by
  // bindings, whose objects own a reference).
  T* release() noexcept { return std::exchange(ptr_, nullptr); }
  // Take over a reference previously given up by release.
  static Ref adopt(T* ptr) noexcept { return Ref(ptr, Adopt{}); }

 private:
  template<typename U>
  friend class Ref;
  template<typename U, typename... Args>
  friend Ref<U> make_ref(Args&&... args);
  template<typename U, typename V>
  friend Ref<U> static_ref_cast(Ref<V> ref) noexcept;

  struct Adopt {};
  Ref(T* ptr, Adopt /*adopt*/) noexcept : ptr_(ptr) {}

  T* ptr_ = nullptr;
};

// Ref(ptr) deduces the type of the reference from the pointer.
template<typename T>
Ref(T*) -> Ref<T>;

template<typename T, typename U>
bool operator==(const Ref<T>& a, const Ref<U>& b) noexcept {
  return a.get() == b.get();
}

template<typename T>
bool operator==(const Ref<T>& a, std::nullptr_t) noexcept {
  return !a;
}

// Convert the reference to one of a base or derived type T, which the object must have; a moved reference
// keeps the reference count unchanged.
template<typename T, typename U>
Ref<T> static_ref_cast(Ref<U> ref) noexcept {
  return Ref<T>(static_cast<T*>(std::exchange(ref.ptr_, nullptr)), typename Ref<T>::Adopt{});
}

// Create a new T, whose constructors must be protected, and return the only Ref to it.
template<typename T, typename... Args>
Ref<T> make_ref(Args&&... args) {
  static_assert(!std::is_constructible_v<T, Args&&...>, "RefCounted objects must have protected constructors");
  struct Made final : T {
    explicit Made(Args&&... args) : T(std::forward<Args>(args)...) {}
  };
  return Ref<T>(new Made(std::forward<Args>(args)...), typename Ref<T>::Adopt{});
}

} // namespace linpipe

// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "lib/doctest/doctest.h"
#include "utils/ref.h"

namespace linpipe {

namespace {

class Shape : public RefCounted<Shape> {
 public:
  virtual ~Shape() { shapes--; }

  static inline int shapes = 0;
  std::string name;

 protected:
  explicit Shape(std::string_view name) : name(name) { shapes++; }
};

class Circle : public Shape {
 public:
  ~Circle() override { circles--; }

  static inline int circles = 0;
  int radius;

 protected:
  explicit Circle(int radius) : Shape("circle"), radius(radius) {
    circles++;
    Ref<Circle> self(this);  // a temporary self-reference during construction does not delete the object
  }
};

static_assert(!std::is_constructible_v<Circle, int>);
static_assert(!std::is_copy_constructible_v<Circle>);
static_assert(!std::is_move_constructible_v<Circle>);
static_assert(!std::is_constructible_v<Ref<Circle>, Ref<Shape>>);
static_assert(!std::is_constructible_v<Ref<Shape>, Ref<const Shape>>);

} // namespace

TEST_CASE("Ref") {
  SUBCASE("deletes the object with the last reference") {
    auto circle = make_ref<Circle>(3);
    CHECK(Shape::live_objects() == 1);
    CHECK(Shape::shapes == 1);
    CHECK(Circle::circles == 1);
    CHECK(circle->radius == 3);
    CHECK((*circle).name == "circle");

    Ref<Circle> copy = circle;
    circle.reset();
    CHECK(circle == nullptr);
    CHECK(Circle::circles == 1);

    copy = nullptr;
    CHECK(Shape::live_objects() == 0);
    CHECK(Shape::shapes == 0);
    CHECK(Circle::circles == 0);
  }

  SUBCASE("converts and compares") {
    auto circle = make_ref<Circle>(1);
    Ref<Shape> shape = circle;
    Ref<const Shape> const_shape = shape;
    CHECK(shape == circle);
    CHECK(const_shape == circle);
    CHECK(const_shape.get() == circle.get());

    Ref<const Shape> moved = std::move(circle);
    CHECK(!circle);  // NOLINT(bugprone-use-after-move)
    CHECK(moved == shape);
    CHECK(Circle::circles == 1);

    Ref<Circle> cast = static_ref_cast<Circle>(Ref<Shape>(make_ref<Circle>(4)));
    CHECK(cast->radius == 4);
    CHECK(Circle::circles == 2);

    shape = make_ref<Shape>("square");
    CHECK(shape != moved);
    CHECK(Shape::live_objects() == 3);
    CHECK(Shape::shapes == 3);
  }

  SUBCASE("can be created from a raw pointer to a live object") {
    auto circle = make_ref<Circle>(2);
    Circle& borrowed = *circle;
    Ref<Circle> shared(&borrowed);
    circle.reset();
    CHECK(Circle::circles == 1);
    CHECK(shared->radius == 2);
  }

  SUBCASE("releases and adopts references") {
    auto circle = make_ref<Circle>(3);
    Circle* raw = Ref<Circle>(circle).release();
    circle.reset();
    CHECK(Circle::circles == 1);

    Ref<Shape> adopted = Ref<Shape>::adopt(raw);
    CHECK(adopted->name == "circle");
    adopted.reset();
    CHECK(Circle::circles == 0);
  }

  SUBCASE("handles null references and self-assignment") {
    Ref<Shape> empty;
    CHECK(empty == nullptr);
    CHECK(empty == Ref<Shape>(nullptr));

    auto shape = make_ref<Shape>("line");
    auto& alias = shape;
    shape = alias;
    shape = std::move(alias);
    CHECK(Shape::shapes == 1);
  }

  CHECK(Shape::live_objects() == 0);
  CHECK(Shape::shapes == 0);
  CHECK(Circle::circles == 0);
}

} // namespace linpipe

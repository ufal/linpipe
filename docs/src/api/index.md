# API Reference

The description of the Python bindings to LinPipe.

Bindings for other languages (like Java) behave analogously, as they are
generated using the same SWIG interface file. However, some conveniences,
specifically the dunder methods (e.g., `__eq__`, `__iter__`, `__getitem__`,
etc.), are available only in Python; see, e.g., the
[Python additions of vectors](vectors/vector.md#python-additions).

## Ownership and Lifetime

### Shared Objects

[Corpora][linpipe.Corpus], [documents][linpipe.Document], [layers][linpipe.Layer],
and [views][linpipe.View] are shared objects: they are never copied when passed
to or returned from LinPipe, so every object referring to them refers to the same
object, and its changes are visible everywhere.

A shared object stays alive as long as anything refers to it, either your code
or another LinPipe object, and it is freed automatically once nothing refers to
it; you never need to keep an object alive manually. LinPipe objects keep alive
the following objects:

- a corpus keeps alive its [documents][linpipe.Corpus.documents];
- a document keeps alive its [layers][linpipe.Document.layers];
- a view keeps alive the [layer it provides access to][linpipe.View.layer];
- a layer keeps alive the views it was created from, and therefore also the
  [layers it references][linpipe.Layer.references];
- a [vector of references](vectors/vector.md#vectors-of-references) keeps alive its
  elements, and a vector borrowed from an object, like the
  [layers of a document][linpipe.Document.layers], also keeps that object alive.

For example, a view stays valid after its document is gone:

```python
document = linpipe.Document()
text = linpipe.PlainTextLayer("text")
text.set_text("Hello world")
document.add_layer(text)
view = document.create_view("plain_text")
del document, text
print(view.text())  # The view keeps the layer alive.
```

In contrast, values like [Range][linpipe.Range], [Version][linpipe.Version],
strings, and [vectors of copies](vectors/vector.md#vectors-of-copies) are always
copied.

### Identity

Every access to a shared object returns a new wrapper object in the target
language, which refers to the same LinPipe object. Therefore, compare shared
objects by `same_as` and not by object identity. In Python, the shared objects
also support `==`, `!=`, and hashing according to the identity of the LinPipe
object, so they can be used in sets and as dictionary keys; however, `is`
compares only the wrappers.

```python
added = document.add_layer(text)
assert added == text and added.same_as(text) and added is not text
```

### Modifying Layers

A layer can be added to at most one document, and once added, it cannot be
modified, because other layers and views of the document may depend on it; all
methods modifying it raise a [LinPipeError][linpipe.LinPipeError]. A layer removed
from its document by [Document.del_layer][linpipe.Document.del_layer] can be
modified and added to a document again.

Views are immutable; a modifiable copy of the viewed data can be created by
[View.to_layers][linpipe.View.to_layers].

### Language-Specific Notes

In Python, an object is released as soon as its last reference is gone.

In Java, an object is released when its wrapper is garbage-collected, which can
happen much later; call `delete()` on a wrapper to release its reference
immediately, after which the wrapper must not be used.

The number of live objects of each class, e.g.,
[Document.live_objects][linpipe.Document.live_objects], can be used to check
that no objects are leaked.

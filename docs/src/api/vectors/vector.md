# Vector

A vector is a typed sequence of elements (a SWIG-wrapped `std::vector`); every
vector type is a separate class, e.g., [Strings][linpipe.Strings] or
[Documents][linpipe.Documents].

## Common API

All vectors provide the same core API in all languages: `get`, `set`, `size`,
`empty`, `clear`, `front`, `back`, `push_back`, `pop_back`, `insert`, `erase`,
and the constructor; `get`, `set`, `insert`, and `erase` accept negative indices
counting from the end.

### Python Additions

In Python, the vectors also support [len][], lazy iteration, indexing using the
`[]` operator (but slices are not supported as indices), item assignment and
deletion, and construction from any iterable. Accessing an element out of range
raises an [IndexError][] in Python (instead of a [LinPipeError][linpipe.LinPipeError]
raised in other languages).

## Kinds of Vectors

### Vectors of Copies

A vector of copies, like [Strings][linpipe.Strings], stores copies of the
inserted values, and the methods returning elements return their copies;
therefore, modifying a returned value does not modify the vector, and the
inserted values stay independent of the vector.

### Vectors of References

A vector of references, like [Layers][linpipe.Layers] or [Documents][linpipe.Documents],
stores references to the inserted objects and keeps them alive while they are in the vector.
Nothing is copied: the inserted object, the stored element, and every object returned for it
are the same object, so modifying any of them modifies all of them. A returned object stays
valid even after it is removed from the vector or the vector is destroyed. In Python, every
access returns a new Python object, so use `==` (or `same_as`) instead of `is` to compare them.

Most vectors of references are independent, like the one returned by
[Layer.references][linpipe.Layer.references]. However, a vector can also be the vector stored in
another object, like the [layers of a document][linpipe.Document.layers] or the
[documents of a corpus][linpipe.Corpus.documents]. Such a vector reflects the changes of that
object, which must be kept alive as long as the vector is used; otherwise, the program may crash.
It can also be read-only, like the layers of a document, which must be added and removed using
[Document.add_layer][linpipe.Document.add_layer] and [Document.del_layer][linpipe.Document.del_layer];
modifying it raises a [LinPipeError][linpipe.LinPipeError].

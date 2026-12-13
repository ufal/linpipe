%module linpipe

// LinPipeError is a Python exception class derived from RuntimeError.
%{
static PyObject* linpipe_error_type = nullptr;
%}
%init %{
  linpipe_error_type = PyErr_NewExceptionWithDoc("linpipe.LinPipeError", "All LinPipe-specific errors are instances of the LinPipeError class.", PyExc_RuntimeError, nullptr);
  if (!linpipe_error_type || PyModule_AddObjectRef(m, "LinPipeError", linpipe_error_type) < 0) return -1;
#ifdef SWIGPYTHON_BUILTIN
  SwigPyBuiltin_AddPublicSymbol(public_interface, "LinPipeError");
#endif
%}
%insert("stub_pyi") %{
class LinPipeError(RuntimeError):
    """All LinPipe-specific errors are instances of the `LinPipeError` class.

    Other errors are reported using the standard Python exceptions; for example,
    invalid argument types raise a [TypeError][] and out-of-range vector indices
    raise an [IndexError][].
    """
%}
// A Python exception already raised (e.g., during iteration) is kept.
#define LINPIPE_RAISE_ERROR(message) do { if (!PyErr_Occurred()) PyErr_SetString(linpipe_error_type, message.c_str()); SWIG_fail; } while (false)

// Strings are passed as std::string_view to avoid copies. Only str is accepted
// (SWIG's typemaps also accept bytes), using its cached UTF-8 representation.
#define LINPIPE_STRING_VIEW std::string_view
%include "std_string_view.i"
%typemap(pytyping) std::string_view "str";
%typemap(typecheck, precedence=SWIG_TYPECHECK_STRINGVIEW) std::string_view "$1 = PyUnicode_Check($input);"
%typemap(in) std::string_view {
  if (!PyUnicode_Check($input)) SWIG_exception_fail(SWIG_TypeError, "in method '$symname', argument $argnum of type '$type'");
  Py_ssize_t size;
  const char* data = PyUnicode_AsUTF8AndSize($input, &size);
  if (!data) SWIG_fail;
  $1 = std::string_view(data, size);
}
%typemap(freearg) std::string_view ""

// Before main writes to the standard output and error, sys.stdout and sys.stderr are flushed.
%{
static void linpipe_python_flush(const char* name) {
  PyObject* stream = PySys_GetObject(name);
  if (!stream || stream == Py_None) return;
  PyObject* result = PyObject_CallMethod(stream, "flush", nullptr);
  result ? Py_DECREF(result) : PyErr_Clear();
}
#define LINPIPE_MAIN_FLUSH_CALLER() (linpipe_python_flush("stdout"), linpipe_python_flush("stderr"))
%}

%include "linpipe_python_vector.i"

// Several Python objects can refer to the same reference-counted object, so
// they compare equal and hash identically exactly when they refer to the same one.
%{
static bool linpipe_python_same(const void* object, PyObject* other, swig_type_info* descriptor) {
  void* other_object = nullptr;
  return SWIG_IsOK(SWIG_ConvertPtr(other, &other_object, descriptor, 0)) && other_object == object;
}
%}
%define LINPIPE_REF_COUNTED_CUSTOMIZE(Base)
%feature("kwargs", "0") Base::__eq__;
%feature("kwargs", "0") Base::__ne__;
%feature("python:compare", "Py_EQ") Base::__eq__;
%feature("python:compare", "Py_NE") Base::__ne__;
%feature("python:slot", "tp_hash", functype="hashfunc") Base::__hash__;
%feature("docstring") Base::__eq__ "Return whether both objects are the same object, see [linpipe.Base.same_as][].";
%feature("docstring") Base::__ne__ "Return whether the objects are not the same object, see [linpipe.Base.same_as][].";
%feature("docstring") Base::__hash__ "Return a hash of the object identity, consistent with `==`.";
%extend Base {
  bool __eq__(PyObject* other) const { return linpipe_python_same($self, other, $descriptor(Base*)); }
  bool __ne__(PyObject* other) const { return !linpipe_python_same($self, other, $descriptor(Base*)); }
  long __hash__() const { return static_cast<long>((std::hash<const void*>{}($self) >> 4) & LONG_MAX); }
}
%enddef

%include "../linpipe/linpipe.i"

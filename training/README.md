# LinPipe Training

**LinPipe Training** is a Python-only package providing training and
evaluation scripts for the LinPipe models.

**The LinPipe homepage is [https://linpipe.org/](https://linpipe.org/)**,
where you will find the documentation, API reference, tutorials, and the latest
news. The current source code is available at
[https://github.com/ufal/linpipe](https://github.com/ufal/linpipe).

## Installation

Training some of the LinPipe models requires [PyTorch](https://pytorch.org/)
(through the [Minnt](https://pypi.org/project/minnt/) framework). PyTorch is
not installed by default, so that you can choose the build suitable for your
hardware, or skip it if you do not need it.

- To install PyTorch automatically (the default PyPI build, which on Linux
  includes CUDA and is several gigabytes large), use:
  ```
  pip install "linpipe.training[torch]"
  ```
- To use a specific PyTorch build (CPU-only or a specific CUDA version), first
  install PyTorch following [https://pytorch.org/get-started/locally/](https://pytorch.org/get-started/locally/),
  for example
  ```
  pip install torch torchvision --index-url=https://download.pytorch.org/whl/cpu
  ```
  and then install LinPipe Training without the extra:
  ```
  pip install linpipe.training
  ```

### Model-specific dependencies

Training individual models may require additional packages, which are
available as extras named after the model. For example, to install the
dependencies needed to train NameTag 4, use
```
pip install "linpipe.training[nametag4]"
```
These extras do not install PyTorch, so combine them with the `[torch]` extra
if you want it installed automatically:
```
pip install "linpipe.training[torch,nametag4]"
```

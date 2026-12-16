# NameTag 4 Training Directory

This is the NameTag 4 actual working directory for training.

Contains:

- `data_downloads/`: The downloaded corpora in their original state. Created
  with `download_data.sh`. Please read and respect the licensing conditions of
  the corpora!
- `data_licensed/`: The privately licensed corpora. Copy or symlink your data
  here manually.
- `data_preprocessed`: Data preprocessed from `data_downloads` and
  `data_licensed` to formats readable by LinPipe with `preprocess_data.sh`.
- `scripts`: scripts for manipulating the data, various helper scripts.

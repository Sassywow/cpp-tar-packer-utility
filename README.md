# cpp-tar-packer-utility - Open-Source Project

A POSIX-compliant tar archive packer and extractor utility written in C++17 (using standard library streams and `<filesystem>`). It packages entire directory structures into a single uncompressed `.tar` tape archive, or extracts files from an archive.

## Project Features

- **No external dependencies**: Uses only standard C++ standard library headers.
- **POSIX Tar Compliant**: Builds correct 512-byte header blocks containing octal-encoded file sizes, standard ustar magic strings, block alignments, and checksum records.
- **Directory Traversal Protection**: Implements a safety filter to drop double-dot segments (`../`) during extraction, protecting against directory traversal attacks.
- **Recursive Scanning**: Packages directory trees recursively using C++17 filesystem iterators.

## Repository Layout

```text
cpp-tar-packer-utility/
├── src/
│   └── packer.cpp
└── README.md
```

## Compilation

Since it uses C++17 standard filesystem libraries, compile using any C++17 compliant compiler:

Using `g++`:

```bash
g++ -std=c++17 src/packer.cpp -o tar-packer
```

## Running the Project

### Create an Archive (-c)

Bundle a directory or file:

```bash
./tar-packer -c /path/to/source/folder archive.tar
```

### Extract an Archive (-x)

Extract files to a destination directory:

```bash
./tar-packer -x archive.tar /path/to/destination/folder
```

## Tape Archive Format Details

The POSIX tar archive is structured as follows:
1. Every file or directory is packed with a 512-byte binary metadata header.
2. The file's raw contents are appended immediately after the header, padded with trailing null bytes to align with 512-byte block offsets.
3. The end of the archive is indicated by at least two consecutive blocks filled entirely with null bytes (1024 nulls).

## Error Handling

The packer logs validation warnings for corrupted binary blocks or unsafe paths.

---
*Released under the MIT License by Sassywow.*

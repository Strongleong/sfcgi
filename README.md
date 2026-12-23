# sfcgi

Strongleongs (or simple) FastCGI single file header-only library.

WIP

## Table of Contents

- [Building the examples](#building-the-examples)
- [Related projects](#related-projects)

## Building the examples

sfcgi uses [build.c](https://github.com/Strongleong/build.c).

```console
cc -o build build.c
./build --help
```

The inspector uses [Optly](https://github.com/Strongleong/Optly) for argument parsing and [logcie](https://github.com/Strongleong/logcie) for logging.

From a checkout, run `./build` to compile the inspector. To try it with nginx, run

```console
./build nginx
./out/inspect
```

## Related projects

- [Optly](https://github.com/Strongleong/Optly) — Command-line argument parsing in C.
- [logcie](https://github.com/Strongleong/logcie) — Single-header logging with custom sinks.
- [Strum](https://github.com/Strongleong/Strum) — Run command-line tests from `.tspec` files.

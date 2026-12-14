# sfcgi

Strongleongs (or simple) FastCGI single file header-only library.

WIP

## How to build examples:

SFCGI uses build system [build.c](https://github.com/strongleong/build.c)

Compile it once, then use the binary:

```console
cc ./build.c -o build
./build
./build nginx
./out/inspect
```

Run `./build help` for more info.

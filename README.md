# json-mini

Small **C++17** JSON library and CLI: parse, validate, and pretty-print JSON with clear line/column errors.

No third-party dependencies.

## Status

Library, CLI, unit tests, and CI. Parser follows a practical RFC 8259 subset: strict whitespace, `\uXXXX` / surrogate pairs, duplicate-key rejection, and finite number serialization.

## Build

```bash
make
make test
```

Windows (MinGW/LLVM):

```bat
build.bat
build.bat test
```

## Usage

```bash
./json-mini --pretty --file samples/example.json
./json-mini --validate --file samples/example.json
./json-mini --pointer /users/0/name --file samples/example.json
```

Windows PowerShell:

```powershell
.\build\json-mini.exe --pretty --file samples\example.json
.\build\json-mini.exe --validate --file samples\example.json
'{"a/b":[10,20]}' | .\build\json-mini.exe --pointer '/a~1b/1'
'{"a":[1,true,null]}' | .\build\json-mini.exe --pretty
```

`--validate` parses the input and exits `0` on success without printing the value.
`--pointer` selects a value using an
[RFC 6901 JSON Pointer](https://www.rfc-editor.org/rfc/rfc6901). Use `~1` for
`/` and `~0` for `~` within object keys; an empty pointer selects the root.

## Library

```cpp
#include "json_mini.hpp"
auto v = jsonmini::parse(text);
std::cout << v.stringify(true);

if (const auto *name = v.find_pointer("/users/0/name")) {
    std::cout << name->stringify();
}
```

`ParseError` reports line and column for invalid input.
`find_pointer` returns `nullptr` when the pointer is invalid or does not resolve.

## Exit codes

- `0` — success (`--validate` prints nothing)
- `1` — parse / runtime error
- `2` — usage or I/O error

## License

MIT

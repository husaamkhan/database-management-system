# Bugs

Line numbers are as of 2026-12-28 and will drift as the code changes.

## Build errors

These are warnings that `-Werror` makes fatal. All are now fixed, so
`./build.sh` and `./build.sh test` both pass.

### source/ra_query_representation.c

- [x] Line 342: unused parameter `node`. Add `(void)node;`.
- [x] Line 463: unused parameter `node`. Add `(void)node;`.
- [x] Line 469: unused parameter `node`. Add `(void)node;`.
- [x] Line 475: unused parameter `node`. Add `(void)node;`.
- [x] Line 481: unused parameter `node`. Add `(void)node;`.
- [x] Line 421: compares `int` with `size_t`. Use `size_t i`.
- [x] Line 423: `token` shadows the one at line 358. Rename to `column_token`.
- [x] Line 286: `build_relation_definition` is never called. The compiler only
      reports this once the errors above are fixed. Either mark it
      `__attribute__((unused))` for now, or call it from `build()`.

### test/test_lexer.c

- [x] Line 63: compares `int` with `size_t`. Use `size_t i`.
- [x] Lines 306, 315, 953: tests never registered in `main()`, so they never ran.
      Only reported once the error above is fixed. Add `RUN_TEST` for each.

### test/test_parser.c

All four shadow the global declared at line 6. Renaming the global fixes them
all.

- [x] Line 8
- [x] Line 20
- [x] Line 39
- [x] Line 46

## Runtime bugs

- [ ] **Wrong pointer stored for column names**
      (`source/ra_query_representation.c:212`). Pass `&column_name`, not
      `column_name`. The list stores pointers, so this copies the name's
      characters instead. Not reachable until `build_relation_definition` is
      called.
- [ ] **Wrong pointer stored for queries**
      (`source/ra_query_representation.c:578`). Pass `&representation`, not
      `representation`. Also check the return value. Triggers once a query
      builds successfully.
- [ ] **Failed queries exit with success** (`source/main.c:140`). `build()`
      returns silently when a query fails, and `main` never checks
      `builder->has_error`, so it still returns 0.
- [ ] **File closed twice** (`include/common.h:72` and `source/main.c:83`). If
      `ftell` fails, `read_file` closes the file and `main` closes it again.
      Remove the `fclose` in `read_file`.
- [ ] **Memory leak in `array_list_create`** (`include/common.h:399`). If
      allocating the backing array fails, `list` is not freed. Add
      `free(list);` before the return.
- [ ] **Lone `/` counted as a token** (`source/lexer.c:277`). The error path
      removes the token but then uses `break`, so `count_out` still goes up.
      For `a / b` the count is 3 but only 2 tokens are stored. Use `continue`,
      like the other error paths. `main` is not affected because it exits on
      `lexer.has_error`. No test covers this.
- [ ] **`read_file` does not check `malloc`** (`include/common.h:80`). If it
      fails, `fread` is given a NULL buffer. Also, an empty file is reported as
      "Couldn't read file", because `fread` returns 0 (line 82).
- [ ] **Unchecked allocations in `main`** (`source/main.c:133` and `138`).
      `builder` and `representation_list` are never checked for NULL, and
      `build()` dereferences `builder` immediately. Both, along with
      `representation_arena`, are also never freed, which is harmless at exit.
- [ ] **Column list sized from the wrong node**
      (`source/ra_query_representation.c:421`). `build_project` uses
      `node->token_count`, not `node->left_child->token_count`. The list grows
      when needed, so this only wastes arena space. Not reachable until the
      input builders are implemented.

## clang-tidy errors

The clang-tidy hook treats these as errors, so it fails on every edit to the
files below until they are fixed. There are 123. All but 2 come from
`clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling`, which
flags C library calls that don't check buffer sizes. Do not suppress the check.

clang-tidy suggests `fprintf_s`, `snprintf_s` and `memcpy_s`, but glibc does not
provide them. We would need our own bounds-checked helpers, or a library that
has them.

- [ ] **`fprintf`** (114). All come from the `LOG_ERR` macro
      (`include/common.h:16`), so fixing it there fixes every one.
  - [ ] `source/parser.c` (67)
  - [ ] `source/ra_query_representation.c` (18)
  - [ ] `source/lexer.c` (8)
  - [ ] `source/main.c` (5)
  - [ ] `include/common.h` (16)
- [ ] **`memcpy`** (6): `source/ra_query_representation.c` lines 47, 164, 208
      and 450, and `include/common.h` lines 545 and 553.
- [ ] **`snprintf`** (1): `source/parser.c:1600`.

The other 2 are already listed under "Runtime bugs":

- [ ] **`clang-analyzer-unix.Stream`** (1): `source/main.c:83`, the file closed
      twice.
- [ ] **`clang-analyzer-unix.Malloc`** (1): `include/common.h:397`, the leak in
      `array_list_create`. It is also reported when checking `source/main.c`.

## Test gaps

- [ ] No test calls `build()`, so the two wrong-pointer bugs would not be
      caught.

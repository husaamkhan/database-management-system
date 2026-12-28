# Bugs

Line numbers are as of 2026-12-28 and will drift as the code changes.

## Build errors

These are warnings that `-Werror` makes fatal. Both `./build.sh` and
`./build.sh test` fail until they are fixed.

### source/ra_query_representation.c

- [ ] Line 342: unused parameter `node`. Add `(void)node;`.
- [ ] Line 463: unused parameter `node`. Add `(void)node;`.
- [ ] Line 469: unused parameter `node`. Add `(void)node;`.
- [ ] Line 475: unused parameter `node`. Add `(void)node;`.
- [ ] Line 481: unused parameter `node`. Add `(void)node;`.
- [ ] Line 421: compares `int` with `size_t`. Use `size_t i`.
- [ ] Line 423: `token` shadows the one at line 358. Rename to `column_token`.
- [ ] Line 286: `build_relation_definition` is never called. The compiler only
      reports this once the errors above are fixed. Either mark it
      `__attribute__((unused))` for now, or call it from `build()`.

### test/test_lexer.c

- [ ] Line 63: compares `int` with `size_t`. Use `size_t i`.

### test/test_parser.c

All four shadow the global declared at line 6. Renaming the global fixes them
all.

- [ ] Line 8
- [ ] Line 20
- [ ] Line 39
- [ ] Line 46

## Runtime bugs

- [ ] **Wrong pointer stored for column names**
      (`source/ra_query_representation.c:212`). Pass `&column_name`, not
      `column_name`. The list stores pointers, so this copies the name's
      characters instead. Not reachable until `build_relation_definition` is
      called.
- [ ] **Wrong pointer stored for queries**
      (`source/ra_query_representation.c:570`). Pass `&representation`, not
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

## Test gaps

- [ ] No test calls `build()`, so the two wrong-pointer bugs would not be
      caught.

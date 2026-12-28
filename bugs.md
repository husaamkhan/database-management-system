# Bugs

Line numbers are as of 2026-12-28 and will drift as the code changes.

## Build errors

These are warnings that `-Werror` makes fatal. Both `./build.sh` and
`./build.sh test` fail until they are fixed.

### source/ra_query_representation.c

- [ ] Line 387: unused parameter `node`. Add `(void)node;`.
- [ ] Line 523: unused parameter `node`. Add `(void)node;`.
- [ ] Line 529: unused parameter `node`. Add `(void)node;`.
- [ ] Line 535: unused parameter `node`. Add `(void)node;`.
- [ ] Line 541: unused parameter `node`. Add `(void)node;`.
- [ ] Line 472: compares `int` with `size_t`. Use `size_t i`.
- [ ] Line 474: `token` shadows the one at line 403. Rename to `column_token`.
- [ ] Line 323: `build_relation_definition` is never called. The compiler only
      reports this once the errors above are fixed. Either mark it
      `__attribute__((unused))` for now, or call it from `build()`.

### test/test_lexer.c

- [ ] Line 61: compares `int` with `size_t`. Use `size_t i`.

### test/test_parser.c

All four shadow the global declared at line 6. Renaming the global fixes them
all.

- [ ] Line 8
- [ ] Line 23
- [ ] Line 51
- [ ] Line 68

## Runtime bugs

- [ ] **Wrong pointer stored for column names**
      (`source/ra_query_representation.c:245`). Pass `&column_name`, not
      `column_name`. The list stores pointers, so this copies the name's
      characters instead. Not reachable until `build_relation_definition` is
      called.
- [ ] **Wrong pointer stored for queries**
      (`source/ra_query_representation.c:638`). Pass `&representation`, not
      `representation`. Also check the return value. Triggers once a query
      builds successfully.
- [ ] **Failed queries exit with success** (`source/main.c:159`). `build()`
      returns silently when a query fails, and `main` never checks
      `builder->has_error`, so it still returns 0.
- [ ] **File closed twice** (`include/common.h:73` and `source/main.c:84`). If
      `ftell` fails, `read_file` closes the file and `main` closes it again.
      Remove the `fclose` in `read_file`.
- [ ] **Memory leak in `array_list_create`** (`include/common.h:410`). If
      allocating the backing array fails, `list` is not freed. Add
      `free(list);` before the return.

## Test gaps

- [ ] No test calls `build()`, so the two wrong-pointer bugs would not be
      caught.

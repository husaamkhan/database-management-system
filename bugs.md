# Bugs

Line numbers are as of 2026-12-28 and will drift as the code changes.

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

The clang-tidy hook treats these as errors, so it fails on every edit to
`source/main.c` and `include/common.h` until they are fixed. Both are already
listed under "Runtime bugs":

- [ ] **`clang-analyzer-unix.Stream`** (1): `source/main.c:83`, the file closed
      twice.
- [ ] **`clang-analyzer-unix.Malloc`** (1): `include/common.h:397`, the leak in
      `array_list_create`. It is also reported when checking `source/main.c`.

## Test gaps

- [ ] No test calls `build()`, so the two wrong-pointer bugs would not be
      caught.

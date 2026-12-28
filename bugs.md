# Bugs

Line numbers are as of 2026-12-28 and will drift as the code changes.

## Runtime bugs

- **Wrong pointer stored for column names**
  (`source/ra_query_representation.c:212`). Pass `&column_name`, not
  `column_name`. The list stores pointers, so this copies the name's
  characters instead. Not reachable until `build_relation_definition` is
  called.
- **Wrong pointer stored for queries**
  (`source/ra_query_representation.c:578`). Pass `&representation`, not
  `representation`. Also check the return value. Triggers once a query
  builds successfully.
- **Failed queries exit with success** (`source/main.c:140`). `build()`
  returns silently when a query fails, and `main` never checks
  `builder->has_error`, so it still returns 0.
- **`read_file` does not check `malloc`** (`include/common.h:79`). If it
  fails, `fread` is given a NULL buffer. Also, an empty file is reported as
  "Couldn't read file", because `fread` returns 0 (line 81).
- **`read_file` treats partial reads as success** (`include/common.h:81`).
  Only a result of 0 counts as an error. After a partial read, `size_out`
  still holds the full size, so the lexer reads uninitialised memory.
  Compare the result with `*size_out`.
- **No error message when `ftell` fails** (`include/common.h:70`). The
  program exits with a failure code but prints nothing. Happens when the
  query file is a pipe, e.g. `bin/ra <(echo 'project[a](R)')`.
- **`read_file` ignores `fseek` results** (`include/common.h:66` and `77`).
  If the first fails, the size could be wrong. If the second fails, nothing
  is likely to be read, which gives the "Couldn't read file" error.
- **Unchecked allocations in `main`** (`source/main.c:133` and `138`).
  `builder` and `representation_list` are never checked for NULL, and
  `build()` dereferences `builder` immediately. Both, along with
  `representation_arena`, are also never freed, which is harmless at exit.
- **Column list sized from the wrong node**
  (`source/ra_query_representation.c:421`). `build_project` uses
  `node->token_count`, not `node->left_child->token_count`. The list grows
  when needed, so this only wastes arena space. Not reachable until the
  input builders are implemented.

## Test gaps

- No test calls `build()`, so the two wrong-pointer bugs would not be
  caught.

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

/* ==================================================
* LOGGING
* =================================================== */

#define LOG(fmt, ...)     printf(fmt "\n", ##__VA_ARGS__)
#define LOG_ERR(fmt, ...) fprintf(stderr, "[ERROR] " fmt "\n", ##__VA_ARGS__)

#ifdef DEBUG
#define LOG_DBG(fmt, ...) printf("[DEBUG] " fmt "\n", ##__VA_ARGS__)
#else
#define LOG_DBG(fmt, ...) ((void)0)
#endif


/* ==================================================
* UTILITY FUNCTIONS
* ================================================== */

/*
* Rounds a value up to the next multiple of the given alignment.
*
* Input:
*   alignment - Required alignment.
*   value     - Value to align.
*
* Output:
*   None.
*
* Returns:
*   The value rounded up to the next multiple of alignment.
*/
static inline size_t align_up(size_t alignment, size_t value)
{
	size_t r = value % alignment;
	if (r != 0)
	{
		value += alignment - r;
	}

	return value;
}

/*
* Reads the contents of a file into a newly allocated buffer.
*
* Input:
*   in - File stream to read from.
*
* Output:
*   size_out - Set to the number of bytes read.
*
* Returns:
*   A pointer to the allocated file contents, or NULL if reading fails.
*/
static inline char *read_file(FILE *in, size_t *size_out)
{
	fseek(in, 0, SEEK_END);

	long size = ftell(in);

	if (size < 0)
	{
		fclose(in);
		return NULL;
	}

	*size_out = (size_t)size;

	fseek(in, 0, SEEK_SET);

	char *buffer = malloc(*size_out);

	if (!fread(buffer, 1, *size_out, in))
	{
		LOG_ERR("Couldn't read file");
		free(buffer);
		return NULL;
	}

	return buffer;
}

/* ==================================================
* DATA
* ================================================== */

typedef struct
{
	int row;
	int col;
} FilePosition;

typedef enum
{
	LPAREN,
	RPAREN,
	LBRACKET,
	RBRACKET,
	LBRACE,
	RBRACE,
	DOT,
	COMMA,
	EQUAL,
	NOT_EQUAL,
	LESS_THAN,
	LESS_THAN_OR_EQUAL,
	GREATER_THAN,
	GREATER_THAN_OR_EQUAL,
	NUMBER,
	STRING,
	WORD,
	NEWLINE,
	COMMENT,
	SELECT,
	PROJECT,
	RENAME, // TODO: remove rename since its not a feature in sql
	UNION,
	INTERSECT,
	MINUS,
	TIMES,
	JOIN,
	JOIN_RELATIONS,
	AND,
	OR,
	NOT,
	IDENT,
	RELATION_DEFINITION,
	TUPLE
} Category;

typedef struct
{
	Category        category;
	const char     *lexeme_start;
	size_t          lexeme_length;
	FilePosition    pos;
} Token;

/* ==================================================
* ARENA
* ================================================== */

#define ARENA_INITIAL_CAPACITY 64 * 1024 // 64KiB initial capacity

typedef struct
{
	char *base;
	size_t used;
	size_t capacity;
	size_t prev_used; // used for arena_pop because arena_push aligns upwards
} Arena;

/*
* Creates an empty arena.
*
* Input:
*   initial_capacity - Initial capacity of the arena in bytes.
*
* Output:
*   None.
*
* Returns:
*   A newly initialized Arena.
*/
static inline Arena arena_create(size_t initial_capacity)
{
	// TODO: mmap is Linux/POSIX-specific and won't work on other platforms
	char *base = mmap(
		NULL,
		initial_capacity,
		PROT_READ | PROT_WRITE,
		MAP_PRIVATE | MAP_ANONYMOUS,
		-1,
		0);

		if (base == MAP_FAILED)
		{
			LOG_ERR("Arena reservation failed!");
			exit(EXIT_FAILURE);
		}

		return (Arena)
		{
			.base      = base,
			.used      = 0,
			.capacity  = initial_capacity,
			.prev_used = 0
		};
}

/*
* Releases the arena's memory back to the OS.
*
* Input:
*   arena - Arena to destroy.
*/
static inline void arena_destroy(Arena *arena)
{
	if (arena->base == NULL)
	{
		LOG_ERR("Attempted to destroy an uninitialized or already destroyed arena!");
		return;
	}

	// TODO: munmap is Linux/POSIX-specific and won't work on other platforms
	if (munmap(arena->base, arena->capacity) != 0)
	{
		LOG_ERR("Arena release failed!");
	}

	arena->base = NULL;
	arena->used = 0;
	arena->capacity = 0;
	arena->prev_used = 0;
}

/*
* Allocates memory from an arena.
*
* Input:
*   arena     - Arena to allocate from.
*   size      - Number of bytes to allocate.
*   alignment - Required alignment of the allocation.
*
* Output:
*   The arena's used space is advanced by the allocation size.
*   The allocation fails if the arena does not have enough remaining capacity.
*
* Returns:
*   A pointer to the allocated memory.
*/
// TODO: probably shouldn't exit on failure
static inline void *arena_push(Arena *arena, size_t size, size_t alignment)
{
	if (alignment == 0)
	{
		LOG_ERR("Arena allocation alignment must be nonzero!");
		exit(EXIT_FAILURE);
	}

	size_t aligned_used = align_up(alignment, arena->used);

	if (aligned_used > arena->capacity || size > arena->capacity - aligned_used)
	{
		LOG_ERR("Arena capacity exceeded!");
		exit(EXIT_FAILURE);
	}

	void *ptr = arena->base + aligned_used;
	arena->prev_used = arena->used; // tracks previous used for arena_pop
	arena->used = aligned_used + size;
	return ptr;
}


/*
* Reverts the last arena allocation by resetting the used pointer to its previous location.
*
* Input:
*   arena - Arena to pop from.
*
* Output:
*   arena->used is reset to the value before the last arena_push.
*
* Returns:
*   None.
*/
static inline void arena_pop(Arena *arena)
{
	/*
	TODO: In the future, i would change the arena implementation to allocate each block with
	a header that tracks what the prev_used was. That way, we can allow more than one pop
	at a time. I would then add a get() function that gets the data at a specific position
	*/
	// used instead of something like arena->used -= size of type as arena_push
	// aligns upwards. just subtracting the size of the type would not get rid
	// of any alignment padding from when the arena_push aligned upwards.
	arena->used = arena->prev_used;
}

#define token_new(arena)((Token *)arena_push((arena), sizeof(Token), _Alignof(Token)))

/* ==================================================
* TREE
* ================================================== */

typedef struct TreeNode
{
	struct TreeNode *parent;
	struct TreeNode *left_child;
	struct TreeNode *right_child;

	// TODO: maybe change this to array list later?
	Token **token_arr;
	size_t token_count;
} TreeNode;

typedef struct StatementNode
{
	TreeNode *root;
	struct StatementNode *next;
} StatementNode;

typedef struct
{
	StatementNode *head;
	StatementNode *tail;
} Tree;

static inline TreeNode *tree_node_create(Arena *arena, size_t token_count, TreeNode *parent, TreeNode *left_child, TreeNode *right_child)
{
	TreeNode *node = arena_push(arena, sizeof(TreeNode), _Alignof(TreeNode));

	Token **token_arr = NULL;
	if (token_count > 0)
	{
		token_arr = arena_push(arena, sizeof(Token *) * token_count, _Alignof(Token *));
	}

	*node = (TreeNode){
		.parent = parent,
		.left_child = left_child,
		.right_child = right_child,
		.token_arr = token_arr,
		.token_count = token_count
	};

	return node;
}

/* ==================================================
* ARRAYLIST
* ================================================== */

#define ARRAY_LIST_INITIAL_CAPACITY 2

typedef struct
{
    void *arr;
    size_t size;
    size_t capacity;
    size_t element_size;
    size_t element_alignment;
    Arena *arena; // if set, memory is allocated in arena rather than heap
} ArrayList;

/*
 * Creates a heap-allocated array list.
 *
 * Input:
 *   element_size       -   Size of each element
 *   initial_capacity   -   Initial capacity of the array list. If 0, the
 *                          default initial capacity is used.
 *
 * Output:
 *      None.
 *
 * Returns:
 *      A pointer to the initialized array list, or NULL if allocation fails
 *      or the arguments are invalid.
 */
static inline ArrayList *array_list_create
(
    size_t element_size,
    size_t initial_capacity
)
{
    if (element_size == 0)
    {
        LOG_ERR("Invalid element size provided for array list initialization");
        return NULL;
    }

    if (initial_capacity == 0)
    {
        initial_capacity = ARRAY_LIST_INITIAL_CAPACITY;
    }

    if (element_size > SIZE_MAX / initial_capacity)
    {
        LOG_ERR("Invalid element size provided for array list initialization");
        return NULL;
    }

    ArrayList *list = malloc(sizeof(ArrayList));

    if (list == NULL)
    {
        LOG_ERR("Failed to allocate memory on heap for array list");
        return NULL;
    }

    void *arr = malloc(initial_capacity * element_size);

    if (arr == NULL)
    {
        LOG_ERR(
            "Failed to allocate memory on heap for array list backing array"
        );
        return NULL;
    }

    *list = (ArrayList) {
        .arr                = arr,
        .size               = 0,
        .capacity           = initial_capacity,
        .element_size       = element_size,
        .element_alignment  = 0,
        .arena              = NULL
    };

    return list;
}

/*
 * Creates an arena-allocated array list.
 *
 * Input:
 *   arena              -   Arena to allocate the array list from
 *   element_size       -   Size of each element
 *   element_alignment  -   Alignment of each element to be used for arena
 *                          allocation
 *   initial_capacity   -   Initial capacity of the array list. If 0, the
 *                          default initial capacity is used
 *
 * Output:
 *      None
 *
 * Returns:
 *      A pointer to the initialized array list, or NULL if the arguments are
 *      invalid.
 */
static inline ArrayList *array_list_arena_create
(
    Arena *arena,
    size_t element_size,
    size_t element_alignment,
    size_t initial_capacity
)
{
    if (element_size == 0 || element_alignment == 0 || arena == NULL)
    {
        LOG_ERR("Failed to create array list. Element size cannot be 0.");
        return NULL;
    }

    if (initial_capacity == 0)
    {
        initial_capacity = ARRAY_LIST_INITIAL_CAPACITY;
    }

    if (element_size > SIZE_MAX / initial_capacity)
    {
        LOG_ERR(
            "Failed to create array list. Provided element size would "
            "overflow size_t."
        );
        return NULL;
    }

    ArrayList *list = arena_push(
        arena,
        sizeof(ArrayList),
        _Alignof(ArrayList)
    );

    void *arr = arena_push(
        arena,
        initial_capacity * element_size,
        element_alignment
    );

    *list = (ArrayList) {
        .arr                = arr,
        .size               = 0,
        .capacity           = initial_capacity,
        .element_size       = element_size,
        .element_alignment  = element_alignment,
        .arena              = arena
    };

    return list;
}

/*
 * Appends an element to the end of the array list.
 *
 * If the array list has insufficient capacity, its capacity is doubled.
 * Heap-allocated lists use realloc to resize their backing array, while
 * arena-allocated lists allocate a new backing array and copy the existing
 * elements into it.
 *
 * Input:
 *   list   -   Array list to append to.
 *   item   -   Pointer to the element to append. Its contents are copied into
 *              the backing array.
 *
 * Output:
 *      The array list is updated with the appended element. Its backing array
 *      may be reallocated if additional capacity is required.
 *
 * Returns:
 *      true if the element was successfully appended, false otherwise.
 */
static inline bool array_list_append(ArrayList *list, const void *item)
{
    if (list == NULL || item == NULL)
    {
        LOG_ERR("Array list append failed: list or item pointer is NULL");
        return false;
    }

    // resize array if there is no room to append an item
    if (list->size >= list->capacity)
    {
        // prevent capacity multiplication overflow
        if (list->capacity > SIZE_MAX / 2)
        {
            LOG_ERR("Array list append failed: capacity overflow");
            return false;
        }

        size_t new_capacity = list->capacity * 2;

        // prevent allocation size multiplication overflow
        if (new_capacity > SIZE_MAX / list->element_size)
        {
            LOG_ERR(
                "Array list append failed: backing array allocation size "
                "would overflow"
            );
            return false;
        }

        size_t new_size = new_capacity * list->element_size;

        void *new_arr;

        if (list->arena == NULL)
        {
            new_arr = realloc(list->arr, new_size);

            if (new_arr == NULL)
            {
                LOG_ERR(
                    "Array list append failed: heap reallocation of backing "
                   "array failed"
                );
                return false;
            }
        }
        else
        {
            /*
            note: this allocates a new array that is double the size of the
            original on the arena and copies everything over. notice that it
            does not free the original list. that's because we can't free
            individual allocations from an arena, since arena allocation is
            bump-based. the memory can only be reclaimed when the arena is
            destroyed. this is a tradeoff with arena allocators
            */
            new_arr = arena_push(
                list->arena,
                new_size,
                list->element_alignment
            );

            memcpy(
                new_arr,
                list->arr,
                list->size * list->element_size
            );
        }

        list->arr = new_arr;
        list->capacity = new_capacity;
    }

    void *destination = (char *)list->arr + list->size * list->element_size;
    memcpy(destination, item, list->element_size);

    list->size++;

    return true;
}

/*
 * Retrieves an element from the array list at the specified index.
 *
 * Input:
 *   list   -   Array list to retrieve an element from.
 *   i      -   Zero-based index of the element.
 *
 * Output:
 *      None.
 *
 * Returns:
 *      A pointer to the requested element, or NULL if the list is NULL or
 *      the index is out of bounds.
 */
static inline void *array_list_get(ArrayList *list, size_t i)
{
    if (list == NULL || i >= list->size) return NULL;
    return (char *)list->arr + i * list->element_size;
}

/*
 * Frees a heap-allocated array list. Doesn't do anything if array list is
 * allocated in an arena.
 *
 * Input:
 *   list   -   Array list to free.
 *
 * Output:
 *      The list and its backing array are deallocated.
 *
 * Returns:
 *      None.
 *
 * Note:
 *      Arena-allocated lists are not freed individually. Their memory is
 *      reclaimed when the associated arena is destroyed.
 */
static inline void array_list_free(ArrayList *list)
{
    if (list == NULL)
    {
        LOG("Array list free skipped: list pointer is NULL");
        return;
    }

    // if list is arena-backed, do not free. the arena must be
    // destroyed to reclaim the memory
    // TODO: probably shouldn't silently return if arena is being used
    if (list->arena != NULL)
    {
        LOG(
            "Array list free skipped: arena-backed list memory must be "
            "reclaimed by destroying the arena"
        );
        return;
    }

    free(list->arr);
    free(list);
}

/* ==================================================
* LINKEDLIST
* ================================================== */

typedef struct LinkedListNode
{
    void *data;
    struct LinkedListNode *next;
} LinkedListNode;

typedef struct
{
    LinkedListNode *head;
    LinkedListNode *tail;
    size_t size;
    Arena *arena;
} LinkedList;

/*
* Creates an arena-allocated linked list.
*
* Input:
*   arena - Arena to allocate the linked list from.
*
* Output:
*   None.
*
* Returns:
*   A pointer to the initialized LinkedList, or NULL if the arena is NULL.
*/
static inline LinkedList *linked_list_arena_create(Arena *arena)
{
    if (arena == NULL)
    {
        return NULL;
    }

    LinkedList *list = arena_push(
        arena,
        sizeof(LinkedList),
        _Alignof(LinkedList)
    );

    *list = (LinkedList)
    {
        .head = NULL,
        .tail = NULL,
        .size = 0,
        .arena = arena
    };

    return list;
}

/*
* Appends an element to the end of the linked list.
*
* Input:
*   list - Linked list to append to.
*   data - Pointer to the data to store in the new node.
*
* Output:
*   The linked list is updated with the appended element.
*
* Returns:
*   true if the element was successfully appended, false if the list or
*   data pointer is NULL.
*/
static inline bool linked_list_append(LinkedList *list, void *data)
{
    if (list == NULL || data == NULL)
    {
        return false;
    }

    LinkedListNode *node = arena_push(
        list->arena,
        sizeof(LinkedListNode),
        _Alignof(LinkedListNode)
    );

    *node = (LinkedListNode)
    {
        .data = data,
        .next = NULL
    };

    if (list->head == NULL)
    {
        list->head = node;
    }
    else
    {
        list->tail->next = node;
    }

    list->tail = node;
    list->size++;

    return true;
}

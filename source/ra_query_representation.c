#include <string.h>
#include <errno.h>
#include <stdlib.h>

#include "common.h"
#include "query_representation.h"

/* =========================================================================
* GLOBALS
* ========================================================================== */
Arena *arena;
RepresentationBuilder *builder;

/* =========================================================================
* HELPERS
* ========================================================================== */

// set error marker to true and log the error
#define REP_ERR(fmt, ...) \
    do \
    { \
        builder->has_error = true; \
        LOG_ERR(fmt, ##__VA_ARGS__); \
    } while (0)

static bool is_valid_identifier_token(Token *token)
{
    return token != NULL
        && token->category == IDENT
        && token->lexeme_start != NULL
        && token->lexeme_length > 0;
}

static bool build_value(Token *token, Value *value)
{
    if (
        token == NULL ||
        token->lexeme_start == NULL ||
        token->lexeme_length == 0
    )
    {
        REP_ERR("Invalid token while building tuple value");
        return false;
    }

    if (token->category == NUMBER)
    {
        // strtoll and strtod require null-terminated strings
        char *number_string = arena_push(
            arena,
            token->lexeme_length + 1,
            _Alignof(char)
        );

        memcpy(number_string, token->lexeme_start, token->lexeme_length);
        number_string[token->lexeme_length] = '\0';

        char *end;
        errno = 0;

        if (strchr(number_string, '.') != NULL)
        {
            value->type = VALUE_FLOAT;
            value->data.floating_point = strtod(number_string, &end);

            if (errno == ERANGE || end != number_string + token->lexeme_length)
            {
                REP_ERR("Invalid floating-point value '%s'", number_string);
                return false;
            }
        }
        else
        {
            value->type = VALUE_INT;
            value->data.integer = strtoll(number_string, &end, 10);

            if (errno == ERANGE || end != number_string + token->lexeme_length)
            {
                REP_ERR("Invalid integer value '%s'", number_string);
                return false;
            }
        }

        return true;
    }

    if (token->category == STRING)
    {
        if (
            token->lexeme_length < 2 ||
            token->lexeme_start[0] != '\'' ||
            token->lexeme_start[token->lexeme_length - 1] != '\''
        )
        {
            REP_ERR("Malformed string literal in tuple");
            return false;
        }

        // Allocate enough space for the string without its surrounding quotes.
        size_t string_length = token->lexeme_length - 2;

        char *string = arena_push(
            arena,
            string_length + 1,
            _Alignof(char)
        );

        size_t output_index = 0;

        // Copy the string contents, converting doubled quotes into single quotes.
        for (size_t i = 1; i < token->lexeme_length - 1; i++)
        {
            string[output_index++] = token->lexeme_start[i];

            if (
                token->lexeme_start[i] == '\'' &&
                i + 1 < token->lexeme_length - 1 &&
                token->lexeme_start[i + 1] == '\''
            )
            {
                i++;
            }
        }

        string[output_index] = '\0';

        value->type = VALUE_STR;
        value->data.string = string;

        return true;
    }

    REP_ERR("Unexpected token category while building tuple value");
    return false;
}

/* =========================================================================
* RELATION DEFINITION BUILDER
* ========================================================================== */

/*
 * Relation definition parse-tree structure:
 *
 *                  =
 *                /   \
 *               /     \
 * RELATION_DEFINITION  Tuple list
 *        /   \             |
 *       /     \            └── Tuple nodes
 * Relation  Attributes         (linked through left_child)
 *  name    (token_arr)
 *
 * Access paths:
 *   node->left_child->left_child  : Relation name
 *   node->left_child->right_child : Attribute list
 *   node->right_child             : Tuple list
 *
 * The tuple list is NULL if the relation definition contains no tuples.
 */

static char *build_relation_name(TreeNode *node)
{
    TreeNode *n = node->left_child->left_child;
    Token *token = n->token_arr[0];

    if (!is_valid_identifier_token(token))
    {
        REP_ERR(
            "Couldn't extract relation name from parse tree due to "
            "malformed token"
        );

        builder->has_error = true;
        return NULL;
    }

    const char *stored_name = token->lexeme_start;
    size_t length = token->lexeme_length;

    char *relation_name = arena_push(
        arena,
        length + 1,
        _Alignof(char)
    );

    memcpy(relation_name, stored_name, length);
    relation_name[length] = '\0';

    return relation_name;
}

static ArrayList *build_column_list(TreeNode *node)
{
    TreeNode *n = node->left_child->right_child;

    // each token is storing a column name
    size_t num_columns = n->token_count;

    ArrayList *column_list = array_list_arena_create(
        arena,
        sizeof(char*),
        _Alignof(char*),
        num_columns
    );

    if (column_list == NULL)
    {
        REP_ERR(
            "Relation definition construction failed: could not "
            "create column list"
        );
        return NULL;
    }

    // loop through all tokens in the node storing the columns
    for (size_t i = 0; i < num_columns; i++)
    {
        Token *token = n->token_arr[i];

        if (!is_valid_identifier_token(token))
        {
            REP_ERR(
                "Couldn't extract column name from parse tree due to "
                "malformed token"
            );

            builder->has_error = true;
            return NULL;
        }

        const char *stored_column_name = token->lexeme_start;

        // allocate new string in the representation builder's arena and copy
        // over the column name
        char *column_name = arena_push(
            arena,
            token->lexeme_length + 1,
            _Alignof(char)
        );

        memcpy(column_name, stored_column_name, token->lexeme_length);
        column_name[token->lexeme_length] = '\0';

        // append newly allocated column name to columns array list
        if (!array_list_append(column_list, column_name))
        {
            REP_ERR("Failed to append column name to column list");
            builder->has_error = true;
            return NULL;
        }
    }

    return column_list;
}

static ArrayList *build_tuple(TreeNode *node)
{
    if (node == NULL || node->token_arr == NULL || node->token_count < 1)
    {
        REP_ERR("Malformed tuple in relation definition");
        return NULL;
    }

    size_t attribute_count = node->token_count - 1;

    ArrayList *tuple = array_list_arena_create(
        arena,
        sizeof(Value),
        _Alignof(Value),
        attribute_count
    );

    if (tuple == NULL)
    {
        REP_ERR("Failed to create tuple");
        return NULL;
    }

    for (size_t i = 0; i < attribute_count; i++)
    {
        Value value;

        if (!build_value(node->token_arr[i + 1], &value))
        {
            return NULL;
        }

        if (!array_list_append(tuple, &value))
        {
            REP_ERR("Failed to append value to tuple");
            return NULL;
        }
    }

    return tuple;
}

static LinkedList *build_tuple_list(TreeNode *node)
{
    LinkedList *tuples = linked_list_arena_create(arena);

    while (node != NULL)
    {
        ArrayList *tuple = build_tuple(node);

        if (tuple == NULL)
        {
            return NULL;
        }

        if (!linked_list_append(tuples, tuple))
        {
            REP_ERR("Failed to append tuple to tuple list");
            return NULL;
        }

        node = node->left_child;
    }

    return tuples;
}

static RelationDefinition *build_relation_definition(TreeNode *node)
{
    if (
        node == NULL ||
        node->left_child == NULL ||
        node->left_child->left_child == NULL ||
        node->left_child->right_child == NULL
    )
    {
        REP_ERR(
            "Couldn't build relation definition representation due to "
            "missing relation definition node"
        );

        return NULL;
    }

    // restore point if construction fails
    size_t checkpoint = arena->used;

    // get the relation name and columns from the left child
    char *relation_name = build_relation_name(node);
    if (relation_name == NULL)
    {
        arena->used = checkpoint;
        return NULL;
    }

    ArrayList *column_list = build_column_list(node);
    if (column_list == NULL)
    {
        arena->used = checkpoint;
        return NULL;
    }

    LinkedList *tuple_list = build_tuple_list(node->right_child);
    if (tuple_list == NULL)
    {
        arena->used = checkpoint;
        return NULL;
    }

    RelationDefinition *relation = arena_push(
        arena,
        sizeof(RelationDefinition),
        _Alignof(RelationDefinition)
    );

    relation->relation_name =   relation_name;
    relation->column_list =     column_list;
    relation->tuple_list =      tuple_list;

    return relation;
}

/* =========================================================================
* QUERY BUILDERS
* ========================================================================== */

static Query *build_filter(TreeNode *node);
static Query *build_join(TreeNode *node);
static Query *build_cross_join(TreeNode *node);
static Query *build_set_operation(TreeNode *node);

static Query *build_table(TreeNode *node)
{
    /* TODO: Construct QUERY_TABLE */
    return NULL;
}

// TODO: test after implementing the input functions
static Query *build_project(TreeNode *node)
{
    // record end of arena before representation construction
    size_t checkpoint = arena->used;

    Query *query = arena_push(arena, sizeof(Query), _Alignof(Query));
    query->type = QUERY_PROJECT;

    // build representation for the input relation to perform the project on
    Token *token = node->right_child->token_arr[0];
    switch (token->category)
    {
        case IDENT:
        {
            query->project.input = build_table(node->right_child);
            break;
        }

        case SELECT:
        {
            query->project.input = build_filter(node->right_child);
            break;
        }

        case PROJECT:
        {
            query->project.input = build_project(node->right_child);
            break;
        }

        case UNION:
        case INTERSECT:
        case MINUS:
        {
            query->project.input = build_set_operation(node->right_child);
            break;
        }

        case TIMES:
        {
            query->project.input = build_cross_join(node->right_child);
            break;
        }

        case JOIN:
        {
            query->project.input = build_join(node->right_child);
            break;
        }

        default:
            REP_ERR(
                "Invalid input relation for project query at (%d:%d)",
                token->pos.row,
                token->pos.col
            );

            // free memory allocated for query
            arena->used = checkpoint;
            return NULL;
    }

    // each builder function above can return null if they failed
    if (query->project.input == NULL)
    {
        // free memory allocated for query
        arena->used = checkpoint;
        return NULL;
    }

    // column_list stores pointers to strings that are allocated in the arena
    ArrayList *column_list = array_list_arena_create(
        arena, sizeof(char*),
        _Alignof(char*),
        node->token_count
    );

    // populate column list with each column provided in the input
    for (int i = 0; i < node->left_child->token_count; i++)
    {
        Token *token = node->left_child->token_arr[i];

        // shouldnt really happen but just in case, report an error if the
        // token in the attributes array is not an identifier
        if (token->category != IDENT)
        {
            REP_ERR(
                "Invalid column provided for project query attributes at (%d:%d). Must provide a valid identifier.",
                token->pos.row,
                token->pos.col
            );

            array_list_free(column_list);

            // TODO: should probably have arena handle this on its own
            // free memory allocated for query
            arena->used = checkpoint;

            return NULL;
        }

        // allocate the column_name string in the arena, and then store a
        // pointer to it in the arraylist
        char *column_name = arena_push(
            arena,
            token->lexeme_length+1,
            _Alignof(char)
        );

        memcpy(
            column_name,
            token->lexeme_start,
            token->lexeme_length
        );

        column_name[token->lexeme_length] = '\0';

        if (!array_list_append(column_list, &column_name))
        {
            REP_ERR("Failed to append string '%s' to arraylist!", column_name);
            arena->used = checkpoint;
            return NULL;
        }
    }

    query->project.column_list = column_list;
    return query;
}

static Query *build_filter(TreeNode *node)
{
    /* TODO: Construct QUERY_FILTER */
    return NULL;
}

static Query *build_join(TreeNode *node)
{
    /* TODO: Construct QUERY_JOIN */
    return NULL;
}

static Query *build_cross_join(TreeNode *node)
{
    /* TODO: Construct QUERY_CROSS_JOIN */
    return NULL;
}

static Query *build_set_operation(TreeNode *node)
{
    /* TODO: Construct QUERY_UNION, QUERY_INTERSECT, or QUERY_EXCEPT */
    return NULL;
}

// Individual query construction
static Query *build_query(TreeNode *node)
{
    /*
    * Identify the base operation of this query
    * and dispatch to its corresponding builder.
    */
    Token *token = node->token_arr[0];
    switch (token->category)
    {
        case PROJECT:
        {
            return build_project(node);
        }

        case SELECT:
        {
            return build_filter(node);
        }

        case JOIN:
        {
            return build_join(node);
        }

        case TIMES:
        {
            return build_cross_join(node);
        }

        case UNION:
        case INTERSECT:
        case MINUS:
        {
            return build_set_operation(node);
        }

        default:
        {
            LOG_ERR(
                "Could not determine base operation of token at (%d:%d)",
                token->pos.row,
                token->pos.col
            );

            builder->has_error = true;

            return NULL;
        }
    }
}

/* =========================================================================
* MAIN ENTRY POINT
* ========================================================================== */

void build
(
    RepresentationBuilder *b,
    Arena *a,
    ArrayList *representation_list,
    Tree *parse_tree
)
{
    // initialize builder, arena, and arraylist
    builder = b;
    arena = a;

    builder->has_error = false;

    /*
    * Iterate through each individual query tree.
    * The traversal depends on how the top-level query list
    * is represented in our parser.
    */

    StatementNode *current_statement = parse_tree->head;
    while (current_statement != NULL)
    {
        // TODO: should be a call to a build_statement function that calls
        // build_query or build_relation_definition depending on the root node
        //  of the statement
        Query *representation = build_query(current_statement->root);

        if (representation == NULL)
        {
            // TODO: should probably have some error reported rather than a
            // silent failure like this
            return;
        }

        array_list_append(representation_list, representation);

        current_statement = current_statement->next;
    }
}

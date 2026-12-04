#ifndef PARSER_H
#define PARSER_H

#include <stdbool.h>
#include <stddef.h>

/**
 * @brief Represents a single command in a pipeline, including arguments
 *        and optional I/O redirections.
 */
typedef struct {
    char **argv;        /* NULL-terminated argument vector */
    int argc;           /* Number of arguments (excluding NULL) */
    char *input_file;   /* Path for '<' redirection, or NULL */
    char *output_file;  /* Path for '>' or '>>' redirection, or NULL */
    bool append;        /* True for '>>', false for '>' */
} Command;

/**
 * @brief Represents a parsed command line consisting of one or more
 *        piped commands.
 */
typedef struct {
    Command *commands;   /* Array of commands connected by '|' */
    size_t num_commands; /* Number of commands in the pipeline */
    bool background;     /* True if trailing '&' was specified */
} Pipeline;

/**
 * @brief Parse a raw input line into a Pipeline structure.
 *
 * @param line Null-terminated input string from the user.
 * @return Heap-allocated Pipeline*, or NULL on empty input / syntax error.
 *         Caller must free with free_pipeline().
 */
Pipeline *parse_line(const char *line);

/**
 * @brief Free all memory associated with a Pipeline.
 *
 * @param pipeline Pointer returned by parse_line() (safe to pass NULL).
 */
void free_pipeline(Pipeline *pipeline);

#endif /* PARSER_H */

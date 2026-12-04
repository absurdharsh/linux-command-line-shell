#ifndef EXECUTOR_H
#define EXECUTOR_H

#include "parser.h"

/**
 * @brief Execute a parsed Pipeline (built-ins, external commands, pipes,
 *        redirections, and background jobs).
 *
 * @param pipeline Parsed pipeline to execute.
 * @return Exit status of the last command, or SHELL_EXIT_REQUESTED (-1)
 *         if the shell should terminate (e.g., via `exit`).
 */
int execute_pipeline(const Pipeline *pipeline);

/**
 * @brief Check whether a command name corresponds to a shell built-in.
 *
 * @param cmd Command name (e.g., "cd", "pwd", "exit", "help").
 * @return 1 if built-in, 0 otherwise.
 */
int is_builtin(const char *cmd);

/**
 * @brief Execute a built-in command in the current shell process.
 *
 * @param cmd Command structure to execute.
 * @return Exit status, or SHELL_EXIT_REQUESTED (-1) for `exit`.
 */
int execute_builtin(const Command *cmd);

#endif /* EXECUTOR_H */

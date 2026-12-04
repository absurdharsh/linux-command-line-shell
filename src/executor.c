#include "executor.h"
#include "shell.h"

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

int is_builtin(const char *cmd) {
    if (!cmd) {
        return 0;
    }
    return strcmp(cmd, "cd") == 0 ||
           strcmp(cmd, "pwd") == 0 ||
           strcmp(cmd, "exit") == 0 ||
           strcmp(cmd, "help") == 0;
}

int execute_builtin(const Command *cmd) {
    if (!cmd || cmd->argc == 0) {
        return SHELL_ERR;
    }

    const char *name = cmd->argv[0];

    if (strcmp(name, "exit") == 0) {
        return SHELL_EXIT_REQUESTED;
    }

    if (strcmp(name, "cd") == 0) {
        const char *target = (cmd->argc > 1) ? cmd->argv[1] : getenv("HOME");
        if (!target) {
            fprintf(stderr, "cd: HOME not set\n");
            return SHELL_ERR;
        }
        if (chdir(target) != 0) {
            perror("cd");
            return SHELL_ERR;
        }
        return SHELL_OK;
    }

    if (strcmp(name, "pwd") == 0) {
        char cwd[MAX_PATH_LEN];
        if (!getcwd(cwd, sizeof(cwd))) {
            perror("pwd");
            return SHELL_ERR;
        }
        printf("%s\n", cwd);
        return SHELL_OK;
    }

    if (strcmp(name, "help") == 0) {
        printf("%s built-in commands:\n", SHELL_NAME);
        printf("  cd [dir]   Change working directory\n");
        printf("  pwd        Print working directory\n");
        printf("  help       Show this help message\n");
        printf("  exit       Exit the shell\n");
        return SHELL_OK;
    }

    return SHELL_ERR;
}

static int apply_redirections(const Command *cmd) {
    if (cmd->input_file) {
        int fd = open(cmd->input_file, O_RDONLY);
        if (fd < 0) {
            perror(cmd->input_file);
            return -1;
        }
        if (dup2(fd, STDIN_FILENO) < 0) {
            perror("dup2");
            close(fd);
            return -1;
        }
        close(fd);
    }

    if (cmd->output_file) {
        int flags = O_WRONLY | O_CREAT | (cmd->append ? O_APPEND : O_TRUNC);
        int fd = open(cmd->output_file, flags, 0644);
        if (fd < 0) {
            perror(cmd->output_file);
            return -1;
        }
        if (dup2(fd, STDOUT_FILENO) < 0) {
            perror("dup2");
            close(fd);
            return -1;
        }
        close(fd);
    }

    return 0;
}

static int run_single_builtin(const Command *cmd) {
    int saved_in = dup(STDIN_FILENO);
    int saved_out = dup(STDOUT_FILENO);
    if (saved_in < 0 || saved_out < 0) {
        perror("dup");
        if (saved_in >= 0) close(saved_in);
        if (saved_out >= 0) close(saved_out);
        return SHELL_ERR;
    }

    int status = SHELL_ERR;
    if (apply_redirections(cmd) == 0) {
        status = execute_builtin(cmd);
    }

    dup2(saved_in, STDIN_FILENO);
    dup2(saved_out, STDOUT_FILENO);
    close(saved_in);
    close(saved_out);
    return status;
}

int execute_pipeline(const Pipeline *pipeline) {
    if (!pipeline || pipeline->num_commands == 0) {
        return SHELL_OK;
    }

    size_t n = pipeline->num_commands;

    if (n == 1 && !pipeline->background &&
        is_builtin(pipeline->commands[0].argv[0])) {
        return run_single_builtin(&pipeline->commands[0]);
    }

    int (*pipes)[2] = NULL;
    if (n > 1) {
        pipes = malloc((n - 1) * sizeof(*pipes));
        if (!pipes) {
            perror("malloc");
            return SHELL_ERR;
        }
        for (size_t i = 0; i < n - 1; i++) {
            if (pipe(pipes[i]) < 0) {
                perror("pipe");
                for (size_t j = 0; j < i; j++) {
                    close(pipes[j][0]);
                    close(pipes[j][1]);
                }
                free(pipes);
                return SHELL_ERR;
            }
        }
    }

    pid_t *pids = malloc(n * sizeof(pid_t));
    if (!pids) {
        perror("malloc");
        for (size_t i = 0; i + 1 < n; i++) {
            close(pipes[i][0]);
            close(pipes[i][1]);
        }
        free(pipes);
        return SHELL_ERR;
    }

    for (size_t i = 0; i < n; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            pids[i] = -1;
            continue;
        }

        if (pid == 0) {
            struct sigaction sa = {.sa_handler = SIG_DFL};
            sigemptyset(&sa.sa_mask);
            sigaction(SIGINT, &sa, NULL);

            if (i > 0) {
                dup2(pipes[i - 1][0], STDIN_FILENO);
            }
            if (i + 1 < n) {
                dup2(pipes[i][1], STDOUT_FILENO);
            }
            for (size_t j = 0; j + 1 < n; j++) {
                close(pipes[j][0]);
                close(pipes[j][1]);
            }

            if (apply_redirections(&pipeline->commands[i]) < 0) {
                _exit(SHELL_ERR);
            }

            if (is_builtin(pipeline->commands[i].argv[0])) {
                int rc = execute_builtin(&pipeline->commands[i]);
                _exit(rc == SHELL_EXIT_REQUESTED ? SHELL_OK : rc);
            }

            execvp(pipeline->commands[i].argv[0], pipeline->commands[i].argv);
            perror(pipeline->commands[i].argv[0]);
            _exit(127);
        }

        pids[i] = pid;
    }

    for (size_t i = 0; i + 1 < n; i++) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }
    free(pipes);

    int last_status = SHELL_OK;
    if (pipeline->background) {
        printf("[bg] pid %d\n", pids[n - 1]);
    } else {
        for (size_t i = 0; i < n; i++) {
            if (pids[i] <= 0) {
                continue;
            }
            int wstatus = 0;
            if (waitpid(pids[i], &wstatus, 0) > 0 && i == n - 1) {
                if (WIFEXITED(wstatus)) {
                    last_status = WEXITSTATUS(wstatus);
                } else if (WIFSIGNALED(wstatus)) {
                    last_status = 128 + WTERMSIG(wstatus);
                }
            }
        }
    }

    free(pids);
    return last_status;
}

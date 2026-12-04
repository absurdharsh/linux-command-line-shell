#include "parser.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    TOK_WORD,
    TOK_PIPE,
    TOK_REDIR_IN,
    TOK_REDIR_OUT,
    TOK_REDIR_APPEND,
    TOK_BG
} TokenType;

typedef struct {
    TokenType type;
    char *value;
} Token;

static void free_tokens(Token *tokens, size_t count) {
    if (!tokens) {
        return;
    }
    for (size_t i = 0; i < count; i++) {
        free(tokens[i].value);
    }
    free(tokens);
}

static bool push_token(Token **tokens, size_t *count, size_t *cap,
                       TokenType type, const char *val) {
    if (*count == *cap) {
        size_t new_cap = (*cap == 0) ? 16 : (*cap * 2);
        Token *tmp = realloc(*tokens, new_cap * sizeof(Token));
        if (!tmp) {
            return false;
        }
        *tokens = tmp;
        *cap = new_cap;
    }
    (*tokens)[*count].type = type;
    (*tokens)[*count].value = val ? strdup(val) : NULL;
    if (val && !(*tokens)[*count].value) {
        return false;
    }
    (*count)++;
    return true;
}

static int tokenize(const char *line, Token **out_tokens, size_t *out_count) {
    Token *tokens = NULL;
    size_t count = 0;
    size_t cap = 0;
    const char *p = line;

    while (*p != '\0') {
        while (*p != '\0' && isspace((unsigned char)*p)) {
            p++;
        }
        if (*p == '\0') {
            break;
        }

        if (*p == '|') {
            if (!push_token(&tokens, &count, &cap, TOK_PIPE, NULL)) goto err;
            p++;
        } else if (*p == '&') {
            if (!push_token(&tokens, &count, &cap, TOK_BG, NULL)) goto err;
            p++;
        } else if (*p == '<') {
            if (!push_token(&tokens, &count, &cap, TOK_REDIR_IN, NULL)) goto err;
            p++;
        } else if (*p == '>') {
            if (*(p + 1) == '>') {
                if (!push_token(&tokens, &count, &cap, TOK_REDIR_APPEND, NULL)) goto err;
                p += 2;
            } else {
                if (!push_token(&tokens, &count, &cap, TOK_REDIR_OUT, NULL)) goto err;
                p++;
            }
        } else {
            size_t buf_cap = 64;
            size_t buf_len = 0;
            char *buf = malloc(buf_cap);
            if (!buf) goto err;

            while (*p != '\0' && !isspace((unsigned char)*p) &&
                   *p != '|' && *p != '&' && *p != '<' && *p != '>') {
                if (*p == '\'' || *p == '"') {
                    char quote = *p++;
                    while (*p != '\0' && *p != quote) {
                        if (quote == '"' && *p == '\\' && *(p + 1) != '\0') {
                            p++;
                        }
                        if (buf_len + 2 >= buf_cap) {
                            buf_cap *= 2;
                            char *tmp = realloc(buf, buf_cap);
                            if (!tmp) { free(buf); goto err; }
                            buf = tmp;
                        }
                        buf[buf_len++] = *p++;
                    }
                    if (*p != quote) {
                        fprintf(stderr, "syntax error: unclosed quote\n");
                        free(buf);
                        goto err;
                    }
                    p++;
                } else {
                    if (*p == '\\' && *(p + 1) != '\0') {
                        p++;
                    }
                    if (buf_len + 2 >= buf_cap) {
                        buf_cap *= 2;
                        char *tmp = realloc(buf, buf_cap);
                        if (!tmp) { free(buf); goto err; }
                        buf = tmp;
                    }
                    buf[buf_len++] = *p++;
                }
            }
            buf[buf_len] = '\0';
            bool ok = push_token(&tokens, &count, &cap, TOK_WORD, buf);
            free(buf);
            if (!ok) goto err;
        }
    }

    *out_tokens = tokens;
    *out_count = count;
    return 0;

err:
    free_tokens(tokens, count);
    return -1;
}

static bool add_arg(Command *cmd, const char *arg) {
    char **tmp = realloc(cmd->argv, (size_t)(cmd->argc + 2) * sizeof(char *));
    if (!tmp) {
        return false;
    }
    cmd->argv = tmp;
    cmd->argv[cmd->argc] = strdup(arg);
    if (!cmd->argv[cmd->argc]) {
        return false;
    }
    cmd->argc++;
    cmd->argv[cmd->argc] = NULL;
    return true;
}

Pipeline *parse_line(const char *line) {
    if (!line) {
        return NULL;
    }

    Token *tokens = NULL;
    size_t tok_count = 0;
    if (tokenize(line, &tokens, &tok_count) < 0 || tok_count == 0) {
        free_tokens(tokens, tok_count);
        return NULL;
    }

    Pipeline *pl = calloc(1, sizeof(Pipeline));
    if (!pl) {
        free_tokens(tokens, tok_count);
        return NULL;
    }

    if (tokens[tok_count - 1].type == TOK_BG) {
        pl->background = true;
        tok_count--;
        if (tok_count == 0) {
            fprintf(stderr, "syntax error: unexpected '&'\n");
            goto err;
        }
    }

    size_t num_cmds = 1;
    for (size_t i = 0; i < tok_count; i++) {
        if (tokens[i].type == TOK_BG) {
            fprintf(stderr, "syntax error: '&' must be at end of line\n");
            goto err;
        }
        if (tokens[i].type == TOK_PIPE) {
            num_cmds++;
        }
    }

    pl->commands = calloc(num_cmds, sizeof(Command));
    if (!pl->commands) {
        goto err;
    }
    pl->num_commands = num_cmds;

    size_t cmd_idx = 0;
    for (size_t i = 0; i < tok_count; i++) {
        Command *cmd = &pl->commands[cmd_idx];

        if (tokens[i].type == TOK_PIPE) {
            if (cmd->argc == 0 || i + 1 >= tok_count) {
                fprintf(stderr, "syntax error: invalid pipe\n");
                goto err;
            }
            cmd_idx++;
        } else if (tokens[i].type == TOK_REDIR_IN) {
            if (i + 1 >= tok_count || tokens[i + 1].type != TOK_WORD) {
                fprintf(stderr, "syntax error: expected input file\n");
                goto err;
            }
            free(cmd->input_file);
            cmd->input_file = strdup(tokens[++i].value);
            if (!cmd->input_file) goto err;
        } else if (tokens[i].type == TOK_REDIR_OUT ||
                   tokens[i].type == TOK_REDIR_APPEND) {
            bool is_append = (tokens[i].type == TOK_REDIR_APPEND);
            if (i + 1 >= tok_count || tokens[i + 1].type != TOK_WORD) {
                fprintf(stderr, "syntax error: expected output file\n");
                goto err;
            }
            free(cmd->output_file);
            cmd->output_file = strdup(tokens[++i].value);
            if (!cmd->output_file) goto err;
            cmd->append = is_append;
        } else if (tokens[i].type == TOK_WORD) {
            if (!add_arg(cmd, tokens[i].value)) goto err;
        }
    }

    if (pl->commands[cmd_idx].argc == 0) {
        fprintf(stderr, "syntax error: empty command\n");
        goto err;
    }

    free_tokens(tokens, tok_count + (pl->background ? 1 : 0));
    return pl;

err:
    free_tokens(tokens, tok_count + (pl->background ? 1 : 0));
    free_pipeline(pl);
    return NULL;
}

void free_pipeline(Pipeline *pipeline) {
    if (!pipeline) {
        return;
    }
    for (size_t i = 0; i < pipeline->num_commands; i++) {
        Command *cmd = &pipeline->commands[i];
        for (int j = 0; j < cmd->argc; j++) {
            free(cmd->argv[j]);
        }
        free(cmd->argv);
        free(cmd->input_file);
        free(cmd->output_file);
    }
    free(pipeline->commands);
    free(pipeline);
}

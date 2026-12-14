#pragma once

#include <stdbool.h>

typedef enum Redirection {
    REDIRECTION_OUT = 1,
    REDIRECTION_APPEND,
    REDIRECTION_IN,
    REDIRECTION_ERROR_OUT,
    REDIRECTION_ERROR_APPEND,
    REDIRECTION_BOTH_OUT,
    REDIRECTION_BOTH_APPEND,
} redirection_t;

typedef struct Command {
    char **tokens;
    char *filename;
    redirection_t redirection;
} command_t;

typedef struct TokenState {
    char *token;
    command_t *command;
    command_t **commands;
    int word_position;
    int token_position;
    int command_position;
    int token_bufsize;
    int tokens_bufsize;
    int command_bufsize;
    bool is_double_quoted;
    bool is_single_quoted;
    bool redirection_parse;
} token_state_t;

typedef struct ReplState repl_state_t;

command_t **krill_split_line(repl_state_t *repl_state, const char *line);
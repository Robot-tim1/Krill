#pragma once

#include <stdbool.h>

typedef struct TokenState {
    char *token;
    char **tokens;
    char ***commands;
    int word_position;
    int token_position;
    int command_position;
    int token_bufsize;
    int tokens_bufsize;
    int command_bufsize;
    bool is_double_quoted;
    bool is_single_quoted;
} token_state_t;

typedef struct ReplState repl_state_t;

char ***krill_split_line(repl_state_t *repl_state, const char *line);
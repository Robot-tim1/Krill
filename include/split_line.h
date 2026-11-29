#pragma once

typedef struct TokenState {
    char *token;
    char **tokens;
    char ***commands;
    int word_position;
    int token_position;
    int command_position;
    int is_double_quoted;
    int is_single_quoted;
    int token_bufsize;
    int tokens_bufsize;
    int command_bufsize;
} token_state_t;

typedef struct ReplState repl_state_t;

char ***krill_split_line(repl_state_t *repl_state, const char *line);
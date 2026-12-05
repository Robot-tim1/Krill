#pragma once

#include <stdbool.h>

typedef struct Queue queue_t;

typedef struct ReplState {
    queue_t *history;
    char *current_line;
    char *saved_line;
    char *yanked_line;
    char *prompt;
    int line_position;
    int line_length;
    int line_bufsize;
    int yanked_bufsize;
    int history_position;
    bool secondary;
    bool add_newline;
    bool add_space;
    bool resize_saved_line;
    bool scrolled;
} repl_state_t;

#define RL_BUFSIZE 4096

char *krill_read_line(repl_state_t *state);
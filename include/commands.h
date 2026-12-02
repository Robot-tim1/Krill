#pragma once

#include <stdbool.h>

typedef struct CommandState {
    pid_t *child_pids;
    int *fd;
    int pids_length;
    int in_fd;
    bool is_last_command;
    bool is_builtin;
    bool first_interrupt;
} command_state_t;

int krill_execute(char ***commands);
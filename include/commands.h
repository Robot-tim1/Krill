#pragma once

#include <stdbool.h>
#include "split_line.h"

typedef struct CommandState {
    pid_t *child_pids;
    int *fd;
    pid_t pgid;
    int pids_length;
    int in_fd;
    bool is_last_command;
    bool is_builtin;
    bool first_interrupt;
} command_state_t;

int krill_execute(command_t **commands);
void set_foreground_group(pid_t pid);
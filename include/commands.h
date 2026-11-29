#pragma once

#include <stdbool.h>

typedef struct CommandState {
    pid_t *child_pids;
    int *fd;
    int pids_length;
    int in_fd;
    bool is_last_command;
    bool is_builtin;
} command_state_t;

int krill_launch(char **args, command_state_t *state);
int krill_execute(char ***commands);
int krill_cd(char **args);
int krill_help(char **args);
int krill_exit(char **args);
void await_children(command_state_t *state);
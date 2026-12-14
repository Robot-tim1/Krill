#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/types.h>
#include <errno.h>
#include <fcntl.h>

#include "commands.h"

static int krill_launch(command_state_t *state, command_t *command);
static int krill_cd(char **args);
static int krill_help(char **args);
static int krill_exit(char **args);
static void await_children(command_state_t *state);

static const char *const builtin_str[] = {
  "cd",
  "help",
  "exit"
};

static int (*const builtin_func[]) (char **) = {
  krill_cd,
  krill_help,
  krill_exit
};

int krill_num_builtins() {
  return sizeof(builtin_str) / sizeof(char *);
}

int krill_execute(command_t **commands) {
    if (!commands[0]->tokens[0]) {
        if (commands[0]->redirection) {
            if (commands[0]->redirection != REDIRECTION_IN) {
                int flag = O_TRUNC;
                if (commands[0]->redirection == REDIRECTION_APPEND || commands[0]->redirection == REDIRECTION_ERROR_APPEND || commands[0]->redirection == REDIRECTION_BOTH_APPEND) {
                    flag = O_APPEND;
                }
                
                int fd = open(commands[0]->filename, O_WRONLY | O_CREAT | flag, 0644);
                if (fd == -1) {
                    fprintf(stderr, "Krill: %s: %s\n", commands[0]->filename, strerror(errno));
                    return 1;
                }
                close(fd);
            } else {
                int fd = open(commands[0]->filename, O_RDONLY);
                if (fd == -1) {
                    fprintf(stderr, "Krill: %s: %s\n", commands[0]->filename, strerror(errno));
                    return 1;
                }
                close(fd);
            }
        }
        return 1;
    }

    int i;
    if (!commands[1]) {
        char **args = commands[0]->tokens;
        if (strcmp(args[0], "cd") == 0) {
            return krill_cd(args);
        }
        if (strcmp(args[0], "exit") == 0) {
            return krill_exit(args);
        }
    }

    int num_cmds = 0;
    for (i = 0; commands[i] != NULL; i++) {
        num_cmds++;
    }
    pid_t *child_pids = malloc(num_cmds * sizeof(pid_t));

    if (!child_pids) {
        fprintf(stderr, "Krill: allocation error\n");
        return 1;
    }

    int fd[2];
    command_state_t state = {
        .child_pids = child_pids,
        .fd = fd,
        .pgid = 0,
        .pids_length = 0,
        .in_fd = STDIN_FILENO,
        .is_last_command = false,
        .is_builtin = false,
        .first_interrupt = true
    };

    for (i = 0; commands[i] != NULL; i++) {
        state.is_builtin = false;

        if (pipe(state.fd) == -1) {
            perror("Krill: pipe");
            if (state.in_fd != STDIN_FILENO) {
                close(state.in_fd);
            }
            
            await_children(&state);
            free(state.child_pids);
            return 1;
        }

        for (int j = 0; j < krill_num_builtins(); j++) {
            if (!commands[i]->tokens[0]) {
                break;
            }
            if (strcmp(commands[i]->tokens[0], builtin_str[j]) == 0) {
                state.is_builtin = true;
                break;
            }
        }

        state.is_last_command = commands[i+1] == NULL;
        if (!krill_launch(&state, commands[i])) {
            if (state.in_fd != STDIN_FILENO) {
                close(state.in_fd);
            }
            
            await_children(&state);
            free(state.child_pids);
            return 1;
        }
    }

    close(state.in_fd);

    await_children(&state);
    set_foreground_group(getpgrp());

    free(state.child_pids);
    return 1;
}

static void await_children(command_state_t *state) {
    pid_t wpid;
    int status;
    for (int i = 0; i < state->pids_length; i++) {
        do {
            wpid = waitpid(state->child_pids[i], &status, 0);
        } while (wpid == -1 && errno == EINTR);
        if (wpid == -1) {
            perror("Krill: waitpid");
        } else if (state->first_interrupt && WIFSIGNALED(status) && WTERMSIG(status) == SIGINT) {
            state->first_interrupt = false;
            write(STDOUT_FILENO, "\n", 1);
        }
    }
}

void set_foreground_group(pid_t pid) {
    int tty_fd = open("/dev/tty", O_RDWR);
    if (tty_fd >= 0) {
        if (isatty(tty_fd)) {
            tcsetpgrp(tty_fd, pid);
        }
        close(tty_fd);
    }
}

static int krill_launch(command_state_t *state, command_t *command) {
    pid_t pid = fork();
    if (pid == 0) {
        if (state->in_fd != STDIN_FILENO) {
            dup2(state->in_fd, STDIN_FILENO);
            close(state->in_fd);
        }

        if (!state->is_last_command) {
            dup2(state->fd[1], STDOUT_FILENO);
        }

        close(state->fd[0]);
        close(state->fd[1]);

        if (setpgid(0, state->pgid) == -1) {
            perror("Krill: setpgid");
            _exit(EXIT_FAILURE);
        }

        struct sigaction sa;
        sa.sa_handler = SIG_DFL;
        if (sigemptyset(&sa.sa_mask) == -1) {
            perror("Krill: sigemptyset");
            _exit(EXIT_FAILURE);
        }
        sa.sa_flags = 0;

        if (sigaction(SIGINT, &sa, NULL) == -1) {
            perror("Krill: sigaction");
            _exit(EXIT_FAILURE);
        }

        if (sigaction(SIGTTOU, &sa, NULL) == -1) {
            perror("Krill: sigaction");
            _exit(EXIT_FAILURE);
        }

        int fd = -2;
        int redirection_fd = -1;
        int redirection_fd2 = -1;
        switch (command->redirection) {
            case REDIRECTION_OUT:
                fd = open(command->filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                redirection_fd = STDOUT_FILENO;
                break;
            case REDIRECTION_APPEND:
                fd = open(command->filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
                redirection_fd = STDOUT_FILENO;
                break;
            case REDIRECTION_ERROR_OUT:
                fd = open(command->filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                redirection_fd = STDERR_FILENO;
                break;
            case REDIRECTION_ERROR_APPEND:
                fd = open(command->filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
                redirection_fd = STDERR_FILENO;
                break;
            case REDIRECTION_BOTH_OUT:
                fd = open(command->filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                redirection_fd = STDOUT_FILENO;
                redirection_fd2 = STDERR_FILENO;
                break;
            case REDIRECTION_BOTH_APPEND:
                fd = open(command->filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
                redirection_fd = STDOUT_FILENO;
                redirection_fd2 = STDERR_FILENO;
                break;
            case REDIRECTION_IN:
                fd = open(command->filename, O_RDONLY);
                redirection_fd = STDIN_FILENO;
                break;
        }
        if (fd == -1) {
            fprintf(stderr, "Krill: %s: %s\n", command->filename, strerror(errno));
            _exit(EXIT_FAILURE);
        }

        if (fd >= 0) {
            dup2(fd, redirection_fd);
            if (redirection_fd2 != -1) {
                dup2(fd, redirection_fd2);
            }
            close(fd);
        }
        
        if (!command->tokens[0]) {
            _exit(EXIT_SUCCESS);
        }

        if (state->is_builtin) {
            for (int i = 0; i < krill_num_builtins(); i++) {
                if (strcmp(command->tokens[0], builtin_str[i]) == 0) {
                    builtin_func[i](command->tokens);
                    break;
                }
            }
        } else {
            if (execvp(command->tokens[0], command->tokens) == -1) {
                fprintf(stderr, "%s: command not found\n", command->tokens[0]);
            }
        }
        _exit(EXIT_FAILURE);
    } else if (pid < 0) {
        perror("Krill: fork");
        close(state->fd[0]);
        close(state->fd[1]);
        return 0;
    }

    if (state->in_fd != STDIN_FILENO) {
        close(state->in_fd);
    }

    state->in_fd = state->fd[0];
    close(state->fd[1]);

    if (state->pgid == 0) {
        state->pgid = pid;
        if (setpgid(pid, state->pgid) == -1 && errno != EACCES) {
            perror("Krill: setpgid");
        }
        set_foreground_group(state->pgid);
    } else {
        if (setpgid(pid, state->pgid) == -1 && errno != EACCES) {
            perror("Krill: setpgid");
        }
    }

    state->child_pids[state->pids_length] = pid;
    state->pids_length++;
    
    return 1;
}

static int krill_cd(char **args) {
    if (args[1] == NULL) {
        fprintf(stderr, "Krill: expected argument to \"cd\"\n");
        return 1;
    }

    if (args[2] != NULL) {
        fprintf(stderr, "Krill: cd: too many arguments\n");
        return 1;
    }

    if (chdir(args[1]) != 0) {
        fprintf(stderr, "Krill: cd: %s: %s\n", args[1], strerror(errno));
    }

    return 1;
}

static int krill_help(char **args) {
    (void)args;
    int i;
    printf("Krill started as Stephen Brennan's LSH\n");
    printf("Type program names and arguments, and hit enter.\n");
    printf("The following are built in:\n");

    for (i = 0; i < krill_num_builtins(); i++) {
        printf("  %s\n", builtin_str[i]);
    }

    printf("Use the man command for information on other programs.\n");
    return 1;
}

static int krill_exit(char **args) {
    (void)args;
    return 0;
}
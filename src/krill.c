#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pwd.h>
#include <sys/types.h>
#include <signal.h>
#include <fcntl.h>

#include "krill.h"
#include "split_line.h"
#include "commands.h"
#include "read_line.h"
#include "history_queue.h"

#define _GNU_SOURCE

#define MAX_PATH 4096

#define HRED    "\e[0;91m"
#define RED     "\e[0;31m"
#define RESET   "\e[0m"

void krill_loop(void) {
    char *line;
    char ***commands;
    int status = 1;
    char hostname[256];
    char *home = getenv("HOME");

    struct sigaction sa;
    sa.sa_handler = SIG_IGN;
    if (sigemptyset(&sa.sa_mask) == -1) {
        perror("Krill: sigemptyset");
        return;
    }
    sa.sa_flags = 0;

    if (sigaction(SIGINT, &sa, NULL) == -1) {
        perror("Krill: sigaction");
        return;
    }

    if (sigaction(SIGTTOU, &sa, NULL) == -1) {
        perror("Krill: sigaction");
        return;
    }

    pid_t shell_pgid = getpid();
    if (setpgid(shell_pgid, shell_pgid) == -1) {
        perror("Krill: setpgid");
        return;
    }
    set_foreground_group(shell_pgid);


    if (gethostname(hostname, sizeof(hostname)) != 0) {
        perror("Krill");
        return;
    }

    struct passwd *pw = getpwuid(geteuid());

    if (!pw) {
        perror("Krill");
        return;
    }

    queue_t *history = create_queue(1024);

    if (!history) {
        perror("Krill");
        return;
    }

    char *yanked = calloc(RL_BUFSIZE, sizeof(char));

    repl_state_t repl_state = {
        .history = history,
        .current_line = NULL,
        .saved_line = NULL,
        .yanked_line = yanked,
        .yanked_bufsize = RL_BUFSIZE,
        .prompt = NULL,
        .line_position = -1,
        .history_position = -1,
        .line_length = 0,
        .secondary = false,
        .add_newline = false,
        .add_space = false,
        .scrolled = false
    };

    do {  
        char cwd[MAX_PATH];
        if (getcwd(cwd, sizeof(cwd)) == NULL) {
            perror("Krill");
            return;
        }
        
        char *cwd_to_print = cwd;
        if (strncmp(home, cwd, strlen(home)) == 0) {
            char new_cwd[MAX_PATH];
            memset(new_cwd, 0, sizeof(new_cwd));
            
            new_cwd[0] = '~';
            strcat(new_cwd, cwd + strlen(home));
            
            cwd_to_print = new_cwd;
        }
        if (asprintf(&repl_state.prompt, "%s%s@%s%s:%s%s%s$ ", RED, pw->pw_name, hostname, RESET, HRED, cwd_to_print, RESET) == -1) {
            perror("Krill: asprintf");
            return;
        }
        
        line = krill_read_line(&repl_state);
        if (!line) {
            free(repl_state.prompt);
            repl_state.prompt = NULL;
            continue;
        }
        commands = krill_split_line(&repl_state, line);
        if (!commands) {
            free(line);
            free(repl_state.prompt);
            repl_state.prompt = NULL;
            continue;
        }
        status = krill_execute(commands);

        free(line);
        for (int i = 0; commands[i] != NULL; i++) {
            for (int j = 0; commands[i][j] != NULL; j++) {
                free(commands[i][j]);
            }
            free(commands[i]);
        }
        free(commands);
        free(repl_state.prompt);
        repl_state.prompt = NULL;
    } while (status);
    free(yanked);
    free_queue(history);
}
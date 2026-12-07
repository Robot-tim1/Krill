#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/ioctl.h>
#include <poll.h>

#include "read_line.h"
#include "terminal_mode.h"
#include "history_queue.h"

#define CLEAR_LINES "\r\x1b[J"
#define MOVE_UP "\x1b[1A"
#define MOVE_FAR_RIGHT "\x1b[999C"

static void handle_key_input(repl_state_t *state, char c);
static void handle_backspace(repl_state_t *state);
static char *handle_enter(repl_state_t *state);

static int handle_up_arrow(repl_state_t *state);
static void handle_down_arrow(repl_state_t *state);
static void move_cursor_left(repl_state_t *state);
static void move_cursor_right(repl_state_t *state);

static void handle_ctrl_c(repl_state_t *state);
static void handle_ctrl_d(repl_state_t *state);
static void handle_ctrl_y(repl_state_t *state);
static void handle_ctrl_k(repl_state_t *state);
static void handle_ctrl_u(repl_state_t *state);
static void handle_ctrl_a(repl_state_t *state);
static void handle_ctrl_e(repl_state_t *state);

static void handle_alt_b(repl_state_t *state);
static void handle_alt_f(repl_state_t *state);

static int read_byte_with_timeout(int fd, char *buf, int timeout_ms);

static void redraw_line(repl_state_t *state);
static void clear_lines(repl_state_t *state);
static void reposition_cursor(repl_state_t *state);
static int resize_line_buffer(repl_state_t *state);
static int resize_saved_buffer(repl_state_t *state);
static int resize_yanked_buffer(repl_state_t *state);
static void downsize_yanked_buffer(repl_state_t *state);

char *krill_read_line(repl_state_t *state) {
    state->line_bufsize = RL_BUFSIZE;
    
    char *line = calloc(state->line_bufsize, sizeof(char));

    if (!line) {
        fprintf(stderr, "Krill: allocation error\n");
        return NULL;
    }

    char *saved_line = malloc(state->line_bufsize);

    if (!saved_line) {
        fprintf(stderr, "Krill: allocation error\n");
        free(line);
        return NULL;
    }
    
    state->current_line = line;
    state->line_position = -1;
    state->history_position = -1;
    state->saved_line = saved_line;
    state->line_length = 0;

    enable_raw_mode();
    char c;
    char seq[3];
    int status = 1;

    fputs(state->prompt, stdout);
    fflush(stdout);
    while (status) {
        while (read(STDIN_FILENO, &c, 1) != 1);

        switch (c)
        {
        case '\033':

            if (read_byte_with_timeout(STDIN_FILENO, &seq[0], 50) != 1) continue;
            if (read_byte_with_timeout(STDIN_FILENO, &seq[1], 50) == -1) continue;

            if (seq[0] == '[') {
                switch (seq[1]) {
                    case 'A':
                        status = handle_up_arrow(state);
                        break;
                    case 'B':
                        handle_down_arrow(state);
                        break;
                    case 'C':
                        move_cursor_right(state);    
                        break;
                    case 'D':
                        move_cursor_left(state);
                        break;
                }
            }

            switch (seq[0]) {
                case 'b':
                    handle_alt_b(state);
                    break;
                case 'f':
                    handle_alt_f(state);
                    break;
            }

            break;
        case '\x03':
            handle_ctrl_c(state);            
            return NULL;
        case '\x04':
            handle_ctrl_d(state);           
            exit(EXIT_SUCCESS);
        case '\x19':
            handle_ctrl_y(state);
            break;
        case '\x15':
            handle_ctrl_u(state);
            break;
        case '\x0B':
            handle_ctrl_k(state);
            break;
        case '\x02':
            move_cursor_left(state);
            break;
        case '\x06':
            move_cursor_right(state);
            break;
        case '\x01':
            handle_ctrl_a(state);
            break;
        case '\x05':
            handle_ctrl_e(state);
            break;
        case '\f':
            fputs("\033[H\033[2J", stdout);
            redraw_line(state);
            break;
        case '\n':
        case '\r':
            disable_raw_mode();
            fputs("\n", stdout); 
            return handle_enter(state);
        case '\x7f':
        case '\x08':
            handle_backspace(state);
            break;
        default:
            handle_key_input(state, c);
            break;
        }
    }
    disable_raw_mode();
    free(state->current_line);
    free(state->saved_line);
    return NULL;
}

static void redraw_line(repl_state_t *state) {
    fputs(state->prompt, stdout);
    fputs(state->current_line, stdout);
    reposition_cursor(state);
    fflush(stdout);
}

static void clear_lines(repl_state_t *state) {
    struct winsize w;
    int terminal_width;
    int cursor_position;
    if (state->prompt[0] == '>' && state->prompt[1] == ' ' && state->prompt[2] == '\0') {
        cursor_position = state->line_position + 3;
    } else {
        cursor_position = strlen(state->prompt) - 22 + state->line_position + 1;
    }

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == -1 || w.ws_col == 0) {
        terminal_width = 80;
    } else {
        terminal_width = w.ws_col;
    }

    int rows = (cursor_position - 1) / terminal_width;
    if (cursor_position > 0 && cursor_position % terminal_width == 0) {
        rows++;
    }
    if (rows > 0) {
        fprintf(stdout, "\x1b[%dA", rows);
    }
    fputs(CLEAR_LINES, stdout);
}

static void reposition_cursor(repl_state_t *state) {
    struct winsize w;
    int terminal_width;
    int start_position;
    if (state->prompt[0] == '>' && state->prompt[1] == ' ' && state->prompt[2] == '\0') {
        start_position = state->line_length + 2;
    } else {
        start_position = strlen(state->prompt) - 22 + state->line_length;
    }
    int end_position = start_position - state->line_length + (state->line_position + 1);
    int diff = start_position - end_position;

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == -1 || w.ws_col == 0) {
        terminal_width = 80;
    } else {
        terminal_width = w.ws_col;
    }

    int extra = start_position % terminal_width;

    if (diff == 0) {
        if (extra == 0) {
            fputs(" \r", stdout);
        }
        return;
    }

    if (diff <= extra) {
        printf("\x1b[%dD", diff);
        return;
    }

    if (extra) {
        fputs(MOVE_UP, stdout);
        diff -= extra;
    }

    while (diff > terminal_width) {
        fputs(MOVE_UP, stdout);
        diff -= terminal_width;
    }
    fputs(MOVE_FAR_RIGHT, stdout);
    diff--;
    if (diff) {
        printf("\x1b[%dD", diff);
    }
}

static int read_byte_with_timeout(int fd, char *buf, int timeout_ms) {
    struct pollfd pfd = { .fd = fd, .events = POLLIN };
    
    int ret = poll(&pfd, 1, timeout_ms);
    if (ret <= 0) {
        return ret;
    }

    return read(fd, buf, 1);
}

static int resize_line_buffer(repl_state_t *state) {
    char *temp = realloc(state->current_line, state->line_bufsize * 2);

    if (!temp) {
        fprintf(stderr, "\nKrill: allocation error\n");
        return 0;
    }
    
    state->line_bufsize *= 2;
    state->resize_saved_line = true;
    state->current_line = temp;
    return 1;
}

static int resize_saved_buffer(repl_state_t *state) {
    char *temp = realloc(state->saved_line, state->line_bufsize);
    state->resize_saved_line = false;

    if (!temp) {
        fprintf(stderr, "\nKrill: allocation error\n");
        return 0;
    }
    
    state->saved_line= temp;
    return 1;
}

static int resize_yanked_buffer(repl_state_t *state) {
    char *temp = realloc(state->yanked_line, state->yanked_bufsize * 2);

    if (!temp) {
        fprintf(stderr, "\nKrill: allocation error\n");
        return 0;
    }

    state->yanked_bufsize *= 2;
    state->yanked_line = temp;
    return 1;
}

static void downsize_yanked_buffer(repl_state_t *state) {
    char *temp = realloc(state->yanked_line, state->yanked_bufsize / 2);

    if (!temp) {
        return;
    }

    state->yanked_bufsize /= 2;
    state->yanked_line = temp;
}

static void handle_key_input(repl_state_t *state, char c) {
    if (c >= 32 && c <= 126) {
        if (state->line_length + 3 >= state->line_bufsize) {
            if (!resize_line_buffer(state)) {
                redraw_line(state);          
                return;
            }
        }
        clear_lines(state);
        state->line_length++;
        state->line_position++;

        memmove(state->current_line + state->line_position + 1, state->current_line + state->line_position, strlen(state->current_line) - state->line_position + 1);
        state->current_line[state->line_position] = c;
        state->current_line[state->line_length] = '\0';

        redraw_line(state);  
    }
}

static void handle_backspace(repl_state_t *state) {
    if (state->line_position != -1 && state->current_line[0] != '\0') {
        clear_lines(state);
        state->line_length--;

        memmove(state->current_line + state->line_position, state->current_line + state->line_position + 1, strlen(state->current_line) - state->line_position);
        state->line_position--;

        redraw_line(state); 
    }
}

static char *handle_enter(repl_state_t *state) {
    if (state->secondary) {
        if (state->add_space && state->current_line[0] != '\0') {
            if (append_latest(state->history, " ") == 0) {
                fprintf(stderr, "Krill: error updating command history\n");
                free(state->current_line);
                free(state->saved_line);
                return NULL;
            }
        }
        if (append_latest(state->history, state->current_line) == 0) {
            fprintf(stderr, "Krill: error updating command history\n");
            free(state->current_line);
            free(state->saved_line);
            return NULL;
        }
    } else if (strlen(state->current_line) != 0 && (!state->history->size || strcmp(queue_get(state->history, 0), state->current_line) != 0)) {
        if (enqueue(state->history, state->current_line) == 0) {
            fprintf(stderr, "Krill: error saving command to history\n");
            free(state->current_line);
            free(state->saved_line);
            return NULL;
        }
    }

    state->line_position = state->line_length;
    state->current_line[state->line_position] = '\0';
    free(state->saved_line);
            
    return state->current_line;
}

static int handle_up_arrow(repl_state_t *state) {
    if (state->history->size && state->history_position < state->history->size - 1) {
        if (state->history_position == -1) {
            if (state->resize_saved_line) {
                if (!resize_saved_buffer(state)) {
                    return 0;
                }
            }
            strcpy(state->saved_line, state->current_line);
        }

        state->history_position++;
        char *history_line = queue_get(state->history, state->history_position);
        int history_length = strlen(history_line);
        while (history_length + 3 >= state->line_bufsize) {
            if (!resize_line_buffer(state)) {
                return 0;
            }
        }

        clear_lines(state);
        strcpy(state->current_line, history_line);
        state->line_length = strlen(state->current_line);
        state->line_position = state->line_length - 1;

        redraw_line(state);
    }
    return 1;
}

static void handle_down_arrow(repl_state_t *state) {
    if (state->history_position > 0) {
        state->history_position--;
        clear_lines(state);
        strcpy(state->current_line, queue_get(state->history, state->history_position));

        state->line_length = strlen(state->current_line);
        state->line_position = state->line_length - 1;
        redraw_line(state);
    } else if (state->history_position == 0) {
        state->history_position--;
        clear_lines(state);
        strcpy(state->current_line, state->saved_line);

        state->line_length = strlen(state->current_line);
        state->line_position = state->line_length - 1;
        redraw_line(state); 
    }
}

static void move_cursor_right(repl_state_t *state) {
    if (state->current_line[state->line_position+1] != '\0') {
        clear_lines(state);
        state->line_position++;
        redraw_line(state);
    }
}

static void move_cursor_left(repl_state_t *state) {
    if (state->line_position != -1) {
        clear_lines(state);
        state->line_position--;
        redraw_line(state);
    }
}

static void handle_ctrl_c(repl_state_t *state) {
    clear_lines(state);

    state->line_position++;
    state->current_line[state->line_position] = '^';
    state->line_position++;
    state->current_line[state->line_position] = 'C';
    if (state->line_position + 1 > state->line_length) {
        state->current_line[state->line_position+1] = '\0';
    }

    state->line_position = state->line_length - 1;
    redraw_line(state);
    
    disable_raw_mode();
    fputs("\n", stdout);
    
    free(state->current_line);
    free(state->saved_line); 
}

static void handle_ctrl_d(repl_state_t *state) {
    clear_lines(state);
    state->line_position = state->line_length - 1;
    redraw_line(state);
    disable_raw_mode();
    fputs("\n", stdout);
    
    free(state->current_line);
    free(state->saved_line);
    free(state->yanked_line);
    free_queue(state->history);
}

static void handle_ctrl_y(repl_state_t *state) {
    if (state->yanked_line[0] == '\0') {
        return;
    }
    
    int yanked_length = strlen(state->yanked_line);
    while (state->line_length + yanked_length + 3 >= state->line_bufsize) {
        if (!resize_line_buffer(state)) {
            redraw_line(state);        
            return;
        }
    }
    clear_lines(state);

    state->line_position++;
    state->line_length += yanked_length;

    memmove(state->current_line + state->line_position + yanked_length, state->current_line + state->line_position, strlen(state->current_line) - state->line_position + 1);
    memcpy(state->current_line + state->line_position, state->yanked_line, yanked_length);
    if (yanked_length > 1) {
        state->line_position += yanked_length - 1;
    }
    state->current_line[state->line_length] = '\0';

    redraw_line(state);
}

static void handle_ctrl_u(repl_state_t *state) {
    if (state->current_line[0] == '\0' || state->line_position == -1) {
        return;
    }

    while (state->line_position + 2 > state->yanked_bufsize) {
        if (!resize_yanked_buffer(state)) {
            redraw_line(state);      
            return;
        }
    }
    if (state->yanked_bufsize > RL_BUFSIZE && state->line_position + 2 <= state->yanked_bufsize / 8) {
        downsize_yanked_buffer(state);
    }
    clear_lines(state);

    memcpy(state->yanked_line, state->current_line, state->line_position + 1);
    state->yanked_line[state->line_position + 1] = '\0';

    int length = strlen(state->current_line) - state->line_position - 1;
    memmove(state->current_line, state->current_line + state->line_position + 1, length + 1);
    state->line_position = -1;
    state->line_length = length;

    redraw_line(state);
}

static void handle_ctrl_k(repl_state_t *state) {
    if (state->current_line[0] == '\0' || state->line_position + 1 == state->line_length) {
        return;
    }

    while (state->line_length - state->line_position > state->yanked_bufsize) {
        if (!resize_yanked_buffer(state)) {
            redraw_line(state);
            return;
        }
    }
    if (state->yanked_bufsize > RL_BUFSIZE && state->line_length - state->line_position <= state->yanked_bufsize / 8) {
        downsize_yanked_buffer(state);
    }
    clear_lines(state);

    strcpy(state->yanked_line, state->current_line + state->line_position + 1);
    state->line_length = state->line_position + 1;
    state->current_line[state->line_length] = '\0';

    redraw_line(state);
}

static void handle_ctrl_a(repl_state_t *state) {
    clear_lines(state);
    state->line_position = -1;
    redraw_line(state);
}

static void handle_ctrl_e(repl_state_t *state) {
    clear_lines(state);
    state->line_position = state->line_length - 1;
    redraw_line(state);
}

static void handle_alt_b(repl_state_t *state) {
    if (state->line_position == -1) {
        return;
    }

    clear_lines(state);
    
    bool found_word = false;
    while (true) {
        if (state->line_position == -1) {
            break;
        }

        if (!found_word && state->current_line[state->line_position] != ' ') {
            found_word = true;
        }

        if (found_word && state->current_line[state->line_position] == ' ') {
            break;
        }
        state->line_position--;
    }
    redraw_line(state);
}

static void handle_alt_f(repl_state_t *state) {
    if (state->line_position + 1 >= state->line_length) {
        return;
    }

    clear_lines(state);
    
    bool found_word = false;
    while (true) {
        if (state->line_position + 1 >= state->line_length) {
            break;
        }

        if (!found_word && state->current_line[state->line_position+1] != ' ') {
            found_word = true;
        }

        if (found_word && state->current_line[state->line_position+1] == ' ') {
            break;
        }
        state->line_position++;
    }
    redraw_line(state);
}
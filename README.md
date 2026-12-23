# Krill
A POSIX-like shell written in C, made within a month.

Krill is a learning project started for fun, and is my [Bootdev](https://www.boot.dev/u/robottim) capstone project.

## Installation
Install the binary from releases and run it from another shell. 

Krill does not support being a default shell.

## Features
Reads user input by setting the terminal to raw mode and reads input byte by byte. Cursor movement and line editing are supported, with support of multi-line commands. Supports shortcuts like Ctrl-U/K/Y and Ctrl-A/E

Parses lines with a custom hand-rolled parser that supports parsing single and double quotes, pipes and redirections. Unfinished commands prompt a continuation prompt until the command is valid.

Sets foreground group on command execution and sets pgid for each command. Routes stdin, stderr and stdout on pipe or redirection and waits for all child processes to finish.

## Limitations
Below is a list of limitations and shortcuts taken during the development of Krill.

- Quote continuation adds a space instead of newline
- Multi-line commands break with newlines
- Redirections only support <, >, >>, 2>, 2>>, &>, &>>
- In a chain of redirections only the last is opened
- Both single and double quotes act like single quotes
- No support for escaping characters
- Only supports an interactive shell
- Lacks built-ins

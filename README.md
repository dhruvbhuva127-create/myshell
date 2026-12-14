# MyShell

This project implements a user-defined POSIX shell in C++.

## Implemented Features

- Dynamic shell prompt with username, hostname and current directory.
- Built-in commands: `cd`, `echo`, `pwd`, `ls`, `pinfo`, `search` and `history`.
- Foreground and background system commands using `fork`, `execvp` and `waitpid`.
- Mixed `;` and `&` command lists.
- Background-child reaping through `SIGCHLD` handling.
- Input/output redirection using `<`, `>` and `>>`.
- Multiple pipelines using `pipe` and `dup2`.
- Redirection inside pipelines.
- Signal handling for `Ctrl-C`, `Ctrl-Z` and `Ctrl-D`.
- TAB autocomplete for commands and files/directories.
- Persistent history across shell sessions, up to 20 stored commands.
- Locked history-file updates for concurrent shell sessions.
- `history <num>` and UP/DOWN history navigation.
- Handling of spaces and tabs.
- Error handling for invalid commands, arguments and file operations.

## Files

- `main.cpp` – Complete shell implementation.
- `makefile` – Compilation rules.
- `README.md` – Project documentation.

## Compilation

```bash
make
```

## Run

```bash
./shell
```

## Clean

```bash
make clean
```

## Testing Notes

The program is intended to be compiled and tested on Linux because the `pinfo` requirement uses the Linux `/proc` filesystem.

Command autocomplete uses commands available in the current Linux `PATH`. If multiple commands match a prefix, the shell lists the matching commands.

Quotes are intentionally preserved for the `echo` builtin as required by the assignment. External-command arguments also accept matching surrounding single/double quotes.

## Author

Dhruv Bhuva

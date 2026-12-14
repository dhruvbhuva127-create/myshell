


This project implements a user-defined POSIX shell in C++.

### Implemented features

- Dynamic shell prompt with username, hostname and current directory
- `cd`, `echo`, `pwd`, `ls`, `pinfo`, `search` and `history`
- Foreground and background system commands using `fork`, `execvp` and `waitpid`
- Mixed `;` and `&` command lists, including cases such as `a; b & c`
- Background-child reaping through `SIGCHLD` handling; completed jobs are reaped without leaving normal background-job zombies
- Input/output redirection using `<`, `>` and `>>`
- Multiple pipelines using `pipe` and `dup2`
- Redirection inside pipelines
- `Ctrl-C`, `Ctrl-Z` and `Ctrl-D`
- TAB autocomplete for commands and files/directories
- Persistent history across shell sessions, up to 20 stored commands
- Locked history-file updates so concurrent shell sessions do not corrupt or overwrite each other's newly added commands
- `history <num>` and UP/DOWN history navigation
- Handling of spaces and tabs
- Error handling for invalid commands, arguments and file operations

### Files

- `main.cpp` - complete shell implementation
- `makefile` - compilation rules
- `README.md` - project documentation

### Compile

```bash
make
```

### Run

```bash
./shell
```

### Clean

```bash
make clean
```

The program is intended to be compiled and tested in Linux because the `pinfo` requirement uses the Linux `/proc` filesystem.

### Notes on testing

- The shell uses the commands available in the current Linux `PATH` for command autocomplete. Therefore a prefix such as `ec` completes directly to `echo` only when `echo` is the unique matching command in that environment; if multiple `ec*` executables exist, the shell lists the matches as required by the multiple-match behavior.
- Quotes are intentionally preserved for the `echo` builtin as required by the assignment. External-command arguments additionally accept matching surrounding single/double quotes so commands such as `grep ".txt"` work naturally in pipelines.

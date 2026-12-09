# MyShell — Operating-System Interaction and System Calls

## 1. Overview

A command-line shell is a user-space program. To provide shell features, it may interact with operating-system services through library functions and system calls.

This document introduces relevant operating-system concepts for MyShell. It is conceptual documentation: the exact system calls used by this project must be confirmed from its C++ source code.

## 2. What Is a System Call?

A system call is a controlled way for a user program to request a service from the operating-system kernel. Examples include working with files, creating processes, and changing directories.

## 3. Common Concepts in Shell Development

Depending on the implementation, a shell may use operating-system interfaces for:

| Concept | Purpose |
|---|---|
| Process creation | Start a process to run an external program |
| Program execution | Load and run a selected program |
| Process waiting | Wait for a child process to finish |
| Directory management | Read or change the current working directory |
| Input and output | Read user input and display command output |

## 4. Common POSIX Interfaces to Look For

These are common POSIX interfaces used in shell implementations. This list is for learning and source-code review; it is not a verified list of MyShell's actual calls.

- `fork()` — creates a child process.
- `exec` family — loads and runs another program in a process.
- `wait()` / `waitpid()` — waits for a child process to change state.
- `chdir()` — changes the calling process's current working directory.
- `getcwd()` — obtains the current working directory.
- `open()`, `read()`, `write()`, `close()` — provide file-descriptor-based input/output operations.

## 5. Why Built-in Commands Matter

A command such as `cd` normally needs to change the current working directory of the shell itself. If a separate child process changed its own directory, that change would not update the parent shell's directory. This is one reason shells handle some commands internally.

## 6. Source-Code Review Checklist

When the MyShell C++ source is added, inspect it and record:

- Which process-management calls are actually used.
- How external commands are launched.
- How the shell waits for command completion, if applicable.
- Which directory-related interfaces are used.
- How input and output are handled.
- How errors from operating-system calls are reported.

## 7. Implementation Status

No claim is made here that MyShell uses every interface listed above. Update this document after checking the actual source code, and remove any interface that the implementation does not use.

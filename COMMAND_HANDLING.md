# MyShell — Command Handling

## 1. Purpose

Command handling is the part of a command-line shell that takes the text entered by the user and determines what action should be performed.

This document describes the command-handling workflow at a conceptual level. The exact parsing rules and implementation details should be confirmed against the MyShell source code when it is added to this repository.

## 2. Basic Workflow

A command-handling cycle generally consists of these steps:

1. **Read input** — receive a line of text from the user.
2. **Check for empty input** — avoid trying to execute a command when the line contains no command.
3. **Identify the command** — determine the command name entered at the beginning of the input.
4. **Separate arguments** — identify any additional values supplied with the command.
5. **Choose the handling path** — check whether the command is handled internally by MyShell or requires another execution path.
6. **Handle the result** — display output or an error, as appropriate.
7. **Continue the shell loop** — return to the prompt for the next command.

## 3. Command Name and Arguments

A command line can contain a command name followed by zero or more arguments.

For example:

```text
echo Hello MyShell
```

In this example:

- Command name: `echo`
- Arguments: `Hello`, `MyShell`

The shell must interpret the input consistently so that the intended command and its arguments can be handled correctly.

## 4. Built-in Command Routing

Some commands need to be handled by the shell process itself. The MyShell project documentation identifies these built-in commands:

| Command | Purpose |
|---|---|
| `cd` | Change the current working directory |
| `pwd` | Display the current working directory |
| `echo` | Print supplied text |
| `ls` | List directory contents |

The source code will be the authoritative reference for the exact supported syntax and behavior of each command.

## 5. Invalid or Missing Input

A command handler should account for cases such as:

- An empty line
- A command name that is not recognized
- Missing or invalid arguments
- A command that cannot be completed

The exact messages and error-handling behavior should match the implementation.

## 6. Example Interaction

The following is an illustrative example of a shell session, not a test result from the current source code:

```text
MyShell> pwd
/current/directory

MyShell> echo Hello MyShell
Hello MyShell
```

## 7. Implementation Status

This document records the intended command-handling concepts and workflow. It does not claim that a particular parser, data structure, or execution mechanism has been implemented. Those details will be documented after reviewing the corresponding C++ source files.

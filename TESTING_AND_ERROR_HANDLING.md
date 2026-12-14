# MyShell — Testing and Error Handling

## 1. Purpose

Testing helps check whether a command-line shell behaves as expected. Error handling helps the shell respond clearly when input is invalid or an operation fails.

This document is a testing plan for MyShell. It is not a record of tests already executed. Test results should be filled in only after running the actual project.

## 2. Suggested Manual Test Cases

| Test | Action | Expected result |
|---|---|---|
| Start the shell | Launch the MyShell executable | The shell starts and displays its prompt |
| Empty input | Press Enter without typing a command | The shell handles the empty line without crashing |
| Working directory | Run `pwd`, if supported | The current directory is displayed |
| Change directory | Run `cd ..`, if supported | The shell changes to the parent directory |
| Print text | Run `echo Hello`, if supported | The supplied text is displayed |
| List files | Run `ls`, if supported | Directory entries are displayed |
| Unknown command | Enter a command that does not exist | A useful error or failure message is shown |
| Invalid path | Try changing to a non-existent directory, if `cd` is supported | The failure is handled without terminating the shell |
| Multiple commands | Run several commands one after another | The shell continues accepting input |

Only run tests for commands and features that the actual implementation supports.

## 3. Error-Handling Areas

Check how the implementation responds to:

- Empty or whitespace-only input.
- Unknown command names.
- Missing or invalid command arguments.
- Non-existent files or directories.
- Permission errors.
- Failed process creation or program execution, if applicable.
- Interrupted or unsuccessful child processes, if applicable.

The exact error messages and behavior should be recorded from actual runs.

## 4. Stability Checks

During testing, verify that:

- The shell does not crash after an invalid command.
- The prompt appears again when a command finishes.
- One failed command does not prevent later commands from running.
- The current working directory remains correct after directory changes.
- Resources such as file descriptors and child processes are handled appropriately, where relevant.

## 5. Recording Test Results

Use this format when you run each test:

| Test case | Actual result | Status |
|---|---|---|
| Example: run `pwd` | Fill in after running | Not tested |

Do not mark a test as passed until it has been executed against the MyShell program.

## 6. Current Status

This file provides a manual testing and error-handling checklist. It does not claim that the tests have been run or passed. Add actual observations after building and testing the source code.

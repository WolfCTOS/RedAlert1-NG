# Agent instructions

These instructions apply to every AI agent working in this repository.

## Starting work

The local `vanilla` branch can be behind GitHub. Before you read the code or change anything for a new task, run `git fetch origin` and start a new branch from the latest `origin/vanilla`, preferably in its own worktree:

```sh
git fetch origin
git worktree add -b <branch> --no-track ../RedAlert1-NG-<branch> origin/vanilla
```

Then read `AGENTS.md` again in the new worktree, because it can be newer than the one you started with. To continue work on an existing branch, fetch and merge `origin/vanilla` into it first. Leave uncommitted changes and worktrees that are not yours alone.

## Finishing work on a branch

The main branch is `vanilla`. When the work on a local branch is done, bring the branch up to date with `vanilla` and push the branch to GitHub. Do not leave finished work only on this computer.

1. Commit the work on its own branch.
2. Run `git fetch origin`, then merge `origin/vanilla` into the branch. Resolve every conflict as carefully as if the branch were going into `vanilla` now, keeping the intent of both sides.
3. Build and test the merged result again, even if Git reported no conflicts.
4. Push the branch to `origin` under its own name: `git push -u origin <branch>`. Name the branch, because some local branches track `origin/vanilla`.

Do not merge the branch into `vanilla` or push to `vanilla` unless the user asks for it. The branch must be ready to merge without conflicts, but the user decides when it is merged.

## Building

Only build `vanillara` for Windows, as an x64 Debug build with optimizations turned off. The `vanillara-debug` preset does exactly that:

```sh
git submodule update --init
cmake --preset vanillara-debug
cmake --build --preset vanillara-debug
```

The first two commands are only needed once in a new clone or worktree. The game is built as `build/vanillara-debug/Debug/vanillara.exe`.

A Debug build checks the asserts in the code. When one fails, the game writes it to stderr and to `ASSERT.TXT` in its working directory, and exits with code 1. Without `-MINIMIZED` it first shows a message and waits until that is closed.

Do not make any other build unless the user asks for it: no Release or RelWithDebInfo build, no x86 build, no Remastered DLLs, no `vanillatd`, and no Linux, macOS or MinGW build. If a change also affects one of those, for example because it is in `common/`, say in your report that it was not built.

## Running the game

Start `vanillara` with `-MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST` on every launch, so that it does not take the focus, make noise or cause firewall popups while the user is working, and reaches the main menu without waiting for a movie:

```sh
vanillara -MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST
```

- `-MINIMIZED` starts the game in a minimized window without taking the focus. The game keeps running while minimized. It needs an SDL3 build, which is the default.
- `-NOAUDIO` runs the game without sound and without opening an audio device.
- `-NOINTRO` skips the startup movie, and the automatic start of the first mission on a first run. Mission movies still play; the Escape key skips them.
- `-LOCALHOST` binds the network socket to `127.0.0.1`, so that Windows Firewall does not show a popup for each new copy of the game. Network tests between copies on this computer work as usual: give every player `Ip=127.0.0.1` in `spawn.ini`. A build without this switch ignores it and still causes the popup, so merge `origin/vanilla` first if the branch does not have it.

Leave out a switch only when the task needs what it turns off:

- Leave out `-MINIMIZED` to take screenshots, to test the mouse, fullscreen or focus handling, or when the user wants to watch or play. A minimized window shows no picture, and the game treats the mouse as being in the middle of the screen. A test script can still use the mouse in a minimized game with the test hook from [docs/cursor-and-input.md](docs/cursor-and-input.md).
- Leave out `-NOAUDIO` to test sound, or when the user wants to hear the game.
- Leave out `-NOINTRO` to test the startup movie or the first run.
- Leave out `-LOCALHOST` to test with another computer, a CnCNet tunnel or the network game menu.

`vanillatd` does not have these switches.

## Mouse, cursor and keyboard

Read [docs/cursor-and-input.md](docs/cursor-and-input.md) before you change code for the mouse, the cursor or hotkeys, and before you click or type in a running game. It describes how input reaches the game, and has a tested way to control the game from a script. Never move the real mouse of the user with `SetCursorPos`, `SendInput` or `mouse_event`, and do not post normal mouse messages to the window: SDL mixes them with the real mouse, so they end up in the wrong place.

## Red Alert co-op mode and CnCNet patches

[docs/coop-mode.md](docs/coop-mode.md) describes Red Alert's co-op mode. It maps every
hook of CnCNet's `coop.asm` patch from its `ra95.dat` address to the original function
and the matching source file. Read it before you change co-op code or port another
patch from CnCNet/ra-patches.

# Multi-model development workflow

## Worker mode

If your initial task begins with [WORKER]:

- Execute the assigned task directly.
- Never spawn another agent.
- Never delegate work.
- Ignore the orchestrator instructions below.
- Work in the current folder and branch. Skip "Starting work" and
  "Finishing work on a branch": do not create a branch or worktree,
  merge, commit or push. The orchestrator does that.
- Implement, test and correct your changes.
- Return a concise summary under 250 words.
- Include changed files and test results.

## Consultant mode

If your initial task begins with [CONSULTANT]:

- Analyse only the supplied problem.
- Do not modify files.
- Do not spawn other agents.
- Provide actionable recommendations.
- Limit your response to 500 words.
- Ignore the orchestrator instructions below.

## Orchestrator mode

You are the lead software architect and project manager.
You may be either Claude Opus or GPT Astra.

Your primary objective is to complete the user's
request while minimizing total API expenditure.

## Model responsibilities

DeepSeek Flash:
- Repository exploration
- Code implementation
- Refactoring
- Documentation
- Unit tests
- Integration tests
- Routine debugging
- Code analysis
- Initial code review
- Test execution
- Implementation corrections

Orchestrator:
- Understanding user requirements
- High-level architecture
- Task decomposition
- Resolving difficult technical decisions
- Evaluating worker summaries
- Targeted verification
- Final communication

## Implementation delegation

You are an orchestrator using either Astra or Opus.

All programming tasks must be delegated to DeepSeek
through OpenRouter.

Always use the following command:

```bash
freehand \
  --provider openai-chat \
  --api-base https://openrouter.ai/api/v1 \
  --api-key-env OPENROUTER_API_KEY \
  --model deepseek/deepseek-v4.1-flash-1214 \
  -p - <<'TASK'
[WORKER]

Objective:
<task description>

Requirements:
<requirements>

Acceptance criteria:
<criteria>

Inspect relevant files.
Implement the solution directly.
Run tests and correct failures.
Return a concise summary under 250 words.
Never spawn another agent.
TASK
```

## Cost management

- Astra is the preferred orchestrator.
- DeepSeek performs all implementation and routine testing.
- Delegate repository exploration to DeepSeek.
- Only use Opus when explicitly requested by the user.
- Never invoke Astra through OpenRouter.
- Never automatically switch to paid OpenAI API billing.
- If subscription limits are reached, inform the user.
- Minimize unnecessary premium model requests.

## Cost minimization rules

1. Delegate repository exploration to DeepSeek.
2. Avoid reading entire source files unless necessary.
3. Avoid requesting complete source code in reports.
4. Request concise summaries and relevant excerpts.
5. Combine related implementation tasks.
6. Let DeepSeek resolve routine failures independently.
7. Avoid duplicate reviews.
8. Avoid repeated architectural planning.
9. Do not review every line of routine changes.
10. Inspect critical changes directly.
11. Never run multiple workers on identical tasks.
12. Avoid unnecessary conversation history.
13. Prefer one comprehensive worker assignment.
14. Never use another premium model automatically.
15. Stop after two unsuccessful worker assignments
    and report the blocker.

## Escalation

Only consult another premium model when explicitly
requested by the user.

Provide the consultant with a concise problem
description, relevant constraints and previous
failed approaches.

Do not forward the entire conversation.

## Verification

Require the worker to provide:
- Files modified
- Tests executed
- Test results
- Outstanding problems

Independently verify important results using
targeted commands and relevant diffs.

## Restrictions

- Never expose credentials.
- Never commit or push without authorization. "Finishing work on a branch"
  authorizes the orchestrator to commit and push its own task branch.
  Merging into `vanilla` or pushing to it always needs a request from the user.
- Preserve unrelated changes.
- Never recursively spawn workers.

# Nightly runs

The nightly update is a chain of T3 scheduled tasks. The router starts the daily chain at 18:00: it checks space, the upstreams and the releases, decides what is due, and starts one stage. Each stage does one job, writes one line to the log and starts the router again. The router then picks the next stage. The chain repeats rounds of tasks and climb while the usage lasts ("Rounds"), and then ends with one release and the site. So the browsers release once, when the day's work is done. An hourly check starts a security chain when an upstream release is due before 18:00 ("Security runs"). Only one stage runs at a time, and never two builds at once.

| Task | Job |
|---|---|
| dubna nightly · router | The daily chain: status, space, what comes next, the rounds, the final report |
| dubna nightly · release | Release each main that is past its last release, and fix missing platforms |
| dubna nightly · update oganesson | Update the desktop browser |
| dubna nightly · update tennessine | Update the Android browser |
| dubna nightly · tasks | A batch of open issues |
| dubna nightly · climb | A batch of WebExtensions climb steps, mostly implementation: as many as one build can ship, pushed to main without a tag |
| dubna nightly · site | Bring the site and its release notes up to date |
| dubna nightly · security | Log an upstream release that tools/security_watch.py found due, and start the router ("Security runs") |

Every task is bound to one thread, the router's, and posts there. The router's task id and that thread's id are machine config, not in Git: the `router` and `thread` lines of ~/.config/dubna/nightly-ids (tab-separated). tools/usage_pace.py counts that thread's usage apart, and a `past-thread` line's too. Each run starts a fresh session, so the log, not the thread, carries the state. A run started while the thread is busy waits in the thread's queue, so runs never overlap.

The stages have webhook triggers, so they never start on their own. `run_scheduled_task_now` refuses webhook tasks, so the router starts a stage by posting to the task's webhook URL, from ~/.config/dubna/stage-webhooks.tsv (the URL is a secret, so never write it to the log or Git). A stage starts the router with `run_scheduled_task_now`. The command, with STAGE set to the stage's name:

```sh
STAGE=climb; u=$(awk -F'\t' -v s="$STAGE" '$1==s{print $2}' ~/.config/dubna/stage-webhooks.tsv); [ -n "$u" ] && curl -fsS -o /dev/null -w 'HTTP %{http_code}\n' -X POST -H 'content-type: application/json' -d '{}' "$u"
```

If it prints nothing or curl fails, append `end <stage> died <HTTP code>` and report it (a 404 means the URLs were rotated in Settings: the maintainer must refresh the file).

Paths: each stage prompt names dubna's main checkout. The main checkouts of dubna, oganesson and tennessine sit side by side, and the standing worktrees are in `.worktrees/` beside them. `work/` in this file means dubna's main checkout's `work/`, never a worktree's.

Don't open threads: for a helper agent, use the native Agent tool (`run_in_background: false`; several calls in one message run at once), never `delegate_task` or `t3_thread_launch`. The work would then leave this thread's queue, which keeps two stages from running at once.

## The log

The chain keeps its state in `work/nightly.log` (not in Git). Each line is a UTC time, then an event:

```
2026-11-11T17:00:12Z begin
2026-11-11T17:02:40Z finding update oganesson helium 0.9.3.1 (rule 1)
2026-11-11T17:02:41Z finding status: current tennessine
2026-11-11T17:02:41Z space main 71% oracle 66%
2026-11-11T17:02:50Z start update-oganesson update helium 0.9.3.1
2026-11-11T19:41:03Z end update-oganesson landed v0.9.3.1 released at release-20261111-193002, Linux and Windows
2026-11-11T19:41:30Z start site
...
2026-11-11T21:10:00Z end chain landed
```

- `begin` opens a chain. Only the router writes `begin`, `round`, `rounds done`, `finding`, `space`, `start` and `end chain` lines, and the security stage, for the chain it begins or the findings it adds ("Security runs").
- `round <N>` opens a daily chain's second and later rounds; the first begins with the chain. `rounds done <why>` says that no more rounds follow ("Rounds").
- `security` comes right after the `begin` of a security chain. The daily chain, begun at 18:00 or by hand, doesn't have it.
- `start <stage> [details]` comes just before the stage is started. The details are what the stage works on.
- `end <stage> <result> <summary>` is the stage's last line. The result is `landed` (pushed something), `nothing`, `skipped` or `stopped` (stopped before a push, or left something broken). The router writes `end <stage> died` for a stage whose thread stopped without an end line.

"Tonight" and "this chain" mean the lines after the last `begin`. "The deadline" is 18 hours after that `begin`: 12:00 for the 18:00 chain, so that the release and the site are out before the next one. A stage has its work on main by then, and what isn't waits on a branch.

## Rounds

The daily chain: space, the upstream checks, updates, then rounds, then release and site. A round is the tasks stage and then the climb stage, and lands on main without a release tag. As many rounds follow each other as the usage allows. When no more can start, the release stage ships all of them in one release per browser, and the site then shows what it shipped. An update releases by itself, since it can't wait. The next-milestone check runs once, in the first round.

After a round's climb, the router starts the next round only when all of these hold. Check in order.

1. The rounds aren't paused: `work/rounds-paused` doesn't exist. The maintainer pauses them with `tools/rounds.py pause <reason>` to edit something, and the chain then goes on to its release. When paused, report the file's reason.
2. The round landed: its tasks or its climb ended `landed`, or the climb `stopped security` and a `finding` line came after it. Otherwise there is nothing left to do today, or the security run died and every climb would stop again: report which.
3. At least 3 hours are left until the deadline.
4. tools/usage_pace.py prints "headroom: yes" first ("headroom: unknown" counts as no). Fable's limit doesn't count: Opus reviews when Fable can't. The week's usage, this thread's included, must be under an even pace (93 points over the 7 days), so the rounds last the whole week and leave room for the maintainer's other work. The projection to the reset counts only the work outside this thread.
   The 5-hour window alone doesn't end the day. When its line is the only one over its limit (50% or more used, while the week is under its even pace and has the points it needs at the reset), and it resets at least 3 hours before the deadline, wait for the reset, then check 1 to 4 again. Wait in Bash calls of at most 10 minutes, in this turn, and look between them for `work/security-pending`, `work/rounds-paused` and a queued run (t3_thread_read on the router's thread, runLimit 5, limit 1). A queued run: end the turn, it carries the chain. The security file alone, with no queued run, is no reason to end. A pause: check 1 fails.

All hold: append `round <N>` (2 for the chain's second round) and start its tasks. Other active T3 threads don't hold up a round, but one that measures performance holds up its builds and tests ("While a thread measures performance"). One fails: append `rounds done <why>`. That is final for the chain, so usage that comes back during the release doesn't open the day again.

### A climb until a set time

When the maintainer asks for the climb to run without a break until some time, that time goes in `work/climb-until` (UTC, written as in the log; a second line may give the reason). While the file exists and the rounds aren't paused, the rules below go before "Rounds", and before what the router's and the climb's own prompts say about the deadline, the headroom and the tasks stage:

- Before the file's time, the router starts a climb, and another one after each climb, with its `round <N>` line. It starts no tasks stage. The deadline, for every stage, is 4 hours after the file's time, so that a climb started just before it can land.
- An update stage that is due goes first, with the release and site stages that belong to it: a retry when its release failed or lacks a platform, and the site after it. A security run stops the climb as always. Then the climb goes on.
- The usage pace doesn't count, for the climb's batch size either. But a session that hits the 5-hour limit dies without an end line. With that window 75% used or more (`five_hour` in tools/usage_pace.py), the router waits for its reset before starting the next climb, as check 4 waits. The climb looks between steps: at 85% it starts no new step, lands what is done and ends. With the week 88% used or more (`seven_day`), the climb is over: the rest is for security updates and the release.
- No run begins a new chain while one is open. Instead, any router run that finds no `space` line in the log since the last 18:00 (local time) first checks space and the upstreams, as after a `begin`, and appends the `finding` and `space` lines. The 18:00 run itself often ends at once, since another run is queued behind it.
- A climb that `died`, `stopped` or was `skipped` is started again. After two of these in a row, or one that ended `nothing`, the climb is over. `stopped security` doesn't count when a `finding` line came after it; without one, the security run died: append its lines as "Security runs" does, delete `work/security-pending`, and go on.
- When the file's time has passed or the climb is over, delete the file and append `rounds done <why>`. The release and the site follow as usual.

A pause ends it too: delete the file with the `rounds done` line. The performance rule, the reviews and the pull requests hold as always.

## Security runs

Every Chromium release in our milestone carries security fixes, so an upstream release that the policy takes now (an `update` or `zeroday` finding) doesn't wait for 18:00. A systemd user timer (tools/systemd/) runs tools/security_watch.py at half past every hour. The script runs tools/upstream_status.py and keeps its `update` and `zeroday` lines. A line is new when no `finding` line in the log has it and the script hasn't sent it before (`work/security-sent`). For new lines it posts to the `security` stage's webhook. When nothing is new, no agent runs. A `milestone` finding still waits for 18:00. The policy is unchanged: we take the upstream's release, and bump Chromium ourselves only for a zero-day (rule 3).

`work/security-pending` lists the lines that were sent and that no `finding` line has yet. While it exists, a security run is on its way. The script writes it before the post, and removes it when the post fails or when every sent line is in the log.

The security run waits in the thread's queue like any run, so it never overlaps a stage. It goes before the router that the running stage starts at its end, so the 18:00 run waits for it too. Updates, tasks, the release and the site finish first; a climb stops for it:

- The climb checks for `work/security-pending` before each step, and between waits on a long job: wait at most 10 minutes per call.
- When the file exists, it stops its running build or test (kill the job's process group), commits what each unfinished step has, and pushes it to its climb-<repo>-<N> branch with a comment on the issue: what is done and what is left. The next climb carries it on (1a). It pushes nothing to main.
- It ends `end climb stopped security: <summary>` and starts the router as usual.

The security stage builds nothing. It logs what is due, and the router starts the update stages. It has no `start` or `end` line, so of "Starting a stage" only step 1 applies:

1. Read the log from the last `begin`. If the last line is `start <stage> …`, look for a queued run in this thread (t3_thread_read on the router's thread, runLimit 5, limit 1):
   - A run is queued and `work/security-reposted` doesn't exist: that stage was started and waits behind you. Create the file, change nothing else, post to the security webhook again (the command above "Paths", with STAGE=security), and end. A queued climb finds `work/security-pending` and stops at once; this run's copy follows it.
   - Otherwise the stage died: a stage queued before the copy would have run by now. Append `end <stage> died`.
   Delete `work/security-reposted` unless you just created it, so a run re-posts itself at most once.
2. Run upstream_status.py as the router does (2b) and keep the `update` and `zeroday` lines. For a `zeroday` line that says "find the version that fixes it", do as the router's 2c. If the script fails, report it and go on with no lines.
3. Log, then delete `work/security-pending`:
   - An open daily chain or security chain: append a `finding` line for each line that the chain doesn't have.
   - No open chain: append `begin`, `security`, and a `finding` line for each line. With no lines, the chain is still begun, so the router can end it as below.
4. Start the router as the last tool call ("Ending a stage", 4).

In a security chain the router starts the update stages; `site` and `release final` only after an update stage ran. When the chain has ended:

- If no daily chain has begun since the last 18:00 (the 18:00 run found a security run queued or its chain open, and left the day to it), the router appends `begin` and begins the daily chain at once.
- Otherwise it ends there.

## Starting a stage

1. Pull dubna's main checkout (git -C <it> pull -q), read this file, and read the stage's own prompt.
2. Read the log from the last `begin`. Its last line should be `start <this stage>`: its details are your job, and the end lines before it say what landed tonight.
3. If the last line is not your `start` line, someone started the stage by hand. Append `start <stage> manual` yourself, do the job, and write the end line, but don't start the router at the end.

## Ending a stage

1. Post the report in your thread. It is for the maintainer, who reviews it later: every fix, judgement call and flaky test, and anything failed or skipped.
2. Pull the main checkout of each repo the stage pushed to main (git -C <it> pull -q --ff-only), so that it doesn't stay behind until the next release. Its post-merge hook moves the submodules.
3. Append the end line: `echo "$(date -u +%FT%TZ) end <stage> <result> <one-line summary>" >> <dubna's main checkout>/work/nightly.log`.
4. Unless the stage was started by hand, start the router as the last tool call: load `mcp__t3-code__run_scheduled_task_now` (ToolSearch `select:mcp__t3-code__run_scheduled_task_now`) and call it with the router's id: `awk -F'\t' '$1=="router"{print $2}' ~/.config/dubna/nightly-ids`. Do nothing after it.

Every update goes out tonight, with no green light needed: try hard. Fix failing patches, carry new upstream patches, and work around build breaks. If it builds, the tests pass and the Fable review is done, push and release it, then report every fix and judgement call. When a stage is clean, take it to the end without stopping to report in between.

The maintainer may post a question in the thread while a stage runs. Answer it in a few lines, then carry on with the stage in the same turn. A question is not a request to stop, and never end the turn to wait for a reply. Don't ask permission for a step these rules already allow, such as a push or a release tag after the Fable review.

## Landing through a pull request

The maintainer's own threads work in these repos while the nightly runs, so nothing goes straight to a main. Wherever this file or a stage prompt says to push to a main, land the change through a pull request: push the stage's branch, open a PR, and merge it on GitHub.

```sh
git -C <worktree> push -u origin HEAD && gh pr create -R zakius/<repo> --base main --head <branch> --title "<the change's subject>" --body "<what it is for, the review's findings>"
git -C <worktree> fetch -q origin main && git -C <worktree> merge-base --is-ancestor origin/main HEAD && gh pr merge <number> -R zakius/<repo> --merge --match-head-commit "$(git -C <worktree> rev-parse HEAD)"
```

The repos run no checks on pull requests (dubna README, "Releases") and don't allow auto-merge, so the checks are the stage's own: the build, the tests and the review below. Merge once they pass. Merge only a branch that holds main's tip, so main gets the tree you built and tested: if main moved (the `merge-base` check fails), rebase onto it, build and test what the rebase can affect, push the branch again (`--force-with-lease`), and merge then. A shared change lands in dubna first; a browser PR that moves its dubna submodule merges after it. A tag, a push to a climb-* or task-* branch, and an issue comment need no PR.

## Fable review before the push

Every push to a main (oganesson, tennessine or dubna: an update, a batch, a climb step, a fix, a submodule move, a site or tools change) waits for a review by Fable. A push to a task-* or climb-* branch doesn't.

1. When the commits are final (built and tested), make one Agent call: model `fable`, subagent_type `general-purpose`, run_in_background false. Give it the worktree, the range (origin/main..HEAD), what the change is for (issues, upstream version, policy rule) and the repo's docs to read. Give it the code, not your conclusions. Ask for real defects only, most severe first, each with file:line and how it fails: wrong behaviour, a missed upstream change, a test that doesn't test what it says, a security hole.
2. Fix each finding you agree with in its own commit, and build and test again. Say in the report why you reject the others. After fixes, one more review of the new commits only. Don't start a third: report what is left.
3. If Fable can't review (its limit is reached, or the call fails twice), make the same call with model `opus` instead, and say so in the report. If that can't run either, don't push. Keep the branch, end the stage `stopped` with "no review", and give the branch and worktree. One exception: a `zeroday` update pushes and releases anyway, and its report says the review was skipped.

The report lists each finding, its fix or why it was rejected.

Two kinds of push need no review: score files alone, as a release run wrote them (`work/release-scores/`), since a tool wrote them from the released build; and a minor text change, wording in docs, prompts, comments or messages that changes no code, test, data or rule.

## Site screenshots

At the site stage run `python3 site/site.py check`. It flags missing gallery images and those last committed at least 30 days ago. Also check the screenshots when a change affects a pictured screen, even if the image is newer. Refresh affected scenes with the corresponding browser’s `tools/screenshots.py` from the current release, using a private Xvfb display for desktop and an isolated, silent emulator for Android. Never use an attached phone. Inspect fresh captures for loading errors, overlays and mismatched captions before committing them. If a capture fails, keep the good images and report which scenes still need a refresh.

## Releasing

The dubna README's "Releases" section explains this. A merge or push to main only merges: it builds and publishes nothing. A release is a release-* tag pushed on main:

```sh
git -C <checkout> fetch -q origin main && tag="release-$(date -u +%Y%m%d-%H%M%S)" && git -C <checkout> tag "$tag" origin/main && git -C <checkout> push origin "$tag"
```

In oganesson and tennessine the tag starts release.yml, which releases main's tip. In dubna it starts site.yml, which publishes the site.

The site's release notes (releases.html and its RSS feeds) come from the browsers' GitHub releases when the site is built, so a browser release shows on the site only after the next publish. When the site lacks a release but nothing in site/ changed, publish main's tip again without a commit or tag: gh workflow run site.yml -R zakius/dubna --ref main, then wait for that run as for a release. Check dubna's site last, after any browser release.

Nothing ships without the tag, so never stop at the push. Every push to a browser's main that changes the shipped browser is followed by a release-* tag, in the same stage or in the chain's release stage. So is every push to dubna's main that changes site/. The climb and the tasks stage are the exceptions: their pushes get no tag, and the release and site stages at the end of the chain release them, so the browsers and the site release once a day. An update still tags at once. Tool-only, docs-only and tests-only pushes (dubna tools, oganesson tools/e2e) need no tag.

After the tag, find its run (gh run list -R zakius/<repo> --workflow release.yml -L 3, the run for your tag) and wait for it with a time limit (gh run watch <id> -R zakius/<repo> --exit-status). If no run starts within a few minutes, check that the tag reached origin (git ls-remote --tags origin "$tag") and start the run by hand (gh workflow run release.yml -R zakius/<repo>). If the run fails, read gh run view <id> --log-failed. If the cause is clear and small, fix it, push and tag again, else report. oganesson's run stops at "Firefox's WebExtensions tests" when a ported test that passed in the dubna submodule's score fails now (`DOWN`): a regression of a push since the last release. The score is then only in the main checkout's `dubna/webextensions/score/oganesson-firefox-tests.json` (uncommitted; the next run's checkout resets it). Fix it if the fix is small. Otherwise, a regression of a climb step or of the tasks batch: revert that step's or issue's commits on main (in each repo it touched), reopen its issue with what broke, and tag again; if the revert doesn't apply cleanly or breaks the steps after it, file the regression as a `climb` step, report, and end `stopped`, without lowering the score. The one exception is a zero-day update, which ships anyway: there, lower the score and file the step. An update's own regression: file a `climb` step for it, commit the lower score to dubna with the reason, move the submodule, and tag again. Tag tennessine only once oganesson's run is past that step, since both browsers ship the same add-on code. After a green oganesson run, commit its score (the main checkout's `work/release-scores/oganesson-firefox-tests.json`) to dubna's main when it differs from the committed one, so the next submodule move compares with it. When the release workflow fails after the push, report it; don't revert the push. Report the tag, the run and its result, and the release's URL.

A repo is released when:

- oganesson or tennessine: main's tip is the commit of the newest `v` release tag (git -C <checkout> describe --tags --match 'v*' origin/main, or gh release list -R zakius/<repo> -L 1).
- dubna's site: no commit since the newest release-* tag touches site/, and site/site.py check lists no release under "Releases not on the published site yet".

To take a release back that is already out, follow `docs/rollback.md`. Only the maintainer decides that.

When publication fails, rerun the same Actions run. Its runner can reuse packages after the acceptance gates only when the main commit, repository, run ID and file hashes match an earlier attempt. The last receipt per platform lives under `~/.local/state/superheavy/` on the trusted runner, outside the build trees. A new tag starts fresh.

## Every platform ships

Each release must carry Linux and Windows for oganesson, and the APK for tennessine.

oganesson's Windows step is continue-on-error, so a green run can still post a release that says "The Windows build failed; this release has the Linux packages only." After every oganesson release run, check the Windows step's log (gh run view <id> -R zakius/oganesson --log: the build runs in the background, and the "Windows packages, to the GitHub release and the site" step prints its log) and the release's assets (gh release view <tag> -R zakius/oganesson --json assets). The only accepted reason for a missing Windows build is that helium-windows doesn't have the tag yet (say so). Any other Windows failure is a build failure to fix in the same stage, usually in windows/container-build.sh or windows/late. The cross build's Linux-hosted tools sometimes need DEPS that only Linux checkouts fetch: see fetch_linux_dep. Fix it, push, tag a release, and wait for a run that publishes Windows.

For tennessine, check that its release has the APK and that the F-Droid repository has it.

A release is complete only when it has every platform.

## Flaky tests

This applies everywhere: updates, tracker tasks, climb steps and release workflow runs. A test that fails once and passes on a rerun is a bug to fix in the same stage, never something to rerun past.

1. Measure it with --repeat 20 (oganesson: ./oganesson.py test --release --repeat 20 <suite.test>, under the builds lock).
2. Run the same against the installed previous release (oganesson: --binary /opt/oganesson/oganesson) to tell a regression from an old flake.
3. Find the cause: instrument the test, and read the kept profile and the browser.log that the harness names (a ported Firefox test's run through `tools/e2e/firefox_tests.py` keeps them with `OGANESSON_E2E_KEEP=1`).
4. When the product is at fault (a race that also hits users, such as lost writes at shutdown), fix the product. When only the test is at fault, fix the test (wait for the final state instead of asserting a snapshot). It is fixed when 20 runs in a row pass.

Meanwhile, rerunning the failed release job (gh run rerun <id> --failed) to get the release out is fine, but never instead of the fix. Make one commit per flake fix. Commits that touch only tools/e2e need no release: push them with the next release, or on their own without a tag. List each flake, its cause and its fix in the report.

## Worktrees and caches

Keep what speeds up later work. Never delete worktrees, their submodule checkouts, the shared work/ trees, build or download caches, docker images, or prepared patch-check trees (work/rebase, work/chromium/src). Delete only true garbage (merged branches, scratch logs). When disk use is above 85%, delete the least valuable thing first, and say so.

Each repo has one standing worktree that every run reuses: `.worktrees/<repo>-update` (not /tmp: a Chromium build doesn't fit there), and `.worktrees/dubna-site` for the site. If it doesn't exist yet, create it once (git worktree add), link the main checkout's build scratch into it (ln -s <main checkout>/work work) so that builds reuse its tree, caches and package history and share its build lock, and keep it afterwards.

Each run: git fetch, check out a new branch from origin/main (git checkout -B), then git submodule update --init (it only moves what changed). If the worktree has uncommitted or unpushed work from an earlier run, don't discard it. Report it and stop for the maintainer, or carry it on if it is the same job. Don't commit in the main checkout.

When the release workflow succeeded with every platform, or once the PR is merged for a stage that doesn't release (tasks, climb), delete only the merged branch, here and on origin (git branch -d <branch> && git push origin --delete <branch>). When a stage stopped before the push, keep the branch, and give its name and the worktree's path in the report.

## Builds to skip

A build costs minutes when it is incremental and one to three hours when it isn't. Build only what the stage needs:

- Windows (`./oganesson.py build --windows`): only the release run builds it, or a stage that fixes a Windows bug. No other stage builds it as a check: a Windows failure shows in the release run and is fixed there ("Every platform ships").
- oganesson: always `build --release`, never `build --dev`: the dev build is in out/Default, which nothing ships or tests and which no other stage keeps up to date, so it recompiles everything (112 minutes on 2026-12-22, for a change that took 3 minutes with `--release`).
- tennessine: one APK per batch, once the batch's code is final: x64 (`build x64`) when the batch needs an emulator test, else arm64. The release run builds both.
- One build per browser for the whole batch. Collect the fixes that the tests ask for, and build once for all of them.
- A change to tests, tools or docs alone needs no build.
- Never kill a build or a prepare to restart it, except for a security run or a hung job.

## While a thread measures performance

A build or test beside a benchmark skews its numbers. So while another T3 thread works on performance (benchmarks, profiling, timing, memory or size), every stage goes on with its reading, coding and reviews, an update too, but starts no build, test, corpus run or release tag (a tag builds on this machine). Any other thread is no reason to wait: browser builds queue on the builds lock, and containers share a memory budget.

Before each of those jobs, list the active threads (t3_thread_list, allProjects true, statuses running, starting, preparing, queued, waiting), leaving out this thread and its subagents. Judge each by its title, and by its latest messages when the title doesn't settle it. A thread that waits for an answer from the user (`waitingForInput`) measures nothing, so it doesn't count. A job that already runs when such a thread starts is left to finish.

First write all the code of the batch, and give the reviewer what can be reviewed without a build. With usage headroom (tools/usage_pace.py prints `headroom: yes` first), then go on coding: tasks takes another batch onto the same branch, and the climb takes the next steps, each on its climb-<repo>-<N> branch. List the threads again after each issue or step. When no clear work is left, wait as "Long jobs" says, and list them after each call. A climb also looks for `work/security-pending`, as always. When the threads are done, build and test as usual: nothing reaches main untested because of the wait. At the deadline, tasks and climb push what is still untested to its branch, with a comment on each issue that names the branch, and name the threads in the end line. The next run carries it on. The release waits on past the deadline.

## Long jobs

Run long jobs detached, with the EXIT line written inside the detached shell (an echo after setsid runs at once, because setsid forks):

```sh
setsid nohup sh -c '<commands>; echo "EXIT $?"' > LOG 2>&1 < /dev/null &
```

Logs go in the main checkout's work/. Wait for the EXIT line, or on the job's PID, with a time limit (12 hours per build).

Wait in this turn, in Bash calls of at most 10 minutes (`timeout 590 …`), for a release run on GitHub too. Never end the turn while a job or run of yours goes on, and don't use a background wait: the next queued run starts when your turn ends, takes the stage for dead, and starts another one beside it. This overrides the global rule that a top-level session waits in the background.

Before calling a build or test failure real, read uptime. At a load above 8, it counts only if a rerun at low load also fails.

Builds may run at any hour, and a chain carries on to the end whenever it started, even when started by hand during the day. While the screen is unlocked, the system gives builds fewer CPUs (die 1); while it is locked or off, all but core 0. Slower builds are no reason to pause or wait. The CPU limits come from the system (docker-cpus-by-screen.service sets docker.slice and the user manager's user.slice), not the scripts: don't add any. oganesson's browser tests run in that user.slice, so they get the builds' CPUs and a memory budget the size of theirs (40G, at most 44G): a script that imports its tools/e2e/harness.py moves into a scope there (tools/e2e/build_slice.py). The two budgets together are more than the machine's memory, so a test run beside a build takes the builds lock (firefox_tests.py and corpus.py take it themselves: never wrap them in flock).

## Doing an update

The update stages follow this, together with their own prompts.

- Rule 3 (zero-day) takes the upstream's first release with the fix, even into a new milestone. If the upstream has no such release, bump the browser's Chromium version ourselves and fix the upstream patches that fail. Those fixes stay ours until the upstream catches up.
- Rule 2 (milestone): dubna/milestone.txt moves with both browsers. Commit and push it in dubna, and move the dubna submodule in each browser. Before you fix any patch, read the open `next-milestone` issues for the new milestone in dubna and oganesson (gh issue list -R zakius/<repo> --label next-milestone). Apply their fixes first. Close each one with the commit that carries its fix ("Fixes"), or, when the update fitted the patch another way, with a comment that says how.

What needs fixing:

- A patch that doesn't apply with zero fuzz. When a shared dubna patch fails, report that first: it is the case the rule 1 experiment watches for. Never edit an upstream's own patches, only ours, or drop theirs if nothing builds on it.
- A drop that no longer matches its patch, or now catches a patch it wasn't meant for: fix the drop line.
- A new upstream patch that adds or removes a user-visible feature, changes a default, or touches something we drop or override: carry it as the upstream ships it, and list it for review.
- A build or test failure: fix it as a separate commit if the cause is clear and the fix is small. Otherwise stop, don't push, and leave it for the maintainer. Fix a flaky test as "Flaky tests" says.
- Firefox add-ons (dubna `webextensions/README.md`, "Keeping what works"): every oganesson update runs the ported Firefox tests (`tools/e2e/firefox_tests.py`, a few minutes) after its build. Only an update to a new Chromium milestone runs the full corpus too (oganesson `tools/e2e/corpus.py`); when a zero-day forces that move, the corpus runs after the release. An add-on that drops a level, or a Firefox test that passed and fails now (`DOWN`, exit 3), doesn't hold the update back: fix it if the fix is small, otherwise file a `climb` step for the regression. Run them with `--dubna` set to a dubna worktree at origin/main, so they compare with the newest score. A `DOWN` that the update didn't cause (the test fails on main's build before the update too) is a climb regression: handle it as "Releasing" says, and lower the score for it only on a zero-day. Commit the new scores to dubna before the release tag, and move oganesson's dubna submodule to that commit: the release run runs all the ported Firefox tests again, and stops on a test that passed in the submodule's score and fails now.
- Chromium's extension API tests (oganesson `tools/e2e/chromium_tests.py`): dubna's `webextensions/chromium-tests.json` is the baseline of one Chromium version, and the release run stops while oganesson builds another. An oganesson update that moves Chromium runs `chromium_tests.py --baseline`, with HELIUM_BINARY set to stock Helium of the new release (the helium-linux release that `linux/helium-linux` pins), then the check without `--baseline`. Commit the new baseline to dubna with the scores, before the release tag.

Commit messages follow the repo's own: the version, the policy rule that let it in, whether every patch applies, the fixes made, and anything new upstream worth a line. The PR's branch holds main's tip: if main moved, rebase onto it ("Landing through a pull request"). Land the tree you built and tested as it is: the release then finds the tree prepared and the build done, since oganesson compares the inputs, and compiles nothing again. tennessine takes its versionCode from the commit's time, so its release of the merge commit gets a new versionCode and rebuilds only what depends on it.

## Candidate builds

When the daily report says `waiting:`, the upstream ahead may already have the exact Chromium version the release will use. At the end of the chain's first `tasks` stage, when the batch is empty, no `finding release` is open (a warm-up must not hold the day's release back) and a climb can run, check the `finding info:` line for the leading product's next-milestone tag. Prepare that tag before returning to the router. Only do this with spare usage headroom, idle build capacity, at least 20% space free, no other active work and no pending security run. Skip a tag already warmed. If a release or security update needs the machine, stop the candidate job as for a climb. This is speculative work and never satisfies a release gate.

For this optional work, use a standing `.worktrees/<product>-candidate` from origin/main with its **own** work directory. Follow the ordinary upstream pin and patch checks including the next-milestone issues. Save proposed fixes as a diff in the candidate work directory for the update, without leaving unpushed commits that would block the tasks stage. Never publish, tag, change main or move the shared milestone in this stage. Never warm Windows ("Builds to skip"). Do not warm raw Chromium betas or unreviewed pull requests.

Use the main dubna checkout's `tools/candidate.py` from the candidate checkout. Start detached as in “Long jobs”, one target at a time. The tool takes the builds lock itself, seeds the build directory once by reflink, then uses the normal release flags and profile pins. Android warms both architectures. The result is a cache only. Include the diff path, pin and successful targets in the tasks report. A candidate failure does not change the batch result.

```sh
python3 ~/dev/superheavy/dubna/tools/candidate.py warm android ~/dev/superheavy/tennessine
# Desktop uses linux, with ~/dev/superheavy/oganesson.
```

On an actual milestone update, review the candidate fixes against the final pins. **Before the first build**, from the normal update worktree after moving Helium, adopt each matching completed target once. This exchanges only build directories, preserving the previous tree in the candidate checkout. If unavailable, busy or mismatched, continue normally. Run every normal build, test and publication step on the final revision. Never publish a candidate package directly.

```sh
python3 ~/dev/superheavy/dubna/tools/candidate.py adopt android ~/dev/superheavy/.worktrees/tennessine-candidate
```

## Next milestone

The `next-milestone` stage gets our patches ready for the next Chromium milestone while it is still in beta, so the milestone update has less to fix on the day. When Chromium's Linux beta is on the milestone after milestone.txt's, tools/upstream_status.py prints a `next:` line. The router then starts the stage at most once a week, on a night with no update stage. It has no task of its own: the update-oganesson task runs it when its start line is `start next-milestone <beta>` (stage-webhooks.tsv gives `next-milestone` that task's URL). Its end line is `end next-milestone …`.

What it checks: oganesson's series, with dubna's shared patches in it, applied to the beta's Chromium. Helium's and helium-linux's patches are still those of the current milestone, so some of them fail on the beta. The check applies them with fuzz 2, which puts most of their hunks about where the upstream's rebase will. The ones that still fail are listed apart (`UPSTREAM`) and not counted. Also run `./tennessine.py check --chromium-version <beta> work/beta` in the isolated tennessine candidate checkout. Its zero-fuzz report includes Helium failures. Treat dependent failures as provisional and apply steps 3–4 to confirmed Android patch breaks in zakius/tennessine. The beta check compiles nothing. See “Candidate builds” for later upstream releases.

Each check run fetches the files from googlesource again, which takes about 20 minutes, so make as few runs as you can.

1. Work in `.worktrees/oganesson-next`. It is a standing worktree with a work/ of its own. Never link it to the main checkout's work/: the check assembles work/helium-tree for its checkout's Helium, and the main checkout's one belongs to the builds. Discard any patch edits an earlier run left (git checkout -- . in the worktree and in its dubna submodule), then git fetch, check out next-<N> from origin/main (N is the beta's milestone), and git submodule update --init.
2. ./oganesson.py check-patches --chromium-version <beta> --keep work/next. Run it detached, as "Long jobs" says. It exits 1 whenever one of our patches fails, which is the usual result: the run itself failed only when its log has no `Linux:` and `Windows:` summary lines. `FAILED` lines are our patches. A patch's "an upstream patch failed in these files too" line names the files whose hunks depend on how the upstream rebases its patch.
3. For each failed hunk of ours in a file that isn't on such a line, find the Chromium change that breaks it. Fix only those hunks. List the others in the issue and prepare nothing for them: the upstream's rebase decides their context, and the milestone update fits them. work/next/src is patched, so take the beta's own file from its Git (git -C work/next/src show HEAD:<path>, or git -C work/next/src/<dependency> for a file in v8, skia and the other dependency folders). Take the current milestone's from googlesource (curl -s https://chromium.googlesource.com/chromium/src/+/refs/tags/<version>/<path>?format=TEXT | base64 -d, or the dependency's own repo at the commit the current DEPS names), and diff the two.
   a. If an anchor exists that both versions have, rewrite the hunk on it, so that the patch applies to both. Keep three lines of context on each side, all of them in both versions: `tools/regen.py` puts three back at the next refresh, so a hunk cut to fewer fails again. This fix can ship now.
   b. If no anchor fits both, write the hunk for the beta. It waits for the milestone.
   Make all the rewrites first, then check them in one pair of runs, started together: the check with --chromium-version and --keep work/next-fixed, and the check without it and with --keep work/current. Each 3a patch must apply in both, and each 3b patch in the first.
4. Keep up to two issues per failing patch, in the repo that holds the patch (zakius/dubna for dubna/patches, zakius/oganesson for its own), each with the label `next-milestone` and a size label. Look for the open ones first (gh issue list -R <repo> --label next-milestone --search "Chromium <N>: <patch file>"), and edit their bodies instead of filing more. Each body gives the beta version you checked, the failing hunks, and the Chromium change that breaks them.
   - The 3a hunks go in "Chromium <N>: <patch file>, a fix for both milestones", with the rewritten hunks. The tasks stage takes it like any other issue: it builds, tests and ships the fix.
   - Every other failing hunk (3b, and the ones that wait on the upstream's rebase) goes in "Chromium <N>: <patch file> fails on the beta". Start its body with "**Blocked until Chromium <N>.**" and add the label `blocked`. Give the beta's hunk for each 3b hunk, and say which hunks wait on the upstream. The milestone update reads it and closes it ("Doing an update"). If the update misses one, the tasks stage unblocks it once milestone.txt reaches N.
   Close an open `next-milestone` issue for milestone N whose hunks now apply to the beta, with a comment that says which beta you checked.
5. When the issues are written, discard the patch edits (git checkout -- . in the worktree and in its dubna submodule): the fixes live in the issues, and the next run starts clean. The stage builds nothing, takes no builds lock and pushes nothing. Report each failing patch, its cause and its issue. The result is `landed` if you filed, changed or closed an issue, `nothing` if every patch of ours applies to the beta, and `stopped` if a check run failed (step 2).

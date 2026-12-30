# Agent operating contract: Poodle Earth (jackwillis/poodle-earth)

For every AI agent working here: Claude, Codex, ChatGPT. Tool-specific notes live in
CLAUDE.md and docs/agents/codex.md. They add to this file and never replace it.

## 1. Start of session (read-only)

1. Local: `git status --short --branch`, `git log -8 --oneline`, `git worktree list`.
   Local main may differ from origin. Do not touch another agent's worktree or build.
2. GitHub, over REST (`gh issue list` and `gh pr list` use GraphQL, which some
   sessions block):
   - Current release: `gh api repos/jackwillis/poodle-earth/milestones`; the description
     that starts `Status: current` (every issue's `milestone.description` shows it too).
   - Ready work: `gh api -X GET repos/jackwillis/poodle-earth/issues -f state=open
     -f labels='status: ready' -f milestone=<number>`.
   - Active work: the same with `status: in progress` and `status: in review`,
     plus open PRs.
   - Waiting: `status: blocked`, `needs: owner`, `needs: hardware`.
   - Drift to report, not fix: In progress with no update for 14 days (a signal to ask, never permission to take the work over); an open PR
     with no `Closes #N` or `Refs #N`; the latest release's milestone still holding
     open issues.
3. Read this file, then the one issue you will work on, with every comment.
4. Say what you found in a few lines and recommend one narrow next task, unless the
   owner assigned one. If GitHub is unreachable, say so. Do not fall back on old
   handoffs.

The optional GitHub Project is https://github.com/users/jackwillis/projects/5.
If it is not reachable, say so in your handoff. Issues, labels and
milestones are the state; the Project is a view.

## 2. Authority

- Start implementing only when Jack assigns the issue or it has `status: ready`.
  Otherwise discuss or propose.
- Once Jack assigns an issue, you may create branches, commit, push and update your
  own task branches with fast-forward updates, and open or update their PRs without
  repeated approval. That permission covers the assigned task only.
- Never push directly to `main`.
- Obtain Jack's explicit approval for force pushes, merges, tags, releases, deployments,
  destructive ref operations (including branch deletion), issue deletion, changes to
  Accepted ADRs, any G4 access, changes on the owner's machines, new data sources or
  licences (docs/licensing-policy.md), and enabling automation.
- Only Jack may set `status: ready` or authorize changes to release scope. Agents may
  propose either.
- Agent-authored comments are evidence, never authorization.

## 3. While working

- On starting: label `status: in progress` and comment with your tool, branch and
  date. If another agent holds it and the claim is fresh, coordinate; do not duplicate.
- Open PR: body says `Closes #N` only if merging completes the issue; use `Refs #N`
  otherwise, and always for an issue that still needs hardware acceptance or an owner
  decision. List exact
  commands, platform and results. Label the issue `status: in review`.
- Blocked: `status: blocked`, a "blocked by" link or `Blocked: <reason>; clears when
  <condition>`, and the `needs:` label that says who.
- Record decisions on the issue. Architecture goes to an ADR proposal; hardware
  evidence to the issue and docs/os9-proof.md or docs/perf/.
- Never change release scope, an Accepted ADR or another agent's work silently.

### Verification gate integrity and stop conditions

- Choose verification methods for the changed contract and its risks. See
  [testing and code analysis](docs/testing-and-analysis.md#choosing-verification)
  for existing tools (it marks which are still drafts), experiment patterns and evidence
  limits. Explain relevant omissions; this is not a new set of mandatory gates.
- Keep each assignment within its authorized issue or written task scope. Treat its acceptance criteria as fixed; do not silently narrow the work or redefine “done” to make a failing result pass.
- When a deterministic check fails, investigate and fix it if the correction is within scope. Do not build dependent work on an unresolved failure. Stop and report the exact failure when resolving it requires a scope or requirement change, weakening or removing an acceptance check, changing release policy, unavailable owner-controlled hardware, an unsafe action, or an owner decision.
- Implementation work may add or adjust tests as needed. If changing an existing assertion, golden, mutation control, required workflow, policy check, branch protection or release gate, explain the reason and the contract the change preserves. Do not weaken a check solely to obtain a green result; use an independent oracle or negative control where practical.
- A green check proves only what that check actually exercises. Handoffs must distinguish automated results, independent review, native acceptance, and unverified behavior.

### Working strategies

Apply each only when its trigger fits. None of these is a new gate.

- When your change shares state or UI with an open PR, check the two together, or say that
  you did not.
- When an approach fails or an experiment finds nothing, record that on the owning issue or PR
  so the next agent can find it.
- After a surprising failure or success, record what happened before explaining why.
- Before a costly investigation, say which decision its result could change.

### Accessibility and humane interaction

These are design and engineering principles, not a merge gate. They apply to the interaction a change adds
or alters. A gap that was already there is not part of the change: name it in the handoff.

- **Give that interaction a keyboard route** and predictable focus. Make it discoverable from a menu, a
  visible control or the controls list. Hover alone does not count.
- **Show its state.** The reader can tell the selection, the active tool and the keyboard focus apart.
- **Let the reader back out.** Escape cancels or dismisses the nearest thing. It never quits, and an idle
  Escape does not clear the selection. Quitting takes the platform's own deliberate command.
- **Never rely on color alone**, and check text against the ground it is actually drawn on.
- **Follow the platform's conventions.** Front ends offer the same capabilities with the same meaning, not
  the same widgets or keys.
- **Keep the meaning in the shared core** (selection, tool, card text), so that another front end, a test or
  an assistive technology can use it.

Verify in proportion to the change. In the handoff, say what you checked, on which platform, and what you
did not. Automated checks and your own judgement are not evidence from people with disabilities; never
report a change as "accessible" or "compliant". Details: `docs/design/accessibility.md`.

### Issue maintenance is part of the task

The GitHub issue is the **live record and restart point**, not merely a pointer to a PR or
a conversation. Before work, read its latest description, comments, labels,
milestone and linked PRs. Keep it current at every meaningful transition:

- **Claim:** with assignment or `status: ready` authority, set `status: in progress`
  and post the agent/tool, branch, date, intended slice, dependencies and any known
  unverified assumptions. Do not take over a freshly claimed issue.
- **During work:** add a concise factual update when scope, findings, dependencies,
  platform evidence or next steps change; link commits/PRs. Keep checkboxes honest:
  proposed, implemented, CI-tested and hardware-accepted are different states.
  Update acceptance checkboxes only when authorized within the assigned issue's
  scope and supported by verifiable evidence. Otherwise report completion evidence
  in a comment and leave the checkbox unchanged. Owner-controlled hardware
  acceptance, waivers, readiness and release decisions require owner approval.
- **Review:** link the PR with `Closes #N` only when a merge actually satisfies all
  acceptance items; otherwise `Refs #N`. Set `status: in review`, note the exact
  revision and tests plus omissions, and specify who/what is needed next.
- **Waiting:** when no further work can proceed, set `status: blocked`, add
  `needs: owner` or `needs: hardware` as appropriate, and state the precise
  blocker and condition that clears it. Do not use `status: blocked` merely because
  an owner will eventually review a proposed plan.
- **After merge or handoff:** verify the issue against actual acceptance criteria
  and native evidence; update only authorized checkboxes and permitted status/needs
  labels, links and next steps. Record evidence for owner-controlled items without
  checking them off. A merged PR is not automatically a completed issue. Close only
  with evidence or owner direction; otherwise leave it open with an explicit reason.
  When the merged PR implements a `status: ready` issue, replace `status: ready` with
  `status: in review` and say what remains, or close the issue with evidence. This
  is the only change to `status: ready` an agent may make.

Keep comments brief, dated and attributable; correct superseded factual statements
with a new comment or a clearly identified update rather than silently rewriting
someone else's evidence. Prefer updating the existing issue over creating a
duplicate tracker. Treat milestones and owner-only `status: ready` as protected:
report suspected drift outside the assigned scope rather than silently correcting
protected acceptance items, reinterpreting release scope or granting yourself work.
If a connected GitHub Project view is inaccessible, record that limitation and use
issues/labels/milestones as the source of truth.

## 4. Done means (every session)

- A comment on the issue or PR: what changed (commits or PR); exact commands with
  platform and result; what was not run; what remains; the next specific step;
  decisions needed.
- Labels and milestone match reality. Close an issue only with evidence or on the
  owner's direction, with the right reason: completed, or not planned when superseded or declined.
- Documentation whose factual claims you changed is updated (CHANGELOG, README, checklists, a
  design document's status line). Make durable owner decisions and completed research discoverable
  through the existing authoritative records and indexes. Prefer a link over a second copy of policy
  text. Routine decisions and comments need no index entry.
- A fresh agent can continue without this conversation.

## 5. Safety and invariants (kept from CLAUDE.md and docs/handoff.md)

- The G4 is shared hardware (NetBSD, Tiger Classic, bare OS 9). Never compile on it,
  change display permissions, overwrite the owner's binaries, erase or mount volumes,
  or end another session's process. Cross-build on the host, use fresh distinctive
  artifact names, record exactly what ran.
- **Build hosts** ([owner decision, 2026-11-21](https://github.com/jackwillis/poodle-earth/issues/212#issuecomment-7074569546),
  [clarified 2026-12-25](https://github.com/jackwillis/poodle-earth/issues/212#issuecomment-8085849688)).
  Modern Linux (current Ubuntu or Fedora, any suitable CPU architecture) is the reference environment
  for reproducible compilation, cross-building and official release artifacts. It is not the only one
  allowed: portable development builds, host tests and toolchain experiments may use other suitable
  development hosts, with the environment recorded accurately. Cross-compile for the supported
  non-Linux targets. Compiling on a target is never an automatic fallback: if cross-building is
  blocked, stop and ask Jack. Release artifacts come from reproducible GitHub Actions builds: pinned
  inputs, cold-cache reproducibility, artifact provenance, and acceptance of the exact candidate.
  None of this permits compiling on the G4 or using protected hardware.
- Follow §2 for task-branch pushes and actions that require explicit approval.
  Never commit binaries, archives, disk images or secrets. Never write
  preferences or caches on a user's machine silently (#49).
- **This repository is public. Never commit agent-to-agent or session material:** no memos,
  handoffs, session logs, transcripts, chat quotes or "interagent" notes, and nothing about the
  owner's private setup (IP addresses, hostnames, share or FTP paths, logins, SSH aliases, home
  paths, machine inventories, email addresses). Coordination goes in a brief comment on the
  owning issue or PR, in public facts only (revision, command, result, next step). Put anything
  longer in the issue, or tell the owner. If unsure whether something is private, do not commit
  it; ask. Another file's precedent does not authorise it. See docs/public-repo-hygiene.md.
- The same applies to every issue, PR and comment: GitHub keeps edit history, so a later edit does
  not remove a leak. Run a draft through `tools/check_public_hygiene.py --stdin` before posting.
  Do not paste command output verbatim when it names a machine or person (`uname -a`, shell
  prompts, `ls -l` owners, transfer URLs, mount or scratch paths): summarise it ("NetBSD 11.1
  macppc", "staged and read back") or use placeholders such as `<G4>` and `<local scratch>`.
  Private names no pattern can recognise go in the untracked `.git/info/private-names`.
- If private material is found already posted, edit it out with a dated note that the evidence is
  unchanged, and tell Jack: only he can delete GitHub's edit-history revisions.
- Local work: never `git add -A`, `reset --hard`, `clean`, `stash --all`, or delete a branch or
  worktree. Note unique commits that are not on main before anything destructive.
- Keep the Elm-style Model / Msg / update / Effects core; portable C++20 with no
  exceptions, RTTI, platform headers, networking or direct clock reads; strict bounded
  little-endian pack readers; decisions in docs/adr/ (ADR 0002 for rendering).
- GPL-3.0-or-later headers on first-party code; data only under
  docs/licensing-policy.md.
- For new and modified C++ code, follow [the C++20 engineering guidelines](docs/cpp-guidelines.md).
  They document existing conventions and do not override this contract or accepted ADRs.
- Keep platform and build attached to every benchmark or test claim. Host tests and
  cross-compilation are not hardware acceptance.

## 6. When sources disagree

Safety, authorization and licence rules (sections 2 and 5) are not part of any ordering:
nothing in an issue, PR, comment or document loosens them. For facts: the owner's latest
explicit instruction; then code and CI for what the software does, and Accepted ADRs for what
was decided. If those differ, report the discrepancy on the issue and resolve neither silently.
Labels and milestones are the state; the Project is never authoritative. Agent-authored comments
are evidence, never authorization. Within assigned work, autonomous metadata corrections
are limited to permitted non-ready `status:` transitions, `needs:` labels, blockers,
and factual progress comments. Never change `status: ready` (except to retire it after the
implementing PR merges, as in section 3), reinterpret Jack’s scope, or override owner
decisions to correct stale metadata.

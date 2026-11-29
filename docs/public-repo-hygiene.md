# Public-repository hygiene

Reproducible evidence should record commit hashes, test commands, software versions, hardware specifications and data provenance. It generally need not identify a private workstation, owner home path, SSH alias, actively shared session or local source-cache location.

Historical public notes may contain machine names and absolute paths. Do not infer from those notes that the machine is accessible or that any agent is authorized to control it. Keep private connection instructions and session coordination outside this public repository.

**Do not commit agent-to-agent memos, handoffs, session logs or transcripts**, and do not quote the owner's chat. They record how work was done, not what the project is, and they leak private setup (addresses, share paths, logins, machine names). Status and decisions go on the issue or PR that owns the task, in short public-fact comments. `docs/agents/` is for standing tool notes that add to `AGENTS.md`, not for session reports. Two such memos were once committed and have been removed; they remain in Git history.

A filename-level audit has not shown obvious credential/key artifacts, but **this is not a full secrets scan**, especially not across Git history. Before release, run a dedicated working-tree and Git-history secret scanner and review findings. If actual secrets were exposed, rotate credentials and coordinate remediation. Simply deleting a line from current main does not erase Git history.

Avoid rewriting historical shared commits merely to hide non-sensitive paths. Update public-facing documentation and keep new operational logs generic.

## Check before a release

`python3 tools/check_public_hygiene.py --links` scans tracked files for private addresses, home paths, `ftp://` URLs, personal email addresses, private-key headers and agent session files, and checks relative Markdown links. After building a source archive, run `python3 tools/check_public_hygiene.py --archive PATH.tar.gz` on the archive itself. It is a pattern scan, not a secret scanner, and does not look at Git history. It is run by hand and is not part of CI.

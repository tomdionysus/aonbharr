# Aonbharr - Completed Work

The record, newest first. `ACTIVE.md` is the plan.

## 2026-12-06: repository set up, specification and plan drafted

Handoff. The coordinator (Lir Development Cluster session) relayed Tom's
direction of 2026-12-06: "The discussion for the HTTP/S and CDN - write that
into a spec doucument at ~/devroot/aonbharr - contact the aonbharr agent and
direct it to begin spec and plan properly". Its draft was the starting point.

- Repository set up to `CLAUDE-STYLE-2026.md`, stack dialect, GPLv3:
  `CLAUDE.md`, `LICENSE`, `.clang-format`, `.gitignore`, `TODO/ACTIVE.md`,
  `TODO/COMPLETED.md`, `docs/principles-and-laws.md` (the four laws and five
  disciplines restated for a file server, the stack's numbering kept).
  `git init` on `develop`; nothing committed (Tom's word needed).
- basemind initialised: `basemind.toml`, the rules block in
  `CLAUDE.local.md`.
- The draft's claims checked against the sibling trees at named revisions
  (read with `git show`, no working tree touched); corrections are in the
  specification's section 3.
- `TODO/2026-12-06-spec.md` rewritten from the draft as the specification;
  `TODO/ACTIVE.md` holds the phased plan with gates;
  `TODO/2026-12-06-requests.md` the asks of each project.
- Tom decided the four open questions, each as recommended (scope and
  rank, edges in a roster role that does not vote, HTTP/2 through nghttp2
  in Dannan, conditional uploads 501 until Dagda's G3); recorded in
  `ACTIVE.md`, "Decisions", and the specification's section 9.
- Requests sent as plan items to Dannan, Dagda and Manannan; Macha and
  Ilmarinen told of their code moving down; Lugh's asks passed through the
  coordinator, which was told the specification and plan are drafted.
- No code, no build, no test count yet.

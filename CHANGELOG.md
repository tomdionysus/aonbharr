# Changelog

## Unreleased

Changed:

- **A new tenant's uploads are `replicated` by default, not `durable`.** An upload is acknowledged once a majority of
  the members that keep the file have it on disk, members that are away counted, so it survives the loss of any one of
  them. `durable` waited as well for every member still counted as live, and so refused uploads with 503 from the moment
  a member stopped until the cluster counted it as gone. A tenant that wants it asks for it with `tenant.durability`. A
  tenant that is already stored keeps the durability it has.

Added:

- `set-tenant` changes a tenant's host names, its bounds and its index file, and `add-tenant` takes the index file.
- `tenant.durability` (`--tenant-durability`) for `add-tenant` and `set-tenant`: `persisted`, `replicated` or
  `durable`. At `persisted` an upload's content is enough once one member has it on disk; its path is still
  committed by a majority.
- An upload stored by fewer members than are to hold it says so: the header `Tir-Spread: held=<n>, sought=<m>` and
  `"spread": {"held", "sought"}` in the body. It is a 200 or 201 all the same, and the log names the members.

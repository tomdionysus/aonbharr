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
- `tenant.durability` (`--tenant-durability`) for `add-tenant` and `set-tenant`: `replicated` or `durable`.
- The answer to an upload carries `write.held`, how many disks hold the file when it is acknowledged.

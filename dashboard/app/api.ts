//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The dashboard's client: one method for each thing the screens ask of the operations API, in the
// common shape of every Tir service's admin API (whoami, cluster and node alike everywhere, lists
// as pages of `{items, next}` by `?cursor=&limit=`, errors on Lugh's code table). The stand-in
// (standin/) answers it until aonbharrd does. A tenant is a merged object: a change goes with the ETag
// it was read at as If-Held, which refuses it where the node that answers holds another version, and
// which cannot say that nobody changed it elsewhere.

import { ApiClient, type ListQuery, listParams, noQuery, type Page, type Versioned } from "tir-admin-ui";

export const read_scope = "aonbharr:read";
export const admin_scope = "aonbharr:admin";

// The common resources, as ../tir-admin/docs/admin-api.md gives them: who is asking, the members of
// the agreed roster (bounded by design, so answered whole), and the node that answered.
export type Whoami = { subject: string; name: string | null; scopes: string[] };

export type Member = { id: string; address: string; state: "up" | "down" | "joining" | "leaving"; version: string };
export type Cluster = { id: string; items: Member[]; next: string | null };

export type Check = { name: string; ok: boolean; detail: string | null };
export type Node = { id: string; version: string; uptime_s: number; checks: Check[] };

// The security headers a single-page app needs, each with its own field; a tenant may set other
// names too, less those HTTP answers for. Names are lower case, as the record keeps them.
export const security_headers = [
	"content-security-policy",
	"content-security-policy-report-only",
	"x-content-type-options",
	"referrer-policy",
	"permissions-policy",
	"x-frame-options",
	"strict-transport-security",
	"cross-origin-opener-policy",
	"cross-origin-embedder-policy",
	"cross-origin-resource-policy",
] as const;

export type UploadKey = { id: string; scope: string };

// What can be changed of a tenant; its keys are given and taken by their own requests.
export type TenantSettings = {
	name: string;
	hosts: string[];
	durability: "persisted" | "replicated" | "durable";
	entries_max: number;
	upload_max: number;
	cache: string;
	index: string;
	fallback: string;
	fallback_except: string[];
	headers: Record<string, string>;
};

// Where a tenant's claim on its name or on a host stands: a host is served once it is confirmed.
export type ClaimState = "confirmed" | "waiting" | "taken by another";
export type Claims = { name: ClaimState; hosts: Record<string, ClaimState> };

export type Tenant = TenantSettings & { id: string; upload_keys: UploadKey[]; claims: Claims };

// A tenant the node that answered cannot read whole: it can be ended, and not changed.
export type UnreadableTenant = { id: string; unreadable: string };
export type HeldTenant = Tenant | UnreadableTenant;

export const readable = (tenant: HeldTenant): tenant is Tenant => !("unreadable" in tenant);

export const not_held = "aonbharr.not_held";

export type Version = { stamp: string; node: string };

// A directory's path ends with / and is all it has; a file has a version.
export type PathItem = {
	path: string;
	version?: Version;
	length?: number;
	sha256?: string;
	media_type?: string;
	modified?: number;
	access?: "everyone" | "authorised";
	principal?: string;
	unreadable?: string;
};

// A page of a list; the API cuts a limit above its ceiling (at most 1000) to it.
export const page_limit = 100;

const tenant_path = (id: string) => `/api/v1/tenants/${encodeURIComponent(id)}`;

// One that cannot be read whole has no ETag to guard it by.
const guard = (etag: string) => (etag === "" ? undefined : { held: etag });

function paged(path: string, cursor: string | undefined, more: Record<string, string> = {}) {
	const query = new URLSearchParams({ ...more, limit: String(page_limit) });
	if (cursor !== undefined) query.set("cursor", cursor);
	return `${path}?${query}`;
}

export class AonbharrApi extends ApiClient {
	whoami = async () => (await this.send<Whoami>("GET", "/api/v1/whoami")).value;
	cluster = async () => (await this.send<Cluster>("GET", "/api/v1/cluster")).value;
	node = async () => (await this.send<Node>("GET", "/api/v1/node")).value;
	// The service orders, filters and searches the whole list; a cursor goes only with the query it was given for.
	tenants = (cursor: string | undefined, query: ListQuery = noQuery, signal?: AbortSignal) =>
		this.read<Page<HeldTenant>>(paged("/api/v1/tenants", cursor, Object.fromEntries(new URLSearchParams(listParams(query)))), signal);
	tenant = (id: string): Promise<Versioned<HeldTenant>> => this.send<HeldTenant>("GET", tenant_path(id));
	add_tenant = (settings: TenantSettings) => this.change<Tenant>("POST", "/api/v1/tenants", settings);
	change_tenant = (id: string, settings: TenantSettings, etag: string) => this.change<Tenant>("PUT", tenant_path(id), settings, guard(etag));
	end_tenant = (id: string, etag: string) => this.change("DELETE", tenant_path(id), undefined, guard(etag));

	paths = async (tenant: string, under: string, cursor: string | undefined) =>
		(await this.send<Page<PathItem>>("GET", paged(`${tenant_path(tenant)}/paths`, cursor, { under }))).value;
}

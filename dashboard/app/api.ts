//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The dashboard's client: one method for each thing the screens ask of the operations API, in the
// common shape of every Tir service's admin API (whoami, cluster and node alike everywhere, lists
// as pages of `{items, next}` by `?cursor=&limit=`, errors on Lugh's code table). The stand-in
// (standin.ts) answers it until aonbharrd does. A tenant is changed only with the ETag it was read
// with, so a change made meanwhile by another is refused, not overwritten.

import { ApiClient, type Page, type Versioned } from "tir-admin-ui";

export const read_scope = "aonbharr:read";
export const admin_scope = "aonbharr:admin";

// The common resources, as ../tir-admin/docs/admin-api.md gives them: who is asking, the members of
// the agreed roster (bounded by design, so answered whole), and the node that answered.
export type Whoami = { subject: string; name: string | null; scopes: string[] };

export type Member = { id: string; address: string; state: "up" | "down" | "joining" | "leaving"; version: string };
export type Cluster = { id: string; items: Member[]; next: string | null };

export type Check = { name: string; ok: boolean; detail: string | null };
export type Node = { id: string; version: string; uptime_s: number; checks: Check[] };

// The headers a tenant may set, and no others: the record gives each a code.
export const security_headers = [
	"Content-Security-Policy",
	"Content-Security-Policy-Report-Only",
	"X-Content-Type-Options",
	"Referrer-Policy",
	"Permissions-Policy",
	"X-Frame-Options",
	"Strict-Transport-Security",
	"Cross-Origin-Opener-Policy",
	"Cross-Origin-Embedder-Policy",
	"Cross-Origin-Resource-Policy",
] as const;

export type UploadKey = { id: string; scope: string };

// What can be changed of a tenant; its keys are given and taken by their own requests.
export type TenantSettings = {
	hosts: string[];
	durability: "replicated" | "durable";
	entries_max: number;
	upload_max: number;
	cache: string;
	index: string;
	fallback: string;
	fallback_except: string[];
	headers: Record<string, string>;
};

export type Tenant = TenantSettings & { id: string; upload_keys: UploadKey[] };

export type Version = { stamp: string; node: string };

export type PathItem = {
	path: string;
	version: Version;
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

function paged(path: string, cursor: string | undefined, more: Record<string, string> = {}) {
	const query = new URLSearchParams({ ...more, limit: String(page_limit) });
	if (cursor !== undefined) query.set("cursor", cursor);
	return `${path}?${query}`;
}

export class AonbharrApi extends ApiClient {
	whoami = async () => (await this.send<Whoami>("GET", "/api/v1/whoami")).value;
	cluster = async () => (await this.send<Cluster>("GET", "/api/v1/cluster")).value;
	node = async () => (await this.send<Node>("GET", "/api/v1/node")).value;
	tenants = async (cursor: string | undefined) => (await this.send<Page<Tenant>>("GET", paged("/api/v1/tenants", cursor))).value;
	tenant = (id: string): Promise<Versioned<Tenant>> => this.send<Tenant>("GET", tenant_path(id));
	add_tenant = (id: string, settings: TenantSettings) => this.change<Tenant>("POST", "/api/v1/tenants", { id, ...settings });
	change_tenant = (id: string, settings: TenantSettings, etag: string) => this.change<Tenant>("PUT", tenant_path(id), settings, etag);

	paths = async (tenant: string, under: string, cursor: string | undefined) =>
		(await this.send<Page<PathItem>>("GET", paged(`${tenant_path(tenant)}/paths`, cursor, { under }))).value;
}

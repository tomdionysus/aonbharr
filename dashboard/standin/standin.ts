//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A stand-in for the operations API, answering as ../tir-admin/docs/admin-api.md says every service
// does and as aonbharr/admin/openapi.json describes this one: credentials with scopes, errors on the
// one code table, lists read in pages and sorted, filtered and searched whole, unknown fields and bodies
// past the bound refused, and no-store on every answer. A tenant is a merged object under an identity
// drawn for it, with a strong ETag: a change is guarded by If-Held or by nothing, tells how far it has
// reached when that is short, and says where the claims on its name and hosts stand. CORS is Dannan's
// kit's, and not here.
//
// It is a pure handler: a request in, an answer out, with no Node types, so that each test makes its
// own with fresh state and calls it directly (`standin_fetch`), and the Vite plugin (plugin.ts)
// adapts Node's requests to it for `npm run dev`. Its state, its clock and its tokens are its own.

export type Asked = { method: string; url: string; headers: Record<string, string | undefined>; body: string };
export type Answer = { status: number; headers: Record<string, string>; body: string | null };

export type StandInOptions = {
	// Each bearer token and the scopes it carries.
	tokens: Record<string, string[]>;
	// The scopes of a request with no credential, as the standalone page's session cookie would carry;
	// undefined refuses such a request as unauthorized.
	session?: string[];
	// Seconds since the node started.
	uptime: () => number;
	// The OpenAPI document, served at /api/v1/openapi.json.
	document: unknown;
	// How far each change reaches, when that is short of the nodes it is meant for.
	spread?: Spread;
	// The names and hosts whose claims are not decided yet.
	waiting?: string[];
	// Tenants that cannot be read whole here: each identity, and why.
	unreadable?: Record<string, string>;
};

export type Spread = { held: number; sought: number };

export const read_scope = "aonbharr:read";
export const admin_scope = "aonbharr:admin";
export const body_max_bytes = 65536;
const limit_default = 100;
const limit_ceiling = 1000;

type Item = Record<string, unknown>;
type Tenant = Item & { id: string; name: string; hosts: string[]; upload_keys: Item[] };

// The one tenant a new stand-in holds; those added after it are numbered on.
const identity = (at: number) => at.toString(16).padStart(32, "0");
export const acme_id = identity(10);

class Refused extends Error {
	constructor(
		readonly status: number,
		readonly code: string,
		message: string,
		readonly headers: Record<string, string> = {},
	) {
		super(message);
	}
}

const invalid = (message: string) => new Refused(400, "invalid", message);

// Keys are compared by their bytes, as the namespace orders them.
const encoder = new TextEncoder();
function bytes_order(a: string, b: string) {
	const x = encoder.encode(a);
	const y = encoder.encode(b);
	for (let at = 0; at < Math.min(x.length, y.length); ++at) if (x[at] !== y[at]) return x[at]! - y[at]!;
	return x.length - y.length;
}

// What a list sorts and filters on: each scalar field and its kind; a field whose values the
// contract lists sorts in their listed order. `text` is the fields q searches, one holding
// several values by each of them. `key` is the item's id, the last tie-break.
type ListSpec = { fields: Record<string, "string" | "number" | "boolean">; listed?: Record<string, string[]>; text: string[]; key: string; default_sort: string[]; more?: string[] };

const base64url = (text: string) => btoa(String.fromCharCode(...encoder.encode(text))).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
const from_base64url = (text: string) => new TextDecoder().decode(Uint8Array.from(atob(text.replace(/-/g, "+").replace(/_/g, "/")), c => c.charCodeAt(0)));

const filter_ops = ["gt", "gte", "lt", "lte"] as const;

// A list read whole by the service, then cut to a page: `sort`, `filter[f]`, `filter[f][op]` and `q`
// over every item, and the cursor the last item shown, with the query it was read under, so that one
// sent with another query is refused.
function listed(all: Item[], url: URL, spec: ListSpec, paged: boolean): { items: Item[]; next: string | null } {
	const query = url.searchParams;
	const taken = new Set(["sort", "q", ...(spec.more ?? []), ...(paged ? ["cursor", "limit"] : [])]);
	const filters: { field: string; op: string | undefined; value: string }[] = [];
	for (const [name, value] of query) {
		const filter = /^filter\[([a-z_]+)\](?:\[([a-z]+)\])?$/.exec(name);
		if (filter) {
			const [, field, op] = filter;
			if (!(field! in spec.fields)) throw invalid(`the list does not filter on ${field}`);
			if (op !== undefined && (!(filter_ops as readonly string[]).includes(op) || spec.fields[field!] !== "number")) throw invalid(`the list does not filter ${field} by ${op}`);
			if (op !== undefined && !/^-?[0-9]+(\.[0-9]+)?$/.test(value)) throw invalid(`${name} is not a number`);
			filters.push({ field: field!, op, value });
		} else if (!taken.has(name)) throw invalid(`a parameter the list does not take: ${name}`);
		if (query.getAll(name).length > 1) throw invalid(`${name} is given twice`);
	}

	const sort = (query.get("sort") ?? spec.default_sort.join(",")).split(",").map(each => ({ field: each.replace(/^-/, ""), down: each.startsWith("-") }));
	for (const { field } of sort) if (!(field in spec.fields)) throw invalid(`the list does not sort on ${field || "an empty field"}`);
	if (!sort.some(each => each.field === spec.key)) sort.push({ field: spec.key, down: false });

	const rank = (field: string, value: unknown) => {
		const order = spec.listed?.[field];
		return order ? order.indexOf(String(value)) : value;
	};
	const compare = (a: Item, b: Item) => {
		for (const { field, down } of sort) {
			const x = a[field] ?? null;
			const y = b[field] ?? null;
			if (x === y) continue;
			if (x === null) return 1;
			if (y === null) return -1;
			const p = rank(field, x);
			const q = rank(field, y);
			const by = typeof p === "string" && typeof q === "string" ? bytes_order(p, q) : Number(p) - Number(q);
			if (by !== 0) return down ? -by : by;
		}
		return 0;
	};

	const text = query.get("q")?.toLowerCase();
	const passes = (item: Item) =>
		filters.every(({ field, op, value }) => {
			const held = item[field];
			if (held === undefined || held === null) return false;
			if (op === undefined) return value.split(",").includes(String(held));
			const n = Number(value);
			const h = Number(held);
			return op === "gt" ? h > n : op === "gte" ? h >= n : op === "lt" ? h < n : h <= n;
		}) && (text === undefined || spec.text.some(field => [item[field] ?? []].flat().some(each => String(each).toLowerCase().includes(text))));

	const sorted = all.filter(passes).sort(compare);
	if (!paged) return { items: sorted, next: null };

	const asked = query.get("limit");
	if (asked !== null && !/^[1-9][0-9]*$/.test(asked)) throw invalid("the limit is not a whole number from 1");
	const limit = Math.min(asked === null ? limit_default : Number(asked), limit_ceiling);

	const under = [...query].filter(([name]) => name !== "cursor" && name !== "limit").sort(([a], [b]) => bytes_order(a, b));
	const read_under = JSON.stringify(under);
	let after = sorted;
	const cursor = query.get("cursor");
	if (cursor !== null) {
		let held: { under: string; last: Item };
		try {
			held = JSON.parse(from_base64url(cursor));
		} catch {
			throw invalid("the cursor is not one this list gave");
		}
		if (held.under !== read_under) throw invalid("the cursor was given with another sort or filter");
		after = sorted.filter(item => compare(item, held.last) > 0);
	}
	const items = after.slice(0, limit);
	const last = items[items.length - 1];
	return { items, next: after.length > limit && last ? base64url(JSON.stringify({ under: read_under, last })) : null };
}

const tenant_list: ListSpec = {
	fields: { id: "string", name: "string", unreadable: "string", durability: "string", entries_max: "number", upload_max: "number", cache: "string", index: "string", fallback: "string" },
	listed: { durability: ["persisted", "replicated", "durable"] },
	text: ["id", "name", "hosts", "cache", "index", "fallback", "unreadable"],
	key: "id",
	default_sort: ["id"],
};
const path_list: ListSpec = {
	fields: { path: "string", length: "number", sha256: "string", media_type: "string", modified: "number", access: "string", principal: "string", unreadable: "string" },
	listed: { access: ["everyone", "authorised"] },
	text: ["path", "sha256", "media_type", "access", "principal", "unreadable"],
	key: "path",
	default_sort: ["path"],
	more: ["under"],
};
const member_list: ListSpec = {
	fields: { id: "string", address: "string", state: "string", version: "string" },
	listed: { state: ["up", "down", "joining", "leaving"] },
	text: ["id", "address", "state", "version"],
	key: "id",
	default_sort: ["id"],
};

const settings_fields = ["name", "hosts", "durability", "entries_max", "upload_max", "cache", "index", "fallback", "fallback_except", "headers"];

const strings = (value: unknown) => Array.isArray(value) && value.every(each => typeof each === "string");
const count = (value: unknown) => Number.isSafeInteger(value) && (value as number) >= 0;

// A tenant's settings whole, each of its kind; anything else is refused whole.
function settings(parsed: Record<string, unknown>) {
	const missing = settings_fields.filter(field => !(field in parsed));
	if (missing.length > 0) throw invalid(`fields the route needs: ${missing.join(", ")}`);
	const wrong = [
		!(typeof parsed.name === "string" && /^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?$/.test(parsed.name)) && "name",
		!strings(parsed.hosts) && "hosts",
		!["persisted", "replicated", "durable"].includes(parsed.durability as string) && "durability",
		!count(parsed.entries_max) && "entries_max",
		!count(parsed.upload_max) && "upload_max",
		typeof parsed.cache !== "string" && "cache",
		typeof parsed.index !== "string" && "index",
		typeof parsed.fallback !== "string" && "fallback",
		!strings(parsed.fallback_except) && "fallback_except",
		(typeof parsed.headers !== "object" ||
			parsed.headers === null ||
			Array.isArray(parsed.headers) ||
			!Object.entries(parsed.headers).every(([name, value]) => /^[a-z0-9-]+$/.test(name) && typeof value === "string")) &&
			"headers",
	].filter(Boolean);
	if (wrong.length > 0) throw invalid(`fields not understood: ${wrong.join(", ")}`);
}

function json_body(asked: Asked, fields: string[]): Record<string, unknown> {
	if (encoder.encode(asked.body).length > body_max_bytes) throw new Refused(413, "invalid", "the body is larger than the route takes");
	let parsed: unknown;
	try {
		parsed = JSON.parse(asked.body);
	} catch {
		throw invalid("the body is not JSON");
	}
	if (typeof parsed !== "object" || parsed === null || Array.isArray(parsed)) throw invalid("the body is not an object");
	const unknown = Object.keys(parsed).filter(field => !fields.includes(field));
	if (unknown.length > 0) throw invalid(`fields the route does not take: ${unknown.join(", ")}`);
	return parsed as Record<string, unknown>;
}

export class StandIn {
	private readonly _options: StandInOptions;
	private readonly _tenants = new Map<string, { record: Tenant; version: number }>();
	private readonly _paths = new Map<string, Item[]>();
	private readonly _ended = new Set<string>();
	private _drawn = 10;

	constructor(options: StandInOptions) {
		this._options = options;
		this._tenants.set(acme_id, {
			version: 1,
			record: {
				id: acme_id,
				name: "acme",
				hosts: ["acme.org", "www.acme.org"],
				durability: "durable",
				entries_max: 100000,
				upload_max: 1073741824,
				cache: "max-age=31536000, immutable",
				index: "index.html",
				fallback: "/index.html",
				fallback_except: ["/assets/"],
				headers: { "referrer-policy": "no-referrer", "x-content-type-options": "nosniff", "x-robots-tag": "noindex" },
				upload_keys: [{ id: "deploy", scope: "/" }],
			},
		});
		const file = (path: string, stamp: string, length: number, media_type: string) => ({
			path,
			version: { stamp, node: "n1" },
			length,
			media_type,
			modified: 1765584000,
			access: "everyone",
			principal: "deploy",
		});
		this._paths.set(`${acme_id} /`, [
			{ path: "/assets/" },
			file("/config.json", "12", 412, "application/json"),
			file("/index.html", "11", 1830, "text/html"),
		]);
		this._paths.set(`${acme_id} /assets/`, [file("/assets/app.js", "15", 52011, "text/javascript"), file("/assets/site.css", "16", 7310, "text/css")]);
	}

	answer(asked: Asked): Answer {
		try {
			return this._route(asked);
		} catch (error) {
			if (error instanceof Refused) return this._json(error.status, { error: { code: error.code, message: error.message } }, error.headers);
			throw error;
		}
	}

	private _json(status: number, body: unknown, headers: Record<string, string> = {}): Answer {
		return { status, headers: { "cache-control": "no-store", "content-type": "application/json", ...headers }, body: JSON.stringify(body) };
	}

	// The first to ask for a name or a host has it, in the order the tenants were added.
	private _claim(tenant: Tenant, asks: (other: Tenant) => boolean, key: string) {
		if (this._options.waiting?.includes(key)) return "waiting";
		const first = [...this._tenants.values()].find(held => asks(held.record));
		return first?.record.id === tenant.id ? "confirmed" : "taken by another";
	}

	private _shown(tenant: Tenant): Item {
		return {
			...tenant,
			claims: {
				name: this._claim(tenant, other => other.name === tenant.name, tenant.name),
				hosts: Object.fromEntries(tenant.hosts.map(host => [host, this._claim(tenant, other => other.hosts.includes(host), host)])),
			},
		};
	}

	private _hidden(): Item[] {
		return Object.entries(this._options.unreadable ?? {})
			.filter(([id]) => !this._ended.has(id))
			.map(([id, unreadable]) => ({ id, unreadable }));
	}

	// A change that was made: its spread in the header and the body when it is short, and then a body always.
	private _made(status: number, body: Item | undefined, headers: Record<string, string> = {}): Answer {
		const spread = this._options.spread;
		if (spread) return this._json(status === 204 ? 200 : status, { ...body, spread }, { ...headers, "tir-spread": `held=${spread.held}, sought=${spread.sought}` });
		return status === 204 ? { status, headers: { "cache-control": "no-store" }, body: null } : this._json(status, body, headers);
	}

	// Every route under /api/v1/ needs a scope: reading aonbharr:read, changing aonbharr:admin, which
	// includes every other scope of the service.
	private _allow(asked: Asked, scope: string) {
		const credential = asked.headers["authorization"];
		const unauthorized = new Refused(401, "unauthorized", "no credential, or one that does not resolve", { "www-authenticate": 'Bearer realm="aonbharr"' });
		let scopes: string[] | undefined;
		if (credential === undefined) scopes = this._options.session;
		else {
			const token = /^Bearer (.+)$/.exec(credential)?.[1];
			scopes = token === undefined ? undefined : this._options.tokens[token];
		}
		if (scopes === undefined) throw unauthorized;
		if (!scopes.includes(scope) && !scopes.includes(admin_scope)) throw new Refused(403, "forbidden", `the credential lacks ${scope}`);
		return scopes;
	}

	private _route(asked: Asked): Answer {
		const url = new URL(asked.url, "http://standin");
		const method = asked.method;
		if (method === "GET" && url.pathname === "/health") return this._json(200, { status: "ok" });
		if (method === "GET" && url.pathname === "/ready") return this._json(200, { ready: true, why: null });
		if (!url.pathname.startsWith("/api/v1/")) throw new Refused(404, "not_found", "no such route");
		const route = url.pathname.slice("/api/v1/".length).split("/").map(decodeURIComponent);
		const reading = method === "GET";
		if (!reading && method !== "POST" && method !== "PUT" && method !== "DELETE") throw new Refused(404, "not_found", "no such route");
		const scopes = this._allow(asked, reading ? read_scope : admin_scope);

		const no_query = () => {
			if ([...url.searchParams].length > 0) throw invalid("the route takes no parameters");
		};
		if (reading && route.length === 1) {
			if (route[0] === "whoami") return no_query(), this._json(200, { subject: "operator-1", name: "Stand-in operator", scopes: scopes.filter(scope => scope.startsWith("aonbharr:")) });
			if (route[0] === "node")
				return (
					no_query(),
					this._json(200, {
						id: "n1",
						version: "stand-in",
						uptime_s: Math.round(this._options.uptime()),
						checks: [
							{ name: "tenants", ok: true, detail: null },
							{ name: "listeners", ok: false, detail: "not serving yet" },
						],
					})
				);
			if (route[0] === "cluster") {
				const members = ["n1", "n2", "n3"].map((id, at) => ({ id, address: `192.0.2.${at + 1}:7400`, state: at === 2 ? "down" : "up", version: "stand-in" }));
				return this._json(200, { id: "aonbharr", ...listed(members, url, member_list, true) });
			}
			if (route[0] === "openapi.json") return no_query(), this._json(200, this._options.document);
		}
		if (route[0] !== "tenants") throw new Refused(404, "not_found", "no such route");

		if (route.length === 1 && reading) return this._json(200, listed([...[...this._tenants.values()].map(held => this._shown(held.record)), ...this._hidden()], url, tenant_list, true));
		if (route.length === 1 && method === "POST") {
			no_query();
			const record = json_body(asked, settings_fields);
			settings(record);
			if ([...this._tenants.values()].some(held => held.record.name === record.name)) throw new Refused(409, "duplicate", "a tenant has that name");
			this._drawn += 1;
			const held = { version: 1, record: { ...record, id: identity(this._drawn), upload_keys: [] } as unknown as Tenant };
			this._tenants.set(held.record.id, held);
			return this._made(201, this._shown(held.record), { etag: `"${held.version}"` });
		}
		if (route.length > 3) throw new Refused(404, "not_found", "no such route");

		const id = route[1] ?? "";
		const held = this._tenants.get(id);
		const hidden = this._hidden().find(each => each.id === id);
		if (!held && !hidden) throw new Refused(404, "not_found", "no such tenant");
		const etag = held ? `"${held.version}"` : undefined;
		if (route.length === 2 && reading) return no_query(), held ? this._json(200, this._shown(held.record), { etag: etag! }) : this._json(200, hidden);
		if (route.length === 2 && (method === "PUT" || method === "DELETE")) {
			no_query();
			const match = asked.headers["if-match"];
			if (match !== undefined && match.trim() !== "*") throw invalid("a tenant is a merged object: a change is guarded by If-Held, not If-Match");
			const changed = method === "PUT" ? json_body(asked, settings_fields) : undefined;
			if (changed) settings(changed);
			const guard = asked.headers["if-held"];
			if (guard !== undefined && guard !== etag) throw new Refused(412, "aonbharr.not_held", "this node holds a different version");
			if (!changed) {
				this._tenants.delete(id);
				this._ended.add(id);
				return this._made(204, undefined);
			}
			if (!held) throw invalid("no record can carry it, or an entry of the tenant cannot be read here");
			held.record = { ...changed, id, upload_keys: held.record.upload_keys } as unknown as Tenant;
			held.version += 1;
			return this._made(200, this._shown(held.record), { etag: `"${held.version}"` });
		}
		if (route.length === 3 && route[2] === "paths" && reading) {
			const under = url.searchParams.get("under") ?? "/";
			if (!under.startsWith("/") || !under.endsWith("/")) throw invalid("under is a directory's path, starting and ending with /");
			return this._json(200, listed(this._paths.get(`${id} ${under}`) ?? [], url, path_list, true));
		}
		throw new Refused(404, "not_found", "no such route");
	}
}

// A fetch that the stand-in answers, for a client in a test.
export function standin_fetch(standin: StandIn): typeof fetch {
	return async (input, init) => {
		const request = new Request(input instanceof Request ? input : new URL(String(input), "http://standin"), init);
		const headers: Record<string, string> = {};
		request.headers.forEach((value, name) => (headers[name] = value));
		const url = new URL(request.url);
		const answer = standin.answer({ method: request.method, url: url.pathname + url.search, headers, body: await request.text() });
		return new Response(answer.body, { status: answer.status, headers: answer.headers });
	};
}

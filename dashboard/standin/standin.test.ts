//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The stand-in held to ../tir-admin/docs/admin-api.md: "Paths" (/health, /ready), "Credentials and
// scopes" (401 with the Bearer challenge, 403 without the route's scope, every route needing one),
// "Errors" (the one table), "Changes" (ETag, 428, 412, nothing changed), "Lists" (pages, a limit cut
// to the ceiling or refused, sort with nulls last and listed values in their order, filter, ranges,
// q, a cursor refused with another query), and "Every request and answer" (no-store, unknown fields
// and bodies past the bound refused, openapi.json). Every answer is checked against
// aonbharr/admin/openapi.json, and every route the dashboard's client calls is named there: the
// stand-in, the document and the client agree, and the daemon is held to the same document.

import { describe, expect, it } from "vitest";

import document from "../../aonbharr/admin/openapi.json";
import { AonbharrApi, type TenantSettings } from "../app/api";
import { admin_scope, body_max_bytes, read_scope, StandIn, standin_fetch } from "./standin";

type Schema = Record<string, unknown>;
const doc = document as unknown as { paths: Record<string, Record<string, Schema>>; components: { schemas: Record<string, Schema>; responses: Record<string, Schema> } };

// A schema validator for what the document uses: $ref, type, enum, pattern, minimum, required,
// properties, additionalProperties and items. It answers every fault, by where it is.
function faults(schema: Schema, value: unknown, at = "$"): string[] {
	if (typeof schema.$ref === "string") {
		const name = schema.$ref.split("/").pop()!;
		const target = schema.$ref.includes("/responses/") ? doc.components.responses[name] : doc.components.schemas[name];
		if (!target) return [`${at}: no ${schema.$ref}`];
		return faults(target, value, at);
	}
	const out: string[] = [];
	if (schema.type !== undefined) {
		const kinds = Array.isArray(schema.type) ? (schema.type as string[]) : [schema.type as string];
		const kind = value === null ? "null" : Array.isArray(value) ? "array" : typeof value;
		const fits = kinds.some(each => each === kind || (each === "integer" && Number.isInteger(value)));
		if (!fits) return [`${at}: ${kind}, not ${kinds.join(" or ")}`];
	}
	if (Array.isArray(schema.enum) && !schema.enum.includes(value)) out.push(`${at}: ${JSON.stringify(value)} is not one of ${schema.enum.join(", ")}`);
	if (typeof schema.pattern === "string" && typeof value === "string" && !new RegExp(schema.pattern).test(value)) out.push(`${at}: does not match ${schema.pattern}`);
	if (typeof schema.minimum === "number" && typeof value === "number" && value < schema.minimum) out.push(`${at}: below ${schema.minimum}`);
	if (typeof value === "object" && value !== null && !Array.isArray(value)) {
		const held = value as Record<string, unknown>;
		for (const field of (schema.required as string[] | undefined) ?? []) if (!(field in held)) out.push(`${at}: lacks ${field}`);
		const properties = (schema.properties as Record<string, Schema> | undefined) ?? {};
		for (const [field, each] of Object.entries(held)) {
			if (field in properties) out.push(...faults(properties[field]!, each, `${at}.${field}`));
			else if (schema.additionalProperties === false) out.push(`${at}: ${field} is not in the document`);
			else if (typeof schema.additionalProperties === "object") out.push(...faults(schema.additionalProperties as Schema, each, `${at}.${field}`));
		}
	}
	if (Array.isArray(value) && schema.items) value.forEach((each, index) => out.push(...faults(schema.items as Schema, each, `${at}[${index}]`)));
	return out;
}

// The document's route for a request's path, as its template with the server's prefix taken off.
function route_of(path: string): string | undefined {
	const local = path.startsWith("/api/v1/") ? path.slice("/api/v1".length) : path;
	return Object.keys(doc.paths).find(template => new RegExp(`^${template.replace(/\{[^}]+\}/g, "[^/]+")}$`).test(local));
}

function answer_schema(path: string, method: string, status: number): Schema {
	const route = route_of(path)!;
	// A method the route does not have is answered as any failure is.
	const operation = doc.paths[route]![method.toLowerCase()] as { responses: Record<string, Schema> } | undefined;
	const response = operation ? (operation.responses[String(status)] ?? operation.responses.default!) : doc.components.responses.Error!;
	const resolved = typeof response.$ref === "string" ? doc.components.responses[response.$ref.split("/").pop()!]! : response;
	return (resolved.content as Record<string, { schema: Schema }>)["application/json"]!.schema;
}

const tokens = { reader: [read_scope], admin: [read_scope, admin_scope], other: ["lugh:read", "lugh:admin"], changer: [admin_scope] };
const fresh = () => new StandIn({ tokens, uptime: () => 42, document });

type Called = { status: number; headers: Record<string, string>; json: unknown };

// One request, checked by what every answer must be: no-store, JSON, and as the document says.
function call(standin: StandIn, method: string, url: string, options: { token?: string; body?: unknown; raw?: string; headers?: Record<string, string> } = {}): Called {
	const headers: Record<string, string | undefined> = { ...options.headers };
	if (options.token !== undefined) headers["authorization"] = `Bearer ${options.token}`;
	const body = options.raw ?? (options.body === undefined ? "" : JSON.stringify(options.body));
	const answer = standin.answer({ method, url, headers, body });
	expect(answer.headers["cache-control"]).toBe("no-store");
	expect(answer.headers["content-type"]).toBe("application/json");
	const json = JSON.parse(answer.body ?? "null");
	const path = url.split("?")[0]!;
	if (route_of(path)) expect(faults(answer_schema(path, method, answer.status), json), `${method} ${url} ${answer.status}`).toEqual([]);
	return { status: answer.status, headers: answer.headers, json };
}

const code = (called: Called) => (called.json as { error: { code: string } }).error.code;
const items = (called: Called) => (called.json as { items: Record<string, unknown>[] }).items;
const next = (called: Called) => (called.json as { next: string | null }).next;

const settings = (hosts: string[], more: Partial<TenantSettings> = {}): TenantSettings => ({
	hosts,
	durability: "durable",
	entries_max: 1000,
	upload_max: 1048576,
	cache: "no-cache",
	index: "index.html",
	fallback: "",
	fallback_except: [],
	headers: {},
	...more,
});

const add = (standin: StandIn, id: string, more: Partial<TenantSettings> = {}) => call(standin, "POST", "/api/v1/tenants", { token: "admin", body: { id, ...settings([`${id}.test`], more) } });

describe("Paths: /health and /ready", () => {
	it("answer without a credential", () => {
		const standin = fresh();
		expect(call(standin, "GET", "/health").json).toEqual({ status: "ok" });
		expect(call(standin, "GET", "/ready").json).toEqual({ ready: true, why: null });
	});
});

describe("Credentials and scopes", () => {
	const reads = ["/api/v1/whoami", "/api/v1/cluster", "/api/v1/node", "/api/v1/openapi.json", "/api/v1/tenants", "/api/v1/tenants/acme", "/api/v1/tenants/acme/paths"];

	it("refuses every route without a credential, or with one that does not resolve, as 401 with the Bearer challenge", () => {
		const standin = fresh();
		for (const url of reads)
			for (const token of [undefined, "nobody"]) {
				const called = call(standin, "GET", url, { token });
				expect(called.status, url).toBe(401);
				expect(code(called)).toBe("unauthorized");
				expect(called.headers["www-authenticate"]).toBe('Bearer realm="aonbharr"');
			}
		const malformed = standin.answer({ method: "GET", url: "/api/v1/whoami", headers: { authorization: "Basic YTpi" }, body: "" });
		expect(malformed.status).toBe(401);
	});

	it("needs aonbharr:read to read, whoami included, or aonbharr:admin, which includes it, and no other service's scope", () => {
		const standin = fresh();
		for (const url of reads) {
			for (const token of ["reader", "changer"]) expect(call(standin, "GET", url, { token }).status, url).toBe(200);
			const called = call(standin, "GET", url, { token: "other" });
			expect(called.status, url).toBe(403);
			expect(code(called)).toBe("forbidden");
		}
	});

	it("needs aonbharr:admin to change, and changes nothing without it", () => {
		const standin = fresh();
		expect(code(call(standin, "POST", "/api/v1/tenants", { token: "reader", body: { id: "new", ...settings(["new.test"]) } }))).toBe("forbidden");
		const read = call(standin, "GET", "/api/v1/tenants/acme", { token: "reader" });
		const put = call(standin, "PUT", "/api/v1/tenants/acme", { token: "reader", body: settings(["x.test"]), headers: { "if-match": read.headers.etag! } });
		expect(code(put)).toBe("forbidden");
		expect(call(standin, "GET", "/api/v1/tenants/acme", { token: "reader" }).json).toEqual(read.json);
		expect(items(call(standin, "GET", "/api/v1/tenants", { token: "reader" })).map(each => each.id)).toEqual(["acme"]);
	});

	it("answers whoami with the scopes of this service in force", () => {
		expect(call(fresh(), "GET", "/api/v1/whoami", { token: "admin" }).json).toEqual({ subject: "operator-1", name: "Stand-in operator", scopes: [read_scope, admin_scope] });
	});
});

describe("Changes", () => {
	it("carries a strong ETag on a read of a tenant, and a new one on each change", () => {
		const standin = fresh();
		const read = call(standin, "GET", "/api/v1/tenants/acme", { token: "admin" });
		expect(read.headers.etag).toMatch(/^"[^"]+"$/);
		const changed = call(standin, "PUT", "/api/v1/tenants/acme", { token: "admin", body: settings(["acme.org"]), headers: { "if-match": read.headers.etag! } });
		expect(changed.status).toBe(200);
		expect(changed.headers.etag).not.toBe(read.headers.etag);
		expect(changed.json).toEqual(call(standin, "GET", "/api/v1/tenants/acme", { token: "admin" }).json);
		expect((changed.json as { hosts: string[] }).hosts).toEqual(["acme.org"]);
	});

	it("refuses a change without If-Match as 428 and with a stale one as 412, changing nothing", () => {
		const standin = fresh();
		const read = call(standin, "GET", "/api/v1/tenants/acme", { token: "admin" });
		expect(code(call(standin, "PUT", "/api/v1/tenants/acme", { token: "admin", body: settings(["a.test"]) }))).toBe("if_match_required");
		call(standin, "PUT", "/api/v1/tenants/acme", { token: "admin", body: settings(["b.test"]), headers: { "if-match": read.headers.etag! } });
		const after = call(standin, "GET", "/api/v1/tenants/acme", { token: "admin" });
		const stale = call(standin, "PUT", "/api/v1/tenants/acme", { token: "admin", body: settings(["c.test"]), headers: { "if-match": read.headers.etag! } });
		expect(stale.status).toBe(412);
		expect(code(stale)).toBe("changed");
		expect(call(standin, "GET", "/api/v1/tenants/acme", { token: "admin" })).toEqual(after);
	});

	it("adds a tenant with a POST, which takes no If-Match, and refuses its id again as 409", () => {
		const standin = fresh();
		const added = add(standin, "beta");
		expect(added.status).toBe(201);
		expect(added.headers.etag).toMatch(/^"[^"]+"$/);
		expect(code(add(standin, "beta"))).toBe("duplicate");
		expect(code(add(standin, "Not-an-id"))).toBe("invalid");
	});

	it("refuses a body not understood whole: unknown fields, missing ones, wrong kinds, not JSON, and past the bound as 413", () => {
		const standin = fresh();
		const etag = call(standin, "GET", "/api/v1/tenants/acme", { token: "admin" }).headers.etag!;
		const put = (options: { body?: unknown; raw?: string }) => call(standin, "PUT", "/api/v1/tenants/acme", { token: "admin", headers: { "if-match": etag }, ...options });
		const before = call(standin, "GET", "/api/v1/tenants/acme", { token: "admin" }).json;
		for (const body of [{ ...settings(["a.test"]), colour: "red" }, { hosts: ["a.test"] }, { ...settings(["a.test"]), entries_max: "many" }, { ...settings(["a.test"]), id: "other" }])
			expect(code(put({ body })), JSON.stringify(body)).toBe("invalid");
		expect(code(put({ raw: "{" }))).toBe("invalid");
		const large = put({ raw: JSON.stringify({ ...settings(["a.test"]), cache: "x".repeat(body_max_bytes) }) });
		expect(large.status).toBe(413);
		expect(code(large)).toBe("invalid");
		expect(call(standin, "GET", "/api/v1/tenants/acme", { token: "admin" }).json).toEqual(before);
	});
});

describe("Lists", () => {
	const many = () => {
		const standin = fresh();
		for (let at = 0; at < 9; ++at) add(standin, `t${at}`, { durability: at % 3 === 0 ? "replicated" : "durable", entries_max: (at * 7) % 10 });
		return standin;
	};
	const all = (standin: StandIn, url: string, limit: number) => {
		const seen: unknown[] = [];
		let cursor: string | null = null;
		do {
			const joined: string = `${url}${url.includes("?") ? "&" : "?"}limit=${limit}${cursor ? `&cursor=${encodeURIComponent(cursor)}` : ""}`;
			const page = call(standin, "GET", joined, { token: "reader" });
			expect(page.status, joined).toBe(200);
			expect(items(page).length).toBeLessThanOrEqual(limit);
			seen.push(...items(page).map(each => each.id));
			cursor = next(page);
		} while (cursor !== null);
		return seen;
	};

	it("reads every item once, in pages, by the cursor it was given", () => {
		const whole = items(call(many(), "GET", "/api/v1/tenants", { token: "reader" })).map(each => each.id);
		expect(whole).toEqual(["acme", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7", "t8"]);
		expect(all(many(), "/api/v1/tenants", 3)).toEqual(whole);
		expect(all(many(), "/api/v1/tenants", 1)).toEqual(whole);
	});

	it("cuts a limit above the ceiling to it, and refuses one that is not a whole number from 1", () => {
		const standin = many();
		expect(items(call(standin, "GET", "/api/v1/tenants?limit=100000", { token: "reader" })).length).toBe(10);
		for (const limit of ["0", "-1", "1.5", "ten", ""]) expect(code(call(standin, "GET", `/api/v1/tenants?limit=${limit}`, { token: "reader" })), limit).toBe("invalid");
	});

	it("cuts a page at the ceiling of 1000, and reads on past it", () => {
		const standin = fresh();
		for (let at = 0; at < 1001; ++at) add(standin, `n${String(at).padStart(4, "0")}`);
		const first = call(standin, "GET", "/api/v1/tenants?limit=5000", { token: "reader" });
		expect(items(first).length).toBe(1000);
		const rest = call(standin, "GET", `/api/v1/tenants?limit=5000&cursor=${encodeURIComponent(next(first)!)}`, { token: "reader" });
		expect(items(rest).length).toBe(2);
		expect(next(rest)).toBeNull();
	});

	it("sorts the whole list, descending by -, a listed field in its listed order, the id breaking ties, across pages", () => {
		const standin = many();
		expect(all(standin, "/api/v1/tenants?sort=-id", 4)).toEqual(["t8", "t7", "t6", "t5", "t4", "t3", "t2", "t1", "t0", "acme"]);
		expect(all(standin, "/api/v1/tenants?sort=durability", 4)).toEqual(["t0", "t3", "t6", "acme", "t1", "t2", "t4", "t5", "t7", "t8"]);
		expect(all(standin, "/api/v1/tenants?sort=-entries_max,id", 4)).toEqual(["acme", "t7", "t4", "t1", "t8", "t5", "t2", "t6", "t3", "t0"]);
	});

	it("lists a directory as its path alone, and a file with its version", () => {
		const got = items(call(fresh(), "GET", "/api/v1/tenants/acme/paths?under=/", { token: "reader" }));
		expect(got.find(each => each.path === "/assets/")).toEqual({ path: "/assets/" });
		expect(got.find(each => each.path === "/index.html")).toHaveProperty("version");
	});

	it("sorts a null after every value, either way, and passes it by no filter on its field", () => {
		const standin = fresh();
		const paths = (query: string) => items(call(standin, "GET", `/api/v1/tenants/acme/paths?under=/&${query}`, { token: "reader" })).map(each => each.path);
		expect(paths("sort=length")).toEqual(["/config.json", "/index.html", "/assets/"]);
		expect(paths("sort=-length")).toEqual(["/index.html", "/config.json", "/assets/"]);
		expect(paths("filter[length][gte]=0")).toEqual(["/config.json", "/index.html"]);
	});

	it("filters by value, by any of several, by a range, and by text, keeping what passes them all", () => {
		const standin = many();
		const ids = (query: string) => all(standin, `/api/v1/tenants?${query}`, 2);
		expect(ids("filter[durability]=replicated")).toEqual(["t0", "t3", "t6"]);
		expect(ids("filter[id]=t1,t2,none")).toEqual(["t1", "t2"]);
		expect(ids("filter[entries_max][gte]=5&filter[entries_max][lt]=8")).toEqual(["t1", "t5", "t8"]);
		expect(ids("filter[durability]=durable&filter[entries_max][gt]=4")).toEqual(["acme", "t1", "t4", "t5", "t7", "t8"]);
		expect(ids("q=T7")).toEqual(["t7"]);
		// As the service's own list does: a tenant is found by its hosts, and not by its durability.
		expect(ids("q=ACME.ORG")).toEqual(["acme"]);
		expect(ids("q=T4.TEST")).toEqual(["t4"]);
		expect(ids("q=replicated")).toEqual([]);
	});

	it("refuses a field it does not sort or filter on, a malformed value, an unknown parameter, and a cursor sent with another query", () => {
		const standin = many();
		for (const query of ["sort=colour", "sort=", "filter[colour]=red", "filter[id][gt]=t1", "filter[entries_max][gt]=many", "filter[entries_max][near]=1", "page=2", "cursor=nonsense"])
			expect(code(call(standin, "GET", `/api/v1/tenants?${query}`, { token: "reader" })), query).toBe("invalid");
		const first = call(standin, "GET", "/api/v1/tenants?sort=-id&limit=2", { token: "reader" });
		const cursor = encodeURIComponent(next(first)!);
		expect(call(standin, "GET", `/api/v1/tenants?sort=-id&limit=5&cursor=${cursor}`, { token: "reader" }).status).toBe(200);
		expect(code(call(standin, "GET", `/api/v1/tenants?sort=id&limit=2&cursor=${cursor}`, { token: "reader" }))).toBe("invalid");
		expect(code(call(standin, "GET", `/api/v1/tenants?limit=2&cursor=${cursor}`, { token: "reader" }))).toBe("invalid");
	});

	it("answers the cluster, bounded by design, in pages like any list, sorting and filtering the whole roster", () => {
		const standin = fresh();
		const cluster = call(standin, "GET", "/api/v1/cluster?sort=-state", { token: "reader" });
		expect(next(cluster)).toBeNull();
		expect(items(cluster).map(each => each.id)).toEqual(["n3", "n1", "n2"]);
		expect(items(call(standin, "GET", "/api/v1/cluster?filter[state]=down", { token: "reader" })).map(each => each.id)).toEqual(["n3"]);
		const first = call(standin, "GET", "/api/v1/cluster?sort=-state&limit=1", { token: "reader" });
		expect(items(first).map(each => each.id)).toEqual(["n3"]);
		const rest = call(standin, "GET", `/api/v1/cluster?sort=-state&limit=5&cursor=${encodeURIComponent(next(first)!)}`, { token: "reader" });
		expect(items(rest).map(each => each.id)).toEqual(["n1", "n2"]);
		expect(next(rest)).toBeNull();
	});

	it("lists a tenant's paths one directory at a time, and refuses an under that is not a directory", () => {
		const standin = fresh();
		const under = (dir: string) => items(call(standin, "GET", `/api/v1/tenants/acme/paths?under=${encodeURIComponent(dir)}`, { token: "reader" })).map(each => each.path);
		expect(under("/")).toEqual(["/assets/", "/config.json", "/index.html"]);
		expect(under("/assets/")).toEqual(["/assets/app.js", "/assets/site.css"]);
		expect(under("/none/")).toEqual([]);
		expect(code(call(standin, "GET", "/api/v1/tenants/acme/paths?under=/index.html", { token: "reader" }))).toBe("invalid");
		expect(code(call(standin, "GET", "/api/v1/tenants/none/paths", { token: "reader" }))).toBe("not_found");
	});
});

describe("Every request and answer", () => {
	it("answers no such route or resource as 404 not_found", () => {
		const standin = fresh();
		for (const url of ["/api/v1/nothing", "/api/v1/tenants/none", "/api/v1/tenants/acme/keys", "/api/v2/whoami"]) expect(code(call(standin, "GET", url, { token: "admin" })), url).toBe("not_found");
		expect(code(call(standin, "DELETE", "/api/v1/tenants/acme", { token: "admin" }))).toBe("not_found");
	});

	it("refuses a parameter a route does not take", () => {
		const standin = fresh();
		for (const url of ["/api/v1/whoami?all=1", "/api/v1/node?x=1", "/api/v1/tenants/acme?full=1"]) expect(code(call(standin, "GET", url, { token: "admin" })), url).toBe("invalid");
	});

	it("serves this service's OpenAPI document, naming its own routes and the common ones", () => {
		const served = call(fresh(), "GET", "/api/v1/openapi.json", { token: "reader" }).json as typeof doc;
		expect(served).toEqual(document);
		for (const route of ["/whoami", "/cluster", "/node", "/openapi.json", "/tenants", "/tenants/{tenant}", "/tenants/{tenant}/paths", "/health", "/ready"]) expect(Object.keys(served.paths)).toContain(route);
	});
});

describe("The dashboard's client", () => {
	it("calls only routes the document names, with the methods it names, and reads what they answer", async () => {
		const standin = fresh();
		const asked: string[] = [];
		const answered = standin_fetch(standin);
		const recording: typeof fetch = (input, init) => {
			const url = new URL(String(input), "http://standin");
			const method = init?.method ?? "GET";
			const route = route_of(url.pathname);
			asked.push(`${method} ${route ?? url.pathname}`);
			expect(route, url.pathname).toBeDefined();
			expect(doc.paths[route!]![method.toLowerCase()], `${method} ${route}`).toBeDefined();
			return answered(input, init);
		};
		const never = { after: () => () => {} };
		const api = new AonbharrApi(recording, never, "", async () => "admin");
		expect((await api.whoami()).scopes).toEqual([read_scope, admin_scope]);
		expect((await api.cluster()).items).toHaveLength(3);
		expect((await api.node()).uptime_s).toBe(42);
		expect((await api.tenants(undefined)).items.map(each => each.id)).toEqual(["acme"]);
		await api.add_tenant("beta", settings(["beta.test"]));
		const read = await api.tenant("beta");
		await api.change_tenant("beta", settings(["beta.org"]), read.etag);
		expect((await api.tenant("beta")).value.hosts).toEqual(["beta.org"]);
		expect((await api.paths("acme", "/assets/", undefined)).items.map(each => each.path)).toEqual(["/assets/app.js", "/assets/site.css"]);
		expect(new Set(asked)).toEqual(
			new Set(["GET /whoami", "GET /cluster", "GET /node", "GET /tenants", "POST /tenants", "GET /tenants/{tenant}", "PUT /tenants/{tenant}", "GET /tenants/{tenant}/paths"]),
		);
	});
});

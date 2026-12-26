//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The stand-in held to ../tir-admin/docs/admin-api.md: "Paths" (/health, /ready), "Credentials and
// scopes" (401 with the Bearer challenge, 403 without the route's scope, every route needing one),
// "Errors" (the one table), "Changes" of merged objects (ETag, If-Held, no tag in If-Match, 412, nothing changed, a short spread), "Lists" (pages, a limit cut
// to the ceiling or refused, sort with nulls last and listed values in their order, filter, ranges,
// q, a cursor refused with another query), and "Every request and answer" (no-store, unknown fields
// and bodies past the bound refused, openapi.json). Every answer is checked against
// aonbharr/admin/openapi.json, and every route the dashboard's client calls is named there: the
// stand-in, the document and the client agree, and the daemon is held to the same document.

import { describe, expect, it } from "vitest";

import document from "../../aonbharr/admin/openapi.json";
import { AonbharrApi, not_held, type TenantSettings } from "../app/api";
import { acme_id, admin_scope, body_max_bytes, read_scope, StandIn, type StandInOptions, standin_fetch } from "./standin";

type Schema = Record<string, unknown>;
const doc = document as unknown as { paths: Record<string, Record<string, Schema>>; components: { schemas: Record<string, Schema>; responses: Record<string, Schema> } };

// A schema validator for what the document uses: $ref, type, enum, pattern, minimum, required,
// properties, additionalProperties, items and oneOf. It answers every fault, by where it is.
function faults(schema: Schema, value: unknown, at = "$"): string[] {
	if (typeof schema.$ref === "string") {
		const name = schema.$ref.split("/").pop()!;
		const target = schema.$ref.includes("/responses/") ? doc.components.responses[name] : doc.components.schemas[name];
		if (!target) return [`${at}: no ${schema.$ref}`];
		return faults(target, value, at);
	}
	if (Array.isArray(schema.oneOf)) {
		const each = (schema.oneOf as Schema[]).map(one => faults(one, value, at));
		const fitting = each.filter(found => found.length === 0).length;
		return fitting === 1 ? [] : [`${at}: fits ${fitting} of its shapes, not one: ${each.flat().join("; ")}`];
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
const fresh = (more: Partial<StandInOptions> = {}) => new StandIn({ tokens, uptime: () => 42, document, ...more });
const acme = `/api/v1/tenants/${acme_id}`;

type Called = { status: number; headers: Record<string, string>; json: unknown };

// One request, checked by what every answer must be: no-store, JSON, and as the document says.
function call(standin: StandIn, method: string, url: string, options: { token?: string; body?: unknown; raw?: string; headers?: Record<string, string> } = {}): Called {
	const headers: Record<string, string | undefined> = { ...options.headers };
	if (options.token !== undefined) headers["authorization"] = `Bearer ${options.token}`;
	const body = options.raw ?? (options.body === undefined ? "" : JSON.stringify(options.body));
	const answer = standin.answer({ method, url, headers, body });
	expect(answer.headers["cache-control"]).toBe("no-store");
	if (answer.status === 204) expect(answer.body).toBeNull();
	else expect(answer.headers["content-type"]).toBe("application/json");
	const json = JSON.parse(answer.body ?? "null");
	const path = url.split("?")[0]!;
	if (route_of(path) && answer.status !== 204) expect(faults(answer_schema(path, method, answer.status), json), `${method} ${url} ${answer.status}`).toEqual([]);
	return { status: answer.status, headers: answer.headers, json };
}

const code = (called: Called) => (called.json as { error: { code: string } }).error.code;
const items = (called: Called) => (called.json as { items: Record<string, unknown>[] }).items;
const next = (called: Called) => (called.json as { next: string | null }).next;

const settings = (hosts: string[], more: Partial<TenantSettings> = {}): TenantSettings => ({
	name: hosts[0]!.split(".")[0]!,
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

const add = (standin: StandIn, name: string, more: Partial<TenantSettings> = {}) => call(standin, "POST", "/api/v1/tenants", { token: "admin", body: settings([`${name}.test`], { name, ...more }) });

describe("Paths: /health and /ready", () => {
	it("answer without a credential", () => {
		const standin = fresh();
		expect(call(standin, "GET", "/health").json).toEqual({ status: "ok" });
		expect(call(standin, "GET", "/ready").json).toEqual({ ready: true, why: null });
	});
});

describe("Credentials and scopes", () => {
	const reads = ["/api/v1/whoami", "/api/v1/cluster", "/api/v1/node", "/api/v1/openapi.json", "/api/v1/tenants", acme, `${acme}/paths`];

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
		expect(code(call(standin, "POST", "/api/v1/tenants", { token: "reader", body: settings(["new.test"]) }))).toBe("forbidden");
		const read = call(standin, "GET", acme, { token: "reader" });
		const put = call(standin, "PUT", acme, { token: "reader", body: settings(["x.test"]), headers: { "if-held": read.headers.etag! } });
		expect(code(put)).toBe("forbidden");
		expect(call(standin, "GET", acme, { token: "reader" }).json).toEqual(read.json);
		expect(items(call(standin, "GET", "/api/v1/tenants", { token: "reader" })).map(each => each.name)).toEqual(["acme"]);
	});

	it("answers whoami with the scopes of this service in force", () => {
		expect(call(fresh(), "GET", "/api/v1/whoami", { token: "admin" }).json).toEqual({ subject: "operator-1", name: "Stand-in operator", scopes: [read_scope, admin_scope] });
	});
});

describe("Changes", () => {
	it("carries a strong ETag on a read of a tenant, and a new one on each change", () => {
		const standin = fresh();
		const read = call(standin, "GET", acme, { token: "admin" });
		expect(read.headers.etag).toMatch(/^"[^"]+"$/);
		const changed = call(standin, "PUT", acme, { token: "admin", body: settings(["acme.org"]), headers: { "if-held": read.headers.etag! } });
		expect(changed.status).toBe(200);
		expect(changed.headers.etag).not.toBe(read.headers.etag);
		expect(changed.json).toEqual(call(standin, "GET", acme, { token: "admin" }).json);
		expect((changed.json as { hosts: string[] }).hosts).toEqual(["acme.org"]);
	});

	it("makes a change with no guard, and refuses one whose If-Held is not what is held as 412, changing nothing", () => {
		const standin = fresh();
		const read = call(standin, "GET", acme, { token: "admin" });
		expect(call(standin, "PUT", acme, { token: "admin", body: settings(["b.test"]) }).status).toBe(200);
		const after = call(standin, "GET", acme, { token: "admin" });
		for (const [method, body] of [["PUT", settings(["c.test"])], ["DELETE", undefined]] as const) {
			const stale = call(standin, method, acme, { token: "admin", body, headers: { "if-held": read.headers.etag! } });
			expect(stale.status, method).toBe(412);
			expect(code(stale)).toBe("aonbharr.not_held");
		}
		expect(call(standin, "GET", acme, { token: "admin" })).toEqual(after);
	});

	it("refuses a tag in If-Match, naming If-Held, and takes *", () => {
		const standin = fresh();
		const { etag } = call(standin, "GET", acme, { token: "admin" }).headers;
		const put = (match: string) => call(standin, "PUT", acme, { token: "admin", body: settings(["b.test"]), headers: { "if-match": match } });
		const refused = put(etag!);
		expect(code(refused)).toBe("invalid");
		expect((refused.json as { error: { message: string } }).error.message).toContain("If-Held");
		expect(put("*").status).toBe(200);
	});

	it("adds a tenant under an identity drawn for it, and refuses its name again as 409", () => {
		const standin = fresh();
		const added = add(standin, "beta");
		expect(added.status).toBe(201);
		expect(added.headers.etag).toMatch(/^"[^"]+"$/);
		expect((added.json as { id: string }).id).toMatch(/^[0-9a-f]{32}$/);
		expect(code(add(standin, "beta"))).toBe("duplicate");
		expect(code(add(standin, "Not-a-name"))).toBe("invalid");
	});

	it("ends a tenant for good: 204, then no such tenant, and its name free for another identity", () => {
		const standin = fresh();
		const { etag } = call(standin, "GET", acme, { token: "admin" }).headers;
		expect(call(standin, "DELETE", acme, { token: "admin", headers: { "if-held": etag! } }).status).toBe(204);
		expect(code(call(standin, "GET", acme, { token: "admin" }))).toBe("not_found");
		expect(code(call(standin, "DELETE", acme, { token: "admin" }))).toBe("not_found");
		expect((add(standin, "acme").json as { id: string }).id).not.toBe(acme_id);
	});

	it("tells a spread that is short in the header and the body, on 200 or 201 and never 204", () => {
		const standin = fresh({ spread: { held: 1, sought: 3 } });
		const put = call(standin, "PUT", acme, { token: "admin", body: settings(["a.test"]) });
		const ended = call(standin, "DELETE", acme, { token: "admin" });
		for (const [called, status] of [[add(standin, "beta"), 201], [put, 200], [ended, 200]] as const) {
			expect(called.status).toBe(status);
			expect(called.headers["tir-spread"]).toBe("held=1, sought=3");
			expect((called.json as { spread: unknown }).spread).toEqual({ held: 1, sought: 3 });
		}
		expect(ended.json).toEqual({ spread: { held: 1, sought: 3 } });
	});

	it("says where each claim stands: confirmed, waiting, or taken by another", () => {
		const standin = fresh({ waiting: ["later.test"] });
		const added = add(standin, "beta", { hosts: ["beta.test", "later.test", "acme.org"] });
		expect((added.json as { claims: unknown }).claims).toEqual({ name: "confirmed", hosts: { "beta.test": "confirmed", "later.test": "waiting", "acme.org": "taken by another" } });
	});

	it("shows a tenant that cannot be read whole by its identity and why, with no ETag; it can be ended and not changed", () => {
		const id = "f".repeat(32);
		const standin = fresh({ unreadable: { [id]: "2 of its entries cannot be read" } });
		const shown = { id, unreadable: "2 of its entries cannot be read" };
		expect(items(call(standin, "GET", "/api/v1/tenants?sort=name", { token: "reader" }))[1]).toEqual(shown);
		const read = call(standin, "GET", `/api/v1/tenants/${id}`, { token: "admin" });
		expect(read.json).toEqual(shown);
		expect(read.headers.etag).toBeUndefined();
		expect(code(call(standin, "PUT", `/api/v1/tenants/${id}`, { token: "admin", body: settings(["a.test"]) }))).toBe("invalid");
		expect(call(standin, "DELETE", `/api/v1/tenants/${id}`, { token: "admin" }).status).toBe(204);
		expect(items(call(standin, "GET", "/api/v1/tenants", { token: "reader" }))).toHaveLength(1);
	});

	it("refuses a body not understood whole: unknown fields, missing ones, wrong kinds, not JSON, and past the bound as 413", () => {
		const standin = fresh();
		const etag = call(standin, "GET", acme, { token: "admin" }).headers.etag!;
		const put = (options: { body?: unknown; raw?: string }) => call(standin, "PUT", acme, { token: "admin", headers: { "if-held": etag }, ...options });
		const before = call(standin, "GET", acme, { token: "admin" }).json;
		for (const body of [{ ...settings(["a.test"]), colour: "red" }, { hosts: ["a.test"] }, { ...settings(["a.test"]), entries_max: "many" }, { ...settings(["a.test"]), id: "other" }])
			expect(code(put({ body })), JSON.stringify(body)).toBe("invalid");
		expect(code(put({ raw: "{" }))).toBe("invalid");
		const large = put({ raw: JSON.stringify({ ...settings(["a.test"]), cache: "x".repeat(body_max_bytes) }) });
		expect(large.status).toBe(413);
		expect(code(large)).toBe("invalid");
		expect(call(standin, "GET", acme, { token: "admin" }).json).toEqual(before);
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
			seen.push(...items(page).map(each => each.name));
			cursor = next(page);
		} while (cursor !== null);
		return seen;
	};

	it("reads every item once, in pages, by the cursor it was given", () => {
		const whole = items(call(many(), "GET", "/api/v1/tenants", { token: "reader" })).map(each => each.name);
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

	it("sorts the whole list, descending by -, a listed field in its listed order, a tie broken by the next field or the id, across pages", () => {
		const standin = many();
		expect(all(standin, "/api/v1/tenants?sort=-name", 4)).toEqual(["t8", "t7", "t6", "t5", "t4", "t3", "t2", "t1", "t0", "acme"]);
		expect(all(standin, "/api/v1/tenants?sort=durability", 4)).toEqual(["t0", "t3", "t6", "acme", "t1", "t2", "t4", "t5", "t7", "t8"]);
		expect(all(standin, "/api/v1/tenants?sort=-entries_max,name", 4)).toEqual(["acme", "t7", "t4", "t1", "t8", "t5", "t2", "t6", "t3", "t0"]);
	});

	it("lists a directory as its path alone, and a file with its version", () => {
		const got = items(call(fresh(), "GET", `${acme}/paths?under=/`, { token: "reader" }));
		expect(got.find(each => each.path === "/assets/")).toEqual({ path: "/assets/" });
		expect(got.find(each => each.path === "/index.html")).toHaveProperty("version");
	});

	it("sorts a null after every value, either way, and passes it by no filter on its field", () => {
		const standin = fresh();
		const paths = (query: string) => items(call(standin, "GET", `${acme}/paths?under=/&${query}`, { token: "reader" })).map(each => each.path);
		expect(paths("sort=length")).toEqual(["/config.json", "/index.html", "/assets/"]);
		expect(paths("sort=-length")).toEqual(["/index.html", "/config.json", "/assets/"]);
		expect(paths("filter[length][gte]=0")).toEqual(["/config.json", "/index.html"]);
	});

	it("filters by value, by any of several, by a range, and by text, keeping what passes them all", () => {
		const standin = many();
		const ids = (query: string) => all(standin, `/api/v1/tenants?${query}`, 2);
		expect(ids("filter[durability]=replicated")).toEqual(["t0", "t3", "t6"]);
		expect(ids("filter[name]=t1,t2,none")).toEqual(["t1", "t2"]);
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
		const first = call(standin, "GET", "/api/v1/tenants?sort=-name&limit=2", { token: "reader" });
		const cursor = encodeURIComponent(next(first)!);
		expect(call(standin, "GET", `/api/v1/tenants?sort=-name&limit=5&cursor=${cursor}`, { token: "reader" }).status).toBe(200);
		expect(code(call(standin, "GET", `/api/v1/tenants?sort=name&limit=2&cursor=${cursor}`, { token: "reader" }))).toBe("invalid");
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
		const under = (dir: string) => items(call(standin, "GET", `${acme}/paths?under=${encodeURIComponent(dir)}`, { token: "reader" })).map(each => each.path);
		expect(under("/")).toEqual(["/assets/", "/config.json", "/index.html"]);
		expect(under("/assets/")).toEqual(["/assets/app.js", "/assets/site.css"]);
		expect(under("/none/")).toEqual([]);
		expect(code(call(standin, "GET", `${acme}/paths?under=/index.html`, { token: "reader" }))).toBe("invalid");
		expect(code(call(standin, "GET", "/api/v1/tenants/none/paths", { token: "reader" }))).toBe("not_found");
	});
});

describe("Every request and answer", () => {
	it("answers no such route or resource as 404 not_found", () => {
		const standin = fresh();
		for (const url of ["/api/v1/nothing", "/api/v1/tenants/none", `${acme}/keys`, "/api/v2/whoami"]) expect(code(call(standin, "GET", url, { token: "admin" })), url).toBe("not_found");
		expect(code(call(standin, "PATCH", acme, { token: "admin" }))).toBe("not_found");
	});

	it("refuses a parameter a route does not take", () => {
		const standin = fresh();
		for (const url of ["/api/v1/whoami?all=1", "/api/v1/node?x=1", `${acme}?full=1`]) expect(code(call(standin, "GET", url, { token: "admin" })), url).toBe("invalid");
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
		expect((await api.tenants(undefined)).items.map(each => each.id)).toEqual([acme_id]);
		const { id } = await api.add_tenant(settings(["beta.test"]));
		const read = await api.tenant(id);
		await api.change_tenant(id, settings(["beta.org"]), read.etag);
		const changed = await api.tenant(id);
		expect(changed.value).toHaveProperty("hosts", ["beta.org"]);
		await expect(api.end_tenant(id, read.etag)).rejects.toHaveProperty("code", not_held);
		await api.end_tenant(id, changed.etag);
		expect((await api.tenants(undefined)).items).toHaveLength(1);
		expect((await api.paths(acme_id, "/assets/", undefined)).items.map(each => each.path)).toEqual(["/assets/app.js", "/assets/site.css"]);
		expect(new Set(asked)).toEqual(
			new Set(["GET /whoami", "GET /cluster", "GET /node", "GET /tenants", "POST /tenants", "GET /tenants/{tenant}", "PUT /tenants/{tenant}", "DELETE /tenants/{tenant}", "GET /tenants/{tenant}/paths"]),
		);
	});
});

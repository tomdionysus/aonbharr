//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A stand-in for the operations API under `npm run dev`, until aonbharrd serves it: the common
// resources (whoami, cluster, node), the tenants and a listing, held in memory and lost when Vite
// stops. It is never built into the dashboard. It answers as ../tir-admin/docs/admin-api.md says
// every service does: errors on its one code table, pages of `{items, next}` by `?cursor=&limit=`
// (a limit cut to the ceiling, one not a whole number from 1 refused), a strong ETag on each read
// of a tenant, PUT refused 428 without If-Match and 412 with a stale one, unknown fields and bodies
// past the bound refused, and no-store on every answer. AONBHARR_URL sends the requests to a
// running node instead.

import type { IncomingMessage, ServerResponse } from "node:http";
import type { Plugin } from "vite";

type Tenant = Record<string, unknown> & { id: string };

const tenants = new Map<string, { record: Tenant; version: number }>();

tenants.set("acme", {
	version: 1,
	record: {
		id: "acme",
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

const limit_ceiling = 1000;

// The cursor is the last item's key, in the order of the keys' bytes.
class Refused extends Error {
	constructor(
		readonly status: number,
		readonly code: string,
		message: string,
	) {
		super(message);
	}
}

function page<T>(items: T[], key: (item: T) => string, url: URL) {
	const asked = url.searchParams.get("limit");
	if (asked !== null && !/^[1-9][0-9]*$/.test(asked)) throw new Refused(400, "invalid", "the limit is not a whole number from 1");
	const limit = Math.min(asked === null ? 100 : Number(asked), limit_ceiling);
	const cursor = url.searchParams.get("cursor");
	const after = items.filter(item => cursor === null || key(item) > cursor);
	const shown = after.slice(0, limit);
	return { items: shown, next: after.length > limit ? key(shown[shown.length - 1]!) : null };
}

const paths = [
	{ path: "/assets/", version: { stamp: "17", node: "n1" } },
	{ path: "/config.json", version: { stamp: "12", node: "n1" }, length: 412, media_type: "application/json", modified: 1765584000, access: "everyone", principal: "deploy" },
	{ path: "/index.html", version: { stamp: "11", node: "n2" }, length: 1830, media_type: "text/html", modified: 1765584000, access: "everyone", principal: "deploy" },
];

function answer(response: ServerResponse, status: number, body?: unknown, etag?: string) {
	if (etag) response.setHeader("ETag", etag);
	response.statusCode = status;
	response.setHeader("Cache-Control", "no-store");
	if (body === undefined) return response.end();
	response.setHeader("Content-Type", "application/json");
	response.end(JSON.stringify(body));
}

const refuse = (response: ServerResponse, status: number, code: string, message: string) => answer(response, status, { error: { code, message } });

const settings_fields = ["hosts", "durability", "entries_max", "upload_max", "cache", "index", "fallback", "fallback_except", "headers"];

// A tenant's settings, and nothing else: a body past the bound, not JSON or naming a field the
// route does not take is refused whole.
async function body(request: IncomingMessage, fields: string[]): Promise<Record<string, unknown>> {
	let text = "";
	for await (const chunk of request) {
		text += chunk;
		if (text.length > 65536) throw new Refused(413, "invalid", "the body is larger than the route takes");
	}
	let parsed: unknown;
	try {
		parsed = JSON.parse(text);
	} catch {
		throw new Refused(400, "invalid", "the body is not JSON");
	}
	if (typeof parsed !== "object" || parsed === null || Array.isArray(parsed)) throw new Refused(400, "invalid", "the body is not an object");
	const unknown = Object.keys(parsed).filter(field => !fields.includes(field));
	if (unknown.length > 0) throw new Refused(400, "invalid", `fields the route does not take: ${unknown.join(", ")}`);
	return parsed as Record<string, unknown>;
}

const etag_of = (held: { version: number }) => `"${held.version}"`;

async function handle(request: IncomingMessage, response: ServerResponse) {
	const url = new URL(request.url ?? "/", "http://standin");
	const method = request.method ?? "GET";
	const route = url.pathname.split("/").slice(3).map(decodeURIComponent);

	if (method === "GET" && url.pathname === "/api/v1/whoami") return answer(response, 200, { subject: "operator-1", name: "Stand-in operator", scopes: ["aonbharr:read", "aonbharr:admin"] });
	if (method === "GET" && url.pathname === "/api/v1/cluster")
		return answer(response, 200, {
			id: "aonbharr",
			items: ["n1", "n2", "n3"].map((id, at) => ({ id, address: `192.0.2.${at + 1}:7400`, state: at === 2 ? "down" : "up", version: "stand-in" })),
			next: null,
		});
	if (method === "GET" && url.pathname === "/api/v1/node")
		return answer(response, 200, {
			id: "n1",
			version: "stand-in",
			uptime_s: Math.round(process.uptime()),
			checks: [
				{ name: "tenants", ok: true, detail: null },
				{ name: "listeners", ok: false, detail: "not serving yet" },
			],
		});
	if (route[0] !== "tenants") return refuse(response, 404, "not_found", "no such path in the stand-in");

	if (route.length === 1 && method === "GET") return answer(response, 200, page([...tenants.values()].map(held => held.record), tenant => tenant.id, url));
	if (route.length === 1 && method === "POST") {
		const record = (await body(request, ["id", ...settings_fields])) as Tenant;
		if (!/^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?$/.test(String(record.id))) return refuse(response, 400, "invalid", "the id is not a tenant id");
		if (tenants.has(record.id)) return refuse(response, 409, "duplicate", "a tenant of that id is held, retired ones included");
		const held = { version: 1, record: { ...record, upload_keys: [] } };
		tenants.set(record.id, held);
		return answer(response, 201, held.record, etag_of(held));
	}

	const held = tenants.get(route[1] ?? "");
	if (!held) return refuse(response, 404, "not_found", "no tenant of that id");
	if (route.length === 2 && method === "GET") return answer(response, 200, held.record, etag_of(held));
	if (route.length === 2 && method === "PUT") {
		if (request.headers["if-match"] === undefined) return refuse(response, 428, "if_match_required", "a change names the version it was read at");
		if (request.headers["if-match"] !== etag_of(held)) return refuse(response, 412, "changed", "the tenant has changed since it was read");
		const settings = await body(request, settings_fields);
		held.record = { ...held.record, ...settings, id: held.record.id, upload_keys: held.record.upload_keys };
		held.version += 1;
		return answer(response, 200, held.record, etag_of(held));
	}
	if (route.length === 3 && route[2] === "paths" && method === "GET") {
		const under = url.searchParams.get("under") ?? "/";
		return answer(response, 200, page(under === "/" ? paths : [], item => item.path, url));
	}
	return refuse(response, 404, "not_found", "no such route");
}

export function standin(): Plugin {
	return {
		name: "aonbharr-standin",
		apply: "serve",
		configureServer(server) {
			server.middlewares.use("/api/v1", (request, response) => {
				request.url = "/api/v1" + (request.url ?? "");
				handle(request, response).catch((error: unknown) =>
					error instanceof Refused ? refuse(response, error.status, error.code, error.message) : refuse(response, 400, "invalid", "the stand-in could not read the request"),
				);
			});
		},
	};
}

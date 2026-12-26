//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The screens in a real browser against a fresh stand-in each, the stand-in being held to the
// contract by standin.test.ts: the Overview of the node, its checks and the members; the tenants and
// one tenant; finding and ordering them over the whole list, not the page shown ("Lists"); adding one; a change refused as changed, not made over another's, when another changed
// the tenant meanwhile (admin-api.md, "Changes"), said in the form beside Save and mended by reading theirs; what changes offered only with aonbharr:admin; and
// a tenant's paths a directory at a time, up and down.

import { cleanup, fireEvent, render, screen, waitFor } from "@testing-library/react";
import { createMemoryRouter, RouterProvider } from "react-router";
import { ApiContext } from "tir-admin-ui";
import { afterEach, describe, expect, it } from "vitest";

import document from "../../aonbharr/admin/openapi.json";
import { admin_scope, read_scope, StandIn, standin_fetch } from "../standin/standin";
import { AonbharrApi } from "./api";
import { screens } from "./screens";

afterEach(cleanup);

// No test steps time, so no request is given up.
const never = { after: () => () => {} };

const fresh = () => new StandIn({ tokens: { admin: [read_scope, admin_scope], admin_alone: [admin_scope], reader: [read_scope] }, uptime: () => 42, document });

function dashboard(standin: StandIn, at: string, token = "admin") {
	const api = new AonbharrApi(standin_fetch(standin), never, "", async () => token);
	const router = createMemoryRouter(screens(false), { initialEntries: [at] });
	render(
		<ApiContext value={api}>
			<RouterProvider router={router} />
		</ApiContext>,
	);
	return router;
}

const row = async (text: string) => (await screen.findByText(text)).closest("tr")!;

describe("The Overview", () => {
	it("shows the node that answered, its checks, and the members of the cluster", async () => {
		dashboard(fresh(), "/");
		expect(await screen.findByText("42 s")).toBeTruthy();
		expect((await screen.findByText("listeners")).closest("li")!.textContent).toContain("not serving yet");
		for (const id of ["n2", "n3"]) expect(await screen.findByText(id)).toBeTruthy();
		expect((await row("192.0.2.3:7400")).textContent).toContain("down");
	});
});

// The contract's "Scopes": aonbharr:admin includes aonbharr:read.
describe("The sections", () => {
	it("are all there for a reader, and for one who holds aonbharr:admin alone", async () => {
		for (const token of ["reader", "admin_alone"]) {
			dashboard(fresh(), "/", token);
			for (const name of ["Overview", "Tenants"]) expect(await screen.findByRole("link", { name }), token).toBeTruthy();
			cleanup();
		}
	});
});

describe("The tenants", () => {
	it("lists the tenants and opens one", async () => {
		const router = dashboard(fresh(), "/tenants");
		fireEvent.click(await row("acme"));
		await waitFor(() => expect(router.state.location.pathname).toBe("/tenants/acme"));
		expect(await screen.findByText("acme.org, www.acme.org")).toBeTruthy();
		expect((await row("referrer-policy")).textContent).toContain("no-referrer");
		expect((await row("deploy")).textContent).toContain("/");
	});

	// 121 tenants, so more than the page of 100 the screen asks for.
	const many = () => {
		const standin = fresh();
		for (let at = 0; at < 120; ++at) {
			const id = `t${String(at).padStart(3, "0")}`;
			const body = { id, hosts: [`host-${at}.test`], durability: at === 119 ? "replicated" : "durable", entries_max: 1, upload_max: 1, cache: "", index: "", fallback: "", fallback_except: [], headers: {} };
			expect(standin.answer({ method: "POST", url: "/api/v1/tenants", headers: { authorization: "Bearer admin" }, body: JSON.stringify(body) }).status).toBe(201);
		}
		return standin;
	};
	const shown = () => [...screen.getByRole("table", { name: "Tenants" }).querySelectorAll("tbody tr")].map(each => each.querySelector("td")!.textContent);
	const find = (text: string) => fireEvent.change(screen.getByLabelText("Find in Tenants"), { target: { value: text } });

	it("finds a tenant past the page shown, by its id and by a host, in any case", async () => {
		dashboard(many(), "/tenants");
		await row("acme");
		expect(screen.queryByText("t119")).toBeNull();
		find("T119");
		await waitFor(() => expect(shown()).toEqual(["t119"]));
		find("HOST-117.");
		await waitFor(() => expect(shown()).toEqual(["t117"]));
		find("");
		await waitFor(() => expect(shown()).toHaveLength(100));
	});

	it("reads on to the next page of what a search found", async () => {
		dashboard(many(), "/tenants");
		await row("acme");
		find("host-");
		await waitFor(() => expect(shown()[0]).toBe("t000"));
		fireEvent.click(screen.getByRole("button", { name: "Next" }));
		await waitFor(() => expect(shown()).toHaveLength(20));
		expect(shown()[19]).toBe("t119");
	});

	it("orders the whole list by a column, not the page shown", async () => {
		dashboard(many(), "/tenants");
		await row("acme");
		fireEvent.click(screen.getByRole("button", { name: "Id" }));
		await waitFor(() => expect(shown()[0]).toBe("t119"));
		fireEvent.click(screen.getByRole("button", { name: "Durability" }));
		await waitFor(() => expect(shown().slice(0, 2)).toEqual(["t119", "acme"]));
	});

	it("adds a tenant and shows it as added", async () => {
		const standin = fresh();
		const router = dashboard(standin, "/tenants/new");
		fireEvent.change(await screen.findByLabelText("Id"), { target: { value: "beta" } });
		fireEvent.change(screen.getByLabelText("Hosts, one to a line"), { target: { value: "beta.test\nwww.beta.test" } });
		fireEvent.click(screen.getByRole("button", { name: "Save" }));
		await waitFor(() => expect(router.state.location.pathname).toBe("/tenants/beta"));
		expect(await screen.findByText("beta.test, www.beta.test")).toBeTruthy();
		const held = standin.answer({ method: "GET", url: "/api/v1/tenants/beta", headers: { authorization: "Bearer reader" }, body: "" });
		expect(JSON.parse(held.body!).hosts).toEqual(["beta.test", "www.beta.test"]);
		expect(JSON.parse(held.body!).durability).toBe("replicated");
	});

	it("offers every level of the contract, one copy included", async () => {
		const standin = fresh();
		const router = dashboard(standin, "/tenants/new");
		fireEvent.change(await screen.findByLabelText("Id"), { target: { value: "beta" } });
		fireEvent.change(screen.getByLabelText("Hosts, one to a line"), { target: { value: "beta.test" } });
		const level = screen.getByLabelText("Uploads acknowledged when") as HTMLSelectElement;
		expect([...level.options].map(option => option.value)).toEqual(["persisted", "replicated", "durable"]);
		fireEvent.change(level, { target: { value: "persisted" } });
		fireEvent.click(screen.getByRole("button", { name: "Save" }));
		await waitFor(() => expect(router.state.location.pathname).toBe("/tenants/beta"));
		const held = standin.answer({ method: "GET", url: "/api/v1/tenants/beta", headers: { authorization: "Bearer reader" }, body: "" });
		expect(JSON.parse(held.body!).durability).toBe("persisted");
	});

	it("refuses a change as changed when another changed the tenant since it was read, and keeps theirs", async () => {
		const standin = fresh();
		dashboard(standin, "/tenants/acme");
		fireEvent.click(await screen.findByRole("button", { name: "Change" }));
		fireEvent.change(await screen.findByLabelText("Hosts, one to a line"), { target: { value: "mine.test" } });

		const as_admin = { authorization: "Bearer admin" };
		const read = standin.answer({ method: "GET", url: "/api/v1/tenants/acme", headers: as_admin, body: "" });
		const theirs = { ...JSON.parse(read.body!), hosts: ["theirs.test"] };
		delete theirs.id;
		delete theirs.upload_keys;
		const changed = standin.answer({ method: "PUT", url: "/api/v1/tenants/acme", headers: { ...as_admin, "if-match": read.headers.etag! }, body: JSON.stringify(theirs) });
		expect(changed.status).toBe(200);

		fireEvent.click(screen.getByRole("button", { name: "Save" }));
		// At the foot of a long form, where the person is.
		const refused = await screen.findByRole("alert");
		expect(refused.textContent).toMatch(/somebody else changed this tenant/i);
		expect(refused.closest("form")).toBe(screen.getByRole("button", { name: "Save" }).closest("form"));
		expect((screen.getByLabelText("Hosts, one to a line") as HTMLTextAreaElement).value).toBe("mine.test");
		const after = standin.answer({ method: "GET", url: "/api/v1/tenants/acme", headers: as_admin, body: "" });
		expect(JSON.parse(after.body!).hosts).toEqual(["theirs.test"]);

		fireEvent.click(screen.getByRole("button", { name: "Reload" }));
		await waitFor(() => expect((screen.getByLabelText("Hosts, one to a line") as HTMLTextAreaElement).value).toBe("theirs.test"));
		expect(screen.queryByRole("alert")).toBeNull();
		fireEvent.change(screen.getByLabelText("Hosts, one to a line"), { target: { value: "mine.test" } });
		fireEvent.click(screen.getByRole("button", { name: "Save" }));
		expect(await screen.findByText("Saved")).toBeTruthy();
	});

	it("says beside Save why a tenant was not added", async () => {
		dashboard(fresh(), "/tenants/new");
		fireEvent.change(await screen.findByLabelText("Id"), { target: { value: "acme" } });
		fireEvent.change(screen.getByLabelText("Hosts, one to a line"), { target: { value: "beta.test" } });
		fireEvent.click(screen.getByRole("button", { name: "Save" }));
		expect((await screen.findByRole("alert")).closest("form")).toBe(screen.getByRole("button", { name: "Save" }).closest("form"));
	});

	it("says none for a tenant with no Cache-Control of its own", async () => {
		const standin = fresh();
		const body = { id: "plain", hosts: ["plain.test"], durability: "durable", entries_max: 1, upload_max: 1, cache: "", index: "index.html", fallback: "/index.html", fallback_except: ["/assets/"], headers: {} };
		expect(standin.answer({ method: "POST", url: "/api/v1/tenants", headers: { authorization: "Bearer admin" }, body: JSON.stringify(body) }).status).toBe(201);
		dashboard(standin, "/tenants/plain");
		expect((await screen.findByText("Cache-Control by default")).parentElement!.textContent).toContain("none");
	});

	it("offers adding and changing only to one who holds aonbharr:admin", async () => {
		const standin = fresh();
		dashboard(standin, "/tenants/acme", "reader");
		expect(await screen.findByRole("link", { name: "Paths" })).toBeTruthy();
		expect(await screen.findByText("acme.org, www.acme.org")).toBeTruthy();
		expect(screen.queryByRole("button", { name: "Change" })).toBeNull();
		cleanup();
		dashboard(standin, "/tenants", "reader");
		expect(await row("acme")).toBeTruthy();
		expect(screen.queryByRole("link", { name: "Add a tenant" })).toBeNull();
		cleanup();
		dashboard(standin, "/tenants", "admin");
		expect(await screen.findByRole("link", { name: "Add a tenant" })).toBeTruthy();
	});
});

describe("A tenant's paths", () => {
	it("lists one directory at a time, into a directory and up again", async () => {
		const router = dashboard(fresh(), "/tenants/acme/paths");
		expect((await row("/index.html")).textContent).toContain("text/html");
		fireEvent.click(await row("/config.json"));
		expect(router.state.location.search).toBe("");
		fireEvent.click(await row("/assets/"));
		expect((await row("/assets/app.js")).textContent).toContain("52011");
		expect(router.state.location.search).toBe("?under=%2Fassets%2F");
		expect(screen.queryByText("/index.html")).toBeNull();
		fireEvent.click(screen.getByRole("button", { name: "Up" }));
		expect(await row("/index.html")).toBeTruthy();
	});
});

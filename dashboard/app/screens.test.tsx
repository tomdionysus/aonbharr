//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The screens in a real browser against a fresh stand-in each, the stand-in being held to the
// contract by standin.test.ts: the Overview of the node, its checks and the members; the tenants and
// one tenant; finding and ordering them over the whole list, not the page shown ("Lists"); adding one; a change refused where the node that answers holds another version
// than the one read (admin-api.md, "Changes"), said in the form beside Save and mended by reading theirs; ending one, asked first; where its claims
// stand; one that cannot be read whole; a change that has not reached every node it is meant for; what changes offered only with aonbharr:admin; and
// a tenant's paths a directory at a time, up and down.

import { cleanup, fireEvent, render, screen, waitFor } from "@testing-library/react";
import { createMemoryRouter, RouterProvider } from "react-router";
import { ApiContext } from "tir-admin-ui";
import { afterEach, describe, expect, it } from "vitest";

import document from "../../aonbharr/admin/openapi.json";
import { acme_id, admin_scope, read_scope, StandIn, type StandInOptions, standin_fetch } from "../standin/standin";
import { AonbharrApi } from "./api";
import { screens } from "./screens";

afterEach(cleanup);

// No test steps time, so no request is given up.
const never = { after: () => () => {} };

const fresh = (more: Partial<StandInOptions> = {}) => new StandIn({ tokens: { admin: [read_scope, admin_scope], admin_alone: [admin_scope], reader: [read_scope] }, uptime: () => 42, document, ...more });
const acme = `/tenants/${acme_id}`;
const as_admin = { authorization: "Bearer admin" };

// What the stand-in holds of a tenant, by its name.
const held_as = (standin: StandIn, name: string) => {
	const page = standin.answer({ method: "GET", url: `/api/v1/tenants?filter[name]=${name}`, headers: as_admin, body: "" });
	return JSON.parse(page.body!).items[0];
};
const plain = (name: string, hosts: string[]) => ({ name, hosts, durability: "durable", entries_max: 1, upload_max: 1, cache: "", index: "", fallback: "", fallback_except: [], headers: {} });
const added = (standin: StandIn, body: unknown): string => {
	const answer = standin.answer({ method: "POST", url: "/api/v1/tenants", headers: as_admin, body: JSON.stringify(body) });
	expect(answer.status).toBe(201);
	return JSON.parse(answer.body!).id;
};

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

const document_text = () => window.document.body.textContent;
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
		await waitFor(() => expect(router.state.location.pathname).toBe(acme));
		expect(await screen.findByRole("heading", { name: "Tenant acme" })).toBeTruthy();
		expect((await row("www.acme.org")).textContent).toContain("confirmed");
		expect((await row("referrer-policy")).textContent).toContain("no-referrer");
		expect((await row("deploy")).textContent).toContain("/");
	});

	// 121 tenants, so more than the page of 100 the screen asks for.
	const many = () => {
		const standin = fresh();
		for (let at = 0; at < 120; ++at) {
			const name = `t${String(at).padStart(3, "0")}`;
			added(standin, { ...plain(name, [`host-${at}.test`]), durability: at === 119 ? "replicated" : "durable" });
		}
		return standin;
	};
	const shown = () => [...screen.getByRole("table", { name: "Tenants" }).querySelectorAll("tbody tr")].map(each => each.querySelector("td")!.textContent);
	const find = (text: string) => fireEvent.change(screen.getByLabelText("Find in Tenants"), { target: { value: text } });

	it("finds a tenant past the page shown, by its name and by a host, in any case", async () => {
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
		fireEvent.click(screen.getByRole("button", { name: "Name" }));
		await waitFor(() => expect(shown()[0]).toBe("t119"));
		fireEvent.click(screen.getByRole("button", { name: "Durability" }));
		await waitFor(() => expect(shown().slice(0, 2)).toEqual(["t119", "acme"]));
	});

	it("adds a tenant and shows it as added", async () => {
		const standin = fresh();
		const router = dashboard(standin, "/tenants/new");
		fireEvent.change(await screen.findByLabelText("Name"), { target: { value: "beta" } });
		fireEvent.change(screen.getByLabelText("Hosts, one to a line"), { target: { value: "beta.test\nwww.beta.test" } });
		fireEvent.click(screen.getByRole("button", { name: "Save" }));
		expect(await screen.findByRole("heading", { name: "Tenant beta" })).toBeTruthy();
		expect(router.state.location.pathname).toBe(`/tenants/${held_as(standin, "beta").id}`);
		expect(await row("www.beta.test")).toBeTruthy();
		expect(held_as(standin, "beta").hosts).toEqual(["beta.test", "www.beta.test"]);
		expect(held_as(standin, "beta").durability).toBe("replicated");
	});

	it("offers every level of the contract, one copy included", async () => {
		const standin = fresh();
		dashboard(standin, "/tenants/new");
		fireEvent.change(await screen.findByLabelText("Name"), { target: { value: "beta" } });
		fireEvent.change(screen.getByLabelText("Hosts, one to a line"), { target: { value: "beta.test" } });
		const level = screen.getByLabelText("Uploads acknowledged when") as HTMLSelectElement;
		expect([...level.options].map(option => option.value)).toEqual(["persisted", "replicated", "durable"]);
		fireEvent.change(level, { target: { value: "persisted" } });
		fireEvent.click(screen.getByRole("button", { name: "Save" }));
		expect(await screen.findByRole("heading", { name: "Tenant beta" })).toBeTruthy();
		expect(held_as(standin, "beta").durability).toBe("persisted");
	});

	it("refuses a change where another version is held than the one read, and keeps theirs", async () => {
		const standin = fresh();
		dashboard(standin, acme);
		fireEvent.click(await screen.findByRole("button", { name: "Change" }));
		fireEvent.change(await screen.findByLabelText("Hosts, one to a line"), { target: { value: "mine.test" } });

		const theirs = standin.answer({ method: "PUT", url: `/api/v1${acme}`, headers: as_admin, body: JSON.stringify(plain("acme", ["theirs.test"])) });
		expect(theirs.status).toBe(200);

		fireEvent.click(screen.getByRole("button", { name: "Save" }));
		// At the foot of a long form, where the person is.
		const refused = await screen.findByRole("alert");
		expect(refused.textContent).toMatch(/this node holds a different version/i);
		expect(refused.closest("form")).toBe(screen.getByRole("button", { name: "Save" }).closest("form"));
		expect((screen.getByLabelText("Hosts, one to a line") as HTMLTextAreaElement).value).toBe("mine.test");
		expect(held_as(standin, "acme").hosts).toEqual(["theirs.test"]);

		fireEvent.click(screen.getByRole("button", { name: "Reload" }));
		await waitFor(() => expect((screen.getByLabelText("Hosts, one to a line") as HTMLTextAreaElement).value).toBe("theirs.test"));
		expect(screen.queryByRole("alert")).toBeNull();
		fireEvent.change(screen.getByLabelText("Hosts, one to a line"), { target: { value: "mine.test" } });
		fireEvent.click(screen.getByRole("button", { name: "Save" }));
		expect(await screen.findByText("Saved")).toBeTruthy();
	});

	it("says beside Save why a tenant was not added", async () => {
		dashboard(fresh(), "/tenants/new");
		fireEvent.change(await screen.findByLabelText("Name"), { target: { value: "acme" } });
		fireEvent.change(screen.getByLabelText("Hosts, one to a line"), { target: { value: "beta.test" } });
		fireEvent.click(screen.getByRole("button", { name: "Save" }));
		expect((await screen.findByRole("alert")).closest("form")).toBe(screen.getByRole("button", { name: "Save" }).closest("form"));
	});

	it("says none for a tenant with no Cache-Control of its own", async () => {
		const standin = fresh();
		dashboard(standin, `/tenants/${added(standin, plain("plain", ["plain.test"]))}`);
		expect((await screen.findByText("Cache-Control by default")).parentElement!.textContent).toContain("none");
	});

	it("gives a tenant another name", async () => {
		const standin = fresh();
		dashboard(standin, acme);
		fireEvent.click(await screen.findByRole("button", { name: "Change" }));
		fireEvent.change(await screen.findByLabelText("Name"), { target: { value: "summit" } });
		fireEvent.click(screen.getByRole("button", { name: "Save" }));
		expect(await screen.findByRole("heading", { name: "Tenant summit" })).toBeTruthy();
		expect(held_as(standin, "summit").id).toBe(acme_id);
	});

	it("ends a tenant only once asked and answered, and goes back to the list", async () => {
		const standin = fresh();
		const router = dashboard(standin, acme);
		fireEvent.click(await screen.findByRole("button", { name: "End" }));
		expect(await screen.findByRole("dialog", { name: "End the tenant acme" })).toBeTruthy();
		fireEvent.click(screen.getByRole("button", { name: "Cancel" }));
		await waitFor(() => expect(screen.queryByRole("dialog")).toBeNull());
		expect(held_as(standin, "acme")).toBeTruthy();

		fireEvent.click(screen.getByRole("button", { name: "End" }));
		fireEvent.click(await screen.findByRole("button", { name: "End the tenant" }));
		await waitFor(() => expect(router.state.location.pathname).toBe("/tenants"));
		expect(await screen.findByText("No tenants yet")).toBeTruthy();
		expect(held_as(standin, "acme")).toBeUndefined();
	});

	it("does not end a tenant held in another version than the one shown, and shows the one held", async () => {
		const standin = fresh();
		dashboard(standin, acme);
		await row("www.acme.org");
		expect(standin.answer({ method: "PUT", url: `/api/v1${acme}`, headers: as_admin, body: JSON.stringify(plain("acme", ["theirs.test"])) }).status).toBe(200);
		fireEvent.click(screen.getByRole("button", { name: "End" }));
		fireEvent.click(await screen.findByRole("button", { name: "End the tenant" }));
		expect((await screen.findByRole("alert")).textContent).toMatch(/was not ended/i);
		expect(await row("theirs.test")).toBeTruthy();
		expect(held_as(standin, "acme")).toBeTruthy();
	});

	it("says of the name and of each host where its claim stands, and the worst of them in the list", async () => {
		const standin = fresh({ waiting: ["later.test"] });
		const id = added(standin, plain("beta", ["beta.test", "later.test", "acme.org"]));
		dashboard(standin, `/tenants/${id}`);
		expect((await row("beta.test")).textContent).toContain("confirmed");
		expect((await row("later.test")).textContent).toContain("waiting");
		expect((await row("acme.org")).textContent).toContain("taken by another");
		cleanup();
		dashboard(standin, "/tenants");
		expect((await row("beta")).textContent).toContain("taken by another");
		expect((await row("acme")).textContent).toContain("confirmed");
	});

	it("shows a tenant that cannot be read whole with the reason, to be ended and not changed", async () => {
		const id = "f".repeat(32);
		const standin = fresh({ unreadable: { [id]: "2 of its entries cannot be read" } });
		dashboard(standin, "/tenants");
		expect((await row(id)).textContent).toContain("2 of its entries cannot be read");
		cleanup();
		const router = dashboard(standin, `/tenants/${id}`);
		fireEvent.click(await screen.findByRole("button", { name: "End" }));
		expect(screen.queryByRole("button", { name: "Change" })).toBeNull();
		fireEvent.click(await screen.findByRole("button", { name: "End the tenant" }));
		await waitFor(() => expect(router.state.location.pathname).toBe("/tenants"));
	});

	it("says a change is saved, and how many nodes hold it, when it has not reached them all", async () => {
		dashboard(fresh({ spread: { held: 1, sought: 3 } }), acme);
		fireEvent.click(await screen.findByRole("button", { name: "Change" }));
		fireEvent.click(await screen.findByRole("button", { name: "Save" }));
		expect(await screen.findByText("Saved")).toBeTruthy();
		await waitFor(() => expect(document_text()).toMatch(/1 of (the )?3/));
	});

	it("offers adding, changing and ending only to one who holds aonbharr:admin", async () => {
		const standin = fresh();
		dashboard(standin, acme, "reader");
		expect(await screen.findByRole("link", { name: "Paths" })).toBeTruthy();
		expect(await row("www.acme.org")).toBeTruthy();
		for (const name of ["Change", "End"]) expect(screen.queryByRole("button", { name }), name).toBeNull();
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
		const router = dashboard(fresh(), `${acme}/paths`);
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

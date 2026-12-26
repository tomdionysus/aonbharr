//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The dashboard's screens, one route table for both roots: the library's shared Overview every Tir
// plugin opens on (who you are, this node, the cluster, and Dannan's partition and clock) with
// Dannan's own screens, the tenants, one tenant with its settings changed in place and where its
// claims stand, and a tenant's paths a directory at a time. They ask the library's contexts for the client and so do not know whether they are in the console or on their own page;
// `embedded` only tells the shell which parts the console draws. What needs aonbharr:admin is
// offered only to one who holds it, and the API refuses it to anyone else whatever is offered.

import { useState, type FormEvent, type ReactNode } from "react";
import { Link, Outlet, type RouteObject, useNavigate, useOutletContext, useParams, useSearchParams } from "react-router";
import { AdminShell, ApiError, dannanRoutes, dannanSections, DataTable, DetailPanel, Messages, Overview, StatusPill, type Tone, useAct, useApi, useConfirm, useCursorPages, useLoad, when } from "tir-admin-ui";

import { admin_scope, AonbharrApi, type ClaimState, type HeldTenant, not_held, read_scope, readable, security_headers, type Tenant, type TenantSettings, type Whoami } from "./api";

// The service name the library reads scopes by: aonbharr:read and aonbharr:admin.
const service = "aonbharr";

// Either lets its holder read: aonbharr:admin includes aonbharr:read.
const reading = [read_scope, admin_scope];

const SECTIONS = [
	{ to: "/", label: "Overview", scope: reading },
	{ to: "/tenants", label: "Tenants", scope: reading },
	...dannanSections(service),
];

// Who is signed in, read once by the layout and handed to every screen.
const useWhoami = () => useOutletContext<Whoami | undefined>();

function Layout({ embedded }: { embedded: boolean }) {
	const api = useApi<AonbharrApi>();
	const whoami = useLoad(() => api.whoami(), [api]).value;
	return (
		<AdminShell embedded={embedded} brand="Aonbharr" sections={SECTIONS} scopes={whoami?.scopes ?? []} account={{ name: whoami?.name ?? whoami?.subject ?? "", title: whoami?.subject ?? "" }}>
			<Outlet context={whoami} />
		</AdminShell>
	);
}

function Page({ title, actions, children }: { title: string; actions?: ReactNode; children?: ReactNode }) {
	return (
		<div className="page">
			<div className="page-header">
				<h2>{title}</h2>
				{actions && <div className="actions">{actions}</div>}
			</div>
			{children}
		</div>
	);
}

const claim_tones: Record<ClaimState, Tone> = { confirmed: "good", waiting: "warn", "taken by another": "bad" };

const claim_words: Record<ClaimState, string> = {
	confirmed: "Its own, and served",
	waiting: "Not decided yet, so not served yet",
	"taken by another": "Another tenant has it, so this one is not served by it",
};

const Claim = ({ state }: { state: ClaimState }) => <StatusPill state={state} tones={claim_tones} />;

// The worst of a tenant's claims, for one line of a list.
function worst(tenant: Tenant): ClaimState {
	const states = [tenant.claims.name, ...Object.values(tenant.claims.hosts)];
	return states.find(state => state === "taken by another") ?? states.find(state => state === "waiting") ?? "confirmed";
}

function Tenants() {
	const api = useApi<AonbharrApi>();
	const navigate = useNavigate();
	const whoami = useWhoami();
	const pages = useCursorPages((cursor, query, signal) => api.tenants(cursor, query, signal), [api], { sort: ["name"] });
	const admin = whoami?.scopes.includes(admin_scope) ?? false;
	return (
		<Page
			title="Tenants"
			actions={
				admin && (
					<Link className="btn primary" to="/tenants/new">
						Add a tenant
					</Link>
				)
			}
		>
			<Messages loadError={pages.error} />
			<DataTable<HeldTenant>
				label="Tenants"
				columns={[
					{ key: "name", label: "Name", sortable: true, render: tenant => (readable(tenant) ? tenant.name : <span className="mono">{tenant.id}</span>) },
					{ key: "hosts", label: "Hosts", render: tenant => (readable(tenant) ? tenant.hosts.join(", ") : `Cannot be read here: ${tenant.unreadable}`) },
					{ key: "claims", label: "Claims", render: tenant => readable(tenant) && <Claim state={worst(tenant)} /> },
					{ key: "durability", label: "Durability", sortable: true, render: tenant => (readable(tenant) ? tenant.durability : "") },
				]}
				rows={pages.items}
				rowKey={tenant => tenant.id}
				paging={pages}
				ordering={pages.ordering}
				searching={pages.searching}
				busy={pages.busy}
				onRowClick={tenant => navigate(`/tenants/${encodeURIComponent(tenant.id)}`)}
				empty={pages.query.q ? "No tenant has that text" : "No tenants yet"}
			/>
		</Page>
	);
}

const lines = (text: string) =>
	text
		.split("\n")
		.map(line => line.trim())
		.filter(Boolean);

const blank: TenantSettings = {
	name: "",
	hosts: [],
	durability: "replicated",
	entries_max: 100000,
	upload_max: 1073741824,
	cache: "no-cache",
	index: "index.html",
	fallback: "",
	fallback_except: [],
	headers: {},
};

// The settings as a form: lists one to a line, a header left empty is not sent; headers past the
// security ones are lines of `Name: value`, the name kept in lower case. Why a save was refused is said
// beside Save, where the person is: the form is longer than a window.
function SettingsForm({ start, busy, submit, refused }: { start: TenantSettings; busy: boolean; submit: (settings: TenantSettings) => void; refused?: ReactNode }) {
	const [name, setName] = useState(start.name);
	const [hosts, setHosts] = useState(start.hosts.join("\n"));
	const [durability, setDurability] = useState(start.durability);
	const [entries, setEntries] = useState(String(start.entries_max));
	const [upload, setUpload] = useState(String(start.upload_max));
	const [cache, setCache] = useState(start.cache);
	const [index, setIndex] = useState(start.index);
	const [fallback, setFallback] = useState(start.fallback);
	const [except, setExcept] = useState(start.fallback_except.join("\n"));
	const known = (name: string) => (security_headers as readonly string[]).includes(name);
	const [headers, setHeaders] = useState<Record<string, string>>(Object.fromEntries(Object.entries(start.headers).filter(([name]) => known(name))));
	const [others, setOthers] = useState(
		Object.entries(start.headers)
			.filter(([name]) => !known(name))
			.map(([name, value]) => `${name}: ${value}`)
			.join("\n"),
	);

	const send = (event: FormEvent) => {
		event.preventDefault();
		const set = Object.fromEntries(Object.entries(headers).filter(([, value]) => value.trim() !== ""));
		for (const line of lines(others)) {
			const colon = line.indexOf(":");
			if (colon > 0) set[line.slice(0, colon).trim().toLowerCase()] = line.slice(colon + 1).trim();
		}
		submit({
			name: name.trim(),
			hosts: lines(hosts),
			durability,
			entries_max: Number(entries),
			upload_max: Number(upload),
			cache: cache.trim(),
			index: index.trim(),
			fallback: fallback.trim(),
			fallback_except: lines(except),
			headers: set,
		});
	};

	return (
		<form className="panel form-grid" onSubmit={send}>
			<label className="field">
				Name
				<input value={name} onChange={event => setName(event.target.value)} pattern="[a-z0-9]([a-z0-9\-]{0,61}[a-z0-9])?" required />
			</label>
			<label className="field wide">
				Hosts, one to a line
				<textarea value={hosts} onChange={event => setHosts(event.target.value)} rows={3} />
			</label>
			<label className="field">
				Uploads acknowledged when
				<select value={durability} onChange={event => setDurability(event.target.value as TenantSettings["durability"])}>
					<option value="persisted">persisted</option>
					<option value="replicated">replicated</option>
					<option value="durable">durable</option>
				</select>
			</label>
			<label className="field">
				Most entries
				<input type="number" min={0} value={entries} onChange={event => setEntries(event.target.value)} />
			</label>
			<label className="field">
				Largest upload, bytes
				<input type="number" min={0} value={upload} onChange={event => setUpload(event.target.value)} />
			</label>
			<label className="field wide">
				Cache-Control by default
				<input className="mono" value={cache} onChange={event => setCache(event.target.value)} placeholder="none" />
			</label>
			<label className="field">
				Index name
				<input value={index} onChange={event => setIndex(event.target.value)} />
			</label>
			<label className="field">
				Fallback file
				<input value={fallback} onChange={event => setFallback(event.target.value)} placeholder="none" />
			</label>
			<label className="field wide">
				Left at 404 by the fallback, one prefix to a line
				<textarea value={except} onChange={event => setExcept(event.target.value)} rows={2} />
			</label>
			{security_headers.map(name => (
				<label className="field wide" key={name}>
					{name}
					<input className="mono" value={headers[name] ?? ""} onChange={event => setHeaders({ ...headers, [name]: event.target.value })} placeholder="not set" />
				</label>
			))}
			<label className="field wide">
				Other headers, one Name: value to a line
				<textarea className="mono" value={others} onChange={event => setOthers(event.target.value)} rows={3} />
			</label>
			{refused && <div className="field wide">{refused}</div>}
			<div className="form-actions">
				<button type="submit" className="btn primary" disabled={busy}>
					Save
				</button>
			</div>
		</form>
	);
}

function TenantScreen() {
	const { id = "" } = useParams();
	const api = useApi<AonbharrApi>();
	const whoami = useWhoami();
	const navigate = useNavigate();
	const { value, error: loadError, reload } = useLoad(() => api.tenant(id), [api, id]);
	const { act, error, message, busy } = useAct(reload);
	const ending = useAct();
	const { ask, dialog } = useConfirm();
	const [editing, setEditing] = useState(false);
	const [overtaken, setOvertaken] = useState(false);
	const admin = whoami?.scopes.includes(admin_scope) ?? false;
	const held = value?.value;
	const tenant = held && readable(held) ? held : undefined;
	const called = tenant?.name ?? id;

	const save = (settings: TenantSettings) =>
		void act(async () => {
			setOvertaken(false);
			try {
				await api.change_tenant(id, settings, value?.etag ?? "");
			} catch (error) {
				if (!(error instanceof ApiError) || error.code !== not_held) throw error;
				setOvertaken(true);
				throw new Error("This node holds a different version of this tenant from the one you opened, so your change was not saved. Reload to see it as this node holds it now, then make your change again.");
			}
			setEditing(false);
		}, "Saved");

	// What a refused end was judged by is shown at once: nothing typed is lost by it.
	const end = () =>
		void ending.act(async () => {
			try {
				await api.end_tenant(id, value?.etag ?? "");
			} catch (error) {
				if (!(error instanceof ApiError) || error.code !== not_held) throw error;
				await reload();
				throw new Error("This node holds a different version of this tenant from the one you were looking at, so it was not ended. It is shown here as this node holds it now.");
			}
			navigate("/tenants");
		});

	const ask_end = () =>
		ask(
			`End the tenant ${called}`,
			<p>Its hosts are no longer served and its upload keys no longer work. This cannot be undone: a tenant added again under the same name is another tenant, with none of this one's files.</p>,
			"End the tenant",
			end,
		);

	// Reads the tenant again, and with it clears what was last said.
	const read_again = () => {
		setOvertaken(false);
		void act(async () => {});
	};

	const toggle = () => {
		if (editing) read_again();
		setEditing(!editing);
	};

	return (
		<Page
			title={`Tenant ${called}`}
			actions={
				<>
					<Link className="btn" to={`/tenants/${encodeURIComponent(id)}/paths`}>
						Paths
					</Link>
					{admin && tenant && (
						<button type="button" className="btn" onClick={toggle}>
							{editing ? "Cancel" : "Change"}
						</button>
					)}
					{admin && held && !editing && (
						<button type="button" className="btn danger" onClick={ask_end} disabled={ending.busy}>
							End
						</button>
					)}
				</>
			}
		>
			<Messages loadError={loadError} error={ending.error} message={message} />
			{dialog}
			{held && !readable(held) && <p className="notice">This tenant cannot be read whole here: {held.unreadable}. It can be ended, and not changed.</p>}
			{tenant && editing && (
				<SettingsForm
					key={value?.etag}
					start={tenant}
					busy={busy}
					submit={save}
					refused={
						error && (
							<>
								<Messages error={error} />
								{overtaken && (
									<button type="button" className="btn" disabled={busy} onClick={read_again}>
										Reload
									</button>
								)}
							</>
						)
					}
				/>
			)}
			{tenant && !editing && (
				<>
					<DetailPanel
						details={[
							{ label: "Identity", value: tenant.id, mono: true },
							{ label: "Name", value: tenant.name },
							{ label: "Claim on the name", value: <Claim state={tenant.claims.name} /> },
							{ label: "Uploads acknowledged when", value: tenant.durability },
							{ label: "Most entries", value: tenant.entries_max },
							{ label: "Largest upload", value: `${tenant.upload_max} bytes` },
							{ label: "Cache-Control by default", value: tenant.cache || "none", mono: tenant.cache !== "" },
							{ label: "Index name", value: tenant.index || "none" },
							{ label: "Fallback file", value: tenant.fallback || "none" },
							{ label: "Left at 404 by the fallback", value: tenant.fallback_except.join(", ") || "nothing" },
						]}
					/>
					<DataTable<string>
						label="Hosts"
						columns={[
							{ key: "host", label: "Host", render: host => host },
							{ key: "claim", label: "Claim", render: host => <Claim state={tenant.claims.hosts[host] ?? "waiting"} /> },
							{ key: "means", label: "Served", render: host => claim_words[tenant.claims.hosts[host] ?? "waiting"] },
						]}
						rows={tenant.hosts}
						rowKey={host => host}
						empty="No hosts"
					/>
					<DataTable<[string, string]>
						label="Headers"
						columns={[
							{ key: "name", label: "Header", render: ([name]) => name },
							{ key: "value", label: "Value", render: ([, text]) => <span className="mono">{text}</span> },
						]}
						rows={Object.entries(tenant.headers)}
						rowKey={([name]) => name}
						empty="No headers set"
					/>
					<DataTable
						label="Upload keys"
						columns={[
							{ key: "id", label: "Key", sortBy: key => key.id },
							{ key: "scope", label: "Scope" },
						]}
						rows={tenant.upload_keys}
						rowKey={key => key.id}
						empty="No upload keys"
					/>
				</>
			)}
		</Page>
	);
}

function NewTenant() {
	const api = useApi<AonbharrApi>();
	const navigate = useNavigate();
	const { act, error, message, busy } = useAct();
	const add = (settings: TenantSettings) =>
		void act(async () => {
			const added = await api.add_tenant(settings);
			navigate(`/tenants/${encodeURIComponent(added.id)}`);
		}, "Added");
	return (
		<Page title="Add a tenant">
			<Messages message={message} />
			<SettingsForm start={blank} busy={busy} submit={add} refused={error && <Messages error={error} />} />
		</Page>
	);
}

// The directory listed is in the address, so a page of it can be linked to and the back button works.
function Paths() {
	const { id = "" } = useParams();
	const [query, setQuery] = useSearchParams();
	const under = query.get("under") ?? "/";
	const api = useApi<AonbharrApi>();
	const pages = useCursorPages(cursor => api.paths(id, under, cursor), [api, id, under]);
	const tenant = useLoad(() => api.tenant(id), [api, id]).value?.value;
	const up = under === "/" ? undefined : under.replace(/[^/]+\/$/, "");
	return (
		<Page
			title={`${tenant && readable(tenant) ? tenant.name : id}: ${under}`}
			actions={
				up !== undefined && (
					<button type="button" className="btn" onClick={() => setQuery({ under: up })}>
						Up
					</button>
				)
			}
		>
			<Messages loadError={pages.error} />
			<DataTable
				label="Paths"
				columns={[
					{ key: "path", label: "Path", render: item => <span className="mono">{item.path}</span>, sortBy: item => item.path },
					{ key: "length", label: "Bytes", render: item => item.length ?? "", sortBy: item => item.length ?? -1 },
					{ key: "media_type", label: "Type", render: item => item.media_type ?? item.unreadable ?? "" },
					{ key: "modified", label: "Modified", render: item => (item.modified === undefined ? "" : when(new Date(item.modified * 1000).toISOString())) },
					{ key: "access", label: "Access", render: item => item.access ?? "" },
				]}
				rows={pages.items}
				rowKey={item => item.path}
				onRowClick={item => item.path.endsWith("/") && setQuery({ under: item.path })}
				paging={pages}
				empty="Nothing under this directory"
			/>
		</Page>
	);
}

export function screens(embedded: boolean): RouteObject[] {
	return [
		{
			element: <Layout embedded={embedded} />,
			children: [
				{ index: true, element: <Overview service={service} dannan /> },
				...dannanRoutes(service),
				{ path: "tenants", element: <Tenants /> },
				{ path: "tenants/new", element: <NewTenant /> },
				{ path: "tenants/:id", element: <TenantScreen /> },
				{ path: "tenants/:id/paths", element: <Paths /> },
				{ path: "*", element: <Page title="No such screen" /> },
			],
		},
	];
}

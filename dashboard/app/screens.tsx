//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The dashboard's screens, one route table for both roots: the Overview every Tir plugin opens on
// (whoami, cluster and node; the library's shared one replaces it once tir-admin-ui has it), the tenants, one tenant with
// its settings changed in place, and a tenant's paths a directory at a time. They ask the library's
// contexts for the client and so do not know whether they are in the console or on their own page;
// `embedded` only tells the shell which parts the console draws. What needs aonbharr:admin is
// offered only to one who holds it, and the API refuses it to anyone else whatever is offered.

import { useState, type FormEvent, type ReactNode } from "react";
import { Link, Outlet, type RouteObject, useNavigate, useOutletContext, useParams, useSearchParams } from "react-router";
import { AdminShell, DataTable, DetailPanel, Messages, StatusPill, useAct, useApi, useCursorPages, useLoad, when } from "tir-admin-ui";

import { admin_scope, AonbharrApi, read_scope, security_headers, type Tenant, type TenantSettings, type Whoami } from "./api";

const SECTIONS = [
	{ to: "/", label: "Overview", scope: read_scope },
	{ to: "/tenants", label: "Tenants", scope: read_scope },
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

const member_tones = { up: "good", joining: "warn", leaving: "warn", down: "bad" } as const;
const check_tones = { ok: "good", failing: "bad" } as const;

function Overview() {
	const api = useApi<AonbharrApi>();
	const whoami = useWhoami();
	const node = useLoad(() => api.node(), [api]);
	const cluster = useLoad(() => api.cluster(), [api]);
	return (
		<Page title="Overview">
			<Messages loadError={node.error ?? cluster.error} />
			{node.value && (
				<DetailPanel
					title="This node"
					details={[
						{ label: "Node", value: node.value.id, mono: true, copy: node.value.id },
						{ label: "Version", value: node.value.version, mono: true },
						{ label: "Up for", value: `${node.value.uptime_s} s` },
						{ label: "Signed in as", value: whoami?.name ?? whoami?.subject ?? "" },
						{ label: "Scopes", value: whoami?.scopes.join(", ") ?? "" },
					]}
				/>
			)}
			<DataTable
				label="Checks"
				columns={[
					{ key: "name", label: "Check" },
					{ key: "state", label: "State", render: check => <StatusPill state={check.ok ? "ok" : "failing"} tones={check_tones} /> },
					{ key: "detail", label: "Detail", render: check => check.detail ?? "" },
				]}
				rows={node.value?.checks}
				rowKey={check => check.name}
			/>
			<DataTable
				label="Members"
				columns={[
					{ key: "id", label: "Member", render: member => <span className="mono">{member.id}</span>, sortBy: member => member.id },
					{ key: "address", label: "Address", render: member => <span className="mono">{member.address}</span> },
					{ key: "state", label: "State", render: member => <StatusPill state={member.state} tones={member_tones} />, sortBy: member => member.state },
					{ key: "version", label: "Version" },
				]}
				rows={cluster.value?.items}
				rowKey={member => member.id}
			/>
		</Page>
	);
}

function Tenants() {
	const api = useApi<AonbharrApi>();
	const navigate = useNavigate();
	const whoami = useWhoami();
	const pages = useCursorPages(cursor => api.tenants(cursor), [api]);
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
			<DataTable<Tenant>
				label="Tenants"
				columns={[
					{ key: "id", label: "Id", sortBy: tenant => tenant.id },
					{ key: "hosts", label: "Hosts", render: tenant => tenant.hosts.join(", ") },
					{ key: "durability", label: "Durability" },
				]}
				rows={pages.items}
				rowKey={tenant => tenant.id}
				paging={pages}
				filterText={tenant => `${tenant.id} ${tenant.hosts.join(" ")}`}
				onRowClick={tenant => navigate(`/tenants/${encodeURIComponent(tenant.id)}`)}
				empty="No tenants yet"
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
	hosts: [],
	durability: "durable",
	entries_max: 100000,
	upload_max: 1073741824,
	cache: "no-cache",
	index: "index.html",
	fallback: "",
	fallback_except: [],
	headers: {},
};

// The settings as a form: lists one to a line, a header left empty is not sent; headers past the
// security ones are lines of `Name: value`, the name kept in lower case.
function SettingsForm({ start, busy, submit, children }: { start: TenantSettings; busy: boolean; submit: (settings: TenantSettings) => void; children?: ReactNode }) {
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
			{children}
			<label className="field wide">
				Hosts, one to a line
				<textarea value={hosts} onChange={event => setHosts(event.target.value)} rows={3} />
			</label>
			<label className="field">
				Uploads acknowledged when
				<select value={durability} onChange={event => setDurability(event.target.value as TenantSettings["durability"])}>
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
				<input className="mono" value={cache} onChange={event => setCache(event.target.value)} />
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
	const { value, error: loadError, reload } = useLoad(() => api.tenant(id), [api, id]);
	const { act, error, message, busy } = useAct(reload);
	const [editing, setEditing] = useState(false);
	const admin = whoami?.scopes.includes(admin_scope) ?? false;
	const tenant = value?.value;

	const save = (settings: TenantSettings) =>
		void act(async () => {
			await api.change_tenant(id, settings, value?.etag ?? "");
			setEditing(false);
		}, "Saved");

	return (
		<Page
			title={`Tenant ${id}`}
			actions={
				<>
					<Link className="btn" to={`/tenants/${encodeURIComponent(id)}/paths`}>
						Paths
					</Link>
					{admin && tenant && (
						<button type="button" className="btn" onClick={() => setEditing(!editing)}>
							{editing ? "Cancel" : "Change"}
						</button>
					)}
				</>
			}
		>
			<Messages loadError={loadError} error={error} message={message} />
			{tenant && editing && <SettingsForm key={value.etag} start={tenant} busy={busy} submit={save} />}
			{tenant && !editing && (
				<>
					<DetailPanel
						details={[
							{ label: "Hosts", value: tenant.hosts.join(", ") || "none" },
							{ label: "Uploads acknowledged when", value: tenant.durability },
							{ label: "Most entries", value: tenant.entries_max },
							{ label: "Largest upload", value: `${tenant.upload_max} bytes` },
							{ label: "Cache-Control by default", value: tenant.cache, mono: true },
							{ label: "Index name", value: tenant.index || "none" },
							{ label: "Fallback file", value: tenant.fallback || "none" },
							{ label: "Left at 404 by the fallback", value: tenant.fallback_except.join(", ") || "nothing" },
						]}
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
	const [id, setId] = useState("");
	const { act, error, message, busy } = useAct();
	const add = (settings: TenantSettings) =>
		void act(async () => {
			await api.add_tenant(id, settings);
			navigate(`/tenants/${encodeURIComponent(id)}`);
		}, "Added");
	return (
		<Page title="Add a tenant">
			<Messages error={error} message={message} />
			<p className="notice">An id is never used again, once retired as well: choose it with care.</p>
			<SettingsForm start={blank} busy={busy} submit={add}>
				<label className="field">
					Id
					<input value={id} onChange={event => setId(event.target.value)} pattern="[a-z0-9]([a-z0-9\-]{0,61}[a-z0-9])?" required />
				</label>
			</SettingsForm>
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
	const up = under === "/" ? undefined : under.replace(/[^/]+\/$/, "");
	return (
		<Page
			title={`${id}: ${under}`}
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
				{ index: true, element: <Overview /> },
				{ path: "tenants", element: <Tenants /> },
				{ path: "tenants/new", element: <NewTenant /> },
				{ path: "tenants/:id", element: <TenantScreen /> },
				{ path: "tenants/:id/paths", element: <Paths /> },
				{ path: "*", element: <Page title="No such screen" /> },
			],
		},
	];
}

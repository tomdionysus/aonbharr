//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The standalone root: the same screens on the dashboard's own page, served beside the operations
// API on its origin, so requests carry the session cookie and no token is held here.

import "@fontsource-variable/roboto";
import "tir-admin-ui/styles/all.css";

import { createRoot } from "react-dom/client";
import { createBrowserRouter, RouterProvider } from "react-router";
import { ApiContext, browserFetch, browserTimer, cookieEvents, EventsContext, TimerContext } from "tir-admin-ui";

import { AonbharrApi } from "./api";
import { screens } from "./screens";

createRoot(document.getElementById("root")!).render(
	<ApiContext value={new AonbharrApi(browserFetch, browserTimer)}>
		<EventsContext value={cookieEvents}>
			<TimerContext value={browserTimer}>
				<RouterProvider router={createBrowserRouter(screens(false))} />
			</TimerContext>
		</EventsContext>
	</ApiContext>,
);

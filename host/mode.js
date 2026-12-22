"use strict";
(() => {
    const el = id => document.getElementById(id);
    const dialog = document.querySelector("dialog");
    const names = ["Kahaf", "OpenWrt"];
    let csrf = "", current, busy = false;
    const status = text => { el("status").textContent = text; };

    async function call(route, body) {
        const headers = {"Content-Type": "application/octet-stream"};
        if (csrf) headers["X-Kahaf-CSRF"] = csrf;
        const response = await fetch("/api/" + route, {
            method: "POST", headers, body, redirect: "error", cache: "no-store",
            signal: AbortSignal.timeout(15000)
        });
        if (!response.ok) throw new Error(String(response.status));
        return response.json();
    }

    function lock() {
        csrf = "";
        current = undefined;
        el("controls").hidden = true;
        el("login").hidden = false;
        el("secret").value = "";
    }

    async function run(action) {
        if (busy) return;
        busy = true;
        document.querySelectorAll("button").forEach(b => { b.disabled = true; });
        status("Checking…");
        try {
            await action();
        } catch (error) {
            lock();
            status(error.message === "403" ? "Access denied. Sign in again." :
                "State unconfirmed. Sign in and check the saved mode before trying again.");
        } finally {
            busy = false;
            document.querySelectorAll("button").forEach(b => { b.disabled = false; });
        }
    }

    async function refresh() {
        current = await call("mode", "-");
        if (![0, 1].includes(current.mode) || !/^[0-9]+$/.test(current.revision))
            throw new Error();
        el("current").textContent = "Saved mode: " + names[current.mode];
        el("revision").textContent = "Revision " + current.revision;
        el("switch").textContent = "Switch to " + names[1 - current.mode];
        el("login").hidden = true;
        el("controls").hidden = false;
    }

    el("login").onsubmit = event => {
        event.preventDefault();
        run(async () => {
            const password = el("secret").value;
            el("secret").value = "";
            csrf = (await call("login", password)).csrf;
            await refresh();
            status("");
        });
    };
    el("switch").onclick = () => {
        el("question").textContent = el("switch").textContent + "?";
        el("impact").textContent = current.mode ?
            "Kahaf will require verified customer bindings before access can resume." :
            "OpenWrt mode suspends Kahaf customer restrictions and bandwidth limits.";
        dialog.showModal();
    };
    el("cancel").onclick = () => dialog.close();
    el("apply").onclick = () => {
        dialog.close();
        run(async () => {
            const old = current;
            const result = await call("change", old.revision + "," + (1 - old.mode));
            await refresh();
            if (result.result === "stale") status("Selection changed elsewhere. Review the saved mode.");
            else if (result.result === "restored" && current.mode === old.mode &&
                     current.revision === old.revision) status("Change failed. Previous mode restored.");
            else if (!result.result && current.mode !== old.mode &&
                     BigInt(current.revision) === BigInt(old.revision) + 1n) status("Mode change verified.");
            else throw new Error();
        });
    };
    el("logout").onclick = () => run(async () => {
        await call("logout", "-");
        lock();
        status("Signed out.");
    });
})();

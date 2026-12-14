#!/usr/bin/env node
/**
 * Minimal MCP client for the local Autodesk Fusion MCP Server.
 *
 * Background: The Freebuff desktop build has no Settings UI for MCP servers,
 * whereas Fusion's endpoint is standard MCP over HTTP. So we talk to it
 * directly: initialize -> notifications/initialized -> tools/list | tools/call.
 *
 * Usage:
 *   node scripts/fusion_mcp.mjs list
 *   node scripts/fusion_mcp.mjs list --json
 *   node scripts/fusion_mcp.mjs call <tool_name> '<json_args>'
 *   node scripts/fusion_mcp.mjs script <file.py> [--read-only]
 *   node scripts/fusion_mcp.mjs raw '<json_rpc_request>'
 *
 * Prerequisites: Fusion is running, Preferences > General > API >
 * "Fusion MCP Server (runs locally on this device)" is enabled.
 * Endpoint can be overridden via FUSION_MCP_URL (default http://127.0.0.1:27182/mcp).
 *
 * Images from tool responses (screenshots) are saved under docs/fusion/.
 *
 * Script contract note: The MCP server executes Python scripts in a Fusion
 * environment that calls run(context) at the end. Scripts must therefore wrap
 * their work in "def run(context):", otherwise execution ends with
 * "NameError: name 'run' is not defined" (earlier output is still returned).
 */
import { mkdir, readFile, writeFile } from "node:fs/promises";
import path from "node:path";

const ENDPOINT = process.env.FUSION_MCP_URL ?? "http://127.0.0.1:27182/mcp";
const PROTOCOL = "2025-06-18";
const IMAGE_DIR = path.resolve("docs/fusion");

let sessionId = null;

function requestHeaders() {
  return {
    "Content-Type": "application/json",
    Accept: "application/json, text/event-stream",
    ...(sessionId ? { "Mcp-Session-Id": sessionId } : {}),
  };
}

function parsePayload(text, contentType) {
  if (!text.trim()) return null;
  if (contentType.includes("text/event-stream")) {
    const datas = text
      .split(/\r?\n/)
      .filter((line) => line.startsWith("data:"))
      .map((line) => line.slice(5).trim())
      .filter(Boolean);
    for (const data of datas) {
      try {
        return JSON.parse(data);
      } catch {
        // Individual SSE messages can be non-JSON; try the next one
      }
    }
    throw new Error(`SSE response without JSON: ${text.slice(0, 300)}`);
  }
  return JSON.parse(text);
}

async function post(body) {
  const res = await fetch(ENDPOINT, {
    method: "POST",
    headers: requestHeaders(),
    body: JSON.stringify(body),
  });
  const text = await res.text();
  if (!res.ok) {
    throw new Error(`HTTP ${res.status} on ${body.method ?? "request"}: ${text.slice(0, 300)}`);
  }
  const sid = res.headers.get("mcp-session-id");
  if (sid) sessionId = sid;
  return parsePayload(text, res.headers.get("content-type") ?? "");
}

async function connect() {
  const init = await post({
    jsonrpc: "2.0",
    id: 1,
    method: "initialize",
    params: {
      protocolVersion: PROTOCOL,
      capabilities: {},
      clientInfo: { name: "freebuff-shell", version: "0.1" },
    },
  });
  if (!init) throw new Error("initialize: empty response");
  if (init.error) throw new Error(`initialize: ${JSON.stringify(init.error)}`);
  await post({ jsonrpc: "2.0", method: "notifications/initialized" });
  return init.result;
}

async function request(method, params) {
  const reply = await post({ jsonrpc: "2.0", id: Date.now(), method, params });
  if (!reply) throw new Error(`${method}: empty response`);
  if (reply.error) throw new Error(`${method}: ${JSON.stringify(reply.error)}`);
  return reply.result;
}

async function printResult(result) {
  const items = Array.isArray(result?.content) ? result.content : [];
  const textParts = [];
  const images = [];

  for (const item of items) {
    if (item.type === "text") {
      textParts.push(item.text);
    } else if (item.type === "image" && item.data) {
      await mkdir(IMAGE_DIR, { recursive: true });
      const ext = (item.mimeType ?? "image/png").split("/")[1] ?? "png";
      const stamp = new Date().toISOString().replace(/[:.]/g, "-");
      const file = path.join(IMAGE_DIR, `shot-${stamp}-${images.length + 1}.${ext}`);
      await writeFile(file, Buffer.from(item.data, "base64"));
      images.push(file);
    } else if (item.type === "resource") {
      textParts.push(JSON.stringify(item.resource));
    } else {
      textParts.push(JSON.stringify(item));
    }
  }

  if (textParts.length) console.log(textParts.join("\n"));
  else if (!images.length) console.log(JSON.stringify(result, null, 2));

  for (const file of images) {
    console.log(`[Image saved] ${path.relative(process.cwd(), file)}`);
  }
  if (result?.isError) {
    console.error("Tool reported an error (isError: true).");
    process.exitCode = 1;
  }
}

function usage() {
  console.log(`Fusion MCP CLI  (${ENDPOINT})

  node scripts/fusion_mcp.mjs list                  # available tools
  node scripts/fusion_mcp.mjs list --json           # tool schemas as JSON
  node scripts/fusion_mcp.mjs call <tool> '<json>'  # execute tool
  node scripts/fusion_mcp.mjs script <file.py> [--read-only]
                                                    # execute Python in Fusion
  node scripts/fusion_mcp.mjs raw '<jsonrpc>'       # arbitrary MCP request

If Fusion is not running or the MCP server is disabled in Fusion Preferences
(General > API), the call will fail with a connection error.`);
}

async function main() {
  const [cmd, ...rest] = process.argv.slice(2);

  if (!cmd || cmd === "-h" || cmd === "--help") {
    usage();
    return;
  }

  const info = await connect();
  const server = info?.serverInfo ?? { name: "?", version: "?" };

  if (cmd === "list") {
    const { tools = [] } = await request("tools/list", {});
    if (rest.includes("--json")) {
      console.log(JSON.stringify(tools, null, 2));
      return;
    }
    console.log(`${tools.length} tools from ${server.name} ${server.version}\n`);
    for (const tool of tools) {
      const firstLine = (tool.description ?? "").split("\n")[0].trim().slice(0, 100);
      console.log(`- ${tool.name}${firstLine ? ` :: ${firstLine}` : ""}`);
    }
    return;
  }

  if (cmd === "call") {
    const [name, argsJson] = rest;
    if (!name) throw new Error("Missing tool name: call <tool> '<json>'");
    let args = {};
    if (argsJson) {
      try {
        args = JSON.parse(argsJson);
      } catch (err) {
        throw new Error(`Arguments are not valid JSON: ${err.message}`);
      }
    }
    const result = await request("tools/call", { name, arguments: args });
    await printResult(result);
    return;
  }

  if (cmd === "script") {
    const [file] = rest;
    if (!file) throw new Error("Missing path to Python file: script <file.py> [--read-only]");
    const script = await readFile(file, "utf8");
    const readOnly = rest.includes("--read-only");
    const result = await request("tools/call", {
      name: "fusion_mcp_execute",
      arguments: { featureType: "script", object: { script, readOnly } },
    });
    await printResult(result);
    return;
  }

  if (cmd === "raw") {
    const payload = rest[0];
    if (!payload) throw new Error("Missing JSON-RPC message");
    let message;
    try {
      message = JSON.parse(payload);
    } catch (err) {
      throw new Error(`Message is not valid JSON: ${err.message}`);
    }
    const reply = await post(message);
    console.log(JSON.stringify(reply, null, 2));
    return;
  }

  usage();
  process.exitCode = 2;
}

main().catch((err) => {
  const hint = /fetch failed|ECONNREFUSED|connect/i.test(err.message)
    ? `\nIs Fusion running? Is the MCP server enabled under Preferences > General > API? (${ENDPOINT})`
    : "";
  console.error(`Error: ${err.message}${hint}`);
  process.exitCode = 1;
});

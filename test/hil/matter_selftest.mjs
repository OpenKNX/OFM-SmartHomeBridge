#!/usr/bin/env node
// Hardware-in-the-loop test of the Matter bridge of OFM-SmartHomeBridge.
//
// Matter side: matter.js as controller (commissioning over the IP network, reads, commands, subscriptions).
// KNX side:    KNXnet/IP routing (multicast 224.0.23.12:3671): the test watches the telegrams the bridge sends and
//              sends status telegrams like a KNX actuator. Works with boards that use KNX IP (e.g. KNX_IP_WIFI).
//
// Usage (see README.md):
//   npm install
//   node matter_selftest.mjs --code 34970112332 --ip 192.168.0.40 \
//        --switch 2:1/0/1:1/0/2 --dimmer 3:1/1/1:1/1/2 [--only name] [--reset]
//
//   --code     manual pairing code (console "mt code"), only needed for the first commissioning
//   --ip       IP address of the bridge (speeds up the commissioning)
//   --switch   <endpoint>:<switch GA>:<feedback GA> of a switch channel
//   --dimmer   <endpoint>:<brightness GA>:<brightness feedback GA> of a dimmer channel
//   --only     run only the tests whose name contains this text
//   --reset    forget the commissioned bridge (controller storage) and commission again
//   --storage  folder of the controller storage (default .matter-hil-storage)
//
// Result: PASS / FAIL / XFAIL per test, exit code 1 on a failure.

import dgram from "node:dgram";
import os from "node:os";
import fs from "node:fs";
import { Environment, Logger, LogLevel, Seconds } from "@matter/main";
import { OnOff, LevelControl, Descriptor, BridgedDeviceBasicInformation, GeneralCommissioning } from "@matter/main/clusters";
import { ManualPairingCodeCodec, NodeId } from "@matter/main/types";
import { CommissioningController } from "@project-chip/matter.js";

// ------------------------------------------------------------------------------------------------ arguments
const args = {};
for (let i = 2; i < process.argv.length; i++) {
    const a = process.argv[i];
    if (!a.startsWith("--")) continue;
    const key = a.slice(2);
    const next = process.argv[i + 1];
    if (next === undefined || next.startsWith("--")) args[key] = true;
    else { args[key] = next; i++; }
}
const storageDir = args.storage || ".matter-hil-storage";
if (args.reset) fs.rmSync(storageDir, { recursive: true, force: true });

function parseChannel(text) {
    if (!text) return undefined;
    const [ep, cmd, fb] = String(text).split(":");
    return { endpoint: Number(ep), cmd: parseGa(cmd), fb: parseGa(fb), cmdText: cmd, fbText: fb };
}
function parseGa(text) {
    const p = String(text).split("/").map(Number);
    if (p.length !== 3 || p.some(isNaN)) throw new Error(`invalid group address ${text}`);
    return (p[0] << 11) | (p[1] << 8) | p[2];
}
const switchChannel = parseChannel(args.switch);
const dimmerChannel = parseChannel(args.dimmer);

// ------------------------------------------------------------------------------------------------ KNX
const KNX_MULTICAST = "224.0.23.12";
const KNX_PORT = 3671;
const OWN_ADDRESS = (15 << 12) | (15 << 8) | 250; // 15.15.250
const telegrams = []; // {ga, value(Buffer), time}

const knx = dgram.createSocket({ type: "udp4", reuseAddr: true });
function localInterfaces() {
    return Object.values(os.networkInterfaces()).flat().filter((i) => i && i.family === "IPv4" && !i.internal).map((i) => i.address);
}
await new Promise((resolve) => knx.bind(KNX_PORT, resolve));
for (const ip of localInterfaces()) {
    try { knx.addMembership(KNX_MULTICAST, ip); } catch { /* interface without multicast */ }
}
knx.setMulticastTTL(16);
knx.on("message", (msg) => {
    // KNXnet/IP routing indication with cEMI L_Data.ind
    if (msg.length < 17 || msg[0] !== 0x06 || msg.readUInt16BE(2) !== 0x0530) return;
    let p = 6;
    if (msg[p] !== 0x29) return;
    p += 2 + msg[p + 1];
    const ctrl2 = msg[p + 1];
    const src = msg.readUInt16BE(p + 2);
    const dst = msg.readUInt16BE(p + 4);
    const len = msg[p + 6];
    const apci = msg.readUInt16BE(p + 7) & 0x03ff;
    if (!(ctrl2 & 0x80) || src === OWN_ADDRESS) return;
    if ((apci & 0x03c0) !== 0x0080) return; // GroupValueWrite only
    const value = len === 1 ? Buffer.from([apci & 0x3f]) : msg.subarray(p + 9, p + 8 + len);
    telegrams.push({ ga: dst, value, time: Date.now() });
});

function knxSend(ga, value, small) {
    // small: 6 bit value in the APCI (DPT 1), otherwise the bytes follow the APCI
    const data = small ? Buffer.alloc(0) : Buffer.from(value);
    const npduLength = 1 + data.length;
    const cemi = Buffer.concat([
        Buffer.from([0x29, 0x00, 0xbc, 0xe0, OWN_ADDRESS >> 8, OWN_ADDRESS & 0xff, ga >> 8, ga & 0xff, npduLength, 0x00,
            0x80 | (small ? value & 0x3f : 0)]),
        data,
    ]);
    const header = Buffer.from([0x06, 0x10, 0x05, 0x30, 0, 0]);
    header.writeUInt16BE(header.length + cemi.length, 4);
    const frame = Buffer.concat([header, cemi]);
    return new Promise((resolve, reject) => knx.send(frame, KNX_PORT, KNX_MULTICAST, (e) => (e ? reject(e) : resolve())));
}
const percentToKnx = (p) => Math.round((p * 255) / 100);
const knxToPercent = (b) => Math.round((b * 100) / 255);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
async function waitTelegrams(ga, since, count, timeout = 3000) {
    const end = Date.now() + timeout;
    while (Date.now() < end) {
        const list = telegrams.filter((t) => t.ga === ga && t.time >= since);
        if (list.length >= count) return list;
        await sleep(50);
    }
    return telegrams.filter((t) => t.ga === ga && t.time >= since);
}
async function waitFor(fn, timeout = 3000) {
    const end = Date.now() + timeout;
    while (Date.now() < end) {
        if (await fn()) return true;
        await sleep(100);
    }
    return false;
}

// ------------------------------------------------------------------------------------------------ Matter
Logger.defaultLogLevel = args.debug ? LogLevel.DEBUG : LogLevel.WARN;
const environment = Environment.default;
environment.vars.set("storage.path", fs.realpathSync(".") + "/" + storageDir);
const controller = new CommissioningController({
    environment: { environment, id: "openbus-matter-hil" },
    autoConnect: false,
    adminFabricLabel: "OpenBUS HIL",
});
await controller.start();

// ------------------------------------------------------------------------------------------------ tests
const results = [];
const KNOWN = {}; // name -> reason, known gaps (XFAIL)
async function test(name, fn) {
    if (args.only && !name.includes(args.only)) return;
    let ok = false, info = "";
    try {
        const r = await fn();
        ok = r === undefined || r === true || (r && r.ok !== false);
        if (r && r.info) info = r.info;
        if (r && r.ok === false && r.info) info = r.info;
    } catch (e) {
        info = e && e.message ? e.message : String(e);
    }
    const state = ok ? (KNOWN[name] ? "XPASS" : "PASS") : (KNOWN[name] ? "XFAIL" : "FAIL");
    results.push({ name, state, info });
    console.log(`${state.padEnd(5)}  ${name}${info ? "  - " + info : ""}`);
}
const check = (cond, info) => ({ ok: !!cond, info });

let nodeId;
await test("commission", async () => {
    if (controller.isCommissioned()) {
        nodeId = controller.getCommissionedNodes()[0];
        return check(true, `already commissioned, node ${nodeId}`);
    }
    if (!args.code) return check(false, "--code missing (console: mt code)");
    const code = ManualPairingCodeCodec.decode(String(args.code));
    nodeId = await controller.commissionNode({
        commissioning: {
            regulatoryLocation: GeneralCommissioning.RegulatoryLocationType.IndoorOutdoor,
            regulatoryCountryCode: "XX",
        },
        discovery: {
            identifierData: { shortDiscriminator: code.shortDiscriminator },
            knownAddress: args.ip ? { ip: String(args.ip), port: 5540, type: "udp" } : undefined,
            timeout: Seconds(60),
        },
        passcode: code.passcode,
    });
    return check(true, `node ${nodeId}`);
});
if (nodeId === undefined) await finish();

const node = await controller.getNode(nodeId);
node.connect();
await waitFor(() => node.initialized, 60000);

function device(endpoint) {
    const d = node.getDeviceById(endpoint);
    if (!d) throw new Error(`endpoint ${endpoint} not found`);
    return d;
}
function client(endpoint, cluster) {
    const c = device(endpoint).getClusterClient(cluster);
    if (!c) throw new Error(`cluster ${cluster.name} missing on endpoint ${endpoint}`);
    return c;
}

await test("parts_list", async () => {
    const aggregator = client(1, Descriptor);
    const parts = await aggregator.getPartsListAttribute(true);
    const lines = [];
    for (const ep of parts) {
        const types = (await client(ep, Descriptor).getDeviceTypeListAttribute(true)).map((t) => "0x" + t.deviceType.toString(16));
        let label = "";
        try { label = await client(ep, BridgedDeviceBasicInformation).getNodeLabelAttribute(true); } catch { /* optional */ }
        lines.push(`${ep}[${types.join(",")}]'${label}'`);
    }
    const bridged = lines.filter((l) => l.includes("0x13"));
    return check(parts.length > 0 && bridged.length === parts.length, lines.join(" "));
});

if (switchChannel) {
    const ep = switchChannel.endpoint;
    await test("switch_matter_to_knx", async () => {
        const onOff = client(ep, OnOff);
        let since = Date.now();
        await onOff.on();
        let t = await waitTelegrams(switchChannel.cmd, since, 1);
        if (t.length !== 1 || t[0].value[0] !== 1) return check(false, `on: ${t.length} telegrams ${t.map((x) => x.value[0])}`);
        since = Date.now();
        await onOff.off();
        t = await waitTelegrams(switchChannel.cmd, since, 1);
        await sleep(500);
        t = telegrams.filter((x) => x.ga === switchChannel.cmd && x.time >= since);
        return check(t.length === 1 && t[0].value[0] === 0, `off: ${t.length} telegrams ${t.map((x) => x.value[0])}`);
    });
    await test("switch_knx_to_matter", async () => {
        const onOff = client(ep, OnOff);
        const since = Date.now();
        await knxSend(switchChannel.fb, 1, true);
        const on = await waitFor(async () => (await onOff.getOnOffAttribute(true)) === true);
        await knxSend(switchChannel.fb, 0, true);
        const off = await waitFor(async () => (await onOff.getOnOffAttribute(true)) === false);
        // a status from KNX must not be sent back to KNX (echo)
        await sleep(500);
        const echo = telegrams.filter((x) => x.ga === switchChannel.cmd && x.time >= since).length;
        return check(on && off && echo === 0, `on ${on}, off ${off}, echo telegrams ${echo}`);
    });
    await test("switch_burst", async () => {
        const onOff = client(ep, OnOff);
        const since = Date.now();
        for (let i = 0; i < 20; i++) await onOff.toggle();
        await sleep(1500);
        const t = telegrams.filter((x) => x.ga === switchChannel.cmd && x.time >= since);
        const state = await onOff.getOnOffAttribute(true);
        const last = t.length ? t[t.length - 1].value[0] === 1 : undefined;
        // fast changes are combined in the OpenBUS loop: at most 20 telegrams, the last one is the final state
        return check(t.length >= 1 && t.length <= 20 && last === state, `${t.length} telegrams, final ${state}, last telegram ${last}`);
    });
}

if (dimmerChannel) {
    const ep = dimmerChannel.endpoint;
    await test("dimmer_matter_to_knx", async () => {
        const level = client(ep, LevelControl);
        const onOff = client(ep, OnOff);
        let since = Date.now();
        await level.moveToLevelWithOnOff({ level: 127, transitionTime: 0, optionsMask: {}, optionsOverride: {} });
        let t = await waitTelegrams(dimmerChannel.cmd, since, 1);
        await sleep(500);
        t = telegrams.filter((x) => x.ga === dimmerChannel.cmd && x.time >= since);
        // one Matter command -> exactly one KNX telegram (LevelControl steps are combined by the bridge)
        const okLevel = t.length === 1 && knxToPercent(t[0].value[0]) === 50;
        const info1 = `level 127: ${t.map((x) => knxToPercent(x.value[0]) + "%").join(",")}`;
        since = Date.now();
        await onOff.off();
        await sleep(800);
        t = telegrams.filter((x) => x.ga === dimmerChannel.cmd && x.time >= since);
        const okOff = t.length === 1 && t[0].value[0] === 0;
        return check(okLevel && okOff, `${info1}; off: ${t.map((x) => knxToPercent(x.value[0]) + "%").join(",")}`);
    });
    await test("dimmer_on_off_one_telegram", async () => {
        // On restores the stored level: one telegram with the switch-on value of the ETS, Off: one telegram 0 %
        const onOff = client(ep, OnOff);
        let since = Date.now();
        await onOff.on();
        await sleep(1000);
        let t = telegrams.filter((x) => x.ga === dimmerChannel.cmd && x.time >= since);
        const okOn = t.length === 1 && t[0].value[0] > 0;
        const info = `on: ${t.map((x) => knxToPercent(x.value[0]) + "%").join(",")}`;
        since = Date.now();
        await onOff.off();
        await sleep(1000);
        t = telegrams.filter((x) => x.ga === dimmerChannel.cmd && x.time >= since);
        return check(okOn && t.length === 1 && t[0].value[0] === 0, `${info}; off: ${t.map((x) => knxToPercent(x.value[0]) + "%").join(",")}`);
    });
    await test("dimmer_knx_to_matter", async () => {
        const level = client(ep, LevelControl);
        const onOff = client(ep, OnOff);
        const since = Date.now();
        await knxSend(dimmerChannel.fb, [percentToKnx(25)], false);
        const on = await waitFor(async () => (await onOff.getOnOffAttribute(true)) === true && (await level.getCurrentLevelAttribute(true)) === 64);
        await knxSend(dimmerChannel.fb, [0], false);
        const off = await waitFor(async () => (await onOff.getOnOffAttribute(true)) === false);
        const keptLevel = await level.getCurrentLevelAttribute(true);
        await sleep(500);
        const echo = telegrams.filter((x) => x.ga === dimmerChannel.cmd && x.time >= since).length;
        return check(on && off && keptLevel === 64 && echo === 0, `25% -> level 64 ${on}, off ${off}, level kept ${keptLevel}, echo ${echo}`);
    });
}

finish();

async function finish() {
    const failed = results.filter((r) => r.state === "FAIL").length;
    console.log(`\n${results.length} tests, ${failed} failed`);
    try { await controller.close(); } catch { /* ignore */ }
    knx.close();
    process.exit(failed ? 1 : 0);
}

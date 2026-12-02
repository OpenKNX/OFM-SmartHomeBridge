#!/usr/bin/env node
// Hardware-in-the-loop test of the Matter bridge of OFM-SmartHomeBridge.
//
// Matter side: matter.js as controller (commissioning over the IP network, reads, writes, commands).
// KNX side:    --mock: on the device, through the web console of the ETS-mock firmware (trace of the KO telegrams,
//              "mock ko" simulates received telegrams), no bus needed.
//              Otherwise KNXnet/IP routing (multicast 224.0.23.12:3671): the test watches the telegrams the bridge sends
//              and sends status telegrams like a KNX actuator (boards with KNX IP, e.g. KNX_IP_WIFI).
//
// Usage (see README.md):
//   npm install
//   node matter_selftest.mjs --mock --ip 192.168.0.40     all device types, firmware with the ETS mock
//   node matter_selftest.mjs --switch 2:1/0/1:1/0/2 --dimmer 3:1/1/1:1/1/2   own ETS configuration
//
//   --mock     firmware of env develop_Adafruit_Feather_ESP32_V2_MATTER_MOCK (OAM-SmartHomeBridge src/EtsMock.cpp):
//              fixed channels and group addresses, endpoints are found by the channel number (UniqueID)
//   --code     manual pairing code (web page /matter or console "mt code"), only needed for the first commissioning
//   --ip       IP address of the bridge (web console with --mock; speeds up the commissioning)
//   --switch   <endpoint>:<switch GA>:<feedback GA> of a switch channel (without --mock)
//   --dimmer   <endpoint>:<brightness GA>:<brightness feedback GA> of a dimmer channel (without --mock)
//   --only     run only the tests whose name contains this text
//   --reset    forget the commissioned bridge (controller storage) and commission again
//   --storage  folder of the controller storage (default .matter-hil-storage)
//
// Result: PASS / FAIL / XFAIL per test, exit code 1 on a failure.

import dgram from "node:dgram";
import os from "node:os";
import fs from "node:fs";
import { Environment, Logger, LogLevel, Seconds } from "@matter/main";
import {
    OnOff, LevelControl, Descriptor, BridgedDeviceBasicInformation, GeneralCommissioning, WindowCovering, FanControl,
    DoorLock, Thermostat, ColorControl, BooleanState, OccupancySensing, SmokeCoAlarm, AirQuality,
    TemperatureMeasurement, RelativeHumidityMeasurement, IlluminanceMeasurement,
} from "@matter/main/clusters";
import { ManualPairingCodeCodec } from "@matter/main/types";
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
    return { endpoint: Number(ep), cmd: parseGa(cmd), fb: parseGa(fb) };
}
function parseGa(text) {
    const p = String(text).split("/").map(Number);
    if (p.length !== 3 || p.some(isNaN)) throw new Error(`invalid group address ${text}`);
    return (p[0] << 11) | (p[1] << 8) | p[2];
}
const gaText = (ga) => `${ga >> 11}/${(ga >> 8) & 7}/${ga & 0xff}`;

// ------------------------------------------------------------------------------------------------ mock channels
// Same table as OAM-SmartHomeBridge src/EtsMock.cpp. The KNX side is followed on the device (no bus needed): KO n
// (1..9) of channel c is KO number 410 + 9 * (c - 1) + (n - 1) (BRI_KoCalcNumber)
const ko = (channel, n) => 410 + 9 * (channel - 1) + (n - 1);
// Matter device types (Descriptor DeviceTypeList)
const DT = {
    onOffLight: 0x100, dimmable: 0x101, color: 0x10d, plug: 0x10a, covering: 0x202, fan: 0x2b, lock: 0x0a,
    contact: 0x15, occupancy: 0x107, leak: 0x43, smokeCo: 0x76, airQuality: 0x2c, temperature: 0x302,
    humidity: 0x307, light: 0x106, thermostat: 0x301,
};
const MOCK = {
    1: { name: "Schalter", types: [DT.onOffLight, DT.plug] }, 2: { name: "Dimmer", types: [DT.dimmable] },
    3: { name: "Steckdose", types: [DT.plug] }, 4: { name: "Jalousie", types: [DT.covering] },
    5: { name: "Rolladen", types: [DT.covering] }, 6: { name: "Lüfter Auto", types: [DT.fan] },
    7: { name: "Tür", types: [DT.covering] }, 8: { name: "Garagentor", types: [DT.covering] },
    9: { name: "Schloss", types: [DT.lock] }, 10: { name: "Kontakt", types: [DT.contact] },
    11: { name: "RGB", types: [DT.color] }, 12: { name: "Markise", types: [DT.covering] },
    13: { name: "Fenster", types: [DT.covering] }, 14: { name: "Bewegung", types: [DT.occupancy] },
    15: { name: "Präsenz", types: [DT.occupancy] }, 16: { name: "Wasser", types: [DT.leak] },
    17: { name: "Rauch", types: [DT.smokeCo] }, 18: { name: "CO2", types: [DT.airQuality] },
    19: { name: "CO", types: [DT.smokeCo] }, 20: { name: "Temperatur", types: [DT.temperature] },
    21: { name: "Feuchte", types: [DT.humidity] }, 22: { name: "Helligkeit", types: [DT.light] },
    23: { name: "Thermostat HK", types: [DT.thermostat] }, 24: { name: "Thermostat HVAC", types: [DT.thermostat] },
    25: { name: "Lüfter", types: [DT.fan] }, 26: { name: "Szene", types: [DT.plug] },
    27: { name: "Licht", types: [DT.onOffLight, DT.plug] }, 28: { name: "Regen", types: [] }, // no Matter type
};

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
async function waitFor(fn, timeout = 3000) {
    const end = Date.now() + timeout;
    while (Date.now() < end) {
        try { if (await fn()) return true; } catch { /* retry */ }
        await sleep(100);
    }
    return false;
}

// ------------------------------------------------------------------------------------------------ KNX
// Two transports, both fill `telegrams` ({target, value(Buffer), time}, target = group address or KO number):
// - without --mock: KNXnet/IP routing (multicast 224.0.23.12:3671), target = group address
// - with --mock: console of the mock firmware over the web socket of the web console (/openbus/ws): the firmware logs
//   every telegram of a linked KO ("KO <nr> send|recv <hex>"), "mock ko <nr> <hex>" simulates a received telegram
const KNX_MULTICAST = "224.0.23.12";
const KNX_PORT = 3671;
const OWN_ADDRESS = (15 << 12) | (15 << 8) | 250; // 15.15.250
const telegrams = []; // sent by the bridge
const received = []; // received by the bridge (mock: confirmation of a simulated telegram)
let knxSend; // (target, value, small) small: DPT 1 value
let knxClose = () => {};

if (args.mock) {
    if (!args.ip) throw new Error("--mock needs --ip (web console of the bridge)");
    // reconnects after a WLAN hiccup of the bridge; a command sent while closed is repeated by knxSend
    let ws;
    let closing = false;
    let rest = "";
    const onMessage = (e) => {
        const text = typeof e.data === "string" ? e.data : Buffer.from(e.data).toString("utf8");
        const i = text.indexOf(":");
        if (i < 0 || text.slice(0, i) !== "log") return;
        rest += text.slice(i + 1);
        const lines = rest.split("\n");
        rest = lines.pop();
        for (const raw of lines) {
            const line = raw.replace(/\x1b\[[0-9;]*[A-Za-z]/g, "");
            const m = /EtsMock:\s+KO (\d+) (send|recv) ([0-9a-f]*)/.exec(line);
            if (!m) continue;
            const entry = { ga: Number(m[1]), value: Buffer.from(m[3], "hex"), time: Date.now() };
            (m[2] === "send" ? telegrams : received).push(entry);
            if (args.debug) console.log(`  KO ${m[1]} ${m[2]} ${m[3]}`);
        }
    };
    const open = () => new Promise((resolve, reject) => {
        const socket = new WebSocket(`ws://${args.ip}/openbus/ws`);
        socket.binaryType = "arraybuffer";
        socket.onmessage = onMessage;
        socket.onopen = () => { ws = socket; resolve(); };
        socket.onerror = () => reject(new Error(`web socket ws://${args.ip}/openbus/ws`));
        socket.onclose = () => {
            if (closing || ws !== socket) return;
            console.log("  (console web socket closed, reconnecting)");
            ws = undefined;
            const retry = () => open().catch(() => setTimeout(retry, 1000));
            setTimeout(retry, 500);
        };
    });
    await open();
    knxSend = async (koNumber, value, small) => {
        const bytes = small ? Buffer.from([value ? 1 : 0]) : Buffer.from(value);
        const t0 = Date.now();
        // one command at a time: the web console keeps a single pending command
        for (let attempt = 0; attempt < 5; attempt++) {
            if (!ws || ws.readyState !== WebSocket.OPEN) await waitFor(() => ws && ws.readyState === WebSocket.OPEN, 10000);
            try { ws.send(`cmd:mock ko ${koNumber} ${bytes.toString("hex")}`); } catch { /* closed meanwhile */ }
            if (await waitFor(() => received.some((r) => r.ga === koNumber && r.time >= t0), 1500)) return;
        }
        throw new Error(`simulated telegram for KO ${koNumber} not confirmed`);
    };
    knxClose = () => { closing = true; ws?.close(); };
} else {
    const knx = dgram.createSocket({ type: "udp4", reuseAddr: true });
    const localInterfaces = () => Object.values(os.networkInterfaces()).flat().filter((i) => i && i.family === "IPv4" && !i.internal).map((i) => i.address);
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
        const value = len === 1 ? Buffer.from([apci & 0x3f]) : Buffer.from(msg.subarray(p + 9, p + 8 + len));
        telegrams.push({ ga: dst, value, time: Date.now() });
        if (args.debug) console.log(`  KNX ${gaText(dst)} ${value.toString("hex")}`);
    });
    knxSend = (ga, value, small) => {
        // small: 6 bit value in the APCI (DPT 1), otherwise the bytes follow the APCI
        const data = small ? Buffer.alloc(0) : Buffer.from(value);
        const cemi = Buffer.concat([
            Buffer.from([0x29, 0x00, 0xbc, 0xe0, OWN_ADDRESS >> 8, OWN_ADDRESS & 0xff, ga >> 8, ga & 0xff, 1 + data.length, 0x00,
                0x80 | (small ? value & 0x3f : 0)]),
            data,
        ]);
        const header = Buffer.from([0x06, 0x10, 0x05, 0x30, 0, 0]);
        header.writeUInt16BE(header.length + cemi.length, 4);
        const frame = Buffer.concat([header, cemi]);
        return new Promise((resolve, reject) => knx.send(frame, KNX_PORT, KNX_MULTICAST, (e) => (e ? reject(e) : resolve())));
    };
    knxClose = () => knx.close();
}
const knxBit = (ga, on) => knxSend(ga, on ? 1 : 0, true);
const knxByte = (ga, v) => knxSend(ga, [v & 0xff], false);
const knxPercent = (ga, p) => knxByte(ga, percentToKnx(p));
const knxFloat = (ga, v) => knxSend(ga, dpt9Encode(v), false);
const knxRgb = (ga, rgb) => knxSend(ga, [(rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff], false);
const percentToKnx = (p) => Math.round((p * 255) / 100);
const knxToPercent = (b) => Math.round((b * 100) / 255);
function dpt9Encode(value) {
    let m = Math.round(value * 100);
    let e = 0;
    while (m > 2047 || m < -2048) { m = Math.round(m / 2); e++; }
    const raw = (m < 0 ? 0x8000 : 0) | (e << 11) | (m & 0x7ff);
    return [raw >> 8, raw & 0xff];
}
function dpt9Decode(buf) {
    const raw = buf.readUInt16BE(0);
    let m = raw & 0x7ff;
    if (raw & 0x8000) m -= 2048;
    return 0.01 * m * 2 ** ((raw >> 11) & 0xf);
}
const since = () => Date.now();
const sent = (ga, t0) => telegrams.filter((x) => x.ga === ga && x.time >= t0);
// telegrams of a group address after t0, waits until `count` arrived and then `settle` ms for more (one-telegram checks)
async function collect(ga, t0, count = 1, timeout = 3000, settle = 600) {
    await waitFor(() => sent(ga, t0).length >= count, timeout);
    await sleep(settle);
    return sent(ga, t0);
}
const hex = (list) => list.map((x) => x.value.toString("hex")).join(",") || "-";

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
    const setup = name === "commission" || name === "parts_list"; // always: the other tests need them
    if (args.only && !setup && !name.includes(args.only)) return;
    let ok = false, info = "";
    try {
        const r = await fn();
        ok = r === undefined || r === true || (r && r.ok !== false);
        if (r && r.info) info = r.info;
    } catch (e) {
        info = e && e.message ? e.message : String(e);
    }
    const state = ok ? (KNOWN[name] ? "XPASS" : "PASS") : (KNOWN[name] ? "XFAIL" : "FAIL");
    results.push({ name, state, info });
    console.log(`${state.padEnd(5)}  ${name}${info ? "  - " + info : ""}`);
}
const check = (cond, info) => ({ ok: !!cond, info });
// several conditions with their description: info lists the failed ones (all when everything passed)
function checks(list) {
    const failed = list.filter(([ok]) => !ok);
    return { ok: failed.length === 0, info: (failed.length ? failed : list).map(([, text]) => text).join("; ") };
}

let nodeId;
await test("commission", async () => {
    if (controller.isCommissioned()) {
        nodeId = controller.getCommissionedNodes()[0];
        return check(true, `already commissioned, node ${nodeId}`);
    }
    if (!args.code) return check(false, "--code missing (web page /matter or console: mt code)");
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
// attribute access by name, independent of the features matter.js knows for the cluster client
async function read(endpoint, cluster, attribute) {
    const a = client(endpoint, cluster).attributes[attribute];
    if (!a) throw new Error(`${cluster.name}.${attribute} missing on endpoint ${endpoint}`);
    return a.get(true);
}
async function write(endpoint, cluster, attribute, value) {
    const a = client(endpoint, cluster).attributes[attribute];
    if (!a) throw new Error(`${cluster.name}.${attribute} missing on endpoint ${endpoint}`);
    return a.set(value);
}
const readIs = (endpoint, cluster, attribute, expected, timeout) =>
    waitFor(async () => (await read(endpoint, cluster, attribute)) === expected, timeout);

// endpoint per channel: UniqueID of the bridged node is "<MAC>-<channel>"
const endpointOf = {}; // channel -> {endpoint, types}
let partsInfo = [];
await test("parts_list", async () => {
    const parts = await client(1, Descriptor).getPartsListAttribute(true);
    // the controller builds its endpoint structure from its cache first; after a change of the bridged endpoints
    // (e.g. other firmware / configuration) it rebuilds it from the subscription a little later
    const known = () => parts.every((p) => node.getDeviceById(p) !== undefined);
    if (!(await waitFor(known, 30000))) {
        await node.reconnect();
        await waitFor(() => node.initialized && known(), 60000);
    }
    let bridgedOk = true;
    for (const ep of parts) {
        const types = (await client(ep, Descriptor).getDeviceTypeListAttribute(true)).map((t) => t.deviceType);
        let label = "", unique = "";
        try { label = await client(ep, BridgedDeviceBasicInformation).getNodeLabelAttribute(true); } catch { /* optional */ }
        try { unique = await client(ep, BridgedDeviceBasicInformation).getUniqueIdAttribute(true); } catch { /* optional */ }
        const channel = Number(String(unique).split("-").pop());
        if (channel > 0) endpointOf[channel] = { endpoint: ep, types, label };
        if (!types.includes(0x13)) bridgedOk = false;
        partsInfo.push(`${ep}[${types.map((t) => "0x" + t.toString(16)).join(",")}]'${label}'`);
    }
    return check(parts.length > 0 && bridgedOk, partsInfo.join(" "));
});

if (args.mock) {
    await test("mock_endpoints", async () => {
        const problems = [];
        for (const [channel, def] of Object.entries(MOCK)) {
            const e = endpointOf[channel];
            if (def.types.length === 0) {
                if (e) problems.push(`channel ${channel} '${def.name}' must have no endpoint, has ${e.endpoint}`);
                continue;
            }
            if (!e) { problems.push(`channel ${channel} '${def.name}' without endpoint`); continue; }
            if (!def.types.some((t) => e.types.includes(t)))
                problems.push(`channel ${channel}: device types ${e.types.map((t) => "0x" + t.toString(16))}`);
            if (e.label !== def.name) problems.push(`channel ${channel}: label '${e.label}' != '${def.name}'`);
        }
        return check(problems.length === 0, problems.join("; ") || `${Object.keys(MOCK).length} channels`);
    });
}
const ep = (channel) => {
    const e = endpointOf[channel];
    if (!e) throw new Error(`no endpoint for channel ${channel}`);
    return e.endpoint;
};

// ------------------------------------------------------------------------------------------------ switch
async function switchTests(prefix, endpointFn, cmd, fb) {
    await test(`${prefix}_matter_to_knx`, async () => {
        const onOff = client(endpointFn(), OnOff);
        let t0 = since();
        await onOff.on();
        let t = await collect(cmd, t0);
        const on = t.length === 1 && t[0].value[0] === 1;
        const infoOn = `on: ${hex(t)}`;
        t0 = since();
        await onOff.off();
        t = await collect(cmd, t0);
        return check(on && t.length === 1 && t[0].value[0] === 0, `${infoOn}; off: ${hex(t)}`);
    });
    await test(`${prefix}_knx_to_matter`, async () => {
        const onOff = client(endpointFn(), OnOff);
        const t0 = since();
        await knxBit(fb, true);
        const on = await waitFor(async () => (await onOff.getOnOffAttribute(true)) === true);
        await knxBit(fb, false);
        const off = await waitFor(async () => (await onOff.getOnOffAttribute(true)) === false);
        // a status from KNX must not be sent back to KNX (echo)
        await sleep(500);
        const echo = sent(cmd, t0).length;
        return check(on && off && echo === 0, `on ${on}, off ${off}, echo telegrams ${echo}`);
    });
}

const switchChannel = args.mock ? { endpoint: () => ep(1), cmd: ko(1, 1), fb: ko(1, 2) } : (parseChannel(args.switch) && { ...parseChannel(args.switch), endpoint: () => parseChannel(args.switch).endpoint });
const dimmerChannel = args.mock ? { endpoint: () => ep(2), cmd: ko(2, 1), fb: ko(2, 2) } : (parseChannel(args.dimmer) && { ...parseChannel(args.dimmer), endpoint: () => parseChannel(args.dimmer).endpoint });

if (switchChannel) {
    await switchTests("switch", switchChannel.endpoint, switchChannel.cmd, switchChannel.fb);
    await test("switch_burst", async () => {
        const onOff = client(switchChannel.endpoint(), OnOff);
        const t0 = since();
        for (let i = 0; i < 20; i++) await onOff.toggle();
        await sleep(1500);
        const t = sent(switchChannel.cmd, t0);
        const state = await onOff.getOnOffAttribute(true);
        const last = t.length ? t[t.length - 1].value[0] === 1 : undefined;
        // fast changes are combined in the OpenBUS loop: at most 20 telegrams, the last one is the final state
        return check(t.length >= 1 && t.length <= 20 && last === state, `${t.length} telegrams, final ${state}, last telegram ${last}`);
    });
}

if (dimmerChannel) {
    const dEp = dimmerChannel.endpoint;
    await test("dimmer_matter_to_knx", async () => {
        const level = client(dEp(), LevelControl);
        const onOff = client(dEp(), OnOff);
        let t0 = since();
        await level.moveToLevelWithOnOff({ level: 127, transitionTime: 0, optionsMask: {}, optionsOverride: {} });
        let t = await collect(dimmerChannel.cmd, t0);
        // one Matter command -> exactly one KNX telegram (LevelControl steps are combined by the bridge)
        const okLevel = t.length === 1 && knxToPercent(t[0].value[0]) === 50;
        const info1 = `level 127: ${t.map((x) => knxToPercent(x.value[0]) + "%").join(",")}`;
        t0 = since();
        await onOff.off();
        t = await collect(dimmerChannel.cmd, t0);
        const okOff = t.length === 1 && t[0].value[0] === 0;
        return check(okLevel && okOff, `${info1}; off: ${t.map((x) => knxToPercent(x.value[0]) + "%").join(",")}`);
    });
    await test("dimmer_on_off_one_telegram", async () => {
        // On restores the stored level: one telegram with the switch-on value of the ETS, Off: one telegram 0 %
        const onOff = client(dEp(), OnOff);
        let t0 = since();
        await onOff.on();
        let t = await collect(dimmerChannel.cmd, t0);
        const okOn = t.length === 1 && t[0].value[0] > 0;
        const info = `on: ${t.map((x) => knxToPercent(x.value[0]) + "%").join(",")}`;
        t0 = since();
        await onOff.off();
        t = await collect(dimmerChannel.cmd, t0);
        return check(okOn && t.length === 1 && t[0].value[0] === 0, `${info}; off: ${t.map((x) => knxToPercent(x.value[0]) + "%").join(",")}`);
    });
    await test("dimmer_knx_to_matter", async () => {
        const level = client(dEp(), LevelControl);
        const onOff = client(dEp(), OnOff);
        const t0 = since();
        await knxPercent(dimmerChannel.fb, 25);
        const on = await waitFor(async () => (await onOff.getOnOffAttribute(true)) === true && (await level.getCurrentLevelAttribute(true)) === 64);
        await knxByte(dimmerChannel.fb, 0);
        const off = await waitFor(async () => (await onOff.getOnOffAttribute(true)) === false);
        const keptLevel = await level.getCurrentLevelAttribute(true);
        await sleep(500);
        const echo = sent(dimmerChannel.cmd, t0).length;
        return check(on && off && keptLevel === 64 && echo === 0, `25% -> level 64 ${on}, off ${off}, level kept ${keptLevel}, echo ${echo}`);
    });
}

if (args.mock) {
    // ---------------------------------------------------------------------------------------- other switch types
    await switchTests("plug", () => ep(3), ko(3, 1), ko(3, 2));
    await switchTests("light_switch", () => ep(27), ko(27, 1), ko(27, 2));

    // ---------------------------------------------------------------------------------------- RGB (switch KO)
    await test("rgb_knx_to_matter", async () => {
        const e = ep(11);
        const t0 = since();
        await knxRgb(ko(11, 2), 0x0000ff);
        await knxBit(ko(11, 4), true);
        const hue = await readIs(e, ColorControl, "currentHue", 169);
        const sat = await readIs(e, ColorControl, "currentSaturation", 254);
        const lvl = await readIs(e, LevelControl, "currentLevel", 254);
        const on = await readIs(e, OnOff, "onOff", true);
        await sleep(500);
        const echo = sent(ko(11, 1), t0).length + sent(ko(11, 3), t0).length;
        return checks([[hue, `hue ${await read(e, ColorControl, "currentHue")}`], [sat, "saturation 254"], [lvl, "level 254"],
            [on, "on"], [echo === 0, `echo ${echo}`]]);
    });
    await test("rgb_matter_to_knx", async () => {
        const e = ep(11);
        const color = client(e, ColorControl);
        let t0 = since();
        await color.moveToHueAndSaturation({ hue: 0, saturation: 254, transitionTime: 0, optionsMask: {}, optionsOverride: {} });
        let t = await collect(ko(11, 1), t0);
        const red = t.length === 1 && t[0].value[0] >= 0xfe && t[0].value[1] <= 1 && t[0].value[2] <= 1;
        const info = [`red: ${hex(t)}`];
        t0 = since();
        await client(e, OnOff).off();
        t = await collect(ko(11, 3), t0);
        const off = t.length === 1 && t[0].value[0] === 0;
        info.push(`off: ${hex(t)} rgb ${hex(sent(ko(11, 1), t0))}`);
        t0 = since();
        await client(e, OnOff).on();
        t = await collect(ko(11, 3), t0);
        const on = t.length === 1 && t[0].value[0] === 1 && sent(ko(11, 1), t0).length === 0;
        info.push(`on: ${hex(t)} rgb ${hex(sent(ko(11, 1), t0))}`);
        t0 = since();
        await client(e, LevelControl).moveToLevel({ level: 127, transitionTime: 0, optionsMask: {}, optionsOverride: {} });
        t = await collect(ko(11, 1), t0);
        const half = t.length === 1 && Math.abs(t[0].value[0] - 127) <= 2 && t[0].value[1] <= 1;
        info.push(`level 127: ${hex(t)}`);
        return check(red && off && on && half, info.join("; "));
    });

    // ---------------------------------------------------------------------------------------- blinds
    await test("jalousie_matter_to_knx", async () => {
        const e = ep(4);
        const wc = client(e, WindowCovering);
        let t0 = since();
        await wc.goToLiftPercentage({ liftPercent100thsValue: 4000 });
        const lift = await collect(ko(4, 1), t0);
        t0 = since();
        await wc.goToTiltPercentage({ tiltPercent100thsValue: 3000 });
        const tilt = await collect(ko(4, 7), t0);
        return checks([[lift.length === 1 && knxToPercent(lift[0].value[0]) === 40, `lift 40%: ${hex(lift)}`],
            [tilt.length === 1 && knxToPercent(tilt[0].value[0]) === 30, `tilt 30%: ${hex(tilt)}`]]);
    });
    await test("jalousie_knx_to_matter", async () => {
        const e = ep(4);
        const t0 = since();
        await knxPercent(ko(4, 2), 60);
        await knxPercent(ko(4, 8), 20);
        const lift = await readIs(e, WindowCovering, "currentPositionLiftPercent100ths", 6000);
        const target = await readIs(e, WindowCovering, "targetPositionLiftPercent100ths", 6000);
        const tilt = await readIs(e, WindowCovering, "currentPositionTiltPercent100ths", 2000);
        await knxBit(ko(4, 3), true); // moving down
        const moving = await waitFor(async () => {
            const s = await read(e, WindowCovering, "operationalStatus");
            return s.global === 2 && s.lift === 2;
        });
        await knxBit(ko(4, 3), false);
        const stopped = await waitFor(async () => (await read(e, WindowCovering, "operationalStatus")).global === 0);
        await sleep(500);
        const echo = sent(ko(4, 1), t0).length + sent(ko(4, 7), t0).length;
        return checks([[lift, "lift 6000"], [target, "target 6000"], [tilt, "tilt 2000"], [moving, "closing"],
            [stopped, "stopped"], [echo === 0, `echo ${echo}`]]);
    });
    await test("jalousie_stop_while_moving", async () => {
        // moving to 100 %, KNX reports 70 % while moving: StopMotion -> the current position stops the actuator
        const e = ep(4);
        const wc = client(e, WindowCovering);
        await knxPercent(ko(4, 2), 0);
        await readIs(e, WindowCovering, "targetPositionLiftPercent100ths", 0);
        let t0 = since();
        await wc.goToLiftPercentage({ liftPercent100thsValue: 10000 });
        const down = await collect(ko(4, 1), t0);
        await knxBit(ko(4, 3), true);
        await knxPercent(ko(4, 2), 70);
        await readIs(e, WindowCovering, "currentPositionLiftPercent100ths", 7000);
        t0 = since();
        await wc.stopMotion();
        const stop = await collect(ko(4, 1), t0);
        await knxBit(ko(4, 3), false);
        const target = await readIs(e, WindowCovering, "targetPositionLiftPercent100ths", 7000);
        return checks([[down.length === 1 && down[0].value[0] === 255, `down: ${hex(down)}`],
            [stop.length === 1 && knxToPercent(stop[0].value[0]) === 70, `stop: ${hex(stop)}`], [target, "target 7000 after stop"]]);
    });
    await test("rolladen_up_down", async () => {
        // up / down handling "up and down": 0 / 100 % go to the up/down KO, positions in between to the position KO
        const e = ep(5);
        const wc = client(e, WindowCovering);
        await knxPercent(ko(5, 2), 50);
        await readIs(e, WindowCovering, "targetPositionLiftPercent100ths", 5000);
        let t0 = since();
        await wc.upOrOpen();
        const up = await collect(ko(5, 5), t0);
        const upPos = sent(ko(5, 1), t0);
        await knxPercent(ko(5, 2), 0);
        await readIs(e, WindowCovering, "targetPositionLiftPercent100ths", 0);
        t0 = since();
        await wc.downOrClose();
        const down = await collect(ko(5, 5), t0);
        await knxPercent(ko(5, 2), 100);
        await readIs(e, WindowCovering, "targetPositionLiftPercent100ths", 10000);
        t0 = since();
        await wc.goToLiftPercentage({ liftPercent100thsValue: 2500 });
        const pos = await collect(ko(5, 1), t0);
        return checks([[up.length === 1 && up[0].value[0] === 0 && upPos.length === 0, `up: ${hex(up)} position ${hex(upPos)}`],
            [down.length === 1 && down[0].value[0] === 1, `down: ${hex(down)}`],
            [pos.length === 1 && knxToPercent(pos[0].value[0]) === 25, `25%: ${hex(pos)}`]]);
    });
    await test("rolladen_stop_telegram", async () => {
        // moving up, UpOrOpen again: with "stop" configured the stop KO stops the drive (no up telegram)
        const e = ep(5);
        const wc = client(e, WindowCovering);
        await knxPercent(ko(5, 2), 50);
        await readIs(e, WindowCovering, "targetPositionLiftPercent100ths", 5000);
        let t0 = since();
        await wc.downOrClose();
        await collect(ko(5, 5), t0, 1, 3000, 200);
        await knxBit(ko(5, 3), true); // moving down
        await waitFor(async () => (await read(e, WindowCovering, "operationalStatus")).global === 2);
        t0 = since();
        await wc.upOrOpen();
        const stop = await collect(ko(5, 6), t0);
        const upDown = sent(ko(5, 5), t0);
        await knxBit(ko(5, 3), false);
        return check(stop.length === 1 && upDown.length === 0, `stop: ${hex(stop)}, up/down: ${hex(upDown)}`);
    });
    await test("markise", async () => {
        const e = ep(12);
        const t0 = since();
        await client(e, WindowCovering).goToLiftPercentage({ liftPercent100thsValue: 4000 });
        const lift = await collect(ko(12, 1), t0);
        const t1 = since();
        await knxPercent(ko(12, 2), 70);
        const current = await readIs(e, WindowCovering, "currentPositionLiftPercent100ths", 7000);
        await sleep(500);
        const type = await read(e, WindowCovering, "type");
        return checks([[lift.length === 1 && knxToPercent(lift[0].value[0]) === 40, `40%: ${hex(lift)}`], [current, "current 7000"],
            [sent(ko(12, 1), t1).length === 0, "no echo"], [type === 5 /* Awning */, `type ${type}`]]);
    });

    // ---------------------------------------------------------------------------------------- door / window
    // KNX 100 % = open, Matter 0 % = open
    async function doorWindowTests(name, channel) {
        await test(`${name}_matter_to_knx`, async () => {
            const wc = client(ep(channel), WindowCovering);
            await knxPercent(ko(channel, 2), 0);
            await readIs(ep(channel), WindowCovering, "targetPositionLiftPercent100ths", 10000);
            let t0 = since();
            await wc.goToLiftPercentage({ liftPercent100thsValue: 0 });
            const open = await collect(ko(channel, 1), t0);
            await knxPercent(ko(channel, 2), 100);
            await readIs(ep(channel), WindowCovering, "targetPositionLiftPercent100ths", 0);
            t0 = since();
            await wc.goToLiftPercentage({ liftPercent100thsValue: 7000 });
            const pos = await collect(ko(channel, 1), t0);
            return checks([[open.length === 1 && open[0].value[0] === 255, `open: ${hex(open)}`],
                [pos.length === 1 && knxToPercent(pos[0].value[0]) === 30, `30% open: ${hex(pos)}`]]);
        });
        await test(`${name}_knx_to_matter`, async () => {
            const e = ep(channel);
            const t0 = since();
            await knxPercent(ko(channel, 2), 100);
            const open = await readIs(e, WindowCovering, "currentPositionLiftPercent100ths", 0);
            await knxPercent(ko(channel, 2), 20);
            const pos = await readIs(e, WindowCovering, "currentPositionLiftPercent100ths", 8000);
            await knxBit(ko(channel, 4), true); // opening
            const opening = await waitFor(async () => (await read(e, WindowCovering, "operationalStatus")).global === 1);
            await knxBit(ko(channel, 4), false);
            await sleep(500);
            const echo = sent(ko(channel, 1), t0).length + sent(ko(channel, 5), t0).length;
            return checks([[open, "open -> 0"], [pos, "20 % -> 8000"], [opening, "opening"], [echo === 0, `echo ${echo}`]]);
        });
    }
    await doorWindowTests("tuer", 7);
    await doorWindowTests("fenster", 13);
    await test("garage_matter_to_knx", async () => {
        // no percent: open / close KO (DPT 1.009, 0 = open, 1 = close), feedback bit 1 = opened
        const e = ep(8);
        const wc = client(e, WindowCovering);
        await knxBit(ko(8, 2), false);
        await readIs(e, WindowCovering, "targetPositionLiftPercent100ths", 10000);
        let t0 = since();
        await wc.upOrOpen();
        const open = await collect(ko(8, 5), t0);
        await knxBit(ko(8, 2), true);
        await readIs(e, WindowCovering, "targetPositionLiftPercent100ths", 0);
        t0 = since();
        await wc.downOrClose();
        const close = await collect(ko(8, 5), t0);
        return checks([[open.length === 1 && open[0].value[0] === 0, `open: ${hex(open)}`],
            [close.length === 1 && close[0].value[0] === 1, `close: ${hex(close)}`]]);
    });
    await test("garage_knx_to_matter", async () => {
        const e = ep(8);
        const t0 = since();
        await knxBit(ko(8, 2), true);
        const open = await readIs(e, WindowCovering, "currentPositionLiftPercent100ths", 0);
        await knxBit(ko(8, 2), false);
        const closed = await readIs(e, WindowCovering, "currentPositionLiftPercent100ths", 10000);
        await sleep(500);
        const echo = sent(ko(8, 5), t0).length;
        return checks([[open, "opened -> 0"], [closed, "closed -> 10000"], [echo === 0, `echo ${echo}`]]);
    });

    // ---------------------------------------------------------------------------------------- fan
    await test("fan_matter_to_knx", async () => {
        const e = ep(6);
        await knxBit(ko(6, 2), false);
        await knxBit(ko(6, 4), false);
        await readIs(e, FanControl, "fanMode", FanControl.FanMode.Off);
        let t0 = since();
        await write(e, FanControl, "fanMode", FanControl.FanMode.High);
        const on = await collect(ko(6, 1), t0);
        t0 = since();
        await write(e, FanControl, "fanMode", FanControl.FanMode.Auto);
        const auto = await collect(ko(6, 3), t0);
        t0 = since();
        await write(e, FanControl, "fanMode", FanControl.FanMode.Off);
        const offAuto = await collect(ko(6, 3), t0);
        const off = await collect(ko(6, 1), t0, 1, 1000);
        t0 = since();
        await write(e, FanControl, "percentSetting", 50);
        const percent = await collect(ko(6, 1), t0);
        await write(e, FanControl, "fanMode", FanControl.FanMode.Off);
        return checks([[on.length === 1 && on[0].value[0] === 1, `high: ${hex(on)}`],
            [auto.length === 1 && auto[0].value[0] === 1, `auto: ${hex(auto)}`],
            [offAuto.length === 1 && offAuto[0].value[0] === 0 && off.length === 1 && off[0].value[0] === 0, `off: auto ${hex(offAuto)} switch ${hex(off)}`],
            [percent.length === 1 && percent[0].value[0] === 1, `50 %: ${hex(percent)}`]]);
    });
    await test("fan_knx_to_matter", async () => {
        const e = ep(6);
        const t0 = since();
        await knxBit(ko(6, 2), true);
        const high = await readIs(e, FanControl, "fanMode", FanControl.FanMode.High);
        const pct = await readIs(e, FanControl, "percentCurrent", 100);
        await knxBit(ko(6, 4), true);
        const auto = await readIs(e, FanControl, "fanMode", FanControl.FanMode.Auto);
        await knxBit(ko(6, 4), false);
        await knxBit(ko(6, 2), false);
        const off = await readIs(e, FanControl, "fanMode", FanControl.FanMode.Off);
        await sleep(500);
        const echo = sent(ko(6, 1), t0).length + sent(ko(6, 3), t0).length;
        return checks([[high, "on -> High"], [pct, "PercentCurrent 100"], [auto, "automatic -> Auto"], [off, "off -> Off"], [echo === 0, `echo ${echo}`]]);
    });
    await test("fan_without_auto", async () => {
        // no automatic in the ETS: Auto (accepted by the CHIP fan server) switches on, the mode shows High
        const e = ep(25);
        const seq = await read(e, FanControl, "fanModeSequence");
        await write(e, FanControl, "fanMode", FanControl.FanMode.Off);
        await sleep(800);
        let t0 = since();
        await write(e, FanControl, "fanMode", FanControl.FanMode.Auto);
        const on = await collect(ko(25, 1), t0);
        const high = await readIs(e, FanControl, "fanMode", FanControl.FanMode.High);
        const autoTelegrams = sent(ko(25, 3), t0).length;
        t0 = since();
        await write(e, FanControl, "fanMode", FanControl.FanMode.Off);
        const off = await collect(ko(25, 1), t0);
        return checks([[seq === FanControl.FanModeSequence.OffHigh, `sequence ${seq}`],
            [on.length === 1 && on[0].value[0] === 1, `auto -> on: ${hex(on)}`],
            [high, `mode after auto ${await read(e, FanControl, "fanMode")}`], [autoTelegrams === 0, `automatic telegrams ${autoTelegrams}`],
            [off.length === 1 && off[0].value[0] === 0, `off: ${hex(off)}`]]);
    });

    // ---------------------------------------------------------------------------------------- lock
    await test("lock_matter_to_knx", async () => {
        const dl = client(ep(9), DoorLock);
        const timed = { asTimedRequest: true, timedRequestTimeout: Seconds(5) };
        let t0 = since();
        await dl.lockDoor({}, timed);
        const lock = await collect(ko(9, 1), t0);
        t0 = since();
        await dl.unlockDoor({}, timed);
        const unlock = await collect(ko(9, 1), t0);
        return checks([[lock.length === 1 && lock[0].value[0] === 0, `lock: ${hex(lock)}`],
            [unlock.length === 1 && unlock[0].value[0] === 1, `unlock: ${hex(unlock)}`]]);
    });
    await test("lock_knx_to_matter", async () => {
        const e = ep(9);
        const t0 = since();
        await knxBit(ko(9, 2), false); // locked
        const locked = await readIs(e, DoorLock, "lockState", DoorLock.LockState.Locked);
        await knxBit(ko(9, 2), true); // unlocked
        const unlocked = await readIs(e, DoorLock, "lockState", DoorLock.LockState.Unlocked);
        await knxBit(ko(9, 3), true); // blocked
        const blocked = await readIs(e, DoorLock, "lockState", DoorLock.LockState.NotFullyLocked);
        await knxBit(ko(9, 3), false);
        await sleep(500);
        const echo = sent(ko(9, 1), t0).length;
        return checks([[locked, "locked"], [unlocked, "unlocked"], [blocked, "blocked -> NotFullyLocked"], [echo === 0, `echo ${echo}`]]);
    });

    // ---------------------------------------------------------------------------------------- scene
    await test("scene", async () => {
        const e = ep(26);
        const t0 = since();
        await client(e, OnOff).on();
        const t = await collect(ko(26, 1), t0, 1, 3000, 300);
        const onNow = await read(e, OnOff, "onOff");
        const back = await readIs(e, OnOff, "onOff", false, 4000);
        return checks([[t.length === 1 && t[0].value[0] === 4, `scene 5 -> KNX 4: ${hex(t)}`], [back, `OnOff back to false (was ${onNow})`]]);
    });

    // ---------------------------------------------------------------------------------------- alarms
    async function alarmTest(name, channel, cluster, attribute, active, inactive) {
        await test(`alarm_${name}`, async () => {
            const e = ep(channel);
            await knxBit(ko(channel, 1), true);
            const a = await waitFor(async () => JSON.stringify(await read(e, cluster, attribute)) === JSON.stringify(active));
            const va = await read(e, cluster, attribute);
            await knxBit(ko(channel, 1), false);
            const i = await waitFor(async () => JSON.stringify(await read(e, cluster, attribute)) === JSON.stringify(inactive));
            const vi = await read(e, cluster, attribute);
            return check(a && i, `active ${JSON.stringify(va)}, inactive ${JSON.stringify(vi)}`);
        });
    }
    await alarmTest("contact", 10, BooleanState, "stateValue", false, true);
    await alarmTest("motion", 14, OccupancySensing, "occupancy", { occupied: true }, { occupied: false });
    await alarmTest("presence", 15, OccupancySensing, "occupancy", { occupied: true }, { occupied: false });
    await alarmTest("leak", 16, BooleanState, "stateValue", true, false);
    await alarmTest("smoke", 17, SmokeCoAlarm, "smokeState", SmokeCoAlarm.AlarmState.Critical, SmokeCoAlarm.AlarmState.Normal);
    await alarmTest("co2", 18, AirQuality, "airQuality", AirQuality.AirQualityEnum.Poor, AirQuality.AirQualityEnum.Good);
    await alarmTest("co", 19, SmokeCoAlarm, "coState", SmokeCoAlarm.AlarmState.Critical, SmokeCoAlarm.AlarmState.Normal);

    // ---------------------------------------------------------------------------------------- displays
    // tolerance: DPT 9 has 11 bit mantissa (1000 lx is sent as 1000.32 lx)
    async function displayTest(name, channel, cluster, value, expected, tolerance = 0) {
        await test(`display_${name}`, async () => {
            const e = ep(channel);
            await knxFloat(ko(channel, 1), value);
            const ok = await waitFor(async () => Math.abs((await read(e, cluster, "measuredValue")) - expected) <= tolerance);
            return check(ok, `${value} -> ${await read(e, cluster, "measuredValue")} (expected ${expected})`);
        });
    }
    await displayTest("temperature", 20, TemperatureMeasurement, 21.5, 2150);
    await displayTest("humidity", 21, RelativeHumidityMeasurement, 45, 4500);
    await displayTest("lux", 22, IlluminanceMeasurement, 1000, 30001, 2);

    // ---------------------------------------------------------------------------------------- thermostat
    const SM = Thermostat.SystemMode;
    await test("thermostat_matter_to_knx", async () => {
        // heating + cooling, bit KOs: KO 4 heating, KO 7 cooling
        const e = ep(23);
        let t0 = since();
        await write(e, Thermostat, "occupiedHeatingSetpoint", 2250);
        const setpoint = await collect(ko(23, 1), t0);
        t0 = since();
        await write(e, Thermostat, "systemMode", SM.Cool);
        const coolH = await collect(ko(23, 4), t0);
        const coolC = await collect(ko(23, 7), t0, 1, 500, 0);
        t0 = since();
        await write(e, Thermostat, "systemMode", SM.Heat);
        const heatH = await collect(ko(23, 4), t0);
        const heatC = await collect(ko(23, 7), t0, 1, 500, 0);
        t0 = since();
        await write(e, Thermostat, "occupiedCoolingSetpoint", 2400);
        const coolSetpoint = await collect(ko(23, 1), t0);
        t0 = since();
        await write(e, Thermostat, "systemMode", SM.Off);
        const offH = await collect(ko(23, 4), t0);
        const offC = await collect(ko(23, 7), t0, 1, 500, 0);
        const v = (l) => (l.length === 1 ? l[0].value[0] : hex(l));
        return checks([[setpoint.length === 1 && dpt9Decode(setpoint[0].value) === 22.5, `heating setpoint 22.5: ${setpoint.map((x) => dpt9Decode(x.value))}`],
            [v(coolH) === 0 && v(coolC) === 1, `cool: heating ${v(coolH)} cooling ${v(coolC)}`],
            [v(heatH) === 1 && v(heatC) === 0, `heat: heating ${v(heatH)} cooling ${v(heatC)}`],
            [coolSetpoint.length === 1 && dpt9Decode(coolSetpoint[0].value) === 24, `cooling setpoint 24: ${coolSetpoint.map((x) => dpt9Decode(x.value))}`],
            [v(offH) === 0 && v(offC) === 0, `off: heating ${v(offH)} cooling ${v(offC)}`]]);
    });
    await test("thermostat_knx_to_matter", async () => {
        const e = ep(23);
        const t0 = since();
        await knxFloat(ko(23, 3), 21.5);
        const local = await readIs(e, Thermostat, "localTemperature", 2150);
        await knxFloat(ko(23, 2), 23);
        const heatSp = await readIs(e, Thermostat, "occupiedHeatingSetpoint", 2300);
        const coolSp = await readIs(e, Thermostat, "occupiedCoolingSetpoint", 2300);
        await knxBit(ko(23, 8), false);
        await knxBit(ko(23, 5), true);
        const heat = await readIs(e, Thermostat, "systemMode", SM.Heat);
        await knxBit(ko(23, 6), true); // heating active
        const running = await waitFor(async () => (await read(e, Thermostat, "thermostatRunningState")).heat === true);
        await knxBit(ko(23, 6), false);
        await knxBit(ko(23, 5), false);
        await knxBit(ko(23, 8), true);
        const cool = await readIs(e, Thermostat, "systemMode", SM.Cool);
        await knxBit(ko(23, 8), false);
        const off = await readIs(e, Thermostat, "systemMode", SM.Off);
        await sleep(500);
        const echo = sent(ko(23, 1), t0).length + sent(ko(23, 4), t0).length + sent(ko(23, 7), t0).length;
        return checks([[local, "LocalTemperature 2150"], [heatSp, "heating setpoint 2300"], [coolSp, "cooling setpoint 2300"],
            [heat, "Heat"], [running, "running state heat"], [cool, "Cool"], [off, "Off"], [echo === 0, `echo ${echo}`]]);
    });
    await test("thermostat_hvac", async () => {
        // heating only, HVAC mode KO (DPT 20.105: 1 heat, 3 cool, 6 off, 0 auto)
        const e = ep(24);
        const seq = await read(e, Thermostat, "controlSequenceOfOperation");
        let t0 = since();
        await write(e, Thermostat, "systemMode", SM.Heat);
        const heat = await collect(ko(24, 4), t0);
        t0 = since();
        await write(e, Thermostat, "systemMode", SM.Off);
        const off = await collect(ko(24, 4), t0);
        t0 = since();
        let refused = false;
        try { await write(e, Thermostat, "systemMode", SM.Cool); } catch { refused = true; }
        await sleep(800);
        const cool = sent(ko(24, 4), t0);
        const modeAfterCool = await read(e, Thermostat, "systemMode");
        const t1 = since();
        await knxByte(ko(24, 5), 1);
        const fbHeat = await readIs(e, Thermostat, "systemMode", SM.Heat);
        await knxByte(ko(24, 5), 6);
        const fbOff = await readIs(e, Thermostat, "systemMode", SM.Off);
        await sleep(500);
        const echo = sent(ko(24, 4), t1).length;
        return checks([[seq === Thermostat.ControlSequenceOfOperation.HeatingOnly, `sequence ${seq}`],
            [heat.length === 1 && heat[0].value[0] === 1, `heat: ${hex(heat)}`], [off.length === 1 && off[0].value[0] === 6, `off: ${hex(off)}`],
            [cool.length === 0 && modeAfterCool !== SM.Cool, `cool: refused ${refused}, telegrams ${hex(cool)}, mode ${modeAfterCool}`],
            [fbHeat, "HVAC 1 -> Heat"], [fbOff, "HVAC 6 -> Off"], [echo === 0, `echo ${echo}`]]);
    });
}

finish();

async function finish() {
    const failed = results.filter((r) => r.state === "FAIL").length;
    console.log(`\n${results.length} tests, ${failed} failed`);
    try { await controller.close(); } catch { /* ignore */ }
    knxClose();
    process.exit(failed ? 1 : 0);
}

// SPDX-License-Identifier: MIT
// ABI shared with src/{cmd,config,button_shortcut,button_remap}. Keep the
// complete reports so changing one option never drops an unrelated byte.
const Dongle = (() => {
  "use strict";
  const filters = [0x0ce6, 0x0df2].map(productId =>
    ({vendorId: 0x054c, productId, usagePage: 1, usage: 5}));
  const ids = [0xf6, 0xf7, 0xf8, 0xf9, 0xfa, 0xfb];
  const banks = [["config", 0xf7, 41], ["mapping", 0xfa, 55], ["shortcuts", 0xfb, 63]];
  const gpio = [255, ...Array.from({length: 21}, (_, i) => i+2), 26, 27, 28];
  const blank = [255, 255, 0, 0, 0, 0, 0];
  const magic = [71, 73, 80, 50, 1];
  const le16 = (bytes, i) => bytes[i] | bytes[i+1] << 8;
  const hex = bytes => Array.from(bytes, n => n.toString(16).padStart(2, "0")).join("").toUpperCase();
  const same = (a, b) => a.length === b.length && a.every((v, i) => v === b[i]);
  const changes = (a, b) => banks.filter(([k]) => !same(a[k], b[k])).map(([k]) => k);
  const clone = s => Object.fromEntries(banks.map(([k]) => [k, s[k].slice()]));
  const gain = c => new DataView(c.buffer, c.byteOffset, c.byteLength).getFloat32(1, true);
  const setGain = (c, g) => new DataView(c.buffer, c.byteOffset, c.byteLength).setFloat32(1, g, true);
  function check(value, message) { if (!value) throw new Error(message); }

  function defaults() {
    const config = Uint8Array.of(5,0,0,128,63,100,100,2,30,0,1,48,2,0,0,0,0,0,0,0,255,
      0,0,0,0,0,10,10,0,0,3,255,215,0,0,0,1,0,1,20,1);
    const mapping = new Uint8Array(55).fill(27);
    for (let i=0; i<27; ++i) mapping[i] = i;
    mapping[36] = 0xa1;
    mapping.fill(95, 45, 53);
    mapping[53] = 0;
    mapping[54] = 0xa2;
    const shortcuts = new Uint8Array(63);
    for (let i=0; i<9; ++i) shortcuts.set(blank, 7*i);
    return {config, mapping, shortcuts};
  }
  function checkSlot(slot, index) {
    if (same(slot, blank)) return;
    const [a,b,action,lo,hi,res,flag] = slot;
    const need = (ok, why) => check(ok, "快捷键 " + (index+1) + " 的" + why);
    const trigger = id => id < 27 || (id >= 28 && id <= 35);
    const chord = b !== 253 && b !== 254;
    need(trigger(a) && (!chord || trigger(b)), "触发键无效");
    if (chord) {
      need(a !== b, "两个按键不能相同");
      need(a > 7 || b > 7, "两个方向键无法同时触发");
      need(a < 28 || b < 28 || ((a-28) ^ (b-28)) !== 1, "摇杆方向互斥");
    }
    need(!res && action <= 2 && [0,1,2,4].includes(flag), "动作格式不受支持");
    if (flag === 1) need(chord, "组合双击需要两个键");
    if (flag === 2) need(action === 0 && b !== 254, "按住模式只支持键盘和单击触发");
    if (flag === 4) need(action === 0 && chord && lo && hi >= 4, "分段按住需要组合、修饰键和普通键");
    if (action === 0) need(hi <= 115 && (lo || hi), "键盘按键未设置或超过 F24");
    if (action === 1) need(!lo && !hi, "断开动作包含多余数据");
    if (action === 2) need(le16(slot, 3) >= 1 && le16(slot, 3) <= 767, "媒体用法编号需在 1 到 767 之间");
  }
  function validate(s) {
    for (const [k,,n] of banks) {
      check(s?.[k] instanceof Uint8Array && s[k].length === n, "配置区长度不匹配");
    }
    const {config:c, mapping:m, shortcuts:f} = s;
    check(c[0] === 5 && [36,38,40].every(i => c[i] === 1), "需要新版 41 字节配置 v5，已阻止写入");
    check(gain(c) >= 1 && gain(c) <= 2, "触觉增益需在 1 到 2 之间");
    const max = {5:127,6:127,7:7,8:60,9:1,10:3,11:128,12:2,13:1,14:1,15:3,16:3,
      17:1,18:10,19:2,21:1,22:1,23:1,24:1,25:2,26:20,27:20,28:1,29:1,30:10,
      34:1,35:1,37:1,39:27};
    for (const [i,limit] of Object.entries(max)) check(c[i] <= limit, "配置字段 " + i + " 超出范围");
    check(c[11] >= 16 && c[26] && c[27] && c[39] !== 21, "缓冲区、触控速度或组合键无效");
    check(gpio.includes(c[20]), "这个 GPIO 不适用于 Pico 2 W");
    check(m[36] === 0xa1 && m[54] === 0xa2, "缺少触摸板或摇杆映射扩展");
    check(m.subarray(0,36).every(x => x <= 27) && m.subarray(37,45).every(x => x <= 27),
      "映射目标无效");
    check(m.subarray(45,53).every(x => x >= 10 && x <= 100), "摇杆阈值需在 10% 到 100% 之间");
    for (let i=0; i<9; ++i) checkSlot(f.subarray(i*7, i*7+7), i);
    return s;
  }
  function exportJson(s) {
    validate(s);
    const out = {format:"DS5Dongle-Pico2W-v5"};
    for (const [name] of banks) out[name] = Array.from(s[name]);
    return JSON.stringify(out, null, 2);
  }
  function importJson(text) {
    check(text.length < 16384, "文件过大");
    const obj = JSON.parse(text);
    check(obj?.format === "DS5Dongle-Pico2W-v5", "请使用本页面导出的 v5 配置");
    const s = {};
    for (const [k,,n] of banks) {
      check(Array.isArray(obj[k]) && obj[k].length === n &&
        obj[k].every(x => Number.isInteger(x) && x >= 0 && x <= 255), "文件中的配置区无效");
      s[k] = Uint8Array.from(obj[k]);
    }
    return validate(s);
  }
  function parseStatus(raw) {
    check(raw.length >= 34 && same(raw.subarray(0,5), magic), "未识别到 M2 状态");
    const status = {bt:!!raw[5], phase:raw[6], reason:raw[7], switches:raw[8], drops:raw[9],
      before:raw[11], saves:raw[32], saved:raw[33]};
    if (raw[10]) {
      const t = raw.subarray(12,32);
      status.trace = {state:t[0], hello:t[2], requests:t[3], acks:t[4], accepted:t[5],
        complete:t[6], starts:t[7], timeouts:t[8], reports:le16(t,9), cursor:t[11],
        last:hex(t.subarray(12,16)), btReports:le16(t,16), flags:t[18], errors:t[19], raw:"G2"+hex(t)};
    }
    if (raw.length >= 56 && raw[34] === 82 && raw[35] === 49) {
      const t = raw.subarray(36,56);
      status.motor = {commands:le16(t,0), queued:le16(t,2), errors:t[4], improved:!!t[5],
        firmware:le16(t,6), mask:t[8], levels:Array.from(t.subarray(9,13)), duration:t[13]*10,
        delay:t[14]*10, repeat:t[15], sent:Array.from(t.subarray(16,20)), raw:"R1"+hex(t)};
    }
    return status;
  }
  function signal(t) {
    const rssi = t[0] > 127 ? t[0]-256 : t[0];
    return {rssi:rssi < 0 ? rssi : null, mic:t[1]&128 ? !!(t[1]&1) : null,
      speaker:t[1]&128 ? !!(t[1]&2) : null};
  }
  function isDongle(d) {
    if (!filters.some(f => f.vendorId === d?.vendorId && f.productId === d.productId)) return false;
    const reports = new Set();
    function walk(item) {
      for (const f of item.featureReports || []) reports.add(f.reportId);
      for (const child of item.children || []) walk(child);
    }
    for (const item of d.collections || []) if (item.usagePage === 1 && item.usage === 5) walk(item);
    return ids.every(i => reports.has(i));
  }
  function body(view, id, minimum) {
    // Chromium prepends the nonzero report ID. Some WebHID backends
    // omit it and may return an unpadded payload. Respect DataView offsets.
    let b = new Uint8Array(view.buffer, view.byteOffset, view.byteLength);
    if (b[0] === id && b.length > minimum && !(id === 0xf9 && b.length === 2)) b = b.subarray(1);
    check(b.length >= minimum && b.length <= 63, "报告 " + id.toString(16) + " 长度或编号不符");
    return b;
  }
  class Link {
    constructor(device) {
      check(isDongle(device), "未找到转接器的扩展报告。请选择 Pico 的原生游戏手柄接口");
      this.device = device;
      this.ready = false;
      this.m2 = false;
    }
    async read(id, min) {
      check(this.device.opened, "设备已离线");
      return body(await this.device.receiveFeatureReport(id), id, min);
    }
    async send(id, payload) {
      check(this.ready && this.device.opened && payload.length <= 63, "连接已失效，请重新读取");
      const packet = new Uint8Array(63);
      packet.set(payload);
      await this.device.sendFeatureReport(id, packet);
    }
    async snapshot() {
      const s = {};
      for (const [k,id,n] of banks) s[k] = (await this.read(id,n)).slice(0,n);
      return validate(s);
    }
    async load() {
      this.ready = false;
      const version = new TextDecoder().decode(await this.read(0xf8,1)).split("\0")[0];
      check(/^[\x20-\x7e]{1,63}$/.test(version), "无法识别固件版本");
      const settings = await this.snapshot();
      let status = null;
      try { status = parseStatus(await this.read(0xf6,34)); }
      catch (err) {
        if (/gip-m2/i.test(version)) throw err;
        // Standard builds have no F6 GET. Keep native settings available.
      }
      this.m2 = !!status;
      const audio = signal(await this.read(0xf9,1));
      this.ready = true;
      return {version, settings, status, audio};
    }
    async diagnostics() {
      const status = this.m2 ? parseStatus(await this.read(0xf6,34)) : null;
      return {status, audio:signal(await this.read(0xf9,1))};
    }
    async apply(base, draft, flash) {
      const wanted = clone(validate(draft));
      check(this.ready && !changes(base, await this.snapshot()).length,
        "设备内容已经变化，请重新读取后再应用");
      const before = this.m2 ? parseStatus(await this.read(0xf6,34)) : null;
      if (before) check(before.phase === 0 && before.bt, "等待原生模式和蓝牙连接恢复");
      const keys = changes(base, wanted);
      let wrote = false;
      try {
        for (const [k,id,n] of banks) {
          if (!keys.includes(k)) continue;
          wrote = true;
          if (k === "config") await this.send(0xf6, [1, ...wanted.config]);
          else await this.send(id, wanted[k]);
          check(same((await this.read(id,n)).subarray(0,n), wanted[k]), "设备回读不一致");
        }
        if (flash) {
          check(!changes(wanted, await this.snapshot()).length, "闪存写入前校验不一致");
          wrote = true;
          await this.send(0xf6, [2]);
          if (before) {
            const after = parseStatus(await this.read(0xf6,34));
            check(after.saves === ((before.saves + 1) & 255) && after.saved === 1, "固件未确认闪存 CRC 校验成功");
            return after;
          }
        }
        return before;
      } catch (err) {
        if (wrote) this.ready = false; // possible partial write, require a fresh snapshot
        throw err;
      }
    }
    async switchXbox() {
      check(this.m2, "仅 M2 支持切换");
      const s = parseStatus(await this.read(0xf6,34));
      check(s.bt && s.phase === 0, "请在原生模式连接手柄后再切换");
      await this.send(0xf6, magic);
    }
    async reconnect() { await this.send(0xf6,[3]); }
    async learn() { await this.send(0xf6,[5,1]); }
  }
  function input(view) {
    if (!view || view.byteLength < 63) return null;
    const b = new Uint8Array(view.buffer, view.byteOffset, view.byteLength);
    const down = new Set();
    if ((b[7]&15) < 8) down.add(b[7]&15);
    for (let i=8; i<27; ++i) {
      const offset = i+52+(i>=23 ? 1 : 0);
      if (b[offset>>3] & (1 << (offset&7))) down.add(i);
    }
    const power = b[52]>>4, amount = b[52]&15;
    const battery = power === 2 ? 100 : power < 2 && amount <= 10 ? amount*10 : null;
    const touch = [];
    for (const i of [32,36]) {
      if (!(b[i]&128)) touch.push([(b[i+1]+((b[i+2]&15)<<8))/1920, ((b[i+2]>>4)+(b[i+3]<<4))/1080]);
    }
    return {down, axes:Array.from(b.subarray(0,4), v => (v-128)/(v < 128 ? 128 : 127)),
      triggers:[b[4]/255,b[5]/255], power, battery, touch, muted:!!(b[53]&4), dock:!!(b[53]&64)};
  }
  function xboxInput(pad) {
    const down = new Set();
    const map = [9,10,8,11,12,13,14,15,16,17,18,19,0,4,6,2,20];
    pad.buttons.forEach((b,i) => { if (b.pressed && i < map.length) down.add(map[i]); });
    return {down, axes:Array.from(pad.axes).slice(0,4), triggers:[pad.buttons[6].value,pad.buttons[7].value],
      power:null, battery:null, touch:[]};
  }
  function learnable(state) {
    const all = new Set(state.down);
    const [lx,ly,rx,ry] = state.axes;
    [-ly,ly,-lx,lx,-ry,ry,-rx,rx].forEach((v,i) => {
      if (v >= 80/128) all.add(28+i);
    });
    return all;
  }
  return {filters, gpio, blank, defaults, gain, setGain, clone, changes, hex, validate, checkSlot,
    importJson, exportJson, parseStatus, signal, isDongle, body, Link, input, xboxInput, learnable};
})();
if (typeof module !== "undefined" && module.exports) module.exports = Dongle;

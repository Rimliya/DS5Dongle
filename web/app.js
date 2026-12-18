// SPDX-License-Identifier: MIT
(() => {
  "use strict";
  const D = Dongle, host = window.dongleHost;
  const $ = id => document.getElementById(id);
  const all = selector => Array.from(document.querySelectorAll(selector));
  const on = (id, fn) => $(id).addEventListener("click", fn);
  const content = (id, text) => { if ($(id).textContent !== text) $(id).textContent = text; };
  const tag = (label, good = false) => {
    content("link-tag", label);
    $("link-tag").classList.toggle("good", good);
  };
  const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
  const round = x => Math.round(x * 100);
  const names = ["↑ 上","↗ 右上","→ 右","↘ 右下","↓ 下","↙ 左下","← 左","↖ 左上",
    "□ 方块","× 叉","○ 圆圈","△ 三角","L1","R1","L2","R2","Create","Options","L3","R3",
    "PS","触摸板按下","静音","左 Fn","右 Fn","左背键","右背键","禁用"];
  const stickNames = ["左摇杆 ↑","左摇杆 ↓","左摇杆 ←","左摇杆 →","右摇杆 ↑","右摇杆 ↓","右摇杆 ←","右摇杆 →"];
  const buttons = names.map((text,i) => [i,text]);
  const triggers = [...buttons.slice(0,27), ...stickNames.map((text,i) => [28+i,text])];
  const triggerName = v => v < 28 ? names[v] : stickNames[v-28];
  const groupNames = {config:"原生设置",mapping:"按键映射",shortcuts:"快捷键"};
  const rates = ["250 Hz","500 Hz","1000 Hz","实时 · 仅新报告"];
  const profiles = ["DualSense","DualSense Edge","自动识别"];
  const layouts = [10,12,13,14,17,25];
  const colors = ["#38CAFA","#8974FF","#FF5793","#FF6948","#FFD700","#00C024"];
  let link = null, busy = false, page = "home", mapTab = "buttons", slot = 0;
  let flashPending = false, usbPending = false, preview = "ds", theme = "dark";
  let base = D.defaults(), draft, seq = 0, signal = null, info = null, version = "";
  let stamp = "", state = null, learning = null, learnTimeout, playing = false;
  let desktop = null, padIndex = null, transition = "", orphaned = false, awaitingLoad = false;
  let frame, latest, painting = false, messageTimer;
  base.config.set([56,202,250], 31); // an explicitly offline preview
  draft = D.clone(base);
  const dirty = () => D.changes(base,draft).length !== 0;
  const live = () => Boolean(link?.ready);
  const xbox = () => host ? desktop?.mode === "xbox" : padIndex !== null;
  const connected = () => host ? !!desktop?.connected : !!((link && info?.bt !== false) || xbox());
  const canWrite = () => live() && connected() && !transition;
  const displayXbox = () => xbox() || (preview === "xb" && !link);
  function notify(text, kind = "", temporary = false) {
    clearTimeout(messageTimer);
    $("notice").className = "notice "+kind;
    $("notice").hidden = !text;
    content("notice",text);
    if (text && temporary) messageTimer = setTimeout(() => { $("notice").hidden = true; }, 5200);
  }
  function report(err) {
    if (err.name === "NotFoundError" || err.name === "AbortError") return;
    const msg = err.name === "NotAllowedError" ? "没有手柄访问权限，请用 Edge 或 Chrome 重新连接" : err.message;
    notify(msg+(link && !link.ready ? "。请重新读取设备，检查是否已部分应用。" : ""), "bad");
    $("notice").scrollIntoView({block:"nearest"});
  }
  function question(title, message, ok) {
    const dialog = $("confirm");
    content("confirm-title", title);
    content("confirm-message", message);
    content("confirm-ok", ok);
    dialog.returnValue = "cancel";
    return new Promise(resolve => {
      const finish = yes => {
        dialog.onsubmit = dialog.oncancel = null;
        dialog.close(yes?"ok":"cancel");
        resolve(yes);
      };
      dialog.onsubmit = e => { e.preventDefault(); finish(e.submitter?.value === "ok"); };
      dialog.oncancel = e => { e.preventDefault(); finish(false); };
      dialog.showModal();
    });
  }
  async function job(work) {
    if (busy) return;
    busy = true;
    $("pages").inert = true;
    controls();
    try { await work(); } catch (err) { report(err); }
    finally {
      busy = false;
      $("pages").inert = false;
      controls();
      if (awaitingLoad) {
        awaitingLoad = false;
        if (desktop?.mode === "native" && !link && !dirty()) connectDesktop();
      }
    }
  }
  function controls() {
    const changed = D.changes(base,draft);
    let error = "";
    try { D.validate(draft); } catch (err) { error = err.message; }
    const editable = !busy && canWrite() && !orphaned && !error;
    $("apply").disabled = !editable || !changed.length;
    $("save").disabled = !editable || (!changed.length && !flashPending);
    $("read").disabled = busy || !link;
    $("undo").disabled = busy || !changed.length;
    $("import").disabled = busy;
    $("export").disabled = busy || !!error;
    $("connect").disabled = busy;
    $("refresh").disabled = busy || (!live() && !(host && xbox()));
    $("remount").disabled = busy || !canWrite() || dirty() || orphaned;
    $("switch").disabled = busy || !info?.bt || dirty() || !canWrite();
    for (const key of ["learn-a","learn-b"]) if ($(key)) $(key).disabled = busy || !canWrite();
    const label = busy ? "正在处理…" : error || (changed.length ? "待应用 · "+changed.map(k => groupNames[k]).join("、") :
      orphaned ? "保留了上次的草稿，请先导出" : !link ? (xbox() ? "原生设置需在 DualSense 模式下修改" : "离线编辑仅保存在当前页面") :
      !live() ? "请重新读取设备" : !connected() ? "等待蓝牙连接" : transition ? "等待 USB 重连" :
      flashPending ? "已临时应用，尚未写入闪存" : "与设备内存一致");
    content("dirty",label + (usbPending ? " · 需重连 USB" : ""));
    $("dirty").classList.toggle("unsaved",!!(error || changed.length || flashPending || usbPending));
  }
  function applyTheme(name) {
    theme = name === "light" ? "light" : "dark";
    document.documentElement.dataset.theme = theme;
    $("theme").innerHTML = padIcon(theme === "light" ? "moon" : "sun");
    try { localStorage.setItem("ds5-theme",theme); } catch {}
  }
  try { applyTheme(localStorage.getItem("ds5-theme")); } catch { applyTheme("dark"); }
  on("theme", () => applyTheme(theme === "light" ? "dark" : "light"));
  function navigate(dest) {
    page = dest;
    stopLearning();
    all("[data-page]").forEach(btn => {
      const selected = btn.dataset.page === dest;
      $(btn.dataset.page).hidden = !selected;
      if (selected) {
        btn.setAttribute("aria-current","page");
        content("page-title", dest === "home" ? "手柄控制台" : btn.textContent);
      } else btn.removeAttribute("aria-current");
    });
    if (page === "diag") diagnostics();
    if (page === "map") mapping();
    if (page === "keys") shortcuts();
    if (page === "settings") settings();
    if (page === "home") { lights(); draw(state); }
    interest();
    window.scrollTo(0,0);
  }
  all("[data-page]").forEach(btn => btn.addEventListener("click",() => navigate(btn.dataset.page)));

  const group = (icon,title,inside) => `<article class="card panel"><h2>${padIcon(icon)}${title}</h2>${inside}</article>`;
  const select = (attr,options,v,cls="") => `<select ${attr} class="${cls}">${options.map((item,i) => {
    const [value,label] = Array.isArray(item) ? item : [i,item];
    return `<option value="${value}"${v===value?" selected":""}>${label}</option>`;
  }).join("")}</select>`;
  const field = (label,widget,hint="") => `<label class="field"><span>${label}${hint?"<small>"+hint+"</small>":""}</span>${widget}</label>`;
  const toggle = (attr,v) => `<input class="toggle" type="checkbox" ${attr}${v?" checked":""}>`;
  const range = (attr,v,min,max,step,label) => `<span class="slider"><input type="range" ${attr} min="${min}" max="${max}" step="${step}" value="${v}"><output>${label}</output></span>`;
  function rangeLabel(i,v) {
    if (i === 1) return Number(v).toFixed(2)+"×";
    if (i === 8) return v ? v+" 分钟" : "从不";
    if (i === 7 || i === 18) return v || "自动";
    return v;
  }
  function configField(i,label,opts,hint="") {
    const v = i===1 ? D.gain(draft.config) : draft.config[i], attr = `data-cfg="${i}"`;
    let ui;
    if (!opts) ui = toggle(attr,v);
    else if (opts.range) ui = range(attr,v,...opts.range,rangeLabel(i,v));
    else ui = select(attr,opts,v);
    return field(label,ui,hint);
  }
  function settings() {
    const f = configField, r = (min,max,step=1) => ({range:[min,max,step]});
    const audio = ["自动","手柄内置","有线耳机","关闭"];
    $("setting-groups").innerHTML = [
      group("pad","手柄与 USB",[
        f(12,"手柄类型",profiles,"自动模式会匹配实际连接的手柄"),
        f(10,"原生回报率",rates,"实时模式仅上报新数据"),
        f(13,"USB 序列号"), f(14,"键盘与媒体键接口",null,"使用媒体快捷键时需开启"),
        f(17,"PS 键唤醒电脑",null,"还需主机和 USB 端口允许唤醒")
      ].join("")),
      group("sound","音频与触觉",[
        f(1,"触觉增益",r(1,2,.01),"仅影响原生音频触觉"),
        f(18,"扳机力度衰减",r(0,10),"数值越大，力度越小"),
        f(7,"扬声器增益",r(0,7)),
        f(15,"麦克风来源",audio), f(16,"扬声器输出",audio),
        f(19,"拦截音量调整",["不拦截","游戏 / HID","系统 / UAC"]),
        f(11,"音频缓冲长度",r(16,128),"默认 48"), f(22,"音频打包",["双帧包","单帧包"])
      ].join("")),
      group("touch","触摸板鼠标",[
        f(25,"鼠标模式",["关闭","鼠标和手柄共享","鼠标独占"]),
        f(39,"临时切换键",buttons.filter(([v])=>v!==21),"按住选定键，再按下触摸板"),
        f(26,"光标速度",r(1,20)), f(27,"双指滚动速度",r(1,20)),
        f(30,"光标加速度",r(0,10)),f(28,"反转滚动方向"), f(29,"关闭轻触点击")
      ].join("")),
      group("chip","连接与硬件",[
        f(8,"闲置断开时间",r(0,60)),f(9,"关闭 Pico 板载灯"),
        f(23,"放入底座后断开蓝牙",null,"持续检测到充电底座 2 秒后执行"),
        f(24,"放入底座后让电脑睡眠",null,"只在原生模式下发送睡眠请求"),
        f(20,"连接状态引脚",D.gpio.map(n => [n,n===255?"禁用":"GPIO "+n]),"仅连接外部指示电路时设置"),
        f(21,"引脚输出方式",["连接时高电平","连接时脉冲 200 ms"]),
        "<details><summary>兼容字段</summary>"+f(5,"旧扬声器音量",r(0,127),"当前固件保留此值，未用于调音")+
          f(6,"旧耳机音量",r(0,127),"当前固件保留此值，未用于调音")+"</details>"
      ].join(""))
    ].join("");
  }
  $("pages").addEventListener("input",e => {
    const el = e.target;
    if (!el.hasAttribute("data-cfg")) return;
    const i = +el.dataset.cfg;
    const v = el.type === "checkbox" ? Number(el.checked) : +el.value;
    if (i === 1) D.setGain(draft.config,v);
    else draft.config[i] = v;
    if (el.type === "range") el.nextElementSibling.value = rangeLabel(i,v);
    if (i === 35) ledHint();
    controls();
  });

  function ledHint() {
    content("led-hint", displayXbox() ? "Xbox 握手成功后固定为绿色。这里保留原生灯色。" :
      draft.config[35] ? "已锁定原生灯色。切回原生模式时会恢复这个颜色。" :
      "原生模式允许游戏改色。Xbox 握手完成后使用绿色灯带。");
  }
  $("swatches").innerHTML = colors.map((color,i) =>
    `<button class="dot" style="--color:${color}" data-color="${color}" aria-label="${["冰蓝","紫色","粉色","珊瑚橙","金色","Xbox 绿"][i]}" title="${color}"></button>`).join("");
  function colorUi() {
    const chosen = "#"+D.hex(draft.config.subarray(31,34));
    $("color").value = chosen;
    $("hex").value = chosen;
    $("hex").setCustomValidity("");
    $("color-cover").style.setProperty("--chosen",chosen);
    document.documentElement.style.setProperty("--led",displayXbox() ? "#00C024" : chosen);
    all("[data-color]").forEach(el => el.setAttribute("aria-pressed",el.dataset.color === chosen));
  }
  function setColor(value) {
    if (!/^#?[0-9a-f]{6}$/i.test(value)) return;
    const n = parseInt(value.replace("#",""),16);
    draft.config.set([n>>16,n>>8&255,n&255],31);
    colorUi(); controls();
  }
  function lights() {
    $("led-settings").innerHTML = configField(35,"锁定灯带颜色") +
      configField(34,"游戏释放灯光后恢复") + configField(37,"用玩家指示灯显示电量");
    colorUi(); ledHint();
  }
  all("[data-color]").forEach(el => el.addEventListener("click",() => setColor(el.dataset.color)));
  on("default-led",() => setColor("#FFD700"));
  $("color").addEventListener("input",e => setColor(e.target.value));
  $("hex").addEventListener("change",e => {
    if (!/^#?[a-f0-9]{6}$/i.test(e.target.value)) { colorUi(); notify("请使用 6 位十六进制颜色","bad",true); }
    else setColor(e.target.value);
  });

  function mapping() {
    const m = draft.mapping;
    const bind = (i,name) => field(name, select(`data-bind="${i}"`,buttons,m[i],m[i] !== (i<27?i:27)?"changed":""));
    const area = $("map-groups");
    area.classList.toggle("stick",mapTab === "stick");
    all("[data-map]").forEach(el => el.setAttribute("aria-pressed",el.dataset.map === mapTab));
    if (mapTab === "buttons") {
      content("map-note","左边是实体键，右边是上报给电脑的按键。映射只影响原生模式，切换模式始终用实体 Create 和 Options。");
      area.innerHTML = [
        ["方向键",[0,1,2,3,4,5,6,7]],["面键与肩键",[8,9,10,11,12,13,14,15]],
        ["功能键与 Edge",[16,17,18,19,20,21,22,23,24,25,26]]
      ].map(([name,list])=>group("pad",name,list.map(i=>bind(i,names[i])).join(""))).join("");
    } else if (mapTab === "pad") {
      content("map-note","各分区可分别设置轻触与按下。按下时优先触发按下映射，未绑定则保留原有行为。");
      area.classList.add("stick");
      area.innerHTML = ["轻触分区","按下分区"].map((title,i) => group("touch",title,
        ["左上","左下","右上","右下"].map((name,j)=>bind(28+4*i+j,name)).join(""))).join("");
    } else {
      content("map-note","摇杆达到阈值后可额外触发按键。默认脉冲为 60 毫秒，打开持续按住后会跟随摇杆松开。");
      area.innerHTML = [0,4].map(start => group("pad",start?"右摇杆":"左摇杆",
        [0,1,2,3].map(j => {
          const n = start+j;
          return `<div class="stick-card">${bind(37+n,stickNames[n])}${field("触发阈值",range(
            'data-threshold="'+n+'"',m[45+n],10,100,1,m[45+n]+"%"))}${field("持续按住",toggle(
            'data-hold="'+n+'"',m[53]&(1<<n)))}</div>`;
        }).join(""))).join("");
    }
  }
  all("[data-map]").forEach(el => el.addEventListener("click",() => {mapTab=el.dataset.map;mapping();}));
  $("map-groups").addEventListener("input", e => {
    const el = e.target, m = draft.mapping;
    if (el.dataset.bind !== undefined) {
      const i = +el.dataset.bind;
      m[i] = +el.value;
      el.classList.toggle("changed",m[i] !== (i<27?i:27));
    } else if (el.dataset.threshold !== undefined) {
      m[45 + Number(el.dataset.threshold)] = +el.value;
      el.nextElementSibling.value = el.value + "%";
    } else if (el.dataset.hold !== undefined) {
      const bit = 1<<Number(el.dataset.hold);
      m[53] = el.checked ? m[53]|bit : m[53]&~bit;
    }
    controls();
  });
  on("map-reset", () => {
    const [start,end] = {buttons:[0,28],pad:[28,36],stick:[37,54]}[mapTab];
    draft.mapping.set(D.defaults().mapping.subarray(start,end),start);
    mapping(); controls();
  });

  const mods = ["左 Ctrl","左 Shift","左 Alt","左 Win","右 Ctrl","右 Shift","右 Alt","右 Win"];
  const keyLabels = ["无普通键","错误 1","错误 2","错误 3",..."ABCDEFGHIJKLMNOPQRSTUVWXYZ",..."1234567890",
    "Enter","Esc","退格","Tab","空格","减号","等号","左方括号","右方括号","反斜杠","非美式 #","分号","单引号",
    "反引号","逗号","句号","斜杠","Caps Lock",...Array.from({length:12},(_,i)=>"F"+(i+1)),
    "Print Screen","Scroll Lock","Pause","Insert","Home","Page Up","Delete","End","Page Down",
    "方向右","方向左","方向下","方向上","Num Lock","小键盘 /","小键盘 *","小键盘 -","小键盘 +","小键盘 Enter",
    ...Array.from("1234567890",n=>"小键盘 "+n),"小键盘 .","非美式反斜杠","菜单键","电源","小键盘 =",
    ...Array.from({length:12},(_,i)=>"F"+(i+13))];
  const media = [[226,"静音"],[233,"音量加"],[234,"音量减"],[205,"播放 / 暂停"],[181,"下一首"],[182,"上一首"],
    [183,"停止"],[111,"亮度加"],[112,"亮度减"]];
  const shortcut = index => draft.shortcuts.subarray(index*7,index*7+7);
  function slotLabel(s) {
    if (s[0] === 255) return "未设置";
    return triggerName(s[0]) + (s[1] < 253 ? " + "+triggerName(s[1]) : "") +
      (s[1] === 254 || s[6] === 1 ? " ×2" : s[6] ? " · 按住" : "");
  }
  function slotAction(s) {
    if (s[0] === 255) return "";
    if (s[2] === 1) return "断开蓝牙";
    if (s[2] === 2) {
      const value = s[3]+s[4]*256;
      return media.find(p=>p[0]===value)?.[1] || "媒体键 "+value;
    }
    return [...mods.filter((_,i)=>s[3]&(1<<i)),s[4]?keyLabels[s[4]]:""].filter(Boolean).join(" + ");
  }
  function slotList() {
    $("slots").innerHTML = Array.from({length:9},(_,i) =>
      `<button data-slot="${i}" aria-pressed="${slot===i}"><span>0${i+1}</span><span>${slotLabel(shortcut(i))}<small>${slotAction(shortcut(i))}</small></span></button>`
    ).join("");
  }
  function shortcuts() {
    slotList();
    const el = $("key-editor"), s = shortcut(slot);
    content("key-note","最多 9 组原生快捷键。双击间隔为 250 毫秒。摇杆推过约 63% 可触发。");
    const head = `<div class="spread"><h2>${padIcon("edit")}快捷键 0${slot+1}</h2>`;
    if (s[0] === 255) {
      el.innerHTML = head+`</div><div class="empty">${padIcon("plus")}<h3>这个位置还没有快捷键</h3>
        <button class="secondary" id="add-key">设置快捷键</button></div>`;
      on("add-key",() => { s.set([22,253,2,226,0,0,0]); shortcuts(); controls(); });
      return;
    }
    const chord = s[1] < 253;
    const type = chord ? ({0:2,1:3,2:5,4:6})[s[6]] : s[6]===2 ? 4 : s[1]===254 ? 1 : 0;
    const modes = ["单击","双击","组合键","组合键双击","单键按住","组合键按住","分段按住"].slice(0,s[2]===0?7:4);
    const output = s[3]+s[4]*256;
    let detail = "";
    if (s[2] === 0) {
      const keys = keyLabels.map((text,index) => [index,text]).filter(([i]) => !i || i>=4 || s[4]===i);
      detail = field("普通键",select('id="keycode"',keys,s[4]))+
        `<div class="modifiers">${mods.map((label,i) => `<label><input type="checkbox" data-mod="${i}"${s[3]&(1<<i)?" checked":""}>${label}</label>`).join("")}</div>`;
    } else if (s[2]===2) {
      detail = field("媒体键",select('id="media"',[...media,[-1,"自定义编号"]],media.some(([n])=>n===output)?output:-1))+
        field("媒体用法编号",`<input type="number" min="1" max="767" id="usage" value="${output}">`,"十进制 1 到 767");
    }
    el.innerHTML = head+'<button class="text" id="clear-key">清空此组</button></div>'+
      field("输出动作",select('id="action"',["键盘快捷键","断开蓝牙","媒体控制"],s[2]))+
      field("触发方式",select('id="gesture"',modes,type),type===6?"组合触发后，A 保持修饰键，B 控制普通键":"")+
      field("触发键 A",select('id="triggerA"',triggers,s[0]))+
      (chord?field("触发键 B",select('id="triggerB"',triggers,s[1])):"")+
      `<div class="key-actions"><button class="secondary" id="learn-a">手柄录入 A</button>
        ${chord?'<button class="secondary" id="learn-b">手柄录入 B</button>':""}<small id="learn-info"></small></div>`+
      detail+'<p class="alert" id="key-warning"></p>';
    $("learn-a").disabled = busy || !canWrite();
    if (chord) $("learn-b").disabled = busy || !canWrite();
    on("clear-key",() => { stopLearning(); s.set(D.blank); shortcuts(); controls(); });
    on("learn-a",() => capture(0));
    if (chord) on("learn-b",() => capture(1));
    keyWarning();
  }
  function keyWarning() {
    const s = shortcut(slot), warnings = [];
    try { D.checkSlot(s,slot); } catch (err) { warnings.push(err.message); }
    if (s[2]===0 && !draft.config[14] && !draft.config[17]) warnings.push("请在原生设置开启键盘接口或 PS 唤醒，再重连 USB。");
    if (s[2]===2 && !draft.config[14]) warnings.push("媒体控制需要在原生设置开启键盘与媒体键接口，再重连 USB。");
    if (s[0]+s[1]===33 && Math.min(s[0],s[1])===16) warnings.push("这组按键也会切换模式，建议避开。");
    content("key-warning",warnings.join(" "));
  }
  $("slots").addEventListener("click",e => {
    const b = e.target.closest("[data-slot]");
    if (b) {stopLearning(); slot=+b.dataset.slot; shortcuts();}
  });
  $("key-editor").addEventListener("change", e => {
    const el = e.target, v = +el.value, s = shortcut(slot);
    stopLearning();
    let rebuild = true;
    switch (el.id) {
      case "action":
        s[2] = v;
        s.set(v===0 ? [1,22,0] : v===2 ? [226,0,0] : [0,0,0],3);
        if (s[6]>1) s[6]=0;
        break;
      case "gesture":
        s[1] = v===0 || v===4 ? 253 : v===1 ? 254 : s[1]<253 ? s[1] : s[0]===13 ? 12 : 13;
        s[6] = [0,0,0,1,2,2,4][v];
        break;
      case "triggerA": s[0]=v; break;
      case "triggerB": s[1]=v; break;
      case "keycode": s[4]=v; rebuild=false; break;
      case "media":
        if (v===-1) { $("usage").select(); return; }
        s[3]=v&255; s[4]=v>>8; break;
      case "usage":
        if (!Number.isInteger(v) || v<1 || v>767) notify("媒体用法编号必须是 1 到 767 的整数","bad",true);
        else { s[3]=v&255; s[4]=v>>8; }
        break;
      default:
        if (el.dataset.mod !== undefined) {
          const mask = 1<<(+el.dataset.mod);
          s[3]=el.checked?s[3]|mask:s[3]&~mask;
          rebuild=false;
        }
    }
    if (rebuild) shortcuts();
    else {slotList(); keyWarning();}
    controls();
  });

  function stopLearning() {
    clearTimeout(learnTimeout);
    if (learning) {
      learning = null;
      if ($("learn-info")) content("learn-info","");
      interest();
    }
  }
  function capture(which) {
    job(async () => {
      stopLearning();
      if (!canWrite()) return;
      const current = link;
      await current.learn();
      if (link !== current || page !== "keys") return;
      learning = {slot,which,blocked:state ? D.learnable(state) : new Set()};
      content("learn-info","5 秒内拨动摇杆或按键");
      interest();
      learnTimeout = setTimeout(() => {
        stopLearning();
        if ($("learn-info")) content("learn-info","未录入，请重试");
      },5000);
    });
  }
  function draw(sample) {
    const down = sample?.down || new Set();
    const diagonals = [[7,1],[1,3],[3,5],[5,7]];
    const [lx,ly,rx,ry] = sample?.axes || [0,0,0,0];
    all("#pad-art [data-key]").forEach(el => {
      const id = +el.dataset.key;
      el.classList.toggle("on",down.has(id) || (id<8 && diagonals[id/2].some(n => down.has(n))));
    });
    for (const [id,x,y] of [[18,lx,ly],[19,rx,ry]]) {
      $("stick-"+id).setAttribute("transform",`translate(${Math.round(14*x)} ${Math.round(14*y)})`);
    }
    for (let j=0;j<2;++j) {
      const touch = sample?.touch[j], dot = $("touch-"+j);
      dot.setAttribute("visibility",touch?"visible":"hidden");
      if (touch) {
        dot.setAttribute("cx",252+216*touch[0]);
        dot.setAttribute("cy",56+104*touch[1]);
      }
      const id = j?"rt":"lt";
      const level = sample?round(sample.triggers[j]):0;
      content(id,sample?level+"%":"—");
      $(id+"-line").style.width = level+"%";
    }
    const xy = (x,y) => sample ? round(x)+", "+round(y) : "— , —";
    content("left-xy",xy(lx,ly));
    content("right-xy",xy(rx,ry));
    const pressed = Array.from(down).map(i=>names[i]).join(" · ");
    content("input-state",sample ? (pressed || "等待输入") : connected()?"等待首个报告":"连接设备后显示");
    power();
  }
  let batterySnapshot = null;
  function power() {
    const value = host ? desktop?.battery : state?.battery;
    const charging = host ? desktop?.power === 1 : state?.power===1;
    const label = !connected() || value==null ? "—" : (charging?"充电 ":"")+value+"%";
    content("battery",label);
    $("battery").classList.toggle("warn",connected() && value!=null && value<=20 && !charging);
    content("rssi",live() && connected() && signal?.rssi ? signal.rssi+" dBm" : "—");
    const show = !!(host && xbox());
    $("power-card").hidden = !show;
    $("light-card").hidden = show;
    if (show) {
      if (batterySnapshot === desktop) return;
      batterySnapshot = desktop;
      const status = {0:"电池供电",1:"正在充电",2:"已充满",10:"电压异常",11:"温度异常",15:"充电异常"};
      const valueText = value==null || !connected() ? "—" : value+"%";
      content("power-percent",valueText);
      content("charge-state",connected() ? status[desktop.power] || "暂无电量数据" : "等待手柄连接");
      content("bt-state",connected()?"已连接":"已断开");
      $("bt-state").classList.toggle("good",connected());
      content("handshake",desktop.active?"START 已确认":"等待启动");
      content("usb-errors",traceFromDesktop()?.trace?.errors?.toString() || "—");
      const low=connected() && value!=null && value<=20 && !charging;
      $("power-percent").parentElement.classList.toggle("low",low || desktop.power>=10);
      const bars=$("battery-bars");
      if (!bars.children.length) bars.innerHTML="<i></i>".repeat(10);
      Array.from(bars.children).forEach((el,i)=>el.classList.toggle("on",value!=null && value>i*10));
      content("power-hint",!connected()?"打开手柄并等待蓝牙重连，USB 仍处在 Xbox 模式。":
        desktop.power>=10?"手柄上报了充电异常，请检查供电和手柄状态。":
          desktop.invalidPower?"手柄当前的电池报告无效，等下一次上报后会自动更新。":
          value==null?"当前固件未提供电量。Xbox 模式下查看电量需要可选的 R3 固件。":
        low?"电量较低，建议给手柄充电。":"手柄每 10% 上报一档。可从托盘查看连接和电量。");
    }
  }
  function receive(sample) {
    if (!sample) return;
    state = sample;
    if (learning && page === "keys") {
      const pressed = D.learnable(sample);
      for (const id of learning.blocked) if (!pressed.has(id)) learning.blocked.delete(id);
      const choice = Array.from(pressed).find(i => !learning.blocked.has(i));
      if (choice !== undefined) {
        shortcut(learning.slot)[learning.which] = choice;
        stopLearning(); shortcuts(); controls();
        notify("已录入 "+triggerName(choice)+"。若启用了映射，USB 看到的键可能已经转换。","good",true);
      }
    }
    if (page==="home") draw(sample);
    else power();
  }
  function hidInput(ev) {
    if (ev.reportId !== 1 || ev.target !== link?.device || !connected() || document.hidden) return;
    if (learning) { receive(D.input(ev.data)); return; }
    latest = ev.data;
    if (painting) return;
    painting = true;
    requestAnimationFrame(() => {
      painting = false;
      if (latest) receive(D.input(latest));
    });
  }
  const gamepads = () => Array.from(navigator.getGamepads?.() || []).filter(p=>p?.connected);
  const isXbox = p => p && p.mapping === "standard" && p.buttons.length >= 16 && p.axes.length>=4 &&
      /Xbox|XInput|1209.*000e/i.test(p.id);
  function interest() {
    cancelAnimationFrame(frame);
    if (host) {
      host.watch(!document.hidden && (page==="home" || !!learning),!!learning);
      return;
    }
    if (!xbox() || page !== "home" || document.hidden) return;
    function tick() {
      const p = navigator.getGamepads()[padIndex];
      if (!isXbox(p) || !p.connected) { detect(); return; }
      receive(D.xboxInput(p));
      frame = requestAnimationFrame(tick);
    }
    frame = requestAnimationFrame(tick);
  }
  function detect() {
    if (host || link) return;
    const pads = gamepads();
    const current = pads.length===1 && isXbox(pads[0]) ? pads[0].index : null;
    if (padIndex !== current) {
      padIndex = current;
      state = null;
      preview = xbox() ? "xb" : "ds";
      if (xbox()) {transition="";notify("检测到一个 Xbox 兼容手柄。浏览器无法核对它是否为 Pico。");}
      render();
    }
    interest();
  }
  document.addEventListener("visibilitychange",() => { interest(); if(!document.hidden && !host) detect(); });
  window.addEventListener("gamepadconnected", detect);
  window.addEventListener("gamepaddisconnected", detect);
  $("combo").addEventListener("mouseenter",() => $("stage").closest(".hero").classList.add("combo"));
  $("combo").addEventListener("mouseleave",() => $("stage").closest(".hero").classList.remove("combo"));
  $("combo").addEventListener("focus",() => $("stage").closest(".hero").classList.add("combo"));
  $("combo").addEventListener("blur",() => $("stage").closest(".hero").classList.remove("combo"));
  function modes() {
    const x = displayXbox();
    document.documentElement.classList.toggle("xbox",x);
    $("ds").setAttribute("aria-pressed",!x);
    $("xb").setAttribute("aria-pressed",x);
    content("hero-name",x?"Xbox One":link?.device.productId===0x0df2?"DualSense Edge":"DualSense");
    content("hero-source",x ? "WINDOWS  /  GIP" : "PICO 2 W  /  RP2350");
    if (xbox()) tag(host ? (connected()?"手柄已连接":"手柄已断开") : "浏览器检测",connected());
    else if (link) tag(!connected() ? "手柄已断开" : live() ? "原生已连接" : "等待读取",live() && connected());
    else if (host) tag(desktop?.issue || (desktop?.mode==="native"?"原生待连接":"设备离线"));
    else tag("离线预览");
    content("mode-tag",xbox() ? (host?"GIP · "+(desktop.active?"已启动":"待握手"):"来源未确认") :
      live() ? (info ? "M2 · 原生" : "标准版") : "仅预览");
    $("switch").hidden = !link?.m2;
    $("pulses").hidden = !xbox() || !connected();
    let hint = "触摸板左右两个小键，同时按住 2 秒。切换时 USB 会重连。";
    if (xbox()) {
      const act = host ? null : navigator.getGamepads()[padIndex]?.vibrationActuator;
      const capable = host ? !!desktop.canRumble : !!act?.playEffect;
      $("pulse").disabled = playing || !capable;
      $("impulse").disabled = playing || !(host?capable:act?.effects?.includes("trigger-rumble"));
      hint = "按组合键切回原生模式后可继续配置。";
      if (!host && $("impulse").disabled && !playing) hint += "浏览器未提供独立扳机输出，可用 Windows 控制台测试。";
    } else if (link && !link.m2) hint = "标准固件支持原生设置。双模式切换需要 M2 固件。";
    else if (x) hint = "预览 Xbox 灯带。实际切换会暂时断开原生音频、触控与配置接口。";
    content("mode-hint",hint);
    $("connect").innerHTML = padIcon(host?"reload":"plug")+(host?"检查设备":link?"断开页面":"连接设备");
    colorUi(); ledHint(); power();
  }
  on("ds",() => {
    if (xbox()) return notify("请按住 Create 和 Options 约 2 秒，松开后等待原生模式重连。");
    preview = "ds"; modes();
  });
  on("xb",() => {
    if (link) {
      if (link.m2 && !$("switch").disabled) askSwitch();
      else notify(dirty()?"请先应用或撤销草稿。":"当前固件或状态不支持切换。");
    } else { preview="xb"; modes(); }
  });
  async function rumble(triggersOnly) {
    if (playing || !xbox() || !connected()) return;
    playing = true;
    modes();
    try {
      if (host) await host.request("pulse",{triggers:triggersOnly});
      else {
        const pads = gamepads();
        if (pads.length!==1 || pads[0].index!==padIndex || !isXbox(pads[0])) throw new Error("请只连接要测试的一个 Xbox 手柄");
        const a = pads[0].vibrationActuator;
        const effect = triggersOnly?"trigger-rumble":"dual-rumble";
        if (!a?.playEffect || (triggersOnly && !a.effects?.includes(effect))) throw new Error("浏览器没有对应的震动接口");
        if (!await question("测试唯一的 Xbox 手柄","浏览器无法验证这一定是 Pico。确认目标后，左右各振 0.45 秒。","开始测试")) return;
        try {
          for (const left of [true,false]) {
            if (document.hidden || !pads[0].connected || gamepads().length!==1) throw new Error("焦点或手柄连接改变，已停测");
            const result = await a.playEffect(effect,{startDelay:0,duration:450,
              strongMagnitude:!triggersOnly && left ? .45 : 0,weakMagnitude:!triggersOnly && !left ? .45 : 0,
              leftTrigger:triggersOnly && left ? .5 : 0,rightTrigger:triggersOnly && !left ? .5 : 0});
            if (result !== "complete") throw new Error("测试被其他输出打断");
            if (left) await sleep(350);
          }
        } finally { await a.reset?.(); }
      }
      notify("已完成左右输出请求，实际手感请以手柄为准。","good",true);
    } catch (err) { report(err); }
    finally {playing=false;modes();}
  }
  on("pulse",()=>rumble(false));
  on("impulse",()=>rumble(true));

  function traceFromDesktop() {
    if (!xbox() || !host || !/^G2[A-F0-9]{40}$/.test(desktop.g2)) return null;
    const b = new Uint8Array(56);
    b.set([71,73,80,50,1]); b[10]=1;
    const bytes = s => s.substring(2).match(/../g).map(x => parseInt(x,16));
    b.set(bytes(desktop.g2),12);
    if (/^R1[A-F0-9]{40}$/.test(desktop.r1)) { b.set([82,49],34); b.set(bytes(desktop.r1),36); }
    return D.parseStatus(b);
  }
  function diagnostics() {
    const dash="—";
    const current = traceFromDesktop() || info;
    const t = current?.trace, m = current?.motor;
    const bool = v => v==null?dash:v?"已开启":"未开启";
    const reason = ["上电","按键组合","控制台","枚举超时回退","USB 错误"];
    const phases = ["等待设备","元数据","等待确认","空闲","工作中","关机","重置延迟","已停止"];
    const powerNames = {0:"电池供电",1:"充电中",2:"已充满",10:"电压异常",11:"温度异常",15:"充电异常"};
    const details = (title,icon,rows,raw) => {
      const box = document.createElement("article");
      box.className = "card panel";
      box.innerHTML = "<h2>"+padIcon(icon)+title+"</h2><dl class='info'></dl>";
      for (const [label,value] of rows) {
        const term=document.createElement("dt"), val=document.createElement("dd");
        term.textContent=label; val.textContent=value??dash;
        box.lastElementChild.append(term,val);
      }
      if (raw) { const p=document.createElement("div"); p.className="raw"; p.textContent=raw; box.append(p); }
      return box;
    };
    const last = xbox() ? "当前 " : "上次 ";
    const livePower = host ? desktop?.power : state?.power;
    $("diag-body").replaceChildren(
      details("设备与连接","chip",[
        ["设备",host?desktop?.description:link?.device.productName || (xbox()?"Xbox 兼容手柄":"未连接")],
        ["固件版本",version || dash],["状态", $("link-tag").textContent],
        ["连接模式",xbox()?"Xbox One":link?"DualSense":"离线"],
        ["电池",$("battery").textContent],["供电状态",connected()?powerNames[livePower]:dash],
        ["蓝牙信号",$("rssi").textContent],["回报率设置",live()?rates[base.config[10]]:dash],
        ["麦克风流",bool(signal?.mic)],["扬声器流",bool(signal?.speaker)]
      ]),
      details("切换与保存","switch",[
        ["双模式",info?"M2":xbox()?"切回原生后读取":dash],["切换次数",info?.switches],
        ["最近原因",reason[info?.reason]],["蓝牙断开次数",info?.drops],
        ["进入 Xbox 前",t && info ? info.before+" 次" : dash],
        ["闪存保存次数",info?.saves],["本次开机最近保存",["尚未保存","CRC 通过","校验失败"][info?.saved]],
        ["配置协议",live()?"v5 · 41 / 55 / 63 字节":dash]
      ]),
      details(last+"GIP 握手","wave",[
        ["会话状态",phases[t?.state]],["Hello / 请求",t?t.hello+" / "+t.requests:dash],
        ["ACK / 超时",t?t.acks+" / "+t.timeouts:dash],["元数据游标",t?t.cursor+" / 194":dash],
        ["完成 / START",t?t.complete+" / "+t.starts:dash],["蓝牙 / GIP 报告",t?t.btReports+" / "+t.reports:dash],
        ["USB 错误",t?.errors],["上一个 OUT 头",t?.last]
      ],t?.raw),
      details(last+"震动输出","pad",[
        ["GIP 指令",m?.commands],["蓝牙入队",m?.queued],["输出错误",m?.errors],
        ["手柄固件",m?.firmware?"0x"+m.firmware.toString(16).padStart(4,"0"):dash],
        ["主震动模式",m?(m.improved?"增强":"兼容"):dash],
        ["末次非零 LT / RT / 左 / 右",m?.levels.join(" / ")],["当前入队强度",m?.sent.join(" / ")],
        ["时长 / 延迟",m?m.duration+" / "+m.delay+" ms":dash],["重复",m?.repeat]
      ],m?.raw)
    );
    content("diag-time",stamp ? "读取于 "+stamp+" · 计数会回绕，入队数据不能证明实际振动。" : "连接设备后读取，Xbox 记录也可在切回原生后查看。");
    if (host) {
      const li = document.querySelector(".guide li");
      li.textContent="控制台会自动识别一只转接器。单击托盘图标查看电量，双击打开主窗口。托盘菜单可退出应用，退出后游戏和手柄照常工作。";
      li.nextElementSibling.nextElementSibling.nextElementSibling.textContent =
        "Xbox 模式可查看连接、握手和震动。实时电量需要 R3 固件。再次按住组合键回到原生模式，即可读写原生设置。";
      li.parentNode.lastElementChild.textContent="若设备无法识别，请先确认手柄配对且没有其他软件独占设备。信号和音频状态需手动刷新。";
    }
  }
  function render() {
    modes(); lights(); controls();
    if (page==="diag") diagnostics();
    if (page==="settings") settings();
    if (page==="map") mapping();
    if (page==="keys") shortcuts();
    if (page==="home") draw(state);
  }
  function forget(message) {
    const old = link;
    ++seq;
    if (old) {
      old.ready = false;
      old.device.removeEventListener("inputreport", hidInput);
      if (old.device.opened) old.device.close().catch(()=>{});
    }
    link = null;
    stopLearning();
    orphaned = dirty() || flashPending;
    flashPending = usbPending = false;
    state = latest = info = signal = null;
    version = stamp = transition = "";
    if (message) notify(message);
    render(); interest();
  }
  async function load(current,initial) {
    const generation = seq, result = await current.load();
    if (link !== current || generation !== seq) return;
    base = result.settings;
    draft = D.clone(base);
    version = result.version; info = result.status; signal = result.audio;
    stamp = new Date().toLocaleTimeString("zh-CN");
    if (initial) usbPending = false;
    // RAM may have been updated outside the page. Keep explicit flash save
    // available after manual read without implying a successful CRC.
    if (initial) flashPending = false;
    orphaned = false;
    padIndex = null;
    preview = "ds";
    render(); interest();
    notify("已读取 "+version+"，原生设置、映射与快捷键校验通过。","good",true);
  }
  async function attach(device) {
    const current = new D.Link(device);
    const token = ++seq;
    link = current;
    try {
      if (!device.opened) await device.open();
      if (seq !== token) { await device.close(); return; }
      await load(current,true);
      if (current === link) device.addEventListener("inputreport",hidInput);
    } catch (err) {
      if (link === current) { forget(""); throw err; }
    }
  }
  function connectDesktop() {
    if (!host || desktop?.mode !== "native" || !desktop.connected || link || dirty() || orphaned) return;
    if (busy) {awaitingLoad=true;return;}
    job(()=>attach(host.device(desktop)));
  }
  function desktopUpdate(d) {
    const changed = desktop?.generation !== d.generation;
    const linkChanged = desktop?.connected !== d.connected;
    desktop = d;
    if (changed) {
      if (link) forget(transition ? "USB 已重新枚举。" : "连接已更改。");
      state = latest = null;
      if (!link) transition = "";
      preview = d.mode==="xbox"?"xb":"ds";
    }
    if (!d.connected) { stopLearning(); state=latest=null; draw(null); }
    if (d.mode==="native") {
      if (info) info.bt=d.connected;
      if (changed || linkChanged) connectDesktop();
    }
    if (d.mode==="xbox") stamp=new Date().toLocaleTimeString("zh-CN");
    if (changed) {render(); interest();}
    else {
      if (linkChanged || d.mode==="xbox" || d.mode==="offline") { modes(); controls(); }
      else power();
      if (page==="diag") diagnostics();
    }
  }
  async function discardLocal() {
    return !(dirty() || orphaned) || await question("覆盖当前草稿","未应用的编辑将丢失，可以先取消并导出配置。","继续");
  }
  on("connect",() => job(async () => {
    if (host) {
      if (desktop?.mode==="native" && !link && await discardLocal()) {
        await attach(host.device(desktop));
      } else await host.request("scan");
      return;
    }
    if (link) {
      forget("已关闭本页的 HID 连接，手柄仍可正常使用。"); detect(); return;
    }
    if (!navigator.hid || !isSecureContext) throw new Error("此浏览器未提供 WebHID，请用新版 Edge、Chrome 或本机控制台");
    if (!await discardLocal()) return;
    const choices = await navigator.hid.requestDevice({filters:D.filters});
    if (!choices.length) return;
    const valid = choices.filter(D.isDongle);
    if (valid.length!==1) throw new Error("请选择一只处于原生模式的 DS5Dongle。直连的索尼手柄不支持这些配置");
    await attach(valid[0]);
  }));
  if (!host) navigator.hid?.addEventListener("disconnect", e => {
    if (e.device !== link?.device) return;
    const requested = transition;
    forget(requested==="xbox"?"已断开原生 USB。请观察绿色灯带，按任意手柄键以让浏览器检测 Xbox。":
      requested==="remount"?"USB 正在重连，请稍后重新连接页面。":"原生设备已断开。");
    detect();
  });
  on("read",() => job(async () => {
    if (!link || !await discardLocal() || !link) return;
    stopLearning();
    await load(link,false);
  }));
  on("refresh",() => job(async () => {
    if (live()) {
      const current = link, result = await current.diagnostics();
      if (link!==current) return;
      info=result.status;signal=result.audio;
    } else if (host) await host.request("scan");
    stamp = new Date().toLocaleTimeString("zh-CN"); render();
  }));
  on("undo",() => { stopLearning(); draft=D.clone(base); orphaned=false; render(); notify(""); });
  function write(flash) {
    job(async () => {
      const current = link;
      if (!canWrite() || orphaned) return;
      stopLearning(); D.validate(draft);
      const descriptor = layouts.some(i=>base.config[i]!==draft.config[i]);
      const changes = D.changes(base,draft);
      if (flash || changes.includes("shortcuts") || draft.config[20]!==base.config[20] ||
          draft.config[24]!==base.config[24]) {
        const summary = changes.map(v=>groupNames[v]).join("、") || "当前设备内存";
        const risks = [];
        if (draft.config[20]!==255) risks.push("将使用 GPIO "+draft.config[20]+"，请核实接线。");
        if (draft.config[24]) risks.push("放入底座可能使电脑睡眠。");
        if (changes.includes("shortcuts")) risks.push("快捷键可向 Windows 发送按键，请检查导入内容。");
        if (descriptor || usbPending) risks.push("之后请到诊断页重连 USB。");
        if (!await question(flash?"确认写入闪存":"确认临时应用",
          (flash?"将保存":"将临时应用")+summary+"。"+(flash?"断电后仍保留，请勿拔掉 Pico。":"断电后恢复。")+
          (risks.length?"\n"+risks.join("\n"):""),flash?"确认写入":"应用")) return;
      }
      if (!current || current!==link || !canWrite()) return;
      const result = await current.apply(base,draft,flash);
      if (current!==link) return;
      info=result; base=D.clone(draft); flashPending=!flash;
      usbPending = usbPending || descriptor;
      stamp = new Date().toLocaleTimeString("zh-CN");
      render();
      notify((flash ? result?"已写入闪存，固件 CRC 校验通过。":"已请求保存，此标准固件没有返回闪存校验结果。" :
        "临时配置已回读核对，断电后恢复。")+(usbPending?"请到诊断页重连 USB。":""),flash && !result?"":"good");
    });
  }
  on("apply",()=>write(false)); on("save",()=>write(true));
  function changeMode(target) {
    job(async () => {
      if (!canWrite() || dirty()) return;
      const current = link, x = target==="xbox";
      if (!await question(x?"切换到 Xbox One":"重连 USB",x?
        "电脑会暂时移除原生手柄和音频接口。要切回来，同时按住 Create 和 Options 约 2 秒。":
        "手柄和音频接口会短暂断开，设备设置保留在内存中。",x?"切换模式":"重连")) return;
      if (link!==current || !canWrite()) return;
      transition = target;
      try { await (x ? current.switchXbox() : current.reconnect()); }
      catch (err) {
        if (current===link && current.device.opened) {
          transition = "";
          throw err;
        }
        return;
      }
      if (current!==link) return;
      notify("已发送请求，等待 USB 重连。");
      setTimeout(() => {
        if (link===current && transition===target) {
          transition=""; controls();
          notify("尚未检测到 USB 重连，请检查手柄连接后重试。","bad");
        }
      },5000);
    });
  }
  const askSwitch = () => changeMode("xbox");
  on("switch",askSwitch); on("remount",()=>changeMode("remount"));
  on("import",()=> $("file").click());
  $("file").addEventListener("change",e => {
    const f = e.target.files[0]; e.target.value="";
    if (!f) return;
    job(async () => {
      if (f.size>16384) throw new Error("仅支持本控制台导出的 v5 小型配置文件");
      const candidate = D.importJson(await f.text());
      if (!await discardLocal()) return;
      stopLearning();
      draft=candidate; orphaned=false; render();
      notify("已导入草稿，尚未发送到设备。请先检查快捷键、GPIO 和底座动作。");
    });
  });
  on("export",()=>job(async () => {
    const text = D.exportJson(draft);
    if (host) {await host.request("export",{text});return;}
    const a = document.createElement("a");
    a.download="DS5Dongle-v5.json";
    a.href=URL.createObjectURL(new Blob([text],{type:"application/json"}));
    a.click(); setTimeout(()=>URL.revokeObjectURL(a.href),2000);
  }));
  if (host) {
    $("widget").hidden = false;
    on("widget",()=>host.request("widget").catch(report));
    host.start(desktopUpdate,receive);
  }
  render();
  if (!host) detect();
})();

# SPDX-License-Identifier: MIT
"""Generate offline test pages from the actual single-file distribution.
Open run.html with a headless browser and check the data-result attribute.
No calls are ever forwarded to a real device.
"""
import pathlib
import sys

out = pathlib.Path("build/desktop/browser")
out.mkdir(exist_ok=True, parents=True)
bundle = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "build/desktop/dist/DS5Dongle-Console.html")
source = bundle.read_text(encoding="utf-8")
assert '<script src=' not in source and '<link rel=' not in source and "desktop/bridge.js" not in source
mock = r"""
class MockPad extends EventTarget {
  constructor() {
    super();
    this.vendorId=1356;
    this.productId=3302;
    this.productName="Mock DS5Dongle";
    this.collections=[{usage:5,usagePage:1,featureReports:[246,247,248,249,250,251].map(reportId=>({reportId}))}];
    this.opened=false;
    this.writes=[];
    this.data=Dongle.defaults();
    this.status=new Uint8Array(63);
    this.status.set([71,73,80,50,1,1,0,1,2,0,1,0]);
    this.status.set([4,0,1,1,2,194,1,1,0,54,33,194,9,0,45,9,25,146,7,0],12);
    this.status.set([255,0,82,49,25,0,12,0,0,1,48,6,15,0,50,0,0,255,0,235,0,0,0,0],32);
  }
  async open() {this.opened=true;}
  async close() {this.opened=false;}
  async receiveFeatureReport(i) {
    if(!this.opened) throw new Error("unexpected closed read");
    const bytes=Uint8Array.of(i,...({246:this.status,247:this.data.config,248:new TextEncoder().encode("3c43774-gip-m2-r2"),
      249:[201,131],250:this.data.mapping,251:this.data.shortcuts})[i]);
    return new DataView(bytes.buffer);
  }
  async sendFeatureReport(i,b) {
    if(!this.opened || b.length!==63) throw new Error("unexpected write");
    this.writes.push([i,b[0]]);
    if(i===246 && b[0]===1) this.data.config.set(b.subarray(1,42));
    if(i===246 && b[0]===2) {this.status[32]++;this.status[33]=1;}
    if(i===250) this.data.mapping.set(b.subarray(0,55));
    if(i===251) this.data.shortcuts.set(b);
  }
  press() {
    const e=new Event("inputreport");
    e.reportId=1;
    let b=new Uint8Array(63);
    b.set([128,0,128,128,255,0,0,40,0,0]);
    b[52]=9;
    e.data=new DataView(b.buffer);
    this.dispatchEvent(e);
  }
  unplug(){
    const ev=new Event("disconnect");
    ev.device=this;
    navigator.hid.dispatchEvent(ev);
  }
}
const mock=new MockPad(),hid=new EventTarget();
hid.requestDevice=async()=>[mock];
Object.defineProperty(navigator,"hid",{value:hid});
Object.defineProperty(navigator,"getGamepads",{value:()=>[]});
"""
checks = r"""
(async()=>{
  const el=i=>document.getElementById(i);
  const q=selector=>document.querySelector(selector);
  const wait=ms=>new Promise(go=>setTimeout(go,ms));
  let done=[];
  function check(cond,name) {if(!cond) throw new Error(name+" / "+el("notice").textContent);done.push(name);}
  async function click(id) {el(id).click();await wait(5);}
  async function change(selector, v, event="input") {
    const node=q(selector);
    node.value=v;
    node.dispatchEvent(new Event(event,{bubbles:true}));
    await wait(5);
  }
  async function tab(name) {q("[data-page="+name+"]").click();await wait(5);}
  async function accept(id) {await click(id);check(el("confirm").open,"manual confirm "+id);await click("confirm-ok");await wait(40);}
  try {
    check(el("apply").disabled && el("save").disabled && !mock.writes.length,"offline no writes");
    await click("xb");
    check(el("xb").ariaPressed==="true" && !mock.writes.length,"offline preview");
    await click("ds");await click("connect");
    check(mock.opened && !mock.writes.length && el("ds").ariaPressed==="true","open GET only");
    check(el("hex").value==="#FFD700" && el("rssi").textContent.includes("-55"),"settings and status");
    await change("#color","#ffaa33");
    check(!el("apply").disabled && !mock.writes.length,"LED draft only");
    await click("apply");
    check(mock.data.config[32]===170 && mock.writes.length===1 && !el("save").disabled,"RAM and readback");
    await tab("settings");
    await change("[data-cfg='10']",2);
    await change("[data-cfg='1']","1.36");
    q("[data-cfg='14']").click();
    const fields=Array.from(document.querySelectorAll("[data-cfg]"),e=>+e.dataset.cfg).sort((a,b)=>a-b);
    check(fields.join(",")==="1,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,34,35,37,39","all config fields");
    await tab("map");
    check(document.querySelectorAll("[data-bind]").length===27,"physical map");
    await change("[data-bind='8']",9);
    q("[data-map=pad]").click();await change("[data-bind='30']",22);
    q("[data-map=stick]").click();await change("[data-threshold='6']",56);
    q("[data-hold='6']").click();
    await tab("keys");await click("add-key");
    await change("#action",0,"change");
    await change("#gesture",2,"change");
    await change("#keycode",115,"change");
    await click("learn-a");mock.press();await wait(10);
    check(el("triggerA").value==="9" && el("learn-a")!=null,"input capture");
    await accept("save");
    check(mock.data.config[10]===2 && mock.data.config[14]===1 &&
      Math.abs(Dongle.gain(mock.data.config)-1.36)<.001 && mock.data.mapping[8]===9 &&
      mock.data.mapping[30]===22 && mock.data.mapping[51]===56 && mock.data.mapping[53]===64 &&
      mock.data.shortcuts[0]===9 && mock.data.shortcuts[4]===115,"three bank write");
    check(mock.status[32]===0 && el("notice").textContent.includes("CRC"),"save ack rollover");
    await tab("diag");
    check(el("diag-body").textContent.includes("CRC 通过") && el("diag-body").textContent.includes("8502"),"diagnostic decode");
    await click("refresh");
    await tab("home");
    const theme=document.documentElement.dataset.theme;
    await click("theme");check(document.documentElement.dataset.theme===(theme==="light"?"dark":"light"),"toggle theme");
    await click("theme");check(document.documentElement.dataset.theme===theme,"restore theme");
    await accept("switch");check(mock.writes.at(-1).join(",")==="246,71","switch bytes");
    mock.unplug();await wait(25);
    check(!mock.opened && el("save").disabled && el("apply").disabled,"disconnect disables writes");
    await click("connect");check(mock.opened && el("hex").value==="#FFAA33","reconnect snapshot");
    await change("#color","#444444");
    mock.data.config[15]=2;
    const before=mock.writes.length;
    await click("apply");
    check(mock.writes.length===before && el("notice").textContent.includes("变化"),"stale write blocked");
    await click("undo");await click("read");
    check(!el("read").disabled && el("apply").disabled,"undo and reread");
    await click("connect");
    check(!mock.opened && el("read").disabled,"close device");
    document.body.dataset.result="PASS "+done.length+" checks";
  } catch(e) {
    document.body.dataset.result="FAIL "+done.length+" "+e.message+" "+e.stack;
  }
})();
"""
pos = source.index('<script>// SPDX-License-Identifier: MIT\n(() => {', source.index("const Dongle ="))
def scripts(body, code):
    return body.replace("</body>", "<script>"+code+"</script></body>")
mocked = source[:pos]+"<script>"+mock+"</script>"+source[pos:]
(out/"run.html").write_text(scripts(mocked,checks), encoding="utf-8")

# Exercise the same bridge as WebView2. Match HidD_GetFeature's 64-byte
# result, including short replies, and enforce the device generation.
transport = r"""
let dispatch, watching=false, epoch=1, stale=0;
const publish = d=>dispatch({data:d});
const native = (connected=true,battery=70)=>publish({event:"state",mode:"native",generation:epoch,
  connected,battery:connected?battery:null,power:connected?0:null,description:"DualSense",pid:3302,
  features:[246,247,248,249,250,251]});
mock.opened=true;
Object.defineProperty(window.chrome,"webview",{value:{
  addEventListener(type,listener) {if(type==="message") dispatch=listener;},
  postMessage(m) {
    if(m.op==="ready") return native();
    if(m.op==="watch") {watching=m.active;return;}
    queueMicrotask(async()=>{
      try {
        if(m.generation!==epoch){stale++;throw new Error("stale endpoint");}
        if(m.op==="get") {
          const v=await mock.receiveFeatureReport(m.report);
          const full=new Uint8Array(64);
          full.set(new Uint8Array(v.buffer));
          return publish({id:m.id,value:Array.from(full)});
        }
        if(m.op!=="set") throw new Error("unexpected command "+m.op);
        await mock.sendFeatureReport(m.report,Uint8Array.from(m.bytes));
        publish({id:m.id});
      } catch(err) {publish({id:m.id,error:err.message});}
    });
  }
}});
"""
bridge = pathlib.Path("desktop/bridge.js").read_text(encoding="utf-8")
embedded = source.replace("<!-- desktop-bridge -->","<script>"+mock+transport+bridge+"</script>")
bridge_checks = checks[:checks.index("  try {")] + r"""
  try {
    await wait(30);
    check(watching && !mock.writes.length && !el("widget").hidden,"watch on home and no writes");
    check(el("hex").value==="#FFD700" && el("battery").textContent==="70%","native read and battery");
    el("hex").value="#ff";
    native(true,60);
    check(el("hex").value==="#ff" && el("battery").textContent==="60%","sampling preserves editing");
    await change("#color","#1a2b3c");
    check(!el("apply").disabled,"pending native edit");
    native(false);
    check(el("apply").disabled && el("switch").disabled && el("link-tag").textContent.includes("断开")
      && el("battery").textContent==="—","BT disconnect with USB still present");
    native();
    check(!el("apply").disabled && el("hex").value==="#1A2B3C","BT reconnect preserves draft");
    await click("apply");
    check(mock.writes.length===1 && mock.data.config[31]===26 && !el("save").disabled,"bridge RAM and readback");
    await accept("save");
    check(mock.status[32]===0 && mock.writes.length===2,"bridge flash and CRC");
    await tab("diag");
    check(!watching,"stop sampling on diagnostics");
    await tab("home");
    const report=new Uint8Array(63);report[7]=40;
    publish({event:"input",generation:0,bytes:Array.from(report)});
    await wait(40);
    check(!q('#pad-art [data-key="9"]').classList.contains("on"),"ignore old input generation");
    await accept("switch");
    check(mock.writes.at(-1).join(",")==="246,71","bridge M2 switch");
    const x={event:"state",generation:++epoch,mode:"xbox",connected:true,active:true,
      g2:"G20420010102C20101003621C209002D0919920700",r1:null,battery:null,power:null};
    publish(x);
    check(el("xb").ariaPressed==="true" && el("power-hint").textContent.includes("R3"),"R2 unknown");
    publish({...x,battery:30,power:1});
    check(el("power-percent").textContent==="30%" && q("#battery-bars .on") &&
      el("charge-state").textContent.includes("充电"),"R3 charging");
    publish({...x,connected:false,active:false});
    check(el("bt-state").textContent==="已断开" && el("pulses").hidden,"GIP radio lost");
    epoch++;native();await wait(40);
    check(!el("switch").disabled && el("hex").value==="#1A2B3C","return to native");
    await change("#color","#FF0000");
    await click("save");
    publish({...x,generation:++epoch});
    await click("confirm-ok");
    check(!stale && mock.writes.length===3 && el("save").disabled,"generation change cancels save");
    document.body.dataset.result="PASS "+done.length+" bridge checks";
  } catch(e) {
    document.body.dataset.result="FAIL "+done.length+" "+e.message+" "+e.stack;
  }
})();
"""
(out/"bridge.html").write_text(scripts(embedded,bridge_checks),encoding="utf-8")
for mode in ["settings","map","keys","diag","light","native","xbox"]:
    extra = """
    if(!["xbox","light"].includes(mode)) document.getElementById("connect").click();
    setTimeout(()=>{
      if(mode==="xbox") document.getElementById("xb").click();
      if(mode==="light") document.getElementById("theme").click();
      document.querySelector("[data-page="+mode+"]")?.click();
      if(mode==="keys") document.getElementById("add-key").click();
      if(mode==="native") mock.press();
      document.getElementById("notice").hidden=true;
    },80);
    """
    (out/(mode+".html")).write_text(scripts(mocked,'const mode="'+mode+'";'+extra), encoding="utf-8")
(out/"narrow.html").write_text('''<!doctype html><meta charset="utf-8">
<style>body{margin:0;background:#555;font-size:0}iframe{border:0;vertical-align:top}</style>
<iframe src="light.html" width="390" height="1220"></iframe>
<iframe src="native.html" width="390" height="1220"></iframe>
<iframe src="xbox.html" width="320" height="1220"></iframe>''', encoding="utf-8")
print("Headless test pages generated under",out)

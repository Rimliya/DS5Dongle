// SPDX-License-Identifier: MIT
const test = require("node:test");
const a = require("node:assert/strict");
const D = require("../web/protocol.js");

function fake({m2=true, pad=true, id=true, pid=0x0ce6}={}) {
  const s=D.defaults(), status=new Uint8Array(56);
  status.set([71,73,80,50,1,1,0,1,2,0,1,0]);
  status.set(Buffer.from("0420010102C20101003621C209002D0919920700","hex"),12);
  status.set([255,0,82,49],32);
  status.set(Buffer.from("19000C00000130060F00320000FF00EB00000000","hex"),36);
  return {
    s,status,writes:[],vendorId:0x054c,productId:pid,opened:true,
    collections:[{usagePage:1,usage:5,children:[{featureReports:Array.from({length:6},(_,i)=>({reportId:246+i}))}]}],
    async receiveFeatureReport(i) {
      if (i===246 && !m2) throw new Error("STALL");
      const b=({246:status,247:s.config,248:Buffer.from(m2?"3c43774-gip-m2-r2":"3c43774"),
        249:[202,131],250:s.mapping,251:s.shortcuts})[i];
      const n=pad?63:b.length;
      const bytes=new Uint8Array(10+n+Number(id));
      if(id) bytes[5]=i;
      bytes.set(b,5+Number(id));
      return new DataView(bytes.buffer,5,n+Number(id));
    },
    async sendFeatureReport(i,b) {
      a.equal(b.length,63);
      this.writes.push([i,b.slice()]);
      if (this.ignore) return;
      if (i===246) {
        if(b[0]===1) s.config.set(b.subarray(1,42));
        if(b[0]===2) {status[32]++;status[33]=this.fail?2:1;}
      }
      if(i===250) s.mapping.set(b.subarray(0,55));
      if(i===251) s.shortcuts.set(b);
    }
  };
}

test("v5 defaults, unchanged reports and lossless JSON",()=>{
  const s=D.defaults();
  a.equal(D.gain(s.config),1);
  a.equal(D.hex(s.config.subarray(31,34)),"FFD700");
  a.deepEqual(D.importJson(D.exportJson(s)),s);
  const changed=D.clone(s);
  D.setGain(changed.config,1.72);
  a.ok(Math.abs(D.gain(changed.config)-1.72)<1e-6);
  a.deepEqual(D.changes(s,changed),["config"]);
  a.throws(()=>D.importJson('{"format":"other"}'));
  for(const [name,i,bad] of [["mapping",36,1],["mapping",54,0],["shortcuts",0,39],["mapping",45,9],
    ["mapping",52,101],["config",26,0],["config",20,23],["config",39,21],["config",38,0],
    ["config",11,129],["config",11,-1],["config",3,350],["config",31,1.5],["config",31,null]]) {
    const json=JSON.parse(D.exportJson(s));json[name][i]=bad;
    a.throws(()=>D.importJson(JSON.stringify(json)));
  }
  for (const pin of D.gpio) {s.config[20]=pin;D.validate(s);}
});
test("shortcut sentinels, chords, holds, keyboard and media limits",()=>{
  for (const valid of [D.blank,[8,253,0,2,115,0,2],[3,13,2,255,2,0,1],[16,17,1,0,0,0,0],
    [34,254,0,1,0,0,0],[28,30,0,8,4,0,4]]) D.checkSlot(Uint8Array.from(valid),0);
  for (const invalid of [[0,1,1,0,0,0,0],[8,8,1,0,0,0,0],[34,35,1,0,0,0,0],[27,253,1,0,0,0,0],
    [9,253,2,0,3,0,0],[15,253,0,1,116,0,0],[25,253,2,0,0,0,0],[20,254,0,1,4,0,2],
    [17,253,0,1,4,0,1],[12,13,0,0,4,0,4],[22,253,0,0,0,0,0],[8,13,0,1,4,0,3]])
    a.throws(()=>D.checkSlot(Uint8Array.from(invalid),0));
});
test("refuse Sony retail controller, wrong product or missing report",()=>{
  for(const key of ["vendorId","productId"]) {const f=fake();f[key]=0;a.throws(()=>new D.Link(f));}
  const f=fake(); f.collections[0].children[0].featureReports.pop();
  a.throws(()=>new D.Link(f));
  a.throws(()=>D.body(new DataView(new ArrayBuffer(32)),247,41));
});
test("v5 short, full, offset views, DS5 & Edge and real G2/R1 telemetry",async()=>{
  for(const pad of [true,false]) for(const id of [true,false]) for(const pid of [0x0ce6,0x0df2]) {
    const f=fake({pad,id,pid}), link=new D.Link(f);
    const {settings,status,audio}=await link.load();
    a.deepEqual(settings,f.s);
    a.deepEqual(audio,{rssi:-54,mic:true,speaker:true});
    a.equal(status.switches,2); a.equal(status.trace.reports,8502);
    a.equal(status.motor.commands,25);a.equal(status.motor.queued,12);
    a.deepEqual(status.motor.levels,[0,50,0,0]);a.equal(status.motor.duration,2550);
    a.equal(status.motor.improved,true);a.equal(status.motor.firmware,0x0630);
    a.equal(f.writes.length,0);
    a.equal(D.parseStatus(f.status.subarray(0,34)).motor,undefined);
  }
});
test("RAM readback, exact report padding, CRC result and wrapped save counter",async()=>{
  const f=fake(), link=new D.Link(f);
  const {settings}=await link.load();
  await link.apply(settings,settings,false);
  a.equal(f.writes.length,0);
  const d=D.clone(settings);
  d.config[32]=44;d.config[10]=2;
  d.mapping[33]=11;d.mapping[45]=60;d.mapping[53]=1;
  d.shortcuts.set([14,253,2,226,0,0,0],56);
  const status=await link.apply(settings,d,true);
  a.equal(status.saves,0);a.equal(status.saved,1);
  a.deepEqual(f.writes.map(([i,b])=>[i,b[0]]),[[246,1],[250,0],[251,255],[246,2]]);
  a.deepEqual(f.writes[0][1].slice(1,42),d.config);
  a.ok(f.writes[0][1].slice(42).every(x=>!x));
  a.deepEqual(f.s,d);
  f.fail=true;
  await a.rejects(link.apply(d,d,true),/CRC/);
  a.equal(link.ready,false);
});
test("external change and partial readback failures block flash",async()=>{
  const f=fake(), link=new D.Link(f);
  const {settings}=await link.load();
  f.s.config[31]=72;
  await a.rejects(link.apply(settings,settings,true),/变化/);
  a.equal(f.writes.length,0);
  f.ignore=true;
  await a.rejects(link.apply(D.clone(f.s),settings,true),/回读/);
  a.equal(f.writes.length,1);a.equal(link.ready,false);
  await a.rejects(link.reconnect());
});
test("standard v5, signed switching payload, learning and remount",async()=>{
  const standard=new D.Link(fake({m2:false}));
  a.equal((await standard.load()).status,null);
  await a.rejects(standard.switchXbox());
  const f=fake(), link=new D.Link(f);
  await link.load();
  f.status[5]=0;
  await a.rejects(link.switchXbox());
  f.status[5]=1;
  await link.switchXbox(); await link.learn(); await link.reconnect();
  for(const [i,expected] of [[0,[71,73,80,50,1]],[1,[5,1]],[2,[3]]]) {
    const [id,body]=f.writes[i];
    a.equal(id,246);a.deepEqual([...body.slice(0,expected.length)],expected);
    a.ok(body.slice(expected.length).every(x=>x===0));
  }
});
test("all HID bits, touch positions, battery and Xbox layout",()=>{
  const b=new Uint8Array(63);
  b.set([128,128,128,128,0,255]);b[32]=128;b[36]=128;b[52]=0x18;
  for(let id=0;id<=26;id++) {
    b.set([8,0,0],7);
    if(id<=7) b[7]=id;
    else if(id<=11) b[7]|=1<<(id-4);
    else if(id<=19) b[8]=1<<(id-12);
    else b[9]=1<<(id-20+(id>22));
    const sample=D.input(new DataView(b.buffer));
    a.deepEqual([...sample.down],[id]);a.equal(sample.battery,80);
    a.deepEqual(sample.triggers,[0,1]);
  }
  b[32]=0;b[33]=192;b[34]=195;b[35]=33;b[52]=0x2f;b[1]=0;
  const sample=D.input(new DataView(b.buffer));
  a.deepEqual(sample.touch,[[.5,.5]]);a.equal(sample.battery,100);
  a.ok(D.learnable(sample).has(28));
  a.equal(D.input(new DataView(b.buffer,0,62)),null);
  const xbox=D.xboxInput({axes:[0,0,0,0],buttons:Array.from({length:16},(_,i)=>({pressed:[0,3,8,9,10,11].includes(i),value:0}))});
  a.deepEqual([...xbox.down],[9,11,16,17,18,19]);
});

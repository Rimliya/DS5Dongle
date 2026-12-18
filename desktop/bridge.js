// SPDX-License-Identifier: MIT
// Injected only in the embedded page, never in the portable HTML.
(() => {
  "use strict";
  const transport = window.chrome.webview;
  const requests = new Map();
  let ticket = 0, current = null, stateListener, sampleListener;
  const post = message => transport.postMessage(message);
  function request(op, payload = {}) {
    const id = ++ticket;
    return new Promise((resolve,reject) => {
      const timer = setTimeout(() => {
        requests.delete(id);
        reject(new Error("操作超时，请检查设备并重新读取"));
      },op==="export"?300000:12000);
      requests.set(id, {resolve,reject,timer});
      post({op,id,...payload});
    });
  }
  transport.addEventListener("message",({data:m}) => {
    if (m.event==="state") return stateListener?.(m);
    if (m.event==="input" && current?.opened && current.generation===m.generation) {
      const e = new Event("inputreport");
      e.reportId=1; e.data=new DataView(Uint8Array.from(m.bytes).buffer);
      current.dispatchEvent(e);
    }
    if (m.event==="gamepad") {
      const sample = Dongle.xboxInput({axes:m.axes,buttons:m.buttons.map(v => ({value:v,pressed:v>.1}))});
      sampleListener?.(sample);
    }
    const pending = requests.get(m.id);
    if (!pending) return;
    clearTimeout(pending.timer); requests.delete(m.id);
    if (m.error) pending.reject(new Error(m.error));
    else pending.resolve(m.value);
  });
  class NativeDevice extends EventTarget {
    constructor(d) {
      super();
      this.opened=false; this.generation=d.generation;
      this.vendorId=0x054c; this.productId=d.pid;
      this.productName=d.description;
      this.collections=[{usagePage:1,usage:5,featureReports:d.features.map(reportId=>({reportId}))}];
    }
    async open() { this.opened=true; current=this; }
    async close() { this.opened=false; if(current===this) current=null; }
    async receiveFeatureReport(report) {
      const data=await request("get",{report,generation:this.generation});
      return new DataView(Uint8Array.from(data).buffer);
    }
    async sendFeatureReport(report,bytes) {
      await request("set",{report,generation:this.generation,bytes:Array.from(bytes)});
    }
  }
  window.dongleHost = {
    request,
    device:d=>new NativeDevice(d),
    watch:(active,learning)=>post({op:"watch",active,learning}),
    start:(state,sample)=>{
      stateListener=state; sampleListener=sample;
      post({op:"ready"});
    }
  };
})();

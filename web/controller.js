// SPDX-License-Identifier: MIT
// All geometry and icons are drawn here. The page has no external assets.
(() => {
  "use strict";
  const paths = {
    sun:'<circle cx="12" cy="12" r="4"/><path d="M12 2v2m0 16v2M2 12h2m16 0h2M5 5l1.5 1.5m11 11L19 19M5 19l1.5-1.5m11-11L19 5"/>',
    moon:'<path d="M21 14A9 9 0 0 1 10 3a9 9 0 1 0 11 11Z"/>',
    plug:'<path d="m14 7 3-3m0 6 3-3M9 7l8 8m-7-7-4 4a5 5 0 0 0 7 7l4-4M7 18l-4 4"/>',
    up:'<path d="M12 16V3m-5 5 5-5 5 5M4 14v6h16v-6"/>',
    down:'<path d="M12 3v13m5-5-5 5-5-5M4 14v6h16v-6"/>',
    undo:'<path d="M3 5v6h6M4 11a8 8 0 1 1 2 8"/>',
    save:'<path d="M4 3h12l5 5v13H3V3Zm3 0v6h9V3M7 21v-8h10v8"/>',
    reload:'<path d="M21 10A9 9 0 0 0 5 6L3 9m0-5v5h5M3 14a9 9 0 0 0 16 4l2-3m0 5v-5h-5"/>',
    radio:'<path d="M3 19v-3m5 3v-7m5 7V8m5 11V4" stroke-width="2.6"/>',
    battery:'<rect x="2" y="6" rx="2" width="17" height="12"/><path d="M22 10v4"/>',
    wave:'<path d="M2 12h4l3-8 5 16 3-8h5"/>',
    switch:'<path d="M3 7h17l-4-4m5 14H4l4 4"/>',
    pad:'<path d="M7 5h10q3 0 4 6l1 6q-.5 4-4 1l-3-3H9l-3 3q-3.5 3-4-1l1-6q1-6 4-6ZM5 10h4m-2-2v4m8-1h.2m2.8-2h.2"/>',
    xbox:'<circle cx="12" cy="12" r="9"/><path d="M5 6q5 0 12 13M19 6q-5 0-12 13" stroke-width="2.3"/>',
    bulb:'<path d="M9 18h6m-5 3h4m-5-6c0-2-4-3-4-7a7 7 0 0 1 14 0c0 4-4 5-4 7Z"/>',
    sound:'<path d="M2 9h4l5-5v16l-5-5H2zM15 8q4 4 0 8m3-11q7 7 0 14"/>',
    touch:'<rect x="2" y="4" width="20" height="16" rx="3"/><path d="M3 15h18m-9 0v4"/>',
    chip:'<rect x="5" y="5" width="14" height="14" rx="2"/><path d="M9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3M9 9h6v6H9z"/>',
    edit:'<path d="m4 16 12-12q2-2 4 0t0 4L8 20l-5 1zM14 6l4 4"/>',
    plus:'<path d="M5 12h14M12 5v14"/>'
  };
  window.padIcon = name => '<svg class="glyph" aria-hidden="true" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">'+paths[name]+'</svg>';
  document.querySelectorAll("[data-icon]").forEach(el => el.insertAdjacentHTML("afterbegin", padIcon(el.dataset.icon)));
  const shell = "M360 56C305 56 224 37 164 44C124 48 99 68 80 123C60 179 21 299 34 356Q39 388 69 392Q100 400 132 354L191 276C218 239 250 250 278 257Q360 271 442 257C470 250 502 239 529 276L588 354Q620 400 651 392Q681 388 686 356C699 299 660 179 640 123C621 68 596 48 556 44C496 37 415 56 360 56Z";
  const black = "M103 376Q163 310 181 221Q188 184 211 163L236 141H484L509 163Q532 184 539 221Q557 310 617 376C588 367 560 301 524 271Q505 252 486 266C468 280 445 283 417 270L303 270C275 283 252 280 234 266Q215 252 196 271C160 301 132 367 103 376Z";
  const face = "M239 48Q360 39 481 48Q500 49 496 69L478 148Q472 173 453 175H267Q248 173 242 148L224 69Q220 49 239 48Z";
  const led = "M222 61L241 150Q246 174 265 179H289M498 61L479 150Q474 174 455 179H431";
  const stick = (x,id) => `
    <g transform="translate(${x} 229)">
      <circle r="55" fill="#05070b" stroke="#525560" stroke-width="1"/>
      <circle r="52" fill="url(#ring)" stroke="#07080c" stroke-width="3"/>
      <circle r="46" fill="#080a10" stroke="#07080c" stroke-width="3"/>
      <g id="stick-${id}" data-key="${id}">
        <circle cy="3" r="40" fill="#06080d" stroke="#050608" stroke-width="5"/>
        <circle r="39" fill="url(#stick)" stroke="#424651" stroke-width="1.5"/>
        <circle r="36.5" fill="none" stroke="#161920" stroke-dasharray="1 2" stroke-width="5"/>
        <circle r="30" class="cap" fill="url(#thumb)" stroke="#12141a" stroke-width="1.5"/>
        <circle r="29" fill="url(#dots)" opacity=".38"/>
      </g>
    </g>`;
  const symbols = [
    'M-10-10h20v20h-20Z', 'M-10-10 10 10M10-10-10 10',
    'M11 0a11 11 0 1 1-22 0a11 11 0 0 1 22 0', 'M0-12 12 9H-12Z'
  ];
  const faceKeys = [[512,145],[561,194],[610,145],[561,96]].map(([x,y],i) => `
    <g transform="translate(${x} ${y})" data-key="${8+i}">
      <circle r="24" cy="1" fill="#484e5c" stroke="#fff" stroke-opacity=".7"/>
      <circle r="22" cy="-1" class="cap" fill="url(#key)" stroke="#737987" stroke-width="1.25"/>
      <circle r="19" cy="-1" fill="none" stroke="#fff" stroke-opacity=".6"/>
      <path class="ps-symbol" d="${symbols[i]}" transform="translate(0 -1)" stroke-width="2.2" stroke="currentColor" fill="none"/>
      <text class="x-symbol" text-anchor="middle" y="6" fill="currentColor">${"XABY"[i]}</text>
    </g>`).join("");
  const pad = [0,2,4,6].map((id,i) => `
    <g transform="rotate(${90*i} 159 145) translate(159 145)" data-key="${id}">
      <path d="M-20-51Q-20-60-13-60h26q7 0 7 9v27q0 4-3 7L5-6q-5 5-10 0L-17-17q-3-3-3-7Z" fill="#454a56" stroke="#fff" stroke-opacity=".6"/>
      <path class="cap" d="M-18-52q0-7 6-7h24q6 0 6 7v24q0 5-3 8L4-10q-4 4-8 0L-15-20q-3-3-3-8Z" fill="url(#key)" stroke="#838b98"/>
      <path d="M-7-39 0-47 7-39Z" fill="currentColor"/>
    </g>`).join("");
  const shoulders = [0,1].map(k => `
    <g transform="${k ? "translate(720 0) scale(-1 1)" : ""}">
      <path class="cap" data-key="${14+k}" fill="url(#ring)" stroke="#080a0e" stroke-width="3"
        d="M115 55 125 32Q129 21 158 17Q193 10 199 26L204 52Z"/>
      <path class="cap" data-key="${12+k}" fill="url(#ring)" stroke="#0a0c14" stroke-width="3"
        d="M99 74 111 50Q114 40 156 32Q205 25 210 40L215 61Z"/>
    </g>`).join("");
  const holes = [4,7,10,7,4].map((n,i) =>
    Array.from({length:n},(_,j) => '<circle r="1.55" cx="'+(360+6*(j-(n-1)*.5))+'" cy="'+(179+i*5)+'"/>').join("")).join("");
  document.getElementById("controller").innerHTML = `
    <svg id="pad-art" viewBox="0 0 720 416" role="img" aria-label="手柄正面图，按键、摇杆、触摸点和灯带预览">
      <defs>
        <linearGradient id="shell" x1=".12" x2=".8" y1="0" y2=".85">
          <stop stop-color="#fafcff"/><stop offset=".36" stop-color="#cdd4e1"/><stop offset=".63" stop-color="#eef4fc"/><stop offset="1" stop-color="#aeb8ca"/>
        </linearGradient>
        <linearGradient id="edge" x2="0" y2="1"><stop stop-color="#e9edf7"/><stop offset=".7" stop-color="#9faac1"/><stop offset="1" stop-color="#5a6378"/></linearGradient>
        <linearGradient id="key" x1=".13" x2=".55" y2="1"><stop stop-color="white"/><stop offset=".6" stop-color="#dbe3ef"/><stop offset="1" stop-color="#abb5c6"/></linearGradient>
        <linearGradient id="spine" x2="0" y2="1"><stop stop-color="#343944"/><stop offset=".45" stop-color="#191c23"/><stop offset="1" stop-color="#06090d"/></linearGradient>
        <linearGradient id="ring" x2=".2" y2="1"><stop stop-color="#646977"/><stop offset=".2" stop-color="#353b46"/><stop offset=".8" stop-color="#14161d"/><stop offset="1" stop-color="#353b46"/></linearGradient>
        <radialGradient id="thumb" fx=".5" fy=".9"><stop stop-color="#40444c"/><stop offset="1" stop-color="#171920"/></radialGradient>
        <linearGradient id="stick" x2=".1" y2="1"><stop stop-color="#656974"/><stop offset="1" stop-color="#0a0b10"/></linearGradient>
        <radialGradient id="grip"><stop offset=".4" stop-color="#788298" stop-opacity="0"/><stop offset="1" stop-color="#596077" stop-opacity=".7"/></radialGradient>
        <pattern id="dots" width="4" height="4" patternUnits="userSpaceOnUse"><circle cx="2" cy="2" r=".75" fill="#858e9c"/></pattern>
        <clipPath id="shell-clip"><path d="${shell}"/></clipPath>
        <filter id="bloom" x="-.5" y="-.5" width="2" height="2"><feGaussianBlur stdDeviation="6"/></filter>
      </defs>
      ${shoulders}
      <path d="${shell}" fill="url(#edge)" transform="translate(0 5)" stroke="#393f4b" stroke-width="2"/>
      <path d="${shell}" fill="url(#shell)" stroke="#cad2df" stroke-width="1.5"/>
      <g clip-path="url(#shell-clip)">
        <ellipse cx="104" cy="246" rx="83" ry="212" transform="rotate(17 104 246)" fill="url(#grip)" opacity=".35"/>
        <ellipse cx="616" cy="246" rx="83" ry="212" transform="rotate(-17 616 246)" fill="url(#grip)" opacity=".35"/>
      </g>
      <path d="${black}" fill="url(#spine)" stroke="#07090c" stroke-width="3"/>
      <path d="M216 64Q214 43 235 43Q360 32 485 43Q506 43 504 64L480 170H240Z" fill="#08090c"/>
      <path d="${face}" class="cap" data-key="21" fill="url(#shell)" stroke="#afbaca"/>
      <path d="${face}" fill="url(#dots)" opacity=".28"/>
      <path d="${led}" stroke="var(--led)" stroke-width="12" fill="none" filter="url(#bloom)"/>
      <path d="${led}" stroke="var(--led)" stroke-width="5" stroke-linecap="round" fill="none"/>
      <path d="${led}" stroke="white" stroke-opacity=".34" stroke-width="1" fill="none"/>
      <circle id="touch-0" r="8" class="touch" visibility="hidden"/>
      <circle id="touch-1" r="8" class="touch" visibility="hidden"/>
      <g fill="#06070a">${holes}</g>
      <g class="tiny-key" data-key="16" transform="translate(202 78) rotate(-16)">
        <rect x="-8" y="-18" width="16" height="36" rx="8" fill="#485059"/>
        <rect class="cap" x="-6.5" y="-17" width="13" height="32" rx="6.5" fill="url(#key)"/>
        <path d="M0-31v7m-10-5 4 6m16-6-4 6" stroke="currentColor" stroke-width="2"/>
      </g>
      <g class="tiny-key" data-key="17" transform="translate(518 78) rotate(16)">
        <rect x="-8" y="-18" width="16" height="36" rx="8" fill="#485059"/>
        <rect class="cap" x="-6.5" y="-17" width="13" height="32" rx="6.5" fill="url(#key)"/>
        <path d="M-6-30H6m-12 4H6m-12 4H6" stroke="currentColor" stroke-width="1.8"/>
      </g>
      ${stick(267,18)}${stick(453,19)}
      ${pad}${faceKeys}
      <g data-key="20">
        <path class="cap" d="M345 229Q345 213 360 213T375 229Q375 242 360 242T345 229" fill="url(#ring)" stroke="#06070c"/>
        <path d="M350 229h5l4-8 3 12 3-6h5" stroke="#c8cdd8" stroke-width="2.4" fill="none" stroke-linecap="round"/>
      </g>
      <rect x="344" y="250" width="32" height="7" rx="3.5" fill="#424751" class="cap" data-key="22" stroke="#050608"/>
      <circle cx="360" cy="263" r="2" fill="#000"/>
    </svg>`;
})();

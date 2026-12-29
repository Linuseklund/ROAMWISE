"use strict";
// Every roll is played silently a few times to find one that is loud enough,
// which takes too long to do on the page.
importScripts("core.js");
let core;
onmessage = ({ data: { wasm, id, what, rest } }) => {
  if (wasm) core = new DimmaCore(wasm);
  else postMessage({ id, answer: core[what](...rest) });
};

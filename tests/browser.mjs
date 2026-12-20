// SPDX-License-Identifier: GPL-3.0-only
// Run after web/build.py. Exercise the upstream FM-1 Dock installer against
// an in-memory Web MIDI keyboard and loader.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {checkPackage, entryFor, installOn} from '../out/site/install/fm1install.js';
import {pack7, unpack7} from '../out/site/install/fm1ota.js';

const file = name => readFileSync('out/site/' + name);
const entry = JSON.parse(file('fw/index.json')).firmwares.oxide;
const raw = new Uint8Array(file('fw/' + entry.file));
assert.deepEqual(raw, new Uint8Array(file('oxide.fwsc')));
const pkg = await checkPackage(raw,entry);
raw[15000] ^= 1;
await assert.rejects(checkPackage(raw,entry),/SHA-256 differs/);
await assert.rejects(checkPackage(raw,{...entry,sha256:null}),/CRC/);
console.log('PASS  published package, checksum rejection and file integrity');

function frame(cmd, payload) {
  const checksum= ~payload.reduce((a,b)=>a+b,0)&255;
  return [240,...pack7([0,89,cmd,payload.length,0,0,...payload,checksum]),247];
}
function simulate(identity, refuse=false) {
  const input=Object.assign(new EventTarget(),{name:'FM-1'});
  const log=[];
  let writing=false;
  const answer = data => input.onmidimessage({data});
  const request = (addr,len) => answer(frame(48,[0,addr&255,addr>>>8&255,
    addr>>>16&255,addr>>>24,len&255,len>>>8,0]));
  const output={name:'FM-1',send(bytes) {
    if (bytes[1]===0x7d) return; // the keyboard isn't running fm1-dock
    if (bytes.length===10 && bytes[1]===0 && bytes[2]===50) {
      answer(frame(17,[...new TextEncoder().encode(identity.padEnd(27,'\0'))]));
    } else if (bytes[1]===34) {
      log.push(identity);
      writing=identity.startsWith('ota-');
      request(refuse ? 0xf2000000 : 128, 512);
    } else {
      const b=unpack7(bytes.slice(1,-1));
      if (b[10]===0) {
        assert.deepEqual(b.slice(14,-1),[...pkg.image.slice(128,640)]);
        request(writing ? 0xf0000000 : 0xe0000000,8);
      } else if (b[10]!==0xf2) identity=writing ? pkg.product : 'ota-FM-1_900';
    }
  }};
  return {midi:{inputs:[input],outputs:[output]},log};
}
const go = async ({midi,log}, confirm=true) => {
  await entryFor(midi,entry);
  return installOn(midi,pkg,'OXIDE',async question=>{
    assert.match(question,/OXIDE/);
    assert.equal(log.length,0);
    return confirm;
  });
};
const wrong=simulate('SMK-37 Pro_016');
await assert.rejects(go(wrong),e=>e.code==='nosmk');
assert.equal(wrong.log.length,0);
const foreign=simulate('ota-FM-1_016');
await assert.rejects(go(foreign),e=>e.code==='foreign');
assert.equal(foreign.log.length,0);
const cancel=simulate('FM-1_016');
assert.equal(await go(cancel,false),null);
assert.equal(cancel.log.length,0);
const normal=simulate('FM-1_016'), recovery=simulate('ota-FM-1_900'), overlap=simulate('FM-1_69433',true);
await Promise.all([
  go(normal).then(id=>assert.equal(id,pkg.product)),
  go(recovery).then(id=>assert.equal(id,pkg.product)),
  assert.rejects(go(overlap),e=>e.code==='addons'),
]);
assert.deepEqual(normal.log,['FM-1_016','ota-FM-1_900']);
assert.deepEqual(recovery.log,['ota-FM-1_900']);
assert.deepEqual(overlap.log,['FM-1_69433']);
console.log('PASS  simulated Web MIDI identification, two-stage install, reboot, resume, wrong model and add-on refusal');

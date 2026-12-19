import base64
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class VpnProfile(unittest.TestCase):
    def test_profile_formats_and_routes(self):
        with tempfile.TemporaryDirectory() as tmp:
            test = Path(tmp) / 'vpn-test'
            subprocess.run(['c++', '-std=c++11', '-Wall', '-Wextra', '-I', str(ROOT / 'ESP32Station/include'),
                            str(ROOT / 'tests/vpn_profile.cpp'), '-o', str(test)], check=True)
            uri = f"wireguard://{'B'*42}A%3D@test.example:51820?publickey={'C'*42}A%3D&address=10.0.0.2%2F32"
            data = base64.b64encode(("vless://dummy\n" + uri + "#DE-1\n" + uri + "#FR-1").encode())
            subprocess.run([str(test)], input=data, check=True)

    def test_panel_filter_latency_and_country_change(self):
        page = (ROOT / 'ESP32Station/src/page.h').read_text()
        panel = page[page.index("let vpnSet="):page.index("$('vpnForm').onsubmit")]
        script = """
const assert = require('node:assert/strict');
const location = {protocol: 'https:'};
class Element {
  constructor(){this.children=[];this.value=''}
  append(...a){this.children.push(...a)}
  add(a){this.append(a)}
  replaceChildren(...a){this.children=a}
}
class Option {constructor(text,value){Object.assign(this,{text,value})}}
const document = {createElement:()=>new Element()};
const ids = {};
const $ = name => ids[name] ??= new Element();
let sent;
const send = async request => {sent=request;return true};
""" + panel + """
const status={vpnState:'off',busy:false,vpnCountries:'',vpnRegion:'',vpnActive:-1};
vpnStatus(status);
const region=$('vpnRegion');
assert(region.disabled && $('vpnPing').disabled && $('vpnStart').disabled);
Object.assign(status,{vpnCountries:'NLDEDEXX',vpnProfileSaved:true,vpnPing:[2,-1,10,30]});
vpnStatus(status);
assert.deepEqual(region.children.map(c=>c.value).sort(),['','DE','NL','XX']);
region.value='DE';region.onchange();vpnStatus(status);
assert.equal(region.value,'DE');
const labels=()=>$('vpnNodes').children.map(c=>c.children[0].textContent);
assert.deepEqual(labels().map(x=>x.slice(-1)),['3','2']);
assert.equal($('vpnNodes').children[1].children[1].textContent,'Нет ответа');
$('vpnPing').onclick();
assert.equal(sent.action,'ping');assert.equal(sent.country,'DE');
Object.assign(status,{vpnState:'up',vpnActive:2,vpnRegion:'DE'});
vpnStatus(status);assert(labels()[0].includes('подключён'));
assert(!region.disabled);
region.value='NL';region.onchange();vpnStatus(status);
assert.equal(labels().length,1);
assert($('vpnHint').textContent.includes('№3'));
vpnDo('connect');
assert.equal(sent.country,'NL');assert.equal(sent.action,'connect');
vpnStatus({...status,busy:true});
assert(region.disabled && $('vpnPing').disabled && $('vpnStart').disabled);
"""
        subprocess.run(['node', '-e', script], check=True)

    def test_status_has_no_key_fields(self):
        station = ROOT / 'ESP32Station/src'
        status = (station / 'station_vpn.h').read_text().split('void status(')[1]
        self.assertNotIn('prefs::get(', status)
        self.assertNotIn('netif_set_default(', (station / 'tunnel.h').read_text())
        self.assertNotIn('vpnURL', (station / 'journal.h').read_text())
        self.assertNotIn('vpnProfile', (station / 'journal.h').read_text())
        self.assertIn('type="password" id="vpnURL"', (station / 'page.h').read_text())

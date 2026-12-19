"""USB, BLE and browser audio. No physical port, Wi-Fi credentials or live microphones."""
import base64
import http.client
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ESP32Station"))
import usb_panel as panel


def c3(path):
    return SimpleNamespace(vid=0x303a, pid=0x1001, serial_number="AA:BB:CC:DD:EE:FF", device=path)


class Cable(unittest.TestCase):
    @patch.object(panel, "BoardStorage")
    @patch.object(panel, "comports")
    def test_replug_and_no_replay(self, ports, storage):
        ports.return_value = [c3("one")]
        link = panel.UsbLink(b"test", device="aabbccddeeff")
        serial = storage.return_value
        serial.port.port = "one"
        serial.request.side_effect = [b"DATA", panel.StorageError("test"), b"DATA"]
        serial.port.dtr = serial.port.rts = False
        with patch.object(panel.sys, "platform", "darwin"):
            self.assertEqual(link.request(b"STATION", b"status"), b"DATA")
        self.assertTrue(serial.port.dtr and serial.port.rts)
        with self.assertRaises(panel.StorageError):
            link.request(b"STATION", b"wifi")
        serial.close.assert_called_once()
        self.assertEqual(serial.request.call_count, 2)
        for invalid in ([], [c3("one"), c3("two")], [SimpleNamespace(**{**vars(c3("one")), "pid": 2})],
                        [SimpleNamespace(**{**vars(c3("one")), "serial_number": "unknown"})]):
            ports.return_value = invalid
            with self.assertRaises(panel.StorageError):
                link.request(b"STATION", b"status")
        ports.return_value = [c3("two")]
        link.request(b"STATION", b"status")
        storage.assert_called_with("two", b"test")
        self.assertEqual(serial.request.call_count, 3)

    def test_http_boundary(self):
        with panel.LocalPanel(("127.0.0.1", 0), panel.Panel) as srv:
            srv.auth = b"Basic fixture"
            srv.board = panel.UsbLink(b"test", path="test")
            srv.board.request = Mock(return_value=b"DATA " + base64.b64encode(b'{"ok":true}'))
            thread = threading.Thread(target=srv.serve_forever, args=(.02,), daemon=True)
            thread.start()
            self.addCleanup(thread.join, 2)
            host = "127.0.0.1:8787"
            headers = {"Host": host, "Authorization": "Basic fixture", "X-SmartBoard": "1",
                       "Origin": "http://" + host}

            def request(method="POST", body=b'{"op":"status"}', **extra):
                con = http.client.HTTPConnection(*srv.server_address, timeout=3)
                try:
                    con.request(method, "/" if method == "GET" else "/station", body, headers | extra)
                    r = con.getresponse()
                    return r.status, r.read()
                finally:
                    con.close()
            try:
                self.assertEqual(request("GET", Authorization="")[0], 401)
                self.assertEqual(request(Host="other")[0], 403)
                self.assertEqual(request(Origin="https://other")[0], 403)
                self.assertEqual(request(**{"X-SmartBoard": "0"})[0], 403)
                self.assertEqual(request(body=b"x" * 7201)[0], 413)
                code, page = request("GET")
                self.assertEqual(code, 200)
                self.assertIn(b'data-usb="1"', page)
                self.assertNotIn(b'data-usb="1"', panel.PAGE)
                srv.board.request.assert_not_called()
                self.assertEqual(request(), (200, b'{"ok":true}'))
                srv.board.request.assert_called_once()
            finally:
                srv.shutdown()


class Radio(unittest.TestCase):
    def test_frames(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "frames"
            subprocess.run(["c++", "-std=c++11", "-I", str(ROOT / "ESP32Station/include"),
                            "-o", str(exe), str(ROOT / "tests/ble_frames.cpp")], check=True)
            subprocess.run([str(exe)], check=True)

    def browser(self, start, end, setup, check):
        page = panel.PAGE.decode()
        js = page[page.index(start):page.index(end, page.index(start))]
        program = """
(async()=>{
 const assert=require('node:assert/strict'),crypto=require('node:crypto').webcrypto;
 const fields={},$=id=>fields[id]??={value:'',hidden:true};
 const sessionStorage={},window={addEventListener(){}},location={protocol:'https:'};
 const wired=false,isSecureContext=true;
""" + setup + js + check + """
})().catch(e=>{console.error(e);process.exitCode=1})
"""
        subprocess.run(["node"], input=program, text=True, check=True, timeout=8)

    def test_ble_chunks_poll_and_limits(self):
        self.browser("const bleUuid=", "async function poll()", "const navigator={bluetooth:{}};\n", """
 const chunks=[];
 let reads=0;
 blePipe={rx:{async writeValueWithResponse(b){assert(b.length<=20);chunks.push(b)}},
 tx:{async readValue(){
  return new TextEncoder().encode(JSON.stringify({seq:reads++,ok:true,result:'Готово'}))
 }}};
 const text='Джарвис, проверка связи';
 const response=await bleCall('run',{text});
 assert.equal(reads,2);
 assert.equal(response.result,'Готово');
 assert(chunks.length>1);
 assert.deepEqual(JSON.parse(Buffer.concat(chunks).toString()),{text,op:'run',seq:1});
 const sent=chunks.length;
 await assert.rejects(bleCall('run',{text:'ф'.repeat(600)}),/1024/);
 assert.equal(chunks.length,sent);
 $('blePass').value='test';dropBLE();assert.equal($('blePass').value,'');
 await assert.rejects(bleCall('status'),/Bluetooth/);
""")

    def test_audio_requires_local_approval(self):
        self.browser("const hex=n=>", "function stopDevice(", """
 let picks=0,probes=0;
 const HTMLMediaElement={prototype:{setSinkId(){}}};
 const navigator={mediaDevices:{
   async getUserMedia(){probes++;throw Error('unexpected')},
   async enumerateDevices(){return Array.from({length:10},(_,i)=>({kind:'audioinput',deviceId:'mic'+i}))},
   async selectAudioOutput(){picks++;return {kind:'audiooutput',deviceId:'chosen',label:'Headphones'}}
 }};
 async function share(mic){assert(!mic);running=true;await devices();return true}
""", """
 assert.equal(peersQuery().visit,true);
 assert.equal(picks,0);assert.equal(local.length,0);
 await chooseSpeaker();
 assert.equal(picks,1);assert.equal(probes,0);assert.deepEqual(local.map(d=>d.raw),['','chosen']);
 assert.deepEqual(peersQuery(),{op:'peers'});
 permission=true;await devices();
 assert.equal(local.length,8);
 assert(local.some(d=>d.raw==='chosen'));
 assert(local.some(d=>d.type==='i'));
 await devices({type:'devicechange'});
 assert(!local.some(d=>d.raw==='chosen'));
 assert.equal(probes,0);
""")

    def test_system_sound_without_picker(self):
        self.browser("const hex=n=>", "function stopDevice(", """
 const navigator={mediaDevices:{async enumerateDevices(){return []}}};
 async function share(mic){assert(!mic);running=true;await devices();return true}
""", """
 assert(!speakerPicker);
 await chooseSpeaker();
 assert.deepEqual(local.map(d=>d.raw),['']);
 assert.match($('localInfo').textContent,/системный выход/);
""")

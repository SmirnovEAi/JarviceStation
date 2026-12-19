"""Exercise the station's provider switch without a network or an API key."""
import subprocess
import unittest
from pathlib import Path

SRC = Path(__file__).resolve().parents[1] / "ESP32Station/src"


class AliceSelector(unittest.TestCase):
    def test_switch_is_confirmed_before_send(self):
        page = (SRC / "page.h").read_text()
        script = page[page.index("$('provider').onchange"):page.index("$('ask').onsubmit")]
        program = """
const assert=require('node:assert/strict');
const fields={provider:{},submit:{}},$=name=>fields[name];
let chosen='openai',switching=false,accept=true;
const calls=[];
async function send(msg){calls.push(msg);return accept;}
""" + script + """
(async()=>{
 const pending=$('provider').onchange({target:{value:'alice'}});
 assert.equal(run('pending'),false);
 await pending;
 assert.equal(calls.length,1);
 assert.deepEqual(calls[0],{op:'provider',provider:'alice'});
 await run('ДжарвисGPT, Сколько дней в году?');
 assert.deepEqual(calls[1],{op:'run',text:'ДжарвисGPT, Сколько дней в году?',provider:'alice'});
 accept=false;
 await $('provider').onchange({target:{value:'openai'}});
 assert.equal(fields.provider.value,'alice');
 assert.equal(fields.submit.disabled,false);
 accept=true;
 await $('provider').onchange({target:{value:'openai'}});
 assert.equal(chosen,'openai');
})().catch(e=>{console.error(e);process.exitCode=1});
"""
        subprocess.run(["node", "-e", program], check=True)

    def test_no_forwarding(self):
        code = (SRC / "alice.h").read_text()
        self.assertNotIn("OPENAI_API_KEY", code)
        self.assertNotIn("chat::", code)
        self.assertIn("http.noLogging=true", code)
        self.assertNotIn("ALICE_API_KEY", (SRC / "journal.h").read_text())

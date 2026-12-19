#include <cassert>
#include "commands.h"
#include "accounts.h"
#include "first_voice.h"

int main() {
    using namespace commands;
    assert(parse("ДЖАРВИС, проверка связи!").kind == Check);
    assert(parse("ДжарвисGPT: Объясни  код\n  42").text == "Объясни  код\n  42");
    assert(parse("Джарвис джи пи ти вопрос").kind == Gpt);
    assert(parse("ДжарвисCode тест").kind == Code);
    assert(parse("ДжарвисGPTинъекция").kind == Unknown);
    assert(parse("Джарвис, включи песню Кино").text == "Кино");
    assert(parse("Джарвис, включи Сбер ТВ").kind == TV);
    assert(parse("Джарвис, включи ПК").kind == Wake);
    assert(parse("Джарвис, включи Spotify artist").kind == SpotifyPlay);
    assert(parse("Джарвис, найди Spotify artist").kind == Spotify);
    assert(parse("Джарвис, стоп музыка").kind == Stop);
    assert(parse("Джарвис, включи ДжарвисGPT").kind == Music);
    assert(parse("...").kind == Unknown);
    assert(hasWake("Джарвис, проверка связи"));
    assert(hasWake("JarvisCode test") && hasWake("ДжарвисGPT вопрос"));
    assert(!hasWake("Включи Джарвис") && !hasWake("Джарвисон привет"));
    VoiceRace r;
    r.offer(2,1,1200,9600,4000);
    r.offer(4,2,1600,0,4050); // Earlier speech, delayed report, still speaking.
    assert(r.pick(4100)==-1);
    r.offer(4,2,1800,16000,4250);
    assert(r.pick(4260)==4);
    r.list[4].handled=true; // No wake word on first source.
    assert(r.pick(4330)==2);
    r.accepted(4500);
    r.offer(2,1,2000,9600,4700);
    assert(r.pick(4701)==-1);
    r.offer(6,3,1100,9600,6600);
    assert(r.pick(6610)==6);
    assert(r.pick(15000)==-1);
    VoiceRace wrap;
    wrap.offer(0,45,1500,20000,450);
    wrap.offer(1,47,1300,20000,450);
    assert(wrap.pick(451)==0);
    using namespace accounts;
    assert(direct("openid resource.invoke chatgpt.tokens.use.direct"));
    assert(!direct("openid resource.invoke other.chatgpt.tokens.use.direct"));
    assert(!direct("openid chatgpt.tokens.use.direct"));
    assert(callbackOK(4000,2000,"once","once"));
    assert(!callbackOK(302000,2000,"once","once"));
    assert(!callbackOK(4000,2000,"bad","once"));
    assert(!callbackOK(4000,2000,"",""));
    assert(!belongs("", "dynamic_agent_client"));
    assert(!belongs("old", "different"));
    assert(belongs("", "oaiapp_test"));
    assert(belongs("oaiapp_test", "oaiapp_test"));
    assert(!safeToken("token\ninvalid"));
    assert(identityOK("https://auth.openai.com","abc","abc","n","n",100,300,200));
    assert(!identityOK("https://auth.openai.com","xyz","abc","n","n",100,300,200));
    assert(!identityOK("https://auth.openai.com","abc","abc","n","n",100,300,300));
    assert(!identityOK("https://auth.openai.com","abc","abc","x","n",100,300,200));
    assert(!identityOK("https://wrong.invalid","abc","abc","n","n",100,300,200));
}

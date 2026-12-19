#include <cassert>
#include <sstream>
#include <string>
#include "alice_api.h"
#include "commands.h"

int main(){
  using alice::State;
  const char *folder="b1abcdefghijklmnopqr";
  assert(alice::folderOK(folder));
  assert(!alice::folderOK("b1abcdefghijklmnopq/"));
  assert(!alice::folderOK("missing"));
  auto intent=commands::parse("ДжарвисGPT,  Сколько дней в году?\nВключая \"високосный\".");
  assert(intent.kind==commands::Gpt);
  std::string uri=std::string("gpt://")+folder+alice::model;
  StaticJsonDocument<640> doc;
  alice::request(doc,uri.c_str(),intent.text.c_str());
  assert(!doc.overflowed() && doc["modelUri"]=="gpt://b1abcdefghijklmnopqr/aliceai-llm");
  assert(doc["completionOptions"]["stream"]==false);
  assert(doc["messages"].size()==2 && doc["messages"][1]["role"]=="user");
  std::string wire;
  serializeJson(doc,wire);
  DynamicJsonDocument copy(8192);
  assert(!deserializeJson(copy,wire));
  assert(copy["messages"][1]["text"]=="Сколько дней в году?\nВключая \"високосный\".");
  auto check=[&](const char* json,State expected,const char* want=nullptr){
    std::istringstream stream(json);
    const char* text="stale";
    assert(alice::read(stream,copy,text)==expected);
    assert(want ? (text && !strcmp(text,want)) : !text);
  };
  check(R"({"result":{"alternatives":[{"message":{"text":"365 или 366"},"status":"ALTERNATIVE_STATUS_FINAL"}]}})",State::Complete,"365 или 366");
  check(R"({"alternatives":[{"status":"ALTERNATIVE_STATUS_TRUNCATED_FINAL","message":{"text":"ответ"}}]})",State::Truncated,"ответ");
  check(R"({"alternatives":[{"status":"ALTERNATIVE_STATUS_CONTENT_FILTER","message":{"text":"hidden"}}]})",State::Filtered);
  check(R"({"result":{"alternatives":[{"status":"ALTERNATIVE_STATUS_PARTIAL","message":{"text":"fragment"}}]}})",State::Invalid);
  check(R"({"error":{"message":"internal"}})",State::Invalid);
  check(R"({"result":{"alternatives":[]}})",State::Invalid);
  check("{",State::Invalid);
}

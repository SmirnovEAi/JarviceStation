#include <cassert>
#include "commands.h"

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
    assert(parse("Джарвис, включи Spotify artist").kind == Spotify);
    assert(parse("Джарвис, стоп музыка").kind == Stop);
    assert(parse("Джарвис, включи ДжарвисGPT").kind == Music);
    assert(parse("...").kind == Unknown);
}

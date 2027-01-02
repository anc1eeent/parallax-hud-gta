#include "doctest/doctest.h"

#include <string>

#include "games/sa/Letters.h"

using namespace parallax::sa::localization;

namespace
{
    std::string Russian(std::string_view text)
    {
        return Decode(text, Letters::SanLtd);
    }
}

TEST_CASE("the letters of a translation are recognized by the name of Los Santos")
{
    CHECK(RecognizeLetters("Los Santos") == Letters::Game);
    CHECK(RecognizeLetters("") == Letters::Game);
    CHECK(RecognizeLetters("\x87oc-Ca\xAE\xA6oc") == Letters::SanLtd);
    CHECK(RecognizeLetters("\xCB\xEE\xF1-\xD1\xE0\xED\xF2\xEE\xF1") == Letters::Unknown); // Windows-1251
}

TEST_CASE("the game's own texts keep their accents")
{
    CHECK(Decode("Glen Park", Letters::Game) == "Glen Park");
    CHECK(Decode("Espa\xAEol", Letters::Game) == "Español");
    CHECK(Decode("\x87t\x9E", Letters::Unknown) == "Été");
    CHECK(Decode("a\x01\xFF", Letters::Game) == "a??");
}

TEST_CASE("Russian names are read letter by letter")
{
    CHECK(Russian("\x82\x9E"
                  "e\xAE \x8C"
                  "apk") == "Глен Парк");
    CHECK(Russian("\x87"
                  "ac-Ko\x9E\x9C\xAE"
                  "ac") == "Лас-Колинас");
    CHECK(Russian("A\x9D\x9A\x9E\xA2y\x9A") == "Айдлвуд");
    CHECK(Russian("\x8E\xA6"
                  "a\xAE\xA8, \x8D\xA6o\x97\xA8") == "Штаны, Чтобы");
}

TEST_CASE("only Russian words become Cyrillic")
{
    // A word of nothing but letters that look the same in both alphabets.
    CHECK(Russian("Kopo\xAE"
                  "a, coyc") == "Корона, соус");
    CHECK(Russian("\x82py\x9F SMG, 24/7") == "Груз SMG, 24/7");
    CHECK(Russian("Zip") == "Zip");
    CHECK(Russian("Pay 'n' Spray") == "Pay 'n' Spray");
    CHECK(Russian("Cop Wheels") == "Cop Wheels");
}

TEST_CASE("capitals exist for every letter that the texts have")
{
    CHECK(Upper("Los Santos") == "LOS SANTOS");
    CHECK(Upper("été, ñ ÷ ß") == "ÉTÉ, Ñ ÷ ß");
    CHECK(Upper("абвгдежзийклмнопрстуфхцчшщъыьэюяё") == "АБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯЁ");
    CHECK(Upper("ґанок, їжак, єнот, і") == "ҐАНОК, ЇЖАК, ЄНОТ, І");
    CHECK(Upper("Ґ → й") == "Ґ → Й");
    CHECK(Upper("não, ações, você, às") == "NÃO, AÇÕES, VOCÊ, ÀS");
}

TEST_CASE("Turkish letters are read from the places of accented ones")
{
    CHECK(Decode("Glen Park", Letters::Turkish) == "Glen Park");
    CHECK(Decode("\x81"
                 "ehir, \x8Bstanbul, k\xA1z",
                 Letters::Turkish) == "Şehir, İstanbul, kız");
    CHECK(Decode("\xDD\xFE, da\xF0", Letters::Turkish) == "İş, dağ"); // Windows-1254
    CHECK(Decode("a\x01\xFF", Letters::Turkish) == "a??");
}

TEST_CASE("Turkish has a capital of its own for each i")
{
    CHECK(Upper("iniş pisti, ılık dağ", Alphabet::Turkish) == "İNİŞ PİSTİ, ILIK DAĞ");
    CHECK(Upper("çöğüş ı") == "ÇÖĞÜŞ I");
    CHECK(Upper("mini") == "MINI");
}

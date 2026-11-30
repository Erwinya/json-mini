#include "json_mini.hpp"

#include <iostream>
#include <string>

namespace {

int fails = 0;

void expect(bool cond, const std::string &msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << '\n';
        ++fails;
    }
}

void expect_parse_error(const std::string &text, const std::string &msg) {
    try {
        jsonmini::parse(text);
        expect(false, msg);
    } catch (const jsonmini::ParseError &) {
        // Expected.
    }
}

}  // namespace

int main() {
    {
        auto v = jsonmini::parse(R"({"a":[1,true,null],"s":"hi"})");
        expect(v.type() == jsonmini::Type::Object, "object root");
        expect(v.as_object().at("a").as_array().size() == 3, "array size");
        expect(v.as_object().at("s").as_string() == "hi", "string value");
    }
    {
        auto v = jsonmini::parse(R"("\u0041\n\t")");
        expect(v.as_string() == "A\n\t", "unicode and escapes");
    }
    {
        auto v = jsonmini::parse(R"("\uD83D\uDE00")");
        expect(v.as_string().size() == 4, "surrogate pair to utf8");
    }
    {
        auto v = jsonmini::parse(std::string("\"\xE2\x82\xAC\""));
        expect(v.as_string() == std::string("\xE2\x82\xAC"), "valid UTF-8 accepted");
    }
    expect_parse_error(std::string("\"\x80\""), "lone UTF-8 continuation rejected");
    expect_parse_error(std::string("\"\xC0\xAF\""), "overlong UTF-8 rejected");
    expect_parse_error(std::string("\"\xE2\x82\""), "truncated UTF-8 rejected");
    expect_parse_error(std::string("\"\xE2\x28\xA1\""), "invalid UTF-8 continuation rejected");
    expect_parse_error(std::string("\"\xED\xA0\x80\""), "UTF-8 surrogate rejected");
    expect_parse_error(std::string("\"\xF4\x90\x80\x80\""), "UTF-8 above U+10FFFF rejected");
    expect_parse_error(R"("\uD800")", "unpaired high surrogate rejected");
    expect_parse_error(R"("\uDC00")", "unpaired low surrogate rejected");
    {
        bool threw = false;
        try {
            jsonmini::parse("{\n\"a\":1,\n\"a\":2\n}");
        } catch (const jsonmini::ParseError &) {
            threw = true;
        }
        expect(threw, "duplicate keys rejected");
    }
    {
        auto v = jsonmini::parse("{\t\"a\":1\n}");
        expect(v.as_object().at("a").as_number() == 1.0, "tab/newline whitespace allowed");
    }
    {
        bool threw = false;
        try {
            jsonmini::parse("true\v");
        } catch (const jsonmini::ParseError &) {
            threw = true;
        }
        expect(threw, "vertical tab is not JSON whitespace");
    }
    {
        auto v = jsonmini::parse("1.25");
        expect(v.stringify() == "1.25", "number stringify");
    }
    expect_parse_error("01", "leading zero rejected");
    expect_parse_error("1.", "missing fraction digits rejected");
    expect_parse_error("1e+", "missing exponent digits rejected");
    expect_parse_error("[1,]", "trailing array comma rejected");
    expect_parse_error(R"({"a":1,})", "trailing object comma rejected");
    expect_parse_error("\"line\nbreak\"", "raw newline in string rejected");
    expect_parse_error(R"("\x")", "unknown escape rejected");
    {
        auto v = jsonmini::parse(
            R"({"foo":["bar","baz"],"":0,"a/b":1,"m~n":2,"01":3})");
        expect(v.find_pointer("") == &v, "empty pointer selects root");
        expect(v.find_pointer("/foo/0")->as_string() == "bar", "array pointer");
        expect(v.find_pointer("/")->as_number() == 0.0, "empty object key pointer");
        expect(v.find_pointer("/a~1b")->as_number() == 1.0, "slash escape");
        expect(v.find_pointer("/m~0n")->as_number() == 2.0, "tilde escape");
        expect(v.find_pointer("/01")->as_number() == 3.0, "object numeric key");
        expect(v.find_pointer("/foo/2") == nullptr, "array bounds checked");
        expect(v.find_pointer("/foo/01") == nullptr, "array leading zero rejected");
        expect(v.find_pointer("/foo/-") == nullptr, "append token is not lookup");
        expect(v.find_pointer("foo") == nullptr, "pointer must start with slash");
        expect(v.find_pointer("/bad~2escape") == nullptr, "invalid pointer escape");
        expect(v.find_pointer("/foo/0/more") == nullptr, "cannot traverse scalar");
    }
    {
        auto v = jsonmini::parse(R"({"value":1})");
        auto *selected = v.find_pointer("/value");
        expect(selected != nullptr, "mutable pointer lookup");
        *selected = jsonmini::Value(2.0);
        expect(v.as_object().at("value").as_number() == 2.0, "mutable pointer result");
    }
    {
        bool threw = false;
        try {
            jsonmini::parse("[1,");
        } catch (const jsonmini::ParseError &ex) {
            threw = true;
            expect(ex.line() >= 1, "error has line");
        }
        expect(threw, "truncated array errors");
    }

    if (fails) {
        std::cerr << fails << " assertion(s) failed\n";
        return 1;
    }
    std::cout << "test_json_mini: ok\n";
    return 0;
}

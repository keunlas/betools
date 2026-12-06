#include <cassert>
#include <cstdlib>
#include <string>
#include <vector>

#include "betools/base62.hpp"

namespace {

using betools::base::base62::decode;
using betools::base::base62::encode;

struct EncodingCase {
  std::string input;
  std::string encoded;
};

// 基础文本、单字符边界、字符集完整输入和字符集之外的可见字符。
const std::vector<EncodingCase> basic_cases{
    {"a", "1Z"},
    {"z", "1y"},
    {"A", "13"},
    {"Z", "1S"},
    {"0", "m"},
    {"9", "v"},
    {" ", "W"},
    {"\n", "A"},

    {"abc", "QmIN"},
    {"ABC", "Hwah"},
    {"123", "DWjr"},
    {"a0A", "QixN"},
    {"HelloWorld", "1hy1KViib6m9Su"},
    {"hello world", "AAwf93rvy4aWQVw"},
    {"hello\nworld", "AAwf93rp6CvsAaa"},

    // 文本以 '0' 开头，确保不会被误认为二进制前导零字节。
    {"00", "3Cy"},
    {"0123", "siViF"},

    // 输入恰好覆盖 Base62 字符集的全部 62 个字符。
    {"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz",
     "egpITfzo2nkWSO7DzENPbWHg93CfDr02YzpBtIsaAZ4qdickKV0iREaDTvvHrL40QYJrR7eeu"
     "LhMq1p8ClO"},

    // 输入包含 Base62 字符集之外的符号，验证编码按原始字节处理。
    {"!@#$%^&*()_+-=[]{}|;':\",./<>?",
     "6wYCD0nFVwSuk17EjWM0JawSax9f8orqcAo1xCJ"},
};

// 包含不可打印字节、非法 UTF-8 字节以及需要保留的前导零字节。
const std::vector<EncodingCase> binary_cases{
    {std::string("\x00", 1), "0"},
    {std::string("\x01", 1), "1"},
    {std::string("\xFF", 1), "47"},

    {std::string("\x00=a", 3), "045R"},
    {std::string("\x00\x00=abc", 6), "0017gu27"},
    {std::string("\x00\x00\x00", 3), "000"},

    {std::string("\xFF\xFF\xFF", 3), "18OWF"},
    {std::string("\xDE\xAD\xBE\xEF", 4), "44pZgF"},
    {std::string("\x00\x01\x02\x03\x04\x05\x06\x07"
                 "\x08\x09\x0A\x0B\x0C\x0D\x0E\x0F",
                 16),
     "0SYW7RiJxkEgOGusQGwp"},
};

// 非 ASCII 可见文本，验证 UTF-8 字节序列按二进制数据参与编码。
const std::vector<EncodingCase> utf8_cases{
    {"é", "D1t"},
    {"你好", "19PqtKE1t"},
    {"😀", "4PCnnk"},
};

// 较长及重复输入，覆盖多字节大整数编码路径。
const std::vector<EncodingCase> long_cases{
    {"1234567890", "1A0afZkibIAR2O"},
    {"aAzZ09!@", "8Lgn7en1Y1o"},
    {"The quick brown fox jumps over the lazy dog",
     "83UM8dOjD4xrzASgmqLOXTgTagvV1jPegUJ39mcYnwHwTlzpdfKXvpp4RL"},
    {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
     "8BWtzHA6YAk5ZyfHhsv2yjpmxQa0Tzw4HYNqm6FPBKoPqMpk14mIpV"},
    {"abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz0123456789"
     "abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz0123456789"
     "abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz0123456789"
     "abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz0123456789",
     "JVMqdjcSwq7ctEkXJGmOgfaR4pIDjzx5OOrNLbKKM6HQJhHQxmhTF77x4VgBQpm7B3zYlPuU6"
     "xk0MtP86kE5SARG1yvCs17hauH3mjxPxLTN3wKIDZKafqbo7Av635KIm1H2rbdEWk8mfgf2Zh"
     "bezVNAEuz9ICxhVRS3aEx0ysYoQaIsA10mEsZBvQXtS1p9zRKzpNB0mPAb9FET9Qew3mSH0hf"
     "BG2BGdFU8Uwe2SEiolXdXPfvRfiAy6kp4fxmh3jTMgEmhLdvO8opX3zvRSfFHU7RybK6gRZZE"
     "GivpN3MZ8Gg14ixGEW4GZgQi5Cjh0mIavEnE1ibcdZOowlLwM5H5aJMQ3OJyJOKSQgBTQEMzC"
     "2RpJuJVo0n2hIeglTFXbhp"},
};

// 逐条验证 Base62 向量：
// encode 必须生成预期字符串，decode 必须从预期字符串还原原始字节。
void expect_encode_decode_cases(const std::vector<EncodingCase>& cases) {
  for (const auto& test_case : cases) {
    assert(encode(test_case.input) == test_case.encoded);
    assert(decode(test_case.encoded) == test_case.input);
  }
}

// 验证空输入是编解码的固定点，且不会产生额外字符。
void test_empty_input() {
  assert(encode("") == "");
  assert(decode("") == "");
}

// 使用基础文本向量验证单字符、常见组合、完整字符集和特殊符号的编解码。
void test_basic_vectors() { expect_encode_decode_cases(basic_cases); }

// 使用二进制向量验证不可打印字节、前导零保留以及大端序整数转换。
void test_binary_vectors() { expect_encode_decode_cases(binary_cases); }

// 使用 UTF-8 向量验证多字节文本按原始字节编码，并能完整还原。
void test_utf8_vectors() { expect_encode_decode_cases(utf8_cases); }

// 使用长输入向量验证多字节大整数循环和较长输出不会丢失数据。
void test_long_vectors() { expect_encode_decode_cases(long_cases); }

// 验证 Base62 字母表之外的字符会导致解码失败并返回空字符串，
// 同时覆盖非法字符出现在合法数字之后的情况。
void test_invalid_encoded_input() {
  assert(decode("+") == "");
  assert(decode("0+") == "");
  assert(decode("abc$") == "");
}

}  // namespace

int main() {
  // 依次执行所有独立测试场景；任一 assert 失败都会终止测试。
  test_empty_input();
  test_basic_vectors();
  test_binary_vectors();
  test_utf8_vectors();
  test_long_vectors();
  test_invalid_encoded_input();
  return EXIT_SUCCESS;
}

#include <cassert>
#include <cstdlib>
#include <string>
#include <vector>

#include "betools/base64.hpp"

namespace {

using StandardBase64 = betools::base::alphabet::base64;
using UrlSafeBase64 = betools::base::alphabet::base64url;
using betools::base::base64::decode;
using betools::base::base64::encode;
using betools::base::base64::pad;
using betools::base::base64::trim;

// 每条测试输入只维护一份，并同时列出两种字符集的期望编码结果。
struct EncodingCase {
  std::string input;
  std::string base64;
  std::string base64url;
};

const std::vector<EncodingCase> encoding_cases{
    // 基本边界
    {"", "", ""},

    // 单个字符
    {"a", "YQ==", "YQ%3d%3d"},
    {"z", "eg==", "eg%3d%3d"},
    {"A", "QQ==", "QQ%3d%3d"},
    {"Z", "Wg==", "Wg%3d%3d"},
    {"0", "MA==", "MA%3d%3d"},
    {"9", "OQ==", "OQ%3d%3d"},
    {" ", "IA==", "IA%3d%3d"},
    {"\n", "Cg==", "Cg%3d%3d"},

    // 两个字符
    {"ab", "YWI=", "YWI%3d"},
    {"AB", "QUI=", "QUI%3d"},
    {"12", "MTI=", "MTI%3d"},
    {"a0", "YTA=", "YTA%3d"},

    // 三个字符
    {"abc", "YWJj", "YWJj"},
    {"ABC", "QUJD", "QUJD"},
    {"123", "MTIz", "MTIz"},
    {"a0A", "YTBB", "YTBB"},

    // RFC 4648 标准测试向量
    {"f", "Zg==", "Zg%3d%3d"},
    {"fo", "Zm8=", "Zm8%3d"},
    {"foo", "Zm9v", "Zm9v"},
    {"foob", "Zm9vYg==", "Zm9vYg%3d%3d"},
    {"fooba", "Zm9vYmE=", "Zm9vYmE%3d"},
    {"foobar", "Zm9vYmFy", "Zm9vYmFy"},

    // 常见文本
    {"HelloWorld", "SGVsbG9Xb3JsZA==", "SGVsbG9Xb3JsZA%3d%3d"},
    {"hello world", "aGVsbG8gd29ybGQ=", "aGVsbG8gd29ybGQ%3d"},
    {"hello\nworld", "aGVsbG8Kd29ybGQ=", "aGVsbG8Kd29ybGQ%3d"},

    // 包含 Base64 字符集之外的符号
    {"!@#$%^&*()_+-=[]{}|;':\",./<>?",
     "IUAjJCVeJiooKV8rLT1bXXt9fDsnOiIsLi88Pj8=",
     "IUAjJCVeJiooKV8rLT1bXXt9fDsnOiIsLi88Pj8%3d"},

    // 二进制数据
    {std::string("\x00", 1), "AA==", "AA%3d%3d"},
    {std::string("\x01", 1), "AQ==", "AQ%3d%3d"},
    {std::string("\xFF", 1), "/w==", "_w%3d%3d"},
    {std::string("\x00\x00", 2), "AAA=", "AAA%3d"},
    {std::string("\xFF\xFF", 2), "//8=", "__8%3d"},
    {std::string("\x00\x00\x00", 3), "AAAA", "AAAA"},
    {std::string("\xFF\xFF\xFF", 3), "////", "____"},
    {std::string("\x00=a", 3), "AD1h", "AD1h"},
    {std::string("\x00\x00=abc", 6), "AAA9YWJj", "AAA9YWJj"},
    {std::string("\xDE\xAD\xBE\xEF", 4), "3q2+7w==", "3q2-7w%3d%3d"},
    {std::string("\x00\x01\x02\x03\x04\x05\x06\x07"
                 "\x08\x09\x0A\x0B\x0C\x0D\x0E\x0F",
                 16),
     "AAECAwQFBgcICQoLDA0ODw==", "AAECAwQFBgcICQoLDA0ODw%3d%3d"},

    // UTF-8 文本
    {"é", "w6k=", "w6k%3d"},
    {"你好", "5L2g5aW9", "5L2g5aW9"},
    {"😀", "8J+YgA==", "8J-YgA%3d%3d"},

    // 较长输入
    {"1234567890", "MTIzNDU2Nzg5MA==", "MTIzNDU2Nzg5MA%3d%3d"},
    {"aAzZ09!@", "YUF6WjA5IUA=", "YUF6WjA5IUA%3d"},
    {"The quick brown fox jumps over the lazy dog",
     "VGhlIHF1aWNrIGJyb3duIGZveCBqdW1wcyBvdmVyIHRoZSBsYXp5IGRvZw==",
     "VGhlIHF1aWNrIGJyb3duIGZveCBqdW1wcyBvdmVyIHRoZSBsYXp5IGRvZw%3d%3d"},
    {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
     "YWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFhYQ==",
     "YWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFhYQ%3d%3d"},
};

// 验证补齐与修剪互为逆操作：
// 对数据部分调用 pad 应得到完整编码，对完整编码调用 trim 应还原数据部分。
template <typename Alphabet>
void expect_padding(const std::string& data, const std::string& padded) {
  assert(pad<Alphabet>(data) == padded);
  assert(trim<Alphabet>(padded) == data);
}

// 验证一条合法编码的填充稳定性：
// trim 后再 pad 应恢复原值，已填充值保持不变，重复调用 pad 也应保持幂等。
template <typename Alphabet>
void expect_stable_padding(const std::string& encoded) {
  const auto unpadded = trim<Alphabet>(encoded);
  const auto repadded = pad<Alphabet>(unpadded);

  assert(repadded == encoded);
  assert(pad<Alphabet>(encoded) == encoded);
  assert(pad<Alphabet>(repadded) == repadded);
}

// 使用共享测试向量验证标准 Base64：
// encode 必须产生预期编码，decode 必须从该编码还原出原始输入。
void test_base64_encode_decode() {
  for (const auto& test_case : encoding_cases) {
    assert(encode(test_case.input) == test_case.base64);
    assert(decode(test_case.base64) == test_case.input);
  }
}

// 使用共享测试向量验证 Base64URL：
// 检查 URL-safe 字符替换和 "%3d" 填充，并验证编码结果可以正确解码。
void test_base64url_encode_decode() {
  for (const auto& test_case : encoding_cases) {
    assert(encode<UrlSafeBase64>(test_case.input) == test_case.base64url);
    assert(decode<UrlSafeBase64>(test_case.base64url) == test_case.input);
  }
}

// 用少量典型输入集中验证填充规则：
// 检查不同余数对应的填充数量、非法已有填充的归一化，以及重复填充的截断行为。
void test_padding() {
  expect_padding<StandardBase64>("", "");
  expect_padding<StandardBase64>("YQ", "YQ==");
  expect_padding<StandardBase64>("YWI", "YWI=");
  expect_padding<StandardBase64>("YWJj", "YWJj");
  expect_padding<StandardBase64>("Y", "Y===");

  expect_padding<UrlSafeBase64>("", "");
  expect_padding<UrlSafeBase64>("YQ", "YQ%3d%3d");
  expect_padding<UrlSafeBase64>("YWI", "YWI%3d");
  expect_padding<UrlSafeBase64>("YWJj", "YWJj");
  expect_padding<UrlSafeBase64>("Y", "Y%3d%3d%3d");

  // 非规范的已有填充会先被移除，再按数据部分重新补全。
  assert(pad("YQ===") == "YQ==");
  assert(pad<UrlSafeBase64>("AQ%3d") == "AQ%3d%3d");
  assert(pad<UrlSafeBase64>("YQ%3D%3D") == "YQ%3d%3d");
  assert(pad<UrlSafeBase64>("YWI%3D") == "YWI%3d");
  assert(pad<UrlSafeBase64>("YSB2YT8%3d") == "YSB2YT8%3d");
  assert(pad<UrlSafeBase64>("YSB2YT8%3D") == "YSB2YT8%3d");

  // pad 会从最早的填充位置截断，避免重复追加填充。
  assert(pad("YQ==YQ==") == pad(trim("YQ==YQ==")));
}

// 对共享测试向量中的每条合法编码执行填充往返：
// trim 后重新 pad 必须恢复原编码，并验证对已填充结果再次调用 pad 不会产生变化。
void test_padding_round_trip() {
  for (const auto& test_case : encoding_cases) {
    if (test_case.base64.empty()) continue;

    expect_stable_padding<StandardBase64>(test_case.base64);
    expect_stable_padding<UrlSafeBase64>(test_case.base64url);
  }
}

// 验证 Base64URL 接受不同大小写的填充表示：
// "%3D"、"%3d" 及混用形式都应正确解码或修剪，非法填充则应导致解码失败。
void test_base64url_fill_variants() {
  // "%3D" 与 "%3d" 都是合法填充，且可以混用。
  assert(decode<UrlSafeBase64>("YQ%3D%3D") == "a");
  assert(decode<UrlSafeBase64>("YQ%3d%3D") == "a");
  assert(decode<UrlSafeBase64>("YQ%3D%3d") == "a");
  assert(decode<UrlSafeBase64>("YWI%3D") == "ab");

  assert(trim<UrlSafeBase64>("YQ%3D%3D") == "YQ");
  assert(trim<UrlSafeBase64>("YQ%3d%3D") == "YQ");

  // 填充部分混入非法字符时解码失败。
  assert(decode<UrlSafeBase64>("YQ%3Dx") == "");
}

}  // namespace

int main() {
  // 依次执行所有独立测试场景；任一 assert 失败都会终止测试。
  test_base64_encode_decode();
  test_base64url_encode_decode();
  test_padding();
  test_padding_round_trip();
  test_base64url_fill_variants();
  return EXIT_SUCCESS;
}

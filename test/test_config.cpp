#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "betools/config.hpp"

namespace {

void test_failure(const char* expression, const char* file, int line) {
  std::cerr << file << ':' << line << ": expectation failed: " << expression
            << '\n';
  std::abort();
}

// 不依赖 assert，确保 Release/NDEBUG 构建时测试断言仍然有效。
#define EXPECT_TRUE(condition)                      \
  do {                                              \
    if (!(condition)) {                             \
      test_failure(#condition, __FILE__, __LINE__); \
    }                                               \
  } while (false)

// 执行 callable，并验证它抛出的异常类型与 Exception 完全匹配。
// 未抛出异常或抛出了其他类型时，测试失败。
template <typename Exception, typename Callable>
void expect_throws(const Callable& callable) {
  try {
    callable();
  } catch (const Exception&) {
    return;
  } catch (...) {
    EXPECT_TRUE(false);
  }
  EXPECT_TRUE(false);
}

// 自定义类型示例，用于验证 GetAs 的流提取回退路径。
struct Version {
  int major;
  int minor;
};

std::istream& operator>>(std::istream& input, Version& version) {
  char separator = '\0';
  if (!(input >> version.major >> separator >> version.minor) ||
      separator != '.') {
    input.setstate(std::ios::failbit);
  }
  return input;
}

struct BoolCase {
  const char* value;
  bool expected;
};

const std::vector<BoolCase> bool_cases{
    {"1", true},         {"true", true},      {"TRUE", true},
    {"True", true},      {"TrUe", true},      {"yes", true},
    {"YES", true},       {"Yes", true},       {"on", true},
    {"ON", true},        {"On", true},        {"y", true},
    {"Y", true},         {"enable", true},    {"ENABLE", true},
    {"Enable", true},    {"enabled", true},   {"ENABLED", true},
    {"Enabled", true},   {"0", false},        {"false", false},
    {"FALSE", false},    {"False", false},    {"FaLsE", false},
    {"no", false},       {"NO", false},       {"No", false},
    {"off", false},      {"OFF", false},      {"Off", false},
    {"n", false},        {"N", false},        {"disable", false},
    {"DISABLE", false},  {"Disable", false},  {"disabled", false},
    {"DISABLED", false}, {"Disabled", false}, {"ignore", false},
    {"IGNORE", false},   {"Ignore", false},   {"notfound", false},
    {"NOTFOUND", false}, {"NotFound", false},
};

// 生成当前测试进程内唯一的临时配置文件名。
std::string make_test_file_path() {
  static unsigned int file_index = 0;
  std::ostringstream name;
  name << "betools_config_test_" << ++file_index << ".conf";
  return name.str();
}

// 创建测试期间使用的配置文件，并在析构时自动删除。
class TemporaryConfigFile {
 public:
  explicit TemporaryConfigFile(const std::string& content)
      : path_(make_test_file_path()) {
    std::ofstream output(path_.c_str(), std::ios::binary | std::ios::trunc);
    if (!output) {
      throw std::runtime_error("failed to create temporary config file");
    }
    output << content;
    output.close();
    if (!output) {
      throw std::runtime_error("failed to write temporary config file");
    }
  }

  ~TemporaryConfigFile() {
    if (!path_.empty()) std::remove(path_.c_str());
  }

  TemporaryConfigFile(const TemporaryConfigFile&) = delete;
  TemporaryConfigFile& operator=(const TemporaryConfigFile&) = delete;

  const std::string& path() const { return path_; }

 private:
  std::string path_;
};

// 验证空行、注释、trim、首个等号分割、重复 key、CRLF 和无等号配置等解析规则。
void test_parse_rules() {
  betools::Config cfg(
      "# full-line comment\n"
      "   # indented comment\n"
      "\n"
      " \t \n"
      "auto_reload\n"
      "  padded.key  =  padded value  \n"
      "server.port = 8080\n"
      "token = value=with=equals\n"
      "inline = value # trailing comment\n"
      "no_space_comment = value#comment\n"
      "duplicate = first\n"
      "duplicate = last\n"
      "empty_value =\n"
      "windows = line\r\n",
      betools::Config::PARSE_FROM_STRING);

  EXPECT_TRUE(cfg.GetValue("auto_reload") == "");
  EXPECT_TRUE(cfg.GetValue("padded.key") == "padded value");
  EXPECT_TRUE(cfg.GetValue("server.port") == "8080");
  EXPECT_TRUE(cfg.GetValue("token") == "value=with=equals");
  EXPECT_TRUE(cfg.GetValue("inline") == "value");
  EXPECT_TRUE(cfg.GetValue("no_space_comment") == "value");
  EXPECT_TRUE(cfg.GetValue("duplicate") == "last");
  EXPECT_TRUE(cfg.GetValue("empty_value") == "");
  EXPECT_TRUE(cfg.GetValue("windows") == "line");
  EXPECT_TRUE(cfg.GetValue("missing") == "");
}

// 验证空配置和仅包含注释的配置不会产生可查询的配置项。
void test_empty_and_comment_only_config() {
  betools::Config empty("", betools::Config::PARSE_FROM_STRING);
  EXPECT_TRUE(empty.GetValue("anything") == "");
  EXPECT_TRUE(empty.GetValues("anything").empty());

  betools::Config comments(
      "# only comments\n"
      "   # indented comment\n"
      "\n"
      " \t \n",
      betools::Config::PARSE_FROM_STRING);
  EXPECT_TRUE(comments.GetValue("anything") == "");
  EXPECT_TRUE(comments.GetValues("anything").empty());
}

// 验证 GetValues 的默认/自定义分隔符、元素 trim、空元素和缺失 key 行为。
void test_get_values() {
  betools::Config cfg(
      "plugins = auth | log | metrics\n"
      "by_comma = alpha, beta ,gamma\n"
      "empty = |b\n"
      "single = one\n"
      "empty_value =\n",
      betools::Config::PARSE_FROM_STRING);

  const std::vector<std::string> plugins{"auth", "log", "metrics"};
  const std::vector<std::string> by_comma{"alpha", "beta", "gamma"};
  const std::vector<std::string> empty{"", "b"};
  const std::vector<std::string> single{"one"};
  const std::vector<std::string> empty_value{""};

  EXPECT_TRUE(cfg.GetValues("plugins") == plugins);
  EXPECT_TRUE(cfg.GetValues("plugins", ',') ==
              std::vector<std::string>{"auth | log | metrics"});
  EXPECT_TRUE(cfg.GetValues("by_comma", ',') == by_comma);
  EXPECT_TRUE(cfg.GetValues("empty") == empty);
  EXPECT_TRUE(cfg.GetValues("single") == single);
  EXPECT_TRUE(cfg.GetValues("empty_value") == empty_value);
  EXPECT_TRUE(cfg.GetValues("missing").empty());
}

// 将整数写成配置值，再验证 GetAs 能转换回相同类型和数值。
// 使用 numeric_limits 生成边界值，避免测试假设 long 的位宽。
template <typename Integer>
void expect_integer_conversion(Integer value) {
  betools::Config cfg("value=" + std::to_string(value),
                      betools::Config::PARSE_FROM_STRING);
  EXPECT_TRUE(cfg.GetAs<Integer>("value") == value);
}

// 验证有符号、无符号和不同宽度整数的最大值、最小值及零值。
void test_integer_conversions() {
  expect_integer_conversion(std::numeric_limits<short>::min());
  expect_integer_conversion(std::numeric_limits<short>::max());
  expect_integer_conversion(std::numeric_limits<int>::min());
  expect_integer_conversion(std::numeric_limits<int>::max());
  expect_integer_conversion(std::numeric_limits<long>::min());
  expect_integer_conversion(std::numeric_limits<long>::max());
  expect_integer_conversion(std::numeric_limits<long long>::min());
  expect_integer_conversion(std::numeric_limits<long long>::max());

  expect_integer_conversion(0U);
  expect_integer_conversion(std::numeric_limits<unsigned short>::max());
  expect_integer_conversion(std::numeric_limits<unsigned int>::max());
  expect_integer_conversion(std::numeric_limits<unsigned long>::max());
  expect_integer_conversion(std::numeric_limits<unsigned long long>::max());
}

// 浮点值允许机器精度范围内的误差，避免依赖脆弱的精确相等比较。
template <typename FloatingPoint>
void expect_close(FloatingPoint actual, FloatingPoint expected) {
  const auto tolerance = std::numeric_limits<FloatingPoint>::epsilon() * 16;
  EXPECT_TRUE(std::fabs(actual - expected) <= tolerance);
}

// 验证 float、double 和 long double 的正数、负数及科学计数法转换。
void test_floating_point_conversions() {
  betools::Config cfg(
      "pi = 3.14\n"
      "negative = -1.5\n"
      "e = 2.718281828\n"
      "scientific = 1.5e-3\n"
      "high_precision = 3.14159265358979323846\n",
      betools::Config::PARSE_FROM_STRING);

  expect_close(cfg.GetAs<float>("pi"), 3.14f);
  expect_close(cfg.GetAs<float>("negative"), -1.5f);
  expect_close(cfg.GetAs<double>("e"), 2.718281828);
  expect_close(cfg.GetAs<double>("scientific"), 1.5e-3);
  expect_close(cfg.GetAs<long double>("high_precision"),
               3.14159265358979323846L);
}

// 使用表驱动用例验证所有合法布尔字面量均大小写不敏感，并验证值两侧空白被 trim。
void test_boolean_conversions() {
  for (const auto& test_case : bool_cases) {
    betools::Config cfg(std::string("flag = ") + test_case.value + "  ",
                        betools::Config::PARSE_FROM_STRING);
    EXPECT_TRUE(cfg.GetAs<bool>("flag") == test_case.expected);
  }
}

// 验证字符串、char、unsigned char 和自定义类型的流提取转换。
void test_stream_conversions() {
  betools::Config cfg(
      "text = hello world\n"
      "letter = x\n"
      "code = Z\n"
      "version = 1.2\n"
      "empty =\n",
      betools::Config::PARSE_FROM_STRING);

  EXPECT_TRUE(cfg.GetAs<std::string>("text") == "hello world");
  EXPECT_TRUE(cfg.GetAs<char>("letter") == 'x');
  EXPECT_TRUE(cfg.GetAs<unsigned char>("code") ==
              static_cast<unsigned char>('Z'));

  const auto version = cfg.GetAs<Version>("version");
  EXPECT_TRUE(version.major == 1);
  EXPECT_TRUE(version.minor == 2);

  EXPECT_TRUE(cfg.GetAs<std::string>("empty") == "");
}

// 验证公开 API 的异常契约，包括异常类型、数值溢出和流转换失败。
void test_error_contracts() {
  betools::Config cfg(
      "number = not_a_number\n"
      "bad_bool = maybe\n"
      "empty_bool =\n"
      "letter =\n"
      "bad_version = 1.x\n",
      betools::Config::PARSE_FROM_STRING);

  expect_throws<std::runtime_error>(
      [&cfg] { (void)cfg.GetAs<int>("missing"); });
  expect_throws<std::invalid_argument>(
      [&cfg] { (void)cfg.GetAs<int>("number"); });
  expect_throws<std::invalid_argument>(
      [&cfg] { (void)cfg.GetAs<bool>("bad_bool"); });
  expect_throws<std::invalid_argument>(
      [&cfg] { (void)cfg.GetAs<bool>("empty_bool"); });
  expect_throws<std::invalid_argument>(
      [&cfg] { (void)cfg.GetAs<char>("letter"); });
  expect_throws<std::invalid_argument>(
      [&cfg] { (void)cfg.GetAs<Version>("bad_version"); });

  const auto overflow_value = std::to_string(
      static_cast<long long>(std::numeric_limits<int>::max()) + 1LL);
  betools::Config overflow_cfg("value=" + overflow_value,
                               betools::Config::PARSE_FROM_STRING);
  expect_throws<std::out_of_range>(
      [&overflow_cfg] { (void)overflow_cfg.GetAs<int>("value"); });
}

// 验证默认构造按文件路径解析、显式 PARSE_FROM_FILE
// 可用，以及文件不存在时抛出异常。
void test_file_construction() {
  TemporaryConfigFile file(
      "# file config\n"
      "file_key = file_value\n"
      "port = 8080\n"
      "plugins = a | b\n");

  betools::Config default_cfg(file.path());
  const std::vector<std::string> plugins{"a", "b"};
  EXPECT_TRUE(default_cfg.GetValue("file_key") == "file_value");
  EXPECT_TRUE(default_cfg.GetAs<int>("port") == 8080);
  EXPECT_TRUE(default_cfg.GetValues("plugins") == plugins);

  betools::Config explicit_cfg(file.path(), betools::Config::PARSE_FROM_FILE);
  EXPECT_TRUE(explicit_cfg.GetValue("file_key") == "file_value");

  const auto missing_path = make_test_file_path();
  std::remove(missing_path.c_str());
  expect_throws<std::runtime_error>([&missing_path] {
    betools::Config cfg(missing_path, betools::Config::PARSE_FROM_FILE);
    (void)cfg;
  });
}

// 使用一个接近真实配置文件的输入，综合验证解析、类型转换和数组取值。
void test_integration() {
  betools::Config cfg(
      "# Database\n"
      "server.host = 127.0.0.1\n"
      "server.port = 5432\n"
      "timeout = 30.5\n"
      "use_ssl = true\n"
      "debug = false\n"
      "plugins = auth | log | metrics\n"
      "empty_key\n",
      betools::Config::PARSE_FROM_STRING);

  const std::vector<std::string> plugins{"auth", "log", "metrics"};
  EXPECT_TRUE(cfg.GetValue("server.host") == "127.0.0.1");
  EXPECT_TRUE(cfg.GetAs<int>("server.port") == 5432);
  EXPECT_TRUE(cfg.GetAs<double>("timeout") == 30.5);
  EXPECT_TRUE(cfg.GetAs<bool>("use_ssl"));
  EXPECT_TRUE(!cfg.GetAs<bool>("debug"));
  EXPECT_TRUE(cfg.GetValues("plugins") == plugins);
  EXPECT_TRUE(cfg.GetValue("empty_key") == "");
}

}  // namespace

int main() {
  // 依次执行独立测试场景；任一 EXPECT_TRUE 失败都会输出位置并终止测试。
  test_parse_rules();
  test_empty_and_comment_only_config();
  test_get_values();
  test_integer_conversions();
  test_floating_point_conversions();
  test_boolean_conversions();
  test_stream_conversions();
  test_error_contracts();
  test_file_construction();
  test_integration();
  return EXIT_SUCCESS;
}

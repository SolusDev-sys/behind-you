#include "diagnostics.hpp"

#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <opencv2/dnn.hpp>

using behind_you::printDiagnostics;
using behind_you::printDnnBackends;
using Catch::Matchers::ContainsSubstring;

namespace {

using Backends = std::vector<std::pair<cv::dnn::Backend, cv::dnn::Target>>;

std::string backendsLine(const Backends& backends) {
    std::ostringstream out;
    printDnnBackends(out, backends);
    return out.str();
}

}  // namespace

TEST_CASE("printDnnBackends writes each pair as BACKEND/TARGET") {
    // Regression: the conversion from printf to std::format changed the separator to a comma,
    // while the comments and anything reading the line still expected "OPENCV/CPU".
    CHECK(backendsLine({{cv::dnn::DNN_BACKEND_OPENCV, cv::dnn::DNN_TARGET_CPU}}) ==
          "dnn backends: OPENCV/CPU\n");
    CHECK(backendsLine({{cv::dnn::DNN_BACKEND_OPENCV, cv::dnn::DNN_TARGET_CPU},
                        {cv::dnn::DNN_BACKEND_OPENCV, cv::dnn::DNN_TARGET_OPENCL}}) ==
          "dnn backends: OPENCV/CPU OPENCV/OPENCL\n");
}

TEST_CASE("printDnnBackends writes a pair it has no name for as numbers") {
    const auto backend = static_cast<cv::dnn::Backend>(12345);
    const auto target = static_cast<cv::dnn::Target>(678);
    CHECK(backendsLine({{backend, target}}) == "dnn backends: 12345/678\n");
    // One unknown half is enough: a name next to a number would read as a known pair.
    CHECK(backendsLine({{cv::dnn::DNN_BACKEND_OPENCV, target}}) ==
          std::string("dnn backends: ") +
              std::to_string(static_cast<int>(cv::dnn::DNN_BACKEND_OPENCV)) + "/678\n");
}

TEST_CASE("printDnnBackends writes the bare label when there are no backends") {
    CHECK(backendsLine({}) == "dnn backends:\n");
}

TEST_CASE("printDiagnostics lists the library versions and the backends") {
    std::ostringstream out;
    printDiagnostics(out);
    CHECK_THAT(out.str(), ContainsSubstring("opencv: 4."));
    CHECK_THAT(out.str(), ContainsSubstring("imgui: "));
    // The CPU pair exists in every build; inference runs on it.
    CHECK_THAT(out.str(), ContainsSubstring(" OPENCV/CPU"));
}

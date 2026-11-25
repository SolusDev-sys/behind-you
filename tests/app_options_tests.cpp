#include "app_options.hpp"

#include <array>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "temp_dir.hpp"

using behind_you::Options;
using behind_you::parseArguments;
using behind_you::resolveModelPath;
using behind_you::test::TempDir;
using std::filesystem::path;

namespace {

const std::string kUsage =
    "usage: behind-you [--model <path to YOLOv8 .onnx>] [--demo-notifications]\n";

// parseArguments on `args`, which leave out the program name. `err` gets what it wrote.
std::optional<Options> parse(std::vector<const char*> args, std::string& err) {
    args.insert(args.begin(), "behind-you");
    std::ostringstream out;
    std::optional<Options> options =
        parseArguments(static_cast<int>(args.size()), args.data(), out);
    err = out.str();
    return options;
}

void touch(const path& file) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file) << "x";
}

}  // namespace

TEST_CASE("parseArguments accepts no arguments and --model") {
    std::string err;
    const std::optional<Options> none = parse({}, err);
    REQUIRE(none.has_value());
    CHECK_FALSE(none->model.has_value());
    CHECK(err.empty());

    const std::optional<Options> model = parse({"--model", "some/dir/yolo.onnx"}, err);
    REQUIRE(model.has_value());
    CHECK(model->model == path("some/dir/yolo.onnx"));
    CHECK(err.empty());
}

TEST_CASE("parseArguments turns the notification demo on only when asked") {
    std::string err;
    const std::optional<Options> none = parse({}, err);
    REQUIRE(none.has_value());
    CHECK_FALSE(none->demoNotifications);

    const std::optional<Options> demo = parse({"--demo-notifications"}, err);
    REQUIRE(demo.has_value());
    CHECK(demo->demoNotifications);
    CHECK(err.empty());

    // Alongside --model, in either order.
    const std::optional<Options> both =
        parse({"--demo-notifications", "--model", "yolo.onnx"}, err);
    REQUIRE(both.has_value());
    CHECK(both->demoNotifications);
    CHECK(both->model == path("yolo.onnx"));
    CHECK(err.empty());
}

TEST_CASE("parseArguments prints the usage for anything else") {
    std::string err;
    CHECK_FALSE(parse({"--model"}, err).has_value());  // the path is missing
    CHECK(err == kUsage);
    CHECK_FALSE(parse({"--verbose"}, err).has_value());
    CHECK(err == kUsage);
    CHECK_FALSE(parse({"yolo.onnx"}, err).has_value());
    CHECK(err == kUsage);
}

TEST_CASE("resolveModelPath uses a requested model as given") {
    const std::array<path, 1> dirs = {path("unused")};
    // Not looked up anywhere: if it is missing, the message should name what was asked for.
    CHECK(resolveModelPath(path("no/such/model.onnx"), "models/default.onnx", dirs) ==
          path("no/such/model.onnx"));
}

TEST_CASE("resolveModelPath finds the default model in the first directory that has it") {
    const TempDir temp(L"behind-you-model-path-test");
    const path first = temp.path() / "first";
    const path second = temp.path() / "second";
    const std::array<path, 2> dirs = {first, second};
    const path model = "models/default.onnx";

    SECTION("in neither: where it was expected first") {
        CHECK(resolveModelPath(std::nullopt, model, dirs) == first / model);
    }
    SECTION("only in the second") {
        touch(second / model);
        CHECK(resolveModelPath(std::nullopt, model, dirs) == second / model);
    }
    SECTION("in both: the first wins") {
        touch(first / model);
        touch(second / model);
        CHECK(resolveModelPath(std::nullopt, model, dirs) == first / model);
    }
}

TEST_CASE("resolveModelPath treats an empty directory as the working directory") {
    const TempDir temp(L"behind-you-model-path-test");
    const path model = "behind-you-test-model-that-is-not-here.onnx";
    const std::array<path, 2> dirs = {path(), temp.path()};

    // Missing everywhere: the bare relative path, as the app has always reported it.
    CHECK(resolveModelPath(std::nullopt, model, dirs) == model);
    touch(temp.path() / model);
    CHECK(resolveModelPath(std::nullopt, model, dirs) == temp.path() / model);
}

TEST_CASE("resolveModelPath without directories returns the default as is") {
    CHECK(resolveModelPath(std::nullopt, "models/default.onnx", {}) ==
          path("models/default.onnx"));
}

TEST_CASE("executableDir is the folder of the running test binary") {
    const path dir = behind_you::executableDir();
    REQUIRE_FALSE(dir.empty());
    CHECK(std::filesystem::is_directory(dir));
    CHECK(std::filesystem::exists(dir / "behind-you-tests.exe"));
}

#include "blabla.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <unistd.h>

namespace blabla {
namespace {
const string starter = R"(cmake_minimum_required(VERSION 3.24)
if(NOT DEFINED BLABLA_STATE_ID)
  file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/blabla.toml" BLABLA_STATE_ID)
endif()
set(blabla_state "${CMAKE_CURRENT_SOURCE_DIR}/.blabla/states/${BLABLA_STATE_ID}")
if(NOT EXISTS "${blabla_state}/setup.cmake")
  message(FATAL_ERROR "Run blabla build to restore project dependencies.")
endif()
include("${blabla_state}/setup.cmake")
project(PROJECT_NAME_HERE LANGUAGES C CXX)

file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
add_executable(${PROJECT_NAME} ${sources})
target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_17)
include("${blabla_state}/dependencies.cmake")
)";

string project_name(string name) {
    return checked(name, "[a-zA-Z][a-zA-Z0-9_-]*", "project name");
}
string literal(const fs::path& path) {
    string eq;
    while (path.string().find("]" + eq + "]") != string::npos) eq += '=';
    return "[" + eq + "[" + path.string() + "]" + eq + "]";
}
fs::path vcpkg(const string& baseline) {
    if (auto override = env("VCPKG_ROOT"); !override.empty()) {
        auto root = fs::absolute(override);
        if (!fs::exists(root / "vcpkg") || capture({"git", "-C", root, "rev-parse", "HEAD"}) != baseline)
            throw Error("VCPKG_ROOT must be bootstrapped at " + baseline + ". Unset it for automatic setup.");
        return root;
    }
    auto root = cache_dir() / "vcpkg" / baseline;
    Lock lock(root.string() + ".lock");
    if (!fs::exists(root / "vcpkg")) {
        fs::create_directories(root);
        run({"git", "init", "--quiet", root});
        run({"git", "-C", root, "fetch", "--depth=1", "--no-tags",
             "https://github.com/microsoft/vcpkg.git", baseline});
        run({"git", "-C", root, "checkout", "--quiet", "--detach", baseline});
        run({root / "bootstrap-vcpkg.sh", "-disableMetrics"});
    }
    return root;
}

fs::path archive(const Recipe& r) {
    auto path = cache_dir() / "archives" / r.sha256;
    Lock lock(path.string() + ".lock");
    if (!fs::is_regular_file(path)) {
        auto temp = path.string() + ".part";
        run({"curl", "--fail", "--silent", "--show-error", "--location", "--proto", "=https",
             "--proto-redir", "=https", "--retry", "2", "--output", temp, r.url});
        if (capture({"cmake", "-E", "sha256sum", temp}).substr(0, 64) != r.sha256)
            throw Error("Archive checksum mismatch for " + r.name);
        fs::rename(temp, path);
    }
    return path;
}
void generate(const fs::path& state, const std::vector<Recipe>& recipes) {
    std::ostringstream setup, dependencies;
    std::set<string> ports;
    string baseline;
    Args link;
    for (auto& r : recipes) {
        auto id = "blabla_" + hash(r.name).substr(0, 20);
        if (r.kind == "vcpkg") {
            if (!baseline.empty() && baseline != r.baseline) throw Error("Incompatible vcpkg baselines");
            baseline = r.baseline;
            ports.insert(r.port);
            dependencies << "find_package(" << r.find << " CONFIG REQUIRED)\n";
        } else if (r.kind == "source") {
            dependencies << "include(FetchContent)\nFetchContent_Declare(" << id
                << " URL " << literal(archive(r)) << " URL_HASH SHA256=" << r.sha256;
            if (!r.subdir.empty()) dependencies << " SOURCE_SUBDIR " << r.subdir;
            dependencies << ")\nFetchContent_MakeAvailable(" << id << ")\n";
        } else {
            dependencies << R"(execute_process(COMMAND xcrun --sdk macosx --show-sdk-path OUTPUT_VARIABLE sdk OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
)" << "find_path(" << id << "_inc NAMES " << r.header << R"( PATHS "${sdk}/usr/include" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
)" << "find_library(" << id << "_lib NAMES " << r.library << R"( PATHS "${sdk}/usr/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
)" << "target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE \"${" << id << "_inc}\")\n";
            link.push_back("\"${" + id + "_lib}\"");
        }
        for (auto& target : r.targets) {
            dependencies << "if(NOT TARGET " << target << ")\n  message(FATAL_ERROR \""
                         << r.name << " did not provide target " << target << "\")\nendif()\n";
        }
    }
    // Link dependent static archives before the archives that provide their symbols.
    for (auto it = recipes.rbegin(); it != recipes.rend(); ++it)
        link.insert(link.end(), it->targets.begin(), it->targets.end());
    if (!link.empty()) {
        dependencies << "target_link_libraries(${PROJECT_NAME} PRIVATE";
        for (auto& item : link) dependencies << " " << item;
        dependencies << ")\n";
    }
    if (!ports.empty()) {
        setup << "set(CMAKE_TOOLCHAIN_FILE " << literal(vcpkg(baseline) / "scripts/buildsystems/vcpkg.cmake") << ")\n"
              << R"(set(VCPKG_MANIFEST_DIR "${CMAKE_CURRENT_LIST_DIR}" CACHE PATH "" FORCE)
)";
        string json = "{\"builtin-baseline\":\"" + baseline + "\",\"dependencies\":[";
        for (auto it = ports.begin(); it != ports.end(); ++it) {
            if (it != ports.begin()) json += ",";
            json += "\"" + *it + "\"";
        }
        save(state / "vcpkg.json", json + "]}\n");
    }
    save(state / "setup.cmake", setup.str());
    save(state / "dependencies.cmake", dependencies.str());
}
fs::path root_dir() {
    auto root = fs::current_path();
    while (!fs::is_regular_file(root / "blabla.toml")) {
        if (root == root.root_path()) throw Error("No blabla.toml found. Start with blabla init <name>.");
        root = root.parent_path();
    }
    return root;
}
}

void init(const string& name) {
    auto root = fs::current_path() / project_name(name);
    if (!fs::create_directory(root)) throw Error("Directory already exists: " + root.string());
    toml::table manifest{{"project", toml::table{{"name", name}}}, {"dependencies", toml::table{}}};
    auto data = format(manifest);
    string cmake = starter;
    cmake.replace(cmake.find("PROJECT_NAME_HERE"), string("PROJECT_NAME_HERE").size(), name);
    save(root / "CMakeLists.txt", cmake);
    save(root / "blabla.toml", data);
    save(root / ".gitignore", ".blabla/\nbuild/\n.DS_Store\n");
    save(root / "src/main.cpp", "#include <iostream>\n\nint main() {\n    std::cout << \"Hello from " + name + "!\\n\";\n}\n");
    generate(root / ".blabla/states" / hash(data), {});
    std::cout << "Created " << name << ". Run cd " << name << " && blabla run\n";
}

int command(const string& action, const Args& args) {
    auto root = root_dir();
    fs::path executable;
    {
        Lock lock(root / ".blabla/project.lock");
        auto path = root / "blabla.toml";
        std::ifstream input(path);
        string previous{std::istreambuf_iterator<char>(input), {}};
        auto manifest = toml::parse(previous);
        auto pins = manifest["dependencies"].as_table();
        auto project = manifest["project"].as_table();
        if (!project || !pins) throw Error("blabla.toml requires [project] and [dependencies]");
        auto name = project_name(field(*project, "name"));
        Registry registry;
        string data = previous;
        if (action == "install") {
            std::set<string> seen;
            string rev;
            for (auto& spec : args) {
                auto split = spec.find('@');
                auto pkg = package_name(spec.substr(0, split));
                if (!seen.insert(pkg).second) throw Error("Package specified twice: " + pkg);
                string ver = split == string::npos ? "" : release(spec.substr(split + 1));
                auto old = (*pins)[pkg].as_table();
                if (old && (ver.empty() || field(*old, "version") == ver)) continue;
                if (rev.empty()) rev = registry.fetch("HEAD");
                ver = registry.select(rev, pkg, ver);
                pins->insert_or_assign(pkg, toml::table{{"version", ver}, {"revision", rev}});
                data = format(manifest);
            }
        }
        auto recipes = registry.resolve(*pins);
        string id = hash(data);
        auto build = root / ".blabla/build" / id;
        generate(root / ".blabla/states" / id, recipes);
        run({"cmake", "-E", "env", "VCPKG_DISABLE_METRICS=1",
             "cmake", "-S", root, "-B", build, "-G", "Unix Makefiles", "-DCMAKE_BUILD_TYPE=Release",
             "-DBLABLA_STATE_ID=" + id, "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
             "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=" + (build / "bin").string()});
        if (action == "install") {
            if (data != previous) save(path, data);
            std::cout << "Dependencies ready.\n";
            return 0;
        }
        run({"cmake", "--build", build, "--target", name, "--parallel"});
        executable = build / "bin" / name;
    }
    if (action == "build") { std::cout << executable.string() << '\n'; return 0; }
    Args program{executable};
    program.insert(program.end(), args.begin(), args.end());
    return execute(program);
}
}

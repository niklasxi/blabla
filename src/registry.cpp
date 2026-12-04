#include "blabla.hpp"
#include <functional>
#include <sstream>

namespace blabla {
namespace {
constexpr auto sha = "[0-9a-f]{40}";
constexpr auto target = "[a-zA-Z0-9_][a-zA-Z0-9_+.:-]*";

string relative(string value) {
    checked(value, "[a-zA-Z0-9_.+-]+(/[a-zA-Z0-9_.+-]+)*", "relative path");
    for (const auto& part : fs::path(value))
        if (part == "." || part == "..") throw Error("Invalid relative path: " + value);
    return value;
}

Recipe read_recipe(const string& name, const string& version, const string& raw) {
    const auto t = toml::parse(raw);
    Recipe r;
    r.name = name;
    r.version = version;
    r.kind = field(t, "kind");
    std::set<string> allowed{"kind", "dependencies"};
    if (r.kind == "vcpkg") {
        allowed.insert({"port", "find", "baseline", "targets"});
        r.port = checked(field(t, "port"), "[a-z0-9][a-z0-9-]*", "vcpkg port");
        r.find = checked(field(t, "find"), "[a-zA-Z0-9_][a-zA-Z0-9_.+-]*", "find_package name");
        r.baseline = checked(field(t, "baseline"), sha, "vcpkg baseline");
    } else if (r.kind == "source") {
        allowed.insert({"url", "sha256", "subdir", "targets"});
        r.url = checked(field(t, "url"), "https://[a-zA-Z0-9.-]+/[a-zA-Z0-9_%+@=~./-]+", "archive URL");
        r.sha256 = checked(field(t, "sha256"), "[0-9a-f]{64}", "SHA-256");
        if (t.contains("subdir")) r.subdir = relative(field(t, "subdir"));
    } else if (r.kind == "sdk") {
        allowed.insert({"library", "header"});
        r.library = checked(field(t, "library"), "[a-zA-Z0-9_-]+", "SDK library");
        r.header = relative(field(t, "header"));
    } else {
        throw Error("Unknown recipe kind: " + r.kind);
    }
    for (auto& [k, v] : t)
        if (!allowed.count(string(k.str()))) throw Error("Unknown recipe field: " + string(k.str()));
    if (r.kind != "sdk") {
        auto list = t["targets"].as_array();
        if (!list || list->empty()) throw Error("The recipe needs at least one CMake target");
        for (auto& item : *list)
            r.targets.push_back(checked(item.value_or(string{}), target, "CMake target"));
    }
    if (t.contains("dependencies")) {
        auto deps = t["dependencies"].as_table();
        if (!deps) throw Error("Expected [dependencies]");
        for (auto& [k, v] : *deps)
            r.dependencies.emplace(package_name(string(k.str())), release(v.value_or(string{})));
    }
    return r;
}

std::vector<int> numbers(const string& version) {
    std::vector<int> result;
    std::istringstream input(version);
    string part;
    while (std::getline(input, part, '.')) result.push_back(std::stoi(part));
    return result;
}
}

Registry::Registry() {
    url = env("BLABLA_REGISTRY", "https://github.com/niklasxi/blabla-registry.git");
    if (url.rfind("https://", 0) != 0) {
        if (!fs::is_directory(url)) throw Error("BLABLA_REGISTRY must be an HTTPS URL or local Git directory");
        url = fs::absolute(url).string();
    }
    path = cache_dir() / "registries" / hash(url);
}
string Registry::git(const Args& args) {
    Args cmd{"git", "-C", path};
    cmd.insert(cmd.end(), args.begin(), args.end());
    return capture(cmd);
}
string Registry::fetch(string ref) {
    if (ref != "HEAD") checked(ref, sha, "registry revision");
    Lock lock(path.string() + ".lock");
    if (!fs::exists(path / "HEAD")) run({"git", "init", "--quiet", "--bare", path});
    if (ref != "HEAD" && fs::exists(path / "refs/blabla" / ref)) return ref;
    git({"fetch", "--quiet", "--no-tags", "--depth=1", url, ref});
    string commit = checked(git({"rev-parse", "FETCH_HEAD"}), sha, "registry revision");
    git({"update-ref", "refs/blabla/" + commit, commit});
    return commit;
}
string Registry::select(const string& revision, const string& name, const string& requested) {
    string directory = "packages/" + package_name(name);
    string best;
    if (!git({"ls-tree", revision, "--", directory}).empty()) {
        std::istringstream files(git({"ls-tree", "--name-only", revision + ":" + directory}));
        string entry;
        while (std::getline(files, entry)) {
            if (entry.size() < 6 || entry.substr(entry.size()-5) != ".toml") continue;
            auto v = release(entry.substr(0, entry.size()-5));
            if (v == requested) return v;
            if (best.empty() || numbers(v) > numbers(best)) best = v;
        }
    }
    if (!requested.empty() || best.empty())
        throw Error("No registered release for " + name + (requested.empty() ? "" : "@" + requested));
    return best;
}
std::vector<Recipe> Registry::resolve(const toml::table& pins) {
    std::map<string, string> selected;
    std::set<string> loaded, visited, visiting;
    std::vector<Recipe> result;
    std::function<void(string, string, string)> visit = [&](string name, string version, string revision) {
        package_name(name);
        release(version);
        checked(revision, sha, "registry revision");
        if (loaded.insert(revision).second) fetch(revision);
        if (visiting.count(name)) throw Error("Dependency cycle at " + name);
        if (!visited.insert(revision + "/" + name + "/" + version).second) return;
        auto raw = git({"show", revision + ":packages/" + name + "/" + version + ".toml"});
        auto [it, first] = selected.emplace(name, version + "\n" + raw);
        if (!first && it->second != version + "\n" + raw) throw Error("Conflicting releases for " + name);
        auto recipe = read_recipe(name, version, raw);
        visiting.insert(name);
        for (const auto& [dep, v] : recipe.dependencies) visit(dep, v, revision);
        visiting.erase(name);
        if (first) result.push_back(std::move(recipe));
    };
    for (auto& [k, node] : pins) {
        auto pin = node.as_table();
        if (!pin) throw Error("Expected a dependency table for " + string(k.str()));
        visit(string(k.str()), field(*pin, "version"), field(*pin, "revision"));
    }
    return result;
}
}

#pragma once
#include <filesystem>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include <toml++/toml.hpp>

namespace blabla {
namespace fs = std::filesystem;
using std::string;
using Args = std::vector<string>;
using Error = std::runtime_error;

string env(const char* key, string fallback = {});
fs::path cache_dir();
int execute(const Args& args, string* output = nullptr);
void run(const Args& args);
string capture(const Args& args);
void save(const fs::path& path, const string& contents);
string hash(const string& value);
string checked(string value, const char* pattern, const string& label);
string field(const toml::table& data, const string& key);
string format(const toml::table& table);
string package_name(string name);
string release(string version);

struct Lock {
    explicit Lock(const fs::path& path);
    ~Lock();
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
private:
    int fd;
};

struct Recipe {
    string name, version, kind, port, find, baseline, url, sha256, subdir, library, header;
    Args targets;
    std::map<string, string> dependencies;
};

class Registry {
public:
    Registry();
    string fetch(string ref);
    string select(const string& revision, const string& name, const string& requested);
    std::vector<Recipe> resolve(const toml::table& pins);
private:
    fs::path path;
    string url;
    string git(const Args& args);
};

void init(const string& name);
int command(const string& action, const Args& args);
}

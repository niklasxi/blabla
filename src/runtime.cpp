#include "blabla.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <memory>
#include <regex>
#include <spawn.h>
#include <sstream>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
namespace blabla {
string env(const char* key, string fallback) {
    auto value = std::getenv(key);
    return value && *value ? value : fallback;
}
fs::path cache_dir() {
    return fs::absolute(env("BLABLA_CACHE", env("HOME") + "/Library/Caches/blabla"));
}

int execute(const Args& args, string* output) {
    std::vector<char*> argv;
    for (auto& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
    std::unique_ptr<FILE, decltype(&fclose)> file(output ? tmpfile() : nullptr, fclose);
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions)) throw Error("Cannot prepare subprocess");
    int err = 0;
    if (output) err = file ? posix_spawn_file_actions_adddup2(&actions, fileno(file.get()), STDOUT_FILENO) : errno;
    pid_t pid;
    if (!err) err = posix_spawnp(&pid, argv.front(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (err) throw Error(args.front() + ": " + strerror(err) + ". Check the executable and your PATH.");
    int status;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) throw Error("Cannot wait for " + args.front());
    }
    if (file) {
        rewind(file.get());
        char bytes[4096];
        while (auto n = fread(bytes, 1, sizeof(bytes), file.get())) output->append(bytes, n);
        while (!output->empty() && output->back() == '\n') output->pop_back();
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
void run(const Args& args) {
    if (execute(args)) throw Error(args.front() + " failed. See its output above.");
}
string capture(const Args& args) {
    string result;
    if (execute(args, &result)) throw Error(args.front() + " failed. See its output above.");
    return result;
}
void save(const fs::path& path, const string& contents) {
    fs::create_directories(path.parent_path());
    std::ifstream previous(path, std::ios::binary);
    if (previous && string{std::istreambuf_iterator<char>(previous), {}} == contents) return;
    const auto temp = path.string() + ".tmp." + std::to_string(getpid());
    std::ofstream out(temp, std::ios::binary);
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out << contents;
    out.close();
    fs::rename(temp, path);
}
Lock::Lock(const fs::path& path) {
    fs::create_directories(path.parent_path());
    fd = open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (fd < 0) throw Error("Cannot open lock " + path.string());
    if (flock(fd, LOCK_EX)) { close(fd); throw Error("Cannot lock " + path.string()); }
}
Lock::~Lock() { close(fd); }
string hash(const string& value) {
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(value.data(), static_cast<CC_LONG>(value.size()), digest);
    const char digits[] = "0123456789abcdef";
    string result;
    for (auto byte : digest) { result += digits[byte >> 4]; result += digits[byte & 15]; }
    return result;
}
string checked(string value, const char* pattern, const string& label) {
    if (!std::regex_match(value, std::regex(pattern))) throw Error("Invalid " + label + ": " + value);
    return value;
}
string field(const toml::table& data, const string& key) {
    auto value = data[key].value<string>();
    if (!value) throw Error("Expected a text field named " + key);
    return *value;
}
string format(const toml::table& table) {
    std::ostringstream stream;
    stream << table << '\n';
    return stream.str();
}
string package_name(string name) {
    return checked(name, "[a-z0-9][a-z0-9-]*(/[a-z0-9][a-z0-9-]*)?", "package name");
}
string release(string version) {
    return checked(version, R"((0|[1-9][0-9]{0,8})(\.(0|[1-9][0-9]{0,8})){0,2})", "release version");
}
}

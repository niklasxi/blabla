#include "blabla.hpp"
#include <iostream>

constexpr auto usage = R"(blabla — C++ projects on macOS

  blabla init <project>
  blabla install <package>[@version] [<package>...]
  blabla build
  blabla run [-- <arguments>...]
)";

int main(int argc, char** argv) {
    using namespace blabla;
    try {
        if (argc < 2 || string(argv[1]) == "--help" || string(argv[1]) == "-h") {
            std::cout << usage; return 0;
        }
        string action = argv[1];
        Args args(argv + 2, argv + argc);
        if (action == "--version" && args.empty()) { std::cout << "0.1.0\n"; return 0; }
        if (action == "init" && args.size() == 1) { init(args.front()); return 0; }
        if (action == "install" && !args.empty()) return command(action, args);
        if (action == "build" && args.empty()) return command(action, {});
        if (action == "run" && (args.empty() || args.front() == "--")) {
            if (!args.empty()) args.erase(args.begin());
            return command(action, args);
        }
        throw Error(usage);
    } catch (const std::exception& e) {
        std::cerr << "blabla: " << e.what() << '\n';
        return 1;
    }
}

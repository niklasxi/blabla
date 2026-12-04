#include <Eigen/Core>
#include <fmt/format.h>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/screen.hpp>
#include <greeting.hpp>
#include <magic_enum/magic_enum.hpp>
#include <pcap/pcap.h>
#include <raylib.h>
#include <string_view>

enum class Backend { macOS };

int main(int argc, char** argv) {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(8), ftxui::Dimension::Fixed(1));
    ftxui::Render(screen, ftxui::text("linked"));
    auto image = GenImageColor(8, 8, RED);
    bool valid = image.data && screen.ToString().find("linked") != std::string::npos;
    UnloadImage(image);
    const Eigen::Vector2i vector{3, 4};
    fmt::print("{} | {} | {} | {}\n", greeting(), pcap_lib_version(),
               magic_enum::enum_name(Backend::macOS), vector.squaredNorm());
    if (argc == 2 && std::string_view(argv[1]) == "open-window") {
        InitWindow(320, 180, "blabla raylib test");
        valid = valid && IsWindowReady();
        if (IsWindowReady()) {
            BeginDrawing();
            ClearBackground(RAYWHITE);
            DrawText("Installed with blabla", 20, 70, 20, BLACK);
            EndDrawing();
            CloseWindow();
        }
    }
    if (argc == 2 && std::string_view(argv[1]) == "return 23") return 23;
    return valid ? 0 : 1;
}

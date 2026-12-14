#include "app/app_command_line.hpp"

namespace app {

ParseResult ParseCommandLine(std::span<const std::string_view> spArgs)
{
    ParseResult objResult;
    for (std::size_t nIndex = 0; nIndex < spArgs.size(); ++nIndex) {
        const std::string_view svArg = spArgs[nIndex];
        const std::size_t nEquals = svArg.find('=');
        const std::string_view svFlag = svArg.substr(0, nEquals);
        if (svFlag == "--layout" || svFlag == "--theme") {
            std::string_view svValue;
            if (nEquals != std::string_view::npos) {
                svValue = svArg.substr(nEquals + 1);
            } else if (nIndex + 1 < spArgs.size()) {
                svValue = spArgs[++nIndex];
            }
            if (svValue.empty()) {
                objResult.error = svFlag == "--layout" ? "--layout needs a file path" : "--theme needs a theme name, like glass_dark";
                return objResult;
            }
            if (svFlag == "--layout") {
                objResult.options.layoutPath = std::string{svValue};
            } else {
                objResult.options.theme = std::string{svValue};
            }
        } else if (svArg == "--preview") {
            objResult.options.mode = RunMode::Preview;
        } else if (svArg == "--wrist-test" || svArg == "--wrist") {
            objResult.options.wristTest = true;
        } else if (svArg == "--world") {
            objResult.options.world = true;
        } else if (svArg == "--help" || svArg == "-h" || svArg == "/?") {
            objResult.options.showHelp = true;
        } else {
            objResult.error = "unknown argument: " + std::string{svArg};
            return objResult;
        }
    }
    if (objResult.options.mode == RunMode::Preview && objResult.options.wristTest) {
        objResult.error = "--wrist-test needs SteamVR and cannot be combined with --preview";
    } else if (objResult.options.mode == RunMode::Preview && objResult.options.world) {
        objResult.error = "--world needs SteamVR and cannot be combined with --preview";
    } else if (objResult.options.world && objResult.options.wristTest) {
        objResult.error = "--world and --wrist-test cannot be combined";
    }
    return objResult;
}

std::string_view Usage() noexcept
{
    return "Usage: XROverlay [--preview | --world] [--layout <file.xrui>] [--help]\n"
           "  (no flags)        SteamVR overlay on your left wrist; point with the right controller, pull the trigger to click\n"
           "  --theme <name>    start with assets/themes/<name>.xrtheme (glass_dark, imgui_dev, kawaii_pastel,\n"
           "                    cozy_latte, cyber_hud, retro_amber)\n"
           "  --world           dashboard floats 1.5 m in front of you instead of on the wrist\n"
           "                    (other panels come from assets/panels.json; layouts save to %APPDATA%\\XROverlay\\layouts)\n"
           "  --preview         desktop preview window, no SteamVR required\n"
           "  --wrist-test      same as the default wrist mode (kept for compatibility)\n"
           "  --layout <file>   .xrui layout to load and hot-reload (default assets/layouts/main.xrui)\n";
}

}

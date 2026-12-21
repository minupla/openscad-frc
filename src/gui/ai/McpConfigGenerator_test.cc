/*
 *  OpenSCAD (www.openscad.org)
 *  Copyright (C) 2026      The OpenSCAD Developers
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  As a special exception, you have permission to link this program
 *  with the CGAL library and distribute executables, as long as you
 *  follow the requirements of the GNU GPL in regard to all of the
 *  software in the executable aside from CGAL itself.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#ifndef OPENSCAD_NOGUI

#include "gui/ai/McpConfigGenerator.h"

#include <catch2/catch_all.hpp>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "json/json.hpp"

namespace fs = std::filesystem;

namespace {

std::string readFile(const fs::path& p)
{
  std::ifstream ifs(p, std::ios::in | std::ios::binary);
  std::ostringstream oss;
  oss << ifs.rdbuf();
  return oss.str();
}

void writeFile(const fs::path& p, const std::string& content)
{
  fs::create_directories(p.parent_path());
  std::ofstream ofs(p, std::ios::out | std::ios::binary | std::ios::trunc);
  ofs << content;
}

}  // namespace

TEST_CASE("McpConfigGenerator builds launcher and native MCP entries", "[mcp_config]")
{
  McpToolchainPaths tc;
  tc.openscad_bin = R"(C:\Program Files\OpenSCAD-FRC\openscad.exe)";
  tc.python_bin = R"(C:\Python312\python.exe)";
  tc.launcher_script = R"(C:\plugins\openscad-frc\server\openscad_mcp_launcher.py)";

  const auto launcher = buildMcpServerEntry(tc, McpServerMode::FullSuiteLauncher);
  CHECK(launcher["command"] == "C:/Python312/python.exe");
  REQUIRE(launcher["args"].size() == 1);
  CHECK(launcher["args"][0] == "C:/plugins/openscad-frc/server/openscad_mcp_launcher.py");
  CHECK(launcher["env"]["OPENSCAD_FRC_BIN"] == "C:/Program Files/OpenSCAD-FRC/openscad.exe");

  const auto native = buildMcpServerEntry(tc, McpServerMode::NativeBinaryOnly);
  CHECK(native["command"] == "C:/Program Files/OpenSCAD-FRC/openscad.exe");
  REQUIRE(native["args"].size() == 1);
  CHECK(native["args"][0] == "--mcp");
  CHECK(!native.contains("env"));

  const std::string claudeCmd = buildClaudeCodeCommand(tc, McpServerMode::FullSuiteLauncher);
  CHECK_THAT(claudeCmd, Catch::Matchers::ContainsSubstring("claude mcp add openscad-frc"));
  CHECK_THAT(claudeCmd, Catch::Matchers::ContainsSubstring("OPENSCAD_FRC_BIN="));

  const std::string httpCmd = buildHttpBridgeCommand(tc, 27184, "secret-tok");
  CHECK_THAT(httpCmd, Catch::Matchers::ContainsSubstring("--http --port 27184"));
  CHECK_THAT(httpCmd, Catch::Matchers::ContainsSubstring("--http-token secret-tok"));
}

TEST_CASE("McpConfigGenerator merges Claude Desktop JSON safely", "[mcp_config]")
{
  const nlohmann::json entry = {
    {"command", "python"},
    {"args", {"/opt/launcher.py"}},
  };

  // Empty config
  std::string err;
  const std::string fromEmpty = mergeClaudeDesktopConfigJson("", entry, &err);
  REQUIRE(!fromEmpty.empty());
  const auto parsedEmpty = nlohmann::json::parse(fromEmpty);
  CHECK(parsedEmpty["mcpServers"]["openscad_frc_mcp"]["command"] == "python");

  // Existing config preserves other servers and top-level keys
  const std::string existing = R"({
    "theme": "dark",
    "mcpServers": {
      "other_tool": { "command": "node", "args": ["server.js"] }
    }
  })";
  const std::string merged = mergeClaudeDesktopConfigJson(existing, entry, &err);
  REQUIRE(!merged.empty());
  const auto parsedMerged = nlohmann::json::parse(merged);
  CHECK(parsedMerged["theme"] == "dark");
  CHECK(parsedMerged["mcpServers"]["other_tool"]["command"] == "node");
  CHECK(parsedMerged["mcpServers"]["openscad_frc_mcp"]["args"][0] == "/opt/launcher.py");

  // Invalid JSON returns empty + error
  err.clear();
  const std::string bad = mergeClaudeDesktopConfigJson("{not json", entry, &err);
  CHECK(bad.empty());
  CHECK(!err.empty());
}

TEST_CASE("McpConfigGenerator merges Codex TOML idempotently", "[mcp_config]")
{
  const std::string section =
    "[mcp_servers.openscad_frc]\n"
    "command = \"python3\"\n"
    "args = [\"/new/launcher.py\"]\n"
    "\n"
    "[mcp_servers.openscad_frc.env]\n"
    "OPENSCAD_FRC_BIN = \"/usr/bin/openscad\"\n";

  // Empty input
  const std::string fromEmpty = mergeCodexTomlConfig("", section);
  CHECK(fromEmpty == section);

  // Append after existing server
  const std::string existing =
    "[mcp_servers.other]\n"
    "command = \"node\"\n"
    "args = [\"other.js\"]\n";
  const std::string appended = mergeCodexTomlConfig(existing, section);
  CHECK_THAT(appended, Catch::Matchers::ContainsSubstring("[mcp_servers.other]"));
  CHECK_THAT(appended, Catch::Matchers::ContainsSubstring("/new/launcher.py"));

  // Replace existing openscad_frc + env without clobbering neighbor after it
  const std::string withOld =
    "[mcp_servers.first]\n"
    "command = \"a\"\n\n"
    "[mcp_servers.openscad_frc]\n"
    "command = \"old_python\"\n"
    "args = [\"/old.py\"]\n\n"
    "[mcp_servers.openscad_frc.env]\n"
    "OPENSCAD_FRC_BIN = \"/old/openscad\"\n\n"
    "[mcp_servers.after]\n"
    "command = \"b\"\n";
  const std::string replaced = mergeCodexTomlConfig(withOld, section);
  CHECK_THAT(replaced, Catch::Matchers::ContainsSubstring("[mcp_servers.first]"));
  CHECK_THAT(replaced, Catch::Matchers::ContainsSubstring("[mcp_servers.after]"));
  CHECK_THAT(replaced, Catch::Matchers::ContainsSubstring("/new/launcher.py"));
  CHECK_THAT(replaced, !Catch::Matchers::ContainsSubstring("old_python"));
  CHECK_THAT(replaced, !Catch::Matchers::ContainsSubstring("/old/openscad"));
}

TEST_CASE("McpConfigGenerator installs Antigravity plugin preserving external bridge", "[mcp_config]")
{
  const fs::path tempRoot = fs::temp_directory_path() / "openscad_mcp_cfg_test";
  std::error_code ec;
  fs::remove_all(tempRoot, ec);

  const fs::path src = tempRoot / "src_plugin";
  const fs::path dst = tempRoot / "dst_plugin";

  writeFile(src / "plugin.json", R"({"name":"openscad-frc","version":"1.2.0"})");
  writeFile(src / "mcp_config.json",
            R"({"mcpServers":{"openscad_frc_mcp":{"command":"python","args":["${PLUGIN_ROOT}/server/openscad_mcp_launcher.py"]}}})");
  writeFile(src / "server" / "openscad_mcp_launcher.py", "# launcher\n");
  writeFile(src / "server" / "__pycache__" / "junk.cpython-312.pyc", "pyc");
  writeFile(src / "server" / "external_cad_bridge.py", "# template\n");

  // Pre-existing user external CAD bridge in destination
  writeFile(dst / "server" / "external_cad_bridge.py", "# user-custom-bridge\n");

  std::string err;
  REQUIRE(installAntigravityPlugin(src, dst, R"(C:\OpenSCAD-FRC\openscad.exe)", &err));
  CHECK(fs::is_regular_file(dst / "plugin.json"));
  CHECK(fs::is_regular_file(dst / "server" / "openscad_mcp_launcher.py"));
  CHECK(!fs::exists(dst / "server" / "__pycache__"));
  CHECK(readFile(dst / "server" / "external_cad_bridge.py") == "# user-custom-bridge\n");

  const auto installedCfg = nlohmann::json::parse(readFile(dst / "mcp_config.json"));
  CHECK(installedCfg["mcpServers"]["openscad_frc_mcp"]["args"][0] ==
        "${PLUGIN_ROOT}/server/openscad_mcp_launcher.py");
  CHECK(installedCfg["mcpServers"]["openscad_frc_mcp"]["env"]["OPENSCAD_FRC_BIN"] ==
        "C:/OpenSCAD-FRC/openscad.exe");

  fs::remove_all(tempRoot, ec);
}

#endif  // OPENSCAD_NOGUI

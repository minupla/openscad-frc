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

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "json/json.hpp"

struct McpToolchainPaths {
  std::string openscad_bin;
  std::string python_bin;
  std::string plugin_source_dir;
  std::string launcher_script;
  std::string cinema_script;
  std::string blender_bin;
};

enum class McpServerMode {
  FullSuiteLauncher,
  NativeBinaryOnly,
};

McpToolchainPaths detectMcpToolchain(const std::string& app_file_path = "");

std::filesystem::path antigravityPluginInstallDir();
std::filesystem::path claudeDesktopConfigPath();
std::filesystem::path codexConfigPath();

nlohmann::json buildMcpServerEntry(const McpToolchainPaths& tc, McpServerMode mode);
std::string buildClaudeDesktopSnippet(const McpToolchainPaths& tc, McpServerMode mode);
std::string buildClaudeCodeCommand(const McpToolchainPaths& tc, McpServerMode mode);
std::string buildCodexTomlSnippet(const McpToolchainPaths& tc, McpServerMode mode);
std::string buildCodexCliCommand(const McpToolchainPaths& tc, McpServerMode mode);
std::string buildHttpBridgeCommand(const McpToolchainPaths& tc, uint16_t http_port,
                                   const std::string& token);
std::string buildCloudflaredCommand(uint16_t http_port);

std::string mergeClaudeDesktopConfigJson(const std::string& existing_json,
                                         const nlohmann::json& server_entry,
                                         std::string *error = nullptr);
bool installClaudeDesktopConfig(const std::filesystem::path& config_path,
                                const McpToolchainPaths& tc, McpServerMode mode,
                                std::string *error = nullptr);

std::string mergeCodexTomlConfig(const std::string& existing_toml,
                                 const std::string& section_toml);
bool installCodexConfig(const std::filesystem::path& config_path, const McpToolchainPaths& tc,
                        McpServerMode mode, std::string *error = nullptr);

bool installAntigravityPlugin(const std::filesystem::path& source_plugin_dir,
                              const std::filesystem::path& target_plugin_dir,
                              const std::string& openscad_bin, std::string *error = nullptr);

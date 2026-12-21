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

#include "gui/ai/McpConfigGenerator.h"

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QString>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>
#include <vector>

#include "platform/PlatformUtils.h"

namespace fs = std::filesystem;

namespace {

std::string getEnvString(const char *name)
{
  const QString val = qEnvironmentVariable(name);
  return val.trimmed().toStdString();
}

fs::path homeDirectoryPath()
{
  const QString home = QDir::homePath();
  if (!home.isEmpty()) {
    return fs::u8path(home.toStdString());
  }
  return fs::current_path();
}

std::string normalizeForwardSlashes(const std::string& path)
{
  std::string out = path;
  std::replace(out.begin(), out.end(), '\\', '/');
  return out;
}

std::string escapeTomlString(const std::string& value)
{
  const std::string fwd = normalizeForwardSlashes(value);
  std::string out;
  out.reserve(fwd.size() + 4);
  for (const char ch : fwd) {
    if (ch == '\\') out += "\\\\";
    else if (ch == '"') out += "\\\"";
    else out += ch;
  }
  return out;
}

std::string quoteShellArg(const std::string& arg)
{
  if (arg.find_first_of(" \t\"'") == std::string::npos) {
    return arg;
  }
  std::string out = "\"";
  for (const char ch : arg) {
    if (ch == '"') out += "\\\"";
    else out += ch;
  }
  out += "\"";
  return out;
}

bool isValidPluginDir(const fs::path& dir)
{
  std::error_code ec;
  return fs::is_directory(dir, ec) &&
         fs::is_regular_file(dir / "plugin.json", ec) &&
         fs::is_regular_file(dir / "server" / "openscad_mcp_launcher.py", ec);
}

std::string findNewestBlenderInDir(const fs::path& root)
{
  std::error_code ec;
  if (!fs::is_directory(root, ec)) return {};
  std::vector<fs::path> matches;
  fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
  fs::recursive_directory_iterator end;
  for (; !ec && it != end; it.increment(ec)) {
    if (it->is_regular_file(ec)) {
      const std::string fname = it->path().filename().string();
#ifdef _WIN32
      if (QString::fromStdString(fname).compare(QStringLiteral("blender.exe"), Qt::CaseInsensitive) == 0) {
        matches.push_back(it->path());
      }
#else
      if (fname == "blender" || fname == "Blender") {
        matches.push_back(it->path());
      }
#endif
    }
  }
  if (matches.empty()) return {};
  std::sort(matches.begin(), matches.end(), std::greater<fs::path>());
  return matches.front().generic_string();
}

std::string detectBlenderBinary()
{
  const std::string envBlender = getEnvString("BLENDER_EXE");
  if (!envBlender.empty()) {
    std::error_code ec;
    if (fs::is_regular_file(fs::u8path(envBlender), ec)) {
      return fs::u8path(envBlender).generic_string();
    }
  }
  const QString found = QStandardPaths::findExecutable(QStringLiteral("blender"));
  if (!found.isEmpty()) {
    return fs::u8path(found.toStdString()).generic_string();
  }

#ifdef _WIN32
  std::vector<fs::path> roots;
  const std::string pf = getEnvString("PROGRAMFILES");
  if (!pf.empty()) roots.push_back(fs::u8path(pf) / "Blender Foundation");
  else roots.push_back(fs::path("C:/Program Files/Blender Foundation"));
  const std::string lad = getEnvString("LOCALAPPDATA");
  if (!lad.empty()) roots.push_back(fs::u8path(lad) / "Programs" / "Blender Foundation");
  roots.push_back(homeDirectoryPath() / "tools");
  for (const auto& root : roots) {
    const std::string match = findNewestBlenderInDir(root);
    if (!match.empty()) return match;
  }
#elif defined(__APPLE__)
  for (const fs::path& candidate : {
         fs::path("/Applications/Blender.app/Contents/MacOS/Blender"),
         homeDirectoryPath() / "Applications" / "Blender.app" / "Contents" / "MacOS" / "Blender",
       }) {
    std::error_code ec;
    if (fs::is_regular_file(candidate, ec)) return candidate.generic_string();
  }
#else
  for (const fs::path& candidate : {
         fs::path("/usr/bin/blender"),
         fs::path("/usr/local/bin/blender"),
         fs::path("/snap/bin/blender"),
       }) {
    std::error_code ec;
    if (fs::is_regular_file(candidate, ec)) return candidate.generic_string();
  }
#endif
  return {};
}

std::string detectPythonBinary()
{
#ifdef _WIN32
  const std::vector<QString> candidates = {QStringLiteral("python"), QStringLiteral("python3")};
#else
  const std::vector<QString> candidates = {QStringLiteral("python3"), QStringLiteral("python")};
#endif
  for (const QString& name : candidates) {
    const QString found = QStandardPaths::findExecutable(name);
    if (!found.isEmpty()) {
      return fs::u8path(found.toStdString()).generic_string();
    }
  }
  return {};
}

bool readTextFile(const fs::path& path, std::string& out, std::string *error)
{
  std::ifstream ifs(path, std::ios::in | std::ios::binary);
  if (!ifs.is_open()) {
    if (error) *error = "Failed to open file for reading: " + path.string();
    return false;
  }
  std::ostringstream oss;
  oss << ifs.rdbuf();
  out = oss.str();
  return true;
}

bool writeTextFileWithBackup(const fs::path& path, const std::string& content, std::string *error)
{
  std::error_code ec;
  if (!path.parent_path().empty()) {
    fs::create_directories(path.parent_path(), ec);
    if (ec) {
      if (error) *error = "Failed to create directory: " + path.parent_path().string() + " (" + ec.message() + ")";
      return false;
    }
  }
  if (fs::is_regular_file(path, ec)) {
    fs::path backup = path;
    backup += ".bak";
    fs::copy_file(path, backup, fs::copy_options::overwrite_existing, ec);
    ec.clear();
  }
  std::ofstream ofs(path, std::ios::out | std::ios::binary | std::ios::trunc);
  if (!ofs.is_open()) {
    if (error) *error = "Failed to open file for writing: " + path.string();
    return false;
  }
  ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
  ofs.close();
  if (!ofs) {
    if (error) *error = "Failed while writing file: " + path.string();
    return false;
  }
  return true;
}

std::string trimRightNewlines(const std::string& s)
{
  size_t end = s.size();
  while (end > 0 && (s[end - 1] == '\r' || s[end - 1] == '\n' || s[end - 1] == ' ' || s[end - 1] == '\t')) {
    --end;
  }
  return s.substr(0, end);
}

bool isTomlSectionHeaderLine(const std::string& line, std::string& out_header)
{
  size_t start = 0;
  while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) ++start;
  if (start >= line.size() || line[start] != '[') return false;
  const size_t close = line.find(']', start + 1);
  if (close == std::string::npos) return false;
  out_header = line.substr(start + 1, close - start - 1);
  // Trim whitespace around header name
  size_t a = 0;
  while (a < out_header.size() && (out_header[a] == ' ' || out_header[a] == '\t')) ++a;
  size_t b = out_header.size();
  while (b > a && (out_header[b - 1] == ' ' || out_header[b - 1] == '\t')) --b;
  out_header = out_header.substr(a, b - a);
  return true;
}

}  // namespace

McpToolchainPaths detectMcpToolchain(const std::string& app_file_path)
{
  McpToolchainPaths tc;

  if (!app_file_path.empty()) {
    tc.openscad_bin = fs::u8path(app_file_path).generic_string();
  } else if (QCoreApplication::instance()) {
    const QString exe = QCoreApplication::applicationFilePath();
    if (!exe.isEmpty()) {
      tc.openscad_bin = fs::u8path(exe.toStdString()).generic_string();
    }
  }
  if (tc.openscad_bin.empty()) {
    const std::string envBin = getEnvString("OPENSCAD_FRC_BIN");
    tc.openscad_bin = envBin.empty() ? "openscad" : fs::u8path(envBin).generic_string();
  }

  tc.python_bin = detectPythonBinary();
  tc.blender_bin = detectBlenderBinary();

  std::vector<fs::path> pluginCandidates;
  const std::string envPlugin = getEnvString("OPENSCAD_FRC_PLUGIN_DIR");
  if (!envPlugin.empty()) {
    pluginCandidates.push_back(fs::u8path(envPlugin));
  }
  if (!tc.openscad_bin.empty()) {
    const fs::path appDir = fs::u8path(tc.openscad_bin).parent_path();
    pluginCandidates.push_back(appDir / "antigravity-plugin" / "openscad-frc");
    pluginCandidates.push_back(appDir / ".." / "antigravity-plugin" / "openscad-frc");
    pluginCandidates.push_back(appDir / ".." / ".." / "antigravity-plugin" / "openscad-frc");
  }
  const std::string resBase = PlatformUtils::resourceBasePath();
  if (!resBase.empty()) {
    const fs::path resDir = fs::u8path(resBase);
    pluginCandidates.push_back(resDir / "antigravity-plugin" / "openscad-frc");
    pluginCandidates.push_back(resDir / ".." / "antigravity-plugin" / "openscad-frc");
  }
  pluginCandidates.push_back(antigravityPluginInstallDir());

  std::error_code ec;
  for (const auto& candidate : pluginCandidates) {
    if (candidate.empty()) continue;
    if (isValidPluginDir(candidate)) {
      const fs::path canon = fs::weakly_canonical(candidate, ec);
      const fs::path chosen = ec ? candidate : canon;
      ec.clear();
      tc.plugin_source_dir = chosen.generic_string();
      tc.launcher_script = (chosen / "server" / "openscad_mcp_launcher.py").generic_string();
      const fs::path cinema = chosen / "server" / "cinema_cycles_renderer.py";
      if (fs::is_regular_file(cinema, ec)) {
        tc.cinema_script = cinema.generic_string();
      }
      break;
    }
  }

  return tc;
}

fs::path antigravityPluginInstallDir()
{
  return homeDirectoryPath() / ".gemini" / "config" / "plugins" / "openscad-frc";
}

fs::path claudeDesktopConfigPath()
{
#ifdef _WIN32
  const std::string appData = getEnvString("APPDATA");
  if (!appData.empty()) {
    return fs::u8path(appData) / "Claude" / "claude_desktop_config.json";
  }
  return homeDirectoryPath() / "AppData" / "Roaming" / "Claude" / "claude_desktop_config.json";
#elif defined(__APPLE__)
  return homeDirectoryPath() / "Library" / "Application Support" / "Claude" /
         "claude_desktop_config.json";
#else
  const std::string xdg = getEnvString("XDG_CONFIG_HOME");
  if (!xdg.empty()) {
    return fs::u8path(xdg) / "Claude" / "claude_desktop_config.json";
  }
  return homeDirectoryPath() / ".config" / "Claude" / "claude_desktop_config.json";
#endif
}

fs::path codexConfigPath()
{
  return homeDirectoryPath() / ".codex" / "config.toml";
}

nlohmann::json buildMcpServerEntry(const McpToolchainPaths& tc, McpServerMode mode)
{
  const bool useLauncher =
    mode == McpServerMode::FullSuiteLauncher && !tc.python_bin.empty() && !tc.launcher_script.empty();
  if (useLauncher) {
    nlohmann::json entry = {
      {"command", normalizeForwardSlashes(tc.python_bin)},
      {"args", nlohmann::json::array({normalizeForwardSlashes(tc.launcher_script)})},
    };
    if (!tc.openscad_bin.empty()) {
      entry["env"] = {{"OPENSCAD_FRC_BIN", normalizeForwardSlashes(tc.openscad_bin)}};
    }
    return entry;
  }
  return {
    {"command", normalizeForwardSlashes(tc.openscad_bin.empty() ? "openscad" : tc.openscad_bin)},
    {"args", nlohmann::json::array({"--mcp"})},
  };
}

std::string buildClaudeDesktopSnippet(const McpToolchainPaths& tc, McpServerMode mode)
{
  nlohmann::json root = {
    {"mcpServers", {{"openscad_frc_mcp", buildMcpServerEntry(tc, mode)}}},
  };
  return root.dump(2) + "\n";
}

std::string buildClaudeCodeCommand(const McpToolchainPaths& tc, McpServerMode mode)
{
  const bool useLauncher =
    mode == McpServerMode::FullSuiteLauncher && !tc.python_bin.empty() && !tc.launcher_script.empty();
  std::ostringstream oss;
  oss << "claude mcp add openscad-frc";
  if (useLauncher) {
    if (!tc.openscad_bin.empty()) {
      oss << " -e OPENSCAD_FRC_BIN=" << quoteShellArg(normalizeForwardSlashes(tc.openscad_bin));
    }
    oss << " -- " << quoteShellArg(normalizeForwardSlashes(tc.python_bin)) << " "
        << quoteShellArg(normalizeForwardSlashes(tc.launcher_script));
  } else {
    oss << " -- "
        << quoteShellArg(normalizeForwardSlashes(tc.openscad_bin.empty() ? "openscad" : tc.openscad_bin))
        << " --mcp";
  }
  return oss.str();
}

std::string buildCodexTomlSnippet(const McpToolchainPaths& tc, McpServerMode mode)
{
  const bool useLauncher =
    mode == McpServerMode::FullSuiteLauncher && !tc.python_bin.empty() && !tc.launcher_script.empty();
  std::ostringstream oss;
  oss << "[mcp_servers.openscad_frc]\n";
  if (useLauncher) {
    oss << "command = \"" << escapeTomlString(tc.python_bin) << "\"\n";
    oss << "args = [\"" << escapeTomlString(tc.launcher_script) << "\"]\n";
    if (!tc.openscad_bin.empty()) {
      oss << "\n[mcp_servers.openscad_frc.env]\n";
      oss << "OPENSCAD_FRC_BIN = \"" << escapeTomlString(tc.openscad_bin) << "\"\n";
    }
  } else {
    const std::string bin = tc.openscad_bin.empty() ? "openscad" : tc.openscad_bin;
    oss << "command = \"" << escapeTomlString(bin) << "\"\n";
    oss << "args = [\"--mcp\"]\n";
  }
  return oss.str();
}

std::string buildCodexCliCommand(const McpToolchainPaths& tc, McpServerMode mode)
{
  const bool useLauncher =
    mode == McpServerMode::FullSuiteLauncher && !tc.python_bin.empty() && !tc.launcher_script.empty();
  std::ostringstream oss;
  oss << "codex mcp add openscad_frc";
  if (useLauncher) {
    if (!tc.openscad_bin.empty()) {
      oss << " --env OPENSCAD_FRC_BIN=" << quoteShellArg(normalizeForwardSlashes(tc.openscad_bin));
    }
    oss << " -- " << quoteShellArg(normalizeForwardSlashes(tc.python_bin)) << " "
        << quoteShellArg(normalizeForwardSlashes(tc.launcher_script));
  } else {
    oss << " -- "
        << quoteShellArg(normalizeForwardSlashes(tc.openscad_bin.empty() ? "openscad" : tc.openscad_bin))
        << " --mcp";
  }
  return oss.str();
}

std::string buildHttpBridgeCommand(const McpToolchainPaths& tc, uint16_t http_port,
                                   const std::string& token)
{
  const std::string py = tc.python_bin.empty() ? "python" : normalizeForwardSlashes(tc.python_bin);
  const std::string script =
    tc.launcher_script.empty() ? "openscad_mcp_launcher.py" : normalizeForwardSlashes(tc.launcher_script);
  std::ostringstream oss;
  oss << quoteShellArg(py) << " " << quoteShellArg(script) << " --http --port " << http_port;
  if (!token.empty()) {
    oss << " --http-token " << quoteShellArg(token);
  }
  return oss.str();
}

std::string buildCloudflaredCommand(uint16_t http_port)
{
  return "cloudflared tunnel --url http://127.0.0.1:" + std::to_string(http_port);
}

std::string mergeClaudeDesktopConfigJson(const std::string& existing_json,
                                         const nlohmann::json& server_entry, std::string *error)
{
  nlohmann::json root = nlohmann::json::object();
  const std::string trimmed = trimRightNewlines(existing_json);
  if (!trimmed.empty()) {
    try {
      root = nlohmann::json::parse(trimmed);
    } catch (const std::exception& e) {
      if (error) *error = std::string("Existing config is not valid JSON: ") + e.what();
      return {};
    }
    if (!root.is_object()) {
      if (error) *error = "Existing config JSON root must be an object";
      return {};
    }
  }
  if (!root.contains("mcpServers") || !root["mcpServers"].is_object()) {
    root["mcpServers"] = nlohmann::json::object();
  }
  root["mcpServers"]["openscad_frc_mcp"] = server_entry;
  return root.dump(2) + "\n";
}

bool installClaudeDesktopConfig(const fs::path& config_path, const McpToolchainPaths& tc,
                                McpServerMode mode, std::string *error)
{
  std::string existing;
  std::error_code ec;
  if (fs::is_regular_file(config_path, ec)) {
    if (!readTextFile(config_path, existing, error)) return false;
  }
  const nlohmann::json entry = buildMcpServerEntry(tc, mode);
  const std::string merged = mergeClaudeDesktopConfigJson(existing, entry, error);
  if (merged.empty()) return false;
  return writeTextFileWithBackup(config_path, merged, error);
}

std::string mergeCodexTomlConfig(const std::string& existing_toml,
                                 const std::string& section_toml)
{
  std::istringstream iss(existing_toml);
  std::vector<std::string> keptLines;
  std::string line;
  bool skipping = false;

  while (std::getline(iss, line)) {
    std::string raw = line;
    if (!raw.empty() && raw.back() == '\r') raw.pop_back();
    std::string header;
    if (isTomlSectionHeaderLine(raw, header)) {
      if (header == "mcp_servers.openscad_frc" ||
          header.rfind("mcp_servers.openscad_frc.", 0) == 0) {
        skipping = true;
        continue;
      }
      skipping = false;
    }
    if (!skipping) {
      keptLines.push_back(raw);
    }
  }

  std::ostringstream out;
  for (size_t i = 0; i < keptLines.size(); ++i) {
    out << keptLines[i] << "\n";
  }
  const std::string prefix = trimRightNewlines(out.str());
  const std::string section = trimRightNewlines(section_toml);
  if (prefix.empty()) {
    return section + "\n";
  }
  return prefix + "\n\n" + section + "\n";
}

bool installCodexConfig(const fs::path& config_path, const McpToolchainPaths& tc,
                        McpServerMode mode, std::string *error)
{
  std::string existing;
  std::error_code ec;
  if (fs::is_regular_file(config_path, ec)) {
    if (!readTextFile(config_path, existing, error)) return false;
  }
  const std::string merged = mergeCodexTomlConfig(existing, buildCodexTomlSnippet(tc, mode));
  return writeTextFileWithBackup(config_path, merged, error);
}

bool installAntigravityPlugin(const fs::path& source_plugin_dir,
                              const fs::path& target_plugin_dir,
                              const std::string& openscad_bin, std::string *error)
{
  std::error_code ec;
  if (!fs::is_directory(source_plugin_dir, ec)) {
    if (error) *error = "Source plugin directory not found: " + source_plugin_dir.string();
    return false;
  }

  const fs::path srcCanon = fs::weakly_canonical(source_plugin_dir, ec);
  ec.clear();
  const fs::path dstCanon = fs::weakly_canonical(target_plugin_dir, ec);
  ec.clear();
  const bool sameDir = (!srcCanon.empty() && srcCanon == dstCanon);

  if (!sameDir) {
    fs::create_directories(target_plugin_dir, ec);
    if (ec) {
      if (error) *error = "Failed to create plugin target directory: " + target_plugin_dir.string() +
                          " (" + ec.message() + ")";
      return false;
    }

    fs::recursive_directory_iterator it(source_plugin_dir, ec);
    fs::recursive_directory_iterator end;
    for (; !ec && it != end; it.increment(ec)) {
      const fs::path rel = fs::relative(it->path(), source_plugin_dir, ec);
      if (ec) {
        if (error) *error = "Failed computing relative path: " + ec.message();
        return false;
      }

      bool skip = false;
      for (const auto& part : rel) {
        if (part == "__pycache__") {
          skip = true;
          break;
        }
      }
      if (skip) continue;
      if (it->is_regular_file(ec) && it->path().extension() == ".pyc") continue;

      const fs::path dest = target_plugin_dir / rel;
      if (it->is_directory(ec)) {
        fs::create_directories(dest, ec);
        if (ec) {
          if (error) *error = "Failed creating directory: " + dest.string();
          return false;
        }
      } else if (it->is_regular_file(ec)) {
        // Preserve any user-installed external_cad_bridge.py in the target directory.
        if (rel.generic_string() == "server/external_cad_bridge.py" &&
            fs::is_regular_file(dest, ec)) {
          continue;
        }
        fs::create_directories(dest.parent_path(), ec);
        fs::copy_file(it->path(), dest, fs::copy_options::overwrite_existing, ec);
        if (ec) {
          if (error) *error = "Failed copying file to " + dest.string() + " (" + ec.message() + ")";
          return false;
        }
      }
    }
    if (ec) {
      if (error) *error = "Error while copying plugin files: " + ec.message();
      return false;
    }
  }

  // Ensure installed mcp_config.json points OPENSCAD_FRC_BIN to this binary when known.
  if (!openscad_bin.empty()) {
    const fs::path mcpConfigPath = target_plugin_dir / "mcp_config.json";
    if (fs::is_regular_file(mcpConfigPath, ec)) {
      std::string rawCfg;
      if (!readTextFile(mcpConfigPath, rawCfg, error)) return false;
      nlohmann::json cfg;
      try {
        cfg = nlohmann::json::parse(rawCfg);
      } catch (const std::exception& e) {
        if (error) *error = std::string("Invalid installed mcp_config.json: ") + e.what();
        return false;
      }
      if (cfg.is_object() && cfg.contains("mcpServers") && cfg["mcpServers"].is_object() &&
          cfg["mcpServers"].contains("openscad_frc_mcp") &&
          cfg["mcpServers"]["openscad_frc_mcp"].is_object()) {
        auto& srv = cfg["mcpServers"]["openscad_frc_mcp"];
        if (!srv.contains("env") || !srv["env"].is_object()) {
          srv["env"] = nlohmann::json::object();
        }
        srv["env"]["OPENSCAD_FRC_BIN"] = normalizeForwardSlashes(openscad_bin);
        if (!writeTextFileWithBackup(mcpConfigPath, cfg.dump(2) + "\n", error)) return false;
      }
    }
  }

  return true;
}

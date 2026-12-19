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

/*!
 * Headless JSON-RPC 2.0 Model Context Protocol (`--mcp`) server for OpenSCAD.
 *
 * Isolates stdout (FD 1) from stray library logging by redirecting FD 1 -> stderr so the
 * newline-delimited protocol stream stays uncorrupted. Exposes warm-cached geometry evaluation,
 * multi-view / studio offscreen rendering, section cuts, batch export, BOM/mass/CoG analysis,
 * interference/envelope checks, CNC plate DXF/SVG export, CAD inspection, and CAD->SCAD conversion.
 */

#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "geometry/Geometry.h"
#include "core/ParamsJson.h"
#include "json/json.hpp"
#include "utils/printutils.h"

class AbstractNode;
class OffscreenView;
class SourceFile;
struct ExtractedParts;

/*!
 * Persistent headless OpenSCAD session supporting warm AST/Geometry caching,
 * structured diagnostics, multi-view offscreen rendering, section cuts, and batch exports.
 */
class McpSession
{
public:
  explicit McpSession(std::filesystem::path original_path);
  ~McpSession();

  McpSession(const McpSession&) = delete;
  McpSession& operator=(const McpSession&) = delete;

  /*!
   * Dispatch a single JSON-RPC 2.0 request/notification.
   * Returns a null nlohmann::json for notifications that require no response.
   */
  nlohmann::json handleJsonRpc(const nlohmann::json& req);

  void clearCache();

private:
  struct CapturedOutput {
    nlohmann::json diagnostics = nlohmann::json::array();
    nlohmann::json echo = nlohmann::json::array();
    bool has_error = false;
  };

  struct EvaluationResult {
    bool ok = false;
    bool cache_hit = false;
    double eval_ms = 0.0;
    std::string error;
    std::shared_ptr<const Geometry> root_geom;
    std::shared_ptr<const AbstractNode> root_node;
    std::string doc_root;
    std::shared_ptr<SourceFile> root_file;
    nlohmann::json diagnostics = nlohmann::json::array();
    nlohmann::json echo = nlohmann::json::array();
  };

  struct CachedEvaluation {
    bool valid = false;
    bool has_inline_source = false;
    std::filesystem::path file_path;
    int64_t file_mtime = 0;
    uintmax_t file_size = 0;
    int64_t dep_mtime = 0;
    std::string source_text;
    std::string params_scad;
    std::string backend;
    double eval_ms = 0.0;
    std::shared_ptr<SourceFile> root_file;
    std::shared_ptr<const AbstractNode> root_node;
    std::string doc_root;
    std::shared_ptr<const Geometry> root_geom;
    std::shared_ptr<ExtractedParts> extracted_parts;
    nlohmann::json diagnostics = nlohmann::json::array();
    nlohmann::json echo = nlohmann::json::array();
  };

  EvaluationResult evaluateModel(const nlohmann::json& args, bool instantiate_only = false);
  std::shared_ptr<ExtractedParts> getOrExtractParts(const EvaluationResult& eval);
  OffscreenView *getOrCreateWarmView(uint32_t width, uint32_t height, std::string& err);
  void releaseWarmView();

  nlohmann::json toolInspectGeometry(const nlohmann::json& args);
  nlohmann::json toolRenderViews(const nlohmann::json& args);
  nlohmann::json toolExportModel(const nlohmann::json& args);
  nlohmann::json toolListParameters(const nlohmann::json& args);
  nlohmann::json toolValidateScad(const nlohmann::json& args);
  nlohmann::json toolClearCache();
  nlohmann::json toolGenerateBom(const nlohmann::json& args);
  nlohmann::json toolCheckInterference(const nlohmann::json& args);
  nlohmann::json toolCheckFramePerimeter(const nlohmann::json& args);
  nlohmann::json toolExportParts(const nlohmann::json& args);
  nlohmann::json toolExportCncPlates(const nlohmann::json& args);
  nlohmann::json toolInspectCadFile(const nlohmann::json& args);

  static nlohmann::json buildToolSchemas();

  struct ParsedAstCache {
    bool valid = false;
    std::filesystem::path file_path;
    int64_t file_mtime = 0;
    uintmax_t file_size = 0;
    int64_t dep_mtime = 0;
    std::shared_ptr<SourceFile> root_file;
  };

  std::filesystem::path original_path_;
  CachedEvaluation cache_;
  ParsedAstCache parsed_cache_;
  std::unique_ptr<OffscreenView> warm_offscreen_view_;
  uint32_t warm_view_width_ = 0;
  uint32_t warm_view_height_ = 0;
};

/*!
 * Run the JSON-RPC 2.0 MCP server over stdin/stdout (newline-delimited JSON).
 * Duplicates stdout FD 1 before redirecting FD 1 -> stderr so stray library logs
 * never corrupt the JSON-RPC protocol stream.
 */
int runMcpStdioServer(const std::filesystem::path& original_path);

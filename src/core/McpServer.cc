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

#include "Feature.h"
#include "core/McpServer.h"

#include <Eigen/Core>
#include <algorithm>
#include <boost/algorithm/string/case_conv.hpp>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

#include "core/BuiltinContext.h"
#include "core/Context.h"
#include "core/EvaluationSession.h"
#include "core/PartNode.h"
#include "core/RenderVariables.h"
#include "core/ScopeContext.h"
#include "core/SourceFile.h"
#include "core/SourceFileCache.h"
#include "core/Tree.h"
#include "core/customizer/CommentParser.h"
#include "core/node.h"
#include "geometry/CncPlateExporter.h"
#include "geometry/Geometry.h"
#include "geometry/GeometryCache.h"
#include "geometry/GeometryEvaluator.h"
#include "geometry/GeometryInspector.h"
#include "geometry/GeometryUtils.h"
#include "geometry/PartAnalyzer.h"
#include "geometry/PolySet.h"
#ifdef ENABLE_MANIFOLD
#include "geometry/manifold/manifoldutils.h"
#endif
#include "glview/Camera.h"
#include "glview/CsgInfo.h"
#ifndef NULLGL
#include "glview/LeafVBOCache.h"
#ifdef ENABLE_OPENCSG
#include "glview/preview/OpenCSGRenderer.h"
#endif
#include "glview/preview/ThrownTogetherRenderer.h"
#endif
#include "glview/OffscreenView.h"
#include "glview/RenderSettings.h"
#include "glview/StudioRenderer.h"
#include "io/export.h"
#include "io/fileutils.h"
#include "io/import_step.h"
#include "openscad.h"
#include "utils/printutils.h"
#include "utils/scope_guard.hpp"
#include "version.h"

namespace fs = std::filesystem;

namespace {

bool isValidScadIdentifier(const std::string& key)
{
  if (key.empty()) return false;
  const unsigned char first = static_cast<unsigned char>(key[0]);
  if (!(std::isalpha(first) || first == '_' || first == '$')) {
    return false;
  }
  for (size_t i = 1; i < key.size(); ++i) {
    const unsigned char ch = static_cast<unsigned char>(key[i]);
    if (!(std::isalnum(ch) || ch == '_' || ch == '$')) {
      return false;
    }
  }
  return true;
}

std::string escapeScadString(const std::string& s)
{
  std::string out;
  out.reserve(s.size() + 2);
  out.push_back('"');
  for (const char ch : s) {
    switch (ch) {
    case '\\': out += "\\\\"; break;
    case '"':  out += "\\\""; break;
    case '\n': out += "\\n"; break;
    case '\r': out += "\\r"; break;
    case '\t': out += "\\t"; break;
    default:   out.push_back(ch); break;
    }
  }
  out.push_back('"');
  return out;
}

std::string jsonValueToScadLiteral(const nlohmann::json& val, const std::string& key)
{
  if (val.is_null()) {
    return "undef";
  }
  if (val.is_boolean()) {
    return val.get<bool>() ? "true" : "false";
  }
  if (val.is_number_integer()) {
    return std::to_string(val.get<int64_t>());
  }
  if (val.is_number_unsigned()) {
    return std::to_string(val.get<uint64_t>());
  }
  if (val.is_number_float()) {
    const double d = val.get<double>();
    if (!std::isfinite(d)) {
      throw std::invalid_argument("Non-finite number for parameter '" + key + "'");
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::setprecision(17) << d;
    return oss.str();
  }
  if (val.is_string()) {
    return escapeScadString(val.get<std::string>());
  }
  if (val.is_array()) {
    std::string out = "[";
    for (size_t i = 0; i < val.size(); ++i) {
      if (i > 0) out += ", ";
      out += jsonValueToScadLiteral(val[i], key);
    }
    out += "]";
    return out;
  }
  throw std::invalid_argument("Unsupported JSON object value for parameter '" + key + "'");
}

std::string severityForGroup(message_group group)
{
  switch (group) {
  case message_group::Error:
  case message_group::Export_Error:
  case message_group::UI_Error:
  case message_group::Parser_Error:   return "error";
  case message_group::Warning:
  case message_group::UI_Warning:
  case message_group::Font_Warning:
  case message_group::Export_Warning: return "warning";
  case message_group::Deprecated:     return "deprecated";
  case message_group::Echo:           return "echo";
  default:                            return "info";
  }
}

class ScopedMessageCapture
{
public:
  ScopedMessageCapture() : prev_handler_(outputhandler), prev_data_(outputhandler_data)
  {
    set_output_handler(&ScopedMessageCapture::onMessage, nullptr, this);
  }

  ~ScopedMessageCapture() { set_output_handler(prev_handler_, nullptr, prev_data_); }

  ScopedMessageCapture(const ScopedMessageCapture&) = delete;
  ScopedMessageCapture& operator=(const ScopedMessageCapture&) = delete;

  nlohmann::json diagnostics = nlohmann::json::array();
  nlohmann::json echo = nlohmann::json::array();
  bool has_error = false;

private:
  static void onMessage(const Message& msg, void *userdata)
  {
    auto *self = static_cast<ScopedMessageCapture *>(userdata);
    if (msg.group == message_group::HtmlLink) {
      return;
    }
    if (msg.group == message_group::Echo) {
      nlohmann::json item = {{"message", msg.msg}};
      if (!msg.loc.isNone()) {
        item["file"] = msg.loc.fileName();
        item["line"] = msg.loc.firstLine();
      }
      self->echo.push_back(std::move(item));
      return;
    }

    const std::string sev = severityForGroup(msg.group);
    if (sev == "error") {
      self->has_error = true;
    }
    nlohmann::json diag = {
      {"severity", sev},
      {"group", msg.group == message_group::NONE ? "NONE" : getGroupName(msg.group)},
      {"message", msg.msg},
    };
    if (!msg.loc.isNone()) {
      diag["file"] = msg.loc.fileName();
      diag["line"] = msg.loc.firstLine();
      diag["column"] = msg.loc.firstColumn();
      diag["end_line"] = msg.loc.lastLine();
      diag["end_column"] = msg.loc.lastColumn();
    }
    self->diagnostics.push_back(std::move(diag));
  }

  OutputHandlerFunc *prev_handler_;
  void *prev_data_;
};

class ScopedCwd
{
public:
  ScopedCwd(const fs::path& target, const fs::path& fallback_restore)
  {
    std::error_code ec;
    restore_ = fs::current_path(ec);
    if (ec || restore_.empty()) {
      restore_ = fallback_restore;
    }
    if (!target.empty()) {
      fs::current_path(target, ec);
    }
  }
  ~ScopedCwd()
  {
    if (!restore_.empty()) {
      std::error_code ec;
      fs::current_path(restore_, ec);
    }
  }

private:
  fs::path restore_;
};

std::string resolveBackendString(const nlohmann::json& args)
{
  std::string backend = "manifold";
  if (args.contains("backend") && args["backend"].is_string()) {
    backend = args["backend"].get<std::string>();
    boost::algorithm::to_lower(backend);
  }
  return backend;
}

bool applyBackendSetting(const std::string& backend_str, std::string& err)
{
  if (backend_str.empty() || backend_str == "manifold") {
    RenderSettings::inst()->backend3D = RenderBackend3D::ManifoldBackend;
    return true;
  }
  if (backend_str == "cgal") {
    RenderSettings::inst()->backend3D = RenderBackend3D::CGALBackend;
    return true;
  }
  err = "Unknown backend '" + backend_str + "' (expected 'manifold' or 'cgal')";
  return false;
}

struct ViewPreset {
  const char *name;
  double vpr[3];
};

const ViewPreset VIEW_PRESETS[] = {
  {"gui", {55.0, 0.0, 25.0}},    {"iso", {55.0, 0.0, 25.0}},   {"iso_back", {55.0, 0.0, 205.0}},
  {"front", {90.0, 0.0, 0.0}},   {"rear", {90.0, 0.0, 180.0}}, {"top", {0.0, 0.0, 0.0}},
  {"bottom", {180.0, 0.0, 0.0}}, {"right", {90.0, 0.0, 90.0}}, {"left", {90.0, 0.0, 270.0}},
};

const ViewPreset *findViewPreset(const std::string& name)
{
  const std::string lower = boost::algorithm::to_lower_copy(name);
  for (const auto& preset : VIEW_PRESETS) {
    if (lower == preset.name) return &preset;
  }
  return nullptr;
}

bool parseImgSize(const nlohmann::json& args, unsigned int& width, unsigned int& height,
                  std::string& err)
{
  if (!args.contains("imgsize") || args["imgsize"].is_null()) {
    return true;
  }
  const auto& sz = args["imgsize"];
  if (sz.is_array() && sz.size() == 2 && sz[0].is_number() && sz[1].is_number()) {
    const int w = sz[0].get<int>();
    const int h = sz[1].get<int>();
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192) {
      err = "imgsize dimensions must be between 1 and 8192";
      return false;
    }
    width = static_cast<unsigned int>(w);
    height = static_cast<unsigned int>(h);
    return true;
  }
  if (sz.is_string()) {
    const std::string s = sz.get<std::string>();
    const auto comma = s.find(',');
    if (comma != std::string::npos) {
      try {
        const int w = std::stoi(s.substr(0, comma));
        const int h = std::stoi(s.substr(comma + 1));
        if (w > 0 && h > 0 && w <= 8192 && h <= 8192) {
          width = static_cast<unsigned int>(w);
          height = static_cast<unsigned int>(h);
          return true;
        }
      } catch (...) {
      }
    }
    err = "Invalid imgsize string (expected 'W,H')";
    return false;
  }
  err = "imgsize must be [width, height] or 'W,H'";
  return false;
}

bool configureCustomCamera(const nlohmann::json& camJson, Camera& cam, std::string& err)
{
  if (camJson.is_array()) {
    if (camJson.size() != 6 && camJson.size() != 7) {
      err = "camera array must have 6 (eye+center) or 7 (vpt+vpr+dist) numbers";
      return false;
    }
    std::vector<double> vals;
    vals.reserve(camJson.size());
    for (const auto& v : camJson) {
      if (!v.is_number()) {
        err = "camera array elements must be numbers";
        return false;
      }
      vals.push_back(v.get<double>());
    }
    cam.setup(vals);
    return true;
  }
  if (camJson.is_object()) {
    if (camJson.contains("eye") && camJson.contains("center")) {
      const auto& eye = camJson["eye"];
      const auto& ctr = camJson["center"];
      if (!eye.is_array() || eye.size() != 3 || !ctr.is_array() || ctr.size() != 3) {
        err = "camera.eye and camera.center must be 3-element number arrays";
        return false;
      }
      cam.setup({
        eye[0].get<double>(),
        eye[1].get<double>(),
        eye[2].get<double>(),
        ctr[0].get<double>(),
        ctr[1].get<double>(),
        ctr[2].get<double>(),
      });
      return true;
    }
    if (camJson.contains("vpr") && camJson["vpr"].is_array() && camJson["vpr"].size() == 3) {
      cam.setVpr(camJson["vpr"][0].get<double>(), camJson["vpr"][1].get<double>(),
                 camJson["vpr"][2].get<double>());
    }
    if (camJson.contains("vpt") && camJson["vpt"].is_array() && camJson["vpt"].size() == 3) {
      cam.setVpt(camJson["vpt"][0].get<double>(), camJson["vpt"][1].get<double>(),
                 camJson["vpt"][2].get<double>());
      cam.autocenter = false;
    } else {
      cam.autocenter = true;
    }
    if (camJson.contains("vpd") && camJson["vpd"].is_number()) {
      cam.setVpd(camJson["vpd"].get<double>());
      cam.viewall = false;
    } else {
      cam.viewall = true;
    }
    return true;
  }
  err = "camera must be an array or object";
  return false;
}

bool resolveExportFormat(const fs::path& outPath, const nlohmann::json& formatVal, FileFormat& fmt,
                         std::string& err)
{
  if (formatVal.is_string() && !formatVal.get<std::string>().empty()) {
    std::string fmtId = formatVal.get<std::string>();
    boost::algorithm::to_lower(fmtId);
    if (fmtId == "stl") fmtId = "binstl";
    if (!fileformat::fromIdentifier(fmtId, fmt)) {
      err = "Unknown export format '" + fmtId + "'";
      return false;
    }
    return true;
  }
  std::string ext = outPath.has_extension() ? outPath.extension().generic_string().substr(1) : "";
  boost::algorithm::to_lower(ext);
  if (ext.empty()) {
    err = "Output file has no extension and no format was specified";
    return false;
  }
  if (ext == "stl") ext = "binstl";
  if (!fileformat::fromIdentifier(ext, fmt)) {
    err = "Unsupported output extension '." + ext + "'";
    return false;
  }
  return true;
}

std::string sanitizeFilenameToken(const std::string& s)
{
  std::string out;
  out.reserve(s.size());
  for (const unsigned char ch : s) {
    if (std::isalnum(ch) || ch == '-' || ch == '_') {
      out.push_back(static_cast<char>(ch));
    } else {
      out.push_back('_');
    }
  }
  return out.empty() ? "view" : out;
}

size_t countLeafPartInstances(const std::shared_ptr<const AbstractNode>& node)
{
  if (!node) return 0;
  if (dynamic_cast<const PartNode *>(node.get()) != nullptr) {
    size_t childParts = 0;
    for (const auto& ch : node->getChildren()) {
      childParts += countLeafPartInstances(ch);
    }
    return childParts > 0 ? childParts : 1;
  }
  size_t total = 0;
  for (const auto& ch : node->getChildren()) {
    total += countLeafPartInstances(ch);
  }
  return total;
}

}  // namespace

McpSession::McpSession(fs::path original_path) : original_path_(std::move(original_path))
{
  GeometryCache::instance()->setMaxSizeMB(1024);
  Feature::enable_feature("part", true);
}

McpSession::~McpSession()
{
  releaseWarmView();
}

void McpSession::releaseWarmView()
{
#ifndef NULLGL
  if (warm_offscreen_view_) {
    if (warm_offscreen_view_->ctx) {
      warm_offscreen_view_->ctx->makeCurrent();
    }
    warm_offscreen_view_->setRenderer(nullptr);
    warm_offscreen_view_->clearLeafVBOCache();
    warm_offscreen_view_.reset();
  }
#else
  warm_offscreen_view_.reset();
#endif
  warm_view_width_ = 0;
  warm_view_height_ = 0;
}

OffscreenView *McpSession::getOrCreateWarmView(uint32_t width, uint32_t height, std::string& err)
{
#ifdef NULLGL
  (void)width;
  (void)height;
  err = "Preview rendering requires OpenGL (not available in NULLGL build)";
  return nullptr;
#else
  try {
    if (!warm_offscreen_view_ || warm_view_width_ != width || warm_view_height_ != height) {
      releaseWarmView();
      warm_offscreen_view_ = std::make_unique<OffscreenView>(width, height);
      warm_view_width_ = width;
      warm_view_height_ = height;
    }
    if (!warm_offscreen_view_ || !warm_offscreen_view_->ctx ||
        !warm_offscreen_view_->ctx->makeCurrent()) {
      err = "Failed to acquire active OpenGL context";
      releaseWarmView();
      return nullptr;
    }
    if (warm_offscreen_view_->fbo) {
      warm_offscreen_view_->fbo->bind();
    }
    glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    return warm_offscreen_view_.get();
  } catch (const std::exception& ex) {
    err = std::string("Offscreen GL context error: ") + ex.what();
    releaseWarmView();
    return nullptr;
  }
#endif
}

void McpSession::clearCache()
{
  cache_ = CachedEvaluation{};
  parsed_cache_ = ParsedAstCache{};
  releaseWarmView();
  GeometryCache::instance()->clear();
  SourceFileCache::instance()->clear();
}

McpSession::EvaluationResult McpSession::evaluateModel(const nlohmann::json& args, bool instantiate_only)
{
  EvaluationResult res;
  ScopedMessageCapture capture;

  const bool hasFile =
    args.contains("file") && args["file"].is_string() && !args["file"].get<std::string>().empty();
  const bool hasSource = args.contains("source") && args["source"].is_string();
  if (!hasFile && !hasSource) {
    res.error = "Either 'file' or 'source' must be provided";
    return res;
  }

  double renderTime = 0.0;
  std::string paramsScad;
  nlohmann::json nonTimeParams = nlohmann::json::object();
  try {
    if (args.contains("params") && !args["params"].is_null()) {
      if (!args["params"].is_object()) {
        res.error = "params must be a JSON object";
        return res;
      }
      for (auto it = args["params"].begin(); it != args["params"].end(); ++it) {
        if (it.key() == "$t") {
          if (!it.value().is_number()) {
            res.error = "$t must be a finite number";
            return res;
          }
          const double tv = it.value().get<double>();
          if (!std::isfinite(tv)) {
            res.error = "$t must be a finite number";
            return res;
          }
          renderTime = tv;
        } else {
          nonTimeParams[it.key()] = it.value();
        }
      }
      if (!nonTimeParams.empty()) {
        paramsScad = jsonParamsToScadAssignments(nonTimeParams);
      }
    }
  } catch (const std::exception& ex) {
    res.error = ex.what();
    return res;
  }

  std::ostringstream cacheParamsKey;
  cacheParamsKey.imbue(std::locale::classic());
  cacheParamsKey << std::setprecision(17) << renderTime << "\n" << paramsScad;
  const std::string effectiveParamsKey = cacheParamsKey.str();

  const std::string backend = resolveBackendString(args);
  std::string backendErr;
  if (!applyBackendSetting(backend, backendErr)) {
    res.error = backendErr;
    return res;
  }

  fs::path fpath;
  fs::path fparent = original_path_;
  std::string fname = "<inline>";
  std::string baseText;
  int64_t fileMtime = 0;
  uintmax_t fileSize = 0;

  if (hasFile) {
    const fs::path rawPath = fs::u8path(args["file"].get<std::string>());
    fpath = rawPath.is_absolute() ? rawPath : fs_absolute(original_path_ / rawPath);
    fparent = fpath.parent_path();
    fname = fpath.generic_string();
  }

  if (hasSource) {
    baseText = args["source"].get<std::string>();
  } else {
    std::error_code ec;
    if (!fs::exists(fpath, ec) || !fs::is_regular_file(fpath, ec)) {
      res.error = "Input file not found: " + fname;
      return res;
    }
    fileMtime = fs_timestamp(fpath);
    fileSize = fs::file_size(fpath, ec);
  }

  if (!instantiate_only && cache_.valid && cache_.has_inline_source == hasSource &&
      cache_.file_path == fpath && cache_.params_scad == effectiveParamsKey &&
      cache_.backend == backend &&
      (!hasSource ? (cache_.file_mtime == fileMtime && cache_.file_size == fileSize)
                  : (cache_.source_text == baseText))) {
    int64_t depMtime = 0;
    if (cache_.root_file) {
      ScopedCwd depCwd(fparent, original_path_);
      depMtime = static_cast<int64_t>(cache_.root_file->handleDependencies(true));
    }
    if (depMtime <= cache_.dep_mtime) {
      res.ok = true;
      res.cache_hit = true;
      res.eval_ms = 0.0;
      res.root_geom = cache_.root_geom;
      res.root_node = cache_.root_node;
      res.doc_root = cache_.doc_root;
      res.root_file = cache_.root_file;
      res.diagnostics = cache_.diagnostics;
      res.echo = cache_.echo;
      return res;
    }
  }

  const auto startTime = std::chrono::steady_clock::now();
  std::shared_ptr<SourceFile> rootFile;
  int64_t depMtime = 0;

  // Fast AST reuse when inspecting/animating an unchanged file across $t frames
  if (hasFile && !hasSource && paramsScad.empty() && parsed_cache_.valid &&
      parsed_cache_.file_path == fpath && parsed_cache_.file_mtime == fileMtime &&
      parsed_cache_.file_size == fileSize && parsed_cache_.root_file) {
    ScopedCwd depCwd(fparent, original_path_);
    const int64_t curDep = static_cast<int64_t>(parsed_cache_.root_file->handleDependencies(true));
    if (curDep <= parsed_cache_.dep_mtime) {
      rootFile = parsed_cache_.root_file;
      depMtime = curDep;
    }
  }

  if (!rootFile) {
    if (!hasSource) {
      std::ifstream ifs(fpath, std::ios::binary);
      if (!ifs.is_open()) {
        res.error = "Can't open input file: " + fname;
        return res;
      }
      baseText.assign((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    }

    std::string fullText = baseText;
    if (!paramsScad.empty()) {
      fullText += "\n\x03\n" + paramsScad;
    }

    SourceFile *rawRoot = nullptr;
    {
      ScopedCwd parseCwd(fparent, original_path_);
      if (!parse(rawRoot, fullText, fname, fname, false)) {
        delete rawRoot;
        rawRoot = nullptr;
      }
    }
    rootFile.reset(rawRoot);
    if (!rootFile) {
      res.diagnostics = std::move(capture.diagnostics);
      res.echo = std::move(capture.echo);
      res.error = "Failed to parse OpenSCAD source: " + fname;
      return res;
    }

    CommentParser::collectParameters(fullText.c_str(), rootFile.get());
    {
      ScopedCwd depCwd(fparent, original_path_);
      depMtime = static_cast<int64_t>(rootFile->handleDependencies(true));
    }

    if (hasFile && !hasSource && paramsScad.empty()) {
      parsed_cache_.valid = true;
      parsed_cache_.file_path = fpath;
      parsed_cache_.file_mtime = fileMtime;
      parsed_cache_.file_size = fileSize;
      parsed_cache_.dep_mtime = depMtime;
      parsed_cache_.root_file = rootFile;
    }
  }

  std::shared_ptr<AbstractNode> absoluteRootNode;
  std::shared_ptr<const FileContext> fileContext;
  {
    ScopedCwd evalCwd(fparent, original_path_);
    EvaluationSession session{fparent.generic_string()};
    ContextHandle<BuiltinContext> builtinContext{Context::create<BuiltinContext>(&session)};
    RenderVariables renderVars;
    renderVars.preview = instantiate_only;
    renderVars.time = renderTime;
    renderVars.applyToContext(builtinContext);

    AbstractNode::resetIndexCounter();
    absoluteRootNode = rootFile->instantiate(*builtinContext, &fileContext);
  }

  if (!absoluteRootNode) {
    res.diagnostics = std::move(capture.diagnostics);
    res.echo = std::move(capture.echo);
    res.error = "Instantiation produced no root node";
    return res;
  }

  const Location *nextLocation = nullptr;
  std::shared_ptr<const AbstractNode> rootNode = find_root_tag(absoluteRootNode, &nextLocation);
  if (!rootNode) {
    rootNode = absoluteRootNode;
  }
  if (nextLocation) {
    LOG(message_group::Warning, *nextLocation, fparent.generic_string(),
        "More than one Root Modifier (!)");
  }

  if (instantiate_only) {
    const auto elapsed = std::chrono::steady_clock::now() - startTime;
    res.eval_ms = std::chrono::duration<double, std::milli>(elapsed).count();
    res.ok = !capture.has_error;
    res.root_file = std::move(rootFile);
    res.root_node = std::move(rootNode);
    res.doc_root = fparent.generic_string();
    res.diagnostics = std::move(capture.diagnostics);
    res.echo = std::move(capture.echo);
    if (!res.ok) {
      res.error = "Validation reported errors";
    }
    return res;
  }

  std::shared_ptr<const Geometry> rootGeom;
  {
    ScopedCwd geomCwd(fparent, original_path_);
    Tree tree(rootNode, fparent.generic_string());
    GeometryEvaluator geomEvaluator(tree);
    constexpr bool allownef = true;
    rootGeom = geomEvaluator.evaluateGeometry(*tree.root(), allownef);
    if (!rootGeom) {
      rootGeom = std::make_shared<PolySet>(3);
    }
    auto toBackendIfNonEmpty = [](const std::shared_ptr<const Geometry>& g) {
      if (!g || g->isEmpty() || g->getDimension() != 3) return g;
#ifdef ENABLE_MANIFOLD
      if (RenderSettings::inst()->backend3D == RenderBackend3D::ManifoldBackend) {
        auto converted = ManifoldUtils::createManifoldFromGeometryFast(g);
        return (converted && !converted->isEmpty()) ? std::shared_ptr<const Geometry>(converted) : g;
      }
#endif
      auto converted = GeometryUtils::getBackendSpecificGeometry(g);
      return (converted && !converted->isEmpty()) ? converted : g;
    };
    if (rootGeom->getDimension() == 3) {
      if (auto geomlist = std::dynamic_pointer_cast<const GeometryList>(rootGeom)) {
        auto flatlist = geomlist->flatten();
        for (auto& child : flatlist) {
          child.second = toBackendIfNonEmpty(child.second);
        }
        rootGeom = std::make_shared<GeometryList>(flatlist);
      } else {
        rootGeom = toBackendIfNonEmpty(rootGeom);
      }
    }
  }

  const auto elapsed = std::chrono::steady_clock::now() - startTime;
  const double evalMs = std::chrono::duration<double, std::milli>(elapsed).count();

  cache_.valid = true;
  cache_.has_inline_source = hasSource;
  cache_.file_path = fpath;
  cache_.file_mtime = fileMtime;
  cache_.file_size = fileSize;
  cache_.dep_mtime = depMtime;
  cache_.source_text = hasSource ? baseText : "";
  cache_.params_scad = effectiveParamsKey;
  cache_.backend = backend;
  cache_.eval_ms = evalMs;
  cache_.root_file = rootFile;
  cache_.root_node = rootNode;
  cache_.doc_root = fparent.generic_string();
  cache_.root_geom = rootGeom;
  cache_.extracted_parts.reset();
  cache_.diagnostics = capture.diagnostics;
  cache_.echo = capture.echo;

  res.ok = true;
  res.cache_hit = false;
  res.eval_ms = evalMs;
  res.root_file = std::move(rootFile);
  res.root_node = std::move(rootNode);
  res.doc_root = cache_.doc_root;
  res.root_geom = std::move(rootGeom);
  res.diagnostics = std::move(capture.diagnostics);
  res.echo = std::move(capture.echo);
  return res;
}

std::shared_ptr<ExtractedParts> McpSession::getOrExtractParts(const EvaluationResult& eval)
{
  if (cache_.valid && cache_.extracted_parts && cache_.root_node == eval.root_node) {
    return cache_.extracted_parts;
  }
  ScopedCwd partsCwd(fs::u8path(eval.doc_root), original_path_);
  Tree tree(eval.root_node, eval.doc_root);
  GeometryEvaluator evaluator(tree);
  auto extracted = std::make_shared<ExtractedParts>(extractParts(tree, evaluator));
  if (cache_.valid && cache_.root_node == eval.root_node) {
    cache_.extracted_parts = extracted;
  }
  return extracted;
}

nlohmann::json McpSession::toolInspectGeometry(const nlohmann::json& args)
{
  const auto eval = evaluateModel(args);
  if (!eval.ok) {
    return {
      {"ok", false},
      {"error", eval.error},
      {"diagnostics", eval.diagnostics},
      {"echo", eval.echo},
    };
  }
  return {
    {"ok", true},
    {"cache_hit", eval.cache_hit},
    {"eval_ms", eval.eval_ms},
    {"defined_part_instances", countLeafPartInstances(eval.root_node)},
    {"metrics", inspectGeometry(eval.root_geom)},
    {"diagnostics", eval.diagnostics},
    {"echo", eval.echo},
  };
}

nlohmann::json McpSession::toolRenderViews(const nlohmann::json& args)
{
  const bool hasSection = args.contains("section") && !args["section"].is_null();
  std::string effectiveMode;
  if (args.contains("mode") && !args["mode"].is_null()) {
    if (!args["mode"].is_string()) {
      return {{"ok", false},
              {"error", "mode must be 'preview', 'render', 'thrown_together', or 'studio'"}};
    }
    effectiveMode = boost::algorithm::to_lower_copy(args["mode"].get<std::string>());
    if (effectiveMode != "preview" && effectiveMode != "render" && effectiveMode != "thrown_together" &&
        effectiveMode != "studio") {
      return {{"ok", false},
              {"error", "mode must be 'preview', 'render', 'thrown_together', or 'studio'"}};
    }
    if (hasSection && effectiveMode != "render") {
      return {{"ok", false}, {"error", "section cuts require mode='render'"}};
    }
  } else {
    effectiveMode = hasSection ? "render" : "preview";
  }

  const bool usePreviewPipeline =
    (effectiveMode == "preview" || effectiveMode == "thrown_together" || effectiveMode == "studio");
  const auto eval = evaluateModel(args, /*instantiate_only=*/usePreviewPipeline);
  if (!eval.ok) {
    return {
      {"ok", false},
      {"error", eval.error},
      {"diagnostics", eval.diagnostics},
      {"echo", eval.echo},
    };
  }
  if (!usePreviewPipeline && (!eval.root_geom || eval.root_geom->isEmpty())) {
    return {
      {"ok", false},
      {"error", "Cannot render views: evaluated geometry is empty"},
      {"diagnostics", eval.diagnostics},
      {"echo", eval.echo},
    };
  }
  if (usePreviewPipeline && !eval.root_node) {
    return {
      {"ok", false},
      {"error", "Cannot render preview views: AST root node is null"},
      {"diagnostics", eval.diagnostics},
      {"echo", eval.echo},
    };
  }

  std::shared_ptr<const Geometry> targetGeom = eval.root_geom;
  if (hasSection) {
    const auto& sec = args["section"];
    if (!sec.is_object()) {
      return {{"ok", false}, {"error", "section must be an object"}};
    }
    Eigen::Vector3d normal(0.0, 0.0, 0.0);
    double offset = sec.value("offset", 0.0);
    if (sec.contains("normal")) {
      const auto& n = sec["normal"];
      if (!n.is_array() || n.size() != 3) {
        return {{"ok", false}, {"error", "section.normal must be a 3-element array"}};
      }
      normal = Eigen::Vector3d(n[0].get<double>(), n[1].get<double>(), n[2].get<double>());
    } else if (sec.contains("axis") && sec["axis"].is_string()) {
      const std::string axis = boost::algorithm::to_lower_copy(sec["axis"].get<std::string>());
      const bool flip = sec.value("flip", false);
      const double sign = flip ? 1.0 : -1.0;
      if (axis == "x") {
        normal = Eigen::Vector3d(sign, 0.0, 0.0);
      } else if (axis == "y") {
        normal = Eigen::Vector3d(0.0, sign, 0.0);
      } else if (axis == "z") {
        normal = Eigen::Vector3d(0.0, 0.0, sign);
      } else {
        return {{"ok", false}, {"error", "section.axis must be 'x', 'y', or 'z'"}};
      }
      offset = sign * offset;
    } else {
      return {{"ok", false}, {"error", "section requires either 'axis' or 'normal'"}};
    }
    targetGeom = applySectionCut(targetGeom, normal, offset);
    if (!targetGeom || targetGeom->isEmpty()) {
      return {
        {"ok", false},
        {"error", "Section cut produced empty geometry"},
        {"diagnostics", eval.diagnostics},
        {"echo", eval.echo},
      };
    }
  }

  unsigned int width = (effectiveMode == "studio") ? 1920u : 800u;
  unsigned int height = (effectiveMode == "studio") ? 1080u : 600u;
  std::string imgErr;
  if (!parseImgSize(args, width, height, imgErr)) {
    return {{"ok", false}, {"error", imgErr}};
  }

  StudioRenderOptions studioOpts;
  studioOpts.width = width;
  studioOpts.height = height;
  studioOpts.show_edges = args.value("edges", false);
  if (args.contains("studio") && !args["studio"].is_null()) {
    if (!args["studio"].is_object()) {
      return {{"ok", false}, {"error", "studio must be an object"}};
    }
    const auto& s = args["studio"];
    if (s.contains("backdrop") && !s["backdrop"].is_null()) {
      if (!s["backdrop"].is_string()) {
        return {{"ok", false}, {"error", "studio.backdrop must be a string"}};
      }
      studioOpts.backdrop = boost::algorithm::to_lower_copy(s["backdrop"].get<std::string>());
      if (!StudioRenderOptions::isValidBackdrop(studioOpts.backdrop)) {
        return {
          {"ok", false},
          {"error",
           "studio.backdrop must be 'studio_dark', 'studio_light', 'studio_crimson', or 'transparent'"}};
      }
    }
    if (s.contains("lighting") && !s["lighting"].is_null()) {
      if (!s["lighting"].is_string()) {
        return {{"ok", false}, {"error", "studio.lighting must be a string"}};
      }
      studioOpts.lighting = boost::algorithm::to_lower_copy(s["lighting"].get<std::string>());
      if (!StudioRenderOptions::isValidLighting(studioOpts.lighting)) {
        return {{"ok", false},
                {"error", "studio.lighting must be 'three_point', 'dramatic', or 'bright'"}};
      }
    }
    if (s.contains("ssaa") && !s["ssaa"].is_null()) {
      if (!s["ssaa"].is_number_integer()) {
        return {{"ok", false}, {"error", "studio.ssaa must be an integer between 1 and 4"}};
      }
      const int ssaaVal = s["ssaa"].get<int>();
      if (ssaaVal < 1 || ssaaVal > 4) {
        return {{"ok", false}, {"error", "studio.ssaa must be between 1 and 4"}};
      }
      studioOpts.ssaa = ssaaVal;
    }
    if (s.contains("floor_shadow") && !s["floor_shadow"].is_null()) {
      if (!s["floor_shadow"].is_boolean()) {
        return {{"ok", false}, {"error", "studio.floor_shadow must be a boolean"}};
      }
      studioOpts.floor_shadow = s["floor_shadow"].get<bool>();
    }
    if (s.contains("floor_reflection") && !s["floor_reflection"].is_null()) {
      if (!s["floor_reflection"].is_boolean()) {
        return {{"ok", false}, {"error", "studio.floor_reflection must be a boolean"}};
      }
      studioOpts.floor_reflection = s["floor_reflection"].get<bool>();
    }
  }

  fs::path outDir;
  if (args.contains("out_dir") && args["out_dir"].is_string() &&
      !args["out_dir"].get<std::string>().empty()) {
    const fs::path raw = fs::u8path(args["out_dir"].get<std::string>());
    outDir = raw.is_absolute() ? raw : fs_absolute(original_path_ / raw);
  } else {
    outDir = fs::temp_directory_path() / "openscad-renders";
  }
  std::error_code dirEc;
  fs::create_directories(outDir, dirEc);
  if (dirEc) {
    return {{"ok", false}, {"error", "Failed to create out_dir: " + dirEc.message()}};
  }

  const std::string prefix = args.value("prefix", std::string("view"));

  ViewOptions viewOptions;
  if (usePreviewPipeline) {
    viewOptions.previewer =
      (effectiveMode == "thrown_together") ? Previewer::THROWNTOGETHER : Previewer::OPENCSG;
    viewOptions.renderer =
      (effectiveMode == "thrown_together") ? RenderType::THROWNTOGETHER : RenderType::OPENCSG;
  } else {
    viewOptions.renderer = RenderType::BACKEND_SPECIFIC;
  }
  viewOptions["axes"] = args.value("axes", false);
  viewOptions["edges"] = args.value("edges", false);
  viewOptions["scales"] = args.value("scales", false);
  viewOptions["crosshairs"] = false;

  const std::string prevColorscheme = RenderSettings::inst()->colorscheme;
  const auto restoreColorscheme = sg::make_scope_guard(
    [&prevColorscheme]() { RenderSettings::inst()->colorscheme = prevColorscheme; });
  if (args.contains("colorscheme") && args["colorscheme"].is_string() &&
      !args["colorscheme"].get<std::string>().empty()) {
    set_render_color_scheme(args["colorscheme"].get<std::string>(), false);
  }

  Camera::ProjectionType projType = Camera::ProjectionType::PERSPECTIVE;
  if (args.contains("projection") && args["projection"].is_string()) {
    const std::string p = boost::algorithm::to_lower_copy(args["projection"].get<std::string>());
    if (p == "o" || p == "ortho" || p == "orthogonal") {
      projType = Camera::ProjectionType::ORTHOGONAL;
    }
  }

  std::vector<std::string> viewNames;
  const bool hasCustomCam = args.contains("camera") && !args["camera"].is_null();
  if (args.contains("views") && args["views"].is_array() && !args["views"].empty()) {
    for (const auto& v : args["views"]) {
      if (!v.is_string()) {
        return {{"ok", false}, {"error", "views elements must be strings"}};
      }
      viewNames.push_back(v.get<std::string>());
    }
  } else if (hasCustomCam) {
    viewNames.emplace_back("custom");
  } else {
    viewNames = {"iso", "front", "top", "right"};
  }

  const auto renderStart = std::chrono::steady_clock::now();
  nlohmann::json renderedViews = nlohmann::json::array();

  auto setupCamForView = [&](const std::string& vname, Camera& cam, std::string& err) -> bool {
    cam.pixel_width = width;
    cam.pixel_height = height;
    cam.setProjection(projType);
    if (hasCustomCam && viewNames.size() == 1 && vname == "custom") {
      return configureCustomCamera(args["camera"], cam, err);
    }
    const ViewPreset *preset = findViewPreset(vname);
    if (!preset) {
      err = "Unknown view preset '" + vname + "'";
      return false;
    }
    cam.setVpr(preset->vpr[0], preset->vpr[1], preset->vpr[2]);
    cam.autocenter = true;
    cam.viewall = true;
    return true;
  };

  size_t vboHitsDelta = 0;
  size_t vboMissesDelta = 0;

  if (usePreviewPipeline) {
#ifdef NULLGL
    return {{"ok", false},
            {"error", "Preview rendering requires OpenGL (not available in NULLGL build)"}};
#else
    ScopedCwd previewCwd(fs::u8path(eval.doc_root), original_path_);
    Tree tree(eval.root_node, eval.doc_root);
    std::string viewErr;
    OffscreenView *warmView = getOrCreateWarmView(width, height, viewErr);
    if (!warmView) {
      return {{"ok", false}, {"error", viewErr}};
    }
    LeafVBOCache *vboCache = warmView->leafVBOCache();
    const size_t hitsBefore = vboCache ? vboCache->hits() : 0;
    const size_t missesBefore = vboCache ? vboCache->misses() : 0;

    std::shared_ptr<Renderer> previewRenderer;
    const auto cleanupRenderer = sg::make_scope_guard([warmView, &previewRenderer]() {
      if (warmView) {
        warmView->setRenderer(nullptr);
      }
      previewRenderer.reset();
    });

    if (effectiveMode != "studio") {
      CsgInfo csgInfo;
      csgInfo.compile_products(tree);
      if (viewOptions.previewer == Previewer::OPENCSG) {
#ifdef ENABLE_OPENCSG
        previewRenderer = std::make_shared<OpenCSGRenderer>(
          csgInfo.root_products, csgInfo.highlights_products, csgInfo.background_products);
        OpenCSG::setContext(warmView->opencsg_id);
        OpenCSG::setOption(OpenCSG::OffscreenSetting, OpenCSG::FrameBufferObject);
#else
        return {{"ok", false}, {"error", "This build has OpenCSG disabled"}};
#endif
      } else {
        previewRenderer = std::make_shared<ThrownTogetherRenderer>(
          csgInfo.root_products, csgInfo.highlights_products, csgInfo.background_products);
      }
      warmView->setRenderer(previewRenderer);
      warmView->setColorScheme(RenderSettings::inst()->colorscheme);
      warmView->setShowAxes(viewOptions["axes"]);
      warmView->setShowScaleProportional(viewOptions["scales"]);
      warmView->setShowEdges(viewOptions["edges"]);
      warmView->setShowCrosshairs(false);
    }

    for (size_t vi = 0; vi < viewNames.size(); ++vi) {
      const std::string& vname = viewNames[vi];
      Camera cam;
      std::string camErr;
      if (!setupCamForView(vname, cam, camErr)) {
        return {{"ok", false}, {"error", camErr}};
      }

      const fs::path outPath =
        outDir / (sanitizeFilenameToken(prefix) + "_" + sanitizeFilenameToken(vname) + ".png");
      std::ofstream ofs(outPath, std::ios::out | std::ios::binary);
      if (!ofs.is_open()) {
        return {{"ok", false}, {"error", "Failed to open output PNG: " + outPath.generic_string()}};
      }

      if (effectiveMode == "studio") {
        std::string studioErr;
        if (!renderStudioPng(tree, cam, studioOpts, ofs, studioErr, warmView)) {
          return {{"ok", false},
                  {"error", "Studio PNG render failed for view '" + vname + "': " + studioErr}};
        }
      } else {
        if (previewRenderer && cam.viewall) {
          cam.viewAll(previewRenderer->getBoundingBox());
        }
        warmView->setCamera(cam);
        warmView->paintGL();
        if (!export_png(*warmView, ofs)) {
          return {{"ok", false}, {"error", "Failed writing preview PNG for view '" + vname + "'"}};
        }
      }
      ofs.close();
      renderedViews.push_back({
        {"view", vname},
        {"path", outPath.generic_string()},
        {"width", width},
        {"height", height},
      });
    }

    if (vboCache) {
      vboHitsDelta = vboCache->hits() - hitsBefore;
      vboMissesDelta = vboCache->misses() - missesBefore;
    }
#endif
  } else {
    for (const auto& vname : viewNames) {
      Camera cam;
      std::string camErr;
      if (!setupCamForView(vname, cam, camErr)) {
        return {{"ok", false}, {"error", camErr}};
      }

      const fs::path outPath =
        outDir / (sanitizeFilenameToken(prefix) + "_" + sanitizeFilenameToken(vname) + ".png");
      std::ofstream ofs(outPath, std::ios::out | std::ios::binary);
      if (!ofs.is_open()) {
        return {{"ok", false}, {"error", "Failed to open output PNG: " + outPath.generic_string()}};
      }
      if (!export_png(targetGeom, viewOptions, cam, ofs)) {
        return {{"ok", false}, {"error", "Offscreen PNG render failed for view '" + vname + "'"}};
      }
      ofs.close();
      renderedViews.push_back({
        {"view", vname},
        {"path", outPath.generic_string()},
        {"width", width},
        {"height", height},
      });
    }
  }

  const double renderMs =
    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - renderStart).count();

  nlohmann::json result = {
    {"ok", true},
    {"mode", effectiveMode},
    {"cache_hit", eval.cache_hit},
    {"eval_ms", eval.eval_ms},
    {"render_ms", renderMs},
    {"views", std::move(renderedViews)},
    {"diagnostics", eval.diagnostics},
    {"echo", eval.echo},
  };
  if (usePreviewPipeline) {
    result["vbo_cache_hits"] = vboHitsDelta;
    result["vbo_cache_misses"] = vboMissesDelta;
  }
  return result;
}

nlohmann::json McpSession::toolExportModel(const nlohmann::json& args)
{
  auto runSingleExport = [&](const nlohmann::json& evalArgs, const std::string& name,
                             const fs::path& rawOutPath,
                             const nlohmann::json& fmtVal) -> nlohmann::json {
    const fs::path outPath =
      rawOutPath.is_absolute() ? rawOutPath : fs_absolute(original_path_ / rawOutPath);
    FileFormat fmt;
    std::string fmtErr;
    if (!resolveExportFormat(outPath, fmtVal, fmt, fmtErr)) {
      return {{"name", name}, {"path", outPath.generic_string()}, {"ok", false}, {"error", fmtErr}};
    }

    const auto eval = evaluateModel(evalArgs);
    if (!eval.ok) {
      return {
        {"name", name},        {"path", outPath.generic_string()}, {"ok", false},
        {"error", eval.error}, {"diagnostics", eval.diagnostics},  {"echo", eval.echo},
      };
    }

    const int expectedDim = fileformat::is3D(fmt) ? 3 : fileformat::is2D(fmt) ? 2 : 0;
    if (expectedDim > 0) {
      if (!eval.root_geom || eval.root_geom->isEmpty()) {
        return {
          {"name", name},
          {"path", outPath.generic_string()},
          {"ok", false},
          {"error", "Current top level object is empty"},
          {"diagnostics", eval.diagnostics},
        };
      }
      if (static_cast<int>(eval.root_geom->getDimension()) != expectedDim) {
        return {
          {"name", name},
          {"path", outPath.generic_string()},
          {"ok", false},
          {"error", "Geometry dimension does not match export format"},
          {"diagnostics", eval.diagnostics},
        };
      }
    }

    std::error_code dirEc;
    if (!outPath.parent_path().empty()) {
      fs::create_directories(outPath.parent_path(), dirEc);
      if (dirEc) {
        return {
          {"name", name},
          {"path", outPath.generic_string()},
          {"ok", false},
          {"error", "Failed to create output directory: " + dirEc.message()},
        };
      }
    }

    Camera cam;
    CmdLineExportOptions exportOpts;
    const std::string srcName = evalArgs.value("file", std::string("<inline>"));
    ExportInfo exportInfo = createExportInfo(fmt, fileformat::info(fmt), srcName, &cam, exportOpts);
    const bool exported = exportFileByName(eval.root_geom, outPath.generic_string(), exportInfo);
    if (!exported) {
      return {
        {"name", name}, {"path", outPath.generic_string()}, {"format", fileformat::info(fmt).identifier},
        {"ok", false},  {"error", "Export failed"},         {"diagnostics", eval.diagnostics},
      };
    }

    return {
      {"name", name},
      {"path", outPath.generic_string()},
      {"format", fileformat::info(fmt).identifier},
      {"ok", true},
      {"cache_hit", eval.cache_hit},
      {"eval_ms", eval.eval_ms},
      {"metrics", inspectGeometry(eval.root_geom)},
      {"diagnostics", eval.diagnostics},
      {"echo", eval.echo},
    };
  };

  if (args.contains("variants") && args["variants"].is_array() && !args["variants"].empty()) {
    nlohmann::json exports = nlohmann::json::array();
    bool allOk = true;
    for (size_t i = 0; i < args["variants"].size(); ++i) {
      const auto& v = args["variants"][i];
      if (!v.is_object() || !v.contains("output") || !v["output"].is_string()) {
        return {{"ok", false}, {"error", "Each variant must be an object with an 'output' path"}};
      }
      nlohmann::json evalArgs = args;
      if (v.contains("params") && !v["params"].is_null()) {
        if (evalArgs.contains("params") && evalArgs["params"].is_object() && v["params"].is_object()) {
          evalArgs["params"].merge_patch(v["params"]);
        } else {
          evalArgs["params"] = v["params"];
        }
      }
      const std::string vname = v.value("name", "variant_" + std::to_string(i));
      const nlohmann::json fmtVal = v.contains("format") ? v["format"] : nlohmann::json(nullptr);
      auto item = runSingleExport(evalArgs, vname, fs::u8path(v["output"].get<std::string>()), fmtVal);
      if (!item.value("ok", false)) allOk = false;
      exports.push_back(std::move(item));
    }
    return {
      {"ok", allOk},
      {"exports", std::move(exports)},
    };
  }

  if (!args.contains("output") || !args["output"].is_string() ||
      args["output"].get<std::string>().empty()) {
    return {{"ok", false}, {"error", "Either 'output' or non-empty 'variants' is required"}};
  }
  const nlohmann::json fmtVal = args.contains("format") ? args["format"] : nlohmann::json(nullptr);
  auto single = runSingleExport(args, "default", fs::u8path(args["output"].get<std::string>()), fmtVal);
  single["exports"] = nlohmann::json::array({single});
  return single;
}

nlohmann::json McpSession::toolListParameters(const nlohmann::json& args)
{
  ScopedMessageCapture capture;
  const bool hasFile =
    args.contains("file") && args["file"].is_string() && !args["file"].get<std::string>().empty();
  const bool hasSource = args.contains("source") && args["source"].is_string();
  if (!hasFile && !hasSource) {
    return {{"ok", false}, {"error", "Either 'file' or 'source' must be provided"}};
  }

  fs::path fpath;
  fs::path fparent = original_path_;
  std::string fname = "<inline>";
  std::string text;
  if (hasFile) {
    const fs::path raw = fs::u8path(args["file"].get<std::string>());
    fpath = raw.is_absolute() ? raw : fs_absolute(original_path_ / raw);
    fparent = fpath.parent_path();
    fname = fpath.generic_string();
  }
  if (hasSource) {
    text = args["source"].get<std::string>();
  } else {
    std::ifstream ifs(fpath, std::ios::binary);
    if (!ifs.is_open()) {
      return {{"ok", false}, {"error", "Can't open input file: " + fname}};
    }
    text.assign((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
  }

  SourceFile *rawRoot = nullptr;
  {
    ScopedCwd parseCwd(fparent, original_path_);
    if (!parse(rawRoot, text, fname, fname, false)) {
      delete rawRoot;
      rawRoot = nullptr;
    }
  }
  std::unique_ptr<SourceFile> rootFile(rawRoot);
  if (!rootFile) {
    return {
      {"ok", false},
      {"error", "Failed to parse OpenSCAD source"},
      {"diagnostics", capture.diagnostics},
    };
  }

  CommentParser::collectParameters(text.c_str(), rootFile.get());
  std::ostringstream oss;
  export_param(rootFile.get(), fpath.empty() ? fs::path("inline.scad") : fpath, oss);
  nlohmann::json paramDoc = nlohmann::json::parse(oss.str(), nullptr, false);
  if (paramDoc.is_discarded()) {
    paramDoc = nlohmann::json::object();
  }

  return {
    {"ok", true},
    {"title", paramDoc.value("title", std::string("Unnamed"))},
    {"parameters", paramDoc.contains("parameters") ? paramDoc["parameters"] : nlohmann::json::array()},
    {"diagnostics", capture.diagnostics},
  };
}

nlohmann::json McpSession::toolValidateScad(const nlohmann::json& args)
{
  const auto eval = evaluateModel(args, /*instantiate_only=*/true);
  return {
    {"ok", eval.ok},
    {"valid", eval.ok},
    {"eval_ms", eval.eval_ms},
    {"error", eval.ok ? nlohmann::json(nullptr) : nlohmann::json(eval.error)},
    {"diagnostics", eval.diagnostics},
    {"echo", eval.echo},
  };
}

nlohmann::json McpSession::toolClearCache()
{
  clearCache();
  return {{"ok", true}, {"cleared", true}};
}

nlohmann::json McpSession::toolGenerateBom(const nlohmann::json& args)
{
  std::optional<size_t> sldmatLoaded;
  if (args.contains("sldmat_file") && args["sldmat_file"].is_string() &&
      !args["sldmat_file"].get<std::string>().empty()) {
    const fs::path raw = fs::u8path(args["sldmat_file"].get<std::string>());
    const fs::path sldPath = raw.is_absolute() ? raw : fs_absolute(original_path_ / raw);
    size_t loaded = 0;
    std::string err;
    if (!loadSldmatMaterials(sldPath, loaded, err)) {
      return {{"ok", false}, {"error", err}};
    }
    sldmatLoaded = loaded;
    cache_.extracted_parts.reset();
  }

  if (args.value("list_materials", false) &&
      !(args.contains("file") && args["file"].is_string() && !args["file"].get<std::string>().empty()) &&
      !(args.contains("source") && args["source"].is_string())) {
    nlohmann::json resp = {{"ok", true}, {"materials", listPartMaterials()}};
    if (sldmatLoaded) resp["sldmat_loaded_count"] = *sldmatLoaded;
    return resp;
  }

  const auto eval = evaluateModel(args);
  if (!eval.ok) {
    return {
      {"ok", false},
      {"error", eval.error},
      {"diagnostics", eval.diagnostics},
      {"echo", eval.echo},
    };
  }

  const auto parts = getOrExtractParts(eval);
  nlohmann::json report = generateBomReport(*parts, original_path_, args);
  report["cache_hit"] = eval.cache_hit;
  report["eval_ms"] = eval.eval_ms;
  report["diagnostics"] = eval.diagnostics;
  report["echo"] = eval.echo;
  if (sldmatLoaded) report["sldmat_loaded_count"] = *sldmatLoaded;
  if (args.value("list_materials", false)) {
    report["materials"] = listPartMaterials();
  }
  return report;
}

nlohmann::json McpSession::toolCheckInterference(const nlohmann::json& args)
{
  const auto eval = evaluateModel(args);
  if (!eval.ok) {
    return {
      {"ok", false},
      {"error", eval.error},
      {"diagnostics", eval.diagnostics},
      {"echo", eval.echo},
    };
  }

  const auto parts = getOrExtractParts(eval);
  nlohmann::json report = checkInterference(*parts, args);
  report["cache_hit"] = eval.cache_hit;
  report["eval_ms"] = eval.eval_ms;
  report["diagnostics"] = eval.diagnostics;
  report["echo"] = eval.echo;
  return report;
}

nlohmann::json McpSession::toolCheckFramePerimeter(const nlohmann::json& args)
{
  const auto eval = evaluateModel(args);
  if (!eval.ok) {
    return {
      {"ok", false},
      {"error", eval.error},
      {"diagnostics", eval.diagnostics},
      {"echo", eval.echo},
    };
  }

  const auto parts = getOrExtractParts(eval);
  nlohmann::json report = checkFramePerimeter(*parts, eval.root_geom, args);
  report["cache_hit"] = eval.cache_hit;
  report["eval_ms"] = eval.eval_ms;
  report["diagnostics"] = eval.diagnostics;
  report["echo"] = eval.echo;
  return report;
}

nlohmann::json McpSession::toolExportParts(const nlohmann::json& args)
{
  const auto eval = evaluateModel(args);
  if (!eval.ok) {
    return {
      {"ok", false},
      {"error", eval.error},
      {"diagnostics", eval.diagnostics},
      {"echo", eval.echo},
    };
  }

  const auto parts = getOrExtractParts(eval);
  const std::string srcName = args.value("file", std::string("<inline>"));
  nlohmann::json report = exportNamedParts(*parts, original_path_, srcName, args);
  report["cache_hit"] = eval.cache_hit;
  report["eval_ms"] = eval.eval_ms;
  report["diagnostics"] = eval.diagnostics;
  report["echo"] = eval.echo;
  return report;
}

nlohmann::json McpSession::toolExportCncPlates(const nlohmann::json& args)
{
  const auto eval = evaluateModel(args);
  if (!eval.ok) {
    return {
      {"ok", false},
      {"error", eval.error},
      {"diagnostics", eval.diagnostics},
      {"echo", eval.echo},
    };
  }

  const auto parts = getOrExtractParts(eval);
  const std::string srcName = args.value("file", std::string("<inline>"));
  nlohmann::json report = exportCncPlates(*parts, eval.root_geom, original_path_, srcName, args);
  report["cache_hit"] = eval.cache_hit;
  report["eval_ms"] = eval.eval_ms;
  report["diagnostics"] = eval.diagnostics;
  report["echo"] = eval.echo;
  return report;
}

nlohmann::json McpSession::toolInspectCadFile(const nlohmann::json& args)
{
  if (!args.contains("file") || !args["file"].is_string() || args["file"].get<std::string>().empty()) {
    return {{"ok", false}, {"error", "'file' must be a non-empty string path"}};
  }
  const fs::path raw = fs::u8path(args["file"].get<std::string>());
  const fs::path target = raw.is_absolute() ? raw : fs_absolute(original_path_ / raw);
  const std::string ext = boost::algorithm::to_lower_copy(target.extension().generic_string());
  const std::string filter = args.value("filter", std::string(""));
  const bool computeGeometry = args.value("compute_geometry", true);

  if (ext == ".step" || ext == ".stp") {
    return inspect_step_file(target, filter, computeGeometry);
  }
  return {
    {"ok", false},
    {"error", "Unsupported CAD file extension '" + ext + "' (expected .step or .stp)"},
  };
}

nlohmann::json McpSession::buildToolSchemas()
{
  const nlohmann::json commonSourceProps = {
    {"file",
     {{"type", "string"},
      {"description", "Path to the .scad file (relative paths resolve from session cwd)"}}},
    {"source",
     {{"type", "string"},
      {"description", "Inline OpenSCAD source code (overrides reading file if both given)"}}},
    {"params",
     {{"type", "object"},
      {"description", "JSON object of variable overrides (quote-safe alternative to -D)"}}},
    {"backend",
     {{"type", "string"},
      {"enum", {"manifold", "cgal"}},
      {"description", "3D geometry backend (default: manifold)"}}},
  };

  auto inspectProps = commonSourceProps;

  auto renderProps = commonSourceProps;
  renderProps["out_dir"] = {{"type", "string"},
                            {"description", "Directory to write rendered PNG files"}};
  renderProps["prefix"] = {{"type", "string"},
                           {"description", "Filename prefix for rendered PNGs (default: view)"}};
  renderProps["mode"] = {
    {"type", "string"},
    {"enum", {"preview", "render", "thrown_together", "studio"}},
    {"description",
     "Render pipeline: 'preview' (default; colored/translucent OpenCSG F5 preview), 'render' (F6 solid "
     "mesh; default when section is set), 'thrown_together', or 'studio' (promotional fully-lit hero "
     "render with 3-point lighting, soft floor shadow, and SSAA)"},
  };
  renderProps["studio"] = {
    {"type", "object"},
    {"description", "Promotional studio render settings (used when mode='studio')"},
    {"properties",
     {
       {"backdrop",
        {{"type", "string"},
         {"enum", {"studio_dark", "studio_light", "studio_crimson", "transparent"}},
         {"description", "Studio backdrop preset (default: studio_dark)"}}},
       {"lighting",
        {{"type", "string"},
         {"enum", {"three_point", "dramatic", "bright"}},
         {"description", "Studio lighting rig preset (default: three_point)"}}},
       {"ssaa",
        {{"type", "integer"},
         {"minimum", 1},
         {"maximum", 4},
         {"description", "Supersampling anti-aliasing factor 1..4 (default: 2)"}}},
       {"floor_shadow",
        {{"type", "boolean"}, {"description", "Soft contact shadow under the model (default: true)"}}},
       {"floor_reflection",
        {{"type", "boolean"}, {"description", "Subtle glossy floor reflection (default: false)"}}},
     }},
  };
  renderProps["views"] = {
    {"type", "array"},
    {"items",
     {{"type", "string"},
      {"enum", {"gui", "iso", "iso_back", "front", "rear", "top", "bottom", "right", "left"}}}},
    {"description", "Camera preset views to render (default: [iso, front, top, right])"},
  };
  renderProps["camera"] = {
    {"description",
     "Custom camera: [eye_x,y,z, cx,cy,cz] or [tx,ty,tz, rx,ry,rz, dist] or {eye, center}"},
  };
  renderProps["section"] = {
    {"type", "object"},
    {"description",
     "Optional section-cut plane: {axis: 'x'|'y'|'z', offset: number, flip?: bool} or {normal: "
     "[nx,ny,nz], offset: number}"},
  };
  renderProps["imgsize"] = {{"description",
                             "Image dimensions [width, height] or 'W,H' (default: [800, 600], or [1920, "
                             "1080] in 'studio' mode)"}};
  renderProps["projection"] = {{"type", "string"}, {"enum", {"perspective", "ortho"}}};
  renderProps["colorscheme"] = {{"type", "string"}, {"description", "OpenSCAD color scheme name"}};
  renderProps["axes"] = {{"type", "boolean"}};
  renderProps["edges"] = {{"type", "boolean"}};
  renderProps["scales"] = {{"type", "boolean"}};

  auto exportProps = commonSourceProps;
  exportProps["output"] = {{"type", "string"}, {"description", "Output path for single export"}};
  exportProps["format"] = {
    {"type", "string"},
    {"description",
     "Optional format override (binstl, asciistl, 3mf, step, stp, obj, off, dxf, svg, pdf, csg)"}};
  exportProps["variants"] = {
    {"type", "array"},
    {"description", "Optional batch variant list: [{name, params, output, format?}]"},
    {"items", {{"type", "object"}}},
  };

  const nlohmann::json paramProps = {
    {"file", {{"type", "string"}}},
    {"source", {{"type", "string"}}},
  };

  const nlohmann::json validateProps = {
    {"file", {{"type", "string"}}},
    {"source", {{"type", "string"}}},
    {"params", {{"type", "object"}}},
  };

  auto bomProps = commonSourceProps;
  bomProps["list_materials"] = {
    {"type", "boolean"}, {"description", "Return the built-in + loaded .sldmat material density table"}};
  bomProps["sldmat_file"] = {
    {"type", "string"},
    {"description", "Optional XML .sldmat material density file to load/merge densities from"}};
  bomProps["weight_limit_lb"] = {{"type", "number"},
                                 {"description", "Optional assembly/subsystem weight limit in lb"}};
  bomProps["output_csv"] = {{"type", "string"}, {"description", "Optional path to write CSV BOM"}};
  bomProps["output_markdown"] = {{"type", "string"},
                                 {"description", "Optional path to write Markdown BOM"}};

  auto interferenceProps = commonSourceProps;
  interferenceProps["min_volume_mm3"] = {
    {"type", "number"},
    {"description", "Minimum intersection volume in mm^3 to report as collision (default: 0.001)"}};
  interferenceProps["clearance_mm"] = {
    {"type", "number"},
    {"description", "Minimum required clearance in mm between non-colliding parts (default: 0)"}};
  interferenceProps["parts"] = {{"type", "array"},
                                {"items", {{"type", "string"}}},
                                {"description", "Optional list of part() names to check"}};

  auto frameProps = commonSourceProps;
  frameProps["frame_size_in"] = {{"type", "array"},
                                 {"items", {{"type", "number"}}},
                                 {"description", "Frame perimeter [width_x, length_y] in inches"}};
  frameProps["frame_size_mm"] = {{"type", "array"},
                                 {"items", {{"type", "number"}}},
                                 {"description", "Frame perimeter [width_x, length_y] in mm"}};
  frameProps["frame_min_mm"] = {{"type", "array"},
                                {"items", {{"type", "number"}}},
                                {"description", "Explicit XY frame min [xmin, ymin] in mm"}};
  frameProps["frame_max_mm"] = {{"type", "array"},
                                {"items", {{"type", "number"}}},
                                {"description", "Explicit XY frame max [xmax, ymax] in mm"}};
  frameProps["centered"] = {
    {"type", "boolean"}, {"description", "Whether frame_size_* is centered on origin (default: true)"}};
  frameProps["max_extension_in"] = {
    {"type", "number"},
    {"description", "Allowed XY extension beyond frame perimeter in inches (default: 0)"}};
  frameProps["max_extension_mm"] = {
    {"type", "number"}, {"description", "Allowed XY extension beyond frame perimeter in mm"}};
  frameProps["max_height_in"] = {{"type", "number"},
                                 {"description", "Optional maximum robot height in inches"}};
  frameProps["max_height_mm"] = {{"type", "number"},
                                 {"description", "Optional maximum robot height in mm"}};
  frameProps["min_z_mm"] = {
    {"type", "number"}, {"description", "Minimum allowed Z height / carpet plane in mm (default: 0)"}};

  auto exportPartsProps = commonSourceProps;
  exportPartsProps["out_dir"] = {{"type", "string"},
                                 {"description", "Output directory for exported part files"}};
  exportPartsProps["format"] = {
    {"type", "string"},
    {"description",
     "Export format (default: binstl; supports step, 3mf, obj, off, dxf, svg, asciistl)"}};
  exportPartsProps["space"] = {
    {"type", "string"},
    {"enum", {"local", "world"}},
    {"description", "Export in local part coordinates (default) or assembly world coordinates"}};
  exportPartsProps["per_instance"] = {
    {"type", "boolean"}, {"description", "Export each instance separately even in local space"}};
  exportPartsProps["prefix"] = {{"type", "string"}};
  exportPartsProps["parts"] = {{"type", "array"}, {"items", {{"type", "string"}}}};
  exportPartsProps["process"] = {{"type", "string"},
                                 {"description", "Filter part()s by process tag (e.g. '3dp', 'cnc')"}};

  auto exportCncProps = commonSourceProps;
  exportCncProps["out_dir"] = {
    {"type", "string"}, {"description", "Output directory for CNC DXF (and optional SVG) plate files"}};
  exportCncProps["prefix"] = {{"type", "string"}, {"description", "Optional filename prefix"}};
  exportCncProps["parts"] = {{"type", "array"},
                             {"items", {{"type", "string"}}},
                             {"description", "Optional list of part() names to export"}};
  exportCncProps["process"] = {
    {"type", "string"},
    {"description",
     "Optional process filter (default matches cnc/laser/waterjet/router/mill/sheet/plate)"}};
  exportCncProps["include_all_parts"] = {
    {"type", "boolean"},
    {"description", "Export all part() modules regardless of process tag (default: false)"}};
  exportCncProps["orient"] = {{"type", "string"},
                              {"enum", {"auto", "xy", "xz", "yz", "none"}},
                              {"description",
                               "Plate orientation mode (default: auto, aligning largest planar face to "
                               "XY with pockets facing +Z)"}};
  exportCncProps["units"] = {{"type", "string"},
                             {"enum", {"mm", "in"}},
                             {"description", "Output DXF units and POCKET_* label units (default: mm)"}};
  exportCncProps["tool_diameter_mm"] = {
    {"type", "number"},
    {"description",
     "Endmill diameter in mm (required for dogbone/tbone corner reliefs and small-hole checks)"}};
  exportCncProps["tool_diameter_in"] = {
    {"type", "number"},
    {"description", "Endmill diameter in inches (converted to mm if tool_diameter_mm is omitted)"}};
  exportCncProps["corner_relief"] = {
    {"type", "string"},
    {"enum", {"none", "dogbone", "tbone"}},
    {"description", "Automatic internal corner relief style (default: none)"}};
  exportCncProps["relief_overcut_mm"] = {
    {"type", "number"}, {"description", "Extra overcut past sharp corner vertex in mm (default: 0.05)"}};
  exportCncProps["relief_layers"] = {
    {"type", "string"},
    {"enum", {"all", "inner", "pockets", "holes"}},
    {"description", "Which layers receive corner reliefs (default: all)"}};
  exportCncProps["kerf_mm"] = {{"type", "number"},
                               {"description",
                                "Total laser/waterjet/plasma kerf width in mm (offsets outline +kerf/2, "
                                "cutouts -kerf/2; default: 0)"}};
  exportCncProps["kerf_in"] = {
    {"type", "number"},
    {"description", "Total kerf width in inches (converted to mm if kerf_mm is omitted)"}};
  exportCncProps["min_turn_angle_deg"] = {
    {"type", "number"},
    {"description", "Minimum corner turn angle in degrees to add reliefs (default: 45)"}};
  exportCncProps["z_tolerance_mm"] = {
    {"type", "number"}, {"description", "Z-level clustering tolerance in mm (default: 0.05)"}};
  exportCncProps["min_feature_area_mm2"] = {
    {"type", "number"}, {"description", "Minimum pocket/feature area in mm^2 to retain (default: 0.1)"}};
  exportCncProps["export_svg"] = {
    {"type", "boolean"},
    {"description", "Also write a color-coded preview SVG beside each DXF (default: false)"}};

  return nlohmann::json::array({
    {
      {"name", "inspect_geometry"},
      {"description",
       "Evaluate a .scad model once (with warm caching) and return exact bbox (mm/in), grounding "
       "(z_min==0), manifold status, volume, surface area, Center of Gravity, decomposed components, "
       "and diagnostics."},
      {"inputSchema", {{"type", "object"}, {"properties", inspectProps}}},
    },
    {
      {"name", "render_views"},
      {"description",
       "Render one or more camera preset views (and optional section cut) to PNGs in a single geometry "
       "evaluation."},
      {"inputSchema", {{"type", "object"}, {"properties", renderProps}}},
    },
    {
      {"name", "export_model"},
      {"description",
       "Export a 3D/2D model or batch of parameter variants (e.g. multi-part STL/3MF/DXF) using warm "
       "cached evaluation."},
      {"inputSchema", {{"type", "object"}, {"properties", exportProps}}},
    },
    {
      {"name", "list_parameters"},
      {"description",
       "Extract Customizer parameter definitions, types, defaults, and ranges from a .scad file."},
      {"inputSchema", {{"type", "object"}, {"properties", paramProps}}},
    },
    {
      {"name", "validate_scad"},
      {"description",
       "Fast parse + AST instantiation check returning structured line/column diagnostics and echo "
       "output without 3D mesh evaluation."},
      {"inputSchema", {{"type", "object"}, {"properties", validateProps}}},
    },
    {
      {"name", "clear_cache"},
      {"description", "Clear cached AST, geometry, and source-file entries in the persistent session."},
      {"inputSchema", {{"type", "object"}, {"properties", nlohmann::json::object()}}},
    },
    {
      {"name", "generate_bom"},
      {"description",
       "Generate a grouped Bill of Materials, per-part and total mass (g/kg/lb), composite Center of "
       "Gravity, material/process breakdowns, weight-limit check, and CSV/Markdown tables from part() "
       "modules."},
      {"inputSchema", {{"type", "object"}, {"properties", bomProps}}},
    },
    {
      {"name", "check_interference"},
      {"description",
       "Run broad-phase AABB + exact Manifold boolean collision and minimum-clearance checks across "
       "active 3D part() instances."},
      {"inputSchema", {{"type", "object"}, {"properties", interferenceProps}}},
    },
    {
      {"name", "check_frame_perimeter"},
      {"description",
       "Check overall assembly and individual part() instances against frame perimeter, extension "
       "envelope, max height, and ground plane."},
      {"inputSchema", {{"type", "object"}, {"properties", frameProps}}},
    },
    {
      {"name", "export_parts"},
      {"description",
       "Export named part() modules to individual STL/STEP/3MF/DXF/SVG files in one pass (filtered by "
       "part name or process, in local or world coordinates)."},
      {"inputSchema", {{"type", "object"}, {"properties", exportPartsProps}}},
    },
    {
      {"name", "export_cnc_plates"},
      {"description",
       "Auto-orient 3D CNC/laser/waterjet plates to XY (pockets up), slice across all Z depths into "
       "layered DXF files (OUTLINE, THROUGH_HOLES, POCKET_<depth>, BACK_POCKET_<depth>), apply kerf "
       "compensation and dogbone/T-bone corner reliefs, detect hole diameters, and optionally emit "
       "color-coded SVG previews."},
      {"inputSchema", {{"type", "object"}, {"properties", exportCncProps}}},
    },
    {
      {"name", "inspect_cad_file"},
      {"description",
       "Inspect an external STEP CAD file (.step, .stp), returning units, component hierarchy, "
       "bbox (mm/in), volume, CoG, and manifoldness."},
      {"inputSchema",
       {{"type", "object"},
        {"required", {"file"}},
        {"properties",
         {{"file", {{"type", "string"}, {"description", "Path to .step or .stp file"}}},
          {"filter", {{"type", "string"}, {"description", "Optional component or product name filter"}}},
          {"compute_geometry",
           {{"type", "boolean"},
            {"description", "Compute 3D GeometryInspector metrics (default: true)"}}}}}}},
    },
  });
}

nlohmann::json McpSession::handleJsonRpc(const nlohmann::json& req)
{
  if (!req.is_object() || !req.contains("method") || !req["method"].is_string()) {
    return {
      {"jsonrpc", "2.0"},
      {"id", req.contains("id") ? req["id"] : nlohmann::json(nullptr)},
      {"error", {{"code", -32600}, {"message", "Invalid JSON-RPC request"}}},
    };
  }

  const std::string method = req["method"].get<std::string>();
  const bool hasId = req.contains("id") && !req["id"].is_null();
  const nlohmann::json id = hasId ? req["id"] : nlohmann::json(nullptr);
  const nlohmann::json params = req.contains("params") ? req["params"] : nlohmann::json::object();

  if (method == "notifications/initialized" || method.rfind("notifications/", 0) == 0) {
    return nlohmann::json();
  }

  auto makeOk = [&](nlohmann::json result) -> nlohmann::json {
    if (!hasId) return nlohmann::json();
    return {{"jsonrpc", "2.0"}, {"id", id}, {"result", std::move(result)}};
  };
  auto makeErr = [&](int code, const std::string& msg) -> nlohmann::json {
    if (!hasId) return nlohmann::json();
    return {{"jsonrpc", "2.0"}, {"id", id}, {"error", {{"code", code}, {"message", msg}}}};
  };

  if (method == "initialize") {
    std::string negotiatedVersion = "2024-11-05";
    if (params.is_object() && params.contains("protocolVersion") &&
        params["protocolVersion"].is_string()) {
      const std::string requested = params["protocolVersion"].get<std::string>();
      if (requested == "2024-11-05" || requested == "2025-03-26" || requested == "2025-06-18") {
        negotiatedVersion = requested;
      }
    }
    return makeOk({
      {"protocolVersion", negotiatedVersion},
      {"capabilities", {{"tools", nlohmann::json::object()}}},
      {"serverInfo", {{"name", "openscad"}, {"version", openscad_versionnumber}}},
      {"instructions",
       "OpenSCAD FRC CAD rules: Use millimeters internally (frc_in()/frc_ft() for imperial) and "
       "reuse bundled COTS parts via `include <frc/all.scad>`. Wrap every physical part and COTS "
       "item in `part(name, material=..., process=..., thickness=..., infill=..., mass_g=..., "
       "vendor=...)`. Before exporting any part, call `inspect_geometry` to verify "
       "`is_manifold == true`, `degenerate_triangles == 0`, and `grounded == true` (for 3D "
       "prints). Before finalizing multi-part mechanisms, run `check_interference`, "
       "`check_frame_perimeter`, and `generate_bom`. For `process=\"cnc\"` plates/gussets, use "
       "`export_cnc_plates` (layered DXF/SVG) instead of manual `projection()`. Visually inspect "
       "rendered PNGs from `render_views` (`mode=\"preview\"` or `mode=\"studio\"`) before "
       "presenting results."},
    });
  }
  if (method == "ping") {
    return makeOk(nlohmann::json::object());
  }
  if (method == "tools/list") {
    return makeOk({{"tools", buildToolSchemas()}});
  }
  if (method == "tools/call") {
    if (!params.is_object() || !params.contains("name") || !params["name"].is_string()) {
      return makeErr(-32602, "tools/call requires params.name");
    }
    const std::string toolName = params["name"].get<std::string>();
    const nlohmann::json toolArgs = (params.contains("arguments") && params["arguments"].is_object())
                                      ? params["arguments"]
                                      : nlohmann::json::object();

    nlohmann::json out;
    if (toolName == "inspect_geometry") {
      out = toolInspectGeometry(toolArgs);
    } else if (toolName == "render_views") {
      out = toolRenderViews(toolArgs);
    } else if (toolName == "export_model") {
      out = toolExportModel(toolArgs);
    } else if (toolName == "list_parameters") {
      out = toolListParameters(toolArgs);
    } else if (toolName == "validate_scad") {
      out = toolValidateScad(toolArgs);
    } else if (toolName == "clear_cache") {
      out = toolClearCache();
    } else if (toolName == "generate_bom") {
      out = toolGenerateBom(toolArgs);
    } else if (toolName == "check_interference") {
      out = toolCheckInterference(toolArgs);
    } else if (toolName == "check_frame_perimeter") {
      out = toolCheckFramePerimeter(toolArgs);
    } else if (toolName == "export_parts") {
      out = toolExportParts(toolArgs);
    } else if (toolName == "export_cnc_plates") {
      out = toolExportCncPlates(toolArgs);
    } else if (toolName == "inspect_cad_file") {
      out = toolInspectCadFile(toolArgs);
    } else {
      return makeErr(-32601, "Unknown tool: " + toolName);
    }

    const bool isError = !out.value("ok", false);
    return makeOk({
      {"content", nlohmann::json::array({{{"type", "text"}, {"text", out.dump(2)}}})},
      {"isError", isError},
    });
  }

  return makeErr(-32601, "Method not found: " + method);
}

int runMcpStdioServer(const fs::path& original_path)
{
  std::cout.flush();
  std::fflush(stdout);

#ifdef _WIN32
  const int mcpFd = _dup(1);
  if (mcpFd < 0) return 1;
  if (_dup2(2, 1) < 0) {
    _close(mcpFd);
    return 1;
  }
  FILE *mcpOut = _fdopen(mcpFd, "wb");
#else
  const int mcpFd = dup(1);
  if (mcpFd < 0) return 1;
  if (dup2(2, 1) < 0) {
    close(mcpFd);
    return 1;
  }
  FILE *mcpOut = fdopen(mcpFd, "w");
#endif
  if (!mcpOut) {
    return 1;
  }

  McpSession session(original_path);
  std::string line;
  while (std::getline(std::cin, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (line.empty()) {
      continue;
    }

    nlohmann::json resp;
    nlohmann::json req = nlohmann::json::parse(line, nullptr, false);
    if (req.is_discarded()) {
      resp = {
        {"jsonrpc", "2.0"},
        {"id", nullptr},
        {"error", {{"code", -32700}, {"message", "Parse error"}}},
      };
    } else {
      resp = session.handleJsonRpc(req);
    }

    if (!resp.is_null()) {
      const std::string payload = resp.dump() + "\n";
      std::fwrite(payload.data(), 1, payload.size(), mcpOut);
      std::fflush(mcpOut);
    }
  }

  std::fclose(mcpOut);
  return 0;
}

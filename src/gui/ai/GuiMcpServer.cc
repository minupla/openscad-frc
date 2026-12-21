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

#include "gui/ai/GuiMcpServer.h"

#include <QCoreApplication>
#include <QDir>
#include <QHostAddress>
#include <QLineEdit>
#include <QRegularExpression>
#include <QString>
#include <algorithm>
#include <atomic>
#include <boost/algorithm/string.hpp>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>

#include "glview/Camera.h"
#include "gui/Animate.h"
#include "gui/Editor.h"
#include "gui/MainWindow.h"
#include "gui/QGLView.h"
#include "gui/TabManager.h"
#include "gui/ai/ViewportGrabber.h"
#include "version.h"

namespace fs = std::filesystem;

namespace {

std::atomic<uint16_t> g_startup_port{0};

bool isLoopbackHostHeader(const std::string& host_raw, uint16_t port)
{
  if (host_raw.empty()) return false;
  const std::string host = boost::algorithm::to_lower_copy(boost::algorithm::trim_copy(host_raw));
  const std::string portStr = std::to_string(port);
  return host == "127.0.0.1" || host == "localhost" || host == "[::1]" ||
         host == ("127.0.0.1:" + portStr) || host == ("localhost:" + portStr) ||
         host == ("[::1]:" + portStr);
}

bool isLoopbackOriginHeader(const std::string& origin_raw)
{
  if (origin_raw.empty()) return true;
  const std::string orig = boost::algorithm::to_lower_copy(boost::algorithm::trim_copy(origin_raw));
  return boost::algorithm::starts_with(orig, "http://127.0.0.1") ||
         boost::algorithm::starts_with(orig, "http://localhost") ||
         boost::algorithm::starts_with(orig, "http://[::1]");
}

nlohmann::json serializeCameraJson(const Camera& cam)
{
  const auto vpt = cam.getVpt();
  const auto vpr = cam.getVpr();
  return {
    {"vpt", {vpt.x(), vpt.y(), vpt.z()}},
    {"vpr", {vpr.x(), vpr.y(), vpr.z()}},
    {"vpd", cam.zoomValue()},
    {"vpf", cam.fovValue()},
    {"projection", cam.projection == Camera::ProjectionType::ORTHOGONAL ? "orthogonal" : "perspective"},
    {"width", cam.pixel_width},
    {"height", cam.pixel_height},
  };
}

nlohmann::json wrapToolResult(const nlohmann::json& payload, bool is_error = false)
{
  return {
    {"content", {{{"type", "text"}, {"text", payload.dump()}}}},
    {"isError", is_error},
  };
}

}  // namespace

GuiMcpServer::GuiMcpServer(MainWindow *main_window, QObject *parent) : QObject(parent), mw_(main_window)
{
  connect(&server_, &QTcpServer::newConnection, this, &GuiMcpServer::onNewConnection);
}

GuiMcpServer::~GuiMcpServer()
{
  stop();
}

bool GuiMcpServer::isReservedPort(uint16_t port)
{
  return port == 18789 || port == 18790 || port == 11434;
}

fs::path GuiMcpServer::discoveryFilePath()
{
  return fs::temp_directory_path() / "openscad-gui-mcp.json";
}

void GuiMcpServer::setStartupPort(uint16_t port)
{
  g_startup_port.store(port, std::memory_order_relaxed);
}

uint16_t GuiMcpServer::startupPort()
{
  return g_startup_port.load(std::memory_order_relaxed);
}

bool GuiMcpServer::start(uint16_t port, bool write_discovery, std::string *error)
{
  if (port != 0 && isReservedPort(port)) {
    if (error) *error = "Refusing to bind reserved local service port " + std::to_string(port);
    return false;
  }
  stop();
  if (!server_.listen(QHostAddress::LocalHost, port)) {
    if (error) *error = server_.errorString().toStdString();
    return false;
  }
  if (write_discovery) {
    writeDiscoveryFile();
    wrote_discovery_ = true;
  }
  return true;
}

void GuiMcpServer::stop()
{
  for (auto& [sock, _] : buffers_) {
    if (sock) {
      sock->disconnect(this);
      sock->close();
      sock->deleteLater();
    }
  }
  buffers_.clear();
  if (server_.isListening()) {
    server_.close();
  }
  if (wrote_discovery_) {
    removeDiscoveryFile();
    wrote_discovery_ = false;
  }
}

void GuiMcpServer::writeDiscoveryFile() const
{
  const fs::path p = discoveryFilePath();
  nlohmann::json meta = {
    {"pid", static_cast<int64_t>(QCoreApplication::applicationPid())},
    {"port", server_.serverPort()},
    {"endpoint", "http://127.0.0.1:" + std::to_string(server_.serverPort()) + "/mcp"},
    {"health", "http://127.0.0.1:" + std::to_string(server_.serverPort()) + "/health"},
    {"version", openscad_versionnumber},
  };
  std::ofstream ofs(p, std::ios::out | std::ios::trunc);
  if (ofs.is_open()) {
    ofs << meta.dump(2) << "\n";
  }
}

void GuiMcpServer::removeDiscoveryFile() const
{
  std::error_code ec;
  fs::remove(discoveryFilePath(), ec);
}

void GuiMcpServer::onNewConnection()
{
  while (QTcpSocket *sock = server_.nextPendingConnection()) {
    buffers_.emplace(sock, QByteArray{});
    connect(sock, &QTcpSocket::readyRead, this, &GuiMcpServer::onReadyRead);
    connect(sock, &QTcpSocket::disconnected, this, &GuiMcpServer::onDisconnected);
  }
}

void GuiMcpServer::onDisconnected()
{
  auto *sock = qobject_cast<QTcpSocket *>(sender());
  if (!sock) return;
  buffers_.erase(sock);
  sock->deleteLater();
}

GuiMcpServer::HttpRequest GuiMcpServer::parseHttpRequest(const QByteArray& raw)
{
  HttpRequest req;
  const int hdrEnd = raw.indexOf("\r\n\r\n");
  if (hdrEnd < 0) return req;

  const std::string headerBlock(raw.constData(), static_cast<size_t>(hdrEnd));
  std::istringstream iss(headerBlock);
  std::string requestLine;
  if (!std::getline(iss, requestLine)) {
    req.complete = true;
    return req;
  }
  if (!requestLine.empty() && requestLine.back() == '\r') requestLine.pop_back();

  std::istringstream rls(requestLine);
  std::string version;
  if (!(rls >> req.method >> req.path >> version)) {
    req.complete = true;
    return req;
  }
  const size_t qpos = req.path.find('?');
  if (qpos != std::string::npos) req.path.resize(qpos);

  size_t contentLength = 0;
  std::string line;
  while (std::getline(iss, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t colon = line.find(':');
    if (colon == std::string::npos) continue;
    const std::string key =
      boost::algorithm::to_lower_copy(boost::algorithm::trim_copy(line.substr(0, colon)));
    const std::string val = boost::algorithm::trim_copy(line.substr(colon + 1));
    req.headers[key] = val;
    if (key == "content-length") {
      try {
        contentLength = static_cast<size_t>(std::stoull(val));
      } catch (...) {
        req.complete = true;
        return req;
      }
    }
  }

  const size_t bodyStart = static_cast<size_t>(hdrEnd) + 4u;
  if (static_cast<size_t>(raw.size()) < bodyStart + contentLength) {
    return req;  // Wait for more bytes
  }
  req.body.assign(raw.constData() + bodyStart, contentLength);
  req.complete = true;
  req.valid = true;
  return req;
}

bool GuiMcpServer::isAllowedRequest(const HttpRequest& req) const
{
  const auto hostIt = req.headers.find("host");
  if (hostIt == req.headers.end() || !isLoopbackHostHeader(hostIt->second, server_.serverPort())) {
    return false;
  }
  const auto originIt = req.headers.find("origin");
  if (originIt != req.headers.end() && !isLoopbackOriginHeader(originIt->second)) {
    return false;
  }
  return true;
}

void GuiMcpServer::sendHttpResponse(QTcpSocket *sock, int status_code, const char *status_text,
                                    const char *content_type, const std::string& body,
                                    const std::string& extra_headers)
{
  if (!sock) return;
  std::ostringstream oss;
  oss << "HTTP/1.1 " << status_code << " " << status_text << "\r\n";
  if (content_type && content_type[0] != '\0') {
    oss << "Content-Type: " << content_type << "\r\n";
  }
  oss << "Content-Length: " << body.size() << "\r\n";
  if (!extra_headers.empty()) {
    oss << extra_headers;
  }
  oss << "Connection: close\r\n"
      << "\r\n"
      << body;
  const std::string resp = oss.str();
  sock->write(resp.data(), static_cast<qint64>(resp.size()));
  sock->flush();
  sock->disconnectFromHost();
}

void GuiMcpServer::onReadyRead()
{
  auto *sock = qobject_cast<QTcpSocket *>(sender());
  if (!sock) return;
  auto& buf = buffers_[sock];
  buf.append(sock->readAll());
  if (buf.size() > 16 * 1024 * 1024) {
    sendHttpResponse(sock, 413, "Payload Too Large", "application/json",
                     R"({"error":"Request exceeds 16 MiB limit"})");
    return;
  }

  const HttpRequest req = parseHttpRequest(buf);
  if (!req.complete) return;
  if (!req.valid) {
    sendHttpResponse(sock, 400, "Bad Request", "application/json",
                     R"({"error":"Malformed HTTP request"})");
    return;
  }
  if (!isAllowedRequest(req)) {
    sendHttpResponse(sock, 403, "Forbidden", "application/json",
                     R"json({"error":"Forbidden Host or Origin (loopback only)"})json");
    return;
  }

  if (req.method == "GET" && req.path == "/health") {
    nlohmann::json health = {
      {"ok", true},
      {"pid", static_cast<int64_t>(QCoreApplication::applicationPid())},
      {"port", server_.serverPort()},
      {"has_window", mw_ != nullptr},
    };
    sendHttpResponse(sock, 200, "OK", "application/json", health.dump());
    return;
  }

  if (req.method == "OPTIONS" && req.path == "/mcp") {
    std::string extra =
      "Access-Control-Allow-Methods: POST, OPTIONS\r\n"
      "Access-Control-Allow-Headers: Content-Type, Mcp-Protocol-Version\r\n";
    const auto originIt = req.headers.find("origin");
    if (originIt != req.headers.end() && !originIt->second.empty()) {
      extra = "Access-Control-Allow-Origin: " + originIt->second + "\r\n" + extra;
    }
    sendHttpResponse(sock, 204, "No Content", "", "", extra);
    return;
  }

  if (req.method == "GET" && req.path == "/mcp") {
    sendHttpResponse(sock, 405, "Method Not Allowed", "application/json",
                     R"({"error":"SSE stream not supported; use POST /mcp"})",
                     "Allow: POST, OPTIONS\r\n");
    return;
  }

  if (req.method == "POST" && req.path == "/mcp") {
    std::string cors;
    const auto originIt = req.headers.find("origin");
    if (originIt != req.headers.end() && !originIt->second.empty()) {
      cors = "Access-Control-Allow-Origin: " + originIt->second + "\r\n";
    }
    nlohmann::json jsonReq;
    try {
      jsonReq = nlohmann::json::parse(req.body);
    } catch (const std::exception& e) {
      nlohmann::json err = {
        {"jsonrpc", "2.0"},
        {"id", nullptr},
        {"error", {{"code", -32700}, {"message", std::string("Parse error: ") + e.what()}}},
      };
      sendHttpResponse(sock, 400, "Bad Request", "application/json", err.dump(), cors);
      return;
    }
    const nlohmann::json jsonResp = handleJsonRpc(jsonReq);
    if (jsonResp.is_null()) {
      sendHttpResponse(sock, 202, "Accepted", "application/json", "", cors);
      return;
    }
    sendHttpResponse(sock, 200, "OK", "application/json", jsonResp.dump(), cors);
    return;
  }

  sendHttpResponse(sock, 404, "Not Found", "application/json", R"({"error":"Not found"})");
}

nlohmann::json GuiMcpServer::handleJsonRpc(const nlohmann::json& req)
{
  const bool hasId = req.contains("id");
  const nlohmann::json id = hasId ? req["id"] : nlohmann::json(nullptr);
  const std::string method = req.value("method", "");

  if (method == "notifications/initialized" || method == "notifications/cancelled") {
    return nlohmann::json(nullptr);
  }
  if (method == "ping") {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"result", nlohmann::json::object()}};
  }
  if (method == "initialize") {
    std::string negotiatedVersion = "2024-11-05";
    const auto params = req.value("params", nlohmann::json::object());
    if (params.is_object() && params.contains("protocolVersion") &&
        params["protocolVersion"].is_string()) {
      const std::string requested = params["protocolVersion"].get<std::string>();
      if (requested == "2024-11-05" || requested == "2025-03-26" || requested == "2025-06-18") {
        negotiatedVersion = requested;
      }
    }
    return {
      {"jsonrpc", "2.0"},
      {"id", id},
      {"result",
       {{"protocolVersion", negotiatedVersion},
        {"capabilities", {{"tools", nlohmann::json::object()}}},
        {"serverInfo", {{"name", "openscad-gui"}, {"version", openscad_versionnumber}}},
        {"instructions",
         "OpenSCAD FRC Live GUI rules: Inspect active editor state, errors, camera, and $t with "
         "`get_gui_session` before editing. Use `apply_gui_source` to open files or update the "
         "active buffer and trigger preview, `set_gui_camera` / `set_gui_animation_time` to frame "
         "views or scrub $t via LeafVBOCache, `highlight_gui_part` to spotlight `part(\"<name>\")` "
         "(pass `clear=true` afterward), and `capture_gui_viewport` to visually verify changes."}}},
    };
  }
  if (method == "tools/list") {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"result", {{"tools", buildToolSchemas()}}}};
  }
  if (method == "tools/call") {
    const auto params = req.value("params", nlohmann::json::object());
    const std::string name = params.value("name", "");
    const auto args = params.value("arguments", nlohmann::json::object());
    nlohmann::json out;
    if (name == "get_gui_session") out = toolGetGuiSession();
    else if (name == "capture_gui_viewport") out = toolCaptureGuiViewport(args);
    else if (name == "set_gui_camera") out = toolSetGuiCamera(args);
    else if (name == "set_gui_animation_time") out = toolSetGuiAnimationTime(args);
    else if (name == "apply_gui_source") out = toolApplyGuiSource(args);
    else if (name == "highlight_gui_part") out = toolHighlightGuiPart(args);
    else {
      return {
        {"jsonrpc", "2.0"},
        {"id", id},
        {"error", {{"code", -32602}, {"message", "Unknown GUI MCP tool: " + name}}},
      };
    }
    return {
      {"jsonrpc", "2.0"},
      {"id", id},
      {"result", wrapToolResult(out, !out.value("ok", false))},
    };
  }

  if (!hasId) return nlohmann::json(nullptr);
  return {
    {"jsonrpc", "2.0"},
    {"id", id},
    {"error", {{"code", -32601}, {"message", "Method not found: " + method}}},
  };
}

nlohmann::json GuiMcpServer::toolGetGuiSession()
{
  if (!mw_) {
    return {{"ok", false}, {"error", "No active OpenSCAD MainWindow"}};
  }
  nlohmann::json resp = {
    {"ok", true},
    {"pid", static_cast<int64_t>(QCoreApplication::applicationPid())},
    {"port", server_.serverPort()},
    {"compile_errors", mw_->compileErrors},
    {"compile_warnings", mw_->compileWarnings},
    {"is_preview", mw_->isPreview},
    {"last_compiled_doc", mw_->lastCompiledDoc.toStdString()},
  };
  if (mw_->activeEditor) {
    resp["active_file"] = mw_->activeEditor->filepath.toStdString();
    resp["dirty"] = mw_->activeEditor->isContentModified();
    resp["source_length"] = mw_->activeEditor->toPlainText().size();
  }
  if (mw_->qglview) {
    resp["camera"] = serializeCameraJson(mw_->qglview->cam);
  }
  if (mw_->animateWidget) {
    resp["animation_t"] = mw_->animateWidget->getAnimTval();
  }
  return resp;
}

nlohmann::json GuiMcpServer::toolCaptureGuiViewport(const nlohmann::json& args)
{
  if (!mw_ || !mw_->qglview) {
    return {{"ok", false}, {"error", "No active OpenSCAD 3D viewport"}};
  }
  const int maxDim = std::clamp(args.value("max_dimension", 1024), 64, 4096);
  const std::string outPath = args.value("out_path", "");
  if (!outPath.empty()) {
    const fs::path target = fs::u8path(outPath);
    if (!target.parent_path().empty()) {
      std::error_code ec;
      fs::create_directories(target.parent_path(), ec);
    }
    if (!mw_->qglview->save(target.generic_string().c_str())) {
      return {{"ok", false}, {"error", "Failed to save viewport PNG to " + outPath}};
    }
  }
  const std::string b64 = ViewportGrabber::captureViewportBase64(mw_->qglview, maxDim);
  return {
    {"ok", !b64.empty()},
    {"camera", serializeCameraJson(mw_->qglview->cam)},
    {"out_path", outPath},
    {"png_base64", b64},
  };
}

nlohmann::json GuiMcpServer::toolSetGuiCamera(const nlohmann::json& args)
{
  if (!mw_ || !mw_->qglview) {
    return {{"ok", false}, {"error", "No active OpenSCAD 3D viewport"}};
  }
  Camera cam = mw_->qglview->cam;
  if (args.contains("vpt") && args["vpt"].is_array() && args["vpt"].size() == 3) {
    cam.setVpt(args["vpt"][0].get<double>(), args["vpt"][1].get<double>(), args["vpt"][2].get<double>());
  }
  if (args.contains("vpr") && args["vpr"].is_array() && args["vpr"].size() == 3) {
    cam.setVpr(args["vpr"][0].get<double>(), args["vpr"][1].get<double>(), args["vpr"][2].get<double>());
  }
  if (args.contains("vpd") && args["vpd"].is_number()) {
    cam.setVpd(args["vpd"].get<double>());
  }
  if (args.contains("vpf") && args["vpf"].is_number()) {
    cam.setVpf(args["vpf"].get<double>());
  }
  if (args.contains("projection") && args["projection"].is_string()) {
    const std::string proj = boost::algorithm::to_lower_copy(args["projection"].get<std::string>());
    if (proj == "ortho" || proj == "orthogonal") cam.projection = Camera::ProjectionType::ORTHOGONAL;
    else if (proj == "perspective") cam.projection = Camera::ProjectionType::PERSPECTIVE;
  }
  mw_->qglview->setCamera(cam);
  if (args.value("viewall", false)) mw_->qglview->viewAll();
  mw_->qglview->update();
  return {{"ok", true}, {"camera", serializeCameraJson(mw_->qglview->cam)}};
}

nlohmann::json GuiMcpServer::toolSetGuiAnimationTime(const nlohmann::json& args)
{
  if (!mw_ || !mw_->animateWidget) {
    return {{"ok", false}, {"error", "No active OpenSCAD Animate widget"}};
  }
  const double t = std::clamp(args.value("t", 0.0), 0.0, 1.0);
  std::ostringstream oss;
  oss << std::fixed << std::setprecision(5) << t;
  mw_->animateWidget->e_tval->setText(QString::fromStdString(oss.str()));
  mw_->actionAnimateRenderPreview();
  nlohmann::json resp = {{"ok", true}, {"t", t}};
  if (args.value("capture", false) && mw_->qglview) {
    resp["png_base64"] =
      ViewportGrabber::captureViewportBase64(mw_->qglview, args.value("max_dimension", 1024));
  }
  return resp;
}

nlohmann::json GuiMcpServer::toolApplyGuiSource(const nlohmann::json& args)
{
  if (!mw_) {
    return {{"ok", false}, {"error", "No active OpenSCAD MainWindow"}};
  }
  const std::string file = args.value("file", "");
  if (!file.empty() && mw_->tabManager) {
    mw_->tabManager->open(QString::fromStdString(file));
  }
  if (args.contains("source") && args["source"].is_string() && mw_->activeEditor) {
    has_highlight_backup_ = false;
    orig_highlight_source_.clear();
    mw_->activeEditor->setText(QString::fromStdString(args["source"].get<std::string>()));
  }
  if (args.value("preview", true)) {
    mw_->actionRenderPreview();
  }
  return {
    {"ok", true},
    {"active_file", mw_->activeEditor ? mw_->activeEditor->filepath.toStdString() : ""},
  };
}

nlohmann::json GuiMcpServer::toolHighlightGuiPart(const nlohmann::json& args)
{
  if (!mw_ || !mw_->activeEditor) {
    return {{"ok", false}, {"error", "No active OpenSCAD editor"}};
  }
  if (args.value("clear", false)) {
    if (has_highlight_backup_) {
      mw_->activeEditor->setText(QString::fromStdString(orig_highlight_source_));
      has_highlight_backup_ = false;
      orig_highlight_source_.clear();
      mw_->actionRenderPreview();
    }
    return {{"ok", true}, {"cleared", true}};
  }
  const std::string partName = args.value("part_name", "");
  if (partName.empty()) {
    return {{"ok", false}, {"error", "part_name is required (or pass clear=true)"}};
  }
  if (!has_highlight_backup_) {
    orig_highlight_source_ = mw_->activeEditor->toPlainText().toStdString();
    has_highlight_backup_ = true;
  }
  QString src = QString::fromStdString(orig_highlight_source_);
  const QString escaped = QRegularExpression::escape(QString::fromStdString(partName));
  const QRegularExpression re(
    QStringLiteral(R"((?<!#)(\bpart\s*\(\s*(?:name\s*=\s*)?\"%1\"))").arg(escaped));
  int count = 0;
  QString updated;
  int lastPos = 0;
  auto it = re.globalMatch(src);
  while (it.hasNext()) {
    const auto m = it.next();
    updated += src.mid(lastPos, m.capturedStart() - lastPos);
    updated += "#" + m.captured(1);
    lastPos = m.capturedEnd();
    ++count;
  }
  updated += src.mid(lastPos);
  if (count > 0) {
    mw_->activeEditor->setText(updated);
    mw_->actionRenderPreview();
  }
  return {{"ok", true}, {"part_name", partName}, {"highlighted_count", count}};
}

nlohmann::json GuiMcpServer::buildToolSchemas()
{
  return nlohmann::json::array({
    {{"name", "get_gui_session"},
     {"description",
      "Inspect the live OpenSCAD desktop GUI session (active file, errors/warnings, camera, $t)."},
     {"inputSchema", {{"type", "object"}, {"properties", nlohmann::json::object()}}}},
    {{"name", "capture_gui_viewport"},
     {"description",
      "Capture the live OpenSCAD 3D viewport framebuffer as base64 PNG (and optionally save to disk)."},
     {"inputSchema",
      {{"type", "object"},
       {"properties",
        {{"max_dimension",
          {{"type", "integer"}, {"description", "Max width/height in pixels (default 1024)"}}},
         {"out_path",
          {{"type", "string"}, {"description", "Optional path to save full-resolution PNG"}}}}}}}},
    {{"name", "set_gui_camera"},
     {"description",
      "Update the live OpenSCAD 3D viewport camera (vpt, vpr, vpd, vpf, projection, viewall)."},
     {"inputSchema",
      {{"type", "object"},
       {"properties",
        {{"vpt", {{"type", "array"}, {"items", {{"type", "number"}}}}},
         {"vpr", {{"type", "array"}, {"items", {{"type", "number"}}}}},
         {"vpd", {{"type", "number"}}},
         {"vpf", {{"type", "number"}}},
         {"projection", {{"type", "string"}, {"enum", {"perspective", "orthogonal"}}}},
         {"viewall", {{"type", "boolean"}}}}}}}},
    {{"name", "set_gui_animation_time"},
     {"description", "Scrub live animation time $t (0..1) and refresh preview via LeafVBOCache."},
     {"inputSchema",
      {{"type", "object"},
       {"required", {"t"}},
       {"properties",
        {{"t", {{"type", "number"}, {"minimum", 0.0}, {"maximum", 1.0}}},
         {"capture", {{"type", "boolean"}}}}}}}},
    {{"name", "apply_gui_source"},
     {"description",
      "Open a .scad file or replace the active editor buffer in the live OpenSCAD GUI and trigger "
      "preview."},
     {"inputSchema",
      {{"type", "object"},
       {"properties",
        {{"file", {{"type", "string"}}},
         {"source", {{"type", "string"}}},
         {"preview", {{"type", "boolean"}}}}}}}},
    {{"name", "highlight_gui_part"},
     {"description",
      "Highlight part(\"<name>\"...) occurrences in the live OpenSCAD GUI viewport with temporary '#' "
      "marker (or clear)."},
     {"inputSchema",
      {{"type", "object"},
       {"properties", {{"part_name", {{"type", "string"}}}, {"clear", {{"type", "boolean"}}}}}}}},
  });
}

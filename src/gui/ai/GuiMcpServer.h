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

/*!
 * Opt-in localhost Streamable HTTP MCP server (`http://127.0.0.1:<port>/mcp`) running inside
 * the live OpenSCAD Qt GUI process.
 *
 * Exposes live session inspection, viewport capture (via `ViewportGrabber`), camera control,
 * `$t` animation scrubbing, source edits + preview reload, and part highlighting directly on
 * the Qt main thread. Binds exclusively to loopback (`127.0.0.1`) and validates `Host` and
 * `Origin` headers to prevent DNS-rebinding or cross-origin browser requests.
 */

#include <QByteArray>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>

#include "json/json.hpp"

class MainWindow;

class GuiMcpServer : public QObject
{
  Q_OBJECT

public:
  static constexpr uint16_t DEFAULT_PORT = 27183;

  explicit GuiMcpServer(MainWindow *main_window, QObject *parent = nullptr);
  ~GuiMcpServer() override;

  GuiMcpServer(const GuiMcpServer&) = delete;
  GuiMcpServer& operator=(const GuiMcpServer&) = delete;

  bool start(uint16_t port = DEFAULT_PORT, bool write_discovery = true, std::string *error = nullptr);
  void stop();

  [[nodiscard]] bool isRunning() const { return server_.isListening(); }
  [[nodiscard]] uint16_t port() const { return server_.serverPort(); }
  [[nodiscard]] static bool isReservedPort(uint16_t port);
  [[nodiscard]] static std::filesystem::path discoveryFilePath();
  static void setStartupPort(uint16_t port);
  [[nodiscard]] static uint16_t startupPort();

  nlohmann::json handleJsonRpc(const nlohmann::json& req);

private slots:
  void onNewConnection();
  void onReadyRead();
  void onDisconnected();

private:
  struct HttpRequest {
    bool complete = false;
    bool valid = false;
    std::string method;
    std::string path;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
  };

  static HttpRequest parseHttpRequest(const QByteArray& raw);
  bool isAllowedRequest(const HttpRequest& req) const;
  static void sendHttpResponse(QTcpSocket *sock, int status_code, const char *status_text,
                               const char *content_type, const std::string& body,
                               const std::string& extra_headers = {});
  void writeDiscoveryFile() const;
  void removeDiscoveryFile() const;

  nlohmann::json toolGetGuiSession();
  nlohmann::json toolCaptureGuiViewport(const nlohmann::json& args);
  nlohmann::json toolSetGuiCamera(const nlohmann::json& args);
  nlohmann::json toolSetGuiAnimationTime(const nlohmann::json& args);
  nlohmann::json toolApplyGuiSource(const nlohmann::json& args);
  nlohmann::json toolHighlightGuiPart(const nlohmann::json& args);
  static nlohmann::json buildToolSchemas();

  MainWindow *mw_ = nullptr;
  QTcpServer server_;
  std::unordered_map<QTcpSocket *, QByteArray> buffers_;
  bool wrote_discovery_ = false;
  std::string orig_highlight_source_;
  bool has_highlight_backup_ = false;
};

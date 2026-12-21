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

#include "gui/ai/GuiMcpServer.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTcpSocket>
#include <catch2/catch_all.hpp>
#include <memory>
#include <string>

#include "json/json.hpp"

namespace {

std::string sendLoopbackHttp(uint16_t port, const std::string& rawRequest)
{
  QTcpSocket sock;
  sock.connectToHost("127.0.0.1", port);

  QElapsedTimer timer;
  timer.start();
  while (sock.state() != QAbstractSocket::ConnectedState &&
         sock.state() != QAbstractSocket::UnconnectedState && timer.elapsed() < 2000) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
  }
  REQUIRE(sock.state() == QAbstractSocket::ConnectedState);

  sock.write(rawRequest.data(), static_cast<qint64>(rawRequest.size()));
  sock.flush();

  std::string out;
  timer.restart();
  while (timer.elapsed() < 2000) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    if (sock.bytesAvailable() > 0) {
      const QByteArray chunk = sock.readAll();
      out.append(chunk.constData(), static_cast<size_t>(chunk.size()));
    }
    if (sock.state() == QAbstractSocket::UnconnectedState && sock.bytesAvailable() == 0 &&
        !out.empty()) {
      break;
    }
  }
  return out;
}

}  // namespace

TEST_CASE("GuiMcpServer enforces loopback Host/Origin checks and handles JSON-RPC", "[gui_mcp]")
{
  int argc = 1;
  char arg0[] = "OpenSCADUnitTests";
  char *argv[] = {arg0};
  std::unique_ptr<QCoreApplication> appOwner;
  if (!QCoreApplication::instance()) {
    appOwner = std::make_unique<QCoreApplication>(argc, argv);
  }

  GuiMcpServer server(nullptr);
  CHECK(GuiMcpServer::isReservedPort(18789));
  CHECK(GuiMcpServer::isReservedPort(18790));
  CHECK(GuiMcpServer::isReservedPort(11434));
  CHECK(!server.start(18789, false));

  std::string err;
  REQUIRE(server.start(0, false, &err));
  const uint16_t port = server.port();
  REQUIRE(port > 0);

  // 1) /health returns 200 OK
  {
    const std::string req =
      "GET /health HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) + "\r\n\r\n";
    const std::string resp = sendLoopbackHttp(port, req);
    CHECK_THAT(resp, Catch::Matchers::ContainsSubstring("200 OK"));
    CHECK_THAT(resp, Catch::Matchers::ContainsSubstring("\"ok\":true"));
  }

  // 2) Spoofed Host header -> 403 Forbidden
  {
    const std::string req = "GET /health HTTP/1.1\r\nHost: evil.example\r\n\r\n";
    const std::string resp = sendLoopbackHttp(port, req);
    CHECK_THAT(resp, Catch::Matchers::ContainsSubstring("403 Forbidden"));
  }

  // 3) Cross-origin browser Origin -> 403 Forbidden
  {
    const std::string req = "GET /health HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) +
                            "\r\nOrigin: https://evil.example\r\n\r\n";
    const std::string resp = sendLoopbackHttp(port, req);
    CHECK_THAT(resp, Catch::Matchers::ContainsSubstring("403 Forbidden"));
  }

  // 4) Streamable HTTP OPTIONS /mcp and GET /mcp checks
  {
    const std::string optOk = "OPTIONS /mcp HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) +
                              "\r\nOrigin: http://127.0.0.1:3000\r\n\r\n";
    const std::string respOk = sendLoopbackHttp(port, optOk);
    CHECK_THAT(respOk, Catch::Matchers::ContainsSubstring("204 No Content"));
    CHECK_THAT(respOk,
               Catch::Matchers::ContainsSubstring("Access-Control-Allow-Origin: http://127.0.0.1:3000"));
    CHECK_THAT(respOk,
               Catch::Matchers::ContainsSubstring("Access-Control-Allow-Methods: POST, OPTIONS"));

    const std::string optBad = "OPTIONS /mcp HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) +
                               "\r\nOrigin: https://evil.example\r\n\r\n";
    const std::string respBad = sendLoopbackHttp(port, optBad);
    CHECK_THAT(respBad, Catch::Matchers::ContainsSubstring("403 Forbidden"));

    const std::string getReq =
      "GET /mcp HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) + "\r\n\r\n";
    const std::string getResp = sendLoopbackHttp(port, getReq);
    CHECK_THAT(getResp, Catch::Matchers::ContainsSubstring("405 Method Not Allowed"));
    CHECK_THAT(getResp, Catch::Matchers::ContainsSubstring("Allow: POST"));
  }

  // 5) End-to-end HTTP POST /mcp initialize over loopback socket
  {
    const std::string body = R"({"jsonrpc":"2.0","id":10,"method":"initialize"})";
    const std::string req =
      "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) +
      "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) +
      "\r\n\r\n" + body;
    const std::string resp = sendLoopbackHttp(port, req);
    CHECK_THAT(resp, Catch::Matchers::ContainsSubstring("200 OK"));
    CHECK_THAT(resp, Catch::Matchers::ContainsSubstring("\"openscad-gui\""));
  }

  // 6) JSON-RPC initialize (protocolVersion negotiation) + tools/list + get_gui_session
  const auto initResp = server.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 1},
    {"method", "initialize"},
  });
  CHECK(initResp["result"]["serverInfo"]["name"] == "openscad-gui");
  CHECK(initResp["result"]["protocolVersion"] == "2024-11-05");
  REQUIRE(initResp["result"].contains("instructions"));
  CHECK(initResp["result"]["instructions"].is_string());
  CHECK(!initResp["result"]["instructions"].get<std::string>().empty());

  const auto init2025 = server.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 11},
    {"method", "initialize"},
    {"params", {{"protocolVersion", "2025-03-26"}}},
  });
  CHECK(init2025["result"]["protocolVersion"] == "2025-03-26");

  const auto listResp = server.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 2},
    {"method", "tools/list"},
  });
  REQUIRE(listResp["result"]["tools"].size() == 6);

  const auto callResp = server.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 3},
    {"method", "tools/call"},
    {"params", {{"name", "get_gui_session"}, {"arguments", nlohmann::json::object()}}},
  });
  CHECK(callResp["result"]["isError"] == true);

  server.stop();
  CHECK(!server.isRunning());
}

#endif  // OPENSCAD_NOGUI

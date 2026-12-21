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

#include "gui/ai/McpSetupDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <system_error>

#include "gui/MainWindow.h"
#include "gui/QSettingsCached.h"
#include "gui/ai/GuiMcpServer.h"
#include "gui/qtgettext.h"
#include "json/json.hpp"

namespace fs = std::filesystem;

namespace {

std::string generateSessionToken()
{
  std::random_device rd;
  std::mt19937_64 gen(rd());
  std::uniform_int_distribution<uint64_t> dist;
  std::ostringstream oss;
  oss << std::hex << std::setfill('0') << std::setw(16) << dist(gen) << std::setw(16) << dist(gen);
  return oss.str();
}

QPlainTextEdit *makeReadOnlyCodeBox(QWidget *parent, int minHeight = 110)
{
  auto *edit = new QPlainTextEdit(parent);
  edit->setReadOnly(true);
  edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  edit->setLineWrapMode(QPlainTextEdit::NoWrap);
  edit->setMinimumHeight(minHeight);
  return edit;
}

QLineEdit *makeReadOnlyLineEdit(QWidget *parent)
{
  auto *edit = new QLineEdit(parent);
  edit->setReadOnly(true);
  edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  return edit;
}

QLabel *makeStatusValue(const std::string& path, const QString& missingMsg, QWidget *parent)
{
  auto *lbl = new QLabel(parent);
  lbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
  lbl->setWordWrap(true);
  if (!path.empty()) {
    lbl->setText(QStringLiteral("<span style='color:#22a06b;'>&#10004;</span> %1")
                   .arg(QString::fromStdString(path).toHtmlEscaped()));
  } else {
    lbl->setText(QStringLiteral("<span style='color:#cf6d17;'>&#9888;</span> %1")
                   .arg(missingMsg.toHtmlEscaped()));
  }
  return lbl;
}

}  // namespace

McpSetupDialog::McpSetupDialog(MainWindow *main_window, QWidget *parent)
  : QDialog(parent), mw_(main_window), tc_(detectMcpToolchain()), http_token_(generateSessionToken())
{
  setWindowTitle(_("Connect AI Assistants (MCP Setup)"));
  resize(760, 680);

  auto *rootLayout = new QVBoxLayout(this);

  // 1) Live GUI MCP Server box
  auto *liveBox = new QGroupBox(_("Live Desktop GUI MCP Server (Loopback Only)"), this);
  auto *liveLayout = new QVBoxLayout(liveBox);
  auto *liveRow = new QHBoxLayout();

  serverStatusLabel_ = new QLabel(liveBox);
  serverStatusLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  liveRow->addWidget(serverStatusLabel_, 1);

  liveRow->addWidget(new QLabel(_("Port:"), liveBox));
  serverPortSpin_ = new QSpinBox(liveBox);
  serverPortSpin_->setRange(1024, 65535);
  QSettingsCached settings;
  const uint16_t savedPort =
    static_cast<uint16_t>(settings.value("mcp/liveServerPort", GuiMcpServer::DEFAULT_PORT).toUInt());
  serverPortSpin_->setValue(mw_ && mw_->isLiveMcpRunning() ? mw_->liveMcpPort() : savedPort);
  liveRow->addWidget(serverPortSpin_);

  serverToggleBtn_ = new QPushButton(liveBox);
  connect(serverToggleBtn_, &QPushButton::clicked, this, &McpSetupDialog::onToggleServerClicked);
  liveRow->addWidget(serverToggleBtn_);

  copyLiveUrlBtn_ = new QPushButton(_("Copy URL"), liveBox);
  connect(copyLiveUrlBtn_, &QPushButton::clicked, this, &McpSetupDialog::onCopyLiveUrlClicked);
  liveRow->addWidget(copyLiveUrlBtn_);
  liveLayout->addLayout(liveRow);

  autoStartCheck_ = new QCheckBox(_("Auto-start Live MCP Server on launch"), liveBox);
  autoStartCheck_->setChecked(settings.value("mcp/autoStartLiveServer", false).toBool());
  connect(autoStartCheck_, &QCheckBox::toggled, this, &McpSetupDialog::onAutoStartToggled);
  liveLayout->addWidget(autoStartCheck_);

  rootLayout->addWidget(liveBox);

  // 2) Toolchain & Mode box
  auto *tcBox = new QGroupBox(_("Detected Toolchain & Server Mode"), this);
  auto *tcForm = new QFormLayout(tcBox);
  tcForm->addRow(_("OpenSCAD Binary:"), makeStatusValue(tc_.openscad_bin, _("Not found"), tcBox));
  tcForm->addRow(_("Python:"),
                 makeStatusValue(tc_.python_bin,
                                 _("Not found (needed for 3D viewer, Cinema & HTTP bridge)"), tcBox));
  tcForm->addRow(_("MCP Launcher:"),
                 makeStatusValue(tc_.launcher_script,
                                 _("Not found (native openscad --mcp mode still works)"), tcBox));
  tcForm->addRow(_("Blender Cycles:"),
                 makeStatusValue(tc_.blender_bin,
                                 _("Optional — install Blender or set BLENDER_EXE for Cinema renders"),
                                 tcBox));

  modeCombo_ = new QComboBox(tcBox);
  modeCombo_->addItem(_("Full MCP Suite (Python Launcher — CAD + Cinema + Live GUI + 3D Viewer)"),
                      static_cast<int>(McpServerMode::FullSuiteLauncher));
  modeCombo_->addItem(_("Native Binary Only (openscad --mcp)"),
                      static_cast<int>(McpServerMode::NativeBinaryOnly));
  if (tc_.python_bin.empty() || tc_.launcher_script.empty()) {
    modeCombo_->setCurrentIndex(1);
  }
  connect(modeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
          &McpSetupDialog::onModeChanged);
  tcForm->addRow(_("Server Mode:"), modeCombo_);
  rootLayout->addWidget(tcBox);

  // 3) Assistant Tabs
  auto *tabs = new QTabWidget(this);

  // Tab 1: Antigravity
  {
    auto *page = new QWidget(tabs);
    auto *v = new QVBoxLayout(page);
    auto *info = new QLabel(
      _("Install or sync the OpenSCAD FRC Antigravity plugin (includes the interactive Three.js 3D "
        "Sidecar Viewer, live GUI sync, Blender Cycles cinema renderer, and FRC engineering tools)."),
      page);
    info->setWordWrap(true);
    v->addWidget(info);

    const QString targetDir = QString::fromStdString(antigravityPluginInstallDir().generic_string());
    auto *pathLbl = new QLabel(QString(_("Target directory: ")) +
                                 QStringLiteral("<code>%1</code>").arg(targetDir),
                               page);
    pathLbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(pathLbl);

    antigravityStatusLabel_ = new QLabel(page);
    antigravityStatusLabel_->setWordWrap(true);
    v->addWidget(antigravityStatusLabel_);

    antigravityPreview_ = makeReadOnlyCodeBox(page, 130);
    v->addWidget(antigravityPreview_, 1);

    auto *btns = new QHBoxLayout();
    antigravityInstallBtn_ = new QPushButton(_("Install / Sync Antigravity Plugin"), page);
    antigravityInstallBtn_->setEnabled(!tc_.plugin_source_dir.empty());
    connect(antigravityInstallBtn_, &QPushButton::clicked, this,
            &McpSetupDialog::onInstallAntigravityClicked);
    btns->addWidget(antigravityInstallBtn_);

    auto *openBtn = new QPushButton(_("Open Plugins Folder"), page);
    connect(openBtn, &QPushButton::clicked, this, &McpSetupDialog::onOpenAntigravityFolderClicked);
    btns->addWidget(openBtn);

    auto *copyBtn = new QPushButton(_("Copy mcp_config.json"), page);
    connect(copyBtn, &QPushButton::clicked, this,
            [this]() { copyTextToClipboard(antigravityPreview_->toPlainText(), _("mcp_config.json")); });
    btns->addWidget(copyBtn);
    btns->addStretch();
    v->addLayout(btns);

    tabs->addTab(page, _("Antigravity"));
  }

  // Tab 2: Claude (Desktop & Code)
  {
    auto *page = new QWidget(tabs);
    auto *v = new QVBoxLayout(page);

    auto *deskLbl = new QLabel(
      QString(_("<b>Claude Desktop</b> — merges <code>openscad_frc_mcp</code> into "
                "<code>%1</code> without overwriting other servers (a <code>.bak</code> backup is created)."))
        .arg(QString::fromStdString(claudeDesktopConfigPath().generic_string()).toHtmlEscaped()),
      page);
    deskLbl->setWordWrap(true);
    deskLbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(deskLbl);

    claudeJsonPreview_ = makeReadOnlyCodeBox(page, 140);
    v->addWidget(claudeJsonPreview_, 1);

    auto *deskBtns = new QHBoxLayout();
    auto *installClaudeBtn = new QPushButton(_("Install into Claude Desktop"), page);
    connect(installClaudeBtn, &QPushButton::clicked, this,
            &McpSetupDialog::onInstallClaudeDesktopClicked);
    deskBtns->addWidget(installClaudeBtn);

    auto *copyClaudeBtn = new QPushButton(_("Copy JSON"), page);
    connect(copyClaudeBtn, &QPushButton::clicked, this,
            [this]() { copyTextToClipboard(claudeJsonPreview_->toPlainText(), _("Claude JSON")); });
    deskBtns->addWidget(copyClaudeBtn);
    deskBtns->addStretch();
    v->addLayout(deskBtns);

    v->addSpacing(8);
    v->addWidget(new QLabel(_("<b>Claude Code CLI</b> — run in a terminal:"), page));
    auto *cliRow = new QHBoxLayout();
    claudeCliEdit_ = makeReadOnlyLineEdit(page);
    cliRow->addWidget(claudeCliEdit_, 1);
    auto *copyCliBtn = new QPushButton(_("Copy Command"), page);
    connect(copyCliBtn, &QPushButton::clicked, this,
            [this]() { copyTextToClipboard(claudeCliEdit_->text(), _("Claude Code CLI command")); });
    cliRow->addWidget(copyCliBtn);
    v->addLayout(cliRow);

    tabs->addTab(page, _("Claude (Desktop & Code)"));
  }

  // Tab 3: ChatGPT & Codex
  {
    auto *page = new QWidget(tabs);
    auto *v = new QVBoxLayout(page);

    auto *codexBox = new QGroupBox(_("ChatGPT Desktop / OpenAI Codex CLI (Local Stdio MCP)"), page);
    auto *cv = new QVBoxLayout(codexBox);
    auto *codexInfo = new QLabel(
      QString(_("Merges <code>[mcp_servers.openscad_frc]</code> into <code>%1</code> (with <code>.bak</code> backup)."))
        .arg(QString::fromStdString(codexConfigPath().generic_string()).toHtmlEscaped()),
      codexBox);
    codexInfo->setWordWrap(true);
    codexInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
    cv->addWidget(codexInfo);

    codexTomlPreview_ = makeReadOnlyCodeBox(codexBox, 100);
    cv->addWidget(codexTomlPreview_, 1);

    auto *cbtns = new QHBoxLayout();
    auto *installCodexBtn = new QPushButton(_("Install into ~/.codex/config.toml"), codexBox);
    connect(installCodexBtn, &QPushButton::clicked, this, &McpSetupDialog::onInstallCodexClicked);
    cbtns->addWidget(installCodexBtn);
    auto *copyTomlBtn = new QPushButton(_("Copy TOML"), codexBox);
    connect(copyTomlBtn, &QPushButton::clicked, this,
            [this]() { copyTextToClipboard(codexTomlPreview_->toPlainText(), _("Codex TOML")); });
    cbtns->addWidget(copyTomlBtn);
    cbtns->addStretch();
    cv->addLayout(cbtns);

    auto *codexCliRow = new QHBoxLayout();
    codexCliEdit_ = makeReadOnlyLineEdit(codexBox);
    codexCliRow->addWidget(codexCliEdit_, 1);
    auto *copyCodexCliBtn = new QPushButton(_("Copy codex mcp add"), codexBox);
    connect(copyCodexCliBtn, &QPushButton::clicked, this,
            [this]() { copyTextToClipboard(codexCliEdit_->text(), _("Codex CLI command")); });
    codexCliRow->addWidget(copyCodexCliBtn);
    cv->addLayout(codexCliRow);
    v->addWidget(codexBox);

    auto *webBox = new QGroupBox(_("ChatGPT Web / Developer Mode (Streamable HTTP Connector)"), page);
    auto *wf = new QFormLayout(webBox);
    auto *webNote = new QLabel(
      _("Start the token-authenticated HTTP MCP server locally, then expose it over HTTPS with "
        "Cloudflare Tunnel (or ngrok) and paste the resulting <code>https://.../mcp</code> URL into "
        "ChatGPT's MCP Connector settings."),
      webBox);
    webNote->setWordWrap(true);
    wf->addRow(webNote);

    auto *portTokRow = new QHBoxLayout();
    httpPortSpin_ = new QSpinBox(webBox);
    httpPortSpin_->setRange(1024, 65535);
    httpPortSpin_->setValue(27184);
    connect(httpPortSpin_, qOverload<int>(&QSpinBox::valueChanged), this,
            &McpSetupDialog::onModeChanged);
    portTokRow->addWidget(new QLabel(_("HTTP Port:"), webBox));
    portTokRow->addWidget(httpPortSpin_);
    httpTokenEdit_ = makeReadOnlyLineEdit(webBox);
    portTokRow->addWidget(new QLabel(_("Bearer Token:"), webBox));
    portTokRow->addWidget(httpTokenEdit_, 1);
    auto *regenBtn = new QPushButton(_("New Token"), webBox);
    connect(regenBtn, &QPushButton::clicked, this, &McpSetupDialog::onRegenerateTokenClicked);
    portTokRow->addWidget(regenBtn);
    wf->addRow(portTokRow);

    auto *srvRow = new QHBoxLayout();
    httpServerCmdEdit_ = makeReadOnlyLineEdit(webBox);
    srvRow->addWidget(httpServerCmdEdit_, 1);
    auto *copySrvBtn = new QPushButton(_("Copy"), webBox);
    connect(copySrvBtn, &QPushButton::clicked, this,
            [this]() { copyTextToClipboard(httpServerCmdEdit_->text(), _("HTTP server command")); });
    srvRow->addWidget(copySrvBtn);
    wf->addRow(_("1. Start Server:"), srvRow);

    auto *tunRow = new QHBoxLayout();
    cloudflaredCmdEdit_ = makeReadOnlyLineEdit(webBox);
    tunRow->addWidget(cloudflaredCmdEdit_, 1);
    auto *copyTunBtn = new QPushButton(_("Copy"), webBox);
    connect(copyTunBtn, &QPushButton::clicked, this,
            [this]() { copyTextToClipboard(cloudflaredCmdEdit_->text(), _("Tunnel command")); });
    tunRow->addWidget(copyTunBtn);
    wf->addRow(_("2. HTTPS Tunnel:"), tunRow);

    auto *liveRow2 = new QHBoxLayout();
    liveEndpointEdit_ = makeReadOnlyLineEdit(webBox);
    liveRow2->addWidget(liveEndpointEdit_, 1);
    auto *copyLive2Btn = new QPushButton(_("Copy"), webBox);
    connect(copyLive2Btn, &QPushButton::clicked, this,
            [this]() { copyTextToClipboard(liveEndpointEdit_->text(), _("Live GUI endpoint URL")); });
    liveRow2->addWidget(copyLive2Btn);
    wf->addRow(_("Live GUI URL:"), liveRow2);

    v->addWidget(webBox);
    tabs->addTab(page, _("ChatGPT && Codex"));
  }

  // Tab 4: Other MCP Clients
  {
    auto *page = new QWidget(tabs);
    auto *v = new QVBoxLayout(page);
    auto *info = new QLabel(
      _("Standard <code>mcpServers</code> JSON configuration compatible with Cursor, VS Code Copilot "
        "MCP, Windsurf, Cline, and other stdio MCP clients."),
      page);
    info->setWordWrap(true);
    v->addWidget(info);

    otherJsonPreview_ = makeReadOnlyCodeBox(page, 160);
    v->addWidget(otherJsonPreview_, 1);

    auto *btns = new QHBoxLayout();
    auto *copyBtn = new QPushButton(_("Copy JSON"), page);
    connect(copyBtn, &QPushButton::clicked, this,
            [this]() { copyTextToClipboard(otherJsonPreview_->toPlainText(), _("MCP JSON config")); });
    btns->addWidget(copyBtn);
    btns->addStretch();
    v->addLayout(btns);

    tabs->addTab(page, _("Other Clients"));
  }

  rootLayout->addWidget(tabs, 1);

  auto *closeBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
  connect(closeBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
  rootLayout->addWidget(closeBox);

  refreshServerStatus();
  refreshAllPreviews();
}

McpServerMode McpSetupDialog::currentMode() const
{
  return static_cast<McpServerMode>(modeCombo_->currentData().toInt());
}

void McpSetupDialog::refreshServerStatus()
{
  const bool running = mw_ && mw_->isLiveMcpRunning();
  const uint16_t port = running ? mw_->liveMcpPort() : static_cast<uint16_t>(serverPortSpin_->value());
  const QString url = QStringLiteral("http://127.0.0.1:%1/mcp").arg(port);
  if (running) {
    serverStatusLabel_->setText(
      QStringLiteral("<span style='color:#22a06b;'><b>&#9679; Running</b></span> &mdash; <code>%1</code>")
        .arg(url));
    serverToggleBtn_->setText(_("Stop Server"));
    serverPortSpin_->setEnabled(false);
  } else {
    serverStatusLabel_->setText(
      QStringLiteral("<span style='color:#888;'><b>&#9675; Stopped</b></span> &mdash; <code>%1</code>")
        .arg(url));
    serverToggleBtn_->setText(_("Start Server"));
    serverPortSpin_->setEnabled(true);
  }
  if (liveEndpointEdit_) {
    liveEndpointEdit_->setText(url);
  }
}

QString McpSetupDialog::readInstalledAntigravityVersion() const
{
  const fs::path manifest = antigravityPluginInstallDir() / "plugin.json";
  std::error_code ec;
  if (!fs::is_regular_file(manifest, ec)) return {};
  std::ifstream ifs(manifest);
  if (!ifs.is_open()) return {};
  try {
    const auto data = nlohmann::json::parse(ifs);
    if (data.contains("version") && data["version"].is_string()) {
      return QString::fromStdString(data["version"].get<std::string>());
    }
  } catch (...) {
  }
  return QStringLiteral("unknown");
}

void McpSetupDialog::refreshAllPreviews()
{
  const McpServerMode mode = currentMode();
  const std::string jsonSnippet = buildClaudeDesktopSnippet(tc_, mode);
  claudeJsonPreview_->setPlainText(QString::fromStdString(jsonSnippet));
  otherJsonPreview_->setPlainText(QString::fromStdString(jsonSnippet));
  claudeCliEdit_->setText(QString::fromStdString(buildClaudeCodeCommand(tc_, mode)));

  codexTomlPreview_->setPlainText(QString::fromStdString(buildCodexTomlSnippet(tc_, mode)));
  codexCliEdit_->setText(QString::fromStdString(buildCodexCliCommand(tc_, mode)));

  const uint16_t httpPort = static_cast<uint16_t>(httpPortSpin_->value());
  httpTokenEdit_->setText(QString::fromStdString(http_token_));
  httpServerCmdEdit_->setText(
    QString::fromStdString(buildHttpBridgeCommand(tc_, httpPort, http_token_)));
  cloudflaredCmdEdit_->setText(QString::fromStdString(buildCloudflaredCommand(httpPort)));

  // Antigravity installed manifest preview
  const QString installedVer = readInstalledAntigravityVersion();
  if (installedVer.isEmpty()) {
    antigravityStatusLabel_->setText(
      _("<span style='color:#cf6d17;'>Status: Not installed yet.</span>"));
  } else {
    antigravityStatusLabel_->setText(
      QString(_("<span style='color:#22a06b;'>&#10004; Installed (v%1)</span>")).arg(installedVer));
  }
  nlohmann::json agEntry = {
    {"command", tc_.python_bin.empty() ? "python" : tc_.python_bin},
    {"args", {"${PLUGIN_ROOT}/server/openscad_mcp_launcher.py"}},
  };
  if (!tc_.openscad_bin.empty()) {
    agEntry["env"] = {{"OPENSCAD_FRC_BIN", tc_.openscad_bin}};
  }
  nlohmann::json agCfg = {{"mcpServers", {{"openscad_frc_mcp", agEntry}}}};
  antigravityPreview_->setPlainText(QString::fromStdString(agCfg.dump(2) + "\n"));
}

void McpSetupDialog::copyTextToClipboard(const QString& text, const QString& label)
{
  if (auto *cb = QApplication::clipboard()) {
    cb->setText(text);
  }
  if (mw_ && mw_->statusBar()) {
    mw_->statusBar()->showMessage(QString(_("Copied %1 to clipboard.")).arg(label), 3500);
  }
}

void McpSetupDialog::onToggleServerClicked()
{
  if (!mw_) return;
  if (mw_->isLiveMcpRunning()) {
    mw_->stopLiveMcpServer();
  } else {
    const uint16_t port = static_cast<uint16_t>(serverPortSpin_->value());
    if (mw_->startLiveMcpServer(port)) {
      QSettingsCached settings;
      settings.setValue("mcp/liveServerPort", static_cast<unsigned int>(port));
    } else {
      QMessageBox::warning(
        this, _("Live MCP Server"),
        QString(_("Failed to start the Live GUI MCP server on port %1.\nCheck the Console for details."))
          .arg(port));
    }
  }
  refreshServerStatus();
}

void McpSetupDialog::onCopyLiveUrlClicked()
{
  const uint16_t port =
    mw_ && mw_->isLiveMcpRunning() ? mw_->liveMcpPort() : static_cast<uint16_t>(serverPortSpin_->value());
  copyTextToClipboard(QStringLiteral("http://127.0.0.1:%1/mcp").arg(port), _("Live MCP URL"));
}

void McpSetupDialog::onAutoStartToggled(bool checked)
{
  QSettingsCached settings;
  settings.setValue("mcp/autoStartLiveServer", checked);
  settings.setValue("mcp/liveServerPort", static_cast<unsigned int>(serverPortSpin_->value()));
}

void McpSetupDialog::onModeChanged()
{
  refreshAllPreviews();
}

void McpSetupDialog::onInstallAntigravityClicked()
{
  if (tc_.plugin_source_dir.empty()) {
    QMessageBox::warning(this, _("Antigravity Plugin"),
                         _("Could not locate source antigravity-plugin/openscad-frc directory."));
    return;
  }
  const fs::path target = antigravityPluginInstallDir();
  std::string err;
  if (!installAntigravityPlugin(fs::u8path(tc_.plugin_source_dir), target, tc_.openscad_bin, &err)) {
    QMessageBox::warning(this, _("Antigravity Plugin Install Failed"), QString::fromStdString(err));
    return;
  }
  refreshAllPreviews();
  QMessageBox::information(
    this, _("Antigravity Plugin Installed"),
    QString(_("Installed/synced OpenSCAD FRC plugin to:\n%1\n\nExisting server/external_cad_bridge.py was "
              "preserved. Restart or reload Antigravity plugins to pick up changes."))
      .arg(QString::fromStdString(target.generic_string())));
}

void McpSetupDialog::onOpenAntigravityFolderClicked()
{
  const fs::path parent = antigravityPluginInstallDir().parent_path();
  std::error_code ec;
  fs::create_directories(parent, ec);
  QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(parent.generic_string())));
}

void McpSetupDialog::onInstallClaudeDesktopClicked()
{
  const fs::path cfgPath = claudeDesktopConfigPath();
  std::string err;
  if (!installClaudeDesktopConfig(cfgPath, tc_, currentMode(), &err)) {
    QMessageBox::warning(this, _("Claude Desktop Config Failed"), QString::fromStdString(err));
    return;
  }
  QMessageBox::information(
    this, _("Claude Desktop Configured"),
    QString(_("Updated:\n%1\n\nOther MCP servers were preserved (backup saved as .bak).\nRestart Claude "
              "Desktop to activate openscad_frc_mcp."))
      .arg(QString::fromStdString(cfgPath.generic_string())));
}

void McpSetupDialog::onInstallCodexClicked()
{
  const fs::path cfgPath = codexConfigPath();
  std::string err;
  if (!installCodexConfig(cfgPath, tc_, currentMode(), &err)) {
    QMessageBox::warning(this, _("Codex Config Failed"), QString::fromStdString(err));
    return;
  }
  QMessageBox::information(
    this, _("Codex Configured"),
    QString(_("Updated:\n%1\n\nOther MCP servers were preserved (backup saved as .bak).\nRestart Codex / "
              "ChatGPT Desktop to activate openscad_frc."))
      .arg(QString::fromStdString(cfgPath.generic_string())));
}

void McpSetupDialog::onRegenerateTokenClicked()
{
  http_token_ = generateSessionToken();
  refreshAllPreviews();
}

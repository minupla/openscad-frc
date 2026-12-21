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

#include <QDialog>
#include <string>

#include "gui/ai/McpConfigGenerator.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class MainWindow;

class McpSetupDialog : public QDialog
{
  Q_OBJECT

public:
  explicit McpSetupDialog(MainWindow *main_window, QWidget *parent = nullptr);

private slots:
  void onToggleServerClicked();
  void onCopyLiveUrlClicked();
  void onAutoStartToggled(bool checked);
  void onModeChanged();
  void onInstallAntigravityClicked();
  void onOpenAntigravityFolderClicked();
  void onInstallClaudeDesktopClicked();
  void onInstallCodexClicked();
  void onRegenerateTokenClicked();

private:
  McpServerMode currentMode() const;
  void refreshServerStatus();
  void refreshAllPreviews();
  void copyTextToClipboard(const QString& text, const QString& label);
  QString readInstalledAntigravityVersion() const;

  MainWindow *mw_ = nullptr;
  McpToolchainPaths tc_;
  std::string http_token_;

  // Live GUI MCP Server controls
  QLabel *serverStatusLabel_ = nullptr;
  QSpinBox *serverPortSpin_ = nullptr;
  QPushButton *serverToggleBtn_ = nullptr;
  QPushButton *copyLiveUrlBtn_ = nullptr;
  QCheckBox *autoStartCheck_ = nullptr;

  // Mode selector
  QComboBox *modeCombo_ = nullptr;

  // Antigravity tab
  QLabel *antigravityStatusLabel_ = nullptr;
  QPushButton *antigravityInstallBtn_ = nullptr;
  QPlainTextEdit *antigravityPreview_ = nullptr;

  // Claude tab
  QPlainTextEdit *claudeJsonPreview_ = nullptr;
  QLineEdit *claudeCliEdit_ = nullptr;

  // ChatGPT & Codex tab
  QPlainTextEdit *codexTomlPreview_ = nullptr;
  QLineEdit *codexCliEdit_ = nullptr;
  QSpinBox *httpPortSpin_ = nullptr;
  QLineEdit *httpTokenEdit_ = nullptr;
  QLineEdit *httpServerCmdEdit_ = nullptr;
  QLineEdit *cloudflaredCmdEdit_ = nullptr;
  QLineEdit *liveEndpointEdit_ = nullptr;

  // Other clients tab
  QPlainTextEdit *otherJsonPreview_ = nullptr;
};

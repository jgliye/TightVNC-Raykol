// Raykol non-intrusive LoginDialog implementation.
// Uses upstream/tvnviewer/LoginDialog.h directly (zero ODR mismatch, zero changes to upstream/).
// Compiled in place of upstream/tvnviewer/LoginDialog.cpp by raykol/TvnViewer-Raykol.vcxproj.

#include "LoginDialog.h"
#include "HostBookPanel.h"
#include "NamingDefs.h"
#include "OptionsDialog.h"
#include "ConnectionData.h"

#include "win-system/Shell.h"

#include <map>
#include <memory>
#include <string>

namespace {

struct LoginDialogExt {
  std::unique_ptr<raykol::HostBookPanel> panel;
  bool hasPendingPassword = false;
  std::wstring pendingPassword;
};

std::map<const LoginDialog *, LoginDialogExt> &getExtMap() {
  static std::map<const LoginDialog *, LoginDialogExt> s_map;
  return s_map;
}

LoginDialogExt &getExt(const LoginDialog *dlg) {
  auto &m = getExtMap();
  auto &ext = m[dlg];
  if (!ext.panel) {
    ext.panel.reset(new raykol::HostBookPanel());
  }
  return ext;
}

} // namespace

LoginDialog::LoginDialog(TvnViewer *viewer)
: BaseDialog(IDD_LOGINDIALOG),
  m_viewer(viewer),
  m_isListening(false)
{
  getExt(this);
}

LoginDialog::~LoginDialog()
{
  getExtMap().erase(this);
}

BOOL LoginDialog::onInitDialog()
{
  setControlById(m_server, IDC_CSERVER);
  setControlById(m_listening, IDC_LISTENING);
  setControlById(m_ok, IDOK);
  updateHistory();

  LoginDialogExt &ext = getExt(this);
  ext.hasPendingPassword = false;
  ext.pendingPassword.clear();

  ext.panel->attach(
    m_ctrlThis.getWindow(),
    [this](const std::wstring &host, const std::wstring &/*password*/, bool /*hasPassword*/) {
      m_server.setText(host.c_str());
      ConnectionConfigSM ccsm(RegistryPaths::VIEWER_PATH, host.c_str());
      m_connectionConfig.loadFromStorage(&ccsm);
      enableConnect();
    },
    [this](const std::wstring &host, const std::wstring &password, bool hasPassword) {
      m_server.setText(host.c_str());
      ConnectionConfigSM ccsm(RegistryPaths::VIEWER_PATH, host.c_str());
      m_connectionConfig.loadFromStorage(&ccsm);
      enableConnect();

      LoginDialogExt &e = getExt(this);
      e.hasPendingPassword = hasPassword && !password.empty();
      e.pendingPassword = e.hasPendingPassword ? password : L"";
      onConnect();
    }
  );

  SetForegroundWindow(getControl()->getWindow());
  m_server.setFocus();
  if (m_isListening) {
    m_listening.setEnabled(false);
  }
  return TRUE;
}

void LoginDialog::enableConnect()
{
  StringStorage str;
  int iSelected = m_server.getSelectedItemIndex();
  if (iSelected == -1) {
    m_server.getText(&str);
    m_ok.setEnabled(!str.isEmpty());
  } else {
    m_ok.setEnabled(true);
  }
}

void LoginDialog::updateHistory()
{
  ConnectionHistory *conHistory;

  StringStorage currentServer;
  m_server.getText(&currentServer);
  m_server.removeAllItems();
  conHistory = ViewerConfig::getInstance()->getConnectionHistory();
  conHistory->load();
  for (size_t i = 0; i < conHistory->getHostCount(); i++) {
    m_server.insertItem(static_cast<int>(i), conHistory->getHost(i));
  }
  m_server.setText(currentServer.getString());
  if (m_server.getItemsCount()) {
    if (currentServer.isEmpty()) {
      m_server.setSelectedItem(0);
    }
    StringStorage server;
    m_server.getText(&server);
    ConnectionConfigSM ccsm(RegistryPaths::VIEWER_PATH,
                            server.getString());
    m_connectionConfig.loadFromStorage(&ccsm);
  }
}

void LoginDialog::onConnect()
{
  ConnectionHistory *conHistory = ViewerConfig::getInstance()->getConnectionHistory();

  m_server.getText(&m_serverHost);
  ConnectionData target;
  if (!target.setHost(&m_serverHost)) {
    MessageBox(m_ctrlThis.getWindow(), StringTable::getString(IDS_INVALID_SERVER_ADDRESS),
               StringTable::getString(IDS_MBC_TVNVIEWER), MB_OK | MB_ICONERROR);
    return;
  }

  LoginDialogExt &ext = getExt(this);
  if (ext.hasPendingPassword && !ext.pendingPassword.empty()) {
    StringStorage pwd(ext.pendingPassword.c_str());
    target.setPlainPassword(&pwd);
  } else if (ext.panel) {
    std::wstring savedPwd;
    if (ext.panel->resolveSavedPassword(m_serverHost.getString(), savedPwd) && !savedPwd.empty()) {
      StringStorage pwd(savedPwd.c_str());
      target.setPlainPassword(&pwd);
    }
  }
  ext.hasPendingPassword = false;
  ext.pendingPassword.clear();

  conHistory->load();
  conHistory->addHost(m_serverHost.getString());
  conHistory->save();

  if (!m_serverHost.isEmpty()) {
    ConnectionConfigSM ccsm(RegistryPaths::VIEWER_PATH, m_serverHost.getString());
    m_connectionConfig.saveToStorage(&ccsm);
  }

  m_viewer->newConnection(&target, &m_connectionConfig);
  // Keep the Host Book login window open so users can quickly launch multiple connections.
}

void LoginDialog::onConfiguration()
{
  m_viewer->postMessage(TvnViewer::WM_USER_CONFIGURATION);
}

BOOL LoginDialog::onOptions()
{
  OptionsDialog dialog;
  dialog.setConnectionConfig(&m_connectionConfig);
  dialog.setParent(getControl());
  if (dialog.showModal() == 1) {
    StringStorage server;
    m_server.getText(&server);
    if (!server.isEmpty()) {
      ConnectionConfigSM ccsm(RegistryPaths::VIEWER_PATH,
                              server.getString());
      m_connectionConfig.saveToStorage(&ccsm);
    }
    return FALSE;
  }
  return TRUE;
}

void LoginDialog::onOrder()
{
  openUrl(StringTable::getString(IDS_URL_LICENSING_FVC));
}

void LoginDialog::openUrl(const TCHAR *url)
{
  try {
    Shell::open(url, 0, 0);
  } catch (const SystemException &sysEx) {
    StringStorage message;
    message.format(StringTable::getString(IDS_FAILED_TO_OPEN_URL_FORMAT), sysEx.getMessage());
    MessageBox(m_ctrlThis.getWindow(),
               message.getString(),
               StringTable::getString(IDS_MBC_TVNVIEWER),
               MB_OK | MB_ICONEXCLAMATION);
  }
}

void LoginDialog::setListening(bool isListening)
{
  m_isListening = isListening;
  if (isListening) {
    m_listening.setEnabled(false);
  } else {
    m_listening.setEnabled(true);
  }
}

void LoginDialog::onListening()
{
  ConnectionConfigSM ccsm(RegistryPaths::VIEWER_PATH,
                          _T(".listen"));
  m_connectionConfig.loadFromStorage(&ccsm);

  m_listening.setEnabled(false);
  m_viewer->startListening(ViewerConfig::getInstance()->getListenPort());
}

void LoginDialog::onAbout()
{
  m_viewer->postMessage(TvnViewer::WM_USER_ABOUT);
}

BOOL LoginDialog::onCommand(UINT controlID, UINT notificationID)
{
  switch (controlID) {
  case IDC_CSERVER:
    switch (notificationID) {
    case CBN_DROPDOWN:
      updateHistory();
      break;

    case CBN_SELENDOK:
      {
        int selectedItemIndex = m_server.getSelectedItemIndex();
        if (selectedItemIndex < 0) {
          return FALSE;
        }
        StringStorage server;
        m_server.getItemText(selectedItemIndex, &server);
        ConnectionConfigSM ccsm(RegistryPaths::VIEWER_PATH,
                                server.getString());
        m_connectionConfig.loadFromStorage(&ccsm);
        break;
      }
    }
    enableConnect();
    break;

  case IDOK:
    onConnect();
    break;

  case IDCANCEL:
    kill(0);
    break;

  case IDC_BCONFIGURATION:
    onConfiguration();
    break;

  case IDC_BOPTIONS:
    return onOptions();

  case IDC_LISTENING:
    onListening();
    kill(0);
    break;

  case IDC_ORDER_SUPPORT_BUTTON:
    onOrder();
    break;

  case IDC_BABOUT:
    onAbout();
    break;

  default:
    return FALSE;
  }
  return TRUE;
}

StringStorage LoginDialog::getServerHost()
{
  return m_serverHost;
}

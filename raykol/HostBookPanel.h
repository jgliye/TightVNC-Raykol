#pragma once

#include "HostBookStore.h"
#include <windows.h>
#include <commctrl.h>
#include <functional>
#include <map>
#include <string>

namespace raykol {

class HostBookPanel {
public:
  using HostSelectCallback  = std::function<void(const std::wstring &host, const std::wstring &password, bool hasPassword)>;
  using HostConnectCallback = std::function<void(const std::wstring &host, const std::wstring &password, bool hasPassword)>;

  enum ControlId : UINT {
    IDC_HB_GROUPBOX   = 4200,
    IDC_HB_TREE       = 4201,
    IDC_HB_ADD        = 4202,
    IDC_HB_EDIT       = 4204,
    IDC_HB_DELETE     = 4205
  };

  HostBookPanel();
  ~HostBookPanel();

  // Attaches the Host Book panel to the right side of LoginDialog and installs
  // a Win32 window subclass to intercept WM_NOTIFY / WM_COMMAND / WM_NCDESTROY
  // without requiring any modification to upstream LoginDialog.h.
  void attach(HWND hDialog,
              HostSelectCallback onSelect,
              HostConnectCallback onConnect);
  void detach();

  // Lookup saved password for a given host address (used when user clicks Connect)
  bool resolveSavedPassword(const std::wstring &host, std::wstring &outPassword) const;

private:
  struct TreeNodeMeta {
    bool isGroup = false;
    bool isUngrouped = false;
    std::wstring groupName;
    size_t hostIndex = static_cast<size_t>(-1);
  };

  static LRESULT CALLBACK dialogSubclassProc(HWND hWnd, UINT uMsg, WPARAM wParam,
                                             LPARAM lParam, UINT_PTR uIdSubclass,
                                             DWORD_PTR dwRefData);

  bool handleCommand(UINT controlID, UINT notificationID);
  bool handleNotify(UINT controlID, LPARAM lParam);

  void populateTree(const std::wstring &selectGroup = L"", size_t selectHostIndex = static_cast<size_t>(-1));
  void updateButtons();
  bool getSelectedMeta(TreeNodeMeta &outMeta) const;
  std::wstring getCurrentTargetGroup() const;

  void onAddHost();
  void onEditSelected();
  void onDeleteSelected();
  void onConnectSelected();

  HWND m_hDlg = NULL;
  HWND m_hGroupBox = NULL;
  HWND m_hTree = NULL;
  HWND m_hBtnAdd = NULL;
  HWND m_hBtnEdit = NULL;
  HWND m_hBtnDelete = NULL;
  HIMAGELIST m_hImageList = NULL;
  bool m_subclassed = false;

  HostBookStore m_store;
  std::map<HTREEITEM, TreeNodeMeta> m_nodeMap;

  HostSelectCallback m_onSelect;
  HostConnectCallback m_onConnect;
};

} // namespace raykol

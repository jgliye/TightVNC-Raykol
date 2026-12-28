#include "HostBookPanel.h"
#include "HostBookDialogs.h"
#include "resource.h"

#include <algorithm>
#include <vector>

namespace raykol {

namespace {
const UINT_PTR kHostBookSubclassId = 0x524B4842; // 'RKHB'
}

HostBookPanel::HostBookPanel() {}

HostBookPanel::~HostBookPanel() {
  detach();
}

void HostBookPanel::detach() {
  if (m_subclassed && m_hDlg && IsWindow(m_hDlg)) {
    RemoveWindowSubclass(m_hDlg, dialogSubclassProc, kHostBookSubclassId);
  }
  m_subclassed = false;
  if (m_hImageList) {
    ImageList_Destroy(m_hImageList);
    m_hImageList = NULL;
  }
  m_nodeMap.clear();
  m_hDlg = NULL;
  m_hGroupBox = NULL;
  m_hTree = NULL;
  m_hBtnAdd = NULL;
  m_hBtnEdit = NULL;
  m_hBtnDelete = NULL;
}

LRESULT CALLBACK HostBookPanel::dialogSubclassProc(HWND hWnd, UINT uMsg, WPARAM wParam,
                                                   LPARAM lParam, UINT_PTR uIdSubclass,
                                                   DWORD_PTR dwRefData) {
  HostBookPanel *self = reinterpret_cast<HostBookPanel *>(dwRefData);
  if (self) {
    if (uMsg == WM_COMMAND) {
      if (self->handleCommand(LOWORD(wParam), HIWORD(wParam))) {
        return 0;
      }
    } else if (uMsg == WM_NOTIFY) {
      if (self->handleNotify(static_cast<UINT>(wParam), lParam)) {
        return 0;
      }
    } else if (uMsg == WM_NCDESTROY) {
      RemoveWindowSubclass(hWnd, dialogSubclassProc, uIdSubclass);
      self->m_subclassed = false;
      self->m_hDlg = NULL;
      self->detach();
      return DefSubclassProc(hWnd, uMsg, wParam, lParam);
    }
  }
  return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

void HostBookPanel::attach(HWND hDialog,
                           HostSelectCallback onSelect,
                           HostConnectCallback onConnect) {
  detach();
  m_hDlg = hDialog;
  m_onSelect = std::move(onSelect);
  m_onConnect = std::move(onConnect);

  INITCOMMONCONTROLSEX icex = {};
  icex.dwSize = sizeof(icex);
  icex.dwICC = ICC_TREEVIEW_CLASSES | ICC_STANDARD_CLASSES;
  InitCommonControlsEx(&icex);

  // Set clean Unicode title
  SetWindowTextW(m_hDlg, L"New TightVNC Connection - Raykol");

  RECT rcClient = {};
  RECT rcWindow = {};
  GetClientRect(m_hDlg, &rcClient);
  GetWindowRect(m_hDlg, &rcWindow);

  // Compute DPI-aware metrics from the original dialog height/width
  const int origClientW = rcClient.right - rcClient.left;
  const int origClientH = rcClient.bottom - rcClient.top;
  const int margin = (origClientW > 0) ? (origClientW / 38) : 10;
  const int panelW = (origClientW > 0) ? static_cast<int>(origClientW * 0.82) : 340;
  const int newWinW = (rcWindow.right - rcWindow.left) + panelW + margin;
  const int newWinH = rcWindow.bottom - rcWindow.top;

  // Expand dialog to the right and re-center on work area
  RECT rcWork = {};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &rcWork, 0);
  int newX = rcWork.left + ((rcWork.right - rcWork.left) - newWinW) / 2;
  int newY = rcWork.top + ((rcWork.bottom - rcWork.top) - newWinH) / 2;
  SetWindowPos(m_hDlg, NULL, newX, newY, newWinW, newWinH, SWP_NOZORDER | SWP_NOACTIVATE);

  HFONT hFont = reinterpret_cast<HFONT>(SendMessageW(m_hDlg, WM_GETFONT, 0, 0));
  HINSTANCE hInst = GetModuleHandleW(NULL);

  const int panelX = origClientW;
  const int panelY = margin;
  const int panelH = origClientH - margin * 2;
  const int btnH = (origClientH > 0) ? static_cast<int>(origClientH * 0.095) : 26;
  const int innerPad = margin;

  m_hGroupBox = CreateWindowExW(
    0, L"BUTTON", L"Host Book",
    WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
    panelX, panelY, panelW, panelH,
    m_hDlg, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(IDC_HB_GROUPBOX)), hInst, NULL);

  const int treeX = panelX + innerPad;
  const int treeY = panelY + static_cast<int>(btnH * 0.85);
  const int treeW = panelW - innerPad * 2;
  const int treeH = panelH - (treeY - panelY) - btnH - innerPad * 2;

  m_hTree = CreateWindowExW(
    WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"",
    WS_CHILD | WS_VISIBLE | WS_TABSTOP |
    TVS_HASLINES | TVS_LINESATROOT | TVS_HASBUTTONS | TVS_SHOWSELALWAYS,
    treeX, treeY, treeW, treeH,
    m_hDlg, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(IDC_HB_TREE)), hInst, NULL);

  // ImageList using official TightVNC folder & file icons
  m_hImageList = ImageList_Create(16, 16, ILC_COLOR32 | ILC_MASK, 2, 2);
  HICON hFolder = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(IDI_FOLDER_ICON), IMAGE_ICON, 16, 16, 0));
  HICON hFile   = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(IDI_FILE_ICON), IMAGE_ICON, 16, 16, 0));
  if (hFolder) {
    ImageList_AddIcon(m_hImageList, hFolder);
    DestroyIcon(hFolder);
  }
  if (hFile) {
    ImageList_AddIcon(m_hImageList, hFile);
    DestroyIcon(hFile);
  }
  TreeView_SetImageList(m_hTree, m_hImageList, TVSIL_NORMAL);

  // 3 bottom buttons: 添加... | 编辑... | 删除
  const int btnGap = 8;
  const int btnW = (treeW - btnGap * 2) / 3;
  const int btnY = treeY + treeH + innerPad;

  m_hBtnAdd = CreateWindowExW(
    0, L"BUTTON", L"\u6dfb\u52a0...",
    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
    treeX, btnY, btnW, btnH,
    m_hDlg, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(IDC_HB_ADD)), hInst, NULL);

  m_hBtnEdit = CreateWindowExW(
    0, L"BUTTON", L"\u7f16\u8f91...",
    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
    treeX + (btnW + btnGap), btnY, btnW, btnH,
    m_hDlg, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(IDC_HB_EDIT)), hInst, NULL);

  m_hBtnDelete = CreateWindowExW(
    0, L"BUTTON", L"\u5220\u9664",
    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
    treeX + (btnW + btnGap) * 2, btnY, treeW - (btnW + btnGap) * 2, btnH,
    m_hDlg, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(IDC_HB_DELETE)), hInst, NULL);

  if (hFont) {
    HWND ctrls[] = { m_hGroupBox, m_hTree, m_hBtnAdd, m_hBtnEdit, m_hBtnDelete };
    for (HWND h : ctrls) {
      if (h) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(hFont), TRUE);
    }
  }

  m_store.load();
  populateTree();
  updateButtons();

  if (SetWindowSubclass(m_hDlg, dialogSubclassProc, kHostBookSubclassId,
                        reinterpret_cast<DWORD_PTR>(this))) {
    m_subclassed = true;
  }
}

void HostBookPanel::populateTree(const std::wstring &selectGroup, size_t selectHostIndex) {
  if (!m_hTree) return;

  SendMessageW(m_hTree, WM_SETREDRAW, FALSE, 0);
  TreeView_DeleteAllItems(m_hTree);
  m_nodeMap.clear();

  const auto &hosts = m_store.getHosts();
  const auto &groups = m_store.getGroups();

  HTREEITEM itemToSelect = NULL;

  // Helper to insert a group node + its child hosts
  auto insertGroupNode = [&](const std::wstring &groupKey, const std::wstring &displayLabel, bool isUngrouped) {
    std::vector<size_t> memberIndices;
    for (size_t i = 0; i < hosts.size(); ++i) {
      if (hosts[i].group == groupKey) {
        memberIndices.push_back(i);
      }
    }

    // Always show "(未分组)" if it has hosts OR if there are no groups at all
    if (isUngrouped && memberIndices.empty() && !groups.empty()) {
      return;
    }

    std::wstring nodeText = displayLabel;
    if (!memberIndices.empty()) {
      nodeText += L" (" + std::to_wstring(memberIndices.size()) + L")";
    }

    TVINSERTSTRUCTW tvis = {};
    tvis.hParent = TVI_ROOT;
    tvis.hInsertAfter = TVI_LAST;
    tvis.item.mask = TVIF_TEXT | TVIF_IMAGE | TVIF_SELECTEDIMAGE;
    tvis.item.pszText = const_cast<wchar_t *>(nodeText.c_str());
    tvis.item.iImage = 0;
    tvis.item.iSelectedImage = 0;
    HTREEITEM hGroupItem = TreeView_InsertItem(m_hTree, &tvis);

    TreeNodeMeta gm;
    gm.isGroup = true;
    gm.isUngrouped = isUngrouped;
    gm.groupName = groupKey;
    m_nodeMap[hGroupItem] = gm;

    if (!selectGroup.empty() && !isUngrouped && selectGroup == groupKey && selectHostIndex == static_cast<size_t>(-1)) {
      itemToSelect = hGroupItem;
    }

    for (size_t idx : memberIndices) {
      const HostEntry &e = hosts[idx];
      std::wstring label = e.name + L" [" + e.host + L"]";
      if (e.hasPassword) {
        label += L" [\u5df2\u5b58\u5bc6\u7801]"; // [已存密码]
      }

      TVINSERTSTRUCTW cvis = {};
      cvis.hParent = hGroupItem;
      cvis.hInsertAfter = TVI_LAST;
      cvis.item.mask = TVIF_TEXT | TVIF_IMAGE | TVIF_SELECTEDIMAGE;
      cvis.item.pszText = const_cast<wchar_t *>(label.c_str());
      cvis.item.iImage = 1;
      cvis.item.iSelectedImage = 1;
      HTREEITEM hHostItem = TreeView_InsertItem(m_hTree, &cvis);

      TreeNodeMeta hm;
      hm.isGroup = false;
      hm.isUngrouped = false;
      hm.groupName = e.group;
      hm.hostIndex = idx;
      m_nodeMap[hHostItem] = hm;

      if (idx == selectHostIndex) {
        itemToSelect = hHostItem;
      }
    }

    TreeView_Expand(m_hTree, hGroupItem, TVE_EXPAND);
  };

  // First show ungrouped root "(未分组)" cleanly in Unicode
  insertGroupNode(L"", HostBookStore::UNGROUPED_LABEL, true);

  // Then show all named groups
  for (const auto &g : groups) {
    insertGroupNode(g, g, false);
  }

  if (itemToSelect) {
    TreeView_SelectItem(m_hTree, itemToSelect);
    TreeView_EnsureVisible(m_hTree, itemToSelect);
  }

  SendMessageW(m_hTree, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(m_hTree, NULL, TRUE);
}

bool HostBookPanel::getSelectedMeta(TreeNodeMeta &outMeta) const {
  if (!m_hTree) return false;
  HTREEITEM hSel = TreeView_GetSelection(m_hTree);
  if (!hSel) return false;
  auto it = m_nodeMap.find(hSel);
  if (it == m_nodeMap.end()) return false;
  outMeta = it->second;
  return true;
}

std::wstring HostBookPanel::getCurrentTargetGroup() const {
  TreeNodeMeta meta;
  if (!getSelectedMeta(meta)) {
    return L"";
  }
  return meta.isUngrouped ? L"" : meta.groupName;
}

void HostBookPanel::updateButtons() {
  TreeNodeMeta meta;
  bool hasSel = getSelectedMeta(meta);
  bool canEdit = hasSel && !meta.isUngrouped;
  bool canDelete = hasSel && !meta.isUngrouped;

  if (m_hBtnEdit)   EnableWindow(m_hBtnEdit, canEdit ? TRUE : FALSE);
  if (m_hBtnDelete) EnableWindow(m_hBtnDelete, canDelete ? TRUE : FALSE);
}

void HostBookPanel::onAddHost() {
  HostEntry entry;
  entry.group = getCurrentTargetGroup();
  if (showHostEditDialog(m_hDlg, false, entry, m_store.getGroups())) {
    size_t newIdx = m_store.addHost(entry);
    populateTree(L"", newIdx);
    updateButtons();
  }
}

void HostBookPanel::onEditSelected() {
  TreeNodeMeta meta;
  if (!getSelectedMeta(meta)) {
    return;
  }

  if (meta.isGroup) {
    if (meta.isUngrouped) {
      MessageBoxW(m_hDlg,
                  L"\u201c(\u672a\u5206\u7ec4)\u201d\u4e3a\u7cfb\u7edf\u9ed8\u8ba4\u6839\u8282\u70b9\uff0c\u4e0d\u53ef\u91cd\u547d\u540d\u3002\u53ef\u5728\u6dfb\u52a0\u6216\u7f16\u8f91\u4e3b\u673a\u65f6\u76f4\u63a5\u8f93\u5165\u65b0\u5206\u7ec4\u540d\u3002",
                  L"TightVNC Viewer", MB_OK | MB_ICONINFORMATION);
      return;
    }
    std::wstring newName = meta.groupName;
    if (showGroupEditDialog(m_hDlg, true, newName)) {
      if (m_store.renameGroup(meta.groupName, newName)) {
        populateTree(newName);
        updateButtons();
      }
    }
    return;
  }

  const auto &hosts = m_store.getHosts();
  if (meta.hostIndex >= hosts.size()) {
    return;
  }
  HostEntry entry = hosts[meta.hostIndex];
  if (showHostEditDialog(m_hDlg, true, entry, m_store.getGroups())) {
    m_store.updateHost(meta.hostIndex, entry);
    populateTree(L"", meta.hostIndex);
    updateButtons();
    if (m_onSelect) {
      m_onSelect(entry.host, entry.password, entry.hasPassword);
    }
  }
}

void HostBookPanel::onDeleteSelected() {
  TreeNodeMeta meta;
  if (!getSelectedMeta(meta) || meta.isUngrouped) {
    return;
  }

  if (meta.isGroup) {
    std::wstring msg = L"\u786e\u5b9a\u5220\u9664\u5206\u7ec4\u201c" + meta.groupName +
                       L"\u201d\u5417\uff1f\n\u8be5\u5206\u7ec4\u4e0b\u7684\u4e3b\u673a\u5c06\u81ea\u52a8\u79fb\u81f3\u201c(\u672a\u5206\u7ec4)\u201d\uff0c\u4e0d\u4f1a\u4e22\u5931\u3002";
    if (MessageBoxW(m_hDlg, msg.c_str(), L"TightVNC Viewer", MB_YESNO | MB_ICONQUESTION) == IDYES) {
      m_store.deleteGroup(meta.groupName, true);
      populateTree();
      updateButtons();
    }
    return;
  }

  const auto &hosts = m_store.getHosts();
  if (meta.hostIndex >= hosts.size()) {
    return;
  }
  const HostEntry &e = hosts[meta.hostIndex];
  std::wstring msg = L"\u786e\u5b9a\u5220\u9664\u4e3b\u673a\u201c" + e.name + L" [" + e.host + L"]\u201d\u5417\uff1f";
  if (MessageBoxW(m_hDlg, msg.c_str(), L"TightVNC Viewer", MB_YESNO | MB_ICONQUESTION) == IDYES) {
    m_store.deleteHost(meta.hostIndex);
    populateTree();
    updateButtons();
  }
}

void HostBookPanel::onConnectSelected() {
  TreeNodeMeta meta;
  if (!getSelectedMeta(meta) || meta.isGroup) {
    return;
  }
  const auto &hosts = m_store.getHosts();
  if (meta.hostIndex < hosts.size() && m_onConnect) {
    const HostEntry &e = hosts[meta.hostIndex];
    m_onConnect(e.host, e.password, e.hasPassword);
  }
}

bool HostBookPanel::handleCommand(UINT controlID, UINT /*notificationID*/) {
  switch (controlID) {
  case IDC_HB_ADD:
    onAddHost();
    return true;
  case IDC_HB_EDIT:
    onEditSelected();
    return true;
  case IDC_HB_DELETE:
    onDeleteSelected();
    return true;
  default:
    return false;
  }
}

bool HostBookPanel::handleNotify(UINT controlID, LPARAM lParam) {
  if (controlID != IDC_HB_TREE || !lParam) {
    return false;
  }

  NMHDR *hdr = reinterpret_cast<NMHDR *>(lParam);
  switch (hdr->code) {
  case TVN_SELCHANGEDW: {
    updateButtons();
    TreeNodeMeta meta;
    if (getSelectedMeta(meta) && !meta.isGroup) {
      const auto &hosts = m_store.getHosts();
      if (meta.hostIndex < hosts.size() && m_onSelect) {
        const HostEntry &e = hosts[meta.hostIndex];
        m_onSelect(e.host, e.password, e.hasPassword);
      }
    }
    return true;
  }

  case NM_DBLCLK: {
    TreeNodeMeta meta;
    if (getSelectedMeta(meta) && !meta.isGroup) {
      onConnectSelected();
      return true;
    }
    return false;
  }

  case TVN_KEYDOWN: {
    NMTVKEYDOWN *kd = reinterpret_cast<NMTVKEYDOWN *>(lParam);
    if (kd->wVKey == VK_F2) {
      onEditSelected();
      return true;
    }
    if (kd->wVKey == VK_DELETE) {
      onDeleteSelected();
      return true;
    }
    break;
  }
  }
  return false;
}

bool HostBookPanel::resolveSavedPassword(const std::wstring &host, std::wstring &outPassword) const {
  // Prefer currently selected host if its address matches (handles duplicate IPs with different passwords)
  TreeNodeMeta meta;
  if (getSelectedMeta(meta) && !meta.isGroup) {
    const auto &hosts = m_store.getHosts();
    if (meta.hostIndex < hosts.size()) {
      const HostEntry &e = hosts[meta.hostIndex];
      if (e.host == HostBookStore::trim(host) && e.hasPassword && !e.password.empty()) {
        outPassword = e.password;
        return true;
      }
    }
  }
  return m_store.findPasswordByHost(host, outPassword);
}

} // namespace raykol

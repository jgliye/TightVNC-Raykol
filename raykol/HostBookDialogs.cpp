#include "HostBookDialogs.h"

#include <commctrl.h>
#include <vector>

namespace raykol {

namespace {

enum {
  IDC_RK_NAME_EDIT     = 4101,
  IDC_RK_HOST_EDIT     = 4102,
  IDC_RK_GROUP_COMBO   = 4103,
  IDC_RK_PASS_EDIT     = 4104,
  IDC_RK_SHOW_PASS_CHK = 4105,
  IDC_RK_GROUP_EDIT    = 4106
};

// Minimal helper to build a standard DLGTEMPLATE in memory (no .rc modification needed)
class DlgTemplateBuilder {
public:
  DlgTemplateBuilder(const wchar_t *title, short width, short height, WORD itemCount) {
    DLGTEMPLATE tpl = {};
    tpl.style = DS_SETFONT | DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    tpl.cdit = itemCount;
    tpl.cx = width;
    tpl.cy = height;
    appendRaw(&tpl, sizeof(tpl));
    appendWord(0); // no menu
    appendWord(0); // default dialog class
    appendWString(title);
    appendWord(9); // font size
    appendWString(L"Microsoft YaHei UI");
  }

  void addControl(WORD atomClass, DWORD style, short x, short y, short cx, short cy,
                  WORD id, const wchar_t *text) {
    alignDword();
    DLGITEMTEMPLATE item = {};
    item.style = style | WS_CHILD | WS_VISIBLE;
    item.x = x;
    item.y = y;
    item.cx = cx;
    item.cy = cy;
    item.id = id;
    appendRaw(&item, sizeof(item));
    appendWord(0xFFFF);
    appendWord(atomClass);
    appendWString(text ? text : L"");
    appendWord(0); // no creation data
  }

  LPCDLGTEMPLATEW data() const {
    return reinterpret_cast<LPCDLGTEMPLATEW>(m_buf.data());
  }

private:
  void alignDword() {
    while ((m_buf.size() % 4) != 0) {
      m_buf.push_back(0);
    }
  }

  void appendRaw(const void *ptr, size_t len) {
    const BYTE *b = static_cast<const BYTE *>(ptr);
    m_buf.insert(m_buf.end(), b, b + len);
  }

  void appendWord(WORD w) {
    appendRaw(&w, sizeof(w));
  }

  void appendWString(const wchar_t *s) {
    size_t len = wcslen(s) + 1;
    appendRaw(s, len * sizeof(wchar_t));
  }

  std::vector<BYTE> m_buf;
};

std::wstring getDlgText(HWND hDlg, int id) {
  HWND hCtrl = GetDlgItem(hDlg, id);
  if (!hCtrl) return L"";
  int len = GetWindowTextLengthW(hCtrl);
  std::wstring buf(static_cast<size_t>(len), L'\0');
  if (len > 0) {
    GetWindowTextW(hCtrl, &buf[0], len + 1);
  }
  return buf;
}

struct HostDlgContext {
  bool isEdit;
  HostEntry *entry;
  const std::vector<std::wstring> *groups;
};

INT_PTR CALLBACK HostEditDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
  HostDlgContext *ctx = reinterpret_cast<HostDlgContext *>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));

  switch (msg) {
  case WM_INITDIALOG: {
    ctx = reinterpret_cast<HostDlgContext *>(lParam);
    SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ctx));

    SetDlgItemTextW(hDlg, IDC_RK_NAME_EDIT, ctx->entry->name.c_str());
    SetDlgItemTextW(hDlg, IDC_RK_HOST_EDIT, ctx->entry->host.c_str());
    SetDlgItemTextW(hDlg, IDC_RK_PASS_EDIT, ctx->entry->password.c_str());

    HWND hCombo = GetDlgItem(hDlg, IDC_RK_GROUP_COMBO);
    SendMessageW(hCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(HostBookStore::UNGROUPED_LABEL));
    for (const auto &g : *(ctx->groups)) {
      SendMessageW(hCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(g.c_str()));
    }
    if (ctx->entry->group.empty()) {
      SendMessageW(hCombo, CB_SETCURSEL, 0, 0);
    } else {
      LRESULT idx = SendMessageW(hCombo, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1),
                                 reinterpret_cast<LPARAM>(ctx->entry->group.c_str()));
      if (idx != CB_ERR) {
        SendMessageW(hCombo, CB_SETCURSEL, static_cast<WPARAM>(idx), 0);
      } else {
        SetWindowTextW(hCombo, ctx->entry->group.c_str());
      }
    }

    SetFocus(GetDlgItem(hDlg, IDC_RK_NAME_EDIT));
    return FALSE;
  }

  case WM_COMMAND: {
    WORD id = LOWORD(wParam);
    if (id == IDC_RK_SHOW_PASS_CHK) {
      BOOL checked = (IsDlgButtonChecked(hDlg, IDC_RK_SHOW_PASS_CHK) == BST_CHECKED);
      HWND hPass = GetDlgItem(hDlg, IDC_RK_PASS_EDIT);
      SendMessageW(hPass, EM_SETPASSWORDCHAR, checked ? 0 : L'*', 0);
      InvalidateRect(hPass, NULL, TRUE);
      return TRUE;
    }
    if (id == IDOK) {
      std::wstring name = HostBookStore::trim(getDlgText(hDlg, IDC_RK_NAME_EDIT));
      std::wstring host = HostBookStore::trim(getDlgText(hDlg, IDC_RK_HOST_EDIT));
      std::wstring group = HostBookStore::trim(getDlgText(hDlg, IDC_RK_GROUP_COMBO));
      std::wstring pass = getDlgText(hDlg, IDC_RK_PASS_EDIT);

      if (host.empty()) {
        MessageBoxW(hDlg, L"\u8bf7\u8f93\u5165\u4e3b\u673a\u5730\u5740\uff08IP \u6216 IP::\u7aef\u53e3\uff09\u3002",
                    L"TightVNC Viewer", MB_OK | MB_ICONWARNING);
        SetFocus(GetDlgItem(hDlg, IDC_RK_HOST_EDIT));
        return TRUE;
      }
      if (name.empty()) {
        name = host;
      }
      if (group == HostBookStore::UNGROUPED_LABEL) {
        group.clear();
      }

      ctx->entry->name = name;
      ctx->entry->host = host;
      ctx->entry->group = group;
      ctx->entry->password = pass;
      ctx->entry->hasPassword = !pass.empty();
      EndDialog(hDlg, IDOK);
      return TRUE;
    }
    if (id == IDCANCEL) {
      EndDialog(hDlg, IDCANCEL);
      return TRUE;
    }
    break;
  }
  }
  return FALSE;
}

struct GroupDlgContext {
  bool isRename;
  std::wstring *groupName;
};

INT_PTR CALLBACK GroupEditDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
  GroupDlgContext *ctx = reinterpret_cast<GroupDlgContext *>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));

  switch (msg) {
  case WM_INITDIALOG: {
    ctx = reinterpret_cast<GroupDlgContext *>(lParam);
    SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ctx));
    SetDlgItemTextW(hDlg, IDC_RK_GROUP_EDIT, ctx->groupName->c_str());
    HWND hEdit = GetDlgItem(hDlg, IDC_RK_GROUP_EDIT);
    SetFocus(hEdit);
    SendMessageW(hEdit, EM_SETSEL, 0, -1);
    return FALSE;
  }

  case WM_COMMAND: {
    WORD id = LOWORD(wParam);
    if (id == IDOK) {
      std::wstring name = HostBookStore::trim(getDlgText(hDlg, IDC_RK_GROUP_EDIT));
      if (name.empty() || name == HostBookStore::UNGROUPED_LABEL) {
        MessageBoxW(hDlg, L"\u8bf7\u8f93\u5165\u6709\u6548\u7684\u5206\u7ec4\u540d\u79f0\u3002",
                    L"TightVNC Viewer", MB_OK | MB_ICONWARNING);
        SetFocus(GetDlgItem(hDlg, IDC_RK_GROUP_EDIT));
        return TRUE;
      }
      *ctx->groupName = name;
      EndDialog(hDlg, IDOK);
      return TRUE;
    }
    if (id == IDCANCEL) {
      EndDialog(hDlg, IDCANCEL);
      return TRUE;
    }
    break;
  }
  }
  return FALSE;
}

} // namespace

bool showHostEditDialog(HWND parent,
                        bool isEdit,
                        HostEntry &entry,
                        const std::vector<std::wstring> &groups) {
  // Dialog class atoms: 0x0080=Button, 0x0081=Edit, 0x0082=Static, 0x0085=ComboBox
  const wchar_t *title = isEdit
    ? L"\u7f16\u8f91\u4e3b\u673a"   // 编辑主机
    : L"\u6dfb\u52a0\u4e3b\u673a";  // 添加主机

  DlgTemplateBuilder b(title, 250, 140, 12);

  b.addControl(0x0082, SS_LEFT, 10, 13, 52, 10, 0xFFFF, L"\u8282\u70b9\u540d\u79f0:");
  b.addControl(0x0081, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 66, 10, 172, 14, IDC_RK_NAME_EDIT, L"");

  b.addControl(0x0082, SS_LEFT, 10, 33, 52, 10, 0xFFFF, L"\u4e3b\u673a\u5730\u5740:");
  b.addControl(0x0081, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 66, 30, 172, 14, IDC_RK_HOST_EDIT, L"");

  b.addControl(0x0082, SS_LEFT, 10, 53, 52, 10, 0xFFFF, L"\u6240\u5c5e\u5206\u7ec4:");
  b.addControl(0x0085, WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL, 66, 50, 172, 80, IDC_RK_GROUP_COMBO, L"");

  b.addControl(0x0082, SS_LEFT, 10, 73, 52, 10, 0xFFFF, L"\u8fde\u63a5\u5bc6\u7801:");
  b.addControl(0x0081, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD, 66, 70, 118, 14, IDC_RK_PASS_EDIT, L"");
  b.addControl(0x0080, WS_TABSTOP | BS_AUTOCHECKBOX, 190, 71, 52, 12, IDC_RK_SHOW_PASS_CHK, L"\u663e\u793a\u5bc6\u7801");

  b.addControl(0x0082, SS_LEFT, 10, 91, 228, 18, 0xFFFF,
               L"\u5206\u7ec4\u53ef\u76f4\u63a5\u8f93\u5165\u65b0\u540d\u79f0\u81ea\u52a8\u521b\u5efa\uff1b\u5bc6\u7801\u7559\u7a7a\u5219\u8fde\u63a5\u65f6\u624b\u52a8\u8f93\u5165\uff08DPAPI \u52a0\u5bc6\u5b58\u50a8\uff09\u3002");

  b.addControl(0x0080, WS_TABSTOP | BS_DEFPUSHBUTTON, 132, 116, 50, 15, IDOK, L"\u786e\u5b9a");
  b.addControl(0x0080, WS_TABSTOP | BS_PUSHBUTTON,    188, 116, 50, 15, IDCANCEL, L"\u53d6\u6d88");

  HostDlgContext ctx{ isEdit, &entry, &groups };
  INT_PTR res = DialogBoxIndirectParamW(GetModuleHandleW(NULL), b.data(), parent,
                                        HostEditDlgProc, reinterpret_cast<LPARAM>(&ctx));
  return res == IDOK;
}

bool showGroupEditDialog(HWND parent,
                         bool isRename,
                         std::wstring &groupName) {
  const wchar_t *title = isRename
    ? L"\u91cd\u547d\u540d\u5206\u7ec4"   // 重命名分组
    : L"\u65b0\u5efa\u5206\u7ec4";        // 新建分组

  DlgTemplateBuilder b(title, 220, 68, 4);
  b.addControl(0x0082, SS_LEFT, 10, 15, 50, 10, 0xFFFF, L"\u5206\u7ec4\u540d\u79f0:");
  b.addControl(0x0081, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 64, 12, 144, 14, IDC_RK_GROUP_EDIT, L"");
  b.addControl(0x0080, WS_TABSTOP | BS_DEFPUSHBUTTON, 102, 42, 50, 15, IDOK, L"\u786e\u5b9a");
  b.addControl(0x0080, WS_TABSTOP | BS_PUSHBUTTON,    158, 42, 50, 15, IDCANCEL, L"\u53d6\u6d88");

  GroupDlgContext ctx{ isRename, &groupName };
  INT_PTR res = DialogBoxIndirectParamW(GetModuleHandleW(NULL), b.data(), parent,
                                        GroupEditDlgProc, reinterpret_cast<LPARAM>(&ctx));
  return res == IDOK;
}

} // namespace raykol

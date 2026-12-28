#pragma once

#include "HostBookStore.h"
#include <windows.h>
#include <string>
#include <vector>

namespace raykol {

// Modal dialog for adding or editing a host entry (supports name, host, group, password)
bool showHostEditDialog(HWND parent,
                        bool isEdit,
                        HostEntry &entry,
                        const std::vector<std::wstring> &groups);

// Modal dialog for creating or renaming a group
bool showGroupEditDialog(HWND parent,
                         bool isRename,
                         std::wstring &groupName);

} // namespace raykol

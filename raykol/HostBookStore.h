#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace raykol {

struct HostEntry {
  std::wstring group;       // Empty means "(未分组)"
  std::wstring name;        // Display name
  std::wstring host;        // Host/IP (e.g. "10.168.9.76" or "10.168.9.76::5902")
  std::wstring password;    // Plaintext in memory only; stored DPAPI-encrypted in hostbook.ini
  bool hasPassword = false; // True when a password is saved for this host
};

class HostBookStore {
public:
  static const wchar_t *UNGROUPED_LABEL;

  HostBookStore();

  // Returns full path to hostbook.ini next to tvnviewer.exe
  std::wstring getConfigFilePath() const;

  void load();
  bool save() const;

  const std::vector<HostEntry> &getHosts() const { return m_hosts; }
  const std::vector<std::wstring> &getGroups() const { return m_groups; }

  size_t addHost(const HostEntry &entry);
  bool updateHost(size_t index, const HostEntry &entry);
  bool deleteHost(size_t index);

  bool addGroup(const std::wstring &groupName);
  bool renameGroup(const std::wstring &oldName, const std::wstring &newName);
  bool deleteGroup(const std::wstring &groupName, bool moveHostsToUngrouped);

  bool findPasswordByHost(const std::wstring &host, std::wstring &outPassword) const;

  static std::wstring trim(const std::wstring &s);

private:
  static bool encryptPasswordToHex(const std::wstring &plain, std::wstring &outHex);
  static bool decryptPasswordFromHex(const std::wstring &hex, std::wstring &outPlain);
  static std::string wideToUtf8(const std::wstring &w);
  static std::wstring utf8ToWide(const std::string &u);
  static std::wstring sanitizeValue(const std::wstring &s);

  void ensureGroupExists(const std::wstring &groupName);
  bool loadFromIniFile(const std::wstring &path);

  std::vector<HostEntry> m_hosts;
  std::vector<std::wstring> m_groups;
};

} // namespace raykol

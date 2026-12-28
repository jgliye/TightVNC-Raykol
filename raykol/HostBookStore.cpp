#include "HostBookStore.h"

#include <wincrypt.h>
#include <algorithm>
#include <cwctype>
#include <fstream>
#include <map>
#include <sstream>

#pragma comment(lib, "crypt32.lib")

namespace raykol {

namespace {

bool isNumericName(const std::wstring &name) {
  if (name.empty()) {
    return false;
  }
  for (wchar_t ch : name) {
    if (ch < L'0' || ch > L'9') {
      return false;
    }
  }
  return true;
}

std::wstring bytesToHex(const BYTE *data, DWORD len) {
  static const wchar_t kHex[] = L"0123456789ABCDEF";
  std::wstring out;
  out.reserve(len * 2);
  for (DWORD i = 0; i < len; ++i) {
    out.push_back(kHex[(data[i] >> 4) & 0x0F]);
    out.push_back(kHex[data[i] & 0x0F]);
  }
  return out;
}

int hexVal(wchar_t c) {
  if (c >= L'0' && c <= L'9') return c - L'0';
  if (c >= L'A' && c <= L'F') return 10 + (c - L'A');
  if (c >= L'a' && c <= L'f') return 10 + (c - L'a');
  return -1;
}

bool hexToBytes(const std::wstring &hex, std::vector<BYTE> &out) {
  if (hex.empty() || (hex.size() % 2) != 0) {
    return false;
  }
  out.clear();
  out.reserve(hex.size() / 2);
  for (size_t i = 0; i < hex.size(); i += 2) {
    int hi = hexVal(hex[i]);
    int lo = hexVal(hex[i + 1]);
    if (hi < 0 || lo < 0) {
      return false;
    }
    out.push_back(static_cast<BYTE>((hi << 4) | lo));
  }
  return true;
}

bool fileExists(const std::wstring &path) {
  DWORD attr = GetFileAttributesW(path.c_str());
  return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

} // namespace

const wchar_t *HostBookStore::UNGROUPED_LABEL = L"(\u672a\u5206\u7ec4)"; // (未分组)

HostBookStore::HostBookStore() {}

std::wstring HostBookStore::getConfigFilePath() const {
  wchar_t exePath[MAX_PATH * 4] = {};
  DWORD len = GetModuleFileNameW(NULL, exePath, _countof(exePath));
  std::wstring full(exePath, len);
  size_t pos = full.find_last_of(L"\\/");
  if (pos != std::wstring::npos) {
    return full.substr(0, pos + 1) + L"hostbook.ini";
  }
  return L"hostbook.ini";
}

std::wstring HostBookStore::trim(const std::wstring &s) {
  size_t start = 0;
  while (start < s.size() && std::iswspace(s[start])) {
    ++start;
  }
  size_t end = s.size();
  while (end > start && std::iswspace(s[end - 1])) {
    --end;
  }
  return s.substr(start, end - start);
}

std::wstring HostBookStore::sanitizeValue(const std::wstring &s) {
  std::wstring out;
  out.reserve(s.size());
  for (wchar_t ch : s) {
    if (ch == L'\r' || ch == L'\n') {
      continue;
    }
    out.push_back(ch);
  }
  return trim(out);
}

std::string HostBookStore::wideToUtf8(const std::wstring &w) {
  if (w.empty()) return "";
  int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                                   NULL, 0, NULL, NULL);
  if (needed <= 0) return "";
  std::string out(static_cast<size_t>(needed), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                      &out[0], needed, NULL, NULL);
  return out;
}

std::wstring HostBookStore::utf8ToWide(const std::string &u) {
  if (u.empty()) return L"";
  int needed = MultiByteToWideChar(CP_UTF8, 0, u.data(), static_cast<int>(u.size()), NULL, 0);
  if (needed <= 0) return L"";
  std::wstring out(static_cast<size_t>(needed), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, u.data(), static_cast<int>(u.size()), &out[0], needed);
  return out;
}

bool HostBookStore::encryptPasswordToHex(const std::wstring &plain, std::wstring &outHex) {
  outHex.clear();
  if (plain.empty()) {
    return true;
  }
  DATA_BLOB inBlob;
  inBlob.pbData = reinterpret_cast<BYTE *>(const_cast<wchar_t *>(plain.data()));
  inBlob.cbData = static_cast<DWORD>(plain.size() * sizeof(wchar_t));

  DATA_BLOB outBlob = {};
  if (!CryptProtectData(&inBlob, L"TightVNC-Raykol", NULL, NULL, NULL,
                        CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
    return false;
  }
  outHex = bytesToHex(outBlob.pbData, outBlob.cbData);
  LocalFree(outBlob.pbData);
  return true;
}

bool HostBookStore::decryptPasswordFromHex(const std::wstring &hex, std::wstring &outPlain) {
  outPlain.clear();
  if (hex.empty()) {
    return true;
  }
  std::vector<BYTE> cipher;
  if (!hexToBytes(hex, cipher)) {
    return false;
  }
  DATA_BLOB inBlob;
  inBlob.pbData = cipher.data();
  inBlob.cbData = static_cast<DWORD>(cipher.size());

  DATA_BLOB outBlob = {};
  if (!CryptUnprotectData(&inBlob, NULL, NULL, NULL, NULL,
                          CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
    return false;
  }
  outPlain.assign(reinterpret_cast<const wchar_t *>(outBlob.pbData),
                  outBlob.cbData / sizeof(wchar_t));
  SecureZeroMemory(outBlob.pbData, outBlob.cbData);
  LocalFree(outBlob.pbData);
  return true;
}

void HostBookStore::ensureGroupExists(const std::wstring &groupName) {
  std::wstring clean = sanitizeValue(groupName);
  if (clean.empty()) {
    return;
  }
  if (std::find(m_groups.begin(), m_groups.end(), clean) == m_groups.end()) {
    m_groups.push_back(clean);
  }
}

bool HostBookStore::loadFromIniFile(const std::wstring &path) {
  HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (hFile == INVALID_HANDLE_VALUE) {
    return false;
  }

  LARGE_INTEGER sizeLi = {};
  if (!GetFileSizeEx(hFile, &sizeLi) || sizeLi.QuadPart < 0 || sizeLi.QuadPart > (16 * 1024 * 1024)) {
    CloseHandle(hFile);
    return false;
  }

  std::string raw(static_cast<size_t>(sizeLi.QuadPart), '\0');
  DWORD bytesRead = 0;
  if (!raw.empty()) {
    ReadFile(hFile, &raw[0], static_cast<DWORD>(raw.size()), &bytesRead, NULL);
    raw.resize(bytesRead);
  }
  CloseHandle(hFile);

  // Strip UTF-8 BOM if present
  if (raw.size() >= 3 &&
      static_cast<unsigned char>(raw[0]) == 0xEF &&
      static_cast<unsigned char>(raw[1]) == 0xBB &&
      static_cast<unsigned char>(raw[2]) == 0xBF) {
    raw.erase(0, 3);
  }

  std::wstring content = utf8ToWide(raw);
  std::wistringstream iss(content);
  std::wstring line;
  std::wstring section;

  std::map<int, HostEntry> hostMap;

  while (std::getline(iss, line)) {
    if (!line.empty() && line.back() == L'\r') {
      line.pop_back();
    }
    std::wstring t = trim(line);
    if (t.empty() || t[0] == L';' || t[0] == L'#') {
      continue;
    }
    if (t.front() == L'[' && t.back() == L']') {
      section = trim(t.substr(1, t.size() - 2));
      continue;
    }

    size_t eq = t.find(L'=');
    if (eq == std::wstring::npos) {
      continue;
    }
    std::wstring key = trim(t.substr(0, eq));
    std::wstring val = trim(t.substr(eq + 1));

    if (section == L"Groups") {
      ensureGroupExists(val);
    } else if (section.rfind(L"Host.", 0) == 0) {
      std::wstring idxStr = section.substr(5);
      if (!isNumericName(idxStr)) {
        continue;
      }
      int idx = _wtoi(idxStr.c_str());
      HostEntry &entry = hostMap[idx];
      if (key == L"group") {
        entry.group = sanitizeValue(val);
      } else if (key == L"name") {
        entry.name = sanitizeValue(val);
      } else if (key == L"host") {
        entry.host = sanitizeValue(val);
      } else if (key == L"password_dpapi" && !val.empty()) {
        std::wstring decrypted;
        if (decryptPasswordFromHex(val, decrypted) && !decrypted.empty()) {
          entry.password = decrypted;
          entry.hasPassword = true;
        }
      }
    }
  }

  for (auto &kv : hostMap) {
    HostEntry &e = kv.second;
    if (e.host.empty()) {
      continue;
    }
    if (e.name.empty()) {
      e.name = e.host;
    }
    ensureGroupExists(e.group);
    m_hosts.push_back(e);
  }
  return true;
}

void HostBookStore::load() {
  m_hosts.clear();
  m_groups.clear();

  std::wstring iniPath = getConfigFilePath();
  if (fileExists(iniPath)) {
    loadFromIniFile(iniPath);
  }
}

bool HostBookStore::save() const {
  std::wostringstream oss;
  oss << L"; TightVNC-Raykol Host Book (UTF-8)\r\n";
  oss << L"; \u5b58\u653e\u4e8e\u7a0b\u5e8f\u8fd0\u884c\u76ee\u5f55\uff0c\u4e0d\u5199\u5165\u6ce8\u518c\u8868\u3002\r\n\r\n";

  oss << L"[Groups]\r\n";
  for (size_t i = 0; i < m_groups.size(); ++i) {
    oss << i << L"=" << sanitizeValue(m_groups[i]) << L"\r\n";
  }

  for (size_t i = 0; i < m_hosts.size(); ++i) {
    const HostEntry &e = m_hosts[i];
    oss << L"\r\n[Host." << i << L"]\r\n";
    oss << L"group=" << sanitizeValue(e.group) << L"\r\n";
    oss << L"name="  << sanitizeValue(e.name)  << L"\r\n";
    oss << L"host="  << sanitizeValue(e.host)  << L"\r\n";
    if (e.hasPassword && !e.password.empty()) {
      std::wstring hex;
      if (encryptPasswordToHex(e.password, hex) && !hex.empty()) {
        oss << L"password_dpapi=" << hex << L"\r\n";
      }
    }
  }

  std::string utf8 = "\xEF\xBB\xBF" + wideToUtf8(oss.str());
  std::wstring path = getConfigFilePath();

  HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL,
                             CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (hFile == INVALID_HANDLE_VALUE) {
    return false;
  }

  DWORD written = 0;
  BOOL ok = WriteFile(hFile, utf8.data(), static_cast<DWORD>(utf8.size()), &written, NULL);
  CloseHandle(hFile);
  return ok && (written == utf8.size());
}

size_t HostBookStore::addHost(const HostEntry &entry) {
  HostEntry clean = entry;
  clean.group = sanitizeValue(clean.group);
  clean.name  = sanitizeValue(clean.name);
  clean.host  = sanitizeValue(clean.host);
  if (clean.name.empty()) {
    clean.name = clean.host;
  }
  clean.hasPassword = !clean.password.empty();
  ensureGroupExists(clean.group);
  m_hosts.push_back(clean);
  save();
  return m_hosts.size() - 1;
}

bool HostBookStore::updateHost(size_t index, const HostEntry &entry) {
  if (index >= m_hosts.size()) {
    return false;
  }
  HostEntry clean = entry;
  clean.group = sanitizeValue(clean.group);
  clean.name  = sanitizeValue(clean.name);
  clean.host  = sanitizeValue(clean.host);
  if (clean.name.empty()) {
    clean.name = clean.host;
  }
  clean.hasPassword = !clean.password.empty();
  ensureGroupExists(clean.group);
  m_hosts[index] = clean;
  save();
  return true;
}

bool HostBookStore::deleteHost(size_t index) {
  if (index >= m_hosts.size()) {
    return false;
  }
  m_hosts.erase(m_hosts.begin() + static_cast<ptrdiff_t>(index));
  save();
  return true;
}

bool HostBookStore::addGroup(const std::wstring &groupName) {
  std::wstring clean = sanitizeValue(groupName);
  if (clean.empty() || clean == UNGROUPED_LABEL) {
    return false;
  }
  if (std::find(m_groups.begin(), m_groups.end(), clean) != m_groups.end()) {
    return false;
  }
  m_groups.push_back(clean);
  save();
  return true;
}

bool HostBookStore::renameGroup(const std::wstring &oldName, const std::wstring &newName) {
  std::wstring cleanOld = sanitizeValue(oldName);
  std::wstring cleanNew = sanitizeValue(newName);
  if (cleanOld.empty() || cleanNew.empty() || cleanNew == UNGROUPED_LABEL) {
    return false;
  }
  if (cleanOld == cleanNew) {
    return true;
  }

  auto oldIt = std::find(m_groups.begin(), m_groups.end(), cleanOld);
  auto newIt = std::find(m_groups.begin(), m_groups.end(), cleanNew);
  if (oldIt != m_groups.end()) {
    if (newIt == m_groups.end()) {
      *oldIt = cleanNew;
    } else {
      m_groups.erase(oldIt);
    }
  } else {
    ensureGroupExists(cleanNew);
  }

  for (auto &h : m_hosts) {
    if (h.group == cleanOld) {
      h.group = cleanNew;
    }
  }

  save();
  return true;
}

bool HostBookStore::deleteGroup(const std::wstring &groupName, bool moveHostsToUngrouped) {
  std::wstring clean = sanitizeValue(groupName);
  if (clean.empty()) {
    return false;
  }

  m_groups.erase(std::remove(m_groups.begin(), m_groups.end(), clean), m_groups.end());

  if (moveHostsToUngrouped) {
    for (auto &h : m_hosts) {
      if (h.group == clean) {
        h.group.clear();
      }
    }
  } else {
    m_hosts.erase(
      std::remove_if(m_hosts.begin(), m_hosts.end(),
                     [&clean](const HostEntry &h) { return h.group == clean; }),
      m_hosts.end());
  }

  save();
  return true;
}

bool HostBookStore::findPasswordByHost(const std::wstring &host, std::wstring &outPassword) const {
  std::wstring target = sanitizeValue(host);
  if (target.empty()) {
    return false;
  }
  for (const auto &h : m_hosts) {
    if (h.host == target && h.hasPassword && !h.password.empty()) {
      outPassword = h.password;
      return true;
    }
  }
  return false;
}

} // namespace raykol

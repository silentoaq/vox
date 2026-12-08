#pragma once
#include <windows.h>

#include <optional>
#include <string>

#include "text.h"

inline constexpr wchar_t kWindowClass[] = APP_ID L".main";
inline constexpr wchar_t kInstanceMutex[] = L"Local\\" APP_ID L".instance";
inline constexpr wchar_t kAppUserModelId[] = APP_NAME L".exe";
inline constexpr wchar_t kUninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\" APP_NAME;
inline constexpr wchar_t kLinkKey[] = L"Software\\Classes\\" APP_ID;
inline constexpr wchar_t kApplyMutex[] = L"Local\\" APP_ID L".apply";
inline constexpr wchar_t kInstallMutex[] = L"Local\\" APP_ID L".install";
inline constexpr wchar_t kCurrentDir[] = L"\\current";
inline constexpr wchar_t kNextDir[] = L"\\next";
inline constexpr wchar_t kOldDir[] = L"\\old";
inline constexpr wchar_t kDownloadUrl[] = VOX_UPDATE_URL L"/VoxSetup.exe";

bool isVersionText(const std::wstring& text);
std::optional<std::wstring> installedDir();
void repairLinkRegistration(const std::wstring& dir);
void promptReinstall(Text message);

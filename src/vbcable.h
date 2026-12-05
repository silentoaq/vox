#pragma once
#include <windows.h>

#include <string>

struct VbCableResult {
  bool cancelled = false;
  std::wstring error;
};

VbCableResult installVbCable(HWND owner);

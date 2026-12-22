#pragma once
#include <shellapi.h>

class CSystemTray {
  CMenu menu;
  NOTIFYICONDATAA nid{};
  bool added = false;
  UINT taskbarCreated = 0;
public:
  CMenu* pMenu = nullptr;
  ~CSystemTray() { Remove(); }
  void Remove() {
    if (added) Shell_NotifyIconA(NIM_DELETE, &nid);
    added = false;
  }
  bool Create(CWnd* owner, UINT callback, LPCSTR tip, HICON icon, UINT menuId) {
    menu.LoadMenu(menuId);
    pMenu = menu.GetSubMenu(0);
    nid.cbSize = sizeof(nid);
    nid.hWnd = owner->GetSafeHwnd();
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = callback;
    nid.hIcon = icon;
    strncpy_s(nid.szTip, tip, _TRUNCATE);
    taskbarCreated = RegisterWindowMessageA("TaskbarCreated");
    // An elevated application must accept Explorer's registered message.
    if (taskbarCreated)
      ChangeWindowMessageFilterEx(nid.hWnd, taskbarCreated, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(nid.hWnd, callback, MSGFLT_ALLOW, nullptr);
    return Ensure();
  }
  bool Ensure() {
    if (!nid.hWnd) return false;
    // NIM_MODIFY detects a lost icon even if the broadcast was missed.
    if (Shell_NotifyIconA(NIM_MODIFY, &nid)) { added = true; return true; }
    added = !!Shell_NotifyIconA(NIM_ADD, &nid);
    return added;
  }
  bool TaskbarMessage(UINT message) {
    if (!taskbarCreated || message != taskbarCreated) return false;
    added = false;
    Ensure();
    return true;
  }
  LRESULT OnTrayNotification(WPARAM w, LPARAM l) {
    if (w != nid.uID) return 0;
    if (l == WM_LBUTTONDBLCLK || l == WM_LBUTTONUP) {
      ::ShowWindow(nid.hWnd, SW_RESTORE);
      ::SetForegroundWindow(nid.hWnd);
    } else if (l == WM_RBUTTONUP && pMenu) {
      POINT pt;
      GetCursorPos(&pt);
      ::SetForegroundWindow(nid.hWnd);
      pMenu->TrackPopupMenu(TPM_RIGHTBUTTON, pt.x, pt.y, CWnd::FromHandle(nid.hWnd));
      ::PostMessage(nid.hWnd, WM_NULL, 0, 0);
    }
    return 0;
  }
  void ShowBalloon(LPCSTR message) {
    if (!Ensure()) return;
    NOTIFYICONDATAA info = nid;
    info.uFlags = NIF_INFO;
    strncpy_s(info.szInfoTitle, "WinSize3", _TRUNCATE);
    strncpy_s(info.szInfo, message, _TRUNCATE);
    info.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconA(NIM_MODIFY, &info);
  }
  void HideBalloon() {
    if (!added) return;
    NOTIFYICONDATAA info = nid;
    info.uFlags = NIF_INFO;
    info.szInfo[0] = 0;
    Shell_NotifyIconA(NIM_MODIFY, &info);
  }
};

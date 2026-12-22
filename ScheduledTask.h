#pragma once
#include <atlbase.h>
#include <atlcomcli.h>
#include <taskschd.h>
#include <sddl.h>
#include <shellapi.h>
#include <vector>
#include <string>
#pragma comment(lib, "taskschd.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "shell32.lib")

namespace StartupTask {
inline HRESULT CurrentSid(std::wstring& sid) {
  HANDLE token = nullptr;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
    return HRESULT_FROM_WIN32(GetLastError());
  DWORD bytes = 0;
  GetTokenInformation(token, TokenUser, nullptr, 0, &bytes);
  std::vector<BYTE> buf(bytes);
  BOOL ok = bytes && GetTokenInformation(token, TokenUser, buf.data(), bytes, &bytes);
  DWORD error = ok ? 0 : GetLastError();
  CloseHandle(token);
  if (!ok) return HRESULT_FROM_WIN32(error ? error : ERROR_INVALID_DATA);
  LPWSTR value = nullptr;
  if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buf.data())->User.Sid, &value))
    return HRESULT_FROM_WIN32(GetLastError());
  sid = value;
  LocalFree(value);
  return S_OK;
}
inline HRESULT Execute(const std::wstring& command, std::wstring& report, int& code) {
  std::wstring sid;
  HRESULT hr = CurrentSid(sid);
  if (FAILED(hr)) return hr;
  CComBSTR name((L"WinSize3-" + sid).c_str());
  CComBSTR user(sid.c_str());
  CComPtr<ITaskService> service;
#define REQUIRE_HR(expr) do { hr = (expr); if (FAILED(hr)) return hr; } while (0)
  REQUIRE_HR(service.CoCreateInstance(CLSID_TaskScheduler));
  REQUIRE_HR(service->Connect(CComVariant(), CComVariant(), CComVariant(), CComVariant()));
  CComPtr<ITaskFolder> root;
  REQUIRE_HR(service->GetFolder(CComBSTR(L"\\"), &root));
  if (command == L"--remove-task" || command == L"--task-status") {
    CComPtr<IRegisteredTask> task;
    hr = root->GetTask(name, &task);
    if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) {
      report = L"WinSize3 scheduled task is not installed for this user.";
      code = command == L"--task-status" ? 2 : 0;
      return S_OK;
    }
    if (FAILED(hr)) return hr;
    if (command == L"--remove-task") {
      REQUIRE_HR(root->DeleteTask(name, 0));
      report = L"WinSize3 scheduled task removed. A running instance is not stopped.";
    } else {
      VARIANT_BOOL enabled;
      REQUIRE_HR(task->get_Enabled(&enabled));
      report = enabled == VARIANT_TRUE ? L"WinSize3 scheduled task is installed and enabled." :
        L"WinSize3 scheduled task is installed but disabled.";
      CComPtr<ITaskDefinition> definition;
      CComPtr<IActionCollection> actions;
      CComPtr<IAction> action;
      REQUIRE_HR(task->get_Definition(&definition));
      REQUIRE_HR(definition->get_Actions(&actions));
      REQUIRE_HR(actions->get_Item(1, &action));
      CComQIPtr<IExecAction> exec(action);
      if (exec) {
        CComBSTR path;
        REQUIRE_HR(exec->get_Path(&path));
        if (path) { report += L"\nExecutable: "; report += static_cast<LPCWSTR>(path); }
      }
    }
    return S_OK;
  }
  std::vector<wchar_t> path(32768);
  DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
  if (!n || n >= path.size()) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
  std::wstring exe(path.data(), n);
  std::wstring directory = exe.substr(0, exe.find_last_of(L"\\/"));
  CComPtr<ITaskDefinition> def;
  REQUIRE_HR(service->NewTask(0, &def));
  CComPtr<IRegistrationInfo> info;
  REQUIRE_HR(def->get_RegistrationInfo(&info));
  REQUIRE_HR(info->put_Description(CComBSTR(L"WinSize3 per-user interactive logon startup")));
  CComPtr<IPrincipal> principal;
  REQUIRE_HR(def->get_Principal(&principal));
  REQUIRE_HR(principal->put_UserId(user));
  REQUIRE_HR(principal->put_LogonType(TASK_LOGON_INTERACTIVE_TOKEN));
  REQUIRE_HR(principal->put_RunLevel(TASK_RUNLEVEL_HIGHEST));
  CComPtr<ITaskSettings> settings;
  REQUIRE_HR(def->get_Settings(&settings));
  REQUIRE_HR(settings->put_Enabled(VARIANT_TRUE));
  REQUIRE_HR(settings->put_ExecutionTimeLimit(CComBSTR(L"PT0S")));
  REQUIRE_HR(settings->put_DisallowStartIfOnBatteries(VARIANT_FALSE));
  REQUIRE_HR(settings->put_StopIfGoingOnBatteries(VARIANT_FALSE));
  REQUIRE_HR(settings->put_MultipleInstances(TASK_INSTANCES_IGNORE_NEW));
  CComPtr<ITriggerCollection> triggers;
  REQUIRE_HR(def->get_Triggers(&triggers));
  CComPtr<ITrigger> trigger;
  REQUIRE_HR(triggers->Create(TASK_TRIGGER_LOGON, &trigger));
  CComQIPtr<ILogonTrigger> logon(trigger);
  if (!logon) return E_NOINTERFACE;
  REQUIRE_HR(logon->put_UserId(user));
  REQUIRE_HR(logon->put_Delay(CComBSTR(L"PT10S")));
  REQUIRE_HR(logon->put_Enabled(VARIANT_TRUE));
  CComPtr<IActionCollection> actions;
  REQUIRE_HR(def->get_Actions(&actions));
  CComPtr<IAction> action;
  REQUIRE_HR(actions->Create(TASK_ACTION_EXEC, &action));
  CComQIPtr<IExecAction> exec(action);
  if (!exec) return E_NOINTERFACE;
  REQUIRE_HR(exec->put_Path(CComBSTR(exe.c_str())));
  REQUIRE_HR(exec->put_WorkingDirectory(CComBSTR(directory.c_str())));
  CComPtr<IRegisteredTask> registered;
  REQUIRE_HR(root->RegisterTaskDefinition(name, def, TASK_CREATE_OR_UPDATE,
    CComVariant(sid.c_str()), CComVariant(), TASK_LOGON_INTERACTIVE_TOKEN,
    CComVariant(), &registered));
  report = L"WinSize3 scheduled task installed or updated.\nStarts 10 seconds after this user's interactive logon.";
  return S_OK;
#undef REQUIRE_HR
}
inline void Report(const std::wstring& report, int code) {
  HANDLE output = GetStdHandle(code == 1 ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
  // Preserve redirected handles; GUI subsystem processes do not always inherit a console.
  if (!output || output == INVALID_HANDLE_VALUE) {
    AttachConsole(ATTACH_PARENT_PROCESS);
    output = GetStdHandle(code == 1 ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
  }
  if (output && output != INVALID_HANDLE_VALUE) {
    DWORD written, mode;
    std::wstring line = report + L"\r\n";
    if (GetConsoleMode(output, &mode)) {
      if (WriteConsoleW(output, line.c_str(), static_cast<DWORD>(line.size()), &written, nullptr))
        return;
    } else {
      int n = WideCharToMultiByte(CP_UTF8, 0, line.data(), static_cast<int>(line.size()),
        nullptr, 0, nullptr, nullptr);
      if (n > 0) {
        std::vector<char> data(n);
        WideCharToMultiByte(CP_UTF8, 0, line.data(), static_cast<int>(line.size()),
          data.data(), n, nullptr, nullptr);
        if (WriteFile(output, data.data(), n, &written, nullptr)) return;
      }
    }
  }
  MessageBoxW(nullptr, report.c_str(), L"WinSize3 startup task",
    MB_OK | (code == 1 ? MB_ICONERROR : MB_ICONINFORMATION));
}
inline void HandleCommandLine() {
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (!argv) return;
  std::wstring command = argc > 1 ? argv[1] : L"";
  LocalFree(argv);
  if (command != L"--install-task" && command != L"--remove-task" && command != L"--task-status")
    return;
  int code = 0;
  std::wstring report;
  if (argc != 2) { Report(L"Specify exactly one startup task command.", 1); ExitProcess(1); }
  HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (SUCCEEDED(hr)) {
    hr = Execute(command, report, code);
    CoUninitialize();
  }
  if (FAILED(hr)) {
    wchar_t error[128];
    swprintf_s(error, L"Task Scheduler error 0x%08lX.", static_cast<unsigned long>(hr));
    report = error;
    if (hr == E_ACCESSDENIED) report += L" Run as administrator using the same Windows account.";
    code = 1;
  }
  Report(report, code);
  ExitProcess(code);
}
}

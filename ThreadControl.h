#pragma once
#include <process.h>
#include <memory>

// Worker owns its input. Removing a rule must not wait on a hung foreign window.
class CThreadControl {
  struct Work { AFX_THREADPROC proc; LPVOID data; };
  HANDLE worker = nullptr;
  static unsigned __stdcall Run(void* context) {
    std::unique_ptr<Work> work(static_cast<Work*>(context));
    return work->proc(work->data);
  }
public:
  CThreadControl() = default;
  CThreadControl(const CThreadControl&) = delete;
  CThreadControl& operator=(const CThreadControl&) = delete;
  ~CThreadControl() { if (worker) CloseHandle(worker); }
  bool WasStarted() const { return worker != nullptr; }
  bool Begin(AFX_THREADPROC proc, LPVOID data) {
    if (worker) return false;
    auto* work = new Work{proc, data};
    worker = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, &Run, work, 0, nullptr));
    if (!worker) delete work;
    return worker != nullptr;
  }
  bool Join(DWORD timeout) {
    if (!worker) return true;
    if (WaitForSingleObject(worker, timeout) != WAIT_OBJECT_0) return false;
    CloseHandle(worker);
    worker = nullptr;
    return true;
  }
};

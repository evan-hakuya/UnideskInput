#pragma once

#include <mach-o/loader.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "il2cpp/il2cpp_runtime.h"

namespace unideskinput {

// The game strips every il2cpp_* export, so Il2CppRuntimeBase cannot connect.
// This runtime looks methods up by name instead: the metadata file shipped in
// the app gives the method token, and the code generation module inside
// UnityFramework maps the token to the compiled function.
class HaruIl2CppRuntime : public il2cpp::core::Il2CppRuntime {
 public:
  // on_connected runs once, before any game script, to patch game functions.
  HaruIl2CppRuntime(std::string unity_library_path,
      std::function<void()> on_connected);

  // Call this from the game main thread once the scripting runtime is alive.
  void SetReady();

  void* FindMethod(const char* assembly, const char* name_space,
      const char* klass, const char* method, int parameter_count) const;

  // Number of instructions between a game function and the next one.
  int GetInstructionCount(const char* assembly, void* func) const;

  bool Connect() override;
  bool IsReady() override;
  bool CanResolveInternalCalls() const override;
  void* GetMethodPointer_UnityEngine_Input_GetMousePresent() override;
  void* GetMethodPointer_UnityEngine_Input_GetMousePosition() override;
  void* GetMethodPointer_UnityEngine_Input_GetMouseScrollDelta() override;
  void* GetMethodPointer_UnityEngine_Input_GetAxis() override;
  void* GetMethodPointer_UnityEngine_Input_GetAxisRaw() override;
  void* GetMethodPointer_UnityEngine_Input_GetTouchCount() override;
  void* GetMethodPointer_UnityEngine_Input_GetTouch() override;
  void* GetMethodPointer_UnityEngine_Cursor_SetVisible() override;
  void* GetMethodPointer_UnityEngine_Cursor_SetLockState() override;
  void* GetMethodPointer_UnityEngine_Cursor_GetVisible() override;
  void* GetMethodPointer_UnityEngine_Cursor_GetLockState() override;
  void* UnityEngine_InputSystem_AddDevice(const char* layout) override;
  void UnityEngine_StateEvent_From(void* device,
      il2cpp::core::UnityEngine::InputEventPtr* event_ptr) override;
  void UnityEngine_InputSystem_QueueEvent(
      il2cpp::core::UnityEngine::InputEventPtr event_ptr) override;
  int UnityEngine_Screen_GetWidth() override;
  int UnityEngine_Screen_GetHeight() override;
  void* Il2CppString_New(const char* str) override;
  int Il2CppString_GetLength(void* str) override;
  char16_t* Il2CppString_GetChars(void* str) override;

 private:
  bool LoadMetadata();
  void* const* FindMethodPointers(const char* assembly, uint32_t* count) const;
  void* FindInputMethod(const char* method, int parameter_count) const;
  void* FindCursorMethod(const char* method, int parameter_count) const;

  std::string unity_library_path_;
  std::function<void()> on_connected_;
  const mach_header_64* header_ = nullptr;
  std::vector<uint8_t> metadata_;
  std::atomic<bool> ready_ = false;
};

}  // namespace unideskinput

#include "games/haru/haru_game.h"

#include <cstdint>
#include <cstring>

#include "input/input_manager.h"
#include "utils/assemble_utils.h"
#include "utils/log.h"
#include "utils/memory_utils.h"
#include "utils/platform_utils.h"

namespace unideskinput {

namespace {

constexpr const char* kGameAssembly = "Assembly-CSharp.dll";

HaruIl2CppRuntime* runtime_ = nullptr;

UDI_GENERATE_STUB(ApplicationAwakeOriginal)

void ApplicationAwakeHook(void* self, void* method) {
  reinterpret_cast<void (*)(void*, void*)>(&ApplicationAwakeOriginal)(self, method);
  runtime_->SetReady();
}

}  // namespace

HaruGame::HaruGame() {
  SetStartupDelay(0.0f);
  SetIl2CppRuntime(std::make_unique<HaruIl2CppRuntime>(
      GetUnityLibraryPath(), [this]() { PatchBeforeStartup(); }));
  il2cpp_ = GetIl2CppRuntime<HaruIl2CppRuntime>();
  runtime_ = il2cpp_;
}

bool HaruGame::MatchesBundleId(const char* bundle_id) {
  return strcmp(bundle_id, "com.kurogame.haru.hero") == 0;
}

void HaruGame::InitializeInput() {
  InputConfiguration configuration;
  configuration.enable_legacy_input = true;
  configuration.resolution_may_change = true;
  configuration.base_scroll_sensitivity = 0.1f;
  InputManager::GetInstance().Initialize(il2cpp_, configuration);
}

void HaruGame::InitializePCMode() {
  PlatformUtils::HideOverlappingWindowButtons();
  LogInfo("haru: pc mode setup complete");
}

// The game creates its key reader only once while it starts, so it must be
// patched before the first game script runs.
void HaruGame::PatchBeforeStartup() {
  SetupKeyTips();
  SetupKeyInput();
  HookApplicationAwake();
}

void HaruGame::HookApplicationAwake() {
  void* func = il2cpp_->FindMethod(kGameAssembly, "", "XApplication", "Awake", 0);
  if (func == nullptr) {
    return;
  }
  AssembleUtils::Hook(func, reinterpret_cast<void*>(&ApplicationAwakeHook),
      reinterpret_cast<void*>(&ApplicationAwakeOriginal));
}

// The key tips ship with the iOS build, but they stay hidden outside of the PC
// mode. Do not enable the PC mode globally: the Lua scripts also use it to pick
// the server list of the PC channel, which breaks the login. Leave XUiPcControl
// alone too: it hides the touch icon of a button, so the button turns invisible
// whenever its key tip is not shown.
void HaruGame::SetupKeyTips() {
  struct Caller {
    const char* name_space;
    const char* klass;
    const char* method;
    int parameter_count;
  };
  constexpr Caller kCallers[] = {
      {"XUiPc", "XUiPcCustomKey", "Refresh", 0},
      {"StatusSyncFight", "XInputKeyboard", "ApplyMouseVisibility", 0},
      {"StatusSyncFight", "XInputKeyboard", "OnSwitchCameraCtrl", 1},
      {"StatusSyncFight", "XInputKeyboard", "Clear", 0},
  };

  void* is_pc_mode = il2cpp_->FindMethod(kGameAssembly, "XUiPc", "XUiPcManager", "IsPcMode", 0);
  void* get_ui_pc_mode = il2cpp_->FindMethod(kGameAssembly, "XUiPc", "XUiPcManager", "GetUiPcMode", 0);
  if (is_pc_mode == nullptr || get_ui_pc_mode == nullptr) {
    return;
  }

  for (const Caller& caller : kCallers) {
    void* func = il2cpp_->FindMethod(kGameAssembly, caller.name_space,
        caller.klass, caller.method, caller.parameter_count);
    if (func == nullptr) {
      continue;
    }
    const int limit = il2cpp_->GetInstructionCount(kGameAssembly, func);
    bool patched = false;
    while (void* bl = AssembleUtils::FindFirstBL(func, is_pc_mode, limit)) {
      uint8_t instruction[] = {0x20, 0x00, 0x80, 0x52};  // MOV W0, #1 (true)
      MemoryUtils::WriteMemory(bl, instruction, sizeof(instruction));
      patched = true;
    }
    while (void* bl = AssembleUtils::FindFirstBL(func, get_ui_pc_mode, limit)) {
      uint8_t instruction[] = {0x40, 0x00, 0x80, 0x52};  // MOV W0, #2 (XUiPcMode.Pc)
      MemoryUtils::WriteMemory(bl, instruction, sizeof(instruction));
      patched = true;
    }
    if (!patched) {
      LogError((std::string("haru: cannot find the PC mode query in ") +
          caller.klass + "." + caller.method).c_str());
    }
  }

  // Compiled to "return false" on iOS. Follow the keyboard setting instead.
  void* is_tip_active = il2cpp_->FindMethod(kGameAssembly, "", "XInputManager", "GetKeyCodeTipActive", 2);
  void* is_keyboard_shown = il2cpp_->FindMethod(kGameAssembly, "XUiPc", "XUiButtonContainerHelper", "IsShowKeyboardKeyCode", 0);
  if (is_tip_active != nullptr && is_keyboard_shown != nullptr) {
    AssembleUtils::Redirect(is_tip_active, is_keyboard_shown);
  }
}

// On iOS the game polls GCKeyboard, which knows nothing about mouse buttons.
// Without the GCKeyboard API it falls back to UnityEngine.Input, which receives
// both the keys and the mouse buttons from the legacy input handler.
void HaruGame::SetupKeyInput() {
  void* func = il2cpp_->FindMethod(kGameAssembly, "", "XInput", "Init", 0);
  void* wrapper = il2cpp_->FindMethod(kGameAssembly, "", "XInput", "hasGCKeyboardApi", 0);
  if (func == nullptr || wrapper == nullptr) {
    return;
  }

  void* target = AssembleUtils::FindFirstBLTarget(wrapper);
  void* bl = target != nullptr
      ? AssembleUtils::FindFirstBL(func, target,
            il2cpp_->GetInstructionCount(kGameAssembly, func))
      : nullptr;
  if (bl == nullptr) {
    LogError("haru: cannot find hasGCKeyboardApi in XInput.Init");
    return;
  }
  uint8_t instruction[] = {0x00, 0x00, 0x80, 0x52};  // MOV W0, #0
  MemoryUtils::WriteMemory(bl, instruction, sizeof(instruction));
}

}  // namespace unideskinput
